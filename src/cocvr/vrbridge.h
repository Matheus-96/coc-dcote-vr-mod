// vrbridge.h - transporte da ponte do CoC Standalone (Q3): TCP com o app Android (fork do Winlator) e faixa de pixels na imagem.
#pragma once
#include <d3d9.h>
#include "q3proto.h"

namespace vrbridge {
// Abre a thread que conecta (e reconecta) em 127.0.0.1:Q3_PORT e pede o estado em laco.
// onState roda nessa thread a cada quadro novo do laco OpenXR do app.
bool Start(void (*onState)(const Q3State&));
bool Connected();
// Dados do quadro que vai ser apresentado (mandar antes de WriteStrip/Present).
void SendFrame(const Q3Frame& f);
void SendHaptic(int hand, float amplitude, float seconds);
// Q6: legenda 3D. img/n = RGBA da imagem nova (n = 0: so a transparencia).
bool SendSub(const Q3Sub& hdr, const void* img, size_t n);
// Grava a faixa (marcador + seq) nos quatro cantos de dst (a da Q3: ultimas Q3_STRIP_ROWS linhas, a partir de x = 0).
bool WriteStrip(IDirect3DDevice9* dev, IDirect3DSurface9* dst, UINT dstW, UINT dstH, uint32_t seq);
}
