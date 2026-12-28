#pragma once

#include <cstdint>
#include <cstring>
#include <cmath>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <cstdio>

namespace lc {

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

struct VertexPNU {
    float px, py, pz;
    float nx, ny, nz;
    float u, v;
};

struct SubmeshBatch {
    uint32_t texId = 0xFFFFFFFFu;
    uint32_t startIndex = 0;
    uint32_t indexCount = 0;
    bool alphaKey = false;
    bool cullBack = false;
};

struct MeshData {
    std::vector<VertexPNU> vertices;
    std::vector<uint32_t> indices;
    std::vector<SubmeshBatch> batches;
    Vec3 boundsMin{0, 0, 0};
    Vec3 boundsMax{0, 0, 0};
    Vec3 center{0, 0, 0};
    float radius = 1.0f;
};

struct LocSubRect {
    uint16_t tca = 0;
    uint16_t x = 0;
    uint16_t y = 0;
    uint16_t w = 0;
    uint16_t h = 0;
};

struct LocData {
    uint32_t numTcas = 0;
    uint32_t baseTexId = 0;
    std::string prefix;
    std::vector<LocSubRect> rects;
};

struct TextureRGBA {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> pixels; // RGBA8
};

inline bool readBinaryFile(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    std::streamsize sz = f.tellg();
    if (sz <= 0) return false;
    f.seekg(0, std::ios::beg);
    out.resize(static_cast<size_t>(sz));
    return static_cast<bool>(f.read(reinterpret_cast<char*>(out.data()), sz));
}

inline bool loadLoc(const std::vector<uint8_t>& data, LocData& out) {
    if (data.size() < 44) return false;
    uint32_t numTex = 0;
    std::memcpy(&out.numTcas,   data.data() + 0, 4);
    std::memcpy(&out.baseTexId, data.data() + 4, 4);
    std::memcpy(&numTex,        data.data() + 8, 4);
    char buf[33] = {};
    std::memcpy(buf, data.data() + 12, 32);
    out.prefix = buf;

    out.rects.clear();
    if (data.size() >= 52) {
        uint32_t offTex = 0;
        std::memcpy(&offTex, data.data() + 48, 4);
        if (offTex >= 52 && offTex + numTex * 6 <= data.size()) {
            out.rects.reserve(numTex);
            for (uint32_t i = 0; i < numTex; ++i) {
                const uint8_t* p = data.data() + offTex + i * 6;
                LocSubRect r{};
                std::memcpy(&r.tca, p + 0, 2);
                r.x = p[2];
                r.y = p[3];
                r.w = static_cast<uint16_t>(p[4]) + 1;
                r.h = static_cast<uint16_t>(p[5]) + 1;
                out.rects.push_back(r);
            }
        }
    }
    return true;
}

// Krisalis stores each sprite sub-texture's chroma-key color as a flat uniform backdrop
// starting at the sub-texture's corners (e.g., black for ship/wagon wheels, mauve for dark pirate ships,
// cyan for palm trees, white/cream for feathers and shields).
inline void applyLocChromaKey(TextureRGBA& tex, const LocData& loc, uint32_t tcaIdx) {
    if (tex.width == 0 || tex.height == 0 || tex.pixels.size() < tex.width * tex.height * 4) return;

    auto keyRect = [&](uint32_t rx, uint32_t ry, uint32_t rw, uint32_t rh) {
        if (rx >= tex.width || ry >= tex.height || rw < 8 || rh < 8) return;
        uint32_t xEnd = std::min(tex.width, rx + rw);
        uint32_t yEnd = std::min(tex.height, ry + rh);
        uint32_t w = xEnd - rx;
        uint32_t h = yEnd - ry;
        if (w < 8 || h < 8) return;

        auto pxIdx = [&](uint32_t x, uint32_t y) -> size_t {
            return (static_cast<size_t>(y) * tex.width + x) * 4;
        };
        size_t tl = pxIdx(rx, ry);
        int kr = tex.pixels[tl + 0], kg = tex.pixels[tl + 1], kb = tex.pixels[tl + 2];

        auto matchKey = [&](uint32_t x, uint32_t y, int tol) -> bool {
            size_t i = pxIdx(x, y);
            return std::abs(static_cast<int>(tex.pixels[i + 0]) - kr) <= tol &&
                   std::abs(static_cast<int>(tex.pixels[i + 1]) - kg) <= tol &&
                   std::abs(static_cast<int>(tex.pixels[i + 2]) - kb) <= tol;
        };

        // Check exact top-row match AND 4-corner fuzzy agreement (catches dithered/16-bit sprites
        // like Qshield.bmp, Q-shield-back.bmp, and PIRATE-QueenHatFeathers.bmp where the top row
        // is mostly covered by artwork or slightly quantized).
        uint32_t exactTop = 0;
        for (uint32_t x = rx; x < xEnd; ++x) {
            size_t i = pxIdx(x, ry);
            if (tex.pixels[i + 0] == kr && tex.pixels[i + 1] == kg && tex.pixels[i + 2] == kb) {
                ++exactTop;
            }
        }
        bool allCornersMatch =
            matchKey(xEnd - 1, ry, 10) &&
            matchKey(rx, yEnd - 1, 10) &&
            matchKey(xEnd - 1, yEnd - 1, 10);
        bool isBlack = (kr <= 4 && kg <= 4 && kb <= 4);

        if (exactTop * 100 < w * 35 && !isBlack && !allCornersMatch) return;
        if (isBlack && exactTop < 4 && !allCornersMatch) return;

        // Guard against wiping solid flat-color material swatches completely invisible:
        // require at least 8% non-key foreground pixels inside the sub-rect.
        // Exception: pure black (0,0,0) flat rects are Krisalis shadow masks (e.g. TreeShadow.bmp,
        // table-shadow.bmp) which should become transparent rather than solid black squares.
        uint32_t totalPx = w * h;
        uint32_t fgCount = 0;
        for (uint32_t y = ry; y < yEnd; ++y) {
            for (uint32_t x = rx; x < xEnd; ++x) {
                if (!matchKey(x, y, 10)) ++fgCount;
            }
        }
        if (fgCount * 100 < totalPx * 8) {
            if (isBlack) {
                for (uint32_t y = ry; y < yEnd; ++y) {
                    for (uint32_t x = rx; x < xEnd; ++x) {
                        tex.pixels[pxIdx(x, y) + 3] = 0;
                    }
                }
            }
            return;
        }

        // Use global match for classic dark/magenta/cyan sentinel keys so interior gaps
        // (ship wheel spokes, wagon wheel spokes, bowstrings, palm fronds) become transparent.
        // Use border-seeded 4-connected BFS flood-fill for bright/cream/white backgrounds
        // (e.g., Qshield, Q-shield-back, PIRATE-QueenHatFeathers) so bright highlights inside
        // the foreground artwork are protected.
        bool isDarkKey    = (kr <= 60 && kg <= 60 && kb <= 60);
        bool isMauveKey   = (kr >= 120 && kb >= 120 && kg <= kr - 18 && kg <= kb - 18);
        bool isCyanKey    = (kg >= 180 && kb >= 180 && kr <= 60);
        bool isMagentaKey = (kr >= 180 && kb >= 180 && kg <= 60);
        bool useGlobal    = isDarkKey || isMauveKey || isCyanKey || isMagentaKey;

        if (useGlobal) {
            for (uint32_t y = ry; y < yEnd; ++y) {
                for (uint32_t x = rx; x < xEnd; ++x) {
                    if (matchKey(x, y, 10)) {
                        tex.pixels[pxIdx(x, y) + 3] = 0;
                    }
                }
            }
        } else {
            std::vector<uint8_t> vis(static_cast<size_t>(w) * h, 0);
            std::vector<uint32_t> stack;
            stack.reserve(w * 2 + h * 2);
            auto trySeed = [&](uint32_t lx, uint32_t ly) {
                size_t vi = static_cast<size_t>(ly) * w + lx;
                if (vis[vi]) return;
                if (matchKey(rx + lx, ry + ly, 12)) {
                    vis[vi] = 1;
                    stack.push_back(static_cast<uint32_t>(vi));
                }
            };
            for (uint32_t lx = 0; lx < w; ++lx) { trySeed(lx, 0); trySeed(lx, h - 1); }
            for (uint32_t ly = 0; ly < h; ++ly) { trySeed(0, ly); trySeed(w - 1, ly); }
            while (!stack.empty()) {
                uint32_t vi = stack.back(); stack.pop_back();
                uint32_t lx = vi % w, ly = vi / w;
                tex.pixels[pxIdx(rx + lx, ry + ly) + 3] = 0;
                if (lx > 0)     trySeed(lx - 1, ly);
                if (lx + 1 < w) trySeed(lx + 1, ly);
                if (ly > 0)     trySeed(lx, ly - 1);
                if (ly + 1 < h) trySeed(lx, ly + 1);
            }
        }
    };

    bool anyRect = false;
    for (const auto& r : loc.rects) {
        if (r.tca == tcaIdx) {
            anyRect = true;
            keyRect(r.x, r.y, r.w, r.h);
        }
    }
    if (!anyRect) {
        keyRect(0, 0, tex.width, tex.height);
    }

    // Mirror alpha silhouette onto flat solid-color back-face rects paired with a keyed 32x64 shield
    // (fixes Western Q-shield-back.bmp showing as a solid beige plank behind Qshield.bmp).
    for (size_t i = 0; i < loc.rects.size(); ++i) {
        const auto& dst = loc.rects[i];
        if (dst.tca != tcaIdx || dst.w != 32 || dst.h != 64) continue;
        if (dst.x + dst.w > tex.width || dst.y + dst.h > tex.height) continue;
        // Check if dst is completely opaque & nearly uniform flat color
        size_t tl = (static_cast<size_t>(dst.y) * tex.width + dst.x) * 4;
        int kr = tex.pixels[tl + 0], kg = tex.pixels[tl + 1], kb = tex.pixels[tl + 2];
        bool flatOpaque = true;
        for (uint32_t y = dst.y; y < dst.y + dst.h && flatOpaque; ++y) {
            for (uint32_t x = dst.x; x < dst.x + dst.w; ++x) {
                size_t p = (static_cast<size_t>(y) * tex.width + x) * 4;
                if (tex.pixels[p + 3] < 250 ||
                    std::abs(static_cast<int>(tex.pixels[p + 0]) - kr) > 14 ||
                    std::abs(static_cast<int>(tex.pixels[p + 1]) - kg) > 14 ||
                    std::abs(static_cast<int>(tex.pixels[p + 2]) - kb) > 14) {
                    flatOpaque = false;
                    break;
                }
            }
        }
        if (!flatOpaque) continue;
        // Look for an adjacent 32x64 rect on the same row that has alpha cutouts
        for (size_t j = 0; j < loc.rects.size(); ++j) {
            if (i == j) continue;
            const auto& src = loc.rects[j];
            if (src.tca != tcaIdx || src.w != 32 || src.h != 64 || src.y != dst.y) continue;
            if (src.x + 32 != dst.x && dst.x + 32 != src.x) continue;
            if (src.x + src.w > tex.width || src.y + src.h > tex.height) continue;
            uint32_t transparentCount = 0;
            for (uint32_t y = src.y; y < src.y + src.h; ++y) {
                for (uint32_t x = src.x; x < src.x + src.w; ++x) {
                    if (tex.pixels[(static_cast<size_t>(y) * tex.width + x) * 4 + 3] < 128) ++transparentCount;
                }
            }
            if (transparentCount > 100 && transparentCount < 1900) {
                for (uint32_t ly = 0; ly < dst.h; ++ly) {
                    for (uint32_t lx = 0; lx < dst.w; ++lx) {
                        uint8_t a = tex.pixels[(static_cast<size_t>(src.y + ly) * tex.width + (src.x + (dst.w - 1 - lx))) * 4 + 3];
                        tex.pixels[(static_cast<size_t>(dst.y + ly) * tex.width + (dst.x + lx)) * 4 + 3] = a;
                    }
                }
                break;
            }
        }
    }
}

inline bool loadBmpRGBA(const std::vector<uint8_t>& data, TextureRGBA& out) {
    if (data.size() < 54 || data[0] != 'B' || data[1] != 'M') return false;
    uint32_t pixelOffset = 0;
    int32_t width = 0, height = 0;
    uint16_t bpp = 0;
    uint32_t compression = 0;
    std::memcpy(&pixelOffset, data.data() + 10, 4);
    std::memcpy(&width,       data.data() + 18, 4);
    std::memcpy(&height,      data.data() + 22, 4);
    std::memcpy(&bpp,         data.data() + 28, 2);
    std::memcpy(&compression, data.data() + 30, 4);

    if (width <= 0 || height == 0 || (compression != 0 && compression != 3)) return false;
    bool topDown = (height < 0);
    uint32_t h = static_cast<uint32_t>(std::abs(height));
    uint32_t w = static_cast<uint32_t>(width);

    out.width = w;
    out.height = h;
    out.pixels.assign(w * h * 4, 255);

    if (bpp == 24) {
        uint32_t rowStride = ((w * 3 + 3) / 4) * 4;
        for (uint32_t y = 0; y < h; ++y) {
            uint32_t srcY = topDown ? y : (h - 1 - y);
            size_t rowOff = pixelOffset + static_cast<size_t>(srcY) * rowStride;
            if (rowOff + w * 3 > data.size()) break;
            for (uint32_t x = 0; x < w; ++x) {
                uint8_t b = data[rowOff + x * 3 + 0];
                uint8_t g = data[rowOff + x * 3 + 1];
                uint8_t r = data[rowOff + x * 3 + 2];
                size_t dst = (static_cast<size_t>(y) * w + x) * 4;
                out.pixels[dst + 0] = r;
                out.pixels[dst + 1] = g;
                out.pixels[dst + 2] = b;
                out.pixels[dst + 3] = 255;
            }
        }
        return true;
    } else if (bpp == 8) {
        uint32_t dibSize = 0;
        std::memcpy(&dibSize, data.data() + 14, 4);
        size_t palOff = 14 + dibSize;
        uint32_t rowStride = ((w + 3) / 4) * 4;
        for (uint32_t y = 0; y < h; ++y) {
            uint32_t srcY = topDown ? y : (h - 1 - y);
            size_t rowOff = pixelOffset + static_cast<size_t>(srcY) * rowStride;
            if (rowOff + w > data.size()) break;
            for (uint32_t x = 0; x < w; ++x) {
                uint8_t idx = data[rowOff + x];
                size_t p = palOff + static_cast<size_t>(idx) * 4;
                size_t dst = (static_cast<size_t>(y) * w + x) * 4;
                if (p + 3 <= data.size()) {
                    out.pixels[dst + 0] = data[p + 2];
                    out.pixels[dst + 1] = data[p + 1];
                    out.pixels[dst + 2] = data[p + 0];
                    out.pixels[dst + 3] = 255;
                }
            }
        }
        return true;
    } else if (bpp == 16) {
        uint32_t rowStride = ((w * 2 + 3) / 4) * 4;
        for (uint32_t y = 0; y < h; ++y) {
            uint32_t srcY = topDown ? y : (h - 1 - y);
            size_t rowOff = pixelOffset + static_cast<size_t>(srcY) * rowStride;
            if (rowOff + w * 2 > data.size()) break;
            for (uint32_t x = 0; x < w; ++x) {
                uint16_t px = 0;
                std::memcpy(&px, data.data() + rowOff + x * 2, 2);
                uint8_t r = static_cast<uint8_t>(((px >> 10) & 0x1F) * 255 / 31);
                uint8_t g = static_cast<uint8_t>(((px >> 5)  & 0x1F) * 255 / 31);
                uint8_t b = static_cast<uint8_t>(( px        & 0x1F) * 255 / 31);
                size_t dst = (static_cast<size_t>(y) * w + x) * 4;
                out.pixels[dst + 0] = r;
                out.pixels[dst + 1] = g;
                out.pixels[dst + 2] = b;
                out.pixels[dst + 3] = 255;
            }
        }
        return true;
    } else if (bpp == 32) {
        uint32_t rowStride = w * 4;
        for (uint32_t y = 0; y < h; ++y) {
            uint32_t srcY = topDown ? y : (h - 1 - y);
            size_t rowOff = pixelOffset + static_cast<size_t>(srcY) * rowStride;
            if (rowOff + w * 4 > data.size()) break;
            for (uint32_t x = 0; x < w; ++x) {
                size_t dst = (static_cast<size_t>(y) * w + x) * 4;
                out.pixels[dst + 0] = data[rowOff + x * 4 + 2];
                out.pixels[dst + 1] = data[rowOff + x * 4 + 1];
                out.pixels[dst + 2] = data[rowOff + x * 4 + 0];
                out.pixels[dst + 3] = 255;
            }
        }
        return true;
    }
    return false;
}

inline bool loadTgaRGBA(const std::vector<uint8_t>& data, TextureRGBA& out) {
    if (data.size() < 18) return false;
    uint8_t idLen = data[0];
    uint8_t cmapType = data[1];
    uint8_t imgType = data[2];
    uint16_t w = 0, h = 0;
    std::memcpy(&w, data.data() + 12, 2);
    std::memcpy(&h, data.data() + 14, 2);
    uint8_t bpp = data[16];
    uint8_t desc = data[17];
    if (cmapType != 0 || (imgType != 2 && imgType != 10) || w == 0 || h == 0) return false;
    if (bpp != 24 && bpp != 32) return false;

    size_t pos = 18 + idLen;
    if (pos >= data.size()) return false;

    uint32_t bytesPerPx = bpp / 8;
    bool topDown = (desc & 0x20) != 0;
    out.width = w;
    out.height = h;
    out.pixels.assign(static_cast<size_t>(w) * h * 4, 255);

    auto writePx = [&](uint32_t idx, const uint8_t* p) {
        uint32_t x = idx % w;
        uint32_t y = idx / w;
        uint32_t dstY = topDown ? y : (h - 1 - y);
        size_t dst = (static_cast<size_t>(dstY) * w + x) * 4;
        out.pixels[dst + 0] = p[2];
        out.pixels[dst + 1] = p[1];
        out.pixels[dst + 2] = p[0];
        out.pixels[dst + 3] = (bytesPerPx == 4) ? p[3] : 255;
    };

    uint32_t total = static_cast<uint32_t>(w) * h;
    if (imgType == 2) {
        if (pos + static_cast<size_t>(total) * bytesPerPx > data.size()) return false;
        for (uint32_t i = 0; i < total; ++i) {
            writePx(i, data.data() + pos + static_cast<size_t>(i) * bytesPerPx);
        }
        return true;
    } else {
        // RLE true-color (type 10)
        uint32_t i = 0;
        while (i < total && pos < data.size()) {
            uint8_t hdr = data[pos++];
            uint32_t cnt = (hdr & 0x7Fu) + 1;
            if (hdr & 0x80u) {
                if (pos + bytesPerPx > data.size()) break;
                const uint8_t* p = data.data() + pos;
                pos += bytesPerPx;
                for (uint32_t k = 0; k < cnt && i < total; ++k, ++i) writePx(i, p);
            } else {
                for (uint32_t k = 0; k < cnt && i < total && pos + bytesPerPx <= data.size(); ++k, ++i) {
                    writePx(i, data.data() + pos);
                    pos += bytesPerPx;
                }
            }
        }
        return i == total;
    }
}

inline Vec3 computeFaceNormal(const Vec3& a, const Vec3& b, const Vec3& c) {
    float ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z;
    float vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
    float nx = uy * vz - uz * vy;
    float ny = uz * vx - ux * vz;
    float nz = ux * vy - uy * vx;
    float len = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (len > 1e-6f) {
        return {nx / len, ny / len, nz / len};
    }
    return {0.0f, 1.0f, 0.0f};
}

inline bool loadKrisalisMesh(
    const std::vector<uint8_t>& mshData,
    const std::vector<uint8_t>& fmpData,
    MeshData& out,
    bool flipY = true)
{
    if (mshData.size() < 0x48) return false;

    uint32_t nv = 0, nf = 0, vOff = 0, fOff = 0, tOff = 0;
    std::memcpy(&nv,   mshData.data() + 0x14, 4);
    std::memcpy(&nf,   mshData.data() + 0x18, 4);
    std::memcpy(&vOff, mshData.data() + 0x20, 4);
    std::memcpy(&fOff, mshData.data() + 0x24, 4);
    std::memcpy(&tOff, mshData.data() + 0x3C, 4);

    if (nv == 0 || nf == 0) return false;
    if (vOff + nv * 12 > mshData.size() || fOff + nf * 16 > mshData.size()) return false;

    // Parse raw vertices (local space, Krisalis Y-down)
    std::vector<Vec3> rawVerts(nv);
    for (uint32_t i = 0; i < nv; ++i) {
        float x, y, z;
        std::memcpy(&x, mshData.data() + vOff + i * 12 + 0, 4);
        std::memcpy(&y, mshData.data() + vOff + i * 12 + 4, 4);
        std::memcpy(&z, mshData.data() + vOff + i * 12 + 8, 4);
        rawVerts[i] = {x, y, z};
    }

    // Parse submesh table & optional scene-node transform hierarchy
    struct SubEntry { uint32_t vb, vc, fb, fc; };
    std::vector<SubEntry> subs;
    std::vector<uint32_t> faceVertBase(nf, 0);
    if (tOff > 0 && tOff + 36 <= mshData.size()) {
        uint32_t cur = tOff;
        while (cur + 36 <= mshData.size()) {
            uint32_t vb, vc, fb, fc;
            std::memcpy(&vb, mshData.data() + cur + 0,  4);
            std::memcpy(&vc, mshData.data() + cur + 4,  4);
            std::memcpy(&fb, mshData.data() + cur + 8,  4);
            std::memcpy(&fc, mshData.data() + cur + 12, 4);
            if (vb > nv || vc > nv || fb > nf || fc > nf) break;
            if (vb + vc > nv || fb + fc > nf) break;
            subs.push_back({vb, vc, fb, fc});
            for (uint32_t fi = fb; fi < fb + fc; ++fi) {
                faceVertBase[fi] = vb;
            }
            cur += 36;
        }

        // Check for 20-byte header + nsub * 60-byte transform node table
        size_t nsub = subs.size();
        if (nsub > 0 && cur + 20 + nsub * 60 == mshData.size()) {
            struct SceneNode {
                int32_t subIdx;
                int32_t child;
                int32_t sib;
                float m[9];
                float t[3];
            };
            std::vector<SceneNode> nodes(nsub);
            for (size_t i = 0; i < nsub; ++i) {
                const uint8_t* np = mshData.data() + cur + 20 + i * 60;
                std::memcpy(&nodes[i].subIdx, np + 0,  4);
                std::memcpy(&nodes[i].child,  np + 4,  4);
                std::memcpy(&nodes[i].sib,    np + 8,  4);
                std::memcpy(nodes[i].m,       np + 12, 36);
                std::memcpy(nodes[i].t,       np + 48, 12);
            }

            auto matMul3 = [](const float a[9], const float b[9], float out[9]) {
                // Row-vector composition: (v * a) * b = v * (a * b)
                for (int r = 0; r < 3; ++r) {
                    for (int c = 0; c < 3; ++c) {
                        out[r * 3 + c] = a[r * 3 + 0] * b[0 * 3 + c]
                                       + a[r * 3 + 1] * b[1 * 3 + c]
                                       + a[r * 3 + 2] * b[2 * 3 + c];
                    }
                }
            };
            auto applyXf = [](const float m[9], const float t[3], const Vec3& v) -> Vec3 {
                // Row-vector transform: v' = v * m + t
                return {
                    v.x*m[0] + v.y*m[3] + v.z*m[6] + t[0],
                    v.x*m[1] + v.y*m[4] + v.z*m[7] + t[1],
                    v.x*m[2] + v.y*m[5] + v.z*m[8] + t[2]
                };
            };

            std::vector<bool> transformed(nv, false);
            auto walkNode = [&](auto& self, int32_t idx, const float pm[9], const float pt[3]) -> void {
                while (idx >= 0 && static_cast<size_t>(idx) < nsub) {
                    const SceneNode& n = nodes[idx];
                    float wm[9];
                    matMul3(n.m, pm, wm);
                    Vec3 wtv = applyXf(pm, pt, {n.t[0], n.t[1], n.t[2]});
                    float wt[3] = {wtv.x, wtv.y, wtv.z};

                    if (n.subIdx >= 0 && static_cast<size_t>(n.subIdx) < nsub) {
                        const SubEntry& s = subs[n.subIdx];
                        for (uint32_t vi = s.vb; vi < s.vb + s.vc; ++vi) {
                            if (!transformed[vi]) {
                                rawVerts[vi] = applyXf(wm, wt, rawVerts[vi]);
                                transformed[vi] = true;
                            }
                        }
                    }
                    if (n.child >= 0) self(self, n.child, wm, wt);
                    idx = n.sib;
                }
            };

            const float ident[9] = {1,0,0, 0,1,0, 0,0,1};
            const float zero[3]  = {0,0,0};
            walkNode(walkNode, 0, ident, zero);
        }
    }

    // Flip Y from Krisalis Y-down to standard Y-up
    if (flipY) {
        for (Vec3& v : rawVerts) v.y = -v.y;
    }

    // Parse optional FMP materials/UVs
    struct FmpUv {
        uint32_t texId;
        uint32_t flags;
        float u0, v0, u1, v1, u2, v2;
    };
    std::vector<FmpUv> fmpUvs;
    std::vector<uint32_t> faceUvIdx;
    if (fmpData.size() >= 24) {
        uint32_t offUv = 0, offFm = 0, numUv = 0;
        std::memcpy(&offUv, fmpData.data() + 12, 4);
        std::memcpy(&offFm, fmpData.data() + 16, 4);
        std::memcpy(&numUv, fmpData.data() + 20, 4);
        if (offUv + numUv * 32 <= fmpData.size()) {
            fmpUvs.resize(numUv);
            for (uint32_t i = 0; i < numUv; ++i) {
                const uint8_t* p = fmpData.data() + offUv + i * 32;
                std::memcpy(&fmpUvs[i].texId, p + 0, 4);
                std::memcpy(&fmpUvs[i].flags, p + 4, 4);
                std::memcpy(&fmpUvs[i].u0,    p + 8, 4);
                std::memcpy(&fmpUvs[i].v0,    p + 12, 4);
                std::memcpy(&fmpUvs[i].u1,    p + 16, 4);
                std::memcpy(&fmpUvs[i].v1,    p + 20, 4);
                std::memcpy(&fmpUvs[i].u2,    p + 24, 4);
                std::memcpy(&fmpUvs[i].v2,    p + 28, 4);
            }
        }
        if (offFm + nf * 4 <= fmpData.size()) {
            faceUvIdx.resize(nf);
            std::memcpy(faceUvIdx.data(), fmpData.data() + offFm, nf * 4);
        }
    }

    // Group faces by (texId, alphaKey, singleSidedCutout) for clean D3D11 draw batches
    std::unordered_map<uint64_t, std::vector<uint32_t>> groupedFaces;
    for (uint32_t fi = 0; fi < nf; ++fi) {
        uint32_t texId = 0xFFFFFFFFu;
        uint32_t flags = 0;
        if (fi < faceUvIdx.size() && faceUvIdx[fi] < fmpUvs.size()) {
            texId = fmpUvs[faceUvIdx[fi]].texId;
            flags = fmpUvs[faceUvIdx[fi]].flags;
        }
        uint64_t ak = (flags & 0x8000u) ? 1ull : 0ull;
        uint64_t cb = ((flags & 0x8000u) && !(flags & 0x0200u)) ? 1ull : 0ull;
        uint64_t key = (static_cast<uint64_t>(texId) << 2) | (ak << 1) | cb;
        groupedFaces[key].push_back(fi);
    }

    out.vertices.clear();
    out.indices.clear();
    out.batches.clear();
    out.vertices.reserve(nf * 3);
    out.indices.reserve(nf * 3);

    Vec3 bmin{ 1e30f,  1e30f,  1e30f};
    Vec3 bmax{-1e30f, -1e30f, -1e30f};

    for (auto& [key, faces] : groupedFaces) {
        SubmeshBatch batch;
        batch.texId = static_cast<uint32_t>(key >> 2);
        batch.alphaKey = ((key >> 1) & 1ull) != 0;
        batch.cullBack = (key & 1ull) != 0;
        batch.startIndex = static_cast<uint32_t>(out.indices.size());

        for (uint32_t fi : faces) {
            uint32_t i0, i1, i2;
            std::memcpy(&i0, mshData.data() + fOff + fi * 16 + 0, 4);
            std::memcpy(&i1, mshData.data() + fOff + fi * 16 + 4, 4);
            std::memcpy(&i2, mshData.data() + fOff + fi * 16 + 8, 4);

            uint32_t base = faceVertBase[fi];
            uint32_t v0 = base + i0;
            uint32_t v1 = base + i1;
            uint32_t v2 = base + i2;
            if (v0 >= nv || v1 >= nv || v2 >= nv) continue;

            // Flipping Y reverses triangle winding
            if (flipY) std::swap(v1, v2);

            Vec3 p0 = rawVerts[v0];
            Vec3 p1 = rawVerts[v1];
            Vec3 p2 = rawVerts[v2];
            Vec3 n = computeFaceNormal(p0, p1, p2);

            float u0 = 0, vt0 = 0, u1 = 0, vt1 = 0, u2 = 0, vt2 = 0;
            if (fi < faceUvIdx.size() && faceUvIdx[fi] < fmpUvs.size()) {
                const FmpUv& uv = fmpUvs[faceUvIdx[fi]];
                u0 = uv.u0; vt0 = uv.v0;
                if (flipY) {
                    u1 = uv.u2; vt1 = uv.v2;
                    u2 = uv.u1; vt2 = uv.v1;
                } else {
                    u1 = uv.u1; vt1 = uv.v1;
                    u2 = uv.u2; vt2 = uv.v2;
                }
            }

            auto updateBounds = [&](const Vec3& p) {
                bmin.x = std::min(bmin.x, p.x); bmin.y = std::min(bmin.y, p.y); bmin.z = std::min(bmin.z, p.z);
                bmax.x = std::max(bmax.x, p.x); bmax.y = std::max(bmax.y, p.y); bmax.z = std::max(bmax.z, p.z);
            };
            updateBounds(p0); updateBounds(p1); updateBounds(p2);

            uint32_t baseOut = static_cast<uint32_t>(out.vertices.size());
            out.vertices.push_back({p0.x, p0.y, p0.z, n.x, n.y, n.z, u0, vt0});
            out.vertices.push_back({p1.x, p1.y, p1.z, n.x, n.y, n.z, u1, vt1});
            out.vertices.push_back({p2.x, p2.y, p2.z, n.x, n.y, n.z, u2, vt2});
            out.indices.push_back(baseOut + 0);
            out.indices.push_back(baseOut + 1);
            out.indices.push_back(baseOut + 2);
        }

        batch.indexCount = static_cast<uint32_t>(out.indices.size()) - batch.startIndex;
        if (batch.indexCount > 0) {
            out.batches.push_back(batch);
        }
    }

    out.boundsMin = bmin;
    out.boundsMax = bmax;
    out.center = {(bmin.x + bmax.x) * 0.5f, (bmin.y + bmax.y) * 0.5f, (bmin.z + bmax.z) * 0.5f};
    float dx = bmax.x - bmin.x, dy = bmax.y - bmin.y, dz = bmax.z - bmin.z;
    out.radius = 0.5f * std::sqrt(dx * dx + dy * dy + dz * dz);
    if (out.radius < 1.0f) out.radius = 1.0f;
    return !out.indices.empty();
}

} // namespace lc
