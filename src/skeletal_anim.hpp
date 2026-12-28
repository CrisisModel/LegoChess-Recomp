#pragma once

#include <d3d11.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "krisalis_mesh.hpp"

namespace lc {

struct SkelSceneNode {
    int32_t subIdx = -1;
    int32_t child  = -1;
    int32_t sib    = -1;
    float m[9] = {1,0,0, 0,1,0, 0,0,1};
    float t[3] = {0,0,0};
};

struct SkelSubmeshGpu {
    Microsoft::WRL::ComPtr<ID3D11Buffer> vb;
    Microsoft::WRL::ComPtr<ID3D11Buffer> ib;
    std::vector<SubmeshBatch> batches;
};

struct AniClip {
    uint32_t numFrames = 0;
    std::vector<uint32_t> frameNodeOffsets;
    std::vector<uint8_t> aniBytes;

    bool valid() const { return numFrames > 0 && !frameNodeOffsets.empty(); }

    bool load(const std::vector<uint8_t>& data) {
        numFrames = 0;
        frameNodeOffsets.clear();
        aniBytes.clear();
        if (data.size() < 32) return false;

        uint32_t ver = 0, anf = 0, hdrOff = 0;
        std::memcpy(&ver,    data.data() + 0, 4);
        std::memcpy(&anf,    data.data() + 4, 4);
        std::memcpy(&hdrOff, data.data() + 8, 4);
        if (anf == 0 || hdrOff + anf * 20 > data.size()) return false;

        numFrames = anf;
        frameNodeOffsets.resize(anf);
        for (uint32_t i = 0; i < anf; ++i) {
            std::memcpy(&frameNodeOffsets[i], data.data() + hdrOff + i * 20, 4);
        }
        aniBytes = data;
        return true;
    }

