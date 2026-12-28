#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <mmsystem.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "res_archive.hpp"
#include "krisalis_mesh.hpp"
#include "krisalis_ani.hpp"
#include "skeletal_anim.hpp"
#include "cutscene_player.hpp"
#include "midi_player.hpp"
#include "avi_player.hpp"
#include "tutorial_puzzles.hpp"
#include "gdi_text.hpp"
#include "profiles.hpp"
#include "chess_engine.hpp"

using Microsoft::WRL::ComPtr;

// ---------- Minimal Row-Major 4x4 Math ----------
struct Vec3f { float x, y, z; };
struct Vec4f { float x, y, z, w; };

struct Mat4 {
    float m[4][4] = {};

    static Mat4 identity() {
        Mat4 r{}; r.m[0][0] = r.m[1][1] = r.m[2][2] = r.m[3][3] = 1.0f; return r;
    }
    static Mat4 translation(float x, float y, float z) {
        Mat4 r = identity(); r.m[3][0] = x; r.m[3][1] = y; r.m[3][2] = z; return r;
    }
    static Mat4 scale(float x, float y, float z) {
        Mat4 r{}; r.m[0][0] = x; r.m[1][1] = y; r.m[2][2] = z; r.m[3][3] = 1.0f; return r;
    }
    static Mat4 rotationX(float rad) {
        Mat4 r = identity();
        float c = std::cos(rad), s = std::sin(rad);
        r.m[1][1] = c;  r.m[1][2] = s;
        r.m[2][1] = -s; r.m[2][2] = c;
        return r;
    }
    static Mat4 rotationZ(float rad) {
        Mat4 r = identity();
        float c = std::cos(rad), s = std::sin(rad);
        r.m[0][0] = c;  r.m[0][1] = s;
        r.m[1][0] = -s; r.m[1][1] = c;
        return r;
    }
    static Mat4 rotationY(float rad) {
        Mat4 r = identity();
        float c = std::cos(rad), s = std::sin(rad);
        r.m[0][0] = c;  r.m[0][2] = -s;
        r.m[2][0] = s;  r.m[2][2] = c;
        return r;
    }
    static Mat4 transpose(const Mat4& a) {
        Mat4 r{};
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                r.m[i][j] = a.m[j][i];
        return r;
    }
    static Mat4 mul(const Mat4& a, const Mat4& b) {
        Mat4 r{};
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                for (int k = 0; k < 4; ++k)
                    r.m[i][j] += a.m[i][k] * b.m[k][j];
        return r;
    }
    static Vec4f mulVec(const Vec4f& v, const Mat4& a) {
        return {
            v.x*a.m[0][0] + v.y*a.m[1][0] + v.z*a.m[2][0] + v.w*a.m[3][0],
            v.x*a.m[0][1] + v.y*a.m[1][1] + v.z*a.m[2][1] + v.w*a.m[3][1],
            v.x*a.m[0][2] + v.y*a.m[1][2] + v.z*a.m[2][2] + v.w*a.m[3][2],
            v.x*a.m[0][3] + v.y*a.m[1][3] + v.z*a.m[2][3] + v.w*a.m[3][3]
        };
    }
    static Mat4 lookAtLH(Vec3f eye, Vec3f at, Vec3f up) {
        auto sub = [](Vec3f a, Vec3f b) -> Vec3f { return {a.x-b.x, a.y-b.y, a.z-b.z}; };
        auto dot = [](Vec3f a, Vec3f b) -> float { return a.x*b.x + a.y*b.y + a.z*b.z; };
        auto cross = [](Vec3f a, Vec3f b) -> Vec3f {
            return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
        };
        auto norm = [](Vec3f v) -> Vec3f {
            float l = std::sqrt(v.x*v.x + v.y*v.y + v.z*v.z);
            return l > 1e-6f ? Vec3f{v.x/l, v.y/l, v.z/l} : Vec3f{0,0,1};
        };
        Vec3f zaxis = norm(sub(at, eye));
        Vec3f xaxis = norm(cross(up, zaxis));
        Vec3f yaxis = cross(zaxis, xaxis);
        Mat4 r = identity();
        r.m[0][0] = xaxis.x; r.m[0][1] = yaxis.x; r.m[0][2] = zaxis.x;
        r.m[1][0] = xaxis.y; r.m[1][1] = yaxis.y; r.m[1][2] = zaxis.y;
        r.m[2][0] = xaxis.z; r.m[2][1] = yaxis.z; r.m[2][2] = zaxis.z;
        r.m[3][0] = -dot(xaxis, eye);
        r.m[3][1] = -dot(yaxis, eye);
        r.m[3][2] = -dot(zaxis, eye);
        return r;
    }
    static Mat4 perspectiveFovLH(float fovY, float aspect, float zn, float zf) {
        float yScale = 1.0f / std::tan(fovY * 0.5f);
        float xScale = yScale / aspect;
        Mat4 r{};
        r.m[0][0] = xScale;
        r.m[1][1] = yScale;
        r.m[2][2] = zf / (zf - zn);
        r.m[2][3] = 1.0f;
        r.m[3][2] = (-zn * zf) / (zf - zn);
        return r;
    }
    static bool invert(const Mat4& src, Mat4& out) {
        float a[4][8];
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) {
                a[i][j] = src.m[i][j];
                a[i][j + 4] = (i == j) ? 1.0f : 0.0f;
            }
        }
        for (int i = 0; i < 4; ++i) {
            int pivot = i;
            float maxVal = std::fabs(a[i][i]);
            for (int r = i + 1; r < 4; ++r) {
                float v = std::fabs(a[r][i]);
                if (v > maxVal) { maxVal = v; pivot = r; }
            }
            if (maxVal < 1e-8f) return false;
            if (pivot != i) {
                for (int j = 0; j < 8; ++j) std::swap(a[i][j], a[pivot][j]);
            }
            float div = a[i][i];
            for (int j = 0; j < 8; ++j) a[i][j] /= div;
            for (int r = 0; r < 4; ++r) {
                if (r == i) continue;
                float factor = a[r][i];
                for (int j = 0; j < 8; ++j) a[r][j] -= factor * a[i][j];
            }
        }
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                out.m[i][j] = a[i][j + 4];
        return true;
    }
};

// ---------- Shaders ----------
static const char* kShaderSrc = R"(
cbuffer FrameCB : register(b0) {
    float4x4 gWorldViewProj;
    float4x4 gWorld;
    float3   gLightDir;
    float    gUseTex;
    float4   gBaseColor;
    float3   gEyePos;
    float    gSpecular;
    float    gAlphaKey;
    float    gAmbient;
    float2   gPad;
};

Texture2D    gTex  : register(t0);
SamplerState gSamp : register(s0);

struct VSIn {
    float3 pos : POSITION;
    float3 nrm : NORMAL;
    float2 uv  : TEXCOORD0;
};

struct PSIn {
    float4 pos : SV_POSITION;
    float3 wpos: TEXCOORD1;
    float3 nrm : NORMAL;
    float2 uv  : TEXCOORD0;
};

PSIn VSMain(VSIn i) {
    PSIn o;
    o.pos = mul(float4(i.pos, 1.0f), gWorldViewProj);
    o.wpos = mul(float4(i.pos, 1.0f), gWorld).xyz;
    o.nrm = normalize(mul(float4(i.nrm, 0.0f), gWorld).xyz);
    o.uv  = i.uv;
    return o;
}

float4 PSMain(PSIn i) : SV_TARGET {
    float3 n = normalize(i.nrm);
    float3 l = normalize(-gLightDir);
    // Two-sided diffuse so CULL_NONE 1998 geometry never goes dark from flipped normals
    float ndl = abs(dot(n, l));
    float fill = abs(dot(n, normalize(float3(0.65f, 0.45f, 0.55f)))) * 0.22f;
    float4 texSample = gTex.Sample(gSamp, i.uv);
    if (gUseTex > 0.5f && gAlphaKey > 0.5f && texSample.a < 0.5f) {
        discard;
    }
    float3 albedo = gUseTex > 0.5f ? texSample.rgb * gBaseColor.rgb : gBaseColor.rgb;
    float amb = gAmbient > 0.01f ? gAmbient : 0.56f;
    float diffuseScale = saturate(amb + (1.0f - amb) * ndl + fill * (1.0f - amb));
    float3 lit = albedo * diffuseScale;
    float3 v = normalize(gEyePos - i.wpos);
    float3 h = normalize(l + v);
    float spec = pow(saturate(dot(n, h)), 36.0f) * gSpecular;
    float outAlpha = (gUseTex > 0.5f) ? (texSample.a * gBaseColor.a) : gBaseColor.a;
    return float4(saturate(lit + spec), outAlpha);
}

// 2D screen-space overlay shader for in-window Advisor AVI portrait
struct OvlVSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

OvlVSOut VSOvl(VSIn i) {
    OvlVSOut o;
    o.pos = mul(float4(i.pos, 1.0f), gWorldViewProj);
    o.uv  = i.uv;
    return o;
}

float4 PSOvl(OvlVSOut i) : SV_TARGET {
    float4 smp = gUseTex > 0.5f ? gTex.Sample(gSamp, i.uv) : float4(1, 1, 1, 1);
    float a = smp.a * gBaseColor.a;
    if (a < 0.04f) discard;
    return float4(smp.rgb * gBaseColor.rgb, a);
}
)";

struct alignas(16) FrameCB {
    Mat4  worldViewProj;
    Mat4  world;
    Vec3f lightDir;
    float useTex;
    Vec4f baseColor;
    Vec3f eyePos;
    float specular;
    float alphaKey;
    float ambient;
    float pad[2];
};

struct GpuMesh {
    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    std::vector<lc::SubmeshBatch> batches;
    std::unordered_map<uint32_t, ComPtr<ID3D11ShaderResourceView>> textures;
    float minY = 0.0f;
    float maxY = 1.0f;
    Vec4f baseColor{1, 1, 1, 1};
};

struct MovePath {
    std::vector<Vec3f> pts;     // tile centers along the move path
    std::vector<float> cumDist; // cumulative arc length at each point
    std::vector<float> hopDist; // arc-length locations of occupied tiles to leap over (Knight)
    float totalLen = 0.0f;

    void finalize() {
        cumDist.clear();
        totalLen = 0.0f;
        if (pts.empty()) return;
        cumDist.push_back(0.0f);
        for (size_t i = 1; i < pts.size(); ++i) {
            float dx = pts[i].x - pts[i - 1].x;
            float dz = pts[i].z - pts[i - 1].z;
            totalLen += std::sqrt(dx * dx + dz * dz);
            cumDist.push_back(totalLen);
        }
    }
};

struct MoveAnim {
    bool active = false;
    int fromSq = -1;
    int toSq = -1;
    float elapsed = 0.0f;
    float duration = 0.26f;
    chess::Piece piece{};
    int rookFromSq = -1;
    int rookToSq = -1;
    bool isKnightJump = false;
    MovePath mainPath;
    MovePath rookPath;
    // Pending capture state resolved right when the attacker arrives at the defender!
    bool hasCapture = false;
    chess::Piece capturedPiece{};
    int capturedSq = -1;
    bool triggerCutsceneOnArrive = false;
    int cutsceneTheme = 0;
    std::string cutsceneMatchup;
    chess::GameStatus postMoveStatus = chess::GameStatus::Playing;
};

enum KingAnimState : int {
    KING_STOOD  = 0,
    KING_WAVE   = 1,
    KING_TALK   = 2,
    KING_HOORAY = 3
};

struct CaptureFX {
    bool active = false;
    Vec3f startPos{};
    Vec3f vel{};
    float elapsed = 0.0f;
    float duration = 1.0f;
    chess::Piece piece{};
};

static constexpr float kSquareSize = 40.0f;
static constexpr float kBoardHalf = kSquareSize * 4.0f; // 160.0f (exact 1:1 LEGO Chess board width)

enum ThemeId : int {
    THEME_STAUNTON = 0,
    THEME_PIRATES  = 1,
    THEME_WESTERN  = 2,
    THEME_COUNT    = 3
};

enum AppScreen : int {
    SCREEN_REGISTER   = 0,
    SCREEN_KINGS_ROOM = 1,
    SCREEN_BOOKROOM   = 2,
    SCREEN_GAME       = 3
};

enum ActiveDialog : int {
    DLG_NONE = 0,
    DLG_CONFIRM_RESIGN,
    DLG_CONFIRM_QUIT,
    DLG_CONFIRM_EXIT_TO_ROOM,
    DLG_CONFIRM_DELETE_PROFILE,
    DLG_QUICKSTART,
    DLG_STORY,
    DLG_SCRAPBOOK,
    DLG_OPTIONS,
    DLG_IN_GAME_MENU,
    DLG_LOADGAME,
    DLG_GAMEOVER
};

struct UiHitRect {
    float x = 0, y = 0, w = 0, h = 0;
    int action = 0;
    int param = 0;
};

struct UiArt {
    // Authentic 9-slice LEGO Chess menu frame (Graphics\menubits\Menu-*.tga)
    ComPtr<ID3D11ShaderResourceView> frameTL, frameT, frameTR;
    ComPtr<ID3D11ShaderResourceView> frameL,  frameC, frameR;
    ComPtr<ID3D11ShaderResourceView> frameBL, frameB, frameBR;
    // Common buttons
    ComPtr<ID3D11ShaderResourceView> tick, cross, plus, minus, dustbin, pageLeft, pageRight;
    // QuickStart & Story icons (menus\QuickStart\*.tga)
    ComPtr<ID3D11ShaderResourceView> themePic[3];    // Staunton, Pirate, Western
    ComPtr<ID3D11ShaderResourceView> boardPic[3][3]; // [theme][scene]
    ComPtr<ID3D11ShaderResourceView> kingSide[3][2]; // [theme][0=White/Blue, 1=Black/Red]
    ComPtr<ID3D11ShaderResourceView> humanIcon, computerIcon, dunceIcon, cleverIcon;
    ComPtr<ID3D11ShaderResourceView> slideEnd, slideMid, slideBall;
    // In-game menu icons (Graphics\menubits\*.tga)
    ComPtr<ID3D11ShaderResourceView> iconSave, iconLoad, iconOptions, iconSwap, iconSetup, iconHints;
    // Scrapbook certificates & 60 capture thumbnails
    ComPtr<ID3D11ShaderResourceView> certStaunton, certPirate, certWestern, certSeal;
    ComPtr<ID3D11ShaderResourceView> scrapThumbs[2][30]; // [0=Pirates, 1=Western][att*5 + vic]
};

struct RoomHotspot {
    const wchar_t* label = L"";
    const wchar_t* voiceWav = L"";
    GpuMesh mesh;
    Vec3f worldCenter{};
    float pickRadiusPx = 90.0f;
    int actionId = 0; // 0=QuickPlay, 1=Campaign, 2=Tutorial/Bookroom, 3=2P, 4=CycleTheme, 5=Exit
    float scrX = 0, scrY = 0;
    bool onScreen = false;
};

struct ThemeData {
    const wchar_t* displayName = L"";
    std::string midiRelPath;
    const wchar_t* advisorAviRelPath[2] = {L"", L""}; // [0]=blue/white, [1]=red/black
    lc::AdvisorClipRanges advisorClips[2];
    std::vector<ComPtr<ID3D11ShaderResourceView>> flagFrames[2]; // [0]=blue, [1]=red animated pole flags
    std::string resPrefix;
    ComPtr<ID3D11ShaderResourceView> sqTex[2];
    ComPtr<ID3D11ShaderResourceView> sqBlueTex[2];
    ComPtr<ID3D11ShaderResourceView> sqRedTex[2];
    // [color: 0=white(blue), 1=black(red)][pieceType 1..6]
    GpuMesh pieces[2][7];
    lc::SkeletalMesh skelPieces[2][7];
    lc::AniClip walkAnis[2][7];
    lc::AniClip boredAnis[2][7];
    GpuMesh scenery[3];
    bool hasScenery[3] = {false, false, false};
    float sceneryScale[3] = {1.0f, 1.0f, 1.0f};
    float sceneryXOffset[3] = {0.0f, 0.0f, 0.0f};
    float sceneryYOffset[3] = {-1.5f, -1.5f, -1.5f};
    float sceneryZOffset[3] = {0.0f, 0.0f, 0.0f};
    int activeScene = 0;
    int sceneCount = 1;
    float bgColor[4] = {0.10f, 0.13f, 0.18f, 1.0f};
    Vec4f plinthColor{0.28f, 0.17f, 0.09f, 1.0f};
    Vec4f floorColor{0.08f, 0.11f, 0.15f, 1.0f};
    float pieceScale = 0.88f;
    bool loaded = false;
};

struct HudButton {
    float x = 0, y = 0, w = 0, h = 0;
    ComPtr<ID3D11ShaderResourceView> icon;
    int actionId = 0; // 0=Theme, 1=Backdrop, 2=2D/3D, 3=Camera, 4=Hint, 5=Undo, 6=NewGame
};

struct AppState {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGISwapChain> swapChain;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11DepthStencilView> dsv;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11VertexShader> ovlVs;
    ComPtr<ID3D11PixelShader> ovlPs;
    ComPtr<ID3D11DepthStencilState> noDepthState;
    ComPtr<ID3D11BlendState> alphaBlendState;
    ComPtr<ID3D11Buffer> quadVb;
    ComPtr<ID3D11InputLayout> inputLayout;
    ComPtr<ID3D11Buffer> cb;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11RasterizerState> rast;
    ComPtr<ID3D11RasterizerState> rastCullBack;
    ComPtr<ID3D11ShaderResourceView> whiteTex;
    ComPtr<ID3D11ShaderResourceView> shadowTex;
    ComPtr<ID3D11ShaderResourceView> pieces2D[2][7]; // Authentic 2D Staunton sprites + mask
    uint32_t msaaCount = 1;

    GpuMesh unitBox;
    GpuMesh bookroomMesh;
    GpuMesh bookMeshes[3];
    GpuMesh crownMeshes[3];
    bool hasBookroom = false;

    // Startup Name Registration & 3D King's Room assets
    AppScreen screen = SCREEN_REGISTER;
    GpuMesh regScreenMesh;
    bool hasRegScreen = false;
    GpuMesh kingsRoomMesh;
    GpuMesh kingsRoomDecor[3]; // curtains, painting, castle
    GpuMesh kingCharMesh;
    GpuMesh kingCrownMesh;
    lc::SkeletalMesh kingSkel;
    lc::AniClip kingStoodAni;
    lc::AniClip kingWaveAni;
    lc::AniClip kingTalkAni;
    lc::AniClip kingHoorayAni;
    KingAnimState kingAnimState = KING_WAVE;
    float kingAnimFrame = 0.0f;
    int kingAnimLoopsLeft = 0;
    bool hasKingsRoom = false;
    std::vector<RoomHotspot> roomHotspots;
    int hoverHotspot = -1;
    int lastSpokenHotspot = -1;
    ComPtr<ID3D11ShaderResourceView> tickIcon;
    ComPtr<ID3D11ShaderResourceView> crossIcon;
    lc::TextPanel regPanel;
    lc::TextPanel roomBanner;
    lc::TextPanel roomHeader;
    lc::TextPanel dialogCanvas;
    UiArt ui;
    lc::ProfileStore profiles;
    std::wstring playerName = L"Player";
    bool regPanelDirty = true;
    bool roomBannerDirty = true;
    bool dialogDirty = true;
    // Registration screen state
    bool regAddingNew = false;
    std::wstring regNewNameBuf;
    int regListScroll = 0;
    // Active modal dialog state
    ActiveDialog activeDialog = DLG_NONE;
    ActiveDialog returnDialogAfterCutscene = DLG_NONE;
    AppScreen returnScreenAfterCutscene = SCREEN_GAME;
    std::vector<UiHitRect> uiHits;
    int hoverUiAction = -1;
    int hoverUiParam = -1;
    // Quick Start & Story modal selections
    int qsTheme = THEME_PIRATES;
    int qsScene = 0;
    bool qsVsAI = true;
    int qsHumanSide = 0; // 0 = Blue/White, 1 = Red/Black
    int qsDifficulty = 2;
    int storyTheme = THEME_PIRATES; // THEME_PIRATES or THEME_WESTERN
    // Scrapbook & Load Game & Game Over modal state
    int scrapPage = 0; // 0 = Pirates, 1 = Western, 2 = Certificates
    bool scrapShowAll = true;
    std::vector<lc::SaveGameMeta> cachedSaves;
    int selectedSaveIdx = 0;
    std::wstring gameOverTitle;
    std::wstring gameOverSub;
    bool gameOverCanNextStage = false;
    std::wstring toastMsg;
    float toastTimer = 0.0f;
    lc::TextPanel toastPanel;
    chess::Color humanColor = chess::WHITE;
    int campaignTheme = THEME_PIRATES;

    ThemeData themes[THEME_COUNT];
    int activeTheme = THEME_STAUNTON;
    lc::ResArchive piratesRes;
    lc::ResArchive westernRes;
    lc::CutscenePlayer cutscene;
    lc::MidiPlayer midi;
    lc::AviOverlayPlayer advisorBlue;
    lc::AviOverlayPlayer advisorRed;
    float flagHeightNorm[2] = {0.0f, 1.0f}; // 0=raised top (active turn), 1=lowered (waiting)
    lc::TutorialManager tutorial;
    bool campaignMode = false;
    int campaignStage = 0; // 0..2 = Pirates scenes 0..2; 3..5 = Western scenes 0..2
    float puzzleAdvanceTimer = 0.0f;
    bool puzzlePendingAdvance = false;
    std::vector<HudButton> hudButtons;
    int hoverHudIdx = -1;
    bool cutscenesEnabled = true;
    int previewCutIndex = 0;
    bool topDown2D = false;
    int camPreset = 0;
    int suggestedFrom = -1;
    int suggestedTo = -1;
    // Interactive pawn promotion state
    bool promoPending = false;
    chess::Move promoBaseMove{};
    // 2D board screen rect (updated each frame when topDown2D is active)
    float board2DX = 0, board2DY = 0, board2DSize = 0;

    int width = 1280;
    int height = 720;
    std::string exeDir;
    std::string userDataDir;
    std::string settingsPath;
    std::string gameRoot;
    std::wstring gameRootW;
    size_t resTotalFiles = 0;

    // Chess state
    chess::Engine engine;
    int selectedSq = -1;
    int hoverSq = -1;
    std::vector<chess::Move> legalForSelected;
    bool vsAI = true;
    int aiDifficulty = 2; // 1..4
    bool aiThinking = false;
    float aiDelayTimer = 0.0f;
    bool showHints = true;
    bool showScenery = true;
    bool soundEnabled = true;
    bool musicEnabled = true;
    bool advisorVisible = true;
    bool hudVisible = true;
    bool aniVerified = false;
    size_t aniFrameCount = 0;
    MoveAnim anim{};
    CaptureFX capFx{};
    // Idle bored piece animation on the chessboard
    bool boredActive = false;
    int boredSq = -1;
    float boredFrame = 0.0f;
    float boredCooldown = 4.5f;

    // Camera state
    float yaw = 0.0f;
    float pitch = 0.66f;
    float distance = 500.0f;
    bool orbiting = false;
    POINT lastMouse{};
    float timeSec = 0.0f;
    float idleTurnTimer = 0.0f;
    bool followCamEnabled = true;
    float followCamBlend = 0.0f;
    float followCamSide = 1.0f;
    bool followCamInit = false;
    Vec3f followCamEye{};
    Vec3f followCamTarget{};
    Mat4 lastViewProj{};
    Vec3f lastEyePos{};

    HWND hwnd = nullptr;
};

static AppState gApp;

// ---------- Helpers ----------
static Vec3f squareToWorld(int s) {
    int r = chess::Engine::row(s);
    int c = chess::Engine::col(s);
    float x = (static_cast<float>(c) - 3.5f) * kSquareSize;
    float z = (static_cast<float>(r) - 3.5f) * kSquareSize;
    return {x, 0.0f, z};
}

static std::string wideToNarrow(const std::wstring& ws) {
    if (ws.empty()) return {};
    int needed = WideCharToMultiByte(CP_ACP, 0, ws.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) return {};
    std::string out(static_cast<size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_ACP, 0, ws.c_str(), -1, out.data(), needed, nullptr, nullptr);
    return out;
}

static bool initPortablePaths(const std::wstring& cliDataOverride) {
    namespace fs = std::filesystem;
    wchar_t exeBuf[MAX_PATH * 4] = {};
    DWORD n = GetModuleFileNameW(nullptr, exeBuf, static_cast<DWORD>(std::size(exeBuf)));
    fs::path exePath = (n > 0) ? fs::path(exeBuf) : fs::current_path();
    fs::path exeFolder = exePath.parent_path();

    gApp.exeDir = wideToNarrow(exeFolder.wstring());
    fs::path udPath = exeFolder / L"userdata";
    gApp.userDataDir = wideToNarrow(udPath.wstring());
    gApp.settingsPath = wideToNarrow((udPath / L"settings.ini").wstring());
    gApp.profiles.setUserDataDir(gApp.userDataDir);

    auto hasGameData = [](const fs::path& p) -> bool {
        std::error_code ec;
        return !p.empty() && fs::exists(p / L"staunton" / L"blue" / L"king.msh", ec);
    };

    std::vector<fs::path> candidates;
    if (!cliDataOverride.empty()) candidates.push_back(fs::path(cliDataOverride));
    candidates.push_back(exeFolder);
    candidates.push_back(exeFolder / L"LEGO Chess");
    candidates.push_back(exeFolder / L"data");
    if (exeFolder.has_parent_path()) {
        candidates.push_back(exeFolder.parent_path() / L"LEGO Chess");
        candidates.push_back(exeFolder.parent_path() / L"data");
    }
    std::error_code ec;
    fs::path cwd = fs::current_path(ec);
    if (!ec) {
        candidates.push_back(cwd);
        candidates.push_back(cwd / L"LEGO Chess");
        candidates.push_back(cwd / L"data");
    }

    for (const auto& c : candidates) {
        if (hasGameData(c)) {
            fs::path canon = fs::weakly_canonical(c, ec);
            fs::path chosen = ec ? c : canon;
            gApp.gameRootW = chosen.wstring();
            gApp.gameRoot  = wideToNarrow(gApp.gameRootW);
            return true;
        }
    }
    return false;
}

