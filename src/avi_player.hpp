#pragma once

#include <windows.h>
#include <vfw.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace lc {

enum class AdvisorAnim {
    Neutral = 0,
    Bored,   // Idle yawn / nap when player takes a while
    Sad,     // Lost a piece
    Shocked, // Put in check / checkmated
    Happy    // Captured a piece / won
};

struct AdvisorClipRanges {
    int boredStart = 0,   boredEnd = 39;
    int sadStart = 40,    sadEnd = 69;
    int shockStart = 70,  shockEnd = 109;
    int happyStart = 110, happyEnd = 152;
};

class AviOverlayPlayer {
public:
    bool active = false;
    uint32_t width = 0;
    uint32_t height = 0;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;

    AviOverlayPlayer() { AVIFileInit(); }
    ~AviOverlayPlayer() {
        close();
        AVIFileExit();
    }

    void close() {
        if (m_pgf) { AVIStreamGetFrameClose(m_pgf); m_pgf = nullptr; }
        if (m_stream) { AVIStreamRelease(m_stream); m_stream = nullptr; }
        if (m_file) { AVIFileRelease(m_file); m_file = nullptr; }
        active = false;
        m_numFrames = 0;
        m_frameFloat = 0.0f;
        m_lastUploaded = -1;
        m_playing = false;
        m_loop = false;
        m_curAnim = AdvisorAnim::Neutral;
    }

    bool open(const std::wstring& path, const AdvisorClipRanges& clips, ID3D11Device* dev, ID3D11DeviceContext* ctx) {
        close();
        m_clips = clips;

        if (AVIFileOpenW(&m_file, path.c_str(), OF_READ | OF_SHARE_DENY_NONE, nullptr) != 0) {
            return false;
        }
        if (AVIFileGetStream(m_file, &m_stream, streamtypeVIDEO, 0) != 0) {
            close();
            return false;
        }

        // Authentic LEGO Chess advisor playback speed (~12 FPS so reactions are expressive, not sped-up)
        m_fps = 12.0f;

        m_firstFrame = AVIStreamStart(m_stream);
        m_numFrames = AVIStreamLength(m_stream);
        if (m_numFrames <= 0) { close(); return false; }

        BITMAPINFOHEADER want{};
        want.biSize = sizeof(want);
        want.biPlanes = 1;
        want.biBitCount = 24;
        want.biCompression = BI_RGB;

        m_pgf = AVIStreamGetFrameOpen(m_stream, &want);
        if (!m_pgf) m_pgf = AVIStreamGetFrameOpen(m_stream, nullptr);
        if (!m_pgf) { close(); return false; }

        auto* bi = reinterpret_cast<BITMAPINFOHEADER*>(AVIStreamGetFrame(m_pgf, m_firstFrame));
        if (!bi || bi->biWidth <= 0 || bi->biHeight == 0) { close(); return false; }

        width = static_cast<uint32_t>(bi->biWidth);
        height = static_cast<uint32_t>(std::abs(bi->biHeight));
        m_rgba.assign(width * height * 4, 255);

        D3D11_TEXTURE2D_DESC td{};
        td.Width = width;
        td.Height = height;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DYNAMIC;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

        tex.Reset();
        srv.Reset();
        if (FAILED(dev->CreateTexture2D(&td, nullptr, &tex))) { close(); return false; }
        if (FAILED(dev->CreateShaderResourceView(tex.Get(), nullptr, &srv))) { close(); return false; }

        active = true;
        m_playing = false;
        m_loop = false;
        m_curAnim = AdvisorAnim::Neutral;
        m_frameFloat = 0.0f;
        m_lastUploaded = -1;
        uploadFrame(m_firstFrame, ctx);
        return true;
    }

