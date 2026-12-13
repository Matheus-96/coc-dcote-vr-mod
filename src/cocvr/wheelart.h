// wheelart.h - fase 10: atlas da roda (silhueta + nome por item), desenhado com GDI. Previa offline: tools/wheeltest/preview.cpp.
#pragma once
#include <windows.h>
#include <initializer_list>
#include <vector>
#include "wheelmath.h"

namespace wheelart {
const int kCellW = 256, kCellH = 128, kArtH = 84, kSS = 4;   // celula: silhueta (kArtH) em cima, nome embaixo; desenhada em kSS x e reduzida
// Textos no jogo sempre em ingles. A ordem e a posicao na roda, do alto em sentido horario.
const wchar_t* const kName[wheelmath::kItems] = {L"Empty Hands", L"Revolver", L"Pistol", L"Shotgun", L"Carbine",
                                                 L"Flashlight", L"Tommy Gun", L"Lightning Gun", L"Crowbar", L"Knife"};

// Silhuetas em coordenadas 256 x 84 (vista de lado, apontando para a direita). Branco = forma, preto = vazado.
inline void Icon(HDC dc, int item) {
    const HBRUSH white = (HBRUSH)GetStockObject(WHITE_BRUSH), black = (HBRUSH)GetStockObject(BLACK_BRUSH);
    SelectObject(dc, GetStockObject(NULL_PEN));
    auto ink = [&](bool on) { SelectObject(dc, on ? white : black); };
    auto poly = [&](std::initializer_list<POINT> p) {
        POINT v[24]; int n = 0; for (const POINT& q : p) v[n++] = {q.x * kSS, q.y * kSS};
        Polygon(dc, v, n);
    };
    auto box = [&](int l, int t, int r, int b, int round) { RoundRect(dc, l * kSS, t * kSS, r * kSS, b * kSS, round * kSS, round * kSS); };
    auto disc = [&](int cx, int cy, int rx, int ry) { Ellipse(dc, (cx - rx) * kSS, (cy - ry) * kSS, (cx + rx) * kSS, (cy + ry) * kSS); };
    ink(true);
    switch (item) {
    case 0:   // mao aberta
        box(106, 16, 117, 56, 11); box(119, 6, 130, 56, 11); box(132, 9, 143, 56, 11); box(145, 20, 155, 56, 10);
        box(106, 40, 155, 80, 26);
        poly({{112, 72}, {86, 48}, {85, 40}, {93, 37}, {112, 52}});
        break;
    case 1:   // revolver
        poly({{96, 24}, {188, 24}, {188, 36}, {150, 38}, {150, 50}, {112, 52}, {100, 80}, {78, 76}, {92, 42}, {90, 30}});
        box(112, 22, 148, 50, 10); box(148, 36, 182, 43, 2);
        poly({{176, 24}, {184, 17}, {188, 24}}); poly({{96, 26}, {88, 16}, {98, 17}, {106, 25}});
        box(112, 49, 140, 68, 14); ink(false); box(117, 52, 135, 63, 9); ink(true); box(123, 50, 127, 60, 2);
        break;
    case 2:   // pistola
        box(84, 18, 186, 38, 4); poly({{92, 36}, {170, 36}, {170, 44}, {130, 46}, {118, 80}, {88, 78}, {100, 44}});
        box(122, 42, 148, 62, 10); ink(false); box(127, 45, 143, 57, 7); ink(true); box(132, 44, 136, 54, 2);
        poly({{86, 20}, {76, 17}, {80, 26}, {88, 30}});
        ink(false); for (int x = 92; x < 112; x += 7) box(x, 21, x + 3, 34, 0);
        break;
    case 3:   // espingarda de dois canos
        box(108, 28, 250, 35, 2); box(108, 37, 250, 44, 2); box(146, 42, 196, 52, 8);
        poly({{6, 44}, {70, 30}, {100, 26}, {124, 26}, {124, 46}, {98, 46}, {84, 58}, {74, 52}, {12, 72}});
        box(92, 44, 120, 60, 12); ink(false); box(97, 47, 115, 55, 6); ink(true); box(103, 46, 107, 54, 2);
        break;
    case 4:   // carabina de ferrolho
        poly({{4, 46}, {60, 32}, {92, 32}, {192, 30}, {192, 44}, {120, 48}, {96, 50}, {80, 62}, {68, 56}, {10, 70}});
        box(186, 30, 252, 37, 2); poly({{236, 30}, {240, 22}, {244, 30}}); box(92, 26, 134, 34, 4);
        poly({{112, 30}, {118, 30}, {108, 17}, {104, 20}}); disc(105, 17, 6, 6);
        box(98, 46, 126, 62, 12); ink(false); box(103, 49, 121, 57, 6); ink(true); box(109, 48, 113, 56, 2);
        break;
    case 5:   // lanterna
        box(46, 30, 156, 56, 8); poly({{152, 28}, {190, 16}, {190, 70}, {152, 58}}); box(188, 14, 200, 72, 4);
        box(92, 23, 118, 32, 4); poly({{208, 26}, {238, 14}, {241, 21}, {211, 33}}); box(208, 40, 244, 47, 4); poly({{211, 54}, {241, 66}, {238, 73}, {208, 61}});
        ink(false); for (int x = 56; x < 84; x += 8) box(x, 32, x + 3, 54, 0);
        break;
    case 6:   // Thompson
        poly({{8, 34}, {66, 26}, {74, 26}, {74, 44}, {64, 46}, {16, 64}, {8, 62}});
        box(70, 24, 164, 42, 4); box(162, 28, 222, 36, 2); box(220, 26, 240, 38, 3); poly({{230, 27}, {234, 18}, {238, 27}});
        disc(134, 58, 23, 23); ink(false); disc(134, 58, 7, 7); ink(true); disc(134, 58, 3, 3);
        poly({{80, 40}, {98, 40}, {90, 74}, {74, 70}}); box(166, 36, 192, 44, 3); poly({{172, 42}, {188, 42}, {182, 70}, {170, 68}});
        break;
    case 7:   // arma de raios
        disc(82, 40, 38, 24); box(108, 30, 190, 50, 6);
        for (int x = 124; x <= 172; x += 24) disc(x, 40, 7, 22);
        poly({{186, 32}, {228, 16}, {250, 24}, {246, 30}, {228, 24}, {190, 40}});
        poly({{186, 48}, {228, 64}, {250, 56}, {246, 50}, {228, 56}, {190, 40}});
        disc(236, 40, 8, 8); poly({{74, 58}, {98, 60}, {88, 82}, {68, 80}});
        ink(false); disc(72, 36, 9, 9); ink(true); disc(72, 36, 4, 4);
        break;
    case 8: { // pe de cabra
        const LOGBRUSH lb = {BS_SOLID, RGB(255, 255, 255), 0};
        const HPEN pen = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND, 11 * kSS, &lb, 0, nullptr);
        const HGDIOBJ old = SelectObject(dc, pen);
        const POINT p[] = {{30 * kSS, 70 * kSS}, {46 * kSS, 60 * kSS}, {190 * kSS, 30 * kSS}, {206 * kSS, 19 * kSS}, {222 * kSS, 18 * kSS}, {231 * kSS, 28 * kSS}, {231 * kSS, 44 * kSS}};
        Polyline(dc, p, 7);
        SelectObject(dc, old); DeleteObject(pen);
        poly({{36, 62}, {16, 82}, {34, 74}, {44, 68}});
        break; }
    case 9:   // faca
        poly({{112, 30}, {200, 30}, {236, 34}, {214, 48}, {180, 54}, {112, 54}});
        box(100, 18, 112, 68, 6); box(46, 32, 102, 52, 12); disc(46, 42, 9, 12);
        ink(false); box(118, 39, 184, 42, 2); for (int x = 58; x < 98; x += 12) box(x, 32, x + 3, 52, 0);
        break;
    }
}