static void playSfx(const wchar_t* relPath) {
    if (!gApp.soundEnabled || gApp.gameRootW.empty()) return;
    std::wstring full = gApp.gameRootW + L"\\" + relPath;
    PlaySoundW(full.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

static void updateMusic() {
    gApp.midi.stop();
    if (!gApp.musicEnabled) return;
    std::string rel;
    if (gApp.screen == SCREEN_REGISTER || gApp.screen == SCREEN_KINGS_ROOM || gApp.screen == SCREEN_BOOKROOM) {
        rel = "staunton\\tune.mid";
    } else {
        rel = gApp.themes[gApp.activeTheme].midiRelPath;
    }
    if (rel.empty()) return;
    if (gApp.midi.load(gApp.gameRoot + "\\" + rel)) {
        gApp.midi.start();
    }
}

static void refreshAdvisorVideo() {
    if (!gApp.advisorVisible) {
        gApp.advisorBlue.close();
        gApp.advisorRed.close();
        return;
    }
    const ThemeData& th = gApp.themes[gApp.activeTheme];
    std::wstring base = gApp.gameRootW + L"\\";
    if (th.advisorAviRelPath[0] && th.advisorAviRelPath[0][0]) {
        gApp.advisorBlue.open(base + th.advisorAviRelPath[0], th.advisorClips[0], gApp.device.Get(), gApp.ctx.Get());
    }
    if (th.advisorAviRelPath[1] && th.advisorAviRelPath[1][0]) {
        gApp.advisorRed.open(base + th.advisorAviRelPath[1], th.advisorClips[1], gApp.device.Get(), gApp.ctx.Get());
    }
}

static void triggerAdvisorReaction(chess::Color mover, bool wasCapture, chess::GameStatus st) {
    gApp.idleTurnTimer = 0.0f;
    if (!gApp.advisorVisible) return;
    lc::AviOverlayPlayer& moverAdv = (mover == chess::WHITE) ? gApp.advisorBlue : gApp.advisorRed;
    lc::AviOverlayPlayer& oppAdv   = (mover == chess::WHITE) ? gApp.advisorRed  : gApp.advisorBlue;

    if (st == chess::GameStatus::CheckmateWhiteWins || st == chess::GameStatus::CheckmateBlackWins) {
        moverAdv.playClip(lc::AdvisorAnim::Happy, true, gApp.ctx.Get());
        oppAdv.playClip(lc::AdvisorAnim::Shocked, false, gApp.ctx.Get());
    } else if (st == chess::GameStatus::Check) {
        moverAdv.playClip(lc::AdvisorAnim::Happy, false, gApp.ctx.Get());
        oppAdv.playClip(lc::AdvisorAnim::Shocked, false, gApp.ctx.Get());
    } else if (wasCapture) {
        moverAdv.playClip(lc::AdvisorAnim::Happy, false, gApp.ctx.Get());
        oppAdv.playClip(lc::AdvisorAnim::Sad, false, gApp.ctx.Get());
    }
}

static void saveSettings() {
    if (gApp.settingsPath.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(gApp.userDataDir, ec);
    std::ofstream f(gApp.settingsPath);
    if (!f) return;
    f << "theme=" << gApp.activeTheme << "\n";
    f << "scene=" << gApp.themes[gApp.activeTheme].activeScene << "\n";
    f << "vsAI=" << (gApp.vsAI ? 1 : 0) << "\n";
    f << "difficulty=" << gApp.aiDifficulty << "\n";
    f << "music=" << (gApp.musicEnabled ? 1 : 0) << "\n";
    f << "sound=" << (gApp.soundEnabled ? 1 : 0) << "\n";
    f << "cutscenes=" << (gApp.cutscenesEnabled ? 1 : 0) << "\n";
    f << "advisors=" << (gApp.advisorVisible ? 1 : 0) << "\n";
    f << "hints=" << (gApp.showHints ? 1 : 0) << "\n";
    f << "scenery=" << (gApp.showScenery ? 1 : 0) << "\n";
    f << "followCam=" << (gApp.followCamEnabled ? 1 : 0) << "\n";
    f << "puzzlesSolved=" << gApp.tutorial.solvedMask << "\n";
    f << "campaignStage=" << gApp.campaignStage << "\n";
    std::string narrowName;
    for (wchar_t ch : gApp.playerName) {
        if (ch >= 32 && ch <= 126) narrowName.push_back(static_cast<char>(ch));
    }
    if (narrowName.empty()) narrowName = "Player";
    f << "playerName=" << narrowName << "\n";
}

static void loadSettings() {
    if (gApp.settingsPath.empty()) return;
    std::ifstream f(gApp.settingsPath);
    if (!f) return;
    std::string line;
    int savedScene = 0;
    while (std::getline(f, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        std::string sval = line.substr(eq + 1);
        while (!sval.empty() && (sval.back() == '\r' || sval.back() == '\n')) sval.pop_back();
        if (k == "playerName" && !sval.empty()) {
            gApp.playerName.assign(sval.begin(), sval.end());
            continue;
        }
        int v = std::atoi(sval.c_str());
        if (k == "theme" && v >= 0 && v < THEME_COUNT && gApp.themes[v].loaded) gApp.activeTheme = v;
        else if (k == "scene") savedScene = v;
        else if (k == "vsAI") gApp.vsAI = (v != 0);
        else if (k == "difficulty") gApp.aiDifficulty = std::clamp(v, 1, 4);
        else if (k == "music") gApp.musicEnabled = (v != 0);
        else if (k == "sound") gApp.soundEnabled = (v != 0);
        else if (k == "cutscenes") gApp.cutscenesEnabled = (v != 0);
        else if (k == "advisors") gApp.advisorVisible = (v != 0);
        else if (k == "hints") gApp.showHints = (v != 0);
        else if (k == "scenery") gApp.showScenery = (v != 0);
        else if (k == "followCam") gApp.followCamEnabled = (v != 0);
        else if (k == "puzzlesSolved") gApp.tutorial.solvedMask = v;
        else if (k == "campaignStage") gApp.campaignStage = std::clamp(v, 0, 5);
    }
    auto& th = gApp.themes[gApp.activeTheme];
    if (savedScene >= 0 && savedScene < th.sceneCount) th.activeScene = savedScene;
}

static ComPtr<ID3D11ShaderResourceView> createSrvFromRGBA(
    ID3D11Device* dev, uint32_t w, uint32_t h, const uint8_t* pixels)
{
    D3D11_TEXTURE2D_DESC td{};
    td.Width = w;
    td.Height = h;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA init{pixels, w * 4, 0};
    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(dev->CreateTexture2D(&td, &init, &tex))) return nullptr;
    ComPtr<ID3D11ShaderResourceView> srv;
    if (FAILED(dev->CreateShaderResourceView(tex.Get(), nullptr, &srv))) return nullptr;
    return srv;
}

static ComPtr<ID3D11ShaderResourceView> loadBmpSrvFromBytes(const std::vector<uint8_t>& data) {
    lc::TextureRGBA tex;
    if (!lc::loadBmpRGBA(data, tex)) return nullptr;
    return createSrvFromRGBA(gApp.device.Get(), tex.width, tex.height, tex.pixels.data());
}

static ComPtr<ID3D11ShaderResourceView> loadBmpSrvWithLoc(
    const std::vector<uint8_t>& data, const lc::LocData& loc, uint32_t tcaIdx)
{
    lc::TextureRGBA tex;
    if (!lc::loadBmpRGBA(data, tex)) return nullptr;
    lc::applyLocChromaKey(tex, loc, tcaIdx);
    return createSrvFromRGBA(gApp.device.Get(), tex.width, tex.height, tex.pixels.data());
}

static ComPtr<ID3D11ShaderResourceView> loadBmpSrv(const std::string& path) {
    std::vector<uint8_t> data;
    if (!lc::readBinaryFile(path, data)) return nullptr;
    return loadBmpSrvFromBytes(data);
}

static ComPtr<ID3D11ShaderResourceView> loadTgaSrvFromBytes(const std::vector<uint8_t>& data) {
    lc::TextureRGBA tex;
    if (!lc::loadTgaRGBA(data, tex)) return nullptr;
    return createSrvFromRGBA(gApp.device.Get(), tex.width, tex.height, tex.pixels.data());
}

static ComPtr<ID3D11ShaderResourceView> loadTgaSrv(const std::string& path) {
    std::vector<uint8_t> data;
    if (!lc::readBinaryFile(path, data)) return nullptr;
    return loadTgaSrvFromBytes(data);
}

static ComPtr<ID3D11ShaderResourceView> loadBmpSrvFromRes(const lc::ResArchive& res, const std::string& vpath) {
    std::vector<uint8_t> data;
    if (!res.readFile(vpath, data)) return nullptr;
    return loadBmpSrvFromBytes(data);
}

static bool load2DPieceSprites() {
    std::string dir = gApp.gameRoot + "\\Graphics\\2dpieces\\";
    std::vector<uint8_t> wData, bData, mData;
    if (!lc::readBinaryFile(dir + "STAUNTONWhite.BMP", wData) ||
        !lc::readBinaryFile(dir + "STAUNTONBlack.BMP", bData) ||
        !lc::readBinaryFile(dir + "STAUNTONMask.BMP",  mData)) {
        return false;
    }
    lc::TextureRGBA wTex, bTex, mTex;
    if (!lc::loadBmpRGBA(wData, wTex) || !lc::loadBmpRGBA(bData, bTex) || !lc::loadBmpRGBA(mData, mTex)) {
        return false;
    }
    if (wTex.width < 126 || wTex.height < 84 || mTex.width != wTex.width || mTex.height != wTex.height) {
        return false;
    }

    // Determine mask background polarity from corner (0,0)
    int bgMaskR = mTex.pixels[0];

    // Grid layout in 128x128 sheet (3 cols x 2 rows, each 42x42):
    // Row 0: King(0,0), Queen(1,0), Bishop(2,0)
    // Row 1: Knight(0,1), Rook(1,1), Pawn(2,1)
    struct Cell { chess::PieceType type; int cx; int cy; };
    const Cell cells[6] = {
        {chess::KING,   0, 0}, {chess::QUEEN,  1, 0}, {chess::BISHOP, 2, 0},
        {chess::KNIGHT, 0, 1}, {chess::ROOK,   1, 1}, {chess::PAWN,   2, 1},
    };
    const int cw = 42, ch = 42;
    const lc::TextureRGBA* srcTex[2] = {&wTex, &bTex};

    for (int side = 0; side < 2; ++side) {
        for (const auto& c : cells) {
            std::vector<uint8_t> sub(cw * ch * 4, 0);
            int x0 = c.cx * cw;
            int y0 = c.cy * ch;
            for (int y = 0; y < ch; ++y) {
                for (int x = 0; x < cw; ++x) {
                    size_t si = (static_cast<size_t>(y0 + y) * wTex.width + (x0 + x)) * 4;
                    size_t di = (static_cast<size_t>(y) * cw + x) * 4;
                    int mr = mTex.pixels[si + 0];
                    bool isBg = (std::abs(mr - bgMaskR) < 40);
                    sub[di + 0] = srcTex[side]->pixels[si + 0];
                    sub[di + 1] = srcTex[side]->pixels[si + 1];
                    sub[di + 2] = srcTex[side]->pixels[si + 2];
                    sub[di + 3] = isBg ? 0 : 255;
                }
            }
            gApp.pieces2D[side][c.type] = createSrvFromRGBA(gApp.device.Get(), cw, ch, sub.data());
        }
    }
    return gApp.pieces2D[0][chess::KING] != nullptr;
}

static ComPtr<ID3D11ShaderResourceView> createContactShadowTex() {
    const uint32_t sz = 64;
    std::vector<uint8_t> px(sz * sz * 4, 0);
    for (uint32_t y = 0; y < sz; ++y) {
        for (uint32_t x = 0; x < sz; ++x) {
            float dx = (static_cast<float>(x) + 0.5f) / static_cast<float>(sz) * 2.0f - 1.0f;
            float dy = (static_cast<float>(y) + 0.5f) / static_cast<float>(sz) * 2.0f - 1.0f;
            float r2 = dx * dx + dy * dy;
            float a = (r2 < 1.0f) ? std::exp(-r2 * 2.8f) * (1.0f - r2) * 0.52f : 0.0f;
            size_t i = (static_cast<size_t>(y) * sz + x) * 4;
            px[i + 0] = 0; px[i + 1] = 0; px[i + 2] = 0;
            px[i + 3] = static_cast<uint8_t>(std::clamp(a * 255.0f, 0.0f, 255.0f));
        }
    }
    return createSrvFromRGBA(gApp.device.Get(), sz, sz, px.data());
}

static bool createUnitBox(GpuMesh& out) {
    // 24-vertex unit cube centered at origin (-0.5..0.5)
    struct Face { Vec3f n; Vec3f v[4]; };
    static const Face faces[6] = {
        {{ 0, 1, 0}, {{-0.5f, 0.5f,-0.5f}, {-0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, { 0.5f, 0.5f,-0.5f}}},
        {{ 0,-1, 0}, {{-0.5f,-0.5f, 0.5f}, {-0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}, { 0.5f,-0.5f, 0.5f}}},
        {{ 0, 0,-1}, {{-0.5f,-0.5f,-0.5f}, {-0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f}, { 0.5f,-0.5f,-0.5f}}},
        {{ 0, 0, 1}, {{ 0.5f,-0.5f, 0.5f}, { 0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}, {-0.5f,-0.5f, 0.5f}}},
        {{-1, 0, 0}, {{-0.5f,-0.5f, 0.5f}, {-0.5f, 0.5f, 0.5f}, {-0.5f, 0.5f,-0.5f}, {-0.5f,-0.5f,-0.5f}}},
        {{ 1, 0, 0}, {{ 0.5f,-0.5f,-0.5f}, { 0.5f, 0.5f,-0.5f}, { 0.5f, 0.5f, 0.5f}, { 0.5f,-0.5f, 0.5f}}},
    };
    std::vector<lc::VertexPNU> verts;
    std::vector<uint32_t> idx;
    for (int f = 0; f < 6; ++f) {
        uint32_t b = static_cast<uint32_t>(verts.size());
        verts.push_back({faces[f].v[0].x, faces[f].v[0].y, faces[f].v[0].z, faces[f].n.x, faces[f].n.y, faces[f].n.z, 0, 1});
        verts.push_back({faces[f].v[1].x, faces[f].v[1].y, faces[f].v[1].z, faces[f].n.x, faces[f].n.y, faces[f].n.z, 0, 0});
        verts.push_back({faces[f].v[2].x, faces[f].v[2].y, faces[f].v[2].z, faces[f].n.x, faces[f].n.y, faces[f].n.z, 1, 0});
        verts.push_back({faces[f].v[3].x, faces[f].v[3].y, faces[f].v[3].z, faces[f].n.x, faces[f].n.y, faces[f].n.z, 1, 1});
        idx.push_back(b+0); idx.push_back(b+1); idx.push_back(b+2);
        idx.push_back(b+0); idx.push_back(b+2); idx.push_back(b+3);
    }

    D3D11_BUFFER_DESC vbd{static_cast<UINT>(verts.size()*sizeof(lc::VertexPNU)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA vi{verts.data(), 0, 0};
    if (FAILED(gApp.device->CreateBuffer(&vbd, &vi, &out.vb))) return false;
    D3D11_BUFFER_DESC ibd{static_cast<UINT>(idx.size()*sizeof(uint32_t)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA ii{idx.data(), 0, 0};
    if (FAILED(gApp.device->CreateBuffer(&ibd, &ii, &out.ib))) return false;
    out.batches = {{0xFFFFFFFFu, 0, static_cast<uint32_t>(idx.size())}};
    return true;
}

static bool loadPieceMeshFromBytes(
    const std::vector<uint8_t>& mshData,
    const std::vector<uint8_t>& fmpData,
    const lc::LocData& loc,
    const Vec4f& color,
    const std::function<ComPtr<ID3D11ShaderResourceView>(const std::string&, uint32_t)>& texLoader,
    GpuMesh& out)
{
    lc::MeshData md;
    if (!lc::loadKrisalisMesh(mshData, fmpData, md, true)) return false;

    D3D11_BUFFER_DESC vbd{static_cast<UINT>(md.vertices.size()*sizeof(lc::VertexPNU)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA vi{md.vertices.data(), 0, 0};
    if (FAILED(gApp.device->CreateBuffer(&vbd, &vi, &out.vb))) return false;
    D3D11_BUFFER_DESC ibd{static_cast<UINT>(md.indices.size()*sizeof(uint32_t)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA ii{md.indices.data(), 0, 0};
    if (FAILED(gApp.device->CreateBuffer(&ibd, &ii, &out.ib))) return false;

    out.batches = std::move(md.batches);
    out.minY = md.boundsMin.y;
    out.maxY = md.boundsMax.y;
    out.baseColor = color;

    for (const auto& b : out.batches) {
        if (b.texId == 0xFFFFFFFFu || out.textures.count(b.texId)) continue;
        if (!loc.prefix.empty() && b.texId >= loc.baseTexId) {
            uint32_t tcaIdx = b.texId - loc.baseTexId;
            char fname[128];
            std::snprintf(fname, sizeof(fname), "%s%04u.bmp", loc.prefix.c_str(), tcaIdx);
            if (auto srv = texLoader(fname, tcaIdx)) out.textures[b.texId] = srv;
        }
    }
    return true;
}

static bool loadPieceMesh(
    const std::string& folder,
    const std::string& name,
    const std::string& locName,
    const Vec4f& color,
    GpuMesh& out)
{
    std::vector<uint8_t> mshData, fmpData, locData;
    if (!lc::readBinaryFile(folder + "\\" + name + ".msh", mshData)) return false;
    lc::readBinaryFile(folder + "\\" + name + ".fmp", fmpData);
    lc::LocData loc{};
    if (lc::readBinaryFile(folder + "\\" + locName + ".loc", locData)) {
        lc::loadLoc(locData, loc);
    }
    return loadPieceMeshFromBytes(mshData, fmpData, loc, color,
        [&](const std::string& fn, uint32_t tcaIdx) -> ComPtr<ID3D11ShaderResourceView> {
            std::vector<uint8_t> bd;
            if (!lc::readBinaryFile(folder + "\\" + fn, bd)) return nullptr;
            return loadBmpSrvWithLoc(bd, loc, tcaIdx);
        }, out);
}

static bool loadThemeFromRes(
    ThemeData& theme,
    lc::ResArchive& res,
    const std::string& resPath,
    const std::string& prefix,
    const wchar_t* displayName,
    const std::string& midiRel,
    const wchar_t* advisorBlue,
    const wchar_t* advisorRed,
    const float bg[4],
    const Vec4f& plinthCol,
    const Vec4f& floorCol,
    float scale)
{
    if (!res.open(resPath)) return false;
    gApp.resTotalFiles += res.entries().size();

    theme.displayName = displayName;
    theme.midiRelPath = midiRel;
    theme.advisorAviRelPath[0] = advisorBlue;
    theme.advisorAviRelPath[1] = advisorRed;
    theme.resPrefix = prefix;
    for (int i = 0; i < 4; ++i) theme.bgColor[i] = bg[i];
    theme.plinthColor = plinthCol;
    theme.floorColor = floorCol;
    theme.pieceScale = scale;

    std::string bdir = prefix + "/boardsquares/";
    theme.sqTex[0]     = loadBmpSrvFromRes(res, bdir + "chess1.bmp");
    theme.sqTex[1]     = loadBmpSrvFromRes(res, bdir + "chess2.bmp");
    theme.sqBlueTex[0] = loadBmpSrvFromRes(res, bdir + "chess1blue.bmp");
    theme.sqBlueTex[1] = loadBmpSrvFromRes(res, bdir + "chess2blue.bmp");
    theme.sqRedTex[0]  = loadBmpSrvFromRes(res, bdir + "chess1red.bmp");
    theme.sqRedTex[1]  = loadBmpSrvFromRes(res, bdir + "chess2red.bmp");

    const char* teams[2] = {"blue", "red"};
    const char* names[7] = {"", "pawn", "rook", "knight", "bishop", "queen", "king"};
    Vec4f whiteTint{1.0f, 1.0f, 1.0f, 1.0f};

    int loaded = 0;
    for (int t = 0; t < 2; ++t) {
        std::string folder = prefix + "/" + teams[t];
        std::vector<uint8_t> locData;
        lc::LocData loc{};
        if (res.readFile(folder + "/" + teams[t] + ".loc", locData)) {
            lc::loadLoc(locData, loc);
        }
        std::unordered_map<std::string, ComPtr<ID3D11ShaderResourceView>> cache;
        auto texLoader = [&](const std::string& fn, uint32_t tcaIdx) -> ComPtr<ID3D11ShaderResourceView> {
            auto it = cache.find(fn);
            if (it != cache.end()) return it->second;
            std::vector<uint8_t> bd;
            ComPtr<ID3D11ShaderResourceView> srv;
            if (res.readFile(folder + "/" + fn, bd)) srv = loadBmpSrvWithLoc(bd, loc, tcaIdx);
            cache[fn] = srv;
            return srv;
        };

        for (int p = 1; p <= 6; ++p) {
            std::vector<uint8_t> mshData, fmpData, walkAniData, boredAniData;
            if (!res.readFile(folder + "/" + names[p] + ".msh", mshData)) continue;
            res.readFile(folder + "/" + names[p] + ".fmp", fmpData);
            if (loadPieceMeshFromBytes(mshData, fmpData, loc, whiteTint, texLoader, theme.pieces[t][p])) {
                ++loaded;
                // Build reusable skeletal rig + load walk & bored .ani clips for real-time board movement!
                theme.skelPieces[t][p].build(mshData, fmpData, loc, gApp.device.Get(), texLoader);
                if (res.readFile(folder + "/" + names[p] + ".ani", walkAniData)) {
                    theme.walkAnis[t][p].load(walkAniData);
                }
                if (res.readFile(folder + "/" + names[p] + "bored.ani", boredAniData)) {
                    theme.boredAnis[t][p].load(boredAniData);
                }
            }
        }
    }

    // Load all 3 scene backdrops (scene0, scene1, scene2) from .res
    const char* sceneFolders[3] = {"scene0", "scene1", "scene2"};
    theme.sceneCount = 0;
    for (int si = 0; si < 3; ++si) {
        std::string sdir = prefix + "/" + sceneFolders[si];
        std::vector<uint8_t> mshData, fmpData, locData;
        if (res.readFile(sdir + "/hills.msh", mshData)) {
            res.readFile(sdir + "/hills.fmp", fmpData);
            lc::LocData loc{};
            if (res.readFile(sdir + "/hills.loc", locData)) lc::loadLoc(locData, loc);
            std::unordered_map<std::string, ComPtr<ID3D11ShaderResourceView>> cache;
            auto texLoader = [&](const std::string& fn, uint32_t tcaIdx) -> ComPtr<ID3D11ShaderResourceView> {
                auto it = cache.find(fn);
                if (it != cache.end()) return it->second;
                std::vector<uint8_t> bd;
                ComPtr<ID3D11ShaderResourceView> srv;
                if (res.readFile(sdir + "/" + fn, bd)) srv = loadBmpSrvWithLoc(bd, loc, tcaIdx);
                cache[fn] = srv;
                return srv;
            };
            theme.hasScenery[si] = loadPieceMeshFromBytes(
                mshData, fmpData, loc, {1.0f, 1.0f, 1.0f, 1.0f}, texLoader, theme.scenery[si]);
            if (theme.hasScenery[si]) theme.sceneCount = si + 1;
        }
    }
    theme.activeScene = 0;
    for (int si = 0; si < 3; ++si) {
        theme.sceneryScale[si] = 1.0f;
        theme.sceneryXOffset[si] = 0.0f;
        theme.sceneryYOffset[si] = -1.5f;
        theme.sceneryZOffset[si] = 0.0f;
    }
    // Fine-tune per-scene alignment so every board edge meets its 3D mound/raft with zero gaps
    if (prefix == "pirates") {
        // scene1 (water/raft): expand 3D wooden raft logs to frame the 320x320 board cleanly
        theme.sceneryScale[1] = 1.24f;
        theme.sceneryYOffset[1] = -0.35f;
        // scene2 (sand dune mound): center the slight +6.7 X offset and raise lip flush to board
        theme.sceneryXOffset[2] = -6.5f;
        theme.sceneryYOffset[2] = -0.15f;
    } else if (prefix == "western") {
        // scene1 (Indian camp earth mound): center the slight +4.4 X offset and raise lip flush to board
        theme.sceneryXOffset[1] = -4.5f;
        theme.sceneryYOffset[1] = -0.15f;
    }

    // Verify .ani animation loader against Pirates archive
    if (prefix == "pirates") {
        std::vector<uint8_t> aniData;
        if (res.readFile("pirates/rookvrook/ROOK-takes-ROOK.X.ani", aniData)) {
            lc::AniData ani{};
            if (lc::loadKrisalisAni(aniData, ani)) {
                gApp.aniVerified = true;
                gApp.aniFrameCount = ani.posFrames.size();
            }
        }
    }

    // Load animated 10-frame Advisor flagpole banners from <prefix>/streams/{blueflag,redflag}/
    for (int side = 0; side < 2; ++side) {
        theme.flagFrames[side].clear();
        std::string sub = prefix + "/streams/" + (side == 0 ? "blueflag/" : "redflag/");
        std::vector<std::string> paths;
        for (const auto& e : res.entries()) {
            std::string lp = e.path;
            std::transform(lp.begin(), lp.end(), lp.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lp.rfind(sub, 0) == 0 && lp.size() > 4 && lp.substr(lp.size() - 4) == ".tga") {
                paths.push_back(e.path);
            }
        }
        std::sort(paths.begin(), paths.end());
        for (const auto& vp : paths) {
            std::vector<uint8_t> fd;
            if (res.readFile(vp, fd)) {
                if (auto srv = loadTgaSrvFromBytes(fd)) theme.flagFrames[side].push_back(srv);
            }
        }
    }

    theme.loaded = (loaded == 12);
    return theme.loaded;
}

static bool createRenderTargets(int w, int h) {
    gApp.rtv.Reset();
    gApp.dsv.Reset();
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    gApp.width = w;
    gApp.height = h;
    if (FAILED(gApp.swapChain->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0))) return false;
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(gApp.swapChain->GetBuffer(0, IID_PPV_ARGS(&back)))) return false;
    if (FAILED(gApp.device->CreateRenderTargetView(back.Get(), nullptr, &gApp.rtv))) return false;

    D3D11_TEXTURE2D_DESC dd{};
    dd.Width = w; dd.Height = h; dd.MipLevels = 1; dd.ArraySize = 1;
    dd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    dd.SampleDesc.Count = gApp.msaaCount;
    dd.Usage = D3D11_USAGE_DEFAULT;
    dd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depth;
    if (FAILED(gApp.device->CreateTexture2D(&dd, nullptr, &depth))) return false;
    if (FAILED(gApp.device->CreateDepthStencilView(depth.Get(), nullptr, &gApp.dsv))) return false;

    D3D11_VIEWPORT vp{0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1};
    gApp.ctx->RSSetViewports(1, &vp);
    return true;
}

static bool initD3D(HWND hwnd) {
    D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0, flOut{};
    // Create device first so we can query 4x MSAA hardware support cleanly
    if (FAILED(D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            &fl, 1, D3D11_SDK_VERSION, &gApp.device, &flOut, &gApp.ctx))) {
        return false;
    }

    UINT msaaQuality = 0;
    gApp.msaaCount = 1;
    if (SUCCEEDED(gApp.device->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM, 4, &msaaQuality)) && msaaQuality > 0) {
        gApp.msaaCount = 4;
    }

    ComPtr<IDXGIDevice> dxgiDev;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory> factory;
    if (FAILED(gApp.device.As(&dxgiDev)) || FAILED(dxgiDev->GetAdapter(&adapter)) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) {
        return false;
    }

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = gApp.width;
    sd.BufferDesc.Height = gApp.height;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = gApp.msaaCount;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    if (FAILED(factory->CreateSwapChain(gApp.device.Get(), &sd, &gApp.swapChain))) {
        // Fallback to 1x MSAA if driver rejected 4x swapchain
        gApp.msaaCount = 1;
        sd.SampleDesc.Count = 1;
        if (FAILED(factory->CreateSwapChain(gApp.device.Get(), &sd, &gApp.swapChain))) return false;
    }
    if (!createRenderTargets(gApp.width, gApp.height)) return false;

    ComPtr<ID3DBlob> vsb, psb, ovsb, opsb, err;
    if (FAILED(D3DCompile(kShaderSrc, strlen(kShaderSrc), nullptr, nullptr, nullptr, "VSMain", "vs_4_0", 0, 0, &vsb, &err))) return false;
    if (FAILED(D3DCompile(kShaderSrc, strlen(kShaderSrc), nullptr, nullptr, nullptr, "PSMain", "ps_4_0", 0, 0, &psb, &err))) return false;
    if (FAILED(D3DCompile(kShaderSrc, strlen(kShaderSrc), nullptr, nullptr, nullptr, "VSOvl",  "vs_4_0", 0, 0, &ovsb, &err))) return false;
    if (FAILED(D3DCompile(kShaderSrc, strlen(kShaderSrc), nullptr, nullptr, nullptr, "PSOvl",  "ps_4_0", 0, 0, &opsb, &err))) return false;
    if (FAILED(gApp.device->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &gApp.vs))) return false;
    if (FAILED(gApp.device->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &gApp.ps))) return false;
    if (FAILED(gApp.device->CreateVertexShader(ovsb->GetBufferPointer(), ovsb->GetBufferSize(), nullptr, &gApp.ovlVs))) return false;
    if (FAILED(gApp.device->CreatePixelShader(opsb->GetBufferPointer(), opsb->GetBufferSize(), nullptr, &gApp.ovlPs))) return false;

    D3D11_DEPTH_STENCIL_DESC dsd{};
    dsd.DepthEnable = FALSE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    if (FAILED(gApp.device->CreateDepthStencilState(&dsd, &gApp.noDepthState))) return false;

    D3D11_BLEND_DESC bld{};
    bld.RenderTarget[0].BlendEnable = TRUE;
    bld.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bld.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bld.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bld.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bld.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    bld.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bld.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(gApp.device->CreateBlendState(&bld, &gApp.alphaBlendState))) return false;

    // Unit 2D quad [0..1] in XY for in-window Advisor AVI overlay
    const lc::VertexPNU quadVerts[6] = {
        {0, 1, 0, 0, 0, -1, 0, 0},
        {1, 1, 0, 0, 0, -1, 1, 0},
        {1, 0, 0, 0, 0, -1, 1, 1},
        {0, 1, 0, 0, 0, -1, 0, 0},
        {1, 0, 0, 0, 0, -1, 1, 1},
        {0, 0, 0, 0, 0, -1, 0, 1},
    };
    D3D11_BUFFER_DESC qbd{sizeof(quadVerts), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA qi{quadVerts, 0, 0};
    if (FAILED(gApp.device->CreateBuffer(&qbd, &qi, &gApp.quadVb))) return false;

    D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    if (FAILED(gApp.device->CreateInputLayout(layout, 3, vsb->GetBufferPointer(), vsb->GetBufferSize(), &gApp.inputLayout))) return false;

    D3D11_BUFFER_DESC cbd{sizeof(FrameCB), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    if (FAILED(gApp.device->CreateBuffer(&cbd, nullptr, &gApp.cb))) return false;

    D3D11_SAMPLER_DESC spd{};
    spd.Filter = D3D11_FILTER_ANISOTROPIC;
    spd.AddressU = spd.AddressV = spd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    spd.MaxAnisotropy = 16;
    spd.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(gApp.device->CreateSamplerState(&spd, &gApp.sampler))) return false;

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    if (FAILED(gApp.device->CreateRasterizerState(&rd, &gApp.rast))) return false;

    D3D11_RASTERIZER_DESC rdc{};
    rdc.FillMode = D3D11_FILL_SOLID;
    rdc.CullMode = D3D11_CULL_BACK;
    rdc.FrontCounterClockwise = TRUE; // Krisalis meshes with Y-flip are CCW front-facing in LH space
    rdc.DepthClipEnable = TRUE;
    if (FAILED(gApp.device->CreateRasterizerState(&rdc, &gApp.rastCullBack))) return false;

    uint8_t white[4] = {255, 255, 255, 255};
    gApp.whiteTex = createSrvFromRGBA(gApp.device.Get(), 1, 1, white);
    gApp.shadowTex = createContactShadowTex();
    return true;
}

static bool loadAssets() {
    if (!createUnitBox(gApp.unitBox)) return false;

    // Theme 0: Staunton (loose files)
    {
        ThemeData& th = gApp.themes[THEME_STAUNTON];
        th.displayName = L"Staunton";
        th.midiRelPath = "staunton\\stune.mid";
        th.advisorAviRelPath[0] = L"Advisors\\blueking.avi";
        th.advisorAviRelPath[1] = L"Advisors\\redking.avi";
        th.advisorClips[0] = {0, 40,  41, 85,  86, 120, 121, 160};
        th.advisorClips[1] = {0, 40,  41, 85,  86, 120, 121, 160};
        th.bgColor[0] = 0.10f; th.bgColor[1] = 0.13f; th.bgColor[2] = 0.18f; th.bgColor[3] = 1.0f;
        th.plinthColor = {0.28f, 0.17f, 0.09f, 1.0f};
        th.floorColor  = {0.07f, 0.09f, 0.13f, 1.0f};
        th.pieceScale = 0.80f;

        std::string bdir = gApp.gameRoot + "\\staunton\\boardsquares\\";
        th.sqTex[0]     = loadBmpSrv(bdir + "chess1.bmp");
        th.sqTex[1]     = loadBmpSrv(bdir + "chess2.bmp");
        th.sqBlueTex[0] = loadBmpSrv(bdir + "chess1blue.bmp");
        th.sqBlueTex[1] = loadBmpSrv(bdir + "chess2blue.bmp");
        th.sqRedTex[0]  = loadBmpSrv(bdir + "chess1red.bmp");
        th.sqRedTex[1]  = loadBmpSrv(bdir + "chess2red.bmp");

        const char* teams[2] = {"blue", "red"};
        Vec4f colors[2] = {
            {0.96f, 0.96f, 0.98f, 1.0f}, // Classic White Staunton (blue0000.bmp is white)
            {1.35f, 1.35f, 1.45f, 1.0f}, // Classic Glossy Black Staunton (red0000.bmp is charcoal 49,49,49)
        };
        const char* names[7] = {"", "pawn", "rook", "knight", "bishop", "queen", "king"};
        int loaded = 0;
        for (int t = 0; t < 2; ++t) {
            std::string folder = gApp.gameRoot + "\\staunton\\" + teams[t];
            for (int p = 1; p <= 6; ++p) {
                if (loadPieceMesh(folder, names[p], teams[t], colors[t], th.pieces[t][p])) ++loaded;
            }
        }
        // Load Staunton scene0/hills backdrop (King's Study room; scale 0.44 fits round wooden table cleanly under 320x320 board)
        th.hasScenery[0] = loadPieceMesh(
            gApp.gameRoot + "\\staunton\\scene0", "hills", "hills", {1.0f, 1.0f, 1.0f, 1.0f}, th.scenery[0]);
        th.activeScene = 0;
        th.sceneCount = 1;
        th.sceneryScale[0] = 0.44f;
        th.sceneryYOffset[0] = 4.2f;
        // Load Staunton animated Advisor flagpole banners (staunton/streams/{blueflag,redflag}/*.tga)
        for (int side = 0; side < 2; ++side) {
            th.flagFrames[side].clear();
            std::string fdir = gApp.gameRoot + "\\staunton\\streams\\" + (side == 0 ? "blueflag\\" : "redflag\\");
            for (int fi = 1; fi <= 10; ++fi) {
                char fn[64];
                std::snprintf(fn, sizeof(fn), "Staunton%s%03d.tga", side == 0 ? "BLUE" : "RED", fi);
                if (auto srv = loadTgaSrv(fdir + fn)) th.flagFrames[side].push_back(srv);
            }
        }
        th.loaded = (loaded == 12);
    }

    // Theme 1: Pirates (live from pirates.res)
    const float piratesBg[4] = {0.42f, 0.72f, 0.94f, 1.0f};
    loadThemeFromRes(gApp.themes[THEME_PIRATES], gApp.piratesRes, gApp.gameRoot + "\\pirates.res",
                     "pirates", L"Pirates", "staunton\\ptune.MID",
                     L"Advisors\\admiral.avi", L"Advisors\\pirate.avi",
                     piratesBg, {0.24f, 0.16f, 0.08f, 1.0f}, {0.06f, 0.34f, 0.56f, 1.0f}, 1.25f);
    gApp.themes[THEME_PIRATES].advisorClips[0] = {0, 39,  40, 69,  70, 109, 110, 152}; // admiral.avi (153f)
    gApp.themes[THEME_PIRATES].advisorClips[1] = {0, 31,  32, 61,  62,  98,  99, 136}; // pirate.avi  (137f)

    // Theme 2: Western (live from western.res)
    const float westernBg[4] = {0.48f, 0.74f, 0.92f, 1.0f};
    loadThemeFromRes(gApp.themes[THEME_WESTERN], gApp.westernRes, gApp.gameRoot + "\\western.res",
                     "western", L"Western", "staunton\\wtune.mid",
                     L"Advisors\\sherriff.avi", L"Advisors\\baddude.avi",
                     westernBg, {0.32f, 0.19f, 0.09f, 1.0f}, {0.58f, 0.41f, 0.24f, 1.0f}, 1.20f);
    gApp.themes[THEME_WESTERN].advisorClips[0] = {0, 39,  40, 74,  75, 114, 115, 154}; // sherriff.avi (155f)
    gApp.themes[THEME_WESTERN].advisorClips[1] = {0, 39,  40, 74,  75, 119, 120, 144}; // baddude.avi  (145f)

    gApp.tutorial.init(gApp.gameRoot);
    if (gApp.tutorial.hasVoiceovers) gApp.resTotalFiles += gApp.tutorial.tutorialRes.entries().size();

    load2DPieceSprites();

    // Load original 3D Tutorial Bookroom (menus/bookroom/)
    {
        std::string bdir = gApp.gameRoot + "\\menus\\bookroom";
        gApp.hasBookroom = loadPieceMesh(bdir, "3BooksRoom", "books", {1.0f, 1.0f, 1.0f, 1.0f}, gApp.bookroomMesh);
        loadPieceMesh(bdir, "3BooksSelectables.tutor-book-1-bottom-half", "books", {1.0f, 1.0f, 1.0f, 1.0f}, gApp.bookMeshes[0]);
        loadPieceMesh(bdir, "3BooksSelectables.tutor-book-2-bottom-half", "books", {1.0f, 1.0f, 1.0f, 1.0f}, gApp.bookMeshes[1]);
        loadPieceMesh(bdir, "3BooksSelectables.tutor-book-3-bottom-half", "books", {1.0f, 1.0f, 1.0f, 1.0f}, gApp.bookMeshes[2]);
        loadPieceMesh(bdir, "BronzeCrown1", "books", {1.0f, 1.0f, 1.0f, 1.0f}, gApp.crownMeshes[0]);
        loadPieceMesh(bdir, "SilverCrown2", "books", {1.0f, 1.0f, 1.0f, 1.0f}, gApp.crownMeshes[1]);
        loadPieceMesh(bdir, "GoldCrown3",   "books", {1.0f, 1.0f, 1.0f, 1.0f}, gApp.crownMeshes[2]);
    }

    // Load original 3D Name Registration Screen (menus/register/) & all authentic 2D UI windows
    {
        std::string rdir = gApp.gameRoot + "\\menus\\register";
        gApp.hasRegScreen = loadPieceMesh(rdir, "Registration Screen", "register", {1.0f, 1.0f, 1.0f, 1.0f}, gApp.regScreenMesh);
        std::string mdir = gApp.gameRoot + "\\menus\\";
        std::string gdir = gApp.gameRoot + "\\Graphics\\";
        std::string mb   = gdir + "menubits\\";
        std::string qs   = mdir + "QuickStart\\";
        std::string sb   = mdir + "scrapbook\\";

        gApp.tickIcon      = loadTgaSrv(mdir + "Tick.tga");
        gApp.crossIcon     = loadTgaSrv(mdir + "Cross.tga");
        gApp.ui.tick       = gApp.tickIcon;
        gApp.ui.cross      = gApp.crossIcon;
        gApp.ui.plus       = loadTgaSrv(mdir + "Plus.tga");
        gApp.ui.minus      = loadTgaSrv(mdir + "Minus.tga");
        gApp.ui.dustbin    = loadTgaSrv(gdir + "Dustbin2.tga");
        gApp.ui.pageLeft   = loadTgaSrv(mdir + "Page Turn (Left).tga");
        gApp.ui.pageRight  = loadTgaSrv(mdir + "Page Turn (Right).tga");

        // 9-slice original dialog frame
        gApp.ui.frameTL = loadTgaSrv(mb + "Menu-Top-Left.tga");
        gApp.ui.frameT  = loadTgaSrv(mb + "Menu-Top.tga");
        gApp.ui.frameTR = loadTgaSrv(mb + "Menu-Top-Right.tga");
        gApp.ui.frameL  = loadTgaSrv(mb + "Menu-Left.tga");
        gApp.ui.frameC  = loadTgaSrv(mb + "Menu-Centre.tga");
        gApp.ui.frameR  = loadTgaSrv(mb + "Menu-Right.tga");
        gApp.ui.frameBL = loadTgaSrv(mb + "Menu-Bottom-Left.tga");
        gApp.ui.frameB  = loadTgaSrv(mb + "Menu-Bottom.tga");
        gApp.ui.frameBR = loadTgaSrv(mb + "Menu-Bottom-Right.tga");

        // QuickStart & Story portraits
        gApp.ui.themePic[THEME_STAUNTON] = loadTgaSrv(qs + "Staunton Picture.tga");
        gApp.ui.themePic[THEME_PIRATES]  = loadTgaSrv(qs + "Pirate Picture.tga");
        gApp.ui.themePic[THEME_WESTERN]  = loadTgaSrv(qs + "Western Picture.tga");

        gApp.ui.boardPic[THEME_STAUNTON][0] = loadTgaSrv(qs + "Staunton.tga");
        gApp.ui.boardPic[THEME_PIRATES][0]  = loadTgaSrv(qs + "Garrison.tga");
        gApp.ui.boardPic[THEME_PIRATES][1]  = loadTgaSrv(qs + "Raft.tga");
        gApp.ui.boardPic[THEME_PIRATES][2]  = loadTgaSrv(qs + "Beach.tga");
        gApp.ui.boardPic[THEME_WESTERN][0]  = loadTgaSrv(qs + "SilverCity.tga");
        gApp.ui.boardPic[THEME_WESTERN][1]  = loadTgaSrv(qs + "Rattlesnake.tga");
        gApp.ui.boardPic[THEME_WESTERN][2]  = loadTgaSrv(qs + "Legoredo.tga");

        gApp.ui.kingSide[THEME_STAUNTON][0] = loadTgaSrv(qs + "Staunton King (White).tga");
        gApp.ui.kingSide[THEME_STAUNTON][1] = loadTgaSrv(qs + "Staunton King (Black).tga");
        gApp.ui.kingSide[THEME_PIRATES][0]  = loadTgaSrv(qs + "Pirate King (Blue).tga");
        gApp.ui.kingSide[THEME_PIRATES][1]  = loadTgaSrv(qs + "Pirate King (Red).tga");
        gApp.ui.kingSide[THEME_WESTERN][0]  = loadTgaSrv(qs + "Western King (Blue).tga");
        gApp.ui.kingSide[THEME_WESTERN][1]  = loadTgaSrv(qs + "Western King (Red).tga");

        gApp.ui.humanIcon    = loadTgaSrv(qs + "Human.tga");
        gApp.ui.computerIcon = loadTgaSrv(qs + "Computer.tga");
        gApp.ui.dunceIcon    = loadTgaSrv(qs + "Dunce.tga");
        gApp.ui.cleverIcon   = loadTgaSrv(qs + "Clever.tga");
        gApp.ui.slideEnd     = loadTgaSrv(qs + "SlideBarEnd.tga");
        gApp.ui.slideMid     = loadTgaSrv(qs + "SlideBarMiddle.tga");
        gApp.ui.slideBall    = loadTgaSrv(qs + "SlideBarBall.tga");

        gApp.ui.iconSave    = loadTgaSrv(mb + "Save (3D).tga");
        gApp.ui.iconLoad    = loadTgaSrv(mb + "Load (3D).tga");
        gApp.ui.iconOptions = loadTgaSrv(mb + "Options (3D).tga");
        gApp.ui.iconSwap    = loadTgaSrv(mb + "Swap Sides (3D).tga");
        gApp.ui.iconSetup   = loadTgaSrv(mb + "SetUpBoard (3D).tga");
        gApp.ui.iconHints   = loadTgaSrv(mb + "ShowPossibleMoves (3D).tga");

        gApp.ui.certStaunton = loadTgaSrv(sb + "Certificates\\Staunton Cert.tga");
        gApp.ui.certPirate   = loadTgaSrv(sb + "Certificates\\Pirate Cert.tga");
        gApp.ui.certWestern  = loadTgaSrv(sb + "Certificates\\Western Cert.tga");
        gApp.ui.certSeal     = loadTgaSrv(sb + "Certificates\\Seal.tga");

        static const char* kAtt[6] = {"Pawn", "Rook", "Knight", "Bishop", "Queen", "King"};
        static const char* kVic[5] = {"Pawn", "Rook", "Knight", "Bishop", "Queen"};
        for (int a = 0; a < 6; ++a) {
            for (int v = 0; v < 5; ++v) {
                std::string fn = std::string(kAtt[a]) + "Takes" + kVic[v] + ".tga";
                gApp.ui.scrapThumbs[0][a * 5 + v] = loadTgaSrv(sb + "thumbs\\Pirates\\" + fn);
                gApp.ui.scrapThumbs[1][a * 5 + v] = loadTgaSrv(sb + "thumbs\\Western\\" + fn);
            }
        }

        gApp.regPanel.init(860, 480, gApp.device.Get());
        gApp.roomBanner.init(860, 64, gApp.device.Get());
        gApp.roomHeader.init(860, 56, gApp.device.Get());
        gApp.dialogCanvas.init(900, 560, gApp.device.Get());
        gApp.toastPanel.init(560, 56, gApp.device.Get());
    }

    // Load original 3D King's Room Main Menu Hub (menus/room/ & menus/room/king/)
    {
        std::string kdir = gApp.gameRoot + "\\menus\\room";
        gApp.hasKingsRoom = loadPieceMesh(kdir, "OptionsRoom.Group01", "room", {1.0f, 1.0f, 1.0f, 1.0f}, gApp.kingsRoomMesh);
        loadPieceMesh(kdir, "AllSelectables.Curtains",     "room", {1.0f, 1.0f, 1.0f, 1.0f}, gApp.kingsRoomDecor[0]);
        loadPieceMesh(kdir, "AllSelectables.painting",     "room", {1.0f, 1.0f, 1.0f, 1.0f}, gApp.kingsRoomDecor[1]);
        loadPieceMesh(kdir, "AllSelectables.castle-group", "room", {1.0f, 1.0f, 1.0f, 1.0f}, gApp.kingsRoomDecor[2]);
        loadPieceMesh(kdir + "\\king", "king",       "king",       {1.0f, 1.0f, 1.0f, 1.0f}, gApp.kingCharMesh);
        loadPieceMesh(kdir + "\\king", "GoldCrown1", "goldcrown1", {1.0f, 1.0f, 1.0f, 1.0f}, gApp.kingCrownMesh);
        // Load animated 3D LEGO King skeletal rig + Wave / Stood / Talk / Hooray clips!
        {
            std::string kingDir = kdir + "\\king";
            std::vector<uint8_t> kmsh, kfmp, klocData, aData;
            if (lc::readBinaryFile(kingDir + "\\king.msh", kmsh)) {
                lc::readBinaryFile(kingDir + "\\king.fmp", kfmp);
                lc::LocData kloc{};
                if (lc::readBinaryFile(kingDir + "\\king.loc", klocData)) lc::loadLoc(klocData, kloc);
                gApp.kingSkel.build(kmsh, kfmp, kloc, gApp.device.Get(),
                    [&](const std::string& fn, uint32_t tcaIdx) -> ComPtr<ID3D11ShaderResourceView> {
                        std::vector<uint8_t> bd;
                        if (!lc::readBinaryFile(kingDir + "\\" + fn, bd)) return nullptr;
                        return loadBmpSrvWithLoc(bd, kloc, tcaIdx);
                    });
                if (lc::readBinaryFile(kingDir + "\\Stood.ani",  aData)) gApp.kingStoodAni.load(aData);
                if (lc::readBinaryFile(kingDir + "\\Wave.ani",   aData)) gApp.kingWaveAni.load(aData);
                if (lc::readBinaryFile(kingDir + "\\Talk.ani",   aData)) gApp.kingTalkAni.load(aData);
                if (lc::readBinaryFile(kingDir + "\\Hooray.ani", aData)) gApp.kingHoorayAni.load(aData);
            }
        }

        // Authentic 8 clickable objects in the 1998 King's Study!
        gApp.roomHotspots.clear();
        struct HsDef { const char* msh; const wchar_t* label; const wchar_t* wav; Vec3f center; float rad; int aid; };
        const HsDef defs[] = {
            {"AllSelectables.chess-board",  L"CHESSBOARD — Quick Start Match Setup",      L"menus\\sounds\\MM_Quik.wav",  {  560.0f,  620.0f, 1420.0f}, 105.0f, 0},
            {"AllSelectables.DrawString",   L"CURTAINS — Pirates & Western Story Mode",   L"menus\\sounds\\MM_Story.wav", {  720.0f, 1340.0f, 4150.0f}, 110.0f, 1},
            {"AllSelectables.OpenBook",     L"TUTORIAL BOOK — How to Play & Puzzles",     L"menus\\sounds\\MM_Tut.wav",   { 1650.0f,  960.0f, 3800.0f}, 110.0f, 2},
            {"AllSelectables.ScrapPaper",   L"SCRAPBOOK — Cutscene Album & Certificates", L"menus\\sounds\\MM_Scrap.wav", {-1406.0f,  110.0f,  380.0f}, 105.0f, 3},
            {"AllSelectables.Chest Bottom", L"TREASURE CHEST — Load Saved Game",          L"menus\\sounds\\MM_Load.wav",  {-1560.0f,  520.0f, 3050.0f}, 115.0f, 4},
            {"AllSelectables.crystal ball", L"CRYSTAL BALL — Settings & Options",         L"menus\\sounds\\MM_Setup.wav", { 1350.0f,  880.0f,  220.0f},  95.0f, 5},
            {"AllSelectables.Scroll",       L"QUILL & SCROLL — Change Player",            L"menus\\sounds\\MM_Reg.wav",   {-2100.0f,  800.0f, 1200.0f}, 105.0f, 6},
            {"AllSelectables.TrapDoor",     L"TRAP DOOR — Exit LEGO Chess",               L"menus\\sounds\\MM_Quit.wav",  { -224.0f,  160.0f,  482.0f},  95.0f, 7},
        };
        for (const auto& df : defs) {
            RoomHotspot h{};
            h.label = df.label;
            h.voiceWav = df.wav;
            h.worldCenter = df.center;
            h.pickRadiusPx = df.rad;
            h.actionId = df.aid;
            loadPieceMesh(kdir, df.msh, "room", {1.0f, 1.0f, 1.0f, 1.0f}, h.mesh);
            gApp.roomHotspots.push_back(std::move(h));
        }
    }

    // Load authentic 32-bit TGA in-game top HUD toolbar icons
    std::string gfx = gApp.gameRoot + "\\Graphics\\";
    const std::pair<std::string, int> iconSpecs[] = {
        {gfx + "option\\Option.tga",                    0}, // In-Game Options / Pause Menu
        {gfx + "boardicon\\2d-3d0000.tga",              1}, // 2D / 3D board toggle
        {gfx + "camera\\CameraIcona0000.tga",           2}, // Camera preset
        {gfx + "menubits\\ShowPossibleMoves (3D).tga",  3}, // Toggle Possible Moves
        {gfx + "menubits\\Suggest Move (3D).tga",       4}, // Suggest Move (AI Hint)
        {gfx + "menubits\\Take Back Move (3D).tga",     5}, // Take Back Move (Undo)
        {gfx + "menubits\\Resign.tga",                  6}, // Resign (with Confirmation Dialog!)
    };
    gApp.hudButtons.clear();
    for (const auto& [path, aid] : iconSpecs) {
        if (auto srv = loadTgaSrv(path)) {
            HudButton btn{};
            btn.icon = srv;
            btn.actionId = aid;
            gApp.hudButtons.push_back(btn);
        }
    }

    return gApp.themes[THEME_STAUNTON].loaded;
}

static void updateTitle() {
    wchar_t buf[360];
    if (gApp.cutscene.active) {
        std::wstring cname(gApp.cutscene.name.begin(), gApp.cutscene.name.end());
        std::swprintf(buf, 360,
            L"LEGO Chess 64-bit | CUTSCENE: %s (Frame %d/%u) | Press SPACE or CLICK to skip",
            cname.c_str(), static_cast<int>(gApp.cutscene.frameFloat), gApp.cutscene.numFrames);
        if (gApp.hwnd) SetWindowTextW(gApp.hwnd, buf);
        return;
    }

    if (gApp.screen == SCREEN_REGISTER) {
        std::swprintf(buf, 360,
            L"LEGO Chess 64-bit | Name Registration — Type your name and press ENTER (or click the green Tick)");
        if (gApp.hwnd) SetWindowTextW(gApp.hwnd, buf);
        return;
    }
    if (gApp.screen == SCREEN_KINGS_ROOM) {
        std::swprintf(buf, 360,
            L"LEGO Chess 64-bit | The King's Study — Welcome, %s! Click any object in the room (Theme: %s)",
            gApp.playerName.c_str(), gApp.themes[gApp.activeTheme].displayName);
        if (gApp.hwnd) SetWindowTextW(gApp.hwnd, buf);
        return;
    }
    if (gApp.screen == SCREEN_BOOKROOM) {
        std::swprintf(buf, 360,
            L"LEGO Chess 64-bit | 3D KING'S LIBRARY (Bookroom) | Click a Book or press 1, 2, 3 | Esc=King's Study");
        if (gApp.hwnd) SetWindowTextW(gApp.hwnd, buf);
        return;
    }
    if (gApp.promoPending) {
        std::swprintf(buf, 360,
            L"PAWN PROMOTION! Click a piece or press [Q]ueen, [R]ook, [B]ishop, or [N]ight");
        if (gApp.hwnd) SetWindowTextW(gApp.hwnd, buf);
        return;
    }
    if (gApp.tutorial.active && !gApp.tutorial.puzzles.empty()) {
        const auto& pz = gApp.tutorial.puzzles[gApp.tutorial.currentIdx % gApp.tutorial.puzzles.size()];
        std::swprintf(buf, 360,
            L"TUTORIAL PUZZLE %d/%zu: %s | %s | ([ / ] Prev/Next, P=Exit Tutorial)",
            gApp.tutorial.currentIdx + 1, gApp.tutorial.puzzles.size(), pz.title, pz.objective);
        if (gApp.hwnd) SetWindowTextW(gApp.hwnd, buf);
        return;
    }

    auto st = gApp.engine.status();
    const wchar_t* stStr = L"";
    switch (st) {
        case chess::GameStatus::Playing:
            stStr = (gApp.engine.turn == chess::WHITE) ? L"Blue's Turn" : L"Red's Turn"; break;
        case chess::GameStatus::Check:
            stStr = (gApp.engine.turn == chess::WHITE) ? L"Blue in CHECK!" : L"Red in CHECK!"; break;
        case chess::GameStatus::CheckmateWhiteWins: stStr = L"CHECKMATE - BLUE WINS!"; break;
        case chess::GameStatus::CheckmateBlackWins: stStr = L"CHECKMATE - RED WINS!"; break;
        case chess::GameStatus::Stalemate:          stStr = L"STALEMATE - DRAW!"; break;
    }
    const wchar_t* diffNames[4] = {L"Novice", L"Casual", L"Club", L"Master"};
    const ThemeData& th = gApp.themes[gApp.activeTheme];
    if (gApp.campaignMode) {
        std::swprintf(buf, 360,
            L"CAMPAIGN Stage %d/6 [%s #%d] | %s | AI: %s | [G]Exit Campaign [P]uzzles [C]utscene [M]usic",
            gApp.campaignStage + 1, th.displayName, th.activeScene + 1, stStr, diffNames[gApp.aiDifficulty - 1]);
    } else {
        std::swprintf(buf, 360,
            L"LEGO Chess 64-bit [%s #%d] | %s | %s (%s) | [P]uzzles [G]Campaign [T]heme [B]ackdrop [C]utscene [M]usic",
            th.displayName, th.activeScene + 1, stStr, gApp.vsAI ? L"vs AI" : L"2P",
            diffNames[gApp.aiDifficulty - 1]);
    }
    if (gApp.hwnd) SetWindowTextW(gApp.hwnd, buf);
}

static const char* pieceTypeToCutName(chess::PieceType t) {
    switch (t) {
        case chess::PAWN:   return "pawn";
        case chess::ROOK:   return "rook";
        case chess::KNIGHT: return "knight";
        case chess::BISHOP: return "bishop";
        case chess::QUEEN:  return "queen";
        case chess::KING:   return "king";
        default:            return "pawn";
    }
}

static void renderRegisterUi();
static void renderActiveModalDialog();
static void openDialog(ActiveDialog dlg);
static void closeDialog();
static void showToast(const std::wstring& msg, float sec = 2.6f);
static void triggerGameOverDialog(bool resignedByHuman);
static void syncActiveProfileToApp();
static bool hitTestUiRects(int mx, int my, int& outAction, int& outParam);
static void handleUiAction(int action, int param);

static bool startCaptureCutscene(int themeId, const std::string& matchup, bool blueWins = true) {
    lc::ResArchive* res = nullptr;
    std::string prefix;
    if (themeId == THEME_PIRATES)      { res = &gApp.piratesRes; prefix = "pirates"; }
    else if (themeId == THEME_WESTERN) { res = &gApp.westernRes; prefix = "western"; }
    else return false;

    std::string folder = prefix + "/" + matchup;
    bool ok = gApp.cutscene.load(*res, folder, gApp.gameRoot, gApp.device.Get(), loadBmpSrvWithLoc, blueWins);
    if (ok) {
        gApp.midi.setPaused(true);
        gApp.followCamBlend = 0.0f;
        gApp.followCamInit = false;
        // Automatically unlock this capture animation sticker in the active player's Scrapbook!
        if (!gApp.profiles.profiles.empty()) {
            gApp.profiles.current().unlockedCutscenes.insert(folder);
            gApp.profiles.save();
        }
        updateTitle();
    }
    return ok;
}

static void stopCaptureCutscene() {
    gApp.cutscene.stop();
    gApp.midi.setPaused(false);
    if (gApp.returnDialogAfterCutscene != DLG_NONE) {
        ActiveDialog retDlg = gApp.returnDialogAfterCutscene;
        AppScreen retScr = gApp.returnScreenAfterCutscene;
        gApp.returnDialogAfterCutscene = DLG_NONE;
        gApp.screen = retScr;
        openDialog(retDlg);
        updateTitle();
        return;
    }
    updateTitle();
    if (gApp.screen == SCREEN_GAME && !gApp.tutorial.active) {
        auto st = gApp.engine.status();
        if (st == chess::GameStatus::CheckmateWhiteWins ||
            st == chess::GameStatus::CheckmateBlackWins ||
            st == chess::GameStatus::Stalemate) {
            triggerGameOverDialog(false);
        }
    }
}

static void drawBox(const Mat4& world, const Mat4& vp, ID3D11ShaderResourceView* tex, const Vec4f& tint, float spec = 0.12f, float ambient = 0.80f) {
    UINT stride = sizeof(lc::VertexPNU), offset = 0;
    gApp.ctx->IASetVertexBuffers(0, 1, gApp.unitBox.vb.GetAddressOf(), &stride, &offset);
    gApp.ctx->IASetIndexBuffer(gApp.unitBox.ib.Get(), DXGI_FORMAT_R32_UINT, 0);
    gApp.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    FrameCB cb{};
    cb.worldViewProj = Mat4::transpose(Mat4::mul(world, vp));
    cb.world = Mat4::transpose(world);
    cb.lightDir = {-0.35f, -0.88f, -0.32f};
    cb.useTex = tex ? 1.0f : 0.0f;
    cb.baseColor = tint;
    cb.eyePos = gApp.lastEyePos;
    cb.specular = spec;
    cb.ambient = ambient;
    gApp.ctx->PSSetShaderResources(0, 1, tex ? &tex : gApp.whiteTex.GetAddressOf());
    gApp.ctx->UpdateSubresource(gApp.cb.Get(), 0, nullptr, &cb, 0, 0);
    gApp.ctx->DrawIndexed(gApp.unitBox.batches[0].indexCount, 0, 0);
}

static void drawPiece(const GpuMesh& m, const Mat4& world, const Mat4& vp, const Vec4f& tintOverride, float specular = 0.34f, float ambient = 0.58f) {
    if (!m.vb || !m.ib) return;
    UINT stride = sizeof(lc::VertexPNU), offset = 0;
    gApp.ctx->IASetVertexBuffers(0, 1, m.vb.GetAddressOf(), &stride, &offset);
    gApp.ctx->IASetIndexBuffer(m.ib.Get(), DXGI_FORMAT_R32_UINT, 0);
    gApp.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    Mat4 wvp = Mat4::mul(world, vp);
    for (const auto& b : m.batches) {
        FrameCB cb{};
        cb.worldViewProj = Mat4::transpose(wvp);
        cb.world = Mat4::transpose(world);
        cb.lightDir = {-0.35f, -0.88f, -0.32f};
        cb.baseColor = tintOverride;
        cb.eyePos = gApp.lastEyePos;
        cb.specular = specular;
        cb.alphaKey = b.alphaKey ? 1.0f : 0.0f;
        cb.ambient = ambient;
        auto it = m.textures.find(b.texId);
        if (it != m.textures.end()) {
            cb.useTex = 1.0f;
            gApp.ctx->PSSetShaderResources(0, 1, it->second.GetAddressOf());
        } else {
            cb.useTex = 0.0f;
            gApp.ctx->PSSetShaderResources(0, 1, gApp.whiteTex.GetAddressOf());
        }
        gApp.ctx->UpdateSubresource(gApp.cb.Get(), 0, nullptr, &cb, 0, 0);
        gApp.ctx->DrawIndexed(b.indexCount, b.startIndex, 0);
    }
}

static void drawSkeletalMesh(
    const lc::SkeletalMesh& sm,
    const lc::AniClip& clip,
    float frameFloat,
    bool loop,
    const Mat4& pieceWorld,
    const Mat4& vp,
    const Vec4f& tintOverride,
    float specular = 0.34f,
    float ambient = 0.58f)
{
    if (!sm.valid() || !clip.valid()) return;
    static std::vector<std::array<float, 12>> xf;
    static std::vector<bool> valid;
    clip.evalFrame(frameFloat, loop, sm.nsub, xf, valid);

    Mat4 flipYMat = Mat4::scale(1.0f, -1.0f, 1.0f);
    UINT stride = sizeof(lc::VertexPNU), offset = 0;

    for (uint32_t si = 0; si < sm.nsub && si < sm.submeshes.size(); ++si) {
        if (!valid[si] || sm.submeshes[si].batches.empty()) continue;
        const auto& sub = sm.submeshes[si];
        if (!sub.vb || !sub.ib) continue;

        const auto& d = xf[si];
        Mat4 localK{};
        localK.m[0][0] = d[0]; localK.m[0][1] = d[1]; localK.m[0][2] = d[2]; localK.m[0][3] = 0.0f;
        localK.m[1][0] = d[3]; localK.m[1][1] = d[4]; localK.m[1][2] = d[5]; localK.m[1][3] = 0.0f;
        localK.m[2][0] = d[6]; localK.m[2][1] = d[7]; localK.m[2][2] = d[8]; localK.m[2][3] = 0.0f;
        localK.m[3][0] = d[9]; localK.m[3][1] = d[10]; localK.m[3][2] = d[11]; localK.m[3][3] = 1.0f;

        // Krisalis Y-down -> Y-up local mesh space -> board/room pieceWorld
        Mat4 world = Mat4::mul(Mat4::mul(localK, flipYMat), pieceWorld);
        Mat4 wvp = Mat4::mul(world, vp);

        gApp.ctx->IASetVertexBuffers(0, 1, sub.vb.GetAddressOf(), &stride, &offset);
        gApp.ctx->IASetIndexBuffer(sub.ib.Get(), DXGI_FORMAT_R32_UINT, 0);
        gApp.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        for (const auto& b : sub.batches) {
            FrameCB cb{};
            cb.worldViewProj = Mat4::transpose(wvp);
            cb.world = Mat4::transpose(world);
            cb.lightDir = {-0.35f, -0.88f, -0.32f};
            cb.baseColor = tintOverride;
            cb.eyePos = gApp.lastEyePos;
            cb.specular = specular;
            cb.alphaKey = b.alphaKey ? 1.0f : 0.0f;
            cb.ambient = ambient;
            auto it = sm.textures.find(b.texId);
            if (it != sm.textures.end()) {
                cb.useTex = 1.0f;
                gApp.ctx->PSSetShaderResources(0, 1, it->second.GetAddressOf());
            } else {
                cb.useTex = 0.0f;
                gApp.ctx->PSSetShaderResources(0, 1, gApp.whiteTex.GetAddressOf());
            }
            gApp.ctx->UpdateSubresource(gApp.cb.Get(), 0, nullptr, &cb, 0, 0);
            gApp.ctx->DrawIndexed(b.indexCount, b.startIndex, 0);
        }
    }
}

static float lerpAngle(float a, float b, float t) {
    constexpr float kPi = 3.14159265f;
    float diff = std::fmod(b - a + kPi, 2.0f * kPi);
    if (diff < 0.0f) diff += 2.0f * kPi;
    diff -= kPi;
    return a + diff * std::clamp(t, 0.0f, 1.0f);
}

static int pickSquareAtMouse(int mx, int my) {
    Mat4 invVP{};
    if (!Mat4::invert(gApp.lastViewProj, invVP)) return -1;
    float nx = (2.0f * mx) / static_cast<float>(gApp.width) - 1.0f;
    float ny = 1.0f - (2.0f * my) / static_cast<float>(gApp.height);

    Vec4f pNear = Mat4::mulVec({nx, ny, 0.0f, 1.0f}, invVP);
    Vec4f pFar  = Mat4::mulVec({nx, ny, 1.0f, 1.0f}, invVP);
    if (std::fabs(pNear.w) < 1e-6f || std::fabs(pFar.w) < 1e-6f) return -1;
    Vec3f o{pNear.x/pNear.w, pNear.y/pNear.w, pNear.z/pNear.w};
    Vec3f f{pFar.x/pFar.w,   pFar.y/pFar.w,   pFar.z/pFar.w};
    Vec3f d{f.x - o.x, f.y - o.y, f.z - o.z};
    if (std::fabs(d.y) < 1e-6f) return -1;
    float t = -o.y / d.y;
    if (t < 0.0f) return -1;
    float hx = o.x + d.x * t;
    float hz = o.z + d.z * t;
    int c = static_cast<int>(std::floor((hx + kBoardHalf) / kSquareSize));
    int r = static_cast<int>(std::floor((hz + kBoardHalf) / kSquareSize));
    if (!chess::Engine::inBounds(r, c)) return -1;
    return chess::Engine::sq(r, c);
}

static MovePath buildMovePath(
    const chess::Piece (&boardBefore)[64],
    int fromSq,
    int toSq,
    chess::Piece moving,
    bool stopBeforeContact)
{
    MovePath path;
    int r1 = chess::Engine::row(fromSq), c1 = chess::Engine::col(fromSq);
    int r2 = chess::Engine::row(toSq),   c2 = chess::Engine::col(toSq);
    int dr = r2 - r1, dc = c2 - c1;

    std::vector<int> sqPath;
    sqPath.push_back(fromSq);

    if (moving.type == chess::KNIGHT &&
        ((std::abs(dr) == 2 && std::abs(dc) == 1) || (std::abs(dr) == 1 && std::abs(dc) == 2))) {
        int sr = (dr > 0) ? 1 : -1;
        int sc = (dc > 0) ? 1 : -1;
        // Candidate A: 2-square leg first, then 90-degree turn for 1-square leg
        int a1, a2, b1, b2;
        if (std::abs(dr) == 2) {
            a1 = chess::Engine::sq(r1 + sr, c1);
            a2 = chess::Engine::sq(r2,      c1);
            b1 = chess::Engine::sq(r1,      c2);
            b2 = chess::Engine::sq(r1 + sr, c2);
        } else {
            a1 = chess::Engine::sq(r1, c1 + sc);
            a2 = chess::Engine::sq(r1, c2);
            b1 = chess::Engine::sq(r2, c1);
            b2 = chess::Engine::sq(r2, c1 + sc);
        }
        int occA = (!boardBefore[a1].isEmpty() ? 1 : 0) + (!boardBefore[a2].isEmpty() ? 1 : 0);
        int occB = (!boardBefore[b1].isEmpty() ? 1 : 0) + (!boardBefore[b2].isEmpty() ? 1 : 0);
        // Prefer the clearer L-path (ties favor classic 2-then-1 leg)
        if (occB < occA) {
            sqPath.push_back(b1);
            sqPath.push_back(b2);
        } else {
            sqPath.push_back(a1);
            sqPath.push_back(a2);
        }
        sqPath.push_back(toSq);
    } else {
        int steps = std::max(std::abs(dr), std::abs(dc));
        int sr = (dr > 0) ? 1 : (dr < 0 ? -1 : 0);
        int sc = (dc > 0) ? 1 : (dc < 0 ? -1 : 0);
        for (int k = 1; k <= steps; ++k) {
            sqPath.push_back(chess::Engine::sq(r1 + sr * k, c1 + sc * k));
        }
    }

    for (int sq : sqPath) {
        path.pts.push_back(squareToWorld(sq));
    }

    // If approaching a capture cutscene, pull final waypoint back along the final corridor so the two pieces meet face-to-face
    if (stopBeforeContact && path.pts.size() >= 2) {
        Vec3f& last = path.pts.back();
        const Vec3f& prev = path.pts[path.pts.size() - 2];
        float dx = last.x - prev.x, dz = last.z - prev.z;
        float segLen = std::sqrt(dx * dx + dz * dz);
        if (segLen > 24.0f) {
            last.x -= (dx / segLen) * 22.0f;
            last.z -= (dz / segLen) * 22.0f;
        }
    }

    path.finalize();

    // Mark occupied intermediate squares along a Knight's L-path so it leaps cleanly over blocking pieces!
    if (moving.type == chess::KNIGHT && sqPath.size() >= 4) {
        for (size_t i = 1; i + 1 < sqPath.size(); ++i) {
            if (!boardBefore[sqPath[i]].isEmpty()) {
                path.hopDist.push_back(path.cumDist[i]);
            }
        }
    }
    return path;
}

static MovePath buildCastleRookPath(int rkFrom, int rkTo) {
    MovePath path;
    Vec3f a = squareToWorld(rkFrom);
    Vec3f b = squareToWorld(rkTo);
    int r = chess::Engine::row(rkFrom);
    // Gently route the castling Rook around the King toward the near board rim so they never overlap
    float edgeSign = (r == 0) ? -1.0f : 1.0f;
    Vec3f mid{(a.x + b.x) * 0.5f, 0.0f, a.z + edgeSign * 22.0f};
    path.pts = {a, mid, b};
    path.finalize();
    return path;
}

static void sampleMovePath(
    const MovePath& path,
    float u,
    Vec3f& outPos,
    float& outDirX,
    float& outDirZ,
    float& outHopY)
{
    outHopY = 0.0f;
    outDirX = 0.0f;
    outDirZ = 1.0f;
    if (path.pts.empty()) { outPos = {0, 0, 0}; return; }
    if (path.pts.size() == 1 || path.totalLen < 1e-4f) { outPos = path.pts[0]; return; }

    float uc = std::clamp(u, 0.0f, 1.0f);
    float ease = uc * uc * (3.0f - 2.0f * uc);
    float blendU = 0.78f * uc + 0.22f * ease;
    float d = blendU * path.totalLen;

    // Locate active polyline segment
    size_t seg = 0;
    for (size_t i = 0; i + 1 < path.cumDist.size(); ++i) {
        if (d <= path.cumDist[i + 1] || i + 2 == path.cumDist.size()) {
            seg = i;
            break;
        }
    }
    float s0 = path.cumDist[seg], s1 = path.cumDist[seg + 1];
    float segLen = std::max(1e-4f, s1 - s0);
    float lt = std::clamp((d - s0) / segLen, 0.0f, 1.0f);

    const Vec3f& p0 = path.pts[seg];
    const Vec3f& p1 = path.pts[seg + 1];
    outPos = {p0.x + (p1.x - p0.x) * lt, 0.0f, p0.z + (p1.z - p0.z) * lt};
    outDirX = (p1.x - p0.x) / segLen;
    outDirZ = (p1.z - p0.z) / segLen;

    // Smooth quadratic Bezier corner fillet wherever the path bends (e.g., Knight 90-degree L-turn!)
    constexpr float kCornerRad = 15.0f;
    for (size_t k = 1; k + 1 < path.pts.size(); ++k) {
        float dk = path.cumDist[k];
        float lenIn  = path.cumDist[k] - path.cumDist[k - 1];
        float lenOut = path.cumDist[k + 1] - path.cumDist[k];
        if (lenIn < 1e-3f || lenOut < 1e-3f) continue;

        float inX  = (path.pts[k].x - path.pts[k - 1].x) / lenIn;
        float inZ  = (path.pts[k].z - path.pts[k - 1].z) / lenIn;
        float outX = (path.pts[k + 1].x - path.pts[k].x) / lenOut;
        float outZ = (path.pts[k + 1].z - path.pts[k].z) / lenOut;
        if (inX * outX + inZ * outZ > 0.98f) continue; // straight collinear waypoint, no bend

        float rIn  = std::min(kCornerRad, lenIn * 0.45f);
        float rOut = std::min(kCornerRad, lenOut * 0.45f);
        float sIn = dk - rIn, sOut = dk + rOut;
        if (d >= sIn && d <= sOut && sOut > sIn + 1e-4f) {
            float bt = (d - sIn) / (sOut - sIn);
            float omt = 1.0f - bt;
            Vec3f pIn {path.pts[k].x - inX  * rIn,  0.0f, path.pts[k].z - inZ  * rIn};
            Vec3f pOut{path.pts[k].x + outX * rOut, 0.0f, path.pts[k].z + outZ * rOut};
            outPos.x = omt * omt * pIn.x + 2.0f * omt * bt * path.pts[k].x + bt * bt * pOut.x;
            outPos.z = omt * omt * pIn.z + 2.0f * omt * bt * path.pts[k].z + bt * bt * pOut.z;
            float tx = 2.0f * omt * (path.pts[k].x - pIn.x) + 2.0f * bt * (pOut.x - path.pts[k].x);
            float tz = 2.0f * omt * (path.pts[k].z - pIn.z) + 2.0f * bt * (pOut.z - path.pts[k].z);
            float tLen = std::sqrt(tx * tx + tz * tz);
            if (tLen > 1e-4f) { outDirX = tx / tLen; outDirZ = tz / tLen; }
            break;
        }
    }

    // Smooth obstacle hop over any occupied intermediate tiles (Knight jumping over pieces)
    for (float hd : path.hopDist) {
        float delta = std::fabs(d - hd);
        if (delta < 32.0f) {
            float c = std::cos((delta / 32.0f) * 1.5707963f);
            outHopY = std::max(outHopY, c * c * 38.0f);
        }
    }
}

static void executeMoveWithFX(const chess::Move& m) {
    // Snapshot board occupancy BEFORE applying the move so Knight L-paths know which intermediate tiles are occupied
    chess::Piece boardBefore[64];
    for (int i = 0; i < 64; ++i) boardBefore[i] = gApp.engine.board[i];

    chess::Piece moving = gApp.engine.board[m.from];
    chess::Piece captured = gApp.engine.applyMoveRaw(m);

    int r1 = chess::Engine::row(m.from), c1 = chess::Engine::col(m.from);
    int c2 = chess::Engine::col(m.to);
    int rkFrom = -1, rkTo = -1;
    if (moving.type == chess::KING && std::abs(c2 - c1) == 2) {
        if (c2 > c1) { rkFrom = chess::Engine::sq(r1, 7); rkTo = chess::Engine::sq(r1, 5); }
        else         { rkFrom = chess::Engine::sq(r1, 0); rkTo = chess::Engine::sq(r1, 3); }
    }

    int capSq = m.isEnPassant ? chess::Engine::sq(r1, c2) : m.to;
    bool willCutscene = !captured.isEmpty() && !gApp.tutorial.active && gApp.cutscenesEnabled &&
                        (gApp.activeTheme == THEME_PIRATES || gApp.activeTheme == THEME_WESTERN);
    std::string matchup;
    if (willCutscene) {
        matchup = std::string(pieceTypeToCutName(moving.type)) + "v" + pieceTypeToCutName(captured.type);
    }

    MovePath mainPath = buildMovePath(boardBefore, m.from, m.to, moving, willCutscene);
    MovePath rookPath = (rkFrom >= 0 && rkTo >= 0) ? buildCastleRookPath(rkFrom, rkTo) : MovePath{};
    float pathTiles = std::max(1.0f, mainPath.totalLen / kSquareSize);

    const ThemeData& th = gApp.themes[gApp.activeTheme];
    bool hasWalkAni = th.skelPieces[moving.color][moving.type].valid() &&
                      th.walkAnis[moving.color][moving.type].valid();
    float dur = hasWalkAni
        ? std::clamp(0.55f + pathTiles * 0.28f, 0.72f, 2.05f)
        : std::clamp(0.32f + pathTiles * 0.08f, 0.36f, 0.78f);

    auto st = gApp.engine.status();
    gApp.anim = {};
    gApp.anim.active = true;
    gApp.anim.fromSq = m.from;
    gApp.anim.toSq = m.to;
    gApp.anim.elapsed = 0.0f;
    gApp.anim.duration = dur;
    gApp.anim.piece = moving;
    gApp.anim.rookFromSq = rkFrom;
    gApp.anim.rookToSq = rkTo;
    gApp.anim.isKnightJump = (moving.type == chess::KNIGHT);
    gApp.anim.mainPath = std::move(mainPath);
    gApp.anim.rookPath = std::move(rookPath);
    gApp.anim.hasCapture = !captured.isEmpty();
    gApp.anim.capturedPiece = captured;
    gApp.anim.capturedSq = capSq;
    gApp.anim.triggerCutsceneOnArrive = willCutscene;
    gApp.anim.cutsceneTheme = gApp.activeTheme;
    gApp.anim.cutsceneMatchup = matchup;
    gApp.anim.postMoveStatus = st;

    // Lock cinematic follow-camera side to whichever side of the piece's path is closest to the viewer
    {
        Vec3f fromP = squareToWorld(m.from);
        Vec3f toP   = squareToWorld(m.to);
        float dx = toP.x - fromP.x, dz = toP.z - fromP.z;
        float len = std::sqrt(dx * dx + dz * dz);
        if (len > 1e-3f) { dx /= len; dz /= len; } else { dx = 0.0f; dz = 1.0f; }
        float perpX = -dz, perpZ = dx;
        float bx = std::cos(gApp.pitch) * std::sin(gApp.yaw) * gApp.distance;
        float bz = -std::cos(gApp.pitch) * std::cos(gApp.yaw) * gApp.distance;
        float midX = (fromP.x + toP.x) * 0.5f, midZ = (fromP.z + toP.z) * 0.5f;
        float sideDot = perpX * (bx - midX) + perpZ * (bz - midZ);
        gApp.followCamSide = (sideDot >= 0.0f) ? 1.0f : -1.0f;
        if (gApp.followCamBlend < 0.05f) gApp.followCamInit = false;
    }
    if (gApp.boredActive && (gApp.boredSq == m.from || gApp.boredSq == m.to || gApp.boredSq == rkFrom || gApp.boredSq == capSq)) {
        gApp.boredActive = false;
        gApp.boredSq = -1;
    }

    gApp.selectedSq = -1;
    gApp.suggestedFrom = -1;
    gApp.suggestedTo = -1;
    gApp.legalForSelected.clear();

    // Interactive Tutorial Puzzle validation
    if (gApp.tutorial.active) {
        if (gApp.tutorial.checkMoveSolved(m, captured, gApp.engine)) {
            gApp.tutorial.solvedMask |= (1 << gApp.tutorial.currentIdx);
            gApp.tutorial.playCorrectVoice(gApp.soundEnabled);
            gApp.advisorBlue.playClip(lc::AdvisorAnim::Happy, false, gApp.ctx.Get());
            gApp.advisorRed.playClip(lc::AdvisorAnim::Sad, false, gApp.ctx.Get());
            gApp.puzzlePendingAdvance = true;
            gApp.puzzleAdvanceTimer = 2.0f;
            saveSettings();
        } else {
            // Wrong puzzle move: boing SFX, Advisor reacts, gently undo so player can retry!
            playSfx(L"sounds\\shhboing.wav");
            gApp.advisorBlue.playClip(lc::AdvisorAnim::Sad, false, gApp.ctx.Get());
            gApp.engine.undoMove();
            gApp.anim.active = false;
            gApp.capFx.active = false;
        }
        updateTitle();
        return;
    }

    // Play walking / galloping sound immediately as the piece sets off!
    if (moving.type == chess::KNIGHT) playSfx(L"sounds\\clipclop.wav");
    else playSfx(L"sounds\\footstep.wav");

    // Campaign stage progression on Checkmate win!
    if (gApp.campaignMode && st == chess::GameStatus::CheckmateWhiteWins) {
        if (gApp.campaignStage < 5) {
            ++gApp.campaignStage;
            saveSettings();
        }
    }

    if (gApp.vsAI && gApp.engine.turn != gApp.humanColor &&
        (st == chess::GameStatus::Playing || st == chess::GameStatus::Check)) {
        gApp.aiThinking = true;
        gApp.aiDelayTimer = 0.55f;
    } else {
        gApp.aiThinking = false;
    }
    updateTitle();
}

static void onMoveAnimArrived() {
    gApp.anim.active = false;
    auto st = gApp.anim.postMoveStatus;
    bool wasCap = gApp.anim.hasCapture;

    bool startedCut = false;
    if (wasCap && gApp.anim.triggerCutsceneOnArrive && !gApp.anim.cutsceneMatchup.empty()) {
        bool blueWins = (gApp.anim.piece.color == chess::WHITE);
        startedCut = startCaptureCutscene(gApp.anim.cutsceneTheme, gApp.anim.cutsceneMatchup, blueWins);
    }

    triggerAdvisorReaction(gApp.anim.piece.color, wasCap, st);

    if (wasCap && !startedCut && !gApp.anim.capturedPiece.isEmpty()) {
        Vec3f fromP = squareToWorld(gApp.anim.fromSq);
        Vec3f toP   = squareToWorld(gApp.anim.capturedSq >= 0 ? gApp.anim.capturedSq : gApp.anim.toSq);
        float dx = toP.x - fromP.x, dz = toP.z - fromP.z;
        float len = std::sqrt(dx * dx + dz * dz);
        if (len > 1e-3f) { dx /= len; dz /= len; } else { dz = 1.0f; }
        gApp.capFx = {true, toP, {dx * 210.0f, 260.0f, dz * 210.0f}, 0.0f, 1.15f, gApp.anim.capturedPiece};
    }

    if (!startedCut) {
        if (st == chess::GameStatus::CheckmateWhiteWins) playSfx(L"staunton\\Win.wav");
        else if (st == chess::GameStatus::CheckmateBlackWins) playSfx(L"staunton\\Lose.wav");
        else if (st == chess::GameStatus::Check) playSfx(L"sounds\\trumpet.wav");
        else if (wasCap) {
            if (gApp.activeTheme == THEME_PIRATES) playSfx(L"sounds\\sboom.wav");
            else if (gApp.activeTheme == THEME_WESTERN) playSfx(L"sounds\\bgun.wav");
            else playSfx(L"sounds\\ow.wav");
        }
        if (!gApp.tutorial.active &&
            (st == chess::GameStatus::CheckmateWhiteWins ||
             st == chess::GameStatus::CheckmateBlackWins ||
             st == chess::GameStatus::Stalemate)) {
            triggerGameOverDialog(false);
        }
    }
}

static void handleBoardClick(int s) {
    if (gApp.aiThinking || gApp.anim.active) return;
    auto st = gApp.engine.status();
    if (st != chess::GameStatus::Playing && st != chess::GameStatus::Check) return;
    if (gApp.vsAI && gApp.engine.turn != gApp.humanColor) return;
    if (s < 0) { gApp.selectedSq = -1; gApp.legalForSelected.clear(); return; }

    // Check if clicking a legal destination
    if (gApp.selectedSq >= 0) {
        for (const auto& m : gApp.legalForSelected) {
            if (m.to == s) {
                // If human pawn promotion (and not in single-move tutorial puzzle), show promotion picker!
                if (m.promo != chess::EMPTY && !gApp.tutorial.active) {
                    gApp.promoPending = true;
                    gApp.promoBaseMove = m;
                    updateTitle();
                    return;
                }
                executeMoveWithFX(m);
                return;
            }
        }
    }

    // Select own piece
    chess::Piece p = gApp.engine.board[s];
    if (!p.isEmpty() && p.color == gApp.engine.turn) {
        gApp.selectedSq = s;
        gApp.legalForSelected = gApp.engine.legalMovesFrom(s);
    } else {
        gApp.selectedSq = -1;
        gApp.legalForSelected.clear();
    }
}

static void drawOverlayRect(float xPx, float yPx, float wPx, float hPx, ID3D11ShaderResourceView* tex, const Vec4f& tint) {
    float fw = static_cast<float>(std::max(1, gApp.width));
    float fh = static_cast<float>(std::max(1, gApp.height));
    // Map [0..1] quad -> NDC [-1..1]
    float sx = (wPx / fw) * 2.0f;
    float sy = (hPx / fh) * 2.0f;
    float tx = (xPx / fw) * 2.0f - 1.0f;
    float ty = 1.0f - ((yPx + hPx) / fh) * 2.0f;

    Mat4 m = Mat4::mul(Mat4::scale(sx, sy, 1.0f), Mat4::translation(tx, ty, 0.0f));
    FrameCB cb{};
    cb.worldViewProj = Mat4::transpose(m);
    cb.world = Mat4::identity();
    cb.useTex = tex ? 1.0f : 0.0f;
    cb.baseColor = tint;

    UINT stride = sizeof(lc::VertexPNU), offset = 0;
    gApp.ctx->IASetVertexBuffers(0, 1, gApp.quadVb.GetAddressOf(), &stride, &offset);
    gApp.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    gApp.ctx->VSSetShader(gApp.ovlVs.Get(), nullptr, 0);
    gApp.ctx->PSSetShader(gApp.ovlPs.Get(), nullptr, 0);
    gApp.ctx->PSSetShaderResources(0, 1, tex ? &tex : gApp.whiteTex.GetAddressOf());
    gApp.ctx->OMSetDepthStencilState(gApp.noDepthState.Get(), 0);
    float bf[4] = {0, 0, 0, 0};
    gApp.ctx->OMSetBlendState(gApp.alphaBlendState.Get(), bf, 0xFFFFFFFFu);
    gApp.ctx->UpdateSubresource(gApp.cb.Get(), 0, nullptr, &cb, 0, 0);
    gApp.ctx->Draw(6, 0);
    gApp.ctx->OMSetBlendState(nullptr, bf, 0xFFFFFFFFu);
    gApp.ctx->OMSetDepthStencilState(nullptr, 0);
}

static void layoutHudButtons() {
    if (gApp.hudButtons.empty()) return;
    float sz = std::clamp(static_cast<float>(gApp.height) * 0.088f, 44.0f, 84.0f);
    float gap = sz * 0.22f;
    float totalW = static_cast<float>(gApp.hudButtons.size()) * sz +
                   static_cast<float>(gApp.hudButtons.size() - 1) * gap;
    float startX = (static_cast<float>(gApp.width) - totalW) * 0.5f;
    float y = 12.0f;
    for (size_t i = 0; i < gApp.hudButtons.size(); ++i) {
        gApp.hudButtons[i].x = startX + static_cast<float>(i) * (sz + gap);
        gApp.hudButtons[i].y = y;
        gApp.hudButtons[i].w = sz;
        gApp.hudButtons[i].h = sz;
    }
}

static void renderHudAndAdvisors() {
    float margin = 14.0f;
    // Dual animated Advisors + authentic animated waving flagpole banners (Blue top-left, Red top-right!)
    if (gApp.advisorVisible) {
        const ThemeData& th = gApp.themes[gApp.activeTheme];
        float boxSize = std::clamp(static_cast<float>(gApp.height) * 0.21f, 110.0f, 220.0f);
        float flagSz = boxSize * 0.52f;
        // Western Flag0000.tga has ~12px transparent left padding inside 64x64; inset slightly so cloth hugs the pole
        float padInset = (gApp.activeTheme == THEME_WESTERN) ? (flagSz * 0.16f) : (flagSz * 0.02f);

        auto drawAdvisorFlag = [&](int side, float poleX, bool activeTurn, bool flipX) {
            const auto& frames = th.flagFrames[side];
            if (frames.empty()) return;
            float fps = activeTurn ? 10.5f : 3.5f;
            size_t fi = static_cast<size_t>(std::fmod(gApp.timeSec * fps, static_cast<float>(frames.size()))) % frames.size();
            float hNorm = std::clamp(gApp.flagHeightNorm[side], 0.0f, 1.0f);
            // Active turn raises the flag to the top of the pole; waiting side lowers it along the pole
            float fy = margin + boxSize * (0.03f + hNorm * 0.44f);
            float br = activeTurn ? 1.0f : 0.72f;
            if (!flipX) {
                drawOverlayRect(poleX - padInset, fy, flagSz, flagSz, frames[fi].Get(), {br, br, br, 1.0f});
            } else {
                // Mirror horizontally so the Red flag's mast edge attaches flush to the Red Advisor's pole and waves inward
                drawOverlayRect(poleX + padInset, fy, -flagSz, flagSz, frames[fi].Get(), {br, br, br, 1.0f});
            }
        };

        bool blueTurn = (gApp.engine.turn == chess::WHITE);
        if (gApp.advisorBlue.active && gApp.advisorBlue.srv) {
            float b = blueTurn ? 1.0f : 0.72f;
            drawOverlayRect(margin, margin, boxSize, boxSize, gApp.advisorBlue.srv.Get(), {b, b, b, 1.0f});
            drawAdvisorFlag(0, margin + boxSize * 0.96f, blueTurn, false);
        }
        if (gApp.advisorRed.active && gApp.advisorRed.srv) {
            float b = !blueTurn ? 1.0f : 0.72f;
            float rx = static_cast<float>(gApp.width) - boxSize - margin;
            drawOverlayRect(rx, margin, boxSize, boxSize, gApp.advisorRed.srv.Get(), {b, b, b, 1.0f});
            drawAdvisorFlag(1, rx + boxSize * 0.04f, !blueTurn, true);
        }
    }

    // Authentic clickable 32-bit TGA icon toolbar centered across the top
    if (gApp.hudVisible && !gApp.hudButtons.empty()) {
        layoutHudButtons();
        for (size_t i = 0; i < gApp.hudButtons.size(); ++i) {
            const HudButton& btn = gApp.hudButtons[i];
            bool hov = (static_cast<int>(i) == gApp.hoverHudIdx);
            float pad = hov ? 4.0f : 0.0f;
            Vec4f tint = hov ? Vec4f{1.15f, 1.15f, 1.05f, 1.0f} : Vec4f{0.96f, 0.96f, 0.96f, 0.95f};
            drawOverlayRect(btn.x - pad, btn.y - pad, btn.w + pad * 2.0f, btn.h + pad * 2.0f, btn.icon.Get(), tint);
        }
    }
}

static void renderCutsceneFrame() {
    const ThemeData& th = gApp.themes[gApp.activeTheme];
    gApp.ctx->ClearRenderTargetView(gApp.rtv.Get(), th.bgColor);
    gApp.ctx->ClearDepthStencilView(gApp.dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
    gApp.ctx->OMSetRenderTargets(1, gApp.rtv.GetAddressOf(), gApp.dsv.Get());

    gApp.ctx->IASetInputLayout(gApp.inputLayout.Get());
    gApp.ctx->VSSetShader(gApp.vs.Get(), nullptr, 0);
    gApp.ctx->VSSetConstantBuffers(0, 1, gApp.cb.GetAddressOf());
    gApp.ctx->PSSetShader(gApp.ps.Get(), nullptr, 0);
    gApp.ctx->PSSetConstantBuffers(0, 1, gApp.cb.GetAddressOf());
    gApp.ctx->PSSetSamplers(0, 1, gApp.sampler.GetAddressOf());
    gApp.ctx->RSSetState(gApp.rast.Get());

    uint32_t fi = std::min(static_cast<uint32_t>(gApp.cutscene.frameFloat), gApp.cutscene.numFrames - 1);
    const lc::CutCamFrame& cf = gApp.cutscene.camFrames[fi];
    float aspect = static_cast<float>(gApp.width) / static_cast<float>(std::max(1, gApp.height));
    float fovY = (cf.focal > 50.0f) ? (2.0f * std::atan(240.0f / cf.focal)) : 0.65f;
    fovY = std::clamp(fovY, 0.04f, 1.45f);

    Vec3f eye{cf.ex, -cf.ey, cf.ez};
    Vec3f tgt{cf.tx, -cf.ty, cf.tz};
    gApp.lastEyePos = eye;
    Mat4 view = Mat4::lookAtLH(eye, tgt, {0.0f, 1.0f, 0.0f});
    Mat4 proj = Mat4::perspectiveFovLH(fovY, aspect, 1.0f, 8000.0f);
    Mat4 vp = Mat4::mul(view, proj);

    auto drawBatches = [&](ID3D11Buffer* vb, ID3D11Buffer* ib,
                           const std::vector<lc::SubmeshBatch>& batches,
                           const Mat4& world, float spec, bool cullBackOpaque) {
        if (!vb || !ib) return;
        UINT stride = sizeof(lc::VertexPNU), offset = 0;
        gApp.ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
        gApp.ctx->IASetIndexBuffer(ib, DXGI_FORMAT_R32_UINT, 0);
        gApp.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        Mat4 wvp = Mat4::mul(world, vp);
        for (const auto& b : batches) {
            gApp.ctx->RSSetState((cullBackOpaque && !b.alphaKey) ? gApp.rastCullBack.Get() : gApp.rast.Get());
            FrameCB cb{};
            cb.worldViewProj = Mat4::transpose(wvp);
            cb.world = Mat4::transpose(world);
            cb.lightDir = {-0.40f, -0.82f, -0.45f};
            cb.baseColor = {1.0f, 1.0f, 1.0f, 1.0f};
            cb.eyePos = eye;
            cb.specular = spec;
            cb.alphaKey = b.alphaKey ? 1.0f : 0.0f;
            cb.ambient = (spec < 0.15f) ? 0.85f : 0.62f;
            auto it = gApp.cutscene.textures.find(b.texId);
            if (it != gApp.cutscene.textures.end()) {
                cb.useTex = 1.0f;
                gApp.ctx->PSSetShaderResources(0, 1, it->second.GetAddressOf());
            } else {
                cb.useTex = 0.0f;
                gApp.ctx->PSSetShaderResources(0, 1, gApp.whiteTex.GetAddressOf());
            }
            gApp.ctx->UpdateSubresource(gApp.cb.Get(), 0, nullptr, &cb, 0, 0);
            gApp.ctx->DrawIndexed(b.indexCount, b.startIndex, 0);
        }
    };

    // 1. Static cutscene props & environment (backface-culled when opaque so cameras inside rocks/hills see out!)
    Mat4 ident = Mat4::identity();
    for (const auto& so : gApp.cutscene.staticObjs) {
        drawBatches(so.vb.Get(), so.ib.Get(), so.batches, ident, 0.08f, true);
    }

    // 2. Animated cutscene actors & props evaluated at frame fi
    Mat4 flipYMat = Mat4::scale(1.0f, -1.0f, 1.0f);
    std::vector<std::array<float, 12>> xf;
    std::vector<bool> valid;
    for (const auto& ao : gApp.cutscene.animObjs) {
        lc::CutscenePlayer::evalAnimFrame(ao, fi, xf, valid);
        for (uint32_t si = 0; si < ao.nsub && si < ao.submeshes.size(); ++si) {
            if (!valid[si] || ao.submeshes[si].batches.empty()) continue;
            const auto& d = xf[si];
            Mat4 w{};
            w.m[0][0] = d[0]; w.m[0][1] = d[1]; w.m[0][2] = d[2]; w.m[0][3] = 0.0f;
            w.m[1][0] = d[3]; w.m[1][1] = d[4]; w.m[1][2] = d[5]; w.m[1][3] = 0.0f;
            w.m[2][0] = d[6]; w.m[2][1] = d[7]; w.m[2][2] = d[8]; w.m[2][3] = 0.0f;
            w.m[3][0] = d[9]; w.m[3][1] = d[10]; w.m[3][2] = d[11]; w.m[3][3] = 1.0f;
            // Convert Krisalis Y-down world matrix to Y-up D3D11
            Mat4 worldYup = Mat4::mul(w, flipYMat);
            drawBatches(ao.submeshes[si].vb.Get(), ao.submeshes[si].ib.Get(),
                        ao.submeshes[si].batches, worldYup, 0.28f, false);
        }
    }
    gApp.ctx->RSSetState(gApp.rast.Get());

    gApp.swapChain->Present(1, 0);
}

static void render2DBoardFrame() {
    const ThemeData& th = gApp.themes[gApp.activeTheme];
    gApp.ctx->ClearRenderTargetView(gApp.rtv.Get(), th.bgColor);
    gApp.ctx->ClearDepthStencilView(gApp.dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
    gApp.ctx->OMSetRenderTargets(1, gApp.rtv.GetAddressOf(), gApp.dsv.Get());

    gApp.ctx->IASetInputLayout(gApp.inputLayout.Get());
    gApp.ctx->VSSetConstantBuffers(0, 1, gApp.cb.GetAddressOf());
    gApp.ctx->PSSetConstantBuffers(0, 1, gApp.cb.GetAddressOf());
    gApp.ctx->PSSetSamplers(0, 1, gApp.sampler.GetAddressOf());
    gApp.ctx->RSSetState(gApp.rast.Get());

    float topMargin = std::clamp(static_cast<float>(gApp.height) * 0.14f, 76.0f, 130.0f);
    float availH = static_cast<float>(gApp.height) - topMargin - 28.0f;
    float availW = static_cast<float>(gApp.width) - 48.0f;
    float bSize = std::max(240.0f, std::min(availH, availW));
    float bx = (static_cast<float>(gApp.width) - bSize) * 0.5f;
    float by = topMargin + (availH - bSize) * 0.5f;
    gApp.board2DX = bx; gApp.board2DY = by; gApp.board2DSize = bSize;

    // Outer wooden border frame
    drawOverlayRect(bx - 12.0f, by - 12.0f, bSize + 24.0f, bSize + 24.0f, nullptr, {0.32f, 0.20f, 0.09f, 1.0f});

    float sqSz = bSize / 8.0f;
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            int s = chess::Engine::sq(r, c);
            int parity = (r + c) & 1;
            float sx = bx + static_cast<float>(c) * sqSz;
            float sy = by + static_cast<float>(7 - r) * sqSz; // Rank 8 at top, Rank 1 at bottom

            bool isSelected = (s == gApp.selectedSq);
            bool isHover = (s == gApp.hoverSq);
            bool isSuggest = (s == gApp.suggestedFrom || s == gApp.suggestedTo);
            bool isLast = (gApp.engine.lastMove.from == s || gApp.engine.lastMove.to == s);
            bool isLegal = false, isCap = false;
            if (gApp.showHints) {
                for (const auto& m : gApp.legalForSelected) {
                    if (m.to == s) {
                        isLegal = true;
                        isCap = !gApp.engine.board[s].isEmpty() || m.isEnPassant;
                        break;
                    }
                }
            }
            ID3D11ShaderResourceView* tex = th.sqTex[parity].Get();
            Vec4f tint{1, 1, 1, 1};
            if (isSelected)      { tex = th.sqBlueTex[parity].Get(); tint = {1.15f, 1.08f, 0.55f, 1.0f}; }
            else if (isSuggest)  { tex = th.sqBlueTex[parity].Get(); tint = {1.20f, 1.15f, 0.35f, 1.0f}; }
            else if (isCap)      { tex = th.sqRedTex[parity].Get();  tint = {1.15f, 0.72f, 0.72f, 1.0f}; }
            else if (isLegal)    { tex = th.sqBlueTex[parity].Get(); tint = {0.72f, 1.05f, 1.18f, 1.0f}; }
            else if (isLast)     { tint = {1.06f, 0.99f, 0.72f, 1.0f}; }
            else if (isHover)    { tint = {1.12f, 1.12f, 1.12f, 1.0f}; }
            drawOverlayRect(sx, sy, sqSz, sqSz, tex, tint);

            const chess::Piece& p = gApp.engine.board[s];
            if (!p.isEmpty()) {
                if (auto* psrv = gApp.pieces2D[p.color][p.type].Get()) {
                    float pad = sqSz * 0.08f;
                    drawOverlayRect(sx + pad, sy + pad, sqSz - pad * 2.0f, sqSz - pad * 2.0f, psrv, {1, 1, 1, 1});
                }
            }
        }
    }

    renderHudAndAdvisors();
    renderActiveModalDialog();
    gApp.swapChain->Present(1, 0);
}

static void renderBookroomFrame() {
    float bg[4] = {0.07f, 0.06f, 0.09f, 1.0f};
    gApp.ctx->ClearRenderTargetView(gApp.rtv.Get(), bg);
    gApp.ctx->ClearDepthStencilView(gApp.dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
    gApp.ctx->OMSetRenderTargets(1, gApp.rtv.GetAddressOf(), gApp.dsv.Get());

    gApp.ctx->IASetInputLayout(gApp.inputLayout.Get());
    gApp.ctx->VSSetShader(gApp.vs.Get(), nullptr, 0);
    gApp.ctx->VSSetConstantBuffers(0, 1, gApp.cb.GetAddressOf());
    gApp.ctx->PSSetShader(gApp.ps.Get(), nullptr, 0);
    gApp.ctx->PSSetConstantBuffers(0, 1, gApp.cb.GetAddressOf());
    gApp.ctx->PSSetSamplers(0, 1, gApp.sampler.GetAddressOf());
    gApp.ctx->RSSetState(gApp.rast.Get());

    float aspect = static_cast<float>(gApp.width) / static_cast<float>(std::max(1, gApp.height));
    gApp.lastEyePos = {std::sin(gApp.timeSec * 0.25f) * 35.0f, 115.0f, -340.0f};
    Mat4 view = Mat4::lookAtLH(gApp.lastEyePos, {0.0f, 35.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    Mat4 proj = Mat4::perspectiveFovLH(0.72f, aspect, 1.0f, 6000.0f);
    Mat4 vp = Mat4::mul(view, proj);

    // Draw 3D Bookroom chamber + 3 Tutorial Books resting on the 3 Stone King lecterns + Crowns on their heads!
    if (gApp.hasBookroom) {
        Mat4 roomW = Mat4::mul(Mat4::scale(0.08f, 0.08f, 0.08f), Mat4::translation(0.0f, -45.0f, 0.0f));
        drawPiece(gApp.bookroomMesh, roomW, vp, {1.0f, 1.0f, 1.0f, 1.0f}, 0.06f, 0.85f);
        for (int i = 0; i < 3; ++i) {
            drawPiece(gApp.bookMeshes[i],  roomW, vp, {1.0f, 1.0f, 1.0f, 1.0f}, 0.25f, 0.78f);
            drawPiece(gApp.crownMeshes[i], roomW, vp, {1.0f, 1.0f, 1.0f, 1.0f}, 0.55f, 0.78f);
        }
    }
    gApp.swapChain->Present(1, 0);
}

static void enterScreen(AppScreen next, bool playVoice = true) {
    AppScreen prev = gApp.screen;
    gApp.screen = next;
    gApp.hoverHotspot = -1;
    gApp.lastSpokenHotspot = -1;
    gApp.regPanelDirty = true;
    gApp.roomBannerDirty = true;
    gApp.followCamBlend = 0.0f;
    gApp.followCamInit = false;
    gApp.midi.setPaused(false);

    bool wasMenu = (prev == SCREEN_REGISTER || prev == SCREEN_KINGS_ROOM || prev == SCREEN_BOOKROOM);
    bool isMenu  = (next == SCREEN_REGISTER || next == SCREEN_KINGS_ROOM || next == SCREEN_BOOKROOM);
    if (gApp.musicEnabled && (wasMenu != isMenu)) {
        updateMusic();
    }
    if (next == SCREEN_GAME) {
        if (gApp.advisorVisible) refreshAdvisorVideo();
    } else {
        gApp.advisorBlue.close();
        gApp.advisorRed.close();
    }
    if (playVoice) {
        if (next == SCREEN_REGISTER)   playSfx(L"menus\\sounds\\MM_Reg.wav");
        if (next == SCREEN_KINGS_ROOM) {
            playSfx(L"menus\\sounds\\MM_Intro.wav");
            gApp.kingAnimState = KING_WAVE;
            gApp.kingAnimFrame = 0.0f;
            gApp.kingAnimLoopsLeft = 1;
        }
    } else if (next == SCREEN_KINGS_ROOM) {
        gApp.kingAnimState = KING_STOOD;
        gApp.kingAnimFrame = 0.0f;
        gApp.kingAnimLoopsLeft = 0;
    }
    updateTitle();
}

static void renderRegisterFrame() {
    float bg[4] = {0.10f, 0.08f, 0.06f, 1.0f};
    gApp.ctx->ClearRenderTargetView(gApp.rtv.Get(), bg);
    gApp.ctx->ClearDepthStencilView(gApp.dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
    gApp.ctx->OMSetRenderTargets(1, gApp.rtv.GetAddressOf(), gApp.dsv.Get());

    gApp.ctx->IASetInputLayout(gApp.inputLayout.Get());
    gApp.ctx->VSSetShader(gApp.vs.Get(), nullptr, 0);
    gApp.ctx->VSSetConstantBuffers(0, 1, gApp.cb.GetAddressOf());
    gApp.ctx->PSSetShader(gApp.ps.Get(), nullptr, 0);
    gApp.ctx->PSSetConstantBuffers(0, 1, gApp.cb.GetAddressOf());
    gApp.ctx->PSSetSamplers(0, 1, gApp.sampler.GetAddressOf());
    gApp.ctx->RSSetState(gApp.rast.Get());

    float aspect = static_cast<float>(gApp.width) / static_cast<float>(std::max(1, gApp.height));
    gApp.lastEyePos = {-120.0f + std::sin(gApp.timeSec * 0.35f) * 50.0f, 1380.0f, -1050.0f};
    Mat4 view = Mat4::lookAtLH(gApp.lastEyePos, {-80.0f, 520.0f, 550.0f}, {0.0f, 1.0f, 0.0f});
    Mat4 proj = Mat4::perspectiveFovLH(0.76f, aspect, 10.0f, 40000.0f);
    Mat4 vp = Mat4::mul(view, proj);

    if (gApp.hasRegScreen) {
        drawPiece(gApp.regScreenMesh, Mat4::identity(), vp, {1.0f, 1.0f, 1.0f, 1.0f}, 0.08f, 0.88f);
    }

    // Authentic multi-profile "Who's Playing?" ledger + modal confirmation dialogs
    renderRegisterUi();
    renderActiveModalDialog();

    gApp.swapChain->Present(1, 0);
}

static void renderKingsRoomFrame() {
    float bg[4] = {0.06f, 0.07f, 0.10f, 1.0f};
    gApp.ctx->ClearRenderTargetView(gApp.rtv.Get(), bg);
    gApp.ctx->ClearDepthStencilView(gApp.dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
    gApp.ctx->OMSetRenderTargets(1, gApp.rtv.GetAddressOf(), gApp.dsv.Get());

    gApp.ctx->IASetInputLayout(gApp.inputLayout.Get());
    gApp.ctx->VSSetShader(gApp.vs.Get(), nullptr, 0);
    gApp.ctx->VSSetConstantBuffers(0, 1, gApp.cb.GetAddressOf());
    gApp.ctx->PSSetShader(gApp.ps.Get(), nullptr, 0);
    gApp.ctx->PSSetConstantBuffers(0, 1, gApp.cb.GetAddressOf());
    gApp.ctx->PSSetSamplers(0, 1, gApp.sampler.GetAddressOf());
    gApp.ctx->RSSetState(gApp.rast.Get());

    float aspect = static_cast<float>(gApp.width) / static_cast<float>(std::max(1, gApp.height));
    gApp.lastEyePos = {std::sin(gApp.timeSec * 0.22f) * 140.0f, 1480.0f, -1850.0f};
    Mat4 view = Mat4::lookAtLH(gApp.lastEyePos, {-120.0f, 760.0f, 2150.0f}, {0.0f, 1.0f, 0.0f});
    Mat4 proj = Mat4::perspectiveFovLH(0.84f, aspect, 10.0f, 30000.0f);
    Mat4 vp = Mat4::mul(view, proj);
    Mat4 ident = Mat4::identity();

    // Draw the King's Study 3D room & decorative furnishings
    if (gApp.hasKingsRoom) {
        drawPiece(gApp.kingsRoomMesh, ident, vp, {1.0f, 1.0f, 1.0f, 1.0f}, 0.05f, 0.88f);
        for (int i = 0; i < 3; ++i) {
            drawPiece(gApp.kingsRoomDecor[i], ident, vp, {1.0f, 1.0f, 1.0f, 1.0f}, 0.08f, 0.86f);
        }
        // Draw the animated 3D LEGO King standing in his study (Wave / Talk / Hooray / Stood .ani)!
        const lc::AniClip* kingClip = &gApp.kingStoodAni;
        bool kingLoop = true;
        if (gApp.kingAnimState == KING_WAVE && gApp.kingWaveAni.valid()) {
            kingClip = &gApp.kingWaveAni; kingLoop = false;
        } else if (gApp.kingAnimState == KING_TALK && gApp.kingTalkAni.valid()) {
            kingClip = &gApp.kingTalkAni; kingLoop = true;
        } else if (gApp.kingAnimState == KING_HOORAY && gApp.kingHoorayAni.valid()) {
            kingClip = &gApp.kingHoorayAni; kingLoop = false;
        }
        if (gApp.kingSkel.valid() && kingClip->valid()) {
            drawSkeletalMesh(gApp.kingSkel, *kingClip, gApp.kingAnimFrame, kingLoop, ident, vp, {1.0f, 1.0f, 1.0f, 1.0f}, 0.30f, 0.74f);
        } else {
            drawPiece(gApp.kingCharMesh, ident, vp, {1.0f, 1.0f, 1.0f, 1.0f}, 0.30f, 0.72f);
        }
    }

    // Draw all 6 interactive 3D selectable objects & project their centers to screen space for mouse picking
    for (size_t i = 0; i < gApp.roomHotspots.size(); ++i) {
        auto& h = gApp.roomHotspots[i];
        bool hov = (static_cast<int>(i) == gApp.hoverHotspot);
        Vec4f tint = hov ? Vec4f{1.32f, 1.24f, 0.78f, 1.0f} : Vec4f{1.0f, 1.0f, 1.0f, 1.0f};
        float lift = hov ? (28.0f + std::sin(gApp.timeSec * 6.0f) * 10.0f) : 0.0f;
        drawPiece(h.mesh, Mat4::translation(0.0f, lift, 0.0f), vp, tint, hov ? 0.45f : 0.16f, hov ? 0.95f : 0.84f);

        Vec4f clip = Mat4::mulVec({h.worldCenter.x, h.worldCenter.y, h.worldCenter.z, 1.0f}, vp);
        if (clip.w > 1.0f) {
            float ndcX = clip.x / clip.w;
            float ndcY = clip.y / clip.w;
            h.scrX = (ndcX * 0.5f + 0.5f) * static_cast<float>(gApp.width);
            h.scrY = (0.5f - ndcY * 0.5f) * static_cast<float>(gApp.height);
            h.onScreen = true;
        } else {
            h.onScreen = false;
        }
    }

    // Crisp top header & bottom hover tooltip banner
    if (gApp.roomBannerDirty) {
        gApp.roomBannerDirty = false;
        std::wstring hdr = L"The King's Study — Welcome, " + gApp.playerName + L"!  [Theme: " +
                           gApp.themes[gApp.activeTheme].displayName + L"]";
        gApp.roomHeader.renderLines(gApp.ctx.Get(), {hdr}, RGB(28, 36, 62), RGB(212, 172, 62), RGB(252, 240, 195), 20, true, false);

        std::wstring tip = (gApp.hoverHotspot >= 0 && gApp.hoverHotspot < static_cast<int>(gApp.roomHotspots.size()))
            ? gApp.roomHotspots[gApp.hoverHotspot].label
            : L"Hover or click any object in the King's Study to begin";
        gApp.roomBanner.renderLines(gApp.ctx.Get(), {tip}, RGB(34, 26, 18), RGB(212, 172, 62), RGB(255, 245, 200), 19, true, false);
    }

    float hw = std::clamp(static_cast<float>(gApp.width) * 0.68f, 540.0f, 860.0f);
    float hh = 44.0f;
    drawOverlayRect((static_cast<float>(gApp.width) - hw) * 0.5f, 12.0f, hw, hh, gApp.roomHeader.srv.Get(), {1, 1, 1, 1});
    float bw = std::clamp(static_cast<float>(gApp.width) * 0.72f, 560.0f, 880.0f);
    float bh = 44.0f;
    drawOverlayRect((static_cast<float>(gApp.width) - bw) * 0.5f, static_cast<float>(gApp.height) - bh - 10.0f, bw, bh, gApp.roomBanner.srv.Get(), {1, 1, 1, 1});

    renderActiveModalDialog();

    gApp.swapChain->Present(1, 0);
}

static void updateFollowCamera(float dt) {
    if (!gApp.followCamEnabled || gApp.orbiting || gApp.topDown2D || gApp.pitch > 1.32f) {
        gApp.followCamBlend = std::max(0.0f, gApp.followCamBlend - dt * 5.0f);
        if (gApp.followCamBlend <= 0.001f) gApp.followCamInit = false;
        return;
    }

    if (gApp.anim.active) {
        float u = std::clamp(gApp.anim.elapsed / std::max(0.01f, gApp.anim.duration), 0.0f, 1.0f);
        Vec3f pPos{};
        float dirX = 0.0f, dirZ = 1.0f, hopY = 0.0f;
        sampleMovePath(gApp.anim.mainPath, u, pPos, dirX, dirZ, hopY);
        float perpX = -dirZ, perpZ = dirX;

        Vec3f desiredTarget{pPos.x, 26.0f + hopY * 0.45f, pPos.z};
        Vec3f desiredEye{
            pPos.x - dirX * 92.0f + perpX * gApp.followCamSide * 138.0f,
            118.0f + hopY * 0.25f,
            pPos.z - dirZ * 92.0f + perpZ * gApp.followCamSide * 138.0f
        };

        if (!gApp.followCamInit) {
            gApp.followCamEye = desiredEye;
            gApp.followCamTarget = desiredTarget;
            gApp.followCamInit = true;
        } else {
            float k = 1.0f - std::exp(-dt * 8.5f);
            gApp.followCamEye.x += (desiredEye.x - gApp.followCamEye.x) * k;
            gApp.followCamEye.y += (desiredEye.y - gApp.followCamEye.y) * k;
            gApp.followCamEye.z += (desiredEye.z - gApp.followCamEye.z) * k;
            gApp.followCamTarget.x += (desiredTarget.x - gApp.followCamTarget.x) * k;
            gApp.followCamTarget.y += (desiredTarget.y - gApp.followCamTarget.y) * k;
            gApp.followCamTarget.z += (desiredTarget.z - gApp.followCamTarget.z) * k;
        }
        gApp.followCamBlend = std::min(1.0f, gApp.followCamBlend + dt * 3.4f);
    } else {
        gApp.followCamBlend = std::max(0.0f, gApp.followCamBlend - dt * 2.4f);
        if (gApp.followCamBlend <= 0.001f) gApp.followCamInit = false;
    }
}

static void renderFrame() {
    if (gApp.screen == SCREEN_REGISTER) {
        renderRegisterFrame();
        return;
    }
    if (gApp.screen == SCREEN_KINGS_ROOM) {
        renderKingsRoomFrame();
        return;
    }
    if (gApp.cutscene.active) {
        renderCutsceneFrame();
        return;
    }
    if (gApp.screen == SCREEN_BOOKROOM) {
        renderBookroomFrame();
        return;
    }
    if (gApp.topDown2D && gApp.pieces2D[0][chess::KING]) {
        render2DBoardFrame();
        return;
    }
    const ThemeData& th = gApp.themes[gApp.activeTheme];
    gApp.ctx->ClearRenderTargetView(gApp.rtv.Get(), th.bgColor);
    gApp.ctx->ClearDepthStencilView(gApp.dsv.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
    gApp.ctx->OMSetRenderTargets(1, gApp.rtv.GetAddressOf(), gApp.dsv.Get());

    gApp.ctx->IASetInputLayout(gApp.inputLayout.Get());
    gApp.ctx->VSSetShader(gApp.vs.Get(), nullptr, 0);
    gApp.ctx->VSSetConstantBuffers(0, 1, gApp.cb.GetAddressOf());
    gApp.ctx->PSSetShader(gApp.ps.Get(), nullptr, 0);
    gApp.ctx->PSSetConstantBuffers(0, 1, gApp.cb.GetAddressOf());
    gApp.ctx->PSSetSamplers(0, 1, gApp.sampler.GetAddressOf());
    gApp.ctx->RSSetState(gApp.rast.Get());

    float aspect = static_cast<float>(gApp.width) / static_cast<float>(std::max(1, gApp.height));
    float cx = std::cos(gApp.pitch) * std::sin(gApp.yaw) * gApp.distance;
    float cy = std::sin(gApp.pitch) * gApp.distance;
    float cz = -std::cos(gApp.pitch) * std::cos(gApp.yaw) * gApp.distance;
    Vec3f baseEye{cx, cy, cz};
    Vec3f baseTarget{0.0f, 8.0f, 0.0f};
    Vec3f eyePos = baseEye;
    Vec3f tgtPos = baseTarget;
    if (gApp.followCamBlend > 0.001f && gApp.followCamInit) {
        float s = std::clamp(gApp.followCamBlend, 0.0f, 1.0f);
        float w = s * s * (3.0f - 2.0f * s);
        eyePos = {
            baseEye.x + (gApp.followCamEye.x - baseEye.x) * w,
            baseEye.y + (gApp.followCamEye.y - baseEye.y) * w,
            baseEye.z + (gApp.followCamEye.z - baseEye.z) * w
        };
        tgtPos = {
            baseTarget.x + (gApp.followCamTarget.x - baseTarget.x) * w,
            baseTarget.y + (gApp.followCamTarget.y - baseTarget.y) * w,
            baseTarget.z + (gApp.followCamTarget.z - baseTarget.z) * w
        };
    }
    gApp.lastEyePos = eyePos;

    Mat4 view = Mat4::lookAtLH(gApp.lastEyePos, tgtPos, {0.0f, 1.0f, 0.0f});
    Mat4 proj = Mat4::perspectiveFovLH(0.75f, aspect, 1.0f, 8000.0f);
    Mat4 vp = Mat4::mul(view, proj);
    gApp.lastViewProj = vp;

    // Theme 3D scenery backdrop (hills/island/canyon/castle room) with authentic bright 1998 lighting
    int scIdx = std::clamp(th.activeScene, 0, 2);
    if (gApp.showScenery && th.hasScenery[scIdx]) {
        float sc = th.sceneryScale[scIdx];
        Mat4 scW = Mat4::mul(
            Mat4::scale(sc, sc, sc),
            Mat4::translation(th.sceneryXOffset[scIdx], th.sceneryYOffset[scIdx], th.sceneryZOffset[scIdx]));
        drawPiece(th.scenery[scIdx], scW, vp, {1.0f, 1.0f, 1.0f, 1.0f}, 0.04f, 0.88f);
        // Subtle dark-timber rim underneath Pirates water/raft board (scene1) matching the original raft trim
        if (gApp.activeTheme == THEME_PIRATES && scIdx == 1) {
            float trimW = kBoardHalf * 2.0f + 18.0f;
            Mat4 rim = Mat4::mul(Mat4::scale(trimW, 5.0f, trimW), Mat4::translation(0.0f, -3.5f, 0.0f));
            drawBox(rim, vp, nullptr, {0.34f, 0.20f, 0.09f, 1.0f}, 0.06f, 0.72f);
        }
        // Solid sandy/earth under-board seal for mound backdrops (pirates/scene2 & western/scene1)
        // so no sky gap can ever peek through any seam around the board edge
        if ((gApp.activeTheme == THEME_PIRATES && scIdx == 2) ||
            (gApp.activeTheme == THEME_WESTERN && scIdx == 1)) {
            float sealW = kBoardHalf * 2.0f + 22.0f;
            Vec4f sandCol = (gApp.activeTheme == THEME_PIRATES)
                ? Vec4f{0.78f, 0.62f, 0.18f, 1.0f}
                : Vec4f{0.76f, 0.56f, 0.16f, 1.0f};
            Mat4 seal = Mat4::mul(Mat4::scale(sealW, 12.0f, sealW), Mat4::translation(0.0f, -7.8f, 0.0f));
            drawBox(seal, vp, nullptr, sandCol, 0.02f, 0.85f);
        }
    } else {
        // Fallback plinth & floor only when scenery is toggled off
        Mat4 floorM = Mat4::mul(Mat4::scale(4800.0f, 2.0f, 4800.0f), Mat4::translation(0.0f, -24.0f, 0.0f));
        drawBox(floorM, vp, nullptr, th.floorColor, 0.04f);
        float frameW = kBoardHalf * 2.0f + 26.0f;
        Mat4 plinth = Mat4::mul(Mat4::scale(frameW, 14.0f, frameW), Mat4::translation(0.0f, -11.0f, 0.0f));
        drawBox(plinth, vp, nullptr, th.plinthColor, 0.08f);
    }

    // Draw 8x8 board squares
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            int s = chess::Engine::sq(r, c);
            int parity = (r + c) & 1;
            Vec3f pos = squareToWorld(s);

            bool isSelected = (s == gApp.selectedSq);
            bool isHover = (s == gApp.hoverSq);
            bool isSuggest = (s == gApp.suggestedFrom || s == gApp.suggestedTo);
            bool isLast = (gApp.engine.lastMove.from == s || gApp.engine.lastMove.to == s);
            bool isLegal = false, isCap = false;
            if (gApp.showHints) {
                for (const auto& m : gApp.legalForSelected) {
                    if (m.to == s) {
                        isLegal = true;
                        isCap = !gApp.engine.board[s].isEmpty() || m.isEnPassant;
                        break;
                    }
                }
            }

            ID3D11ShaderResourceView* tex = th.sqTex[parity].Get();
            Vec4f tint{1.0f, 1.0f, 1.0f, 1.0f};
            if (isSelected) {
                tex = th.sqBlueTex[parity].Get();
                tint = {1.15f, 1.08f, 0.55f, 1.0f};
            } else if (isSuggest) {
                tex = th.sqBlueTex[parity].Get();
                tint = {1.20f, 1.15f, 0.35f, 1.0f};
            } else if (isCap) {
                tex = th.sqRedTex[parity].Get();
                tint = {1.15f, 0.72f, 0.72f, 1.0f};
            } else if (isLegal) {
                tex = th.sqBlueTex[parity].Get();
                tint = {0.72f, 1.05f, 1.18f, 1.0f};
            } else if (isLast) {
                tint = {1.05f, 0.98f, 0.70f, 1.0f};
            } else if (isHover) {
                tint = {1.12f, 1.12f, 1.12f, 1.0f};
            }

            Mat4 sqW = Mat4::mul(Mat4::scale(kSquareSize, 2.0f, kSquareSize), Mat4::translation(pos.x, -1.0f, pos.z));
            drawBox(sqW, vp, tex, tint, 0.14f);
        }
    }

    // Draw all chess pieces (with real-time skeletal walk & idle bored .ani animations!)
    const float kPieceScale = th.pieceScale;
    for (int s = 0; s < 64; ++s) {
        const chess::Piece& p = gApp.engine.board[s];
        if (p.isEmpty()) continue;

        Vec3f pos = squareToWorld(s);
        float extraY = 0.0f;
        float restYaw = (p.color == chess::WHITE) ? 3.14159265f : 0.0f;
        float rotY = restYaw;

        const GpuMesh& m = th.pieces[p.color][p.type];
        const lc::SkeletalMesh& skel = th.skelPieces[p.color][p.type];
        const lc::AniClip& walkAni   = th.walkAnis[p.color][p.type];
        const lc::AniClip& boredAni  = th.boredAnis[p.color][p.type];

        bool isWalking = false;
        bool isMovingPiece = gApp.anim.active && (s == gApp.anim.toSq || s == gApp.anim.rookToSq);
        if (isMovingPiece) {
            float u = std::clamp(gApp.anim.elapsed / std::max(0.01f, gApp.anim.duration), 0.0f, 1.0f);
            bool isMain = (s == gApp.anim.toSq);
            const MovePath& mp = isMain ? gApp.anim.mainPath : gApp.anim.rookPath;
            bool captureApproach = isMain && gApp.anim.hasCapture && gApp.anim.triggerCutsceneOnArrive;

            Vec3f pPos{};
            float dirX = 0.0f, dirZ = 1.0f, hopY = 0.0f;
            sampleMovePath(mp, u, pPos, dirX, dirZ, hopY);
            pos.x = pPos.x;
            pos.z = pPos.z;

            if (skel.valid() && walkAni.valid()) {
                float travelYaw = std::atan2(-dirX, -dirZ);
                if (u < 0.10f)                          rotY = lerpAngle(restYaw, travelYaw, u / 0.10f);
                else if (!captureApproach && u > 0.88f) rotY = lerpAngle(travelYaw, restYaw, (u - 0.88f) / 0.12f);
                else                                    rotY = travelYaw;
                // Jump smoothly over any occupied intermediate square (e.g. Knight leaping over pawns!)
                extraY = hopY;
                isWalking = true;
            } else {
                // Classic wooden Staunton piece lift-and-place arc along its tile path
                extraY = std::max(hopY, std::sin(u * 3.14159265f) * 28.0f);
            }
        } else if (s == gApp.selectedSq) {
            extraY = 8.0f + std::sin(gApp.timeSec * 6.0f) * 3.0f;
        }

        // Soft ground contact shadow disc right on the board surface beneath each 3D piece!
        if (gApp.shadowTex) {
            float shScale = std::max(0.45f, 1.0f - extraY * 0.015f) * 34.0f;
            float shAlpha = std::max(0.25f, 1.0f - extraY * 0.02f);
            Mat4 shW = Mat4::mul(Mat4::scale(shScale, 0.1f, shScale), Mat4::translation(pos.x, 0.25f, pos.z));
            float bf[4] = {0, 0, 0, 0};
            gApp.ctx->OMSetBlendState(gApp.alphaBlendState.Get(), bf, 0xFFFFFFFFu);
            drawBox(shW, vp, gApp.shadowTex.Get(), {1.0f, 1.0f, 1.0f, shAlpha}, 0.0f, 1.0f);
            gApp.ctx->OMSetBlendState(nullptr, bf, 0xFFFFFFFFu);
        }

        Mat4 w = Mat4::scale(kPieceScale, kPieceScale, kPieceScale);
        w = Mat4::mul(w, Mat4::rotationY(rotY));
        w = Mat4::mul(w, Mat4::translation(pos.x, -m.minY * kPieceScale + extraY, pos.z));

        Vec4f tint = m.baseColor;
        if (s == gApp.selectedSq) {
            tint = {std::min(1.0f, tint.x + 0.18f), std::min(1.0f, tint.y + 0.18f), std::min(1.0f, tint.z + 0.18f), 1.0f};
        }
        if (isWalking) {
            drawSkeletalMesh(skel, walkAni, gApp.anim.elapsed * 22.0f, true, w, vp, tint);
        } else if (gApp.boredActive && s == gApp.boredSq && skel.valid() && boredAni.valid()) {
            drawSkeletalMesh(skel, boredAni, gApp.boredFrame, false, w, vp, tint);
        } else {
            drawPiece(m, w, vp, tint);
        }
    }

    // While an attacker is walking across the board toward a capture, keep the defender standing on its square!
    if (gApp.anim.active && gApp.anim.hasCapture && !gApp.anim.capturedPiece.isEmpty() && gApp.anim.capturedSq >= 0) {
        const chess::Piece& def = gApp.anim.capturedPiece;
        const GpuMesh& dm = th.pieces[def.color][def.type];
        Vec3f dpos = squareToWorld(gApp.anim.capturedSq);
        if (gApp.shadowTex) {
            Mat4 shW = Mat4::mul(Mat4::scale(34.0f, 0.1f, 34.0f), Mat4::translation(dpos.x, 0.25f, dpos.z));
            float bf[4] = {0, 0, 0, 0};
            gApp.ctx->OMSetBlendState(gApp.alphaBlendState.Get(), bf, 0xFFFFFFFFu);
            drawBox(shW, vp, gApp.shadowTex.Get(), {1.0f, 1.0f, 1.0f, 1.0f}, 0.0f, 1.0f);
            gApp.ctx->OMSetBlendState(nullptr, bf, 0xFFFFFFFFu);
        }
        float defYaw = (def.color == chess::WHITE) ? 3.14159265f : 0.0f;
        Mat4 dw = Mat4::scale(kPieceScale, kPieceScale, kPieceScale);
        dw = Mat4::mul(dw, Mat4::rotationY(defYaw));
        dw = Mat4::mul(dw, Mat4::translation(dpos.x, -dm.minY * kPieceScale, dpos.z));
        drawPiece(dm, dw, vp, dm.baseColor);
    }

    // Dramatic spinning knockback animation for captured piece
    if (gApp.capFx.active) {
        float t = gApp.capFx.elapsed;
        float x = gApp.capFx.startPos.x + gApp.capFx.vel.x * t;
        float y = gApp.capFx.startPos.y + gApp.capFx.vel.y * t - 360.0f * t * t;
        float z = gApp.capFx.startPos.z + gApp.capFx.vel.z * t;
        const GpuMesh& cm = th.pieces[gApp.capFx.piece.color][gApp.capFx.piece.type];
        Mat4 cw = Mat4::scale(kPieceScale, kPieceScale, kPieceScale);
        cw = Mat4::mul(cw, Mat4::rotationX(t * 9.0f));
        cw = Mat4::mul(cw, Mat4::rotationZ(t * 7.0f));
        cw = Mat4::mul(cw, Mat4::translation(x, std::max(-80.0f, y - cm.minY * kPieceScale), z));
        drawPiece(cm, cw, vp, cm.baseColor);
    }

    // Dual Advisors + authentic 32-bit TGA top HUD toolbar
    renderHudAndAdvisors();

    // Interactive Pawn Promotion Chooser overlay (Q / R / B / N)
    if (gApp.promoPending) {
        int side = (gApp.engine.turn == chess::WHITE) ? 0 : 1;
        const chess::PieceType opts[4] = {chess::QUEEN, chess::ROOK, chess::BISHOP, chess::KNIGHT};
        float cardSz = std::clamp(static_cast<float>(gApp.height) * 0.14f, 64.0f, 128.0f);
        float gap = 16.0f;
        float totalW = cardSz * 4.0f + gap * 3.0f;
        float sx = (static_cast<float>(gApp.width) - totalW) * 0.5f;
        float sy = (static_cast<float>(gApp.height) - cardSz) * 0.5f;
        drawOverlayRect(sx - 20.0f, sy - 20.0f, totalW + 40.0f, cardSz + 40.0f, nullptr, {0.10f, 0.12f, 0.18f, 0.92f});
        for (int i = 0; i < 4; ++i) {
            float bx = sx + static_cast<float>(i) * (cardSz + gap);
            drawOverlayRect(bx - 4.0f, sy - 4.0f, cardSz + 8.0f, cardSz + 8.0f, nullptr, {0.82f, 0.66f, 0.24f, 0.95f});
            drawOverlayRect(bx, sy, cardSz, cardSz, nullptr, {0.18f, 0.22f, 0.30f, 1.0f});
            if (auto* srv = gApp.pieces2D[side][opts[i]].Get()) {
                drawOverlayRect(bx + 6.0f, sy + 6.0f, cardSz - 12.0f, cardSz - 12.0f, srv, {1.0f, 1.0f, 1.0f, 1.0f});
            }
        }
    }

    renderActiveModalDialog();
    gApp.swapChain->Present(1, 0);
}

static void resetGame() {
    gApp.engine.reset();
    gApp.selectedSq = -1;
    gApp.suggestedFrom = -1;
    gApp.suggestedTo = -1;
    gApp.legalForSelected.clear();
    gApp.anim.active = false;
    gApp.boredActive = false;
    gApp.boredSq = -1;
    gApp.followCamBlend = 0.0f;
    gApp.followCamInit = false;
    gApp.idleTurnTimer = 0.0f;
    gApp.yaw = (gApp.vsAI && gApp.humanColor == chess::BLACK) ? 3.14159265f : 0.0f;
    gApp.aiThinking = (gApp.vsAI && gApp.engine.turn != gApp.humanColor);
    gApp.aiDelayTimer = 0.65f;
    gApp.advisorBlue.playClip(lc::AdvisorAnim::Neutral, false, gApp.ctx.Get());
    gApp.advisorRed.playClip(lc::AdvisorAnim::Neutral, false, gApp.ctx.Get());
    updateTitle();
}

static void startCampaignStage(int stage) {
    gApp.tutorial.active = false;
    gApp.campaignMode = true;
    gApp.campaignStage = std::clamp(stage, 0, 5);
    gApp.activeTheme = (gApp.campaignStage < 3) ? THEME_PIRATES : THEME_WESTERN;
    gApp.themes[gApp.activeTheme].activeScene = gApp.campaignStage % 3;
    gApp.vsAI = true;
    gApp.aiDifficulty = (gApp.campaignStage % 3) + 1; // Novice -> Casual -> Club
    resetGame();
    enterScreen(SCREEN_GAME, false);
    if (gApp.musicEnabled) updateMusic();
    saveSettings();
}

static void toggleTutorialMode() {
    gApp.campaignMode = false;
    gApp.tutorial.active = !gApp.tutorial.active;
    gApp.puzzlePendingAdvance = false;
    if (gApp.tutorial.active) {
        gApp.activeTheme = THEME_STAUNTON;
        gApp.vsAI = false;
        gApp.tutorial.loadCurrentIntoEngine(gApp.engine);
        gApp.selectedSq = -1;
        gApp.suggestedFrom = -1;
        gApp.suggestedTo = -1;
        gApp.legalForSelected.clear();
        gApp.aiThinking = false;
        enterScreen(SCREEN_GAME, false);
        if (gApp.musicEnabled) updateMusic();
        gApp.tutorial.playVoiceFromRes("Samples/Study01.wav", gApp.soundEnabled);
    } else {
        gApp.vsAI = true;
        resetGame();
    }
    updateTitle();
}

static int hitTestKingsRoom(int mx, int my) {
    int best = -1;
    float bestD2 = 1e30f;
    for (size_t i = 0; i < gApp.roomHotspots.size(); ++i) {
        const auto& h = gApp.roomHotspots[i];
        if (!h.onScreen) continue;
        float dx = static_cast<float>(mx) - h.scrX;
        float dy = static_cast<float>(my) - h.scrY;
        float d2 = dx * dx + dy * dy;
        float r = h.pickRadiusPx * (static_cast<float>(gApp.height) / 720.0f);
        if (d2 <= r * r && d2 < bestD2) {
            bestD2 = d2;
            best = static_cast<int>(i);
        }
    }
    return best;
}

static void triggerKingsRoomAction(int actionId) {
    switch (actionId) {
        case 0: // Chessboard -> Authentic Quick Start Match Setup Window
            playSfx(L"menus\\sounds\\Ok.wav");
            openDialog(DLG_QUICKSTART);
            break;
        case 1: // Curtains / DrawString -> Authentic Story / Adventure Campaign Window
            playSfx(L"menus\\sounds\\Ok.wav");
            openDialog(DLG_STORY);
            break;
        case 2: // Open Book -> 3D King's Library Bookroom
            playSfx(L"menus\\sounds\\Ok.wav");
            if (gApp.hasBookroom) enterScreen(SCREEN_BOOKROOM, false);
            else { gApp.tutorial.active = false; toggleTutorialMode(); }
            break;
        case 3: // Scrapbook on floor -> 60-Cutscene Album & Victory Certificates
            playSfx(L"menus\\sounds\\Ok.wav");
            openDialog(DLG_SCRAPBOOK);
            break;
        case 4: // Treasure Chest -> Load Saved Game Window
            playSfx(L"menus\\sounds\\Ok.wav");
            openDialog(DLG_LOADGAME);
            break;
        case 5: // Crystal Ball -> Settings & Options Window
            playSfx(L"menus\\sounds\\Ok.wav");
            openDialog(DLG_OPTIONS);
            break;
        case 6: // Scroll / Quill on Throne -> Change Player (Name Registration)
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.regAddingNew = false;
            enterScreen(SCREEN_REGISTER, true);
            break;
        case 7: // Trap Door -> Exit Confirmation Dialog!
            playSfx(L"menus\\sounds\\Ok.wav");
            openDialog(DLG_CONFIRM_QUIT);
            break;
    }
}

static void triggerHudAction(int actionId) {
    switch (actionId) {
        case 0: // Options (!) -> In-Game Options / Pause Menu
            playSfx(L"menus\\sounds\\Ok.wav");
            openDialog(DLG_IN_GAME_MENU);
            break;
        case 1: // Toggle authentic 2D Sprite Board / 3D Perspective Board
            playSfx(L"sounds\\squeaky.wav");
            gApp.topDown2D = !gApp.topDown2D;
            updateTitle();
            break;
        case 2: // Cycle Camera preset
            playSfx(L"sounds\\squeaky.wav");
            gApp.topDown2D = false;
            gApp.camPreset = (gApp.camPreset + 1) % 4;
            if (gApp.camPreset == 0)      { gApp.yaw = 0.0f;        gApp.pitch = 0.66f; gApp.distance = 500.0f; }
            else if (gApp.camPreset == 1) { gApp.yaw = 0.65f;       gApp.pitch = 0.58f; gApp.distance = 490.0f; }
            else if (gApp.camPreset == 2) { gApp.yaw = 3.14159265f; gApp.pitch = 0.66f; gApp.distance = 500.0f; }
            else                          { gApp.yaw = -0.65f;      gApp.pitch = 0.52f; gApp.distance = 500.0f; }
            break;
        case 3: // Toggle Show Possible Moves
            playSfx(L"sounds\\squeaky.wav");
            gApp.showHints = !gApp.showHints;
            saveSettings();
            showToast(gApp.showHints ? L"Possible Moves: ON" : L"Possible Moves: OFF", 1.8f);
            break;
        case 4: // Suggest Move (AI Hint or Tutorial Puzzle Solution!)
            playSfx(L"sounds\\squeaky.wav");
            if (gApp.tutorial.active && !gApp.tutorial.puzzles.empty()) {
                const auto& pz = gApp.tutorial.puzzles[gApp.tutorial.currentIdx % gApp.tutorial.puzzles.size()];
                gApp.suggestedFrom = pz.hintFrom;
                gApp.suggestedTo = pz.hintTo;
                gApp.selectedSq = pz.hintFrom;
                gApp.legalForSelected = gApp.engine.legalMovesFrom(pz.hintFrom);
            } else if (!gApp.aiThinking && !gApp.anim.active) {
                chess::Move best{};
                if (gApp.engine.findBestMove(3, best)) {
                    gApp.suggestedFrom = best.from;
                    gApp.suggestedTo = best.to;
                    gApp.selectedSq = best.from;
                    gApp.legalForSelected = gApp.engine.legalMovesFrom(best.from);
                }
            }
            break;
        case 5: // Undo Move
            playSfx(L"sounds\\squeaky.wav");
            if (!gApp.anim.active) {
                if (gApp.vsAI && gApp.engine.history.size() >= 2 && gApp.engine.turn == gApp.humanColor) {
                    gApp.engine.undoMove();
                    gApp.engine.undoMove();
                } else {
                    gApp.engine.undoMove();
                }
                gApp.selectedSq = -1;
                gApp.suggestedFrom = -1;
                gApp.suggestedTo = -1;
                gApp.legalForSelected.clear();
                gApp.aiThinking = false;
                updateTitle();
            }
            break;
        case 6: // Resign -> Authentic "Are you sure you want to resign?" confirmation dialog!
            playSfx(L"menus\\sounds\\Ok.wav");
            openDialog(DLG_CONFIRM_RESIGN);
            break;
    }
}

#include "ui_modals.hpp"

static int hitTestHud(int mx, int my) {
    if (!gApp.hudVisible) return -1;
    layoutHudButtons();
    for (size_t i = 0; i < gApp.hudButtons.size(); ++i) {
        const auto& b = gApp.hudButtons[i];
        if (mx >= b.x && mx <= b.x + b.w && my >= b.y && my <= b.y + b.h) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE:
            if (gApp.swapChain && wp != SIZE_MINIMIZED) {
                createRenderTargets(LOWORD(lp), HIWORD(lp));
                updateTitle();
            }
            return 0;
        case WM_CHAR:
            if (gApp.activeDialog != DLG_NONE) return 0;
            if (gApp.screen == SCREEN_REGISTER && gApp.regAddingNew) {
                wchar_t ch = static_cast<wchar_t>(wp);
                if (ch == L'\r') {
                    handleUiAction(ACT_REG_ENTER, 0);
                } else if (ch == L'\b') {
                    if (!gApp.regNewNameBuf.empty()) {
                        gApp.regNewNameBuf.pop_back();
                        gApp.regPanelDirty = true;
                    }
                } else if (ch >= 32 && ch <= 126 && gApp.regNewNameBuf.size() < 18) {
                    gApp.regNewNameBuf.push_back(ch);
                    gApp.regPanelDirty = true;
                }
                return 0;
            }
            break;
        case WM_KEYDOWN:
            if (gApp.activeDialog != DLG_NONE) {
                if (wp == VK_ESCAPE) {
                    playSfx(L"menus\\sounds\\Cancel.wav");
                    closeDialog();
                } else if (wp == VK_RETURN) {
                    if (gApp.activeDialog == DLG_CONFIRM_RESIGN || gApp.activeDialog == DLG_CONFIRM_QUIT ||
                        gApp.activeDialog == DLG_CONFIRM_EXIT_TO_ROOM || gApp.activeDialog == DLG_CONFIRM_DELETE_PROFILE) {
                        handleUiAction(ACT_CONFIRM_YES, 0);
                    } else if (gApp.activeDialog == DLG_QUICKSTART) {
                        handleUiAction(ACT_QS_START, 0);
                    } else if (gApp.activeDialog == DLG_LOADGAME) {
                        handleUiAction(ACT_LOAD_CONFIRM, 0);
                    } else if (gApp.activeDialog == DLG_OPTIONS) {
                        handleUiAction(ACT_OPT_CLOSE, 0);
                    } else if (gApp.activeDialog == DLG_GAMEOVER) {
                        handleUiAction(gApp.gameOverCanNextStage ? ACT_GO_NEXT : ACT_GO_REPLAY, 0);
                    }
                }
                return 0;
            }
            if (gApp.screen == SCREEN_REGISTER) {
                if (wp == VK_ESCAPE) {
                    handleUiAction(ACT_REG_CANCEL, 0);
                } else if (!gApp.regAddingNew) {
                    if (wp == VK_RETURN) handleUiAction(ACT_REG_ENTER, 0);
                    else if (wp == VK_UP) handleUiAction(ACT_REG_SELECT, std::max(0, gApp.profiles.activeIdx - 1));
                    else if (wp == VK_DOWN) handleUiAction(ACT_REG_SELECT, std::min(static_cast<int>(gApp.profiles.profiles.size()) - 1, gApp.profiles.activeIdx + 1));
                    else if (wp == 'N') handleUiAction(ACT_REG_NEW, 0);
                }
                return 0;
            }
            if (gApp.screen == SCREEN_KINGS_ROOM) {
                if (wp == VK_ESCAPE) { enterScreen(SCREEN_REGISTER, true); }
                else if (wp == '1' || wp == VK_RETURN) { triggerKingsRoomAction(0); }
                else if (wp == '2') { triggerKingsRoomAction(1); }
                else if (wp == '3') { triggerKingsRoomAction(2); }
                else if (wp == '4') { triggerKingsRoomAction(3); }
                else if (wp == '5') { triggerKingsRoomAction(4); }
                else if (wp == '6') { triggerKingsRoomAction(5); }
                else if (wp == 'M') { gApp.musicEnabled = !gApp.musicEnabled; updateMusic(); }
                return 0;
            }
            if (gApp.cutscene.active) {
                if (wp == VK_SPACE || wp == VK_ESCAPE || wp == VK_RETURN) {
                    stopCaptureCutscene();
                }
                return 0;
            }
            if (gApp.screen == SCREEN_BOOKROOM) {
                if (wp == VK_ESCAPE || wp == 'L') { enterScreen(SCREEN_KINGS_ROOM, false); }
                else if (wp == '1' || wp == '2' || wp == '3') {
                    gApp.tutorial.currentIdx = (wp == '1') ? 0 : (wp == '2' ? 5 : 8);
                    gApp.tutorial.active = false;
                    toggleTutorialMode();
                }
                return 0;
            }
            if (gApp.promoPending) {
                chess::PieceType choice = chess::EMPTY;
                if (wp == 'Q') choice = chess::QUEEN;
                else if (wp == 'R') choice = chess::ROOK;
                else if (wp == 'B') choice = chess::BISHOP;
                else if (wp == 'N') choice = chess::KNIGHT;
                else if (wp == VK_ESCAPE) { gApp.promoPending = false; updateTitle(); return 0; }
                if (choice != chess::EMPTY) {
                    gApp.promoPending = false;
                    gApp.promoBaseMove.promo = choice;
                    executeMoveWithFX(gApp.promoBaseMove);
                }
                return 0;
            }
            if (wp == VK_ESCAPE) { openDialog(DLG_IN_GAME_MENU); return 0; }
            else if (wp == 'L' && gApp.hasBookroom) { enterScreen(SCREEN_BOOKROOM, false); }
            else if (wp == 'P') { toggleTutorialMode(); }
            else if (wp == 'G') {
                if (gApp.campaignMode) { gApp.campaignMode = false; updateTitle(); }
                else { startCampaignStage(gApp.campaignStage); }
            } else if (wp == VK_OEM_4 && gApp.tutorial.active && !gApp.tutorial.puzzles.empty()) { // '[' prev puzzle
                gApp.tutorial.currentIdx = (gApp.tutorial.currentIdx + static_cast<int>(gApp.tutorial.puzzles.size()) - 1) % static_cast<int>(gApp.tutorial.puzzles.size());
                gApp.tutorial.loadCurrentIntoEngine(gApp.engine);
                gApp.selectedSq = gApp.suggestedFrom = gApp.suggestedTo = -1;
                gApp.legalForSelected.clear();
                updateTitle();
            } else if (wp == VK_OEM_6 && gApp.tutorial.active && !gApp.tutorial.puzzles.empty()) { // ']' next puzzle
                gApp.tutorial.currentIdx = (gApp.tutorial.currentIdx + 1) % static_cast<int>(gApp.tutorial.puzzles.size());
                gApp.tutorial.loadCurrentIntoEngine(gApp.engine);
                gApp.selectedSq = gApp.suggestedFrom = gApp.suggestedTo = -1;
                gApp.legalForSelected.clear();
                updateTitle();
            } else if (wp == 'N') {
                if (gApp.tutorial.active) {
                    gApp.tutorial.loadCurrentIntoEngine(gApp.engine);
                    updateTitle();
                } else if (gApp.campaignMode) {
                    startCampaignStage(gApp.campaignStage);
                } else {
                    resetGame();
                }
            }
            else if (wp == 'C') {
                static const char* samples[] = {"pawnvpawn", "knightvrook", "kingvqueen", "bishopvpawn", "rookvrook", "queenvknight"};
                int tid = (gApp.activeTheme == THEME_STAUNTON) ? THEME_PIRATES : gApp.activeTheme;
                if (gApp.activeTheme == THEME_STAUNTON) gApp.activeTheme = THEME_PIRATES;
                startCaptureCutscene(tid, samples[gApp.previewCutIndex % 6]);
                ++gApp.previewCutIndex;
            } else if (wp == 'K') {
                gApp.cutscenesEnabled = !gApp.cutscenesEnabled;
                updateTitle();
            } else if (wp == 'B') {
                ThemeData& th = gApp.themes[gApp.activeTheme];
                if (th.sceneCount > 1) {
                    th.activeScene = (th.activeScene + 1) % th.sceneCount;
                    updateTitle();
                }
            }
            else if (wp == 'U') {
                if (!gApp.anim.active) {
                    if (gApp.vsAI && gApp.engine.history.size() >= 2 && gApp.engine.turn == chess::WHITE) {
                        gApp.engine.undoMove();
                        gApp.engine.undoMove();
                    } else {
                        gApp.engine.undoMove();
                    }
                    gApp.selectedSq = -1;
                    gApp.legalForSelected.clear();
                    gApp.aiThinking = false;
                    updateTitle();
                }
            } else if (wp == 'A') {
                gApp.vsAI = !gApp.vsAI;
                gApp.aiThinking = (gApp.vsAI && gApp.engine.turn == chess::BLACK);
                gApp.aiDelayTimer = 0.2f;
                updateTitle();
            } else if (wp == 'D') {
                gApp.aiDifficulty = (gApp.aiDifficulty % 4) + 1;
                updateTitle();
            } else if (wp == 'H') {
                gApp.showHints = !gApp.showHints;
            } else if (wp == 'T') {
                for (int i = 1; i <= THEME_COUNT; ++i) {
                    int next = (gApp.activeTheme + i) % THEME_COUNT;
                    if (gApp.themes[next].loaded) { gApp.activeTheme = next; break; }
                }
                if (gApp.musicEnabled) updateMusic();
                if (gApp.advisorVisible) refreshAdvisorVideo();
                updateTitle();
            } else if (wp == 'E') {
                gApp.showScenery = !gApp.showScenery;
            } else if (wp == 'F') {
                gApp.followCamEnabled = !gApp.followCamEnabled;
                if (!gApp.followCamEnabled) { gApp.followCamBlend = 0.0f; gApp.followCamInit = false; }
                saveSettings();
                updateTitle();
            } else if (wp == 'M') {
                gApp.musicEnabled = !gApp.musicEnabled;
                updateMusic();
                updateTitle();
            } else if (wp == 'V') {
                gApp.advisorVisible = !gApp.advisorVisible;
                refreshAdvisorVideo();
                updateTitle();
            } else if (wp == 'S') {
                gApp.soundEnabled = !gApp.soundEnabled;
            } else if (wp == 'R') {
                gApp.yaw += 3.14159265f;
            } else if (wp == '1') { gApp.yaw = 0.0f;       gApp.pitch = 0.66f; gApp.distance = 500.0f; }
            else if (wp == '2') { gApp.yaw = 0.0f;       gApp.pitch = 1.48f; gApp.distance = 480.0f; }
            else if (wp == '3') { gApp.yaw = 3.14159265f;gApp.pitch = 0.66f; gApp.distance = 500.0f; }
            else if (wp == '4') { gApp.yaw = 0.78f;      gApp.pitch = 0.44f; gApp.distance = 500.0f; }
            return 0;
        case WM_LBUTTONDOWN: {
            int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
            if (gApp.activeDialog != DLG_NONE) {
                int act = ACT_NONE, prm = 0;
                if (hitTestUiRects(mx, my, act, prm)) {
                    handleUiAction(act, prm);
                }
                return 0;
            }
            if (gApp.screen == SCREEN_REGISTER) {
                int act = ACT_NONE, prm = 0;
                if (hitTestUiRects(mx, my, act, prm)) {
                    handleUiAction(act, prm);
                }
                return 0;
            }
            if (gApp.screen == SCREEN_KINGS_ROOM) {
                int hs = hitTestKingsRoom(mx, my);
                if (hs >= 0) triggerKingsRoomAction(gApp.roomHotspots[hs].actionId);
                return 0;
            }
            if (gApp.cutscene.active) {
                stopCaptureCutscene();
                return 0;
            }
            if (gApp.screen == SCREEN_BOOKROOM) {
                int third = std::max(1, gApp.width / 3);
                int book = std::clamp(mx / third, 0, 2);
                gApp.tutorial.currentIdx = (book == 0) ? 0 : (book == 1 ? 5 : 8);
                gApp.tutorial.active = false;
                toggleTutorialMode();
                return 0;
            }
            if (gApp.promoPending) {
                const chess::PieceType opts[4] = {chess::QUEEN, chess::ROOK, chess::BISHOP, chess::KNIGHT};
                float cardSz = std::clamp(static_cast<float>(gApp.height) * 0.14f, 64.0f, 128.0f);
                float gap = 16.0f;
                float totalW = cardSz * 4.0f + gap * 3.0f;
                float sx = (static_cast<float>(gApp.width) - totalW) * 0.5f;
                float sy = (static_cast<float>(gApp.height) - cardSz) * 0.5f;
                for (int i = 0; i < 4; ++i) {
                    float bx = sx + static_cast<float>(i) * (cardSz + gap);
                    if (mx >= bx && mx <= bx + cardSz && my >= sy && my <= sy + cardSz) {
                        gApp.promoPending = false;
                        gApp.promoBaseMove.promo = opts[i];
                        executeMoveWithFX(gApp.promoBaseMove);
                        return 0;
                    }
                }
                return 0;
            }
            int hudIdx = hitTestHud(mx, my);
            if (hudIdx >= 0) {
                triggerHudAction(gApp.hudButtons[hudIdx].actionId);
                return 0;
            }
            if (gApp.topDown2D && gApp.board2DSize > 0.0f) {
                int c = static_cast<int>(std::floor((mx - gApp.board2DX) / (gApp.board2DSize / 8.0f)));
                int rFromTop = static_cast<int>(std::floor((my - gApp.board2DY) / (gApp.board2DSize / 8.0f)));
                int r = 7 - rFromTop;
                handleBoardClick(chess::Engine::inBounds(r, c) ? chess::Engine::sq(r, c) : -1);
                return 0;
            }
            handleBoardClick(pickSquareAtMouse(mx, my));
            return 0;
        }
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
            gApp.orbiting = true;
            gApp.lastMouse = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            SetCapture(hwnd);
            return 0;
        case WM_RBUTTONUP:
        case WM_MBUTTONUP:
            gApp.orbiting = false;
            ReleaseCapture();
            return 0;
        case WM_MOUSEMOVE:
            if (gApp.activeDialog != DLG_NONE || gApp.screen == SCREEN_REGISTER) {
                int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
                int act = -1, prm = -1;
                hitTestUiRects(mx, my, act, prm);
                gApp.hoverUiAction = act;
                gApp.hoverUiParam  = prm;
                return 0;
            }
            if (gApp.orbiting) {
                int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
                gApp.yaw   += (x - gApp.lastMouse.x) * 0.008f;
                gApp.pitch += (y - gApp.lastMouse.y) * 0.008f;
                gApp.pitch = std::clamp(gApp.pitch, 0.22f, 1.50f);
                gApp.lastMouse = {x, y};
            } else if (gApp.screen == SCREEN_KINGS_ROOM) {
                int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
                int hs = hitTestKingsRoom(mx, my);
                if (hs != gApp.hoverHotspot) {
                    gApp.hoverHotspot = hs;
                    gApp.roomBannerDirty = true;
                    if (hs >= 0 && hs != gApp.lastSpokenHotspot) {
                        gApp.lastSpokenHotspot = hs;
                        playSfx(gApp.roomHotspots[hs].voiceWav);
                        if (gApp.kingTalkAni.valid()) {
                            gApp.kingAnimState = KING_TALK;
                            gApp.kingAnimFrame = 0.0f;
                            gApp.kingAnimLoopsLeft = 2;
                        }
                    }
                }
            } else if (gApp.screen == SCREEN_GAME) {
                int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
                gApp.hoverHudIdx = hitTestHud(mx, my);
                gApp.hoverSq = (gApp.hoverHudIdx >= 0) ? -1 : pickSquareAtMouse(mx, my);
            }
            return 0;
        case WM_MOUSEWHEEL: {
            short delta = GET_WHEEL_DELTA_WPARAM(wp);
            gApp.distance *= (delta > 0) ? 0.9f : 1.1f;
            gApp.distance = std::clamp(gApp.distance, 200.0f, 1100.0f);
            return 0;
        }
        case WM_DESTROY:
            saveSettings();
            gApp.midi.stop();
            gApp.advisorBlue.close();
            gApp.advisorRed.close();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void saveBackbufferBmp(const std::string& path) {
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(gApp.swapChain->GetBuffer(0, IID_PPV_ARGS(&back)))) return;
    D3D11_TEXTURE2D_DESC td{};
    back->GetDesc(&td);

    ComPtr<ID3D11Texture2D> resolved = back;
    if (td.SampleDesc.Count > 1) {
        D3D11_TEXTURE2D_DESC rd = td;
        rd.SampleDesc.Count = 1;
        rd.SampleDesc.Quality = 0;
        rd.BindFlags = 0;
        if (FAILED(gApp.device->CreateTexture2D(&rd, nullptr, &resolved))) return;
        gApp.ctx->ResolveSubresource(resolved.Get(), 0, back.Get(), 0, td.Format);
    }

    D3D11_TEXTURE2D_DESC sd = td;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Usage = D3D11_USAGE_STAGING;
    sd.BindFlags = 0;
    sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    sd.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> stage;
    if (FAILED(gApp.device->CreateTexture2D(&sd, nullptr, &stage))) return;
    gApp.ctx->CopyResource(stage.Get(), resolved.Get());

    D3D11_MAPPED_SUBRESOURCE map{};
    if (FAILED(gApp.ctx->Map(stage.Get(), 0, D3D11_MAP_READ, 0, &map))) return;

    uint32_t w = td.Width, h = td.Height;
    uint32_t rowStride = ((w * 3 + 3) / 4) * 4;
    uint32_t imgSize = rowStride * h;
    uint32_t fileSize = 54 + imgSize;
    std::vector<uint8_t> bmp(fileSize, 0);
    bmp[0] = 'B'; bmp[1] = 'M';
    std::memcpy(bmp.data() + 2, &fileSize, 4);
    uint32_t off = 54; std::memcpy(bmp.data() + 10, &off, 4);
    uint32_t dib = 40; std::memcpy(bmp.data() + 14, &dib, 4);
    std::memcpy(bmp.data() + 18, &w, 4);
    std::memcpy(bmp.data() + 22, &h, 4);
    uint16_t planes = 1, bpp = 24;
    std::memcpy(bmp.data() + 26, &planes, 2);
    std::memcpy(bmp.data() + 28, &bpp, 2);
    std::memcpy(bmp.data() + 34, &imgSize, 4);

    const uint8_t* src = reinterpret_cast<const uint8_t*>(map.pData);
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* srow = src + y * map.RowPitch;
        uint8_t* drow = bmp.data() + 54 + (h - 1 - y) * rowStride;
        for (uint32_t x = 0; x < w; ++x) {
            drow[x * 3 + 0] = srow[x * 4 + 2]; // B
            drow[x * 3 + 1] = srow[x * 4 + 1]; // G
            drow[x * 3 + 2] = srow[x * 4 + 0]; // R
        }
    }
    gApp.ctx->Unmap(stage.Get(), 0);
    std::ofstream f(path, std::ios::binary);
    f.write(reinterpret_cast<const char*>(bmp.data()), bmp.size());
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR cmdLine, int showCmd) {
    bool smokeTest = (cmdLine && wcsstr(cmdLine, L"--smoke-test") != nullptr);
    bool dumpShots = (cmdLine && wcsstr(cmdLine, L"--dump-shots") != nullptr);

    // Optional --data "<path>" CLI override for original LEGO Chess assets
    std::wstring cliDataOverride;
    {
        int argc = 0;
        if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
            for (int i = 1; i + 1 < argc; ++i) {
                if (wcscmp(argv[i], L"--data") == 0) {
                    cliDataOverride = argv[i + 1];
                    break;
                }
            }
            LocalFree(argv);
        }
    }

    using SetDpiCtxFn = BOOL(WINAPI*)(HANDLE);
    if (auto user32 = GetModuleHandleW(L"user32.dll")) {
        if (auto fn = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"))) {
            fn(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4)));
        } else {
            SetProcessDPIAware();
        }
    }

    if (!initPortablePaths(cliDataOverride)) {
        if (!smokeTest) {
            MessageBoxW(nullptr,
                L"Could not find the original 1998 LEGO Chess game assets (staunton\\blue\\king.msh).\n\n"
                L"Place your original \"LEGO Chess\" folder (or a \"data\" folder containing its files) "
                L"next to LegoChess64.exe, copy LegoChess64.exe directly into your LEGO Chess install folder, "
                L"or launch with:\n    LegoChess64.exe --data \"C:\\Path\\To\\LEGO Chess\"",
                L"LEGO Chess 64-bit — Game Assets Not Found", MB_ICONERROR);
        }
        return 4;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = static_cast<HICON>(LoadImageW(
        hInst, MAKEINTRESOURCEW(101), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    wc.hIconSm = static_cast<HICON>(LoadImageW(
        hInst, MAKEINTRESOURCEW(101), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"LegoChess64Game";
    RegisterClassExW(&wc);

    DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rc{0, 0, gApp.width, gApp.height};
    AdjustWindowRect(&rc, style, FALSE);

    gApp.hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"LEGO Chess 64-bit", style,
        CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
        nullptr, nullptr, hInst, nullptr);
    if (!gApp.hwnd) return 1;

    if (!initD3D(gApp.hwnd)) {
        if (!smokeTest) MessageBoxW(gApp.hwnd, L"Failed to initialize Direct3D 11.", L"Error", MB_ICONERROR);
        return 2;
    }
    if (!loadAssets()) {
        if (!smokeTest) MessageBoxW(gApp.hwnd, L"Failed to load LEGO Chess Staunton assets.", L"Error", MB_ICONERROR);
        return 3;
    }

    updateTitle();

    if (dumpShots) {
        gApp.screen = SCREEN_GAME;
        gApp.advisorVisible = false;
        gApp.followCamEnabled = false;
        gApp.engine.reset();

        // 1. Close-up of Western Blue Bishop & Queen shields (front view)
        gApp.activeTheme = THEME_WESTERN;
        gApp.themes[THEME_WESTERN].activeScene = 0;
        gApp.yaw = 3.14159265f; gApp.pitch = 0.25f; gApp.distance = 250.0f;
        renderFrame();
        saveBackbufferBmp(gApp.exeDir + "\\shot_wes_shields.bmp");

        // 2. Close-up of Pirates Blue Queen hat feathers & King ship wheel
        gApp.activeTheme = THEME_PIRATES;
        gApp.themes[THEME_PIRATES].activeScene = 0;
        gApp.yaw = 3.14159265f; gApp.pitch = 0.25f; gApp.distance = 250.0f;
        renderFrame();
        saveBackbufferBmp(gApp.exeDir + "\\shot_pir_decals.bmp");

        // 3. Verify western/queenvrook (inverted rev/) with Blue winning vs Red winning!
        gApp.activeTheme = THEME_WESTERN;
        if (startCaptureCutscene(THEME_WESTERN, "queenvrook", true)) {
            gApp.cutscene.frameFloat = 150.0f;
            renderFrame();
            saveBackbufferBmp(gApp.exeDir + "\\shot_w_qvr_blue.bmp");
            stopCaptureCutscene();
        }
        if (startCaptureCutscene(THEME_WESTERN, "queenvrook", false)) {
            gApp.cutscene.frameFloat = 150.0f;
            renderFrame();
            saveBackbufferBmp(gApp.exeDir + "\\shot_w_qvr_red.bmp");
            stopCaptureCutscene();
        }
        return 0;
    }

    if (smokeTest) {
        if (!gApp.hasRegScreen || !gApp.hasKingsRoom) return 24;
        if (!gApp.ui.frameC || !gApp.ui.themePic[0] || !gApp.ui.themePic[1] || !gApp.ui.themePic[2]) return 32;
        if (!gApp.ui.scrapThumbs[0][0] || !gApp.ui.scrapThumbs[1][29] || !gApp.ui.certPirate) return 33;
        gApp.profiles.ensureNonEmpty();
        syncActiveProfileToApp();
        if (!gApp.kingSkel.valid() || !gApp.kingWaveAni.valid() || !gApp.kingStoodAni.valid() || !gApp.kingTalkAni.valid()) return 25;
        for (int t = THEME_PIRATES; t <= THEME_WESTERN; ++t) {
            for (int c = 0; c < 2; ++c) {
                for (int p = 1; p <= 6; ++p) {
                    if (!gApp.themes[t].skelPieces[c][p].valid() ||
                        !gApp.themes[t].walkAnis[c][p].valid() ||
                        !gApp.themes[t].boredAnis[c][p].valid()) return 26;
                }
            }
        }
        gApp.screen = SCREEN_REGISTER; renderFrame();
        gApp.screen = SCREEN_KINGS_ROOM; gApp.kingAnimState = KING_WAVE; gApp.kingAnimFrame = 12.0f;
        for (ActiveDialog d : {DLG_QUICKSTART, DLG_STORY, DLG_SCRAPBOOK, DLG_OPTIONS, DLG_LOADGAME, DLG_CONFIRM_QUIT}) {
            openDialog(d); renderFrame();
        }
        closeDialog();
        gApp.screen = SCREEN_BOOKROOM; renderFrame();
        gApp.screen = SCREEN_GAME;
        for (ActiveDialog d : {DLG_IN_GAME_MENU, DLG_CONFIRM_RESIGN, DLG_CONFIRM_EXIT_TO_ROOM, DLG_GAMEOVER}) {
            openDialog(d); renderFrame();
        }
        closeDialog();
        if (!gApp.themes[THEME_STAUNTON].loaded) return 12;
        if (!gApp.themes[THEME_PIRATES].loaded)  return 13;
        if (!gApp.themes[THEME_WESTERN].loaded)  return 14;
        for (int t = 0; t < THEME_COUNT; ++t) {
            if (gApp.themes[t].flagFrames[0].size() < 10 || gApp.themes[t].flagFrames[1].size() < 10) return 34;
        }
        if (!gApp.aniVerified || gApp.aniFrameCount == 0) return 15;
        if (gApp.hudButtons.size() < 7) return 22;
        // Verify MIDI parsing for all 3 theme tracks (without starting audio thread in smoke-test)
        for (int t = 0; t < THEME_COUNT; ++t) {
            lc::MidiPlayer testMidi;
            if (!testMidi.load(gApp.gameRoot + "\\" + gApp.themes[t].midiRelPath) || testMidi.eventCount() < 100) {
                return 18 + t;
            }
        }
        // Verify dual in-window Advisor AVI decoding
        gApp.activeTheme = THEME_PIRATES;
        gApp.advisorVisible = true;
        refreshAdvisorVideo();
        if (!gApp.advisorBlue.active || !gApp.advisorRed.active) return 21;
        gApp.advisorBlue.update(0.5f, gApp.ctx.Get());
        gApp.advisorRed.update(0.5f, gApp.ctx.Get());
        renderFrame();
        gApp.advisorVisible = false;
        gApp.advisorBlue.close();
        gApp.advisorRed.close();
        // Verify Knight L-shaped tile waypoint pathing (b1 -> b2 -> b3 -> c3, 4 waypoints, 3 tiles = 120 units!)
        gApp.engine.reset();
        executeMoveWithFX({chess::Engine::sq(0, 1), chess::Engine::sq(2, 2)}); // Nb1-c3
        if (gApp.anim.mainPath.pts.size() != 4 || gApp.anim.mainPath.totalLen < 119.0f || gApp.anim.mainPath.hopDist.empty()) return 31;
        gApp.anim.active = false;
        gApp.engine.reset();

        // Verify deferred capture approach -> arrival -> cutscene trigger + MIDI pause/resume!
        gApp.activeTheme = THEME_PIRATES;
        gApp.cutscenesEnabled = true;
        gApp.tutorial.active = false;
        gApp.engine.reset();
        gApp.engine.applyMoveRaw({chess::Engine::sq(1, 4), chess::Engine::sq(3, 4)}); // e2-e4
        gApp.engine.applyMoveRaw({chess::Engine::sq(6, 3), chess::Engine::sq(4, 3)}); // d7-d5
        executeMoveWithFX({chess::Engine::sq(3, 4), chess::Engine::sq(4, 3)});        // e4xd5 capture!
        if (!gApp.anim.active || !gApp.anim.hasCapture || gApp.cutscene.active) return 29;
        renderFrame(); // mid-approach render with both attacker walking & defender standing
        onMoveAnimArrived();
        if (!gApp.cutscene.active || !gApp.midi.isPaused()) return 30;
        gApp.cutscene.frameFloat = 150.0f;
        renderFrame();
        stopCaptureCutscene();
        if (gApp.midi.isPaused()) return 28;
        gApp.engine.reset();
        gApp.activeTheme = THEME_WESTERN;
        if (!startCaptureCutscene(THEME_WESTERN, "knightvrook", false)) return 17;
        gApp.cutscene.frameFloat = 60.0f;
        renderFrame();
        stopCaptureCutscene();
        // Verify all 12 Tutorial puzzles load cleanly & every hint move solves its puzzle!
        if (!gApp.tutorial.hasVoiceovers || gApp.tutorial.puzzles.size() < 12) return 23;
        for (size_t pi = 0; pi < gApp.tutorial.puzzles.size(); ++pi) {
            gApp.tutorial.currentIdx = static_cast<int>(pi);
            gApp.tutorial.loadCurrentIntoEngine(gApp.engine);
            const auto& pz = gApp.tutorial.puzzles[pi];
            auto leg = gApp.engine.legalMovesFrom(pz.hintFrom);
            bool found = false;
            for (const auto& lm : leg) {
                if (lm.to == pz.hintTo) {
                    chess::Piece cap = gApp.engine.applyMoveRaw(lm);
                    if (!gApp.tutorial.checkMoveSolved(lm, cap, gApp.engine)) return 30 + static_cast<int>(pi);
                    found = true;
                    break;
                }
            }
            if (!found) return 50 + static_cast<int>(pi);
        }
        gApp.engine.reset();
        // Verify chess engine rules & AI reply cleanly
        auto startMoves = gApp.engine.legalMoves(chess::WHITE);
        if (startMoves.size() != 20) return 10;
        chess::Move e2e4{chess::Engine::sq(1,4), chess::Engine::sq(3,4)};
        gApp.engine.applyMoveRaw(e2e4);
        chess::Move aiMove{};
        if (!gApp.engine.findBestMove(2, aiMove)) return 11;
        gApp.engine.applyMoveRaw(aiMove);
        // Smoke-render all 3 themes with scenery enabled
        for (int t = 0; t < THEME_COUNT; ++t) {
            gApp.activeTheme = t;
            renderFrame();
        }
        return 0;
    }

    // Load saved user preferences & player profiles, then open to "Who's Playing?" Registration!
    loadSettings();
    gApp.profiles.load(gApp.playerName);
    syncActiveProfileToApp();
    gApp.screen = SCREEN_REGISTER;
    gApp.regAddingNew = false;
    gApp.regPanelDirty = true;
    updateTitle();
    if (gApp.musicEnabled) updateMusic();
    playSfx(L"menus\\sounds\\MM_Reg.wav");

    ShowWindow(gApp.hwnd, showCmd);
    UpdateWindow(gApp.hwnd);

    LARGE_INTEGER freq, prev;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);

    MSG msg{};
    while (msg.message != WM_QUIT) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) break;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (msg.message == WM_QUIT) break;

        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        float dt = static_cast<float>(now.QuadPart - prev.QuadPart) / static_cast<float>(freq.QuadPart);
        dt = std::min(dt, 0.05f);
        prev = now;
        gApp.timeSec += dt;
        if (gApp.toastTimer > 0.0f) gApp.toastTimer = std::max(0.0f, gApp.toastTimer - dt);

        if (gApp.screen != SCREEN_GAME) {
            if (gApp.screen == SCREEN_KINGS_ROOM && gApp.kingSkel.valid()) {
                if (gApp.kingAnimState == KING_WAVE && gApp.kingWaveAni.valid()) {
                    gApp.kingAnimFrame += dt * 22.0f;
                    if (gApp.kingAnimFrame >= static_cast<float>(gApp.kingWaveAni.numFrames - 1)) {
                        gApp.kingAnimState = KING_STOOD;
                        gApp.kingAnimFrame = 0.0f;
                    }
                } else if (gApp.kingAnimState == KING_TALK && gApp.kingTalkAni.valid()) {
                    gApp.kingAnimFrame += dt * 20.0f;
                    if (gApp.kingAnimFrame >= static_cast<float>(gApp.kingTalkAni.numFrames)) {
                        gApp.kingAnimFrame -= static_cast<float>(gApp.kingTalkAni.numFrames);
                        if (--gApp.kingAnimLoopsLeft <= 0) {
                            gApp.kingAnimState = KING_STOOD;
                            gApp.kingAnimFrame = 0.0f;
                        }
                    }
                } else if (gApp.kingAnimState == KING_HOORAY && gApp.kingHoorayAni.valid()) {
                    gApp.kingAnimFrame += dt * 22.0f;
                    if (gApp.kingAnimFrame >= static_cast<float>(gApp.kingHoorayAni.numFrames - 1)) {
                        gApp.kingAnimState = KING_STOOD;
                        gApp.kingAnimFrame = 0.0f;
                    }
                } else if (gApp.kingStoodAni.valid()) {
                    gApp.kingAnimFrame = std::fmod(gApp.kingAnimFrame + dt * 16.0f, static_cast<float>(gApp.kingStoodAni.numFrames));
                }
            }
            renderFrame();
            continue;
        }

        if (gApp.advisorVisible) {
            // Smoothly hoist the active player's Advisor flag to the top of the pole and lower the waiting side's flag
            float targetB = (gApp.engine.turn == chess::WHITE) ? 0.0f : 1.0f;
            float targetR = (gApp.engine.turn == chess::BLACK) ? 0.0f : 1.0f;
            float k = 1.0f - std::exp(-dt * 8.0f);
            gApp.flagHeightNorm[0] += (targetB - gApp.flagHeightNorm[0]) * k;
            gApp.flagHeightNorm[1] += (targetR - gApp.flagHeightNorm[1]) * k;

            // Trigger bored/nap reaction if active player sits idle for 12 seconds
            if (!gApp.cutscene.active && !gApp.anim.active && !gApp.aiThinking) {
                auto st = gApp.engine.status();
                if (st == chess::GameStatus::Playing || st == chess::GameStatus::Check) {
                    gApp.idleTurnTimer += dt;
                    if (gApp.idleTurnTimer >= 12.0f) {
                        gApp.idleTurnTimer = 0.0f;
                        auto& curAdv = (gApp.engine.turn == chess::WHITE) ? gApp.advisorBlue : gApp.advisorRed;
                        if (!curAdv.isPlaying()) {
                            curAdv.playClip(lc::AdvisorAnim::Bored, false, gApp.ctx.Get());
                        }
                    }
                }
            }
            if (gApp.advisorBlue.active) gApp.advisorBlue.update(dt, gApp.ctx.Get());
            if (gApp.advisorRed.active)  gApp.advisorRed.update(dt, gApp.ctx.Get());
        }

        if (gApp.cutscene.active) {
            if (!gApp.cutscene.update(dt, gApp.soundEnabled)) {
                stopCaptureCutscene();
            }
            renderFrame();
            continue;
        }

        if (gApp.puzzlePendingAdvance && gApp.tutorial.active) {
            gApp.puzzleAdvanceTimer -= dt;
            if (gApp.puzzleAdvanceTimer <= 0.0f) {
                gApp.puzzlePendingAdvance = false;
                gApp.tutorial.currentIdx = (gApp.tutorial.currentIdx + 1) % static_cast<int>(gApp.tutorial.puzzles.size());
                gApp.tutorial.loadCurrentIntoEngine(gApp.engine);
                gApp.selectedSq = gApp.suggestedFrom = gApp.suggestedTo = -1;
                gApp.legalForSelected.clear();
                updateTitle();
            }
        }

        if (gApp.anim.active) {
            gApp.anim.elapsed += dt;
            if (gApp.anim.elapsed >= gApp.anim.duration) {
                onMoveAnimArrived();
            }
        } else {
            // Play occasional authentic idle bored animations (<piece>bored.ani) on Pirates/Western pieces!
            const ThemeData& curTh = gApp.themes[gApp.activeTheme];
            if (gApp.boredActive) {
                if (gApp.boredSq >= 0 && gApp.boredSq < 64 && !gApp.engine.board[gApp.boredSq].isEmpty()) {
                    const auto& bp = gApp.engine.board[gApp.boredSq];
                    const auto& bc = curTh.boredAnis[bp.color][bp.type];
                    if (bc.valid()) {
                        gApp.boredFrame += dt * 18.0f;
                        if (gApp.boredFrame >= static_cast<float>(bc.numFrames - 1)) {
                            gApp.boredActive = false;
                            gApp.boredSq = -1;
                            gApp.boredCooldown = 4.5f + std::fmod(gApp.timeSec * 1.73f, 3.0f);
                        }
                    } else {
                        gApp.boredActive = false;
                        gApp.boredSq = -1;
                    }
                } else {
                    gApp.boredActive = false;
                    gApp.boredSq = -1;
                }
            } else {
                gApp.boredCooldown -= dt;
                if (gApp.boredCooldown <= 0.0f) {
                    std::vector<int> candidates;
                    for (int sq = 0; sq < 64; ++sq) {
                        const auto& bp = gApp.engine.board[sq];
                        if (!bp.isEmpty() && sq != gApp.selectedSq &&
                            curTh.skelPieces[bp.color][bp.type].valid() &&
                            curTh.boredAnis[bp.color][bp.type].valid()) {
                            candidates.push_back(sq);
                        }
                    }
                    if (!candidates.empty()) {
                        uint32_t seed = static_cast<uint32_t>(gApp.timeSec * 997.0f) ^ (static_cast<uint32_t>(gApp.engine.history.size()) * 31u);
                        gApp.boredSq = candidates[seed % candidates.size()];
                        gApp.boredFrame = 0.0f;
                        gApp.boredActive = true;
                    } else {
                        gApp.boredCooldown = 4.5f;
                    }
                }
            }
        }
        if (gApp.capFx.active) {
            gApp.capFx.elapsed += dt;
            if (gApp.capFx.elapsed >= gApp.capFx.duration) {
                gApp.capFx.active = false;
            }
        }
        if (gApp.aiThinking && !gApp.anim.active && gApp.activeDialog == DLG_NONE) {
            gApp.aiDelayTimer -= dt;
            if (gApp.aiDelayTimer <= 0.0f) {
                chess::Move m{};
                if (gApp.engine.findBestMove(gApp.aiDifficulty, m)) {
                    executeMoveWithFX(m);
                } else {
                    gApp.aiThinking = false;
                }
            }
        }

        updateFollowCamera(dt);
        renderFrame();
    }
    return 0;
}
