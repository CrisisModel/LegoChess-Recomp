#pragma once

#include <windows.h>
#include <mmsystem.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "res_archive.hpp"
#include "krisalis_mesh.hpp"

namespace lc {

struct CutCamFrame {
    float focal = 900.0f;
    float roll = 0.0f;
    float ex = 0, ey = 0, ez = 0;
    float tx = 0, ty = 0, tz = 0;
};

struct CutSceneNode {
    int32_t subIdx = -1;
    int32_t child = -1;
    int32_t sib = -1;
    float m[9] = {1,0,0, 0,1,0, 0,0,1};
    float t[3] = {0,0,0};
};

struct CutSubmeshGpu {
    Microsoft::WRL::ComPtr<ID3D11Buffer> vb;
    Microsoft::WRL::ComPtr<ID3D11Buffer> ib;
    std::vector<SubmeshBatch> batches;
};

struct CutStaticObj {
    Microsoft::WRL::ComPtr<ID3D11Buffer> vb;
    Microsoft::WRL::ComPtr<ID3D11Buffer> ib;
    std::vector<SubmeshBatch> batches;
};

struct CutAnimObj {
    std::vector<CutSubmeshGpu> submeshes;
    uint32_t nsub = 0;
    uint32_t numFrames = 0;
    std::vector<uint32_t> frameNodeOffsets;
    std::vector<uint8_t> aniBytes;
};

class CutscenePlayer {
public:
    bool active = false;
    std::string name;
    uint32_t numFrames = 0;
    float frameFloat = 0.0f;
    int lastTriggeredFrame = -1;
    float fps = 30.0f;

    struct SfxEvent {
        uint8_t sid = 0;
        uint8_t action = 0; // 0x01=stop, 0x02=play once, 0x03=loop
        uint8_t volume = 255;
    };

    std::unordered_map<uint32_t, Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> textures;
    std::vector<CutStaticObj> staticObjs;
    std::vector<CutAnimObj> animObjs;
    std::vector<CutCamFrame> camFrames;
    std::vector<SfxEvent> frameSfx;
    std::unordered_map<uint8_t, std::wstring> sfxPaths;
    std::vector<uint8_t> openSfxAliases;

    void stop() {
        stopAllSfx();
        active = false;
        staticObjs.clear();
        animObjs.clear();
        textures.clear();
        camFrames.clear();
        frameSfx.clear();
        sfxPaths.clear();
        numFrames = 0;
        frameFloat = 0.0f;
        lastTriggeredFrame = -1;
    }

