// subs.h - legendas (fase 11): texto do jogo para o painel 3D (vr::SetSubtitle), escondendo a original no gameplay.
// [Subtitles] Enable=1 (padrao); Probe=1 = log do que passa pelo jogo.
#pragma once

namespace subs {
// vrOn = ha VR. Instala os hooks se Enable ou Probe e o exe for o esperado. Chamar depois de MH_Initialize.
void Init(const char* iniPath, bool codeOk, bool vrOn);
// Uma vez por Present. panel = frame no painel (menu/cutscene): a legenda original fica visivel.
void OnFrame(bool panel);
}