// Cobertura (alfa) do atlas: kCellW x (kCellH * kItems), uma celula por linha.
inline bool Render(std::vector<unsigned char>& a) {
    const int W = kCellW * kSS, H = kCellH * wheelmath::kItems * kSS;
    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr; const HDC dc = CreateCompatibleDC(nullptr);
    const HBITMAP bm = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (!bm) { if (dc) DeleteDC(dc); return false; }
    const HGDIOBJ oldBm = SelectObject(dc, bm);
    const HFONT font = CreateFontW(-32 * kSS, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    const HGDIOBJ oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
    for (int i = 0; i < wheelmath::kItems; ++i) {
        SetViewportOrgEx(dc, 0, i * kCellH * kSS, nullptr);
        Icon(dc, i);
        RECT r = {0, kArtH * kSS, W, kCellH * kSS};
        DrawTextW(dc, kName[i], -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    GdiFlush();
    a.assign((size_t)kCellW * kCellH * wheelmath::kItems, 0);
    for (int y = 0; y < H / kSS; ++y)
        for (int x = 0; x < kCellW; ++x) {
            unsigned sum = 0;
            for (int j = 0; j < kSS; ++j) for (int i = 0; i < kSS; ++i) sum += ((const DWORD*)bits)[(size_t)(y * kSS + j) * W + x * kSS + i] & 0xff;
            a[(size_t)y * kCellW + x] = (unsigned char)(sum / (kSS * kSS));
        }
    SelectObject(dc, oldFont); DeleteObject(font); SelectObject(dc, oldBm); DeleteObject(bm); DeleteDC(dc);
    return true;
}
}
