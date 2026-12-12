// Teste offline da fase 7d: escolha do alvo pela mao, troca do alvo dentro do "usar", recusas e vibracao. Nao prova os offsets no jogo real.
#include "handuse.cpp"
#include <cstdarg>
#include <cstdio>
#include <initializer_list>
void Log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
static vr::Pad g_pad; static int g_buzz[2], g_pulses; static bool g_menu;
namespace vr { bool GetPad(Pad* o) { *o = g_pad; return true; } void Haptic(int h, float, float) { ++g_buzz[h]; } }
namespace input { bool MenuActive() { return g_menu; } void PulseUse() { ++g_pulses; } }
namespace doorprobe { bool Enabled() { return false; } void OnPick(void*, void*, int) {} void OnActBegin() {} void OnActEnd() {} }
static int g_begin; static const BYTE* g_held;
namespace doorhold { bool Init(const char*, bool) { return true; } bool Begin(const BYTE*, int, const float*) { ++g_begin; return true; } void Update(const float (*)[3], const bool*, const bool*) {} void Drop(const char*) {} bool Holding(int) { return false; } const BYTE* HeldDoor() { return g_held; } }
using namespace handuse;
static BYTE g_area[0x500000];
template <class T> void W(BYTE* p, int o, T v) { memcpy(p + o, &v, sizeof v); }
static float* __fastcall Pos(BYTE* n, void*) { if (*(DWORD*)n == 0x695bf0) memcpy(n + 0x88, *(BYTE**)(n + 0xd0) + 0x5a, 12); return (float*)(n + 0x88); }
static void __fastcall Band(BYTE* n, void*, float d, int on) { *(int*)(n + 0x3c) = on && d < *(float*)(n + 0x30) ? 1 : on && d < *(float*)(n + 0x34) ? 2 : 0; }
static char __fastcall Ready(BYTE* n, void*) { return n[4] && *(float*)(n + 0xcc) <= 0; }
static BYTE g_lists[0x108]; static int g_n = 0;
static BYTE *g_gaze, *g_used; static float g_player[3];
static void* __fastcall Pick(void*, void*, const float*, int, int, int, int) { return g_gaze; }
static void __fastcall Act(void* s, void* e, const float* p, int sec) { g_used = (BYTE*)H_Pick(s, e, p, sec, 0, 0, 0); }
static void Node_(BYTE* n, DWORD vt, float x, float y, float z, const void* owner, float mid) {
    W(n, 0, vt); n[4] = 1; W(n, 0x30, 90.f); W(n, 0x34, mid); W(n, 0x38, 170.f); float p[3] = {x, y, z}; memcpy(n + 0x88, p, 12); W(n, 0xcc, -1.f); W(n, 0x10, owner);
    ((BYTE**)g_lists)[g_n++] = n; W(g_lists, 0x100, g_n);
}
static int g_bad = 0; static void Check(const char* w, bool ok) { printf("%s %s\n", ok ? "ok   " : "FALHA", w); g_bad += !ok; }
static BYTE g_mem[0x4000];
static float g_h[2][3]; static bool g_ok[2] = {true, true};
static handuse::Body g_body = {{1000, 5000, 160}, {0, 1, 0}, {1, 0, 0}};      // frente = +y
static void Step(int gun = -1, bool busy = false) { handuse::OnFrame(g_h, g_ok, gun, busy, g_body); }
static BYTE* Use() { g_used = nullptr; H_Act(kManager, nullptr, g_player, 0); return g_used; }
static void Squeeze(int h, int gun = -1, bool busy = false) { Step(gun, busy); ++g_pad.presses[h ? vr::BtnRGrip : vr::BtnLGrip]; Step(gun, busy); }
static void Hand(int h, float x, float y, float z) { g_h[h][0] = x; g_h[h][1] = y; g_h[h][2] = z; }
int main() {
    if ((DWORD)g_area > 0x530000 || (DWORD)g_area + sizeof g_area < 0x7b0000) { printf("area em %p nao cobre os enderecos\n", g_area); return 2; }
    DWORD old; VirtualProtect((void*)0x53c000, 0x1000, PAGE_EXECUTE_READWRITE, &old); BYTE* j = (BYTE*)0x53c450; j[0] = 0xe9; *(int*)(j + 1) = (int)((BYTE*)Ready - (j + 5));
    for (DWORD vt : {0x695bf0u, 0x69546cu}) { ((void**)vt)[1] = (void*)Band; ((void**)vt)[4] = (void*)Pos; }
    *(BYTE**)0x7ab2f4 = g_lists; *(int*)0x7ab2f8 = 1;
    // porta de girar no plano y=0, em endereco impar de 4; marcadores a 31,5 u de cada lado
    BYTE *door = g_mem + 0x102, *mA = g_mem + 0x400, *mB = g_mem + 0x500, *nA = g_mem + 0x600, *nB = g_mem + 0x800, *lock = g_mem + 0xa00, *item = g_mem + 0xb00, *exam = g_mem + 0xd00, *obj = g_mem + 0xf00, *ex = g_mem + 0xf80;
    float a[3] = {1000, 31.5f, 100}, b[3] = {1000, -31.5f, 100}; memcpy(mA + 0x5a, a, 12); memcpy(mB + 0x5a, b, 12);
    W(door, 0, 0x6908b0); W(door, 0x24, lock); W(door, 0x8c, mA); W(door, 0x90, mB); W(door, 0xac, nA); W(door, 0xb0, nB);
    Node_(nA, 0x695bf0, 0, 0, 0, door, 250); Node_(nB, 0x695bf0, 0, 0, 0, door, 250); W(nA, 0xd0, mA); W(nB, 0xd0, mB);
    W(obj, 0, 0x690000); W(ex, 0, 0x6907d8);
    Node_(item, 0x69546c, 1300, 0, 80, obj, 120); Node_(exam, 0x69546c, 1600, 0, 100, ex, 200);
    g_on = true; o_Pick = Pick; o_Act = Act; g_gaze = exam; g_player[0] = 1000; g_player[1] = -80; g_player[2] = 150;
    Hand(0, 5000, 0, 0); Hand(1, 5000, 0, 0);

    g_walk = true;
    Check("sem grip: o A usa o alvo do olhar", Use() == exam);
    Squeeze(0); Check("grip longe de tudo nao dispara", g_pulses == 0 && Use() == exam);
    Hand(0, 1005, -5, 105); Step(); Check("vibra ao entrar no alcance", g_buzz[0] == 1); Step(); Check("vibra uma vez so", g_buzz[0] == 1);
    Squeeze(0); Check("grip na macaneta pede o usar", g_pulses == 1); Check("usa a porta, lado do jogador", Use() == nB); Check("pedido gasto", Use() == exam);
    g_player[1] = 80; Squeeze(0); Check("do outro lado, o outro ponto", Use() == nA);
    nA[4] = 0; Squeeze(0); Check("ponto desligado: usa o outro lado", Use() == nB); nA[4] = 1;
    g_player[1] = 900; Squeeze(0); Check("jogador longe demais: recusado, sem cair no olhar", Use() == nullptr); g_player[1] = -80;
    W(nA, 0xcc, 99.f); W(nB, 0xcc, 99.f); Squeeze(0); Check("no intervalo do jogo: recusado", Use() == nullptr); W(nA, 0xcc, -1.f); W(nB, 0xcc, -1.f);
    int bz = g_buzz[0]; lock[8] = 1; Squeeze(0); Check("trancada: usar normal", Use() == nB); Check("trancada: vibra", g_buzz[0] == bz + 1); bz = g_buzz[0]; g_player[1] = 900; Squeeze(0); Use(); Check("trancada mas recusada: nao vibra", g_buzz[0] == bz); g_player[1] = -80; lock[8] = 0;
    int p = g_pulses; Squeeze(0, 0); Check("mao da arma nao interage", g_pulses == p); Squeeze(0, 1); Check("mao livre interage com arma na outra", g_pulses == p + 1); Use();
    p = g_pulses; g_menu = true; Squeeze(0); g_menu = false; Check("menu nao dispara", g_pulses == p); Squeeze(0, -1, true); Check("ajuste da arma nao dispara", g_pulses == p);
    Step(); Sleep(300); ++g_pad.presses[vr::BtnLGrip]; Step(); Check("grip dado no painel nao dispara", g_pulses == p);
    Squeeze(0); Release(); Check("painel cancela o pedido", Use() == exam);
    Squeeze(0); Sleep(550); Check("pedido velho nao age", Use() == exam);
    Hand(1, 1305, 5, 85); g_player[0] = 1300; Squeeze(1); Check("item com a outra mao", Use() == item);
    Squeeze(1); W(g_lists, 0x100, 2); Check("no removido depois do grip: recusado", Use() == nullptr); W(g_lists, 0x100, 4);
    p = g_pulses; Hand(1, 1600, 0, 100); g_player[0] = 1600; Squeeze(1); Check("ponto de examinar fica no A", g_pulses == p);
    g_examine = true; Squeeze(1); Check("ExamineNodes=1 libera", g_pulses == p + 1 && Use() == exam);
    p = g_pulses; Hand(1, 5000, 0, 0); Step(); Hand(1, 1600, 0, 128); Squeeze(1); Check("examinar a 28: alcanca", g_pulses == p + 1 && Use() == exam);
    Hand(1, 5000, 0, 0); Step(); p = g_pulses; Hand(1, 1600, 0, 135); Squeeze(1); Check("examinar a 35: nao", g_pulses == p);
    { float q[3] = {1300, 0, 88}; memcpy(exam + 0x88, q, 12); g_player[0] = 1300; Hand(1, 1300, 0, 90); Squeeze(1); Check("item e examinar juntos: o item", Use() == item); q[0] = 1600; q[2] = 100; memcpy(exam + 0x88, q, 12); }
    g_examine = false; Hand(0, 1005, -5, 105); Hand(1, 5000, 0, 0); g_player[0] = 1000; g_player[1] = -80; g_begin = 0;
    Squeeze(0); Use(); Check("toque ja solto: nao segura a porta", g_begin == 0);
    g_pad.focused = g_pad.btn[vr::BtnLGrip] = true; Squeeze(0); Use(); Check("grip mantido: segura a porta", g_begin == 1);
    p = g_pulses; g_held = door; Squeeze(0); Check("porta ja segurada pela outra mao: grip nao dispara", g_pulses == p);
    // andar contra a porta: painel em y=0, da raiz x=1137 ate x~990
    BYTE* root = g_mem + 0x1200; float rp[3] = {1137, 0, 97}; memcpy(root + 0x5a, rp, 12); W(door, 0x84, root); W(door, 0xa4, 0);
    g_held = nullptr; g_begin = 0; g_pad.btn[vr::BtnLGrip] = false; Hand(0, 5000, 0, 0);
    auto walk = [&](float x, float y, float lx, float ly, float z = 160) {        // solta o analogico, depois anda ~200 ms; devolve quantos pedidos saiu
        g_pad.lx = g_pad.ly = 0; Step(); g_body.pos[0] = x; g_body.pos[1] = y; g_body.pos[2] = z; g_player[0] = x; g_player[1] = y; g_pad.lx = lx; g_pad.ly = ly;
        const int q = g_pulses; for (int i = 0; i < 10; ++i) { Step(); Sleep(20); } return g_pulses - q; };
    Check("andar contra a porta: um pedido", walk(1060, -50, 0, 1) == 1); bz = g_buzz[0] + g_buzz[1]; g_pad.btn[vr::BtnLGrip] = true; Step(); Check("abre pelo lado do jogador, sem segurar nem vibrar", Use() == nB && !g_begin && g_buzz[0] + g_buzz[1] == bz); g_pad.btn[vr::BtnLGrip] = false;
    g_body.fwd[1] = -1; g_body.right[0] = -1; Check("do outro lado, de frente", walk(1060, 50, 0, 1) == 1); Check("usa o outro ponto", Use() == nA); Check("virado para longe: nada", walk(1060, -50, 0, 1) == 0); Check("de costas contra a porta: abre", walk(1060, -50, 0, -1) == 1); g_pend.on = false;
    g_body.fwd[1] = 1; g_body.right[0] = 1;
    Check("parado: nada", walk(1060, -50, 0, 0) == 0); Check("devagar: nada", walk(1060, -50, 0, 0.5f) == 0); Check("passando ao lado: nada", walk(1060, -50, 1, 0.3f) == 0);
    Check("longe: nada", walk(1060, -80, 0, 1) == 0); Check("na parede ao lado: nada", walk(1200, -50, 0, 1) == 0); Check("outro andar: nada", walk(1060, -50, 0, 1, 460) == 0);
    lock[8] = 1; Check("trancada: nada", walk(1060, -50, 0, 1) == 0); lock[8] = 0;
    W(door, 0xa4, 1); Check("aberta: nao fecha", walk(1060, -50, 0, 1) == 0); W(door, 0xa4, 2); Check("em movimento: nada", walk(1060, -50, 0, 1) == 0); W(door, 0xa4, 0);
    W(door, 0, 0x691048); Check("porta falsa: nada", walk(1060, -50, 0, 1) == 0); W(door, 0, 0x6908b0);
    g_menu = true; Check("menu: nada", walk(1060, -50, 0, 1) == 0); g_menu = false; g_walk = false; Check("WalkDoors=0: nada", walk(1060, -50, 0, 1) == 0); g_walk = true;
    walk(1060, -50, 0, 1); Use(); p = g_pulses; for (int i = 0; i < 150; ++i) { if (i == 60) g_pad.lx = 1; if (i == 70) g_pad.lx = 0; Step(); Sleep(20); } Check("insistindo 3 s numa porta que nao abre: nao repete", g_pulses == p);
    Check("solta e empurra de novo: mais um pedido", walk(1060, -50, 0, 1) == 1);
    printf("%s\n", g_bad ? "FALHOU" : "TUDO CERTO"); return g_bad != 0;
}