    // Evaluates hierarchical 3x4 submesh transforms in Krisalis Y-down space at fractional frameFloat.
    // Smoothly interpolates between adjacent keyframes when loop/in-bounds so 60+ Hz monitors look silky.
    void evalFrame(
        float frameFloat,
        bool loop,
        uint32_t nsub,
        std::vector<std::array<float, 12>>& outWorld3x4,
        std::vector<bool>& outValid) const
    {
        outWorld3x4.assign(nsub, {1,0,0, 0,1,0, 0,0,1, 0,0,0});
        outValid.assign(nsub, false);
        if (nsub == 0 || frameNodeOffsets.empty()) return;

        uint32_t f0 = 0, f1 = 0;
        float frac = 0.0f;
        if (numFrames == 1) {
            f0 = f1 = 0;
            frac = 0.0f;
        } else if (loop) {
            float wrapped = std::fmod(frameFloat, static_cast<float>(numFrames));
            if (wrapped < 0.0f) wrapped += static_cast<float>(numFrames);
            f0 = static_cast<uint32_t>(wrapped) % numFrames;
            f1 = (f0 + 1) % numFrames;
            frac = wrapped - std::floor(wrapped);
        } else {
            float clamped = std::clamp(frameFloat, 0.0f, static_cast<float>(numFrames - 1));
            f0 = static_cast<uint32_t>(clamped);
            f1 = std::min(f0 + 1, numFrames - 1);
            frac = clamped - std::floor(clamped);
        }

        uint32_t off0 = frameNodeOffsets[f0];
        uint32_t off1 = frameNodeOffsets[f1];
        if (off0 + nsub * 60 > aniBytes.size()) return;
        bool canBlend = (f0 != f1) && (frac > 1e-4f) && (off1 + nsub * 60 <= aniBytes.size());

        std::vector<SkelSceneNode> nodes(nsub);
        for (uint32_t i = 0; i < nsub; ++i) {
            const uint8_t* p0 = aniBytes.data() + off0 + i * 60;
            SkelSceneNode& n = nodes[i];
            std::memcpy(&n.subIdx, p0 + 0,  4);
            std::memcpy(&n.child,  p0 + 4,  4);
            std::memcpy(&n.sib,    p0 + 8,  4);
            std::memcpy(n.m,       p0 + 12, 36);
            std::memcpy(n.t,       p0 + 48, 12);

            if (canBlend) {
                const uint8_t* p1 = aniBytes.data() + off1 + i * 60;
                int32_t sub1 = -1;
                std::memcpy(&sub1, p1 + 0, 4);
                if (sub1 == n.subIdx) {
                    float m1[9], t1[3];
                    std::memcpy(m1, p1 + 12, 36);
                    std::memcpy(t1, p1 + 48, 12);

                    // Guard against sudden 180-deg flip or wrap jump
                    float d0 = n.m[0]*m1[0] + n.m[1]*m1[1] + n.m[2]*m1[2];
                    float d1 = n.m[3]*m1[3] + n.m[4]*m1[4] + n.m[5]*m1[5];
                    float d2 = n.m[6]*m1[6] + n.m[7]*m1[7] + n.m[8]*m1[8];
                    if (d0 > 0.0f && d1 > 0.0f && d2 > 0.0f) {
                        for (int r = 0; r < 3; ++r) {
                            float l0 = std::sqrt(n.m[r*3+0]*n.m[r*3+0] + n.m[r*3+1]*n.m[r*3+1] + n.m[r*3+2]*n.m[r*3+2]);
                            float l1 = std::sqrt(m1[r*3+0]*m1[r*3+0] + m1[r*3+1]*m1[r*3+1] + m1[r*3+2]*m1[r*3+2]);
                            float targetLen = l0 * (1.0f - frac) + l1 * frac;
                            float rx = n.m[r*3+0] * (1.0f - frac) + m1[r*3+0] * frac;
                            float ry = n.m[r*3+1] * (1.0f - frac) + m1[r*3+1] * frac;
                            float rz = n.m[r*3+2] * (1.0f - frac) + m1[r*3+2] * frac;
                            float curLen = std::sqrt(rx*rx + ry*ry + rz*rz);
                            if (curLen > 1e-5f && targetLen > 1e-5f) {
                                float sc = targetLen / curLen;
                                n.m[r*3+0] = rx * sc;
                                n.m[r*3+1] = ry * sc;
                                n.m[r*3+2] = rz * sc;
                            }
                        }
                        for (int k = 0; k < 3; ++k) {
                            n.t[k] = n.t[k] * (1.0f - frac) + t1[k] * frac;
                        }
                    }
                }
            }
        }

        auto matMul3 = [](const float a[9], const float b[9], float out[9]) {
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c)
                    out[r*3+c] = a[r*3+0]*b[0*3+c] + a[r*3+1]*b[1*3+c] + a[r*3+2]*b[2*3+c];
        };
        auto applyRow = [](const float m[9], const float t[3], const float v[3], float out[3]) {
            out[0] = v[0]*m[0] + v[1]*m[3] + v[2]*m[6] + t[0];
            out[1] = v[0]*m[1] + v[1]*m[4] + v[2]*m[7] + t[1];
            out[2] = v[0]*m[2] + v[1]*m[5] + v[2]*m[8] + t[2];
        };

        auto walk = [&](auto& self, int32_t idx, const float pm[9], const float pt[3]) -> void {
            int guard = 0;
            while (idx >= 0 && static_cast<uint32_t>(idx) < nsub && guard++ < 512) {
                const SkelSceneNode& n = nodes[idx];
                float wm[9], wt[3];
                matMul3(n.m, pm, wm);
                applyRow(pm, pt, n.t, wt);
                if (n.subIdx >= 0 && static_cast<uint32_t>(n.subIdx) < nsub) {
                    auto& dst = outWorld3x4[n.subIdx];
                    for (int k = 0; k < 9; ++k) dst[k] = wm[k];
                    dst[9] = wt[0]; dst[10] = wt[1]; dst[11] = wt[2];
                    outValid[n.subIdx] = true;
                }
                if (n.child >= 0) self(self, n.child, wm, wt);
                idx = n.sib;
            }
        };

