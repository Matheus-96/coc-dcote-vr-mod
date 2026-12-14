// subsart.h - fase 11: imagem da legenda (GDI) em RGBA pre-multiplicado, caixa escura centrada na tela transparente.
#pragma once
#include <windows.h>
#include <vector>

namespace subsart {
constexpr int kW = 1024, kH = 512;
constexpr int kPad = 24, kBoxAlpha = 170;          // margem da caixa (px) e opacidade do fundo (0..255)

// alpha 0..1 = fade geral. false = falha do GDI.
inline bool Render(const char* who, const char* text, float alpha, std::vector<unsigned char>& out) {
    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = kW; bi.bmiHeader.biHeight = -kH; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr; const HDC dc = CreateCompatibleDC(nullptr);
    const HBITMAP bm = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (!bm) { if (dc) DeleteDC(dc); return false; }
    const HGDIOBJ oldBm = SelectObject(dc, bm);
    SetBkMode(dc, TRANSPARENT);
    const int wrap = kW - 4 * kPad;
    HFONT font = nullptr; HGDIOBJ oldFont = nullptr; RECT rn{}, rt{};
    for (int px = 44; ; px -= 4) {                     // fala longa: diminui ate caber
        font = CreateFontW(-px, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
        oldFont = SelectObject(dc, font);
        rn = {0, 0, wrap, 0}; rt = {0, 0, wrap, 0};
        if (who && *who) DrawTextA(dc, who, -1, &rn, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
        DrawTextA(dc, text, -1, &rt, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        if (rn.bottom + rt.bottom + 2 * kPad <= kH || px <= 24) break;
        SelectObject(dc, oldFont); DeleteObject(font);
    }
    int w = (rt.right > rn.right ? rt.right : rn.right) + 2 * kPad; if (w > kW) w = kW;
    int h = rn.bottom + rt.bottom + 2 * kPad; if (h > kH) h = kH;
    const int bx = (kW - w) / 2, by = (kH - h) / 2;
    // cobertura do texto: nome no canal vermelho, fala no verde (fundo preto)
    SetTextColor(dc, RGB(255, 0, 0));
    if (rn.bottom) { RECT r = {bx + kPad, by + kPad, bx + w - kPad, by + kPad + rn.bottom}; DrawTextA(dc, who, -1, &r, DT_CENTER | DT_SINGLELINE | DT_NOPREFIX); }
    SetTextColor(dc, RGB(0, 255, 0));
    { RECT r = {bx + kPad, by + kPad + rn.bottom, bx + w - kPad, by + h - kPad}; DrawTextA(dc, text, -1, &r, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX); }
    GdiFlush();
    out.assign((size_t)kW * kH * 4, 0);
    const float a = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
    for (int y = by; y < by + h; ++y)
        for (int x = bx; x < bx + w; ++x) {
            const unsigned char* s = (const unsigned char*)bits + ((size_t)y * kW + x) * 4;   // BGRA
            const int n = s[2], t = s[1];              // nome (amarelado), fala (branco)
            const int cov = n + t > 255 ? 255 : n + t, al = kBoxAlpha + (255 - kBoxAlpha) * cov / 255;
            unsigned char* o = out.data() + ((size_t)y * kW + x) * 4;
            const int rgb[3] = {(n * 232 + t * 255) / 255, (n * 190 + t * 255) / 255, (n * 110 + t * 255) / 255};
            for (int c = 0; c < 3; ++c) o[c] = (unsigned char)((rgb[c] > 255 ? 255 : rgb[c]) * a + 0.5f);
            o[3] = (unsigned char)(al * a + 0.5f);
        }
    SelectObject(dc, oldFont); DeleteObject(font); SelectObject(dc, oldBm); DeleteObject(bm); DeleteDC(dc);
    return true;
}
}
