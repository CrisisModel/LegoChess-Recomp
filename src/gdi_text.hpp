#pragma once

#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>

#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace lc {

struct UiTextItem {
    int x = 0, y = 0, w = 0, h = 0;
    std::wstring text;
    COLORREF color = RGB(255, 245, 200);
    int fontSize = 20;
    bool centered = true;
    bool shadow = true;
    bool fillBg = false;
    COLORREF bgColor = RGB(36, 48, 82);
    bool border = false;
    COLORREF borderColor = RGB(212, 172, 62);
};

// Renders crisp high-DPI GDI text panels (parchment registration book, King's Room tooltips, banners,
// and multi-element transparent dialog overlays) into a dynamic D3D11 RGBA8 texture.
class TextPanel {
public:
    uint32_t width = 0;
    uint32_t height = 0;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;

    bool init(uint32_t w, uint32_t h, ID3D11Device* dev) {
        width = w; height = h;
        D3D11_TEXTURE2D_DESC td{};
        td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DYNAMIC;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        tex.Reset(); srv.Reset();
        if (FAILED(dev->CreateTexture2D(&td, nullptr, &tex))) return false;
        if (FAILED(dev->CreateShaderResourceView(tex.Get(), nullptr, &srv))) return false;
        return true;
    }

    // Draws a styled parchment/royal banner using Windows GDI and uploads to D3D11
    void renderLines(
        ID3D11DeviceContext* ctx,
        const std::vector<std::wstring>& lines,
        COLORREF bgColor,
        COLORREF borderColor,
        COLORREF textColor,
        int fontSizePx,
        bool centered = true,
        bool parchment = false)
    {
        if (!tex || width == 0 || height == 0) return;

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = static_cast<LONG>(width);
        bmi.bmiHeader.biHeight = -static_cast<LONG>(height); // top-down
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        HDC memDC = CreateCompatibleDC(nullptr);
        HBITMAP bmp = CreateDIBSection(memDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bmp || !bits) {
            if (bmp) DeleteObject(bmp);
            DeleteDC(memDC);
            return;
        }
        HGDIOBJ oldBmp = SelectObject(memDC, bmp);

        // Background fill
        RECT full{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
        HBRUSH bgBr = CreateSolidBrush(bgColor);
        FillRect(memDC, &full, bgBr);
        DeleteObject(bgBr);

        // Decorative royal / parchment border
        HPEN pen = CreatePen(PS_SOLID, 6, borderColor);
        HGDIOBJ oldPen = SelectObject(memDC, pen);
        HGDIOBJ oldBr = SelectObject(memDC, GetStockObject(HOLLOW_BRUSH));
        Rectangle(memDC, 4, 4, static_cast<int>(width) - 4, static_cast<int>(height) - 4);
        if (parchment) {
            HPEN innerPen = CreatePen(PS_SOLID, 2, RGB(145, 108, 52));
            SelectObject(memDC, innerPen);
            Rectangle(memDC, 12, 12, static_cast<int>(width) - 12, static_cast<int>(height) - 12);
            SelectObject(memDC, pen);
            DeleteObject(innerPen);
        }
        SelectObject(memDC, oldPen);
        SelectObject(memDC, oldBr);
        DeleteObject(pen);

        // Draw lines of crisp text
        HFONT font = CreateFontW(
            -fontSizePx, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Georgia");
        HGDIOBJ oldFont = SelectObject(memDC, font);
        SetBkMode(memDC, TRANSPARENT);

        int padY = parchment ? 24 : 10;
        int availH = static_cast<int>(height) - padY * 2;
        int lineH = lines.empty() ? availH : std::max(fontSizePx + 6, availH / static_cast<int>(lines.size()));
        UINT fmt = (centered ? DT_CENTER : DT_LEFT) | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;

        for (size_t i = 0; i < lines.size(); ++i) {
            RECT r{22, padY + static_cast<int>(i) * lineH,
                   static_cast<LONG>(width) - 22, padY + static_cast<int>(i + 1) * lineH};
            if (!parchment) {
                RECT sh = r; OffsetRect(&sh, 2, 2);
                SetTextColor(memDC, RGB(15, 10, 5));
                DrawTextW(memDC, lines[i].c_str(), -1, &sh, fmt);
            }
            SetTextColor(memDC, textColor);
            DrawTextW(memDC, lines[i].c_str(), -1, &r, fmt);
        }

        SelectObject(memDC, oldFont);
        DeleteObject(font);
        GdiFlush();

        // Convert BGRA DIB -> RGBA8 with full opacity and upload to D3D11
        D3D11_MAPPED_SUBRESOURCE map{};
        if (SUCCEEDED(ctx->Map(tex.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
            const uint8_t* src = reinterpret_cast<const uint8_t*>(bits);
            for (uint32_t y = 0; y < height; ++y) {
                const uint8_t* sr = src + y * width * 4;
                uint8_t* dr = reinterpret_cast<uint8_t*>(map.pData) + y * map.RowPitch;
                for (uint32_t x = 0; x < width; ++x) {
                    dr[x*4 + 0] = sr[x*4 + 2];
                    dr[x*4 + 1] = sr[x*4 + 1];
                    dr[x*4 + 2] = sr[x*4 + 0];
                    dr[x*4 + 3] = 242;
                }
            }
            ctx->Unmap(tex.Get(), 0);
        }

        SelectObject(memDC, oldBmp);
        DeleteObject(bmp);
        DeleteDC(memDC);
    }

    // Renders structured dialog labels, highlighted rows, and button captions onto a transparent
    // canvas that composites cleanly over LEGO Chess's original 9-slice Menu-*.tga window frames.
    void renderItems(ID3D11DeviceContext* ctx, const std::vector<UiTextItem>& items) {
        if (!tex || width == 0 || height == 0) return;

        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = static_cast<LONG>(width);
        bmi.bmiHeader.biHeight = -static_cast<LONG>(height);
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        HDC memDC = CreateCompatibleDC(nullptr);
        HBITMAP bmp = CreateDIBSection(memDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bmp || !bits) {
            if (bmp) DeleteObject(bmp);
            DeleteDC(memDC);
            return;
        }
        HGDIOBJ oldBmp = SelectObject(memDC, bmp);

        // Sentinel background color (very dark near-black brown) so AA edges blend naturally on wooden/royal frames
        const uint8_t kKeyR = 7, kKeyG = 5, kKeyB = 9;
        RECT full{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
        HBRUSH keyBr = CreateSolidBrush(RGB(kKeyR, kKeyG, kKeyB));
        FillRect(memDC, &full, keyBr);
        DeleteObject(keyBr);

        SetBkMode(memDC, TRANSPARENT);
        for (const auto& it : items) {
            RECT r{it.x, it.y, it.x + it.w, it.y + it.h};
            if (it.fillBg) {
                HBRUSH br = CreateSolidBrush(it.bgColor);
                FillRect(memDC, &r, br);
                DeleteObject(br);
            }
            if (it.border) {
                HPEN pen = CreatePen(PS_SOLID, 2, it.borderColor);
                HGDIOBJ op = SelectObject(memDC, pen);
                HGDIOBJ ob = SelectObject(memDC, GetStockObject(HOLLOW_BRUSH));
                Rectangle(memDC, r.left, r.top, r.right, r.bottom);
                SelectObject(memDC, op);
                SelectObject(memDC, ob);
                DeleteObject(pen);
            }
            if (!it.text.empty()) {
                HFONT font = CreateFontW(
                    -it.fontSize, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                    ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Georgia");
                HGDIOBJ of = SelectObject(memDC, font);
                RECT tr = r;
                if (!it.centered) tr.left += 12;
                UINT fmt = (it.centered ? DT_CENTER : DT_LEFT) | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
                if (it.shadow) {
                    RECT sh = tr; OffsetRect(&sh, 2, 2);
                    SetTextColor(memDC, RGB(12, 8, 4));
                    DrawTextW(memDC, it.text.c_str(), -1, &sh, fmt);
                }
                SetTextColor(memDC, it.color);
                DrawTextW(memDC, it.text.c_str(), -1, &tr, fmt);
                SelectObject(memDC, of);
                DeleteObject(font);
            }
        }
        GdiFlush();

        D3D11_MAPPED_SUBRESOURCE map{};
        if (SUCCEEDED(ctx->Map(tex.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
            const uint8_t* src = reinterpret_cast<const uint8_t*>(bits);
            for (uint32_t y = 0; y < height; ++y) {
                const uint8_t* sr = src + y * width * 4;
                uint8_t* dr = reinterpret_cast<uint8_t*>(map.pData) + y * map.RowPitch;
                for (uint32_t x = 0; x < width; ++x) {
                    uint8_t b = sr[x*4 + 0];
                    uint8_t g = sr[x*4 + 1];
                    uint8_t r = sr[x*4 + 2];
                    dr[x*4 + 0] = r;
                    dr[x*4 + 1] = g;
                    dr[x*4 + 2] = b;
                    bool isKey = (r == kKeyR && g == kKeyG && b == kKeyB);
                    dr[x*4 + 3] = isKey ? 0 : 244;
                }
            }
            ctx->Unmap(tex.Get(), 0);
        }

        SelectObject(memDC, oldBmp);
        DeleteObject(bmp);
        DeleteDC(memDC);
    }
};

} // namespace lc