    void playClip(AdvisorAnim anim, bool loop = false, ID3D11DeviceContext* ctx = nullptr) {
        if (!active || m_numFrames <= 0) return;
        m_curAnim = anim;
        m_loop = loop;
        if (anim == AdvisorAnim::Neutral) {
            m_playing = false;
            m_clipStart = 0;
            m_clipEnd = 0;
            m_frameFloat = 0.0f;
            if (ctx && m_lastUploaded != m_firstFrame) uploadFrame(m_firstFrame, ctx);
            return;
        }
        int s = 0, e = 0;
        switch (anim) {
            case AdvisorAnim::Bored:   s = m_clips.boredStart; e = m_clips.boredEnd; break;
            case AdvisorAnim::Sad:     s = m_clips.sadStart;   e = m_clips.sadEnd;   break;
            case AdvisorAnim::Shocked: s = m_clips.shockStart; e = m_clips.shockEnd; break;
            case AdvisorAnim::Happy:   s = m_clips.happyStart; e = m_clips.happyEnd; break;
            default: break;
        }
        int maxIdx = static_cast<int>(m_numFrames) - 1;
        m_clipStart = std::clamp(s, 0, maxIdx);
        m_clipEnd   = std::clamp(e, m_clipStart, maxIdx);
        m_frameFloat = static_cast<float>(m_clipStart);
        m_playing = true;
        if (ctx) uploadFrame(m_firstFrame + m_clipStart, ctx);
    }

    bool isPlaying() const { return m_playing; }
    AdvisorAnim currentAnim() const { return m_curAnim; }