    bool load(
        const ResArchive& res,
        const std::string& folder, // e.g. "pirates/pawnvpawn"
        const std::string& gameRoot,
        ID3D11Device* dev,
        const std::function<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>(const std::vector<uint8_t>&, const LocData&, uint32_t)>& bmpToSrv,
        bool blueWins = true)
    {
        stop();
        name = folder;

        // 1. Read cut.cam
        std::vector<uint8_t> camData;
        if (!res.readFile(folder + "/cut.cam", camData) || camData.size() < 36) return false;
        std::memcpy(&numFrames, camData.data(), 4);
        uint32_t maxCam = static_cast<uint32_t>((camData.size() - 4) / 32);
        numFrames = std::min(numFrames, maxCam);
        if (numFrames == 0) return false;
        camFrames.resize(numFrames);
        for (uint32_t i = 0; i < numFrames; ++i) {
            const uint8_t* p = camData.data() + 4 + i * 32;
            std::memcpy(&camFrames[i].focal, p + 0,  4);
            std::memcpy(&camFrames[i].roll,  p + 4,  4);
            std::memcpy(&camFrames[i].ex,    p + 8,  4);
            std::memcpy(&camFrames[i].ey,    p + 12, 4);
            std::memcpy(&camFrames[i].ez,    p + 16, 4);
            std::memcpy(&camFrames[i].tx,    p + 20, 4);
            std::memcpy(&camFrames[i].ty,    p + 24, 4);
            std::memcpy(&camFrames[i].tz,    p + 28, 4);
        }

        // 2. Read cut.loc & cache all referenced BMPs on demand
        LocData loc{};
        std::vector<uint8_t> locData;
        if (res.readFile(folder + "/cut.loc", locData)) {
            loadLoc(locData, loc);
        }
        // Auto-handle western/queenvrook where default/rev team polarity is inverted relative to the other 59 cutscenes
        std::string lowerFolder = folder;
        std::transform(lowerFolder.begin(), lowerFolder.end(), lowerFolder.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        bool useRev = (lowerFolder == "western/queenvrook") ? !blueWins : blueWins;

        auto ensureTex = [&](uint32_t texId) {
            if (texId == 0xFFFFFFFFu || textures.count(texId)) return;
            if (!loc.prefix.empty() && texId >= loc.baseTexId) {
                uint32_t tcaIdx = texId - loc.baseTexId;
                char fn[128];
                std::snprintf(fn, sizeof(fn), "%s%04u.bmp", loc.prefix.c_str(), tcaIdx);
                std::vector<uint8_t> bmp;
                // In LEGO Chess .res archives, <folder>/cut*.bmp normally has Red winning,
                // while <folder>/rev/cut*.bmp has the reversed team textures (Blue winning).
                bool got = false;
                if (useRev) got = res.readFile(folder + "/rev/" + fn, bmp);
                if (!got)   got = res.readFile(folder + "/" + fn, bmp);
                if (got) {
                    if (auto srv = bmpToSrv(bmp, loc, tcaIdx)) textures[texId] = srv;
                }
            }
        };

        // 3. Read cut.obj list
        std::vector<uint8_t> objListData;
        if (!res.readFile(folder + "/cut.obj", objListData)) return false;
        std::string objListStr(reinterpret_cast<const char*>(objListData.data()), objListData.size());
        std::istringstream iss(objListStr);
        std::string line;
        while (std::getline(iss, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
            if (line.empty()) continue;

            std::vector<uint8_t> mshData, fmpData, aniData;
            if (!res.readFile(folder + "/" + line + ".msh", mshData)) continue;
            res.readFile(folder + "/" + line + ".fmp", fmpData);
            bool hasAni = res.readFile(folder + "/" + line + ".ani", aniData) && aniData.size() >= 32;

            if (hasAni) {
                CutAnimObj ao;
                if (buildAnimObject(mshData, fmpData, aniData, dev, ensureTex, ao)) {
                    animObjs.push_back(std::move(ao));
                }
            } else {
                MeshData md;
                if (loadKrisalisMesh(mshData, fmpData, md, true)) {
                    CutStaticObj so;
                    D3D11_BUFFER_DESC vbd{static_cast<UINT>(md.vertices.size()*sizeof(VertexPNU)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
                    D3D11_SUBRESOURCE_DATA vi{md.vertices.data(), 0, 0};
                    D3D11_BUFFER_DESC ibd{static_cast<UINT>(md.indices.size()*sizeof(uint32_t)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0};
                    D3D11_SUBRESOURCE_DATA ii{md.indices.data(), 0, 0};
                    if (SUCCEEDED(dev->CreateBuffer(&vbd, &vi, &so.vb)) &&
                        SUCCEEDED(dev->CreateBuffer(&ibd, &ii, &so.ib))) {
                        for (const auto& b : md.batches) ensureTex(b.texId);
                        so.batches = std::move(md.batches);
                        staticObjs.push_back(std::move(so));
                    }
                }
            }
        }

        // 4. Read SFX.Pal & cut.sfx for synchronized cartoon audio
        loadSfx(res, folder, gameRoot);

        frameFloat = 0.0f;
        lastTriggeredFrame = -1;
        active = (!staticObjs.empty() || !animObjs.empty());
        return active;
    }

    bool update(float dt, bool soundEnabled) {
        if (!active) return false;
        int curFrame = static_cast<int>(frameFloat);
        if (soundEnabled && curFrame > lastTriggeredFrame) {
            int maxF = std::min(curFrame, static_cast<int>(frameSfx.size()) - 1);
            for (int f = lastTriggeredFrame + 1; f <= maxF; ++f) {
                const SfxEvent& ev = frameSfx[f];
                if (ev.sid == 0 || ev.action == 0) continue;
                wchar_t cmd[512];
                if (ev.action == 0x01) {
                    // Explicit STOP cue from cut.sfx
                    std::swprintf(cmd, 512, L"stop cut_sfx_%u", static_cast<unsigned>(ev.sid));
                    mciSendStringW(cmd, nullptr, 0, nullptr);
                } else if (ev.action == 0x02 || ev.action == 0x03) {
                    if (sfxPaths.count(ev.sid)) {
                        std::swprintf(cmd, 512, L"stop cut_sfx_%u", static_cast<unsigned>(ev.sid));
                        mciSendStringW(cmd, nullptr, 0, nullptr);
                        if (ev.action == 0x03) {
                            std::swprintf(cmd, 512, L"play cut_sfx_%u from 0 repeat", static_cast<unsigned>(ev.sid));
                        } else {
                            std::swprintf(cmd, 512, L"play cut_sfx_%u from 0", static_cast<unsigned>(ev.sid));
                        }
                        mciSendStringW(cmd, nullptr, 0, nullptr);
                    }
                }
            }
            lastTriggeredFrame = curFrame;
        }
        frameFloat += dt * fps;
        if (frameFloat >= static_cast<float>(numFrames - 1)) {
            stop();
            return false;
        }
        return true;
    }

    // Evaluates animated object's submesh transforms for current frame (in Krisalis Y-down row-vector space)
    static void evalAnimFrame(
        const CutAnimObj& ao,
        uint32_t frameIdx,
        std::vector<std::array<float, 12>>& outWorld3x4,
        std::vector<bool>& outValid)
    {
        outWorld3x4.assign(ao.nsub, {1,0,0, 0,1,0, 0,0,1, 0,0,0});
        outValid.assign(ao.nsub, false);
        if (ao.nsub == 0 || ao.frameNodeOffsets.empty()) return;

        uint32_t fi = std::min(frameIdx, static_cast<uint32_t>(ao.frameNodeOffsets.size() - 1));
        uint32_t nodeOff = ao.frameNodeOffsets[fi];
        if (nodeOff + ao.nsub * 60 > ao.aniBytes.size()) return;

        std::vector<CutSceneNode> nodes(ao.nsub);
        for (uint32_t i = 0; i < ao.nsub; ++i) {
            const uint8_t* p = ao.aniBytes.data() + nodeOff + i * 60;
            std::memcpy(&nodes[i].subIdx, p + 0,  4);
            std::memcpy(&nodes[i].child,  p + 4,  4);
            std::memcpy(&nodes[i].sib,    p + 8,  4);
            std::memcpy(nodes[i].m,       p + 12, 36);
            std::memcpy(nodes[i].t,       p + 48, 12);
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
            while (idx >= 0 && static_cast<uint32_t>(idx) < ao.nsub && guard++ < 512) {
                const CutSceneNode& n = nodes[idx];
                float wm[9], wt[3];
                matMul3(n.m, pm, wm);
                applyRow(pm, pt, n.t, wt);
                if (n.subIdx >= 0 && static_cast<uint32_t>(n.subIdx) < ao.nsub) {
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

private:
    void stopAllSfx() {
        wchar_t cmd[128];
        for (uint8_t sid : openSfxAliases) {
            std::swprintf(cmd, 128, L"stop cut_sfx_%u", static_cast<unsigned>(sid));
            mciSendStringW(cmd, nullptr, 0, nullptr);
            std::swprintf(cmd, 128, L"close cut_sfx_%u", static_cast<unsigned>(sid));
            mciSendStringW(cmd, nullptr, 0, nullptr);
        }
        openSfxAliases.clear();
    }

    void loadSfx(const ResArchive& res, const std::string& folder, const std::string& gameRoot) {
        stopAllSfx();
        std::vector<uint8_t> palData, sfxData;
        if (!res.readFile(folder + "/SFX.Pal", palData) || !res.readFile(folder + "/cut.sfx", sfxData)) return;

        // Index available wavs across sounds\hb, sounds\dw, sounds
        namespace fs = std::filesystem;
        std::unordered_map<std::string, std::wstring> wavIndex;
        auto scanDir = [&](const std::string& dir) {
            std::error_code ec;
            if (!fs::exists(dir, ec)) return;
            for (const auto& entry : fs::directory_iterator(dir, ec)) {
                if (!entry.is_regular_file(ec)) continue;
                std::string stem = entry.path().stem().string();
                std::string key;
                for (char c : stem) if (c != ' ') key.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
                wavIndex[key] = entry.path().wstring();
            }
        };
        scanDir(gameRoot + "\\sounds");
        scanDir(gameRoot + "\\sounds\\dw");
        scanDir(gameRoot + "\\sounds\\hb");

        size_t nPal = palData.size() / 39;
        for (size_t i = 0; i < nPal; ++i) {
            const uint8_t* p = palData.data() + i * 39;
            uint32_t sid = 0;
            std::memcpy(&sid, p, 4);
            char rawName[36] = {};
            std::memcpy(rawName, p + 4, 35);
            std::string key;
            for (char c : std::string(rawName)) {
                if (c != ' ' && c != '\t' && c != '\r' && c != '\n')
                    key.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
            }
            auto it = wavIndex.find(key);
            if (it != wavIndex.end()) {
                sfxPaths[static_cast<uint8_t>(sid & 0xFFu)] = it->second;
            }
        }

        size_t nSfx = sfxData.size() / 4;
        frameSfx.resize(nSfx);
        std::unordered_map<uint8_t, bool> needed;
        for (size_t i = 0; i < nSfx; ++i) {
            uint32_t v = 0;
            std::memcpy(&v, sfxData.data() + i * 4, 4);
            uint8_t sid = static_cast<uint8_t>(v & 0xFFu);
            uint8_t act = static_cast<uint8_t>((v >> 8) & 0xFFu);
            uint8_t vol = static_cast<uint8_t>((v >> 16) & 0xFFu);
            frameSfx[i] = {sid, act, vol};
            if (sid != 0 && (act == 0x02 || act == 0x03) && sfxPaths.count(sid)) {
                needed[sid] = true;
            }
        }

        // Pre-open each referenced WAV alias via MCI (supports MS-ADPCM + multi-voice mixing + instant stop)
        wchar_t cmd[768];
        for (const auto& [sid, _] : needed) {
            const auto& path = sfxPaths[sid];
            std::swprintf(cmd, 768, L"open \"%s\" type waveaudio alias cut_sfx_%u",
                          path.c_str(), static_cast<unsigned>(sid));
            if (mciSendStringW(cmd, nullptr, 0, nullptr) == 0) {
                openSfxAliases.push_back(sid);
            }
        }
    }

    template <typename EnsureTexFn>
    bool buildAnimObject(
        const std::vector<uint8_t>& mshData,
        const std::vector<uint8_t>& fmpData,
        const std::vector<uint8_t>& aniData,
        ID3D11Device* dev,
        EnsureTexFn& ensureTex,
        CutAnimObj& out)
    {
        if (mshData.size() < 0x48 || aniData.size() < 32) return false;
        uint32_t nv = 0, nf = 0, vOff = 0, fOff = 0, tOff = 0;
        std::memcpy(&nv,   mshData.data() + 0x14, 4);
        std::memcpy(&nf,   mshData.data() + 0x18, 4);
        std::memcpy(&vOff, mshData.data() + 0x20, 4);
        std::memcpy(&fOff, mshData.data() + 0x24, 4);
        std::memcpy(&tOff, mshData.data() + 0x3C, 4);
        if (nv == 0 || nf == 0 || vOff + nv*12 > mshData.size() || fOff + nf*16 > mshData.size()) return false;

        // Parse submesh table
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

        // Parse ANI frame table
        uint32_t ver = 0, anf = 0, hdrOff = 0;
        std::memcpy(&ver,    aniData.data() + 0, 4);
        std::memcpy(&anf,    aniData.data() + 4, 4);
        std::memcpy(&hdrOff, aniData.data() + 8, 4);
        if (anf == 0 || hdrOff + anf * 20 > aniData.size()) return false;

        out.nsub = static_cast<uint32_t>(subs.size());
        out.numFrames = anf;
        out.frameNodeOffsets.resize(anf);
        for (uint32_t i = 0; i < anf; ++i) {
            std::memcpy(&out.frameNodeOffsets[i], aniData.data() + hdrOff + i * 20, 4);
        }
        out.aniBytes = aniData;

        // Parse raw local vertices (Y-down Krisalis space; Y flip happens at render time via world matrix)
        std::vector<Vec3> rawVerts(nv);
        for (uint32_t i = 0; i < nv; ++i) {
            std::memcpy(&rawVerts[i].x, mshData.data() + vOff + i*12 + 0, 4);
            std::memcpy(&rawVerts[i].y, mshData.data() + vOff + i*12 + 4, 4);
            std::memcpy(&rawVerts[i].z, mshData.data() + vOff + i*12 + 8, 4);
        }

        // Parse FMP UVs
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

        // Build one GPU mesh per submesh
        out.submeshes.resize(subs.size());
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
            CutSubmeshGpu& gpu = out.submeshes[si];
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
                    // Reverse cross order so after Y-flip in world matrix, normal points outward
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
