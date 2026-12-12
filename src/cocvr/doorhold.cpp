// doorhold.cpp - fase 7e: a porta de girar segue a mao (decisoes: docs/04, rodada 5; enderecos: docs/01, "Interacao e portas").
// O "usar" do jogo abre ou fecha a porta como sempre (som, script, ruido, estado 2 ou 3) e a cada quadro o Update dela chama o passo da
// animacao (0x50d510), que interpola pelo tempo e aplica a rotacao com teste de colisao (0x50d420). Com a mao na porta, as duas pontas
// da interpolacao viram o angulo pedido pela mao e o passo responde "nao terminou". Ao soltar, o jogo termina a partir de onde ela esta.
#include <windows.h>
#include <MinHook.h>
#include "doorhold.h"
#include "gamenodes.h"
#include "vr.h"

void Log(const char* fmt, ...);

namespace doorhold {
namespace {
using namespace gn;
bool g_on = false; float g_haptic = 0.6f;
const float kLetGo = 25;                           // u: a mao se afastou do ponto segurado (decisao: 25 cm)
const float kMaxStep = 0.07f;                      // fracao do giro por quadro (~6 graus): nao pular por cima de quem esta no caminho
const DWORD kStaleMs = 250, kTapMs = 350, kRetryMs = 300;

struct Hold {
    const BYTE* door; int hand; DWORD t0, seen;    // seen = ultimo passo da porta
    float cl[4], op[4], total;                     // fechada, aberta, giro fechada -> aberta no mundo (rad, com sinal)
    float start, cur;                              // 0 = fechada, 1 = aberta
    float grab[3], root[3], prevAng, acc;          // mao ao agarrar; angulo da mao em torno do eixo, acumulado
    bool blocked; float dir; DWORD blockT; int tries;   // bloqueada ao andar no sentido dir; novas tentativas espacadas
    int walk; bool locked;                         // puxao e trava do jogador como o jogo os deixou (para o toque)
    const char* drop;                              // drop = motivo para soltar (0 = segurando)
} g_h{};
float g_hand[2][3]; DWORD g_handT = 0, g_frameT = 0;

typedef char(__fastcall* Step_t)(void*, void*, int); Step_t o_Step = nullptr;
void SetRot(const BYTE* node, const float* q) {    // como o ensaio do proprio jogo (0x50d690)
    ((void(__fastcall*)(const void*, void*, const float*))0x564170)(node, nullptr, q);
    ((void(__fastcall*)(const void*, void*, int))0x564c80)(node, nullptr, 0);
}
void Slerp(const float* a, const float* b, float t, float* o) {   // mesmo caminho do jogo (0x5365c0)
    float d = 0; for (int i = 0; i < 4; ++i) d += a[i] * b[i];
    const float th = std::acos(d > 1 ? 1.0f : d), s = std::sin(th); float n = 0;
    const float ka = s < 1e-3f ? 1 - t : std::sin((1 - t) * th) / s, kb = s < 1e-3f ? t : std::sin(t * th) / s;
    for (int i = 0; i < 4; ++i) { o[i] = ka * a[i] + kb * b[i]; n += o[i] * o[i]; }
    n = 0.9999998f / std::sqrt(n); for (int i = 0; i < 4; ++i) o[i] *= n;       // um pouco abaixo de 1: o acos do jogo nao limita o argumento
}
// Porta movida "pelo jogador" (+0x149=1): o jogo o puxa para um ponto fixo (0x4fead0), trava o analogico e desliga o corpo da porta
// (0x4fec30; 0x4febd0 no abrir), marcando +0x157=0. Serve para 1 s de animacao, nao para uma porta segurada: com 0, como nas portas de NPC, nada disso ocorre.
void FreePlayer(BYTE* p) {
    p[0x149] = 0;
    if (!p[0x157] || p[0x156]) ((void(__fastcall*)(void*, void*))0x4fec70)(p, nullptr);     // o desfazer do proprio jogo
}
void PullPlayer(BYTE* p, int walk, bool locked) {  // toque: devolve a animacao normal. 0x4fead0 ja deixou +0x150=2 (nao puxar)
    p[0x149] = 1; *(int*)(p + 0x150) = walk;
    if (locked) ((void(__fastcall*)(void*, void*, float))0x4febd0)(p, nullptr, 0.75f * *(float*)(*(BYTE**)(p + 0x164) + 8));   // como 0x50d0d0
}
float Wrap(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
float Clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
float Ang(const float* p, const float* root) { return std::atan2(p[1] - root[1], p[0] - root[0]); }
float Radius(const float* p, const float* root) { return std::hypot(p[0] - root[0], p[1] - root[1]); }

// Giro total no mundo: poe a porta fechada e a meio caminho, ve para onde o marcador foi e devolve a rotacao.
bool MeasureSwing(const BYTE* root, const BYTE* mark, Hold& h) {
    float q[4], half[4], a[3], b[3]; if (!Rd(root + 0x0a, q, 16)) return false;
    Slerp(h.cl, h.op, 0.5f, half);
    SetRot(root, h.cl); const bool r1 = Rd(mark + 0x5a, a, 12); SetRot(root, half); const bool r2 = Rd(mark + 0x5a, b, 12); SetRot(root, q);
    if (!r1 || !r2 || Radius(a, h.root) < 10) return false;
    h.total = 2 * Wrap(Ang(b, h.root) - Ang(a, h.root));
    return std::fabs(h.total) > 0.1f && std::fabs(a[2] - b[2]) < 5;             // gira de verdade, e em torno da vertical
}
bool Start(const BYTE* p, int hand, const float* pos) {
    Door d; if (!ReadDoor(p, d) || d.kind != Swing || !d.hasRoot || !d.hasQ || (d.state != 2 && d.state != 3)) return false;
    const BYTE *root = R<const BYTE*>(p, 0x84), *mark = R<const BYTE*>(p, d.hasMark[0] ? 0x8c : 0x90); if (!d.hasMark[0] && !d.hasMark[1]) return false;
    Hold h{}; h.door = p; h.hand = hand; memcpy(h.root, d.root, 12); memcpy(h.grab, pos, 12);
    if (!Rd(p + 0x198, h.cl, 16) || !Rd(p + 0x188, h.op, 16)) return false;
    float dot = 0; for (int i = 0; i < 4; ++i) dot += h.cl[i] * h.op[i];
    if (!(dot > 0) || d.total < 5 || Radius(pos, h.root) < 15) return false;
    if (!MeasureSwing(root, mark, h)) { Log("Porta: %p nao da para segurar (giro medido %.1f graus)", p, h.total * 57.2958f); return false; }
    h.start = h.cur = Clamp(d.ang / d.total, 0, 1); h.prevAng = Ang(pos, h.root); h.t0 = h.seen = GetTickCount();
    memcpy(g_hand[hand], pos, 12); g_handT = h.t0; h.walk = R<int>(p, 0x150); h.locked = !R<BYTE>(p, 0x157); g_h = h; FreePlayer((BYTE*)p);
    static int l = 0; if (l++ < 100) Log("Porta: %p segurada pela mao %s em %.0f%%, estado=%d, giro %.1f graus", p, hand ? "direita" : "esquerda", h.cur * 100, d.state, h.total * 57.2958f);
    return true;
}

// Angulo pedido pela mao; marca a soltura se ela se afastou do ponto segurado.
float Wanted(Hold& h) {
    const float* p = g_hand[h.hand];
    if (Radius(p, h.root) > 15) { const float a = Ang(p, h.root); h.acc += Wrap(a - h.prevAng); h.prevAng = a; }
    const float tgt = Clamp(h.start + h.acc / h.total, 0, 1);
    float t = h.cur + Clamp(tgt - h.cur, -kMaxStep, kMaxStep);
    // cada bloqueio dispara avisos do jogo (0x4fdec0, 0x6189b0): nao repetir a cada quadro enquanto a mao empurra
    if (h.blocked && (t - h.cur) * h.dir > 0 && GetTickCount() - h.blockT < kRetryMs) t = h.cur;
    const float th = ((h.blocked ? h.cur : t) - h.start) * h.total, c = std::cos(th), s = std::sin(th), x = h.grab[0] - h.root[0], y = h.grab[1] - h.root[1];
    const float at[3] = {h.root[0] + x * c - y * s, h.root[1] + x * s + y * c, h.grab[2]};
    const float lag = h.blocked ? 0 : std::fabs((tgt - t) * h.total) * Radius(p, h.root);      // folga: porta ainda alcancando a mao
    if (Dist(p, at) > kLetGo + lag) {
        h.drop = "mao longe";
        static int l = 0; if (l++ < 100) Log("Porta: mao a %.0f do ponto segurado: raio %+.0f, altura %+.0f, ao longo do giro %+.0f", Dist(p, at), Radius(p, h.root) - Radius(h.grab, h.root), p[2] - h.grab[2], Wrap(Ang(p, h.root) - Ang(at, h.root)) * Radius(p, h.root));
    }
    return t;
}
void Ends(BYTE* p, const float* from, const float* to) { memcpy(p + 0x1a8, from, 16); memcpy(p + 0x1b8, to, 16); }

// Solta: termina para o lado mais proximo. Toque rapido sem mexer = abre ou fecha inteira, como na 7d.
char Finish(BYTE* p, int opening) {
    const Hold h = g_h; g_h = {}; float q[4]; memcpy(q, *(BYTE**)(p + 0x84) + 0x0a, 16);
    const bool tap = !strcmp(h.drop, "grip solto") && GetTickCount() - h.t0 < kTapMs && std::fabs(h.cur - h.start) < 0.06f;
    const bool open = tap ? opening != 0 : h.cur >= 0.5f; bool turned = false;
    if (tap) PullPlayer(p, h.walk, h.locked);       // animacao normal do jogo, como na 7d
    if (open != (opening != 0)) {                  // volta: o mesmo abrir/fechar que o jogo usaria, como acao do jogador
        ((int(__fastcall*)(void*, void*, int, int))(open ? 0x50c9b0 : 0x50cb50))(p, nullptr, 0, 0);
        turned = *(int*)(p + 0xa4) == (open ? 2 : 3); FreePlayer(p);
    }
    static int l = 0; if (l++ < 100) Log("Porta: %p solta em %.0f%% (%s%s, %d bloqueios) -> %s%s", p, h.cur * 100, h.drop, tap ? ", toque" : "", h.tries, open ? "abre" : "fecha", open != (opening != 0) && !turned ? ", mas o jogo recusou" : "");
    if (turned) return 0;                          // o proximo passo ja vem no outro sentido
    Ends(p, q, opening ? h.op : h.cl); memcpy(p + 0x1c8, p + 0xbc, 4);          // recomeca daqui (+0xbc = instante do ultimo passo)
    return o_Step(p, nullptr, opening);
}
char HeldStep(BYTE* p, int opening) {
    Hold& h = g_h; h.seen = GetTickCount();
    if (h.seen - g_handT > kStaleMs && !h.drop) h.drop = "sem pose da mao";
    const float t = h.drop ? h.cur : Wanted(h); if (h.drop) return Finish(p, opening);
    float q[4]; Slerp(h.cl, h.op, t, q); Ends(p, q, q);
    o_Step(p, nullptr, opening);                   // relogio, rotacao e colisao do jogo
    const int st = *(int*)(p + 0xa4); const bool blocked = st == 9 || st == 10;
    if (blocked) *(int*)(p + 0xa4) = opening ? 2 : 3;                           // o jogo ja desfez o giro; a porta fica parada na mao
    if (blocked) { h.dir = t - h.cur; h.blockT = GetTickCount(); ++h.tries; }
    const bool waiting = !blocked && h.blocked && t == h.cur;                   // ainda encostada, esperando a proxima tentativa
    if (!blocked) h.cur = t;
    if (blocked && !h.blocked) { vr::Haptic(h.hand, g_haptic * 0.6f, 0.06f); static int l = 0; if (l++ < 60) Log("Porta: %p bloqueada em %.0f%%", p, h.cur * 100); }
    h.blocked = blocked || waiting;
    Slerp(h.cl, h.op, h.cur, q); Ends(p, q, opening ? h.op : h.cl);             // save feito agora termina o movimento ao carregar
    return 0;
}
char __fastcall H_Step(void* self, void* edx, int opening) {
    if (self != g_h.door || !g_h.door) return o_Step(self, edx, opening);
    __try { return HeldStep((BYTE*)self, opening & 0xff); }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_h = {}; Log("Porta: excecao ao segurar; solta"); return 0; }
}
const BYTE kStep[] = {0x83, 0xec, 0x18, 0x53, 0x56, 0x8b, 0xf1, 0xe8, 0x84, 0xf6, 0x02, 0x00, 0x6a, 0x08, 0xc6, 0x44};
const BYTE kOpen[] = {0x83, 0xec, 0x28, 0x56, 0x8b, 0xf1, 0xe8, 0x75, 0x13, 0xff, 0xff, 0x8b, 0x44, 0x24, 0x34, 0x8b};
const BYTE kClose[] = {0x56, 0x8b, 0xf1, 0xe8, 0xd8, 0x11, 0xff, 0xff, 0x8b, 0x44, 0x24, 0x0c, 0x8b, 0x4c, 0x24, 0x08};
const BYTE kSet[] = {0x8b, 0x54, 0x24, 0x04, 0x56, 0x8b, 0x32, 0x8d, 0x41, 0x0a, 0x89, 0x30, 0x8b, 0x72, 0x04, 0x89};
const BYTE kFree[] = {0xf3, 0x0f, 0x10, 0x05, 0x8c, 0xcf, 0x62, 0x00, 0x56, 0x8b, 0xf1, 0x6a, 0x02, 0xf3, 0x0f, 0x11};
const BYTE kLock[] = {0x56, 0x8b, 0xf1, 0x80, 0xbe, 0x49, 0x01, 0x00, 0x00, 0x00, 0x74, 0x41, 0x6a, 0x08, 0xe8, 0x5d};
const BYTE kProp[] = {0x83, 0xec, 0x40, 0x53, 0x8b, 0xd9, 0x66, 0x8b, 0x03, 0x66, 0x0f, 0xb6, 0x4c, 0x24, 0x48, 0x25};
}  // namespace

bool Init(const char* ini, bool codeOk) {
    if (!GetPrivateProfileIntA("HandUse", "HoldDoors", 0, ini)) return false;
    g_haptic = GetPrivateProfileIntA("HandUse", "HapticPct", 60, ini) / 100.0f;
    const bool ok = codeOk && !memcmp((void*)0x50d510, kStep, 16) && !memcmp((void*)0x50c9b0, kOpen, 16) && !memcmp((void*)0x50cb50, kClose, 16) &&
                    !memcmp((void*)0x564170, kSet, 16) && !memcmp((void*)0x564c80, kProp, 16) && !memcmp((void*)0x4fec70, kFree, 16) && !memcmp((void*)0x4febd0, kLock, 16);
    MH_STATUS r = ok ? MH_CreateHook((void*)0x50d510, (void*)H_Step, (void**)&o_Step) : MH_ERROR_UNSUPPORTED_FUNCTION;
    if (r == MH_OK) r = MH_EnableHook((void*)0x50d510);
    g_on = r == MH_OK;
    Log("Porta segue a mao: %s (gancho do passo -> %s)", g_on ? "LIGADA" : "desligada", ok ? MH_StatusToString(r) : "prologo NAO confere");
    return g_on;
}
bool Begin(const BYTE* door, int hand, const float pos[3]) {
    if (!g_on || !door || g_h.door) return false;
    __try { return Start(door, hand, pos); } __except (EXCEPTION_EXECUTE_HANDLER) { g_h = {}; Log("Porta: excecao ao agarrar"); return false; }
}
void Update(const float hand[2][3], const bool ok[2], const bool grip[2]) {
    const DWORD now = GetTickCount(), gap = now - g_frameT; g_frameT = now;
    if (!g_h.door) return;
    Hold& h = g_h;
    if (gap > kStaleMs) { h.seen = now; Drop("pausa"); }   // voltou de menu/painel: o passo da porta tambem parou
    if (ok[h.hand]) { memcpy(g_hand, hand, sizeof g_hand); g_handT = now; }
    if (!grip[h.hand]) Drop("grip solto");
    if (now - h.seen > 1000) { Log("Porta: %p parou de responder, esquecida", h.door); g_h = {}; }   // fase trocada ou porta destruida
}
void Drop(const char* why) { if (g_h.door && !g_h.drop) g_h.drop = why; }
bool Holding(int hand) { return g_h.door && g_h.hand == hand; }
const BYTE* HeldDoor() { return g_h.door; }
}  // namespace doorhold