    void update(float dt, ID3D11DeviceContext* ctx) {
        if (!active || !m_pgf || m_numFrames <= 0) return;
        if (!m_playing) {
            if (m_lastUploaded != m_firstFrame) uploadFrame(m_firstFrame, ctx);
            return;
        }

        m_frameFloat += dt * m_fps;
        if (m_frameFloat > static_cast<float>(m_clipEnd)) {
            if (m_loop) {
                m_frameFloat = static_cast<float>(m_clipStart);
            } else {
                // Reaction finished: return calmly to neutral attentive pose (frame 0)
                m_playing = false;
                m_curAnim = AdvisorAnim::Neutral;
                m_frameFloat = 0.0f;
                if (m_lastUploaded != m_firstFrame) uploadFrame(m_firstFrame, ctx);
                return;
            }
        }

        LONG fi = m_firstFrame + static_cast<LONG>(m_frameFloat);
        if (fi != m_lastUploaded) {
            uploadFrame(fi, ctx);
        }
    }

private:
    void uploadFrame(LONG frameIdx, ID3D11DeviceContext* ctx) {
        auto* bi = reinterpret_cast<BITMAPINFOHEADER*>(AVIStreamGetFrame(m_pgf, frameIdx));
        if (!bi) return;

        bool topDown = (bi->biHeight < 0);
        uint32_t w = static_cast<uint32_t>(bi->biWidth);
        uint32_t h = static_cast<uint32_t>(std::abs(bi->biHeight));
        if (w != width || h != height) return;

        const uint8_t* bits = reinterpret_cast<const uint8_t*>(bi) + bi->biSize + bi->biClrUsed * 4;
        if (bi->biBitCount == 24) {
            uint32_t stride = ((w * 3 + 3) / 4) * 4;
            for (uint32_t y = 0; y < h; ++y) {
                uint32_t sy = topDown ? y : (h - 1 - y);
                const uint8_t* srow = bits + sy * stride;
                uint8_t* drow = m_rgba.data() + y * w * 4;
                for (uint32_t x = 0; x < w; ++x) {
                    drow[x*4 + 0] = srow[x*3 + 2];
                    drow[x*4 + 1] = srow[x*3 + 1];
                    drow[x*4 + 2] = srow[x*3 + 0];
                    drow[x*4 + 3] = 255;
                }
            }
        } else if (bi->biBitCount == 16) {
            uint32_t stride = ((w * 2 + 3) / 4) * 4;
            for (uint32_t y = 0; y < h; ++y) {
                uint32_t sy = topDown ? y : (h - 1 - y);
                const uint8_t* srow = bits + sy * stride;
                uint8_t* drow = m_rgba.data() + y * w * 4;
                for (uint32_t x = 0; x < w; ++x) {
                    uint16_t px = 0;
                    std::memcpy(&px, srow + x * 2, 2);
                    drow[x*4 + 0] = static_cast<uint8_t>(((px >> 10) & 0x1F) * 255 / 31);
                    drow[x*4 + 1] = static_cast<uint8_t>(((px >> 5)  & 0x1F) * 255 / 31);
                    drow[x*4 + 2] = static_cast<uint8_t>(( px        & 0x1F) * 255 / 31);
                    drow[x*4 + 3] = 255;
                }
            }
        } else if (bi->biBitCount == 32) {
            uint32_t stride = w * 4;
            for (uint32_t y = 0; y < h; ++y) {
                uint32_t sy = topDown ? y : (h - 1 - y);
                const uint8_t* srow = bits + sy * stride;
                uint8_t* drow = m_rgba.data() + y * w * 4;
                for (uint32_t x = 0; x < w; ++x) {
                    drow[x*4 + 0] = srow[x*4 + 2];
                    drow[x*4 + 1] = srow[x*4 + 1];
                    drow[x*4 + 2] = srow[x*4 + 0];
                    drow[x*4 + 3] = 255;
                }
            }
        } else {
            return;
        }

        // Key out ONLY the exterior background via border-seeded flood-fill from the 4 edges.
        // Using flood-fill instead of a global color scan prevents grey-shaded interior pixels
        // (like the Sheriff's cowboy hat) from ever becoming transparent.
        int kr = m_rgba[0], kg = m_rgba[1], kb = m_rgba[2];
        auto matchesKey = [&](uint32_t idx) -> bool {
            const uint8_t* px = m_rgba.data() + idx * 4;
            return std::abs(static_cast<int>(px[0]) - kr) <= 10 &&
                   std::abs(static_cast<int>(px[1]) - kg) <= 10 &&
                   std::abs(static_cast<int>(px[2]) - kb) <= 10;
        };

        std::vector<uint8_t> visited(w * h, 0);
        std::vector<uint32_t> queue;
        queue.reserve(w * h);
        auto tryPush = [&](uint32_t x, uint32_t y) {
            uint32_t idx = y * w + x;
            if (!visited[idx] && matchesKey(idx)) {
                visited[idx] = 1;
                queue.push_back(idx);
            }
        };
        for (uint32_t x = 0; x < w; ++x) { tryPush(x, 0); tryPush(x, h - 1); }
        for (uint32_t y = 0; y < h; ++y) { tryPush(0, y); tryPush(w - 1, y); }

        for (size_t head = 0; head < queue.size(); ++head) {
            uint32_t idx = queue[head];
            m_rgba[idx * 4 + 3] = 0;
            uint32_t x = idx % w;
            uint32_t y = idx / w;
            if (x > 0)     tryPush(x - 1, y);
            if (x + 1 < w) tryPush(x + 1, y);
            if (y > 0)     tryPush(x, y - 1);
            if (y + 1 < h) tryPush(x, y + 1);
        }

        D3D11_MAPPED_SUBRESOURCE map{};
        if (SUCCEEDED(ctx->Map(tex.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
            for (uint32_t y = 0; y < h; ++y) {
                std::memcpy(reinterpret_cast<uint8_t*>(map.pData) + y * map.RowPitch,
                            m_rgba.data() + y * w * 4, w * 4);
            }
            ctx->Unmap(tex.Get(), 0);
            m_lastUploaded = frameIdx;
        }
    }

    PAVIFILE m_file = nullptr;
    PAVISTREAM m_stream = nullptr;
    PGETFRAME m_pgf = nullptr;
    LONG m_firstFrame = 0;
    LONG m_numFrames = 0;
    LONG m_lastUploaded = -1;
    float m_fps = 12.0f;
    float m_frameFloat = 0.0f;
    int m_clipStart = 0;
    int m_clipEnd = 0;
    bool m_playing = false;
    bool m_loop = false;
    AdvisorAnim m_curAnim = AdvisorAnim::Neutral;
    AdvisorClipRanges m_clips{};
    std::vector<uint8_t> m_rgba;
};

} // namespace lc
