#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

namespace lc {

struct AniPosFrame {
    uint32_t offset = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;
};

struct AniMatFrame {
    uint32_t frame = 0;
    float m[3][3] = {{1,0,0},{0,1,0},{0,0,1}};
    float tx = 0.0f, ty = 0.0f, tz = 0.0f;
};

struct AniData {
    uint32_t version = 0;
    uint32_t numFrames = 0;
    std::vector<AniPosFrame> posFrames;
    std::vector<AniMatFrame> matFrames;
};

inline bool loadKrisalisAni(const std::vector<uint8_t>& data, AniData& out) {
    if (data.size() < 16) return false;
    uint32_t hdrOff = 0, off2 = 0;
    std::memcpy(&out.version,   data.data() + 0,  4);
    std::memcpy(&out.numFrames, data.data() + 4,  4);
    std::memcpy(&hdrOff,        data.data() + 8,  4);
    std::memcpy(&off2,          data.data() + 12, 4);

    if (out.numFrames == 0 || hdrOff >= data.size()) return false;

    out.posFrames.clear();
    out.matFrames.clear();

    // Parse 20-byte per-frame position/vector track
    uint32_t maxPos = static_cast<uint32_t>((data.size() - hdrOff) / 20);
    if (off2 > hdrOff && off2 <= data.size()) {
        maxPos = static_cast<uint32_t>((off2 - hdrOff) / 20);
    }
    uint32_t count = (out.numFrames < maxPos) ? out.numFrames : maxPos;
    out.posFrames.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* p = data.data() + hdrOff + i * 20;
        AniPosFrame f{};
        std::memcpy(&f.offset, p + 0,  4);
        std::memcpy(&f.x,      p + 4,  4);
        std::memcpy(&f.y,      p + 8,  4);
        std::memcpy(&f.z,      p + 12, 4);
        std::memcpy(&f.w,      p + 16, 4);
        out.posFrames.push_back(f);
    }

    // Parse optional 60-byte transform matrix track starting at off2
    if (off2 >= hdrOff && off2 + 60 <= data.size()) {
        size_t rem = data.size() - off2;
        size_t nMat = rem / 60;
        out.matFrames.reserve(nMat);
        for (size_t i = 0; i < nMat; ++i) {
            const uint8_t* p = data.data() + off2 + i * 60;
            AniMatFrame mf{};
            std::memcpy(&mf.frame, p + 0, 4);
            std::memcpy(mf.m,      p + 12, 36);
            std::memcpy(&mf.tx,    p + 48, 4);
            std::memcpy(&mf.ty,    p + 52, 4);
            std::memcpy(&mf.tz,    p + 56, 4);
            out.matFrames.push_back(mf);
        }
    }

    return !out.posFrames.empty();
}

} // namespace lc
