// Teste offline da fase 7e. O passo, o abrir e o fechar falsos seguem o codigo lido em 0x50d510, 0x50d420, 0x50c9b0 e 0x50cb50; nao prova o jogo real.
#include "doorhold.cpp"
#include <cstdarg>
#include <cstdio>
void Log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
static int g_buzz; namespace vr { void Haptic(int, float, float) { ++g_buzz; } }
using namespace doorhold;
static BYTE g_area[0x500000], g_mem[0x2000];
static BYTE *door = g_mem + 0x102, *root = g_mem + 0x500, *mA = g_mem + 0x600, *secs = g_mem + 0x700, *lockd = g_mem + 0x780;
static float g_now = 10, g_wall = 9, g_ori = 1; static int g_opens, g_closes, g_refuse, g_blocks, g_pulled, g_lock;  // g_wall: fracao acima da qual ha alguem no caminho
static float& F(BYTE* p, int o) { return *(float*)(p + o); } static int& I(BYTE* p, int o) { return *(int*)(p + o); }
static float Deg() { return 2 * std::atan2(F(root, 0x12), F(root, 0x16)) * 57.29578f * g_ori; }     // q = (0,0,sen,cos)
static void __fastcall Set(BYTE* n, void*, const float* q) { memcpy(n + 0x0a, q, 16); }
static void __fastcall Prop(BYTE* n, void*, int) { float a = 2 * std::atan2(F(n, 0x12), F(n, 0x16)), m[3] = {500 + 138 * std::cos(a), 820 + 138 * std::sin(a), 115}; memcpy(mA + 0x5a, m, 12); }
static char __fastcall Step(BYTE* d, void*, int opening) {
    F(d, 0xbc) = g_now; float t = (g_now - F(d, 0x1c8)) / F(secs, 8); char done = t >= 1; t = Clamp(t, 0, 1); t = (1 - std::cos(t * 3.1415927f)) / 2;
    float q[4], old[4], dot = 0; for (int i = 0; i < 4; ++i) dot += F(d, 0x1a8 + i * 4) * F(d, 0x1b8 + i * 4);
    const float th = std::acos(dot), s = std::sin(th); for (int i = 0; i < 4; ++i) q[i] = s < 0.001f ? F(d, 0x1a8 + i * 4) : (std::sin((1 - t) * th) * F(d, 0x1a8 + i * 4) + std::sin(t * th) * F(d, 0x1b8 + i * 4)) / s;
    memcpy(old, root + 0x0a, 16); Set(root, nullptr, q); Prop(root, nullptr, 0);
    if (I(d, 0xa8) != (opening ? 10 : 9) && Deg() > g_wall * 90) { Set(root, nullptr, old); Prop(root, nullptr, 0); I(d, 0xa4) = opening ? 9 : 10; ++g_blocks; }
    return done;
}
static void __fastcall Free(BYTE* d, void*) { d[0x156] = 0; d[0x157] = 1; g_lock = 0; F(d, 0xc4) = -1; }
static void __fastcall Lock(BYTE* d, void*, float sec) { if (d[0x149]) { F(d, 0xc4) = g_now + sec; d[0x157] = 0; g_lock = 1; } }   // 0x4febd0: nao marca +0x156
static void Ends_(BYTE* d, int to) { I(d, 0x150) = 1; d[0x149] = 1; Lock(d, nullptr, 0.75f); memcpy(d + 0x1a8, root + 0x0a, 16); memcpy(d + 0x1b8, d + to, 16); F(d, 0x1c8) = F(d, 0xbc) = g_now; }
static char __fastcall Open(BYTE* d, void*, int, int) { d[0x149] = 1; if (g_refuse) return 0; I(d, 0xa8) = I(d, 0xa4); I(d, 0xa4) = 2; ++g_opens; Ends_(d, 0x188); return 1; }
static void __fastcall Close(BYTE* d, void*, int, int) { if (!g_refuse) { I(d, 0xa8) = I(d, 0xa4); I(d, 0xa4) = 3; ++g_closes; } Ends_(d, 0x198); }
static void Jmp(DWORD at, void* to) { DWORD old; VirtualProtect((void*)at, 16, PAGE_EXECUTE_READWRITE, &old); BYTE* j = (BYTE*)at; j[0] = 0xe9; *(int*)(at + 1) = (int)((DWORD)to - (at + 5)); }
static float g_ctl[2][3]; static bool g_grip[2];
static void HandAt(float deg, float r = 138) { float a = deg * g_ori / 57.29578f; g_ctl[0][0] = 500 + r * std::cos(a); g_ctl[0][1] = 820 + r * std::sin(a); g_ctl[0][2] = 115; }
static void Frame_() { g_now += 1 / 60.f; const int st = I(door, 0xa4); if (st == 2 || st == 3) { if (!door[0x149]) I(door, 0x150) = 2; else { if (I(door, 0x150) != 2) ++g_pulled; door[0x156] = 1; door[0x157] = 0; g_lock = 1; } if (H_Step(door, nullptr, st == 2) ) { I(door, 0xa4) = st == 2 ? 1 : 0; door[0x149] = 0; if (door[0x156]) Free(door, nullptr); } } bool ok[2] = {true, true}; doorhold::Update(g_ctl, ok, g_grip); }
static void Frames(int n) { while (n--) Frame_(); }
static void Move(float a, float b, int n) { for (int i = 1; i <= n; ++i) { HandAt(a + (b - a) * i / n); Frame_(); } Frames(3); }
static void Grab(float deg, bool open) { HandAt(deg); bool ok[2] = {true, true}; g_grip[0] = true; doorhold::Update(g_ctl, ok, g_grip); open ? Open(door, nullptr, 0, 0) : Close(door, nullptr, 0, 0); if (!doorhold::Begin(door, 0, g_ctl[0])) puts("  (nao segurou)"); }
static void Let() { g_grip[0] = false; Frame_(); Frame_(); }
static int g_bad = 0; static void Check(const char* w, bool ok) { printf("%s %s  [%.1f graus, estado %d]\n", ok ? "ok   " : "FALHA", w, Deg(), I(door, 0xa4)); g_bad += !ok; }
static bool Near(float a, float b, float e = 1) { return std::fabs(a - b) < e; }
static void Run(float ori) {
    g_ori = ori; g_wall = 9; g_refuse = 0; float cl[4] = {0, 0, 0, 1}, op[4] = {0, 0, ori * std::sin(0.785398f), std::cos(0.785398f)};
    memcpy(door + 0x198, cl, 16); memcpy(door + 0x188, op, 16); Set(root, nullptr, cl); Prop(root, nullptr, 0); I(door, 0xa4) = I(door, 0xa8) = 0; g_opens = g_closes = 0;
    printf("---- giro %s\n", ori > 0 ? "anti-horario" : "horario");
    g_pulled = 0; Grab(2, true); Check("ao segurar, analogico livre", !g_lock); Check("medir o giro devolve a rotacao", Near(Deg(), 0, 0.1f)); Frames(90); Check("mao parada: a porta espera", Near(Deg(), 0) && I(door, 0xa4) == 2);
    Move(2, 32, 30); Check("segue a mao", Near(Deg(), 30)); Move(32, 12, 20); Check("volta com a mao", Near(Deg(), 10));
    Move(12, 72, 40); Let(); Check("solta em 70: continua abrindo, sem saltar", Near(Deg(), 70, 3)); Frames(70); Check("termina aberta", Near(Deg(), 90) && I(door, 0xa4) == 1 && g_opens == 1 && g_closes == 0);
    Grab(90, false); Frames(30); Move(90, 70, 20); Let(); Frames(70); Check("puxa pouco ao fechar: reabre", Near(Deg(), 90) && I(door, 0xa4) == 1 && g_opens == 2);
    Grab(90, false); Move(90, 30, 40); Let(); Frames(70); Check("fecha", Near(Deg(), 0) && I(door, 0xa4) == 0);
    Grab(0, true); Frames(30); Move(0, 20, 20); Let(); Check("espiou 20 graus e soltou: fecha", I(door, 0xa4) == 3); Frames(70); Check("termina fechada", Near(Deg(), 0) && I(door, 0xa4) == 0); Check("segurando ou soltando, o jogo nao puxa o jogador", !g_pulled && !g_lock);
    Grab(0, true); Frames(3); Let(); Frames(70); Check("toque rapido abre inteira", Near(Deg(), 90) && I(door, 0xa4) == 1); Check("toque: animacao normal do jogo", g_pulled > 30 && !g_lock); Close(door, nullptr, 0, 0); Frames(70);
    g_wall = 0.5f; int b = g_buzz; Grab(0, true); Move(0, 50, 40); Check("alguem no caminho: para antes, continua segurada", Deg() > 35 && Deg() <= 45.1f && I(door, 0xa4) == 2 && Holding(0)); Check("vibra uma vez", g_buzz == b + 1); { const int n = g_blocks; Frames(60); Check("empurrando parado: poucas tentativas", g_blocks - n <= 1 && Holding(0)); for (int i = 0; i < 4; ++i) { Sleep(90); Frames(1); } Check("tenta de novo depois de 300 ms, sem vibrar", g_blocks == n + 1 && g_buzz == b + 1); }
    Move(50, 20, 20); Check("volta depois de bloqueada", Near(Deg(), 20)); Move(20, 85, 40); Check("mao longe da porta bloqueada: solta", !Holding(0)); g_wall = 9; Frames(80); g_grip[0] = false; Frame_();
    if (I(door, 0xa4) > 1) { I(door, 0xa4) = 3; Close(door, nullptr, 0, 0); } if (I(door, 0xa4) == 1) Close(door, nullptr, 0, 0); Frames(80);
    Grab(0, true); Move(0, 120, 60); Check("nao passa de aberta", Near(Deg(), 90)); Let(); Frames(70); Close(door, nullptr, 0, 0); Frames(70);
    Grab(0, true); Move(0, 30, 20); HandAt(80); Frame_(); Check("mao rapida: limitada por quadro", Deg() < 38); Frames(20); Check("e alcanca depois", Near(Deg(), 80) && Holding(0)); Let(); Frames(70); Close(door, nullptr, 0, 0); Frames(70);
    Grab(0, true); Move(0, 30, 30); HandAt(30, 190); Frames(2); Check("mao afastada 52 u: solta", !Holding(0)); Frames(70); g_grip[0] = false; Frame_();
    Grab(0, true); Move(0, 30, 30); g_refuse = 1; Let(); Frames(70); Check("jogo recusa voltar (NPC): termina abrindo", Near(Deg(), 90) && I(door, 0xa4) == 1); g_refuse = 0; Close(door, nullptr, 0, 0); Frames(70);
    Grab(0, true); Move(0, 60, 30); Check("save no meio: o destino gravado e a ponta", !memcmp(door + 0x1b8, door + 0x188, 16)); Sleep(300); Frames(2); Check("pausa longa: solta", !Holding(0)); Frames(70); Check("e termina aberta", Near(Deg(), 90));
    Close(door, nullptr, 0, 0); Frames(70); Grab(0, true); bool ok[2] = {true, true}; for (int i = 0; i < 12; ++i) { Sleep(100); doorhold::Update(g_ctl, ok, g_grip); } Check("porta que sumiu e esquecida", !Holding(0)); g_grip[0] = false; Frames(70);
}
int main() {
    if ((DWORD)g_area > 0x500000 || (DWORD)g_area + sizeof g_area < 0x6a0000) { printf("area em %p nao cobre os enderecos\n", g_area); return 2; }
    Jmp(0x50c9b0, (void*)Open); Jmp(0x50cb50, (void*)Close); Jmp(0x564170, (void*)Set); Jmp(0x564c80, (void*)Prop); Jmp(0x4fec70, (void*)Free); Jmp(0x4febd0, (void*)Lock); door[0x157] = 1;
    *(DWORD*)door = 0x6908b0; *(BYTE**)(door + 0x84) = root; *(BYTE**)(door + 0x8c) = mA; *(BYTE**)(door + 0x164) = secs; *(BYTE**)(door + 0x24) = lockd; F(secs, 8) = 1; float rp[3] = {500, 820, 112}; memcpy(root + 0x5a, rp, 12);
    g_on = true; o_Step = (Step_t)Step; Run(1); Run(-1);
    printf("%s\n", g_bad ? "FALHOU" : "TUDO CERTO"); return g_bad != 0;
}
