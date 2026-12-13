// Previa do atlas da roda (src/cocvr/wheelart.h): grava um BMP com os itens nas posicoes da roda.
#include <cmath>
#include <cstdio>
#include "../../src/cocvr/wheelart.h"
int main(int argc, char** argv) {
    std::vector<unsigned char> a; if (argc < 2 || !wheelart::Render(a)) return 1;
    const int CW = wheelart::kCellW, CH = wheelart::kCellH; const float ppm = CW / 0.092f, radius = 0.18f;   // como em wheel.cpp
    const int R = (int)(radius * ppm), W = 2 * R + CW + 16, H = 2 * R + CH + 16, row = (W * 3 + 3) & ~3;
    std::vector<unsigned char> img((size_t)row * H, 70);
    for (int i = 0; i < wheelmath::kItems; ++i) {
        const float ang = 6.2831853f * i / wheelmath::kItems;
        const int x0 = W / 2 + (int)(std::sin(ang) * R) - CW / 2, y0 = H / 2 - (int)(std::cos(ang) * R) - CH / 2;
        for (int y = 0; y < CH; ++y) for (int x = 0; x < CW; ++x) {
            unsigned char* d = &img[(size_t)(H - 1 - (y0 + y)) * row + (x0 + x) * 3];
            const int al = a[(size_t)(i * CH + y) * CW + x];
            for (int c = 0; c < 3; ++c) d[c] = (unsigned char)(25 + (220 - 25) * al / 255);
        }
    }
    FILE* f = fopen(argv[1], "wb"); if (!f) return 1;
    BITMAPFILEHEADER fh{}; BITMAPINFOHEADER ih{}; fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + (DWORD)img.size();
    ih.biSize = sizeof ih; ih.biWidth = W; ih.biHeight = H; ih.biPlanes = 1; ih.biBitCount = 24;
    fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f); fwrite(img.data(), 1, img.size(), f); fclose(f);
    return 0;
}