        const float ident[9] = {1,0,0, 0,1,0, 0,0,1};
        const float zero[3]  = {0,0,0};
        walk(walk, 0, ident, zero);
    }
};

struct SkeletalMesh {
    std::vector<SkelSubmeshGpu> submeshes;
    std::unordered_map<uint32_t, Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> textures;
    uint32_t nsub = 0;

    bool valid() const { return nsub > 0 && !submeshes.empty(); }

    bool build(
        const std::vector<uint8_t>& mshData,
        const std::vector<uint8_t>& fmpData,
        const LocData& loc,
        ID3D11Device* dev,
        const std::function<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>(const std::string&, uint32_t)>& texLoader)
    {
        submeshes.clear();
        textures.clear();
        nsub = 0;
        if (mshData.size() < 0x48) return false;

        uint32_t nv = 0, nf = 0, vOff = 0, fOff = 0, tOff = 0;
        std::memcpy(&nv,   mshData.data() + 0x14, 4);
        std::memcpy(&nf,   mshData.data() + 0x18, 4);
        std::memcpy(&vOff, mshData.data() + 0x20, 4);
        std::memcpy(&fOff, mshData.data() + 0x24, 4);
        std::memcpy(&tOff, mshData.data() + 0x3C, 4);
        if (nv == 0 || nf == 0 || vOff + nv*12 > mshData.size() || fOff + nf*16 > mshData.size()) return false;

        struct SubInfo { uint32_t vb, vc, fb, fc; };
        std::vector<SubInfo> subs;
        if (tOff > 0 && tOff + 36 <= mshData.size()) {
            uint32_t cur = tOff;
            while (cur + 36 <= mshData.size()) {
                uint32_t vb, vc, fb, fc;
                std::memcpy(&vb, mshData.data() + cur + 0,  4);
                std::memcpy(&vc, mshData.data() + cur + 4,  4);
                std::memcpy(&fb, mshData.data() + cur + 8,  4);
                std::memcpy(&fc, mshData.data() + cur + 12, 4);
                if (vb > nv || vc > nv || fb > nf || fc > nf || vb+vc > nv || fb+fc > nf) break;
                subs.push_back({vb, vc, fb, fc});
                cur += 36;
            }
        }
        if (subs.empty()) subs.push_back({0, nv, 0, nf});
        nsub = static_cast<uint32_t>(subs.size());

        std::vector<Vec3> rawVerts(nv);
        for (uint32_t i = 0; i < nv; ++i) {
            std::memcpy(&rawVerts[i].x, mshData.data() + vOff + i*12 + 0, 4);
            std::memcpy(&rawVerts[i].y, mshData.data() + vOff + i*12 + 4, 4);
            std::memcpy(&rawVerts[i].z, mshData.data() + vOff + i*12 + 8, 4);
        }

        struct FmpUv { uint32_t texId, flags; float u0, v0, u1, v1, u2, v2; };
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
                    std::memcpy(&fmpUvs[i].texId, p + 0,  4);
                    std::memcpy(&fmpUvs[i].flags, p + 4,  4);
                    std::memcpy(&fmpUvs[i].u0,    p + 8,  4);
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

        auto ensureTex = [&](uint32_t texId) {
            if (texId == 0xFFFFFFFFu || textures.count(texId)) return;
            if (!loc.prefix.empty() && texId >= loc.baseTexId) {
                uint32_t tcaIdx = texId - loc.baseTexId;
                char fn[128];
                std::snprintf(fn, sizeof(fn), "%s%04u.bmp", loc.prefix.c_str(), tcaIdx);
                if (auto srv = texLoader(fn, tcaIdx)) textures[texId] = srv;
            }
        };

        submeshes.resize(subs.size());
        for (size_t si = 0; si < subs.size(); ++si) {
            const SubInfo& s = subs[si];
            if (s.fc == 0) continue;

            std::unordered_map<uint64_t, std::vector<uint32_t>> grouped;
            for (uint32_t fi = s.fb; fi < s.fb + s.fc; ++fi) {
                uint32_t tid = 0xFFFFFFFFu, fl = 0;
                if (fi < faceUvIdx.size() && faceUvIdx[fi] < fmpUvs.size()) {
                    tid = fmpUvs[faceUvIdx[fi]].texId;
                    fl  = fmpUvs[faceUvIdx[fi]].flags;
                }
                uint64_t ak = (fl & 0x8000u) ? 1ull : 0ull;
                uint64_t cb = ((fl & 0x8000u) && !(fl & 0x0200u)) ? 1ull : 0ull;
                uint64_t key = (static_cast<uint64_t>(tid) << 2) | (ak << 1) | cb;
                grouped[key].push_back(fi);
            }

            std::vector<VertexPNU> verts;
            std::vector<uint32_t> indices;
            SkelSubmeshGpu& gpu = submeshes[si];
            for (auto& [key, flist] : grouped) {
                SubmeshBatch b;
                b.texId = static_cast<uint32_t>(key >> 2);
                b.alphaKey = ((key >> 1) & 1ull) != 0;
                b.cullBack = (key & 1ull) != 0;
                b.startIndex = static_cast<uint32_t>(indices.size());
                ensureTex(b.texId);

                for (uint32_t fi : flist) {
                    uint32_t i0, i1, i2;
                    std::memcpy(&i0, mshData.data() + fOff + fi*16 + 0, 4);
                    std::memcpy(&i1, mshData.data() + fOff + fi*16 + 4, 4);
                    std::memcpy(&i2, mshData.data() + fOff + fi*16 + 8, 4);
                    uint32_t v0 = s.vb + i0, v1 = s.vb + i1, v2 = s.vb + i2;
                    if (v0 >= nv || v1 >= nv || v2 >= nv) continue;

                    Vec3 p0 = rawVerts[v0], p1 = rawVerts[v1], p2 = rawVerts[v2];
                    Vec3 n = computeFaceNormal(p0, p2, p1);
                    float u0 = 0, vt0 = 0, u1 = 0, vt1 = 0, u2 = 0, vt2 = 0;
                    if (fi < faceUvIdx.size() && faceUvIdx[fi] < fmpUvs.size()) {
                        const FmpUv& uv = fmpUvs[faceUvIdx[fi]];
                        u0 = uv.u0; vt0 = uv.v0;
                        u1 = uv.u1; vt1 = uv.v1;
                        u2 = uv.u2; vt2 = uv.v2;
                    }
                    uint32_t bo = static_cast<uint32_t>(verts.size());
                    verts.push_back({p0.x, p0.y, p0.z, n.x, n.y, n.z, u0, vt0});
                    verts.push_back({p1.x, p1.y, p1.z, n.x, n.y, n.z, u1, vt1});
                    verts.push_back({p2.x, p2.y, p2.z, n.x, n.y, n.z, u2, vt2});
                    indices.push_back(bo + 0);
                    indices.push_back(bo + 1);
                    indices.push_back(bo + 2);
                }
                b.indexCount = static_cast<uint32_t>(indices.size()) - b.startIndex;
                if (b.indexCount > 0) gpu.batches.push_back(b);
            }
            if (!indices.empty()) {
                D3D11_BUFFER_DESC vbd{static_cast<UINT>(verts.size()*sizeof(VertexPNU)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
                D3D11_SUBRESOURCE_DATA vi{verts.data(), 0, 0};
                D3D11_BUFFER_DESC ibd{static_cast<UINT>(indices.size()*sizeof(uint32_t)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0};
                D3D11_SUBRESOURCE_DATA ii{indices.data(), 0, 0};
                dev->CreateBuffer(&vbd, &vi, &gpu.vb);
                dev->CreateBuffer(&ibd, &ii, &gpu.ib);
            }
        }
        return true;
    }
};

} // namespace lc
