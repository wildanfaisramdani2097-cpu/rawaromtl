#include "common.h"
#include <MinHook.h>
#include <mmsystem.h>
#include <fstream>
#include <vector>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <algorithm>
#include <objidl.h>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")

// Alamat GTA SA 1.0 US (diverifikasi versinya di main.cpp). Semua hanya DIBACA.
template<class T> static T& At(uintptr_t a) { return *reinterpret_cast<T*>(a); }
struct Pool { uint8_t* objects; uint8_t* flags; int size; };
constexpr int PED_SIZE = 0x7C4, MAX_FX = 8;

static V3 PedPos(uint8_t* p) {
    uint8_t* m = At<uint8_t*>((uintptr_t)p + 0x14);
    return m ? At<V3>((uintptr_t)m + 0x30) : At<V3>((uintptr_t)p + 0x4);
}
static bool IsDead(uint8_t* p) {
    int state = At<int>((uintptr_t)p + 0x530);
    return At<float>((uintptr_t)p + 0x540) <= 0.f || state == 54 || state == 55;
}
struct Fx { V3 pos; float age; int type; bool live; uint8_t* victim; };
static Fx fxs[MAX_FX];
struct Step { V3 pos; float age; };
static Step steps[24]; static int stepNext;
static struct { uint8_t flag; bool alive; float hit; V3 pos; } seen[512];
static float shotAge = 99;
static uint8_t* lastPlayer;
static std::vector<char> wav;
static float bannerTime, density = 1.f, clockT;

static void Play(int type);
static void UsePose(int slot, uint8_t* victim);
// ===== Kill Streak =====
static int streak, streakLevel, fxStreak[8];       // streakLevel: 2..5 untuk efek berikutnya
static float streakGap, streakShow;
static const char* StreakName(int n) { return n == 2 ? "DOUBLE KILL" : n == 3 ? "TRIPLE KILL" : n == 4 ? "QUADRA KILL" : n == 5 ? "RAMPAGE" : "GODLIKE"; }
static int streakCount;                             // angka yang ditampilkan
static void AddStreak() {}
static void Play(int type) {
    if (!cfg.sound) return;
    PlaySoundA(nullptr, nullptr, 0);   // hentikan dulu sebelum buffer diubah
    std::ifstream f(assetDir + "kill" + std::to_string(type + 1) + ".wav", std::ios::binary);
    wav.assign(std::istreambuf_iterator<char>(f), {});
    if (wav.size() <= 44) return;
    std::vector<char> voice;                         // suara penyiar dicampur dengan suara efek
    if (streakLevel) {
        std::ifstream v(assetDir + "streak" + std::to_string(streakLevel) + ".wav", std::ios::binary);
        voice.assign(std::istreambuf_iterator<char>(v), {});
    }
    for (size_t i = 44; i + 1 < wav.size(); i += 2) {
        int16_t s; memcpy(&s, &wav[i], 2);
        float mixed = s * (voice.size() > 44 ? .55f : 1.f);
        if (i + 1 < voice.size()) { int16_t q; memcpy(&q, &voice[i], 2); mixed += q; }
        mixed *= cfg.volume; mixed = mixed > 32767 ? 32767 : mixed < -32768 ? -32768 : mixed;
        s = (int16_t)mixed; memcpy(&wav[i], &s, 2);
    }
    PlaySoundA(wav.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

static void Spawn(V3 p, int type, uint8_t* victim = nullptr) {   // victim null = preview
    int slot = 0;
    for (int i = 0; i < MAX_FX; ++i) {
        if (!fxs[i].live) { slot = i; break; }
        if (fxs[i].age > fxs[slot].age) slot = i;
    }
    fxs[slot] = {p, 0.f, type, true, victim};
    UsePose(slot, victim);
    fxStreak[slot] = streakLevel;
    Play(type);                    // suara mengikuti efek
    streakLevel = 0;
}

void PreviewEffect(int type) {
    uint8_t* me = At<uint8_t*>(0xB6F5F0);
    if (!me) return;
    uint8_t* m = At<uint8_t*>((uintptr_t)me + 0x14);
    V3 p = PedPos(me);
    if (m) { V3 f = At<V3>((uintptr_t)m + 0x10); p = p + V3{f.x * 5, f.y * 5, 0}; }
    Spawn(p, type);
}

static int PickFx() {
    if (!cfg.randomFav || !cfg.favorites) return cfg.fx;
    int list[FX_COUNT], n = 0;
    for (int i = 0; i < FX_COUNT; ++i) if (cfg.favorites & (1 << i)) list[n++] = i;
    return n ? list[rand() % n] : cfg.fx;
}

void UpdateEffects(float dt) {
    clockT += dt;
    density = dt > 1.f / 45 ? 0.5f : 1.f;   // otomatis kurangi partikel jika FPS turun
    uint8_t* me = At<uint8_t*>(0xB6F5F0);
    Pool* pool = At<Pool*>(0xB74490);
    if (me != lastPlayer || !me || !pool) {  // respawn / reconnect / muat ulang
        lastPlayer = me; memset(seen, 0, sizeof seen);
        for (auto& f : fxs) f.live = false;
        for (auto& s : steps) s.age = 99;
        if (!me || !pool) return;
    }
    // SA-MP sering tidak mengisi "penyerang terakhir", jadi dicatat juga siapa yang kita tembak
    bool firing = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) && !ImGui::GetIO().MouseDrawCursor;
    shotAge = firing ? 0 : shotAge + dt;
    streakGap += dt;
    if (IsDead(me)) streak = 0;                  // mati = streak hangus
    if (streakTest) {                            // tombol tes di menu
        streakLevel = 2;
        streakTest = 0; PreviewEffect(cfg.fx);
    }
    V3 mine_pos = PedPos(me);
    uint8_t* mat = At<uint8_t*>((uintptr_t)me + 0x14);
    V3 fwd = mat ? At<V3>((uintptr_t)mat + 0x10) : V3{0, 1, 0};
    auto aimed = [&](V3 q) {                      // musuh di depan pemain, maks. 60 m
        float x = q.x - mine_pos.x, y = q.y - mine_pos.y, l = sqrtf(x*x + y*y);
        return l < 60 && (l < 2 || (x*fwd.x + y*fwd.y) / l > .9f);
    };
    auto kill = [&](V3 at, bool mine, uint8_t* victim = nullptr) {
        ++deaths; if (mine) ++mineCount;
        if (mine) AddStreak();
        if (cfg.enabled && (mine || !cfg.onlyMine)) { Spawn(at, PickFx(), victim); bannerTime = 2.4f; }
        streakLevel = 0;
    };
    for (int i = 0; i < pool->size && i < 512; ++i) {
        auto& e = seen[i];
        uint8_t flag = pool->flags[i];
        uint8_t* p = pool->objects + i * PED_SIZE;
        bool gone = (flag & 0x80) || p == me || (e.alive && e.flag != flag);
        if (gone) {                               // server FFA kadang langsung menghapus korban
            if (e.alive && e.hit < .8f) kill(e.pos, true, p);
            e.alive = false;
            if ((flag & 0x80) || p == me) continue;
        }
        V3 now = PedPos(p);
        bool dead = IsDead(p);
        if (!e.alive) e.hit = 99;
        float x = now.x - e.pos.x, y = now.y - e.pos.y;
        if (e.alive && e.hit < .8f && !dead && x*x + y*y > 225) {   // langsung respawn di tempat lain
            kill(e.pos, true, p); e.hit = 99;
        }
        e.hit = (shotAge < .25f && aimed(now)) ? 0 : e.hit + dt;
        if (e.alive && dead) kill(now, At<uint8_t*>((uintptr_t)p + 0x764) == me || e.hit < 2.f, p);
        e.flag = flag; e.alive = !dead; e.pos = now;
    }
    V3 pos = PedPos(me);
    static V3 last;
    float dx = pos.x - last.x, dy = pos.y - last.y;
    if (cfg.steps && dx*dx + dy*dy > 0.8f) {
        steps[stepNext++ % 24] = {{pos.x, pos.y, pos.z - 0.95f}, 0.f}; last = pos;
    }
}

// ===== Render 3D asli: RenderWare Immediate Mode (ada kedalaman, tertutup tembok) =====
struct Vtx { V3 p, n; uint32_t c; float u, v; };       // RxObjSpace3DVertex (36 byte)
static_assert(sizeof(Vtx) == 36, "vertex");
struct Batch { std::vector<Vtx> v; std::vector<uint16_t> i; };
static Batch solid, fade, glow;

static V3 operator-(V3 a, V3 b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
static V3 operator*(V3 a, float s) { return {a.x*s, a.y*s, a.z*s}; }
static V3 Cross(V3 a, V3 b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
static V3 Norm(V3 a) { float l = sqrtf(a.x*a.x+a.y*a.y+a.z*a.z); return l > 1e-5f ? a * (1/l) : V3{0,0,1}; }

static uint32_t Rgb(float r, float g, float b, float a) {
    a = a < 0 ? 0 : a > 1 ? 1 : a;
    return ((uint32_t)(a*255) << 24) | ((uint32_t)(r*255) << 16) | ((uint32_t)(g*255) << 8) | (uint32_t)(b*255);
}
static uint32_t Col(float a, float hue = 0) {
    float r = cfg.color[0], g = cfg.color[1], b = cfg.color[2];
    if (cfg.rainbow) ImGui::ColorConvertHSVtoRGB(fmodf(clockT*.25f + hue, 1.f), .8f, 1.f, r, g, b);
    return Rgb(r, g, b, a);
}
static void Rs(int state, int value) {
    using Fn = int(__cdecl*)(int, void*);
    uintptr_t engine = At<uintptr_t>(0xC97B24);
    At<Fn>(engine + 0x20)(state, (void*)(intptr_t)value);
}
static void Flush(Batch& b) {
    using Transform = void*(__cdecl*)(Vtx*, unsigned, void*, unsigned);
    using Render = int(__cdecl*)(int, uint16_t*, int);
    using End = int(__cdecl*)();
    if (b.v.empty()) return;
    bool opaque = &b == &solid;
    Rs(1, 0); Rs(6, 1); Rs(8, opaque ? 1 : 0); Rs(12, 1); Rs(7, 2); Rs(10, 5); Rs(11, &b == &glow ? 2 : 6); Rs(20, 1);
    if (((Transform)0x7EF450)(b.v.data(), (unsigned)b.v.size(), nullptr, 0)) {
        ((Render)0x7EF550)(3, b.i.data(), (int)b.i.size());
        ((End)0x7EF520)();
    }
    Rs(8, 1); Rs(11, 6); Rs(20, 2);
    b.v.clear(); b.i.clear();
}
static V3 lampPos{0, 0, -1000};              // sumber cahaya efek yang sedang digambar
static V3 camPos, camRight{1, 0, 0};          // diisi tiap frame dari matriks kamera
static float Dot(V3 a, V3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
// pencahayaan per vertex: cahaya utama, pantulan, kilap, dan cahaya api dari lampPos
static uint32_t Lit(uint32_t col, V3 p, V3 n) {
    static const V3 sun = Norm({.45f, .3f, .84f});
    V3 to = lampPos - p; float dist = sqrtf(Dot(to, to));
    float diff = Dot(n, sun) * .5f + .5f, spec = powf(fmaxf(0, Dot(n, sun)), 16) * 70;
    float fire = fmaxf(0, Dot(n, Norm(to))) * fmaxf(0, 1 - dist / 4) * (.85f + .15f * sinf(clockT*17));
    auto ch = [&](int shift, float warm) {
        float v = ((col >> shift) & 255) * (.3f + .7f * diff * diff) + spec + fire * warm;
        return (uint32_t)(v > 255 ? 255 : v) << shift;
    };
    return (col & 0xFF000000) | ch(16, 190) | ch(8, 75) | ch(0, 15);
}
static void Put(Batch& o, V3 p, V3 n, uint32_t c) {
    o.i.push_back((uint16_t)o.v.size());
    o.v.push_back({p, n, &o == &solid ? Lit(c, p, n) : c, 0, 0});
}
static void TriN(Batch& o, V3 a, V3 na, uint32_t ca, V3 b, V3 nb, uint32_t cb, V3 c, V3 nc, uint32_t cc) {
    if (o.v.size() > 1500) Flush(o);
    Put(o, a, na, ca); Put(o, b, nb, cb); Put(o, c, nc, cc);
}
static void Tri(Batch& o, V3 a, V3 b, V3 c, uint32_t col) {
    V3 n = Norm(Cross(b - a, c - a));
    TriN(o, a, n, col, b, n, col, c, n, col);
}
static void Quad(Batch& o, V3 a, V3 b, V3 c, V3 d, uint32_t col) { Tri(o, a, b, c, col); Tri(o, a, c, d, col); }
// permukaan halus: P(i,j) mengisi titik dan normalnya
template<class F> static void Surface(Batch& o, int nu, int nv, uint32_t col, F P) {
    for (int i = 0; i < nu; ++i) for (int j = 0; j < nv; ++j) {
        V3 a, b, c, d, na, nb, nc, nd;
        P(i, j, a, na); P(i+1, j, b, nb); P(i+1, j+1, c, nc); P(i, j+1, d, nd);
        TriN(o, a, na, col, b, nb, col, c, nc, col);
        TriN(o, a, na, col, c, nc, col, d, nd, col);
    }
}
static void Cone(Batch& o, V3 a, V3 b, float r0, float r1, uint32_t col, int sides = 10) {
    V3 dir = Norm(b - a), u = Norm(Cross(dir, fabsf(dir.z) < .9f ? V3{0,0,1} : V3{1,0,0})), w = Cross(dir, u);
    Surface(o, sides, 1, col, [&](int i, int j, V3& p, V3& n) {
        float an = i * 6.2832f / sides;
        n = u * cosf(an) + w * sinf(an);
        p = (j ? b : a) + n * (j ? r1 : r0);
    });
}
static void Tube(Batch& o, V3 a, V3 b, float r, uint32_t col, int sides = 10) { Cone(o, a, b, r, r, col, sides); }
static void Torus(Batch& o, V3 c, V3 ax, V3 ay, float thick, uint32_t col, int seg = 24, int sides = 8) {
    V3 up = Norm(Cross(ax, ay));
    Surface(o, seg, sides, col, [&](int i, int j, V3& p, V3& n) {
        float a = i * 6.2832f / seg, b = j * 6.2832f / sides;
        V3 ring = ax * cosf(a) + ay * sinf(a);
        n = Norm(ring) * cosf(b) + up * sinf(b);
        p = c + ring + n * thick;
    });
}
static void Ring(V3 c, float r, uint32_t col, float thick = .03f, float rot = 0, Batch& o = glow) {
    Torus(o, c, {cosf(rot)*r, sinf(rot)*r, 0}, {-sinf(rot)*r, cosf(rot)*r, 0}, thick, col, 24, 4);
}
static void Sphere(Batch& o, V3 c, float r, uint32_t col, int seg = 16, int rows = 12) {
    Surface(o, seg, rows, col, [&](int i, int j, V3& p, V3& n) {
        float a = i * 6.2832f / seg, b = -1.5708f + j * 3.1416f / rows;
        n = {cosf(a)*cosf(b), sinf(a)*cosf(b), sinf(b)};
        p = c + n * r;
    });
}
// cahaya/asap lembut yang selalu menghadap kamera, tepinya memudar
static void Soft(Batch& o, V3 c, float r, uint32_t col) {
    uint8_t* m = At<uint8_t*>(0xB6F028 + 0x14);
    if (!m) return;
    V3 right = At<V3>((uintptr_t)m), up = At<V3>((uintptr_t)m + 0x20), n{0,0,1};
    uint32_t edge = col & 0x00FFFFFF;
    for (int i = 0; i < 16; ++i) {
        float a = i * .3927f, b = (i+1) * .3927f;
        TriN(o, c, n, col, c + (right*cosf(a) + up*sinf(a)) * r, n, edge, c + (right*cosf(b) + up*sinf(b)) * r, n, edge);
    }
}
static void Spark(V3 c, float r, uint32_t col) { Soft(glow, c, r * 2.5f, col); }
static void Flame(V3 base, float w, float h, float phase, uint32_t col) {
    uint8_t* m = At<uint8_t*>(0xB6F028 + 0x14);
    if (!m) return;
    V3 right = At<V3>((uintptr_t)m), n{0,0,1};
    V3 mid = base + V3{0,0,h*.45f} + right * (sinf(clockT*7 + phase) * w * .5f);
    V3 tip = base + V3{0,0,h} + right * (sinf(clockT*5 + phase*2) * w);
    uint32_t zero = col & 0x00FFFFFF;
    TriN(glow, base - right*w, n, zero, base, n, col, mid, n, col);
    TriN(glow, base, n, col, base + right*w, n, zero, mid, n, col);
    TriN(glow, base - right*w, n, zero, mid, n, col, tip, n, zero);
    TriN(glow, base + right*w, n, zero, mid, n, col, tip, n, zero);
}
static float Ease(float x) { x = x < 0 ? 0 : x > 1 ? 1 : x; return x*x*(3 - 2*x); }
static void Skull(V3 c, float r, uint32_t col, V3 face) {
    V3 f = Norm({face.x, face.y, 0}), right = Cross(f, {0,0,1});
    Sphere(solid, c, r, col);
    Sphere(solid, c + f * (r*.25f) + V3{0,0,-r*.75f}, r*.58f, col);
    uint32_t dark = Rgb(.05f, 0, .1f, (col >> 24) / 255.f);
    for (float side : {-1.f, 1.f}) {                  // tanduk dan mata menyala
        V3 a0 = c + right*(r*.62f*side) + V3{0,0,r*.62f}, a1 = a0 + right*(r*.55f*side) + V3{0,0,r*.35f};
        Cone(solid, a0, a1, r*.22f, r*.14f, col, 10); Cone(solid, a1, a1 + V3{0,0,r*.65f}, r*.14f, .004f, col, 10);
        Spark(c + f*(r*1.12f) + right*(r*.38f*side), r*.07f, Rgb(1,.2f,.05f,1));
    }
    for (int i = -3; i <= 3; ++i) {                  // gigi
        V3 q = c + f*(r*(.83f - .012f*i*i)) + right*(r*.12f*i) + V3{0,0,-r*.86f};
        Cone(solid, q, q + V3{0,0,-r*.24f}, r*.055f, r*.02f, Rgb(.95f,.93f,.85f,1), 6);
    }
    for (float side : {-1.f, 1.f})
        Sphere(solid, c + f * (r*.82f) + right * (r*.38f*side) + V3{0,0,-r*.08f}, r*.26f, dark, 8, 5);
}
static void Chain(V3 from, V3 to, uint32_t col) {
    V3 d = to - from; float len = sqrtf(d.x*d.x + d.y*d.y + d.z*d.z);
    int n = (int)(len / .24f); if (n > 34) n = 34; if (n < 1) return;
    V3 dir = Norm(d), u = Norm(Cross(dir, {0,0,1})), w = Cross(dir, u);
    for (int i = 0; i < n; ++i)
        Torus(solid, from + d * ((i + .5f) / n), dir * .16f, ((i & 1) ? w : u) * .085f, .028f, col, 16, 7);
}

// ===== Tangan Neraka =====
static float Sink(float t) { return Ease((t - .45f) / .55f) * 1.7f; }
// seberapa jauh skin korban digeser vertikal (+ naik, - tenggelam)
static float Offset(const Fx& f) {
    float t = f.age / cfg.duration;
    if (f.type == 0) return Ease((t - .2f) / .16f) * 1.1f;
    if (f.type == 1) return 0;
    if (f.type == 3) return Ease((t - .35f) / .25f) * 1.2f - Ease((t - .68f) / .22f) * 3.6f;
    if (f.type == 2) return 0;
    if (f.type == 4) return Ease((t - .22f) / .1f) * .8f;
    if (f.type == 7) return -Ease((t - .86f) / .12f) * 1.3f;
    if (f.type == 10) return Ease((t - .3f) / .5f) * 4.8f;
    if (f.type == 11) return Ease((t - .25f) / .5f) * 1.2f;
    if (f.type == 15) return Ease((t - .1f) / .4f) * .9f;
    if (f.type == 16) return Ease((t - .12f) / .4f) * 1.1f;
    if (f.type >= 8) return 0;
    if (f.type == 6) return -Ease((t - .86f) / .12f) * 1.6f;
    if (f.type == 5) return Ease((t - .2f) / .75f) * 4.5f;
    return 0;
}

// Simpan pose korban hidup; sembunyikan mayat asli saat klonnya tampil
static void Capture(uint8_t* ped);
static bool Hidden(uint8_t* ped);
static void (__fastcall* oPedRender)(uint8_t*, void*);
static void __fastcall HookPedRender(uint8_t* ped, void* edx) {
    if (IsDead(ped) && Hidden(ped)) return;
    oPedRender(ped, edx);
    if (!IsDead(ped)) Capture(ped);
}

// cahaya dinamis game yang menerangi lingkungan dan karakter
static void (__cdecl* oProcess)();
static void __cdecl HookProcess() {
    oProcess();
    using Add = void(__cdecl*)(uint8_t, V3, V3, float, float, float, float, uint8_t, bool, void*);
    for (auto& f : fxs) if (f.live) {
        float t = f.age / cfg.duration, k = Ease(t / .2f) * Ease((1 - t) * 4) * (.85f + .15f * sinf(clockT*19));
        float r = 1, g = .35f, b = .08f;
        if (f.type == 1 || f.type == 5) { g = .75f; b = .2f; }
        if (f.type == 6) { g = 1.f; b = .45f; }
        else if (f.type == 2 || f.type == 3) { r = cfg.color[0]; g = cfg.color[1]; b = cfg.color[2]; }
        ((Add)0x7000E0)(0, f.pos + V3{0,0,.3f}, {0,0,0}, 9.f * cfg.scale, r*k, g*k, b*k, 0, false, nullptr);
    }
}
static void HookPedOnce(uint8_t* me) {
    static bool done;
    if (done) return;
    done = true;
    void* render = (*(void***)me)[18];            // CEntity::Render
    if (MH_CreateHook(render, (void*)HookPedRender, (void**)&oPedRender) == MH_OK) MH_EnableHook(render);
    if (MH_CreateHook((void*)0x53BEE0, (void*)HookProcess, (void**)&oProcess) == MH_OK) MH_EnableHook((void*)0x53BEE0);
}

// ruas tulang: meruncing di tengah, membesar di sendi
static void Bone(V3 a, V3 b, float r, uint32_t col) {
    V3 m = (a + b) * .5f;
    Cone(solid, a, m, r, r*.68f, col, 9); Cone(solid, m, b, r*.68f, r*.92f, col, 9);
    Sphere(solid, b, r*1.12f, col, 9, 7);
}
static void BoneHand(V3 root, V3 wrist, V3 toward, float curl, float s, float phase, uint32_t col) {
    V3 f = Norm({toward.x, toward.y, 0}), side = Cross(f, {0,0,1});
    V3 elbow = (root + wrist) * .5f - f * (.14f*s);
    for (float k : {-1.f, 1.f}) {                 // hasta dan pengumpil
        Bone(root + side*(k*.07f*s), elbow + side*(k*.055f*s), .045f*s, col);
        Bone(elbow + side*(k*.055f*s), wrist + side*(k*.035f*s), .036f*s, col);
    }
    for (int i = 0; i < 5; ++i) {
        bool thumb = i == 4;
        float off = thumb ? .17f : (i - 1.5f) * .065f;
        float wig = sinf(clockT*5 + phase + i*1.3f) * .09f * (1 - curl*.6f);
        V3 p = thumb ? wrist + side*(.09f*s) : wrist + side*(off*.45f*s);
        V3 knuckle = thumb ? p + (f*.06f + side*.09f + V3{0,0,.03f}) * s : wrist + (f*.05f + side*off + V3{0,0,.13f}) * s;
        Bone(p, knuckle, .026f*s, col);
        p = knuckle;
        float ang = 1.35f + wig;
        for (int k = 0; k < 3; ++k) {
            ang -= .18f + curl*.55f;
            float len = (.15f - k*.033f) * (i == 0 || i == 3 ? .86f : 1) * s;
            V3 q = p + (f*cosf(ang) + V3{0,0,sinf(ang)} + side*(off*.7f*(1 - curl))) * len;
            if (k < 2) Bone(p, q, (.024f - k*.005f)*s, col);
            else Cone(solid, p, q, .015f*s, .002f*s, col, 8);      // cakar
            p = q;
        }
    }
}
static void HellHands(const Fx& f, float t, float a, float s) {
    V3 c = f.victim && IsDead(f.victim) ? PedPos(f.victim) : f.pos;
    V3 ground{c.x, c.y, f.pos.z - .97f};
    float open = Ease(t/.2f), curl = Ease((t-.3f)/.17f), sink = Sink(t);
    lampPos = ground + V3{0,0,.35f};
    float R = 1.3f*s*open;
    for (int i = 0; i < 48; ++i) {                 // lubang gelap bertepi halus
        float g = i*.1309f, h = (i+1)*.1309f;
        V3 n{0,0,1}, m = ground + V3{0,0,.025f}, x = m + V3{cosf(g)*R, sinf(g)*R, 0}, y = m + V3{cosf(h)*R, sinf(h)*R, 0};
        TriN(fade, m, n, Rgb(.02f,0,0,a*.95f), x, n, Rgb(.3f,.02f,0,a*.25f), y, n, Rgb(.3f,.02f,0,a*.25f));
    }
    Ring(ground + V3{0,0,.05f}, R, Rgb(1,.35f,.05f,a*.9f), .025f, clockT);
    Ring(ground + V3{0,0,.04f}, R*1.04f, Rgb(1,.08f,0,a*.35f), .08f, -clockT);
    for (int i = 0; i < 30; ++i) {                 // lidah api berlapis
        float g = i*.2094f + sinf(i*7.3f)*.1f, flick = .6f + .4f*sinf(clockT*9 + i*1.9f);
        V3 base = ground + V3{cosf(g)*R, sinf(g)*R, 0};
        Flame(base, .16f*s, (.35f + .4f*flick)*s*open, i*1.7f, Rgb(1,.22f,.02f,a*.55f));
        Flame(base, .07f*s, (.2f + .25f*flick)*s*open, i*1.7f, Rgb(1,.72f,.2f,a*.7f));
    }
    for (int i = 0; i < (int)(50*density); ++i) {  // bara dan asap
        float ph = fmodf(f.age*(.35f + (i%5)*.08f) + i*.618f, 1.f), g = i*2.399f + ph*2;
        float rad = R * (.25f + .75f*fmodf(i*.377f, 1.f));
        Spark(ground + V3{cosf(g)*rad, sinf(g)*rad, ph*2.6f*s}, .022f*(1-ph) + .006f, Rgb(1, .55f - .4f*ph, .05f, a*(1-ph)));
        if (i % 5 == 0) Soft(fade, ground + V3{cosf(g)*rad, sinf(g)*rad, .2f + ph*1.8f}, (.25f + ph*.5f)*s, Rgb(.08f,.04f,.04f, a*.45f*(1-ph)));
    }
    Soft(glow, ground + V3{0,0,.3f}, 2.f*s*open, Rgb(1,.2f,.02f,a*.3f));
    uint32_t bone = Rgb(.88f, .82f, .66f, a);
    for (int i = 0; i < 5; ++i) {                  // muncul bergantian lalu mencengkeram
        float g = i*1.2566f + .4f, rise = Ease((t - i*.025f) / .27f), reach = (1.f - .55f*curl)*.9f*s;
        V3 root = ground + V3{cosf(g)*.95f*s, sinf(g)*.95f*s, -.45f};
        float height = -.4f + (.75f + (i&1)*.3f)*rise*s - sink*.8f + sinf(clockT*3 + i)*.03f;
        V3 wrist = ground + V3{cosf(g)*reach, sinf(g)*reach, height};
        BoneHand(root, wrist, c - wrist, curl, s, i*2.f, bone);
    }
    lampPos = {0,0,-1000};
}
// ===== Aura badan, senjata, kaki =====
static V3 BonePos(uint8_t* ped, unsigned id) {
    using Fn = void(__thiscall*)(void*, V3*, unsigned, bool);
    V3 v; ((Fn)0x5E4280)(ped, &v, id, false); return v;
}
static void Bolt(V3 a, V3 b, uint32_t col, float seed) {       // petir patah-patah
    V3 prev = a;
    for (int i = 1; i <= 7; ++i) {
        float k = i/7.f, j = floorf(clockT*14)*13.1f + seed + i*7.7f;
        V3 q = a + (b - a)*k;
        if (i < 7) q = q + V3{sinf(j)*.09f, sinf(j*1.7f)*.09f, sinf(j*2.3f)*.09f};
        Tube(glow, prev, q, .008f, col, 4); Tube(glow, prev, q, .022f, col & 0x40FFFFFF, 4);
        prev = q;
    }
}
static void Fire(V3 at, float size, float phase) {             // api berlapis + bara
    float flick = .75f + .25f*sinf(clockT*11 + phase*3);
    Flame(at + V3{0,0,-size*.3f}, size*.55f, size*2.2f*flick, phase, Rgb(1,.2f,.02f,.45f));
    Flame(at + V3{0,0,-size*.2f}, size*.3f, size*1.4f*flick, phase + 1, Rgb(1,.7f,.15f,.6f));
    float ph = fmodf(clockT*1.1f + phase*.37f, 1.f);
    Spark(at + V3{sinf(phase*5 + ph*6)*.12f, cosf(phase*3 + ph*5)*.12f, ph*.9f}, .014f*(1-ph), Rgb(1,.55f,.1f,1-ph));
}
static void Wings(uint8_t* me, float t, float a, float s);
// ===== Aura warna-warni tambahan =====
static void Shard(V3 c, float r, float ang, uint32_t col);
static uint32_t Hue(float h, float a) {
    float r, g, b; ImGui::ColorConvertHSVtoRGB(fmodf(fmodf(h, 1.f) + 1, 1.f), .85f, 1.f, r, g, b);
    return Rgb(r, g, b, a);
}
static void BodyAura(V3 p) {
    if (cfg.aura == 5) {                                        // super emas
        for (int i = 0; i < 26; ++i) { float g = i*.2417f, flick = .65f + .35f*sinf(clockT*14 + i*2.7f);
            V3 b = p + V3{cosf(g)*.42f, sinf(g)*.42f, -.95f};
            Flame(b, .2f, 2.5f*flick, i*1.1f, Rgb(1,.78f,.08f,.3f)); if (i % 2) Flame(b, .09f, 1.6f*flick, i*2.f, Rgb(1,.97f,.7f,.4f)); }
        for (int i = 0; i < 5; ++i) { float g = clockT*9 + i*1.26f;
            Bolt(p + V3{cosf(g)*.45f, sinf(g)*.45f, sinf(g*.7f)*.8f}, p + V3{cosf(g + 1)*.5f, sinf(g + 1)*.5f, sinf(g*1.3f)*.8f}, Rgb(.75f,.9f,1,.95f), i*7.f); }
        for (int i = 0; i < 18; ++i) { float ph = fmodf(clockT*.5f + i*.618f, 1.f), g = i*2.4f;
            Shard(p + V3{cosf(g)*(.8f + .4f*ph), sinf(g)*(.8f + .4f*ph), -.9f + ph*2}, .045f*(1 - ph), clockT*4 + i, Rgb(.45f,.36f,.22f,1)); }
        Soft(glow, p, 1.7f, Rgb(1,.8f,.1f,.25f));
    }
    if (cfg.aura) for (int i = 0; i < 22; ++i) {                // bintik cahaya naik untuk semua aura
        float ph = fmodf(clockT*.4f + i*.618f, 1.f), g = i*2.4f + clockT;
        Spark(p + V3{cosf(g)*.6f, sinf(g)*.6f, -.9f + ph*2.2f}, .012f*(1 - ph), Hue(i*.045f + clockT*.15f, 1 - ph));
    }
    if (cfg.aura == 6) {                                        // galaksi
        for (int i = 0; i < 140; ++i) {
            float q = i*2.4f + clockT*(.5f + (i % 5)*.12f), r = .4f + fmodf(i*.137f, 1.f);
            Spark(p + V3{cosf(q)*r, sinf(q)*r, sinf(i*7.3f)*.9f + sinf(q)*.15f}, .01f + .012f*fabsf(sinf(clockT*3 + i)), Hue(.55f + fmodf(i*.011f, .35f), .95f));
        }
        for (int k = 0; k < 3; ++k) {                           // planet bercincin
            float q = clockT*(.9f - k*.2f) + k*2.1f;
            V3 x = p + V3{cosf(q)*(1.1f + k*.25f), sinf(q)*(1.1f + k*.25f), .5f - k*.45f};
            Sphere(solid, x, .1f, Hue(k*.33f + .05f, 1), 14, 10); Ring(x, .17f, Hue(k*.33f + .15f, .8f), .008f);
        }
        Soft(glow, p, 1.5f, Rgb(.4f,.2f,1,.14f));
    }
    if (cfg.aura == 7) for (int i = 0; i < 90; ++i) {           // sakura
        float ph = fmodf(clockT*.22f + i*.618f, 1.f), q = i*2.4f + clockT*.8f + ph*3, r = .45f + fmodf(i*.29f, .8f);
        V3 x = p + V3{cosf(q)*r, sinf(q)*r, 1.3f - ph*2.25f};
        float w = clockT*3 + i; V3 a{cosf(w)*.05f, sinf(w)*.05f, .015f*sinf(w*2)}, b{-sinf(w)*.028f, cosf(w)*.028f, .02f};
        uint32_t c = Rgb(1, .55f + .3f*fmodf(i*.1f, 1.f), .78f, fminf(1, (1 - ph)*3));
        Quad(fade, x - a, x - b, x + a, x + b, c);
        if (i % 6 == 0) Spark(x, .012f, Rgb(1,.85f,.95f,.8f));
    }
    if (cfg.aura == 8) {                                        // listrik ungu
        for (int i = 0; i < 9; ++i) {
            float q = i*.698f + floorf(clockT*9)*1.7f;
            V3 top = p + V3{cosf(q)*.35f, sinf(q)*.35f, sinf(i*3.f + clockT*5)*.8f}, floor{p.x + cosf(q)*1.2f, p.y + sinf(q)*1.2f, p.z - .93f};
            Bolt(top, floor, Hue(.76f + .05f*sinf(i*1.f), 1), i*4.f); Soft(glow, floor, .25f, Rgb(.7f,.3f,1,.55f));
        }
        Soft(glow, p, 1.4f, Rgb(.55f,.1f,1,.22f));
    }
    if (cfg.aura == 9) {                                        // bayangan iblis
        V3 back = p - camRight*0.f;
        for (int i = 0; i < 46; ++i) {
            float ph = fmodf(clockT*.45f + i*.618f, 1.f), q = i*2.4f;
            V3 x = back + V3{cosf(q)*.45f*(1 - ph*.4f), sinf(q)*.45f*(1 - ph*.4f), -.9f + ph*2.4f};
            Soft(fade, x, .2f + ph*.25f, Rgb(.04f,0,.07f, .5f*(1 - ph)));
            if (i % 3 == 0) Spark(x, .016f, Rgb(1,.05f,.2f,1 - ph));
        }
        V3 head = p + V3{0,0,1.35f};
        for (int e = -1; e <= 1; e += 2) {
            Spark(head + camRight*(.13f*e), .05f, Rgb(1,.05f,.05f,1));
            V3 h0 = head + camRight*(.2f*e) + V3{0,0,.1f}, h1 = h0 + camRight*(.2f*e) + V3{0,0,.2f};
            Cone(solid, h0, h1, .07f, .045f, Rgb(.12f,0,.04f,1), 10); Cone(solid, h1, h1 + V3{0,0,.22f}, .045f, .003f, Rgb(.5f,0,.08f,1), 10);
        }
    }
}
static void WeaponExtra(V3 a, V3 b, V3 u, V3 v) {
    V3 d = b - a;
    if (cfg.wpnAura == 4) {                                     // bilah plasma
        V3 tip = b + d*.25f;
        Tube(glow, a, tip, .022f, Rgb(1,1,1,.95f), 8); Tube(glow, a, tip, .055f, Hue(clockT*.2f, .5f), 10); Tube(glow, a, tip, .1f, Hue(clockT*.2f, .18f), 10);
        for (int i = 0; i < 18; ++i) { float ph = fmodf(clockT*1.7f + i*.618f, 1.f); Spark(a + d*fmodf(i*.29f, 1.f) + u*(sinf(i*5.f)*ph*.2f) + v*(cosf(i*3.f)*ph*.2f), .012f, Hue(clockT*.2f + .1f, 1 - ph)); }
    }
    if (cfg.wpnAura == 5) {                                     // galaksi di senjata
        Tube(glow, a, b, .03f, Rgb(.75f,.55f,1,.7f), 8);
        for (int i = 0; i < 60; ++i) { float k = fmodf(i*.618f + clockT*.12f, 1.f), g = i*2.4f + clockT*(2 + i%4), r = .04f + .13f*fmodf(i*.29f, 1.f);
            Spark(a + d*k + (u*cosf(g) + v*sinf(g))*r, .008f + .008f*fabsf(sinf(clockT*5 + i)), Hue(.55f + fmodf(i*.017f, .35f), 1)); }
        for (int i = 0; i < 6; ++i) Soft(glow, a + d*(i/5.f), .2f, Hue(.62f + i*.04f, .22f));
        V3 tip = b + Norm(d)*.1f; Sphere(solid, tip, .035f, Rgb(.1f,0,.2f,1), 10, 7); Ring(tip, .075f, Rgb(1,.7f,1,1), .007f, clockT*4);
    }
    if (cfg.wpnAura == 6) {                                     // es dan embun
        for (int i = 0; i < 12; ++i) {
            float q = i*2.4f; V3 base = a + d*(i/12.f), dir = u*cosf(q) + v*sinf(q);
            Cone(fade, base, base + dir*(.09f + .04f*sinf(i*3.f)), .022f, .001f, Rgb(.65f,.9f,1,.85f), 5);
        }
        for (int i = 0; i < 16; ++i) { float ph = fmodf(clockT*.6f + i*.618f, 1.f); Soft(fade, a + d*fmodf(i*.37f, 1.f) - V3{0,0,ph*.3f}, .06f + .08f*ph, Rgb(.8f,.95f,1,.35f*(1 - ph))); }
        Tube(glow, a, b, .045f, Rgb(.4f,.8f,1,.3f), 10);
    }
    if (cfg.wpnAura == 7) {                                     // pelangi neon
        for (int s = 0; s < 3; ++s) { V3 prev = a;
            for (int k = 1; k <= 30; ++k) { float q = k/30.f, g = q*13 - clockT*8 + s*2.094f;
                V3 x = a + d*q + (u*cosf(g) + v*sinf(g))*(.075f + .02f*sinf(clockT*4 + k*.4f));
                Tube(glow, prev, x, .009f, Hue(q - clockT*.7f + s*.33f, 1), 4); prev = x; } }
        for (int k = 0; k < 8; ++k) Soft(glow, a + d*(k/7.f), .13f, Hue(k*.12f - clockT*.7f, .3f));
    }
}
static void FootStep(V3 s, V3 prev, float age, int index) {
    float k = 1 - age/1.5f;
    if (cfg.steps == 3) {                                       // tapak neon
        V3 f = s - prev; f.z = 0; f = Norm(f); V3 r = Cross(f, {0,0,1}) * (index & 1 ? .13f : -.13f);
        V3 c = s + r + V3{0,0,.03f}, w = Cross(f, {0,0,1});
        for (int part = 0; part < 2; ++part) {
            V3 m = c + f*(part ? .09f : -.09f); float len = part ? .1f : .055f, wid = part ? .058f : .045f;
            V3 last = m + f*len;
            for (int i = 1; i <= 16; ++i) { float q = i*.3927f; V3 x = m + f*(cosf(q)*len) + w*(sinf(q)*wid);
                Tri(glow, m, last, x, Hue(index*.09f, k*.55f)); Tube(glow, last, x, .006f, Hue(index*.09f + .1f, k), 3); last = x; }
        }
    }
    if (cfg.steps == 4) {                                       // ledakan api
        if (age < .7f) for (int i = 0; i < 12; ++i) { float q = i*.524f, d = age*1.3f;
            Fire(s + V3{cosf(q)*d, sinf(q)*d, .05f}, .09f*(1 - age/.7f), i*2.f); }
        Ring(s + V3{0,0,.03f}, .1f + age*.9f, Rgb(1,.45f,.05f,k*k), .025f);
        Soft(glow, s, .5f*k, Rgb(1,.5f,.1f,k*.5f));
    }
    if (cfg.steps == 5) {                                       // bunga mekar
        float open = fminf(1, age*4), h = .14f*open;
        for (int n = 0; n < 3; ++n) {
            V3 b = s + V3{sinf(index*3.f + n*2.f)*.18f, cosf(index*5.f + n*2.3f)*.18f, 0}, top = b + V3{0,0,h*(1 + n*.3f)};
            Tube(solid, b, top, .006f, Rgb(.2f,.75f,.25f,k), 4);
            for (int i = 0; i < 6; ++i) { float q = i*1.047f; V3 o{cosf(q)*.065f*open, sinf(q)*.065f*open, .02f}, side{-sinf(q)*.028f, cosf(q)*.028f, 0};
                Quad(fade, top, top + o*.6f + side, top + o, top + o*.6f - side, Hue(index*.13f + n*.31f, k)); }
            Spark(top, .012f, Rgb(1,.95f,.3f,k));
        }
    }
    if (cfg.steps == 7) {                                       // kilat
        for (int i = 0; i < 5; ++i) { float q = i*1.2566f + index; V3 e = s + V3{cosf(q)*(.15f + age*.6f), sinf(q)*(.15f + age*.6f), .03f};
            if (age < .8f) Bolt(s + V3{0,0,.06f}, e, Rgb(.6f,.8f,1,1 - age/.8f), q*5); }
        if (age < .35f) Bolt(s + V3{0,0,1.1f}, s, Rgb(1,1,1,1 - age*2.8f), index*3.f);
        Soft(glow, s, .45f*k, Rgb(.4f,.6f,1,k*.55f));
    }
    if (cfg.steps == 6) {                                       // riak air
        for (int i = 0; i < 3; ++i) { float r = age*.8f - i*.14f; if (r > 0) Ring(s + V3{0,0,.03f}, r, Rgb(.25f,.75f,1,k*(1 - i*.25f)), .014f); }
        if (age < .5f) for (int i = 0; i < 10; ++i) { float q = i*.628f; Spark(s + V3{cosf(q)*age*.6f, sinf(q)*age*.6f, age*1.4f - age*age*3}, .016f, Rgb(.6f,.9f,1,1 - age*2)); }
    }
}

// ===== Aura kristal =====
static void CrystalAura(V3 p) {
    for (int i = 0; i < 9; ++i) {
        float q = i*.698f + clockT*1.1f, h = sinf(clockT*1.7f + i*2.f)*.45f;
        V3 c = p + V3{cosf(q)*.9f, sinf(q)*.9f, h}, up{0,0,.17f}, x{cosf(q + clockT)*.065f, sinf(q + clockT)*.065f, 0}, y{-x.y, x.x, 0};
        V3 ring[4] = {c + x, c + y, c - x, c - y};
        uint32_t col = Hue(i*.111f + clockT*.07f, 1);
        for (int k = 0; k < 4; ++k) { Tri(solid, ring[k], ring[(k+1)%4], c + up, col); Tri(solid, ring[(k+1)%4], ring[k], c - up, col); }
        Soft(glow, c, .26f, Hue(i*.111f + clockT*.07f, .35f));
        Tube(glow, c, p + V3{cosf(q + .698f)*.9f, sinf(q + .698f)*.9f, sinf(clockT*1.7f + (i+1)*2.f)*.45f}, .004f, Hue(i*.111f, .6f), 3);
    }
}

static void KillAura(uint8_t* me, float age, int style) {    // aura saat kill (1..6)
    if (style < 1 || age > 2.6f) return;
    float a = Ease(age/.25f)*(1 - Ease((age - 1.9f)/.7f));
    V3 p = PedPos(me), feet = p + V3{0,0,-.95f};
    auto C = [&](float al, float k) {
        static const float RGB[5][3] = {{1,.76f,.16f}, {1,.32f,.03f}, {.5f,.85f,1}, {.62f,.62f,1}, {.5f,.06f,.75f}};
        if (style >= 6) return Hue(k + clockT*.25f, al);
        const float* c = RGB[style - 1]; return Rgb(c[0], c[1] + k*.12f, c[2], al);
    };
    const unsigned BONE[] = {5, 3, 32, 33, 34, 22, 23, 24, 41, 42, 43, 51, 52, 53};
    V3 b[14];
    for (int i = 0; i < 14; ++i) {
        b[i] = BonePos(me, BONE[i]);
        Soft(glow, b[i], .2f, C(a*.22f, i*.05f));
        float ph = fmodf(clockT*1.3f + i*.618f, 1.f);
        V3 drift{sinf(i*7.f + clockT*3)*.1f, cosf(i*5.f + clockT*3)*.1f, style == 3 ? -ph*.35f : ph*.35f};
        Spark(b[i] + drift, .012f*(1 - ph), C(a*(1 - ph), i*.07f));
        if (style == 2) Fire(b[i], .09f*a, i*1.7f);
        if (style == 3 && i % 2 == 0) Cone(fade, b[i], b[i] + V3{sinf(i*3.f)*.13f, cosf(i*3.f)*.13f, .09f}, .03f, .002f, C(a*.7f, 0), 5);
        if (style == 5) Soft(fade, b[i] + V3{0,0,ph*.5f}, .14f + .16f*ph, Rgb(.04f,0,.08f,a*.5f*(1 - ph)));
    }
    if (style == 4) for (int i = 0; i < 13; i += 2) Bolt(b[i], b[i+1], C(a, 0), i*5.f);
    for (int k = 0; k < 2; ++k) {
        V3 prev = feet;
        for (int i = 0; i <= 36; ++i) { float u = i/36.f, q = u*8 + clockT*4 + k*3.1416f, r = .46f - .18f*u;
            V3 x = feet + V3{cosf(q)*r, sinf(q)*r, u*1.95f*Ease(age/.6f)};
            if (i) Tube(glow, prev, x, .003f + .007f*sinf(u*3.1416f), C(a*.75f, u*.4f), 4);
            prev = x; }
        Spark(prev, .022f, C(a, .2f));
    }
    if (age < .5f) Ring(feet + V3{0,0,.05f}, .25f + age*2.6f, C(a*(1 - age*2), 0), .018f);
}
static void Cosmetics() {
    uint8_t* me = At<uint8_t*>(0xB6F5F0);
    if (!me || IsDead(me)) return;
    V3 p = PedPos(me);
    BodyAura(p);
    if (cfg.aura == 11) CrystalAura(p);
    if (cfg.aura == 10) KillAura(me, 1.f, 1);      // aura emas permanen
    if (cfg.aura == 4) Wings(me, 1.f, 1.f, cfg.scale*.55f);
    if (cfg.aura == 1 || cfg.aura == 2) {      // badan terbakar
        const unsigned id[] = {3, 4, 5, 32, 33, 34, 22, 23, 24, 41, 42, 43, 51, 52, 53};
        for (int i = 0; i < 15; ++i) { V3 b = BonePos(me, id[i]); Fire(b, .17f, i*1.7f); Fire(b + V3{.05f*sinf(i*4.f), .05f*cosf(i*4.f), .08f}, .11f, i*2.9f); }
        Soft(glow, p, 1.3f, Rgb(1,.25f,.02f,.18f));
    }
    if (cfg.aura == 3) {
        const unsigned id[] = {5, 32, 34, 3, 24, 22, 42, 44, 1, 54, 52, 5};
        for (int i = 0; i < 11; ++i) Bolt(BonePos(me, id[i]), BonePos(me, id[i+1]), Col(.9f, i*.05f), i*3.1f);
    }
    int slot = At<uint8_t>((uintptr_t)me + 0x718);
    uint8_t* mh = cfg.wpnAura && slot > 0 && slot <= 9 ? ((uint8_t*(__cdecl*)(void*))0x734A40)(At<uint8_t*>((uintptr_t)me + 0x18)) : nullptr;
    if (mh) {
        int n = At<int>((uintptr_t)mh + 4); float* mats = At<float*>((uintptr_t)mh + 8); uint8_t* info = At<uint8_t*>((uintptr_t)mh + 0x10);
        static const float LEN[10] = {0, .75f, .3f, .85f, .55f, .9f, 1.15f, 1.1f, .14f, .2f};
        for (int i = 0; mats && info && i < n && i < 64; ++i) {
            if (At<int>((uintptr_t)info + i*16) != 24) continue;
            V3 hand = *(V3*)(mats + i*16 + 12), dir = Norm(*(V3*)(mats + i*16));      // sumbu tangan = arah laras
            V3 u = Norm(Cross(dir, fabsf(dir.z) < .9f ? V3{0,0,1} : V3{1,0,0})), v = Cross(dir, u);
            hand = hand + V3{0,0,cfg.wpnUp} + dir*cfg.wpnFwd;
            V3 a = hand - dir*.06f, b = hand + dir*LEN[slot], prev[2] = {a, a};
            for (int k = 0; k <= 24; ++k) {
                float q = k/24.f, ang = q*16 - clockT*7;
                V3 core = a + (b - a)*q;
                for (int e = 0; e < 2; ++e) {
                    V3 x = core + (u*cosf(ang + e*3.14f) + v*sinf(ang + e*3.14f))*.085f;
                    if (k && cfg.wpnAura == 1) Tube(glow, prev[e], x, .008f, Col(.9f, q*.2f), 4);
                    prev[e] = x;
                }
                if (k % 3 == 0 && cfg.wpnAura == 2) Fire(core, .055f, k*1.3f);
                if (k % 4 == 0) Soft(glow, core, .14f, Col(.16f));
            }
            if (cfg.wpnAura == 3) for (int k = 0; k < 4; ++k) Bolt(a + (b - a)*(k*.25f), a + (b - a)*(k*.25f + .25f) + u*(.05f*sinf(clockT*30 + k)), Col(1), k*5.f);
            Spark(b, .03f, Col(1));
            WeaponExtra(a, b, u, v);
            if (cfg.wpnAura == 8) {                              // api biru
                for (int k = 0; k <= 14; ++k) { V3 x = a + (b - a)*(k/14.f); float w = .6f + .4f*sinf(clockT*13 + k*2.1f);
                    Flame(x, .045f, .22f*w, k*1.4f, Rgb(.05f,.35f,1,.55f)); Flame(x, .022f, .12f*w, k*2.3f, Rgb(.7f,.95f,1,.75f));
                    if (k % 3 == 0) Soft(glow, x, .17f, Rgb(.15f,.45f,1,.28f)); }
                for (int k = 0; k < 10; ++k) { float ph = fmodf(clockT*1.2f + k*.618f, 1.f); Spark(a + (b - a)*fmodf(k*.37f, 1.f) + V3{0,0,ph*.4f}, .01f*(1 - ph), Rgb(.5f,.85f,1,1 - ph)); }
            }
        }
    }
    if (cfg.steps == 2) { Fire(BonePos(me, 44), .14f, 1); Fire(BonePos(me, 54), .14f, 4); }
    for (int i = 0; cfg.steps >= 3 && i < 24; ++i)
        if (steps[i].age < 1.5f) FootStep(steps[i].pos, steps[(i + 23) % 24].pos, steps[i].age, i);
    for (auto& s : steps) if (s.age < 1.5f && cfg.steps < 3) {
        if (cfg.steps == 2) Fire(s.pos + V3{0,0,.08f}, .16f*(1 - s.age/1.5f), s.pos.x*7);
        else Ring(s.pos, .1f + s.age*.25f, Col(1 - s.age/1.5f), .02f);
    }
}

// ===== Sayap Malaikat: tiap helai bulu dibentuk sendiri =====
static uint32_t Mix(float k, float alpha) { return Rgb(1 - .05f*k, .99f - .2f*k, .97f - .52f*k, alpha); }
static void Feather(V3 root, V3 dir, V3 across, V3 back, float len, float width, float a) {
    V3 c0 = root, l0 = root, r0 = root, n{0,0,1};
    uint32_t cc0 = Mix(0, a), ce0 = Mix(.1f, a*.8f);
    for (int i = 1; i <= 8; ++i) {
        float u = i/8.f, w = width*sinf(3.1416f*(u*.82f + .14f));
        V3 c = root + dir*(len*u) + back*(u*u*len*.16f);
        V3 l = c + across*w, r = c - across*(w*.62f);
        float barb = i & 1 ? .16f : 0;                       // serat bulu berselang
        uint32_t cc = Mix(u*u, a), ce = Mix(u*u*.7f + barb + .08f, a*.85f);
        TriN(fade, c0, n, cc0, c, n, cc, l, n, ce); TriN(fade, c0, n, cc0, l, n, ce, l0, n, ce0);
        TriN(fade, c0, n, cc0, c, n, cc, r, n, ce); TriN(fade, c0, n, cc0, r, n, ce, r0, n, ce0);
        Tube(fade, c0, c, .007f*(1-u) + .002f, Rgb(.85f,.68f,.35f,a), 3);   // tulang bulu
        c0 = c; l0 = l; r0 = r; cc0 = cc; ce0 = ce;
    }
}
static void Wings(uint8_t* me, float t, float a, float s) {
    uint8_t* mat = At<uint8_t*>((uintptr_t)me + 0x14);
    if (!mat) return;
    V3 fwd = At<V3>((uintptr_t)mat + 0x10), side = Norm(Cross(fwd, {0,0,1})), back = fwd * -1.f, up{0,0,1};
    V3 base = PedPos(me) + back*.17f + V3{0,0,.32f};
    float open = Ease(t/.25f), flap = sinf(clockT*2.6f)*.16f*open;
    for (float sg : {-1.f, 1.f}) {
        V3 out = side*sg;
        auto dir = [&](float deg) { float r = deg*.01745f + flap; return out*cosf(r) + up*sinf(r); };
        V3 wrist = base + dir(-20 + 68*open)*(.85f*s), tip = wrist + dir(-55 + 70*open)*(.65f*s);
        auto row = [&](V3 from, V3 to, int n, float deg0, float deg1, float len0, float len1, float width) {
            for (int i = 0; i < n; ++i) {
                float k = i/(float)(n-1), deg = -88 + (deg0 + (deg1 - deg0)*k + 88)*open;
                V3 d = Norm(dir(deg)), across = Norm(Cross(d, fwd));
                Feather(from + (to - from)*k + back*(.012f*i*.2f), d, across, back, (len0 + (len1 - len0)*k)*s, width*s, a);
            }
        };
        row(wrist, tip, 11, -62, 22, .85f, 1.2f, .085f);      // bulu primer
        row(base, wrist, 11, -92, -65, .6f, .85f, .09f);      // sekunder
        row(base, tip, 14, -90, 0, .34f, .42f, .07f);         // penutup
        row(base, wrist, 9, -100, -50, .18f, .22f, .055f);
        Tube(solid, base, wrist, .045f*s, Mix(.2f, a)); Tube(solid, wrist, tip, .032f*s, Mix(.3f, a));
    }
    V3 head = PedPos(me) + V3{0,0,1.05f};
    Ring(head, .24f, Rgb(1,.85f,.35f,a), .022f);
    Soft(glow, head, .45f, Rgb(1,.85f,.4f,a*.45f));
    Soft(glow, base, 1.5f*s*open, Rgb(1,.92f,.7f,a*.2f));
    for (int i = 0; i < 16; ++i) {                            // serbuk cahaya
        float ph = fmodf(clockT*.3f + i*.0625f, 1.f);
        Spark(base + side*(sinf(i*2.4f)*1.4f) + V3{0,0,.9f - ph*1.8f}, .016f, Rgb(1,.93f,.65f,a*(1-ph)));
    }
}
static void HellHole(V3 ground, float R, float a) {          // lubang neraka
    V3 n{0,0,1}, m = ground + V3{0,0,.025f};
    for (int i = 0; i < 48; ++i) {
        float g = i*.1309f, h = (i+1)*.1309f;
        V3 x = m + V3{cosf(g)*R, sinf(g)*R, 0}, y = m + V3{cosf(h)*R, sinf(h)*R, 0};
        TriN(fade, m, n, Rgb(0,0,0,a), x, n, Rgb(.45f,.05f,0,a*.6f), y, n, Rgb(.45f,.05f,0,a*.6f));
    }
    for (int k = 1; k <= 4; ++k)                             // pusaran lava ke dalam
        Ring(ground + V3{0,0,.04f}, R*k*.25f, Rgb(1,.12f*k,0,a*.2f*k), .012f*k, clockT*(5-k));
    for (int i = 0; i < 26; ++i) {
        float g = i*.2417f, flick = .6f + .4f*sinf(clockT*10 + i*2.1f);
        V3 b = ground + V3{cosf(g)*R, sinf(g)*R, 0};
        Flame(b, .17f, .75f*flick, i*1.3f, Rgb(1,.2f,.02f,a*.6f)); Flame(b, .07f, .4f*flick, i*1.9f, Rgb(1,.75f,.2f,a*.7f));
    }
    for (int i = 0; i < 24; ++i) {
        float ph = fmodf(clockT*.6f + i*.618f, 1.f);
        Spark(ground + V3{cosf(i*2.4f + ph*3)*R*.8f, sinf(i*2.4f + ph*3)*R*.8f, ph*2.2f}, .018f*(1-ph), Rgb(1,.45f,.05f,a*(1-ph)));
    }
}

// ===== Peti Mati kayu: serat kayu dihitung per titik =====
static uint32_t Wood(float u, float v, float a) {
    float g = sinf(v*75 + sinf(u*6 + v*9)*2.6f) * .5f + .5f;
    g = g*g*g + .12f*sinf(u*41 + v*133) + .1f*sinf(u*3.3f);
    return Rgb(.23f + .2f*g, .11f + .11f*g, .05f + .05f*g, a);
}
static void Plank(V3 a, V3 b, V3 c, V3 d, float a0, float length) {   // a-b sisi bawah, d-c sisi atas
    V3 n = Norm(Cross(b - a, d - a));
    auto P = [&](float u, float v) { V3 x = a + (b - a)*u, y = d + (c - d)*u; return x + (y - x)*v; };
    for (int i = 0; i < 20; ++i) for (int j = 0; j < 8; ++j) {
        float u0 = i/20.f, u1 = (i+1)/20.f, v0 = j/8.f, v1 = (j+1)/8.f;
        TriN(solid, P(u0,v0), n, Wood(u0*length, v0*.45f, a0), P(u1,v0), n, Wood(u1*length, v0*.45f, a0), P(u1,v1), n, Wood(u1*length, v1*.45f, a0));
        TriN(solid, P(u0,v0), n, Wood(u0*length, v0*.45f, a0), P(u1,v1), n, Wood(u1*length, v1*.45f, a0), P(u0,v1), n, Wood(u0*length, v1*.45f, a0));
    }
}
static void Coffin(V3 feet, V3 fwd, float t, float a, float s) {
    V3 head = fwd * -1.f, side = Norm(Cross(head, {0,0,1}));
    float up = Ease((t - .18f) / .2f), sink = Ease((t - .86f) / .12f) * 1.3f;
    V3 org = feet + V3{0,0,-.55f*(1 - up) - sink + .02f};
    const float U[6] = {-.12f, 1.45f, 2.08f, 2.08f, 1.45f, -.12f}, W[6] = {.27f, .47f, .3f, -.3f, -.47f, -.27f};
    V3 lo[6], hi[6];
    for (int i = 0; i < 6; ++i) { lo[i] = org + head*U[i] + side*(W[i]*s); hi[i] = lo[i] + V3{0,0,.42f}; }
    uint32_t gold = Rgb(.95f, .73f, .25f, a), velvet = Rgb(.45f, .03f, .07f, a);
    for (int i = 0; i < 6; ++i) {
        int j = (i+1) % 6;
        Plank(lo[i], lo[j], hi[j], hi[i], a, 1.6f);
        Tube(solid, hi[i], hi[j], .022f, gold, 6); Tube(solid, lo[i], lo[j], .018f, gold, 6); Tube(solid, lo[i], hi[i], .018f, gold, 6);
        V3 mid = (lo[i] + lo[j]) * .5f + V3{0,0,.21f};
        Sphere(solid, mid + Norm(mid - (org + head*.98f + V3{0,0,.21f}))*.04f, .035f, gold, 8, 6);   // paku emas
    }
    V3 c = org + head*.98f + V3{0,0,.05f};
    for (int i = 0; i < 6; ++i) Tri(solid, c, lo[i] + V3{0,0,.05f}, lo[(i+1)%6] + V3{0,0,.05f}, velvet);
    // tutup: berengsel di satu sisi, menutup setelah korban rebah
    float ang = (1 - Ease((t - .66f) / .16f)) * 1.95f;
    V3 h0 = hi[0], h1 = hi[1];
    auto Lid = [&](int i, float lift) {
        V3 q = org + head*U[i] + side*(W[i]*s) + V3{0,0,.43f + lift};
        V3 hinge = org + head*U[i] + side*(.47f*s) + V3{0,0,.43f};
        V3 r = q - hinge; float w = r.x*side.x + r.y*side.y;
        return hinge + side*(w*cosf(ang) - r.z*sinf(ang)*-1.f) + V3{0,0,-w*sinf(ang) + r.z*cosf(ang)};
    };
    (void)h0; (void)h1;
    V3 top = (Lid(0,.1f) + Lid(3,.1f)) * .5f;
    for (int i = 0; i < 6; ++i) {
        int j = (i+1) % 6;
        Plank(Lid(i,0), Lid(j,0), Lid(j,.1f), Lid(i,.1f), a, 1.6f);
        Tube(solid, Lid(i,.1f), Lid(j,.1f), .022f, gold, 6);
    }
    Plank(Lid(0,.1f), Lid(1,.1f), Lid(4,.1f), Lid(5,.1f), a, 1.6f);
    Plank(Lid(1,.1f), Lid(2,.1f), Lid(3,.1f), Lid(4,.1f), a, .7f);
    V3 along = Norm(Lid(1,.1f) - Lid(4,.1f)), axis = Norm((Lid(1,.1f) + Lid(4,.1f))*.5f - (Lid(0,.1f) + Lid(5,.1f))*.5f);
    V3 cross = (Lid(1,.14f) + Lid(4,.14f)) * .5f;
    Tube(solid, cross - axis*.55f, cross + axis*.35f, .032f, gold, 8); Tube(solid, cross - along*.22f, cross + along*.22f, .032f, gold, 8);
    (void)top;
}

// ===== Lonceng Hantu Purba =====
static const float HITS[5] = {.30f, .40f, .50f, .59f, .67f};     // waktu pukulan (ikut suara)
static void BellProfile(float v, float& r, float& z) {
    static const float K[][2] = {{0,1.14f}, {.06f,1.0f}, {.2f,.86f}, {.5f,.76f}, {.74f,.68f}, {.88f,.5f}, {1,.06f}};
    r = K[0][1];
    for (int i = 1; i < 7; ++i) if (v <= K[i][0]) { r = K[i-1][1] + (K[i][1] - K[i-1][1])*(v - K[i-1][0])/(K[i][0] - K[i-1][0]); break; }
    z = v*2.45f;
}
static void Bell(V3 ground, float t, float a, float s) {
    float drop = 1 - Ease(t / .2f), broke = t > .76f ? (t - .76f) * cfg.duration : 0;
    V3 org = ground + V3{0, 0, drop*5.f}; float flash = 0; V3 wave{0,0,0}; float waveR = 0;
    for (int k = 0; k < 5; ++k) {
        float d = t - HITS[k];
        if (d < 0 || d > .08f) continue;
        float q = 1 - d/.08f; flash = q;
        org = org + V3{sinf(d*900)*.05f*q, cosf(d*770)*.05f*q, 0};
        wave = org + V3{cosf(k*2.3f)*.8f*s, sinf(k*2.3f)*.8f*s, 1.2f}; waveR = d*9;
    }
    const int SEG = 48, ROW = 28;
    for (int i = 0; i < SEG; ++i) for (int j = 0; j < ROW; ++j) {
        V3 p[4], n[4]; uint32_t c[4];
        int bi = i/4, bj = j/4;                                  // blok pecahan
        float h1 = sinf(bi*12.9f + bj*78.2f), h2 = sinf(bi*39.3f + bj*11.1f);
        for (int k = 0; k < 4; ++k) {
            int ii = i + (k == 1 || k == 2), jj = j + (k >= 2);
            float g = ii*6.2832f/SEG, v = jj/(float)ROW, r, z; BellProfile(v, r, z);
            p[k] = org + V3{cosf(g)*r*s, sinf(g)*r*s, z};
            n[k] = V3{cosf(g), sinf(g), .25f};
            float rune = sinf((ii/2)*91.7f + (jj/2)*47.3f);
            bool band = jj == 1 || jj == 3 || jj == 17 || jj == 19 || jj == 24;
            bool glyph = jj > 6 && jj < 16 && (ii % 6) > 1 && rune > .35f;
            float rim = 1 - fabsf(Dot(Norm(camPos - p[k]), Norm(n[k])));   // tepi lebih pekat
            float al = (band ? .72f : glyph ? .6f : .2f) + rim*rim*.35f + flash*.2f;
            float mottled = .08f*sinf(ii*1.7f + jj*3.1f) + .06f*sinf(ii*.6f - jj*1.9f + clockT*2);
            c[k] = band ? Rgb(.65f, 1, .7f, al*a) : glyph ? Rgb(.45f, 1, .5f, al*a) : Rgb(.05f + mottled*.3f, .62f + mottled, .3f + mottled, al*a);
        }
        if (broke > 0) {                                         // hancur berkeping-keping
            float g = (bi*4 + 2)*6.2832f/SEG;
            V3 mid = (p[0] + p[2])*.5f, move{cosf(g)*(1.6f + h1)*broke, sinf(g)*(1.6f + h1)*broke, (1.2f + h2*1.6f)*broke - 4.5f*broke*broke};
            V3 ax = Norm({h1, h2, .5f});
            for (int k = 0; k < 4; ++k) {
                V3 o = p[k] - mid; float an = broke*(4 + h2*3);
                p[k] = mid + o*cosf(an) + Cross(ax, o)*sinf(an) + ax*(Dot(ax, o)*(1 - cosf(an))) + move;
                if (p[k].z < ground.z + .02f) p[k].z = ground.z + .02f;
            }
        }
        TriN(fade, p[0], n[0], c[0], p[1], n[1], c[1], p[2], n[2], c[2]); TriN(fade, p[0], n[0], c[0], p[2], n[2], c[2], p[3], n[3], c[3]);
    }
    if (broke > 0) { for (int i = 0; i < 70; ++i) { float g = i*2.4f, sp = .8f + fmodf(i*.37f, 1.6f);
            Spark(ground + V3{cosf(g)*(.9f + sp*broke), sinf(g)*(.9f + sp*broke), fmaxf(.03f, 1.1f + sinf(i*7.1f) + (sp - .6f)*broke - 3*broke*broke)}, .018f, Rgb(.6f,1,.65f,a)); }
        return; }
    uint32_t edge = Rgb(.55f, 1, .6f, a*.85f);
    float r, z; BellProfile(0, r, z); Torus(fade, org + V3{0,0,.02f}, {r*s,0,0}, {0,r*s,0}, .05f, edge, 56, 8);
    BellProfile(.64f, r, z); Torus(fade, org + V3{0,0,z}, {r*s,0,0}, {0,r*s,0}, .022f, edge, 48, 6);
    V3 top = org + V3{0,0,2.45f};
    Torus(fade, top + V3{0,0,.2f}, {.22f,0,0}, {0,0,.22f}, .06f, edge, 24, 10);    // gantungan naga
    Torus(fade, top + V3{0,0,.2f}, {0,.22f,0}, {0,0,.22f}, .06f, edge, 24, 10);
    for (int i = 0; i < 16; ++i) {                                                 // paku lonceng
        float g = i*.3927f; BellProfile(.74f, r, z);
        Sphere(glow, org + V3{cosf(g)*r*s, sinf(g)*r*s, z}, .04f, Rgb(.6f,1,.6f,a*.7f), 8, 6);
    }
    if (waveR > 0) { Ring(wave, waveR*.5f, Rgb(.7f,1,.7f,a*flash), .02f); Soft(glow, wave, .7f, Rgb(.6f,1,.6f,a*flash*.8f)); }
    for (int i = 0; i < 6; ++i) {                                                  // arwah berputar
        float g = clockT*1.4f + i*1.047f;
        for (int k = 0; k < 8; ++k) Spark(org + V3{cosf(g - k*.13f)*1.35f*s, sinf(g - k*.13f)*1.35f*s, 1.1f + .8f*sinf(g*.7f + i)}, .03f*(1 - k/8.f), Rgb(.4f,1,.55f,a*(1 - k/8.f)));
    }
}

// ===== Besi Karatan =====
static uint32_t Rust(float u, float g, float a) {
    float n = sinf(u*31 + sinf(g*5)*2)*sinf(g*7 + u*13) + .5f*sinf(u*97 + g*23);
    if (n > .45f) return Rgb(.55f, .24f, .07f, a);
    if (n < -.5f) return Rgb(.2f, .09f, .05f, a);
    return Rgb(.31f + n*.08f, .27f + n*.03f, .24f, a);
}
static void Spike(V3 base, V3 tip, float r, float a, float blood) {
    V3 dir = Norm(tip - base), u = Norm(Cross(dir, fabsf(dir.z) < .9f ? V3{0,0,1} : V3{1,0,0})), w = Cross(dir, u);
    const int L = 24, S = 16;
    auto rad = [&](float k) { return k < .72f ? r*(1 - .2f*k) : r*.86f*(1 - k)/.28f; };
    for (int i = 0; i < L; ++i) for (int j = 0; j < S; ++j) {
        V3 p[4], n[4]; uint32_t c[4];
        for (int q = 0; q < 4; ++q) {
            float k = (i + (q >= 2))/(float)L, g = (j + (q == 1 || q == 2))*6.2832f/S;
            n[q] = u*cosf(g) + w*sinf(g);
            p[q] = base + (tip - base)*k + n[q]*(rad(k)*(j % 4 == 0 ? 1.18f : 1));
            c[q] = blood > 0 && k > 1 - blood && sinf(g*3 + k*40) > -.3f ? Rgb(.38f, 0, .01f, a) : Rust(k*3, g, a);
        }
        TriN(solid, p[0], n[0], c[0], p[1], n[1], c[1], p[2], n[2], c[2]);
        TriN(solid, p[0], n[0], c[0], p[2], n[2], c[2], p[3], n[3], c[3]);
    }
}
static void Blood(V3 o, V3 dir, float age, float floor, float a);
static void Spikes(V3 ground, float t, float a, float s) {
    float out = Ease((t - .2f)/.1f), spread = Ease((t - .53f)/.14f), sink = Ease((t - .9f)/.1f)*2;
    V3 g = ground - V3{0,0,sink};
    float stain = Ease((t - .25f)/.5f)*1.1f*s;                       // genangan darah
    for (int i = 0; i < 32; ++i) {
        float x = i*.19635f, y = x + .19635f, rx = stain*(1 + .2f*sinf(i*5.3f)), ry = stain*(1 + .2f*sinf((i+1)*5.3f));
        Tri(fade, ground + V3{0,0,.02f}, ground + V3{cosf(x)*rx, sinf(x)*rx, .02f}, ground + V3{cosf(y)*ry, sinf(y)*ry, .02f}, Rgb(.25f, 0, .01f, a*.85f));
    }
    Blood(ground + V3{0,0,1.1f}, camRight, (t - .27f)*cfg.duration, ground.z, a);
    Blood(ground + V3{0,0,1.3f}, camRight*-1.f, (t - .55f)*cfg.duration, ground.z, a);
    float wet = Ease((t - .25f)/.1f)*.55f;
    Spike(g + V3{0,0,-.3f}, g + V3{0,0,-.3f + 3.4f*out}, .11f*s, a, wet);
    for (int i = -1; i <= 1; i += 2) {                               // dua bilah membelah
        V3 side = camRight*(float)i; side.z = 0; side = Norm(side);
        V3 base = g + side*.75f + V3{0,0,-.3f};
        V3 tip = base + (side*(-.95f + 1.5f*spread) + V3{0,0,2.6f})*out;
        Spike(base, tip, .085f*s, a, wet);
    }
    for (int i = 0; i < 7; ++i) { float x = i*.898f; Spike(g + V3{cosf(x)*.8f, sinf(x)*.8f, -.3f}, g + V3{cosf(x)*.95f, sinf(x)*.95f, -.3f + (.7f + .25f*(i%3))*out}, .045f, a, 0); }
    for (int i = 0; i < 40; ++i) { float ph = fmodf(clockT*2 + i*.618f, 1.f), x = i*2.4f;
        if (t > .2f && t < .34f) Spark(ground + V3{cosf(x)*ph*.5f, sinf(x)*ph*.5f, .1f + ph*.6f}, .02f, Rgb(.5f,.35f,.2f,a*(1-ph))); }   // debu tanah
}

static V3 Facing(int slot);
static float posed[8][64*16]; static int posedN[8], posedIds[8][64];
static V3 BoneOf(int slot, int id, V3 other) {      // posisi tulang klon setelah animasi
    for (int i = 0; i < posedN[slot]; ++i) if (posedIds[slot][i] == id) return *(V3*)(posed[slot] + i*16 + 12);
    return other;
}
static void Rotate(float* m, V3 pivot, V3 k, float ang);
static void Shard(V3 c, float r, float ang, uint32_t col);
// ===== Efek tambahan =====
static float BurstAt(int type) {              // saat klon hilang / pecah
    switch (type) { case 0: return .74f; case 2: return .55f; case 4: return 2; case 6: return .76f; case 8: return .85f; case 9: return .7f;
        case 10: return .92f; case 11: return .75f; case 12: return .61f; case 13: return 2; case 14: return .85f; case 15: return .6f; case 16: return .62f; case 17: return 2; case 113: return .7f; case 114: return .5f; default: return 2; }
}
static void Scale(float* m, int n, V3 c, V3 k) {     // regang / gepeng / susut seluruh badan
    for (int i = 0; i < n; ++i) for (int r = 0; r < 4; ++r) {
        V3& v = *(V3*)(m + i*16 + r*4);
        V3 o = r == 3 ? v - c : v; o = {o.x*k.x, o.y*k.y, o.z*k.z};
        v = r == 3 ? o + c : o;
    }
}
static void Warp(const Fx& f, float t, float* m, V3 base, int bones) {
    struct { V3 base; int n; } p{base, bones};
    V3 feet = p.base + V3{0,0,-.95f};
    if (f.type == 8) {
        float k = Ease((t - .25f)/.55f), v = 1 - .92f*Ease((t - .68f)/.17f);
        for (int i = 0; i < p.n; ++i) *(V3*)(m + i*16 + 12) = *(V3*)(m + i*16 + 12) + V3{0,0,k*.9f};
        Scale(m, p.n, p.base + V3{0,0,1.4f}, {(1 - .75f*k)*v, (1 - .75f*k)*v, (1 + .8f*k)*v});
        for (int i = 0; i < p.n; ++i) Rotate(m + i*16, p.base, {0,0,1}, k*k*16);
    }
    if (f.type == 11) { float k = Ease((t - .2f)/.5f) + (t > .6f ? .05f*sinf(f.age*40) : 0); Scale(m, p.n, p.base + V3{0,0,Offset(f)}, {1 + 1.3f*k, 1 + 1.3f*k, 1 + .25f*k}); }
    if (f.type == 14) { float k = Ease((t - .25f)/.55f); Scale(m, p.n, feet, {1 + 1.1f*k, 1 + 1.1f*k, 1 - .94f*k}); }
    if (f.type == 112 && t > .45f) Scale(m, p.n, feet, {1.7f, 1.7f, .07f});
    if (f.type == 10 && t > .82f) for (int i = 0; i < p.n; ++i) *(V3*)(m + i*16 + 12) = *(V3*)(m + i*16 + 12) + V3{(t - .82f)*40, 0, (t - .82f)*12};
}
static void Extra(const Fx& f, float t, float a, float s, V3 g) {
    V3 p = f.pos;
    if (f.type == 8) {                                   // lubang hitam
        V3 c = p + V3{0,0,2.3f}; float r = .55f*s*Ease(t/.25f)*Ease((1 - t)*8);
        Sphere(solid, c, r, Rgb(0,0,0,a), 24, 16);
        for (int i = 0; i < 5; ++i) Ring(c + V3{0,0,(i - 2)*.02f}, r*(1.4f + i*.3f), Rgb(.7f - i*.08f, .25f, 1, a*(.9f - i*.14f)), .03f, clockT*(3 + i));
        for (int i = 0; i < 90; ++i) { float ph = fmodf(clockT*.7f + i*.618f, 1.f), q = i*2.4f + ph*7, d = (1 - ph)*2.6f;
            Spark(c + V3{cosf(q)*d, sinf(q)*d, sinf(i*3.1f)*d*.3f}, .018f, Rgb(.75f,.5f,1,a*ph)); }
        Soft(glow, c, r*4, Rgb(.45f,.1f,.9f,a*.45f));
    }
    if (f.type == 9) {                                   // petir hukuman
        V3 sky = p + V3{0,0,12};
        if (t > .18f && t < .55f && sinf(f.age*47) > -.4f) {
            for (int i = 0; i < 4; ++i) Bolt(sky + V3{sinf(i*2.f)*2, cosf(i*3.f)*2, 0}, p + V3{0,0,.4f}, Rgb(.75f,.85f,1,a), i*9.f);
            Tube(glow, sky, p, .09f, Rgb(.6f,.75f,1,a*.6f)); Soft(glow, p, 2.6f, Rgb(.7f,.8f,1,a*.55f));
        }
        for (int i = 0; i < 7; ++i) Soft(fade, sky + V3{cosf(i*.9f)*1.6f, sinf(i*.9f)*1.6f, sinf(clockT + i)*.2f}, 1.5f, Rgb(.08f,.08f,.14f,a*.75f));
        if (t > .2f) Ring(g + V3{0,0,.04f}, (t - .2f)*5, Rgb(.7f,.85f,1,a*fmaxf(0, 1 - (t - .2f)*3)), .03f);
    }
    if (f.type == 10) {                                  // UFO
        V3 u = p + V3{0,0,6.2f}; if (t > .82f) u = u + V3{(t - .82f)*40, 0, (t - .82f)*12};
        u.x += (1 - Ease(t/.25f))*-10;
        Surface(solid, 40, 6, Rgb(.62f,.68f,.76f,a), [&](int i, int j, V3& v, V3& n) {
            static const float R[] = {.25f, 1.1f, 1.7f, 1.75f, 1.2f, .55f, .1f}, Z[] = {-.32f, -.24f, -.06f, .04f, .18f, .3f, .32f};
            float q = i*.15708f; v = u + V3{cosf(q)*R[j]*s, sinf(q)*R[j]*s, Z[j]}; n = Norm({cosf(q)*.4f, sinf(q)*.4f, j < 3 ? -1.f : 1.f}); });
        Sphere(glow, u + V3{0,0,.34f}, .55f*s, Rgb(.35f,.9f,1,a*.45f), 20, 12);
        for (int i = 0; i < 12; ++i) { float q = i*.5236f + clockT*3; Sphere(glow, u + V3{cosf(q)*1.6f*s, sinf(q)*1.6f*s, -.08f}, .07f, i & 1 ? Rgb(1,.9f,.3f,a) : Rgb(.3f,1,.5f,a), 8, 6); }
        if (t > .25f && t < .82f) { Cone(glow, g, u + V3{0,0,-.3f}, 1.2f*s, .3f, Rgb(.45f,1,.7f,a*.16f), 32);
            for (int i = 0; i < 6; ++i) { float ph = fmodf(clockT*.8f + i/6.f, 1.f); Ring(g + V3{0,0,ph*5.8f}, (1.2f - .9f*ph)*s, Rgb(.6f,1,.8f,a*(1 - ph)), .02f); } }
    }
    if (f.type == 11 && t >= .75f) {                     // balon meletus: konfeti
        float q = (t - .75f)*cfg.duration; V3 c = p + V3{0,0,1.6f};
        for (int i = 0; i < 160; ++i) {
            float r1 = sinf(i*12.9f), r2 = sinf(i*39.3f), r3 = sinf(i*7.7f);
            V3 x = c + V3{r1*3*q/(1 + q), r2*3*q/(1 + q), r3*2.2f*q - 1.3f*q*q};
            if (x.z < g.z + .03f) x.z = g.z + .03f;
            float cr, cg, cb; ImGui::ColorConvertHSVtoRGB(fmodf(i*.137f, 1.f), .9f, 1, cr, cg, cb);
            Shard(x, .045f, q*7*r1 + i, Rgb(cr, cg, cb, a));
        }
        if (q < .15f) Soft(glow, c, 2.5f, Rgb(1,1,1,a*(1 - q/.15f)));
    }
    if (f.type == 112) {                                  // tangan raksasa menggeprek
        float fall = Ease((t - .25f)/.2f), rise = Ease((t - .72f)/.2f);
        V3 c = g + V3{0,0,.4f + 7*(1 - fall*fall) + 8*rise};
        uint32_t skin = Rgb(.93f,.68f,.52f,a);
        auto part = [&](V3 x, V3 y, float r0, float r1) { Cone(solid, x, y, r0*s, r1*s, skin, 16); Sphere(solid, y, r1*s, skin, 14, 10); Sphere(solid, x, r0*s, skin, 14, 10); };
        for (int i = 0; i < 4; ++i) { float o = (i - 1.5f)*.46f; part(c + V3{o*s, 0, 0}, c + V3{o*1.15f*s, 1.35f*s - fabsf(o)*.3f, -.05f}, .28f, .2f); part(c + V3{o*.5f*s, -.7f*s, .05f}, c + V3{o*s, 0, 0}, .34f, .3f); }
        part(c + V3{-.7f*s, -.6f*s, 0}, c + V3{-1.45f*s, .3f*s, -.05f}, .34f, .22f);
        part(c + V3{0, -.7f*s, .1f}, c + V3{0, -1.3f*s, 3.2f}, .55f, .48f);
        if (t > .45f && t < .75f) for (int i = 0; i < 26; ++i) { float q = i*.2417f, d = .8f + (t - .45f)*7; Soft(fade, g + V3{cosf(q)*d, sinf(q)*d, .2f}, .4f, Rgb(.6f,.52f,.4f,a*fmaxf(0, 1 - (t - .45f)*3.3f))); }
    }
    if (f.type == 113 && t < .7f) {                       // patung es
        float grow = Ease((t - .08f)/.3f);
        for (int i = 0; i < 18; ++i) {
            float q = i*.698f, rr = .35f + .25f*(i % 3)*.5f, hh = (.5f + fmodf(i*.37f, 1.4f))*grow*s;
            V3 base = g + V3{cosf(q)*rr, sinf(q)*rr, 0}, tip = base + V3{cosf(q)*.18f, sinf(q)*.18f, hh};
            Cone(fade, base, tip, .15f*s, .004f, Rgb(.6f,.88f,1,a*.42f), 6); Tube(glow, base, tip, .006f, Rgb(.8f,.95f,1,a*.6f), 3);
        }
        Sphere(fade, p, .85f*grow*s, Rgb(.7f,.92f,1,a*.18f), 9, 6);
        for (int i = 0; i < 30; ++i) { float ph = fmodf(clockT*.25f + i*.618f, 1.f); Spark(p + V3{sinf(i*2.4f)*1.3f, cosf(i*5.1f)*1.3f, 1.6f - ph*2.5f}, .012f, Rgb(1,1,1,a*.8f)); }
    }
    if (f.type == 114) {                                  // guillotine hantu
        float fall = Ease((t - .32f)/.18f); fall *= fall;
        uint32_t wood = Rgb(.2f,.11f,.06f,a);
        for (int i = -1; i <= 1; i += 2) Tube(solid, g + V3{i*.85f*s,0,0}, g + V3{i*.85f*s,0,4.3f}, .09f, wood, 8);
        Tube(solid, g + V3{-.95f*s,0,4.3f}, g + V3{.95f*s,0,4.3f}, .1f, wood, 8);
        float z = 3.7f - 3.3f*fall;
        V3 a0 = g + V3{-.75f*s,0,z + .7f}, a1 = g + V3{.75f*s,0,z + .7f}, b1 = g + V3{.75f*s,0,z + .2f}, b0 = g + V3{-.75f*s,0,z - .25f};
        Quad(solid, a0, a1, b1, b0, Rgb(.7f,.75f,.82f,a)); Tube(glow, b0, b1, .02f, Rgb(.6f,.9f,1,a));
        if (t > .5f) for (int i = 0; i < 5; ++i) {       // arwah keluar
            float q = (t - .5f)*cfg.duration, g2 = i*1.26f + q*3;
            for (int k = 0; k < 10; ++k) Spark(p + V3{cosf(g2 - k*.2f)*(.3f + q*.5f), sinf(g2 - k*.2f)*(.3f + q*.5f), q*1.6f - k*.09f}, .05f*(1 - k/10.f), Rgb(.55f,.85f,1,a*(1 - k/10.f)));
        }
    }
}

// ===== Darah: semburan, tetesan memanjang, genangan =====
static void Blood(V3 o, V3 dir, float age, float floor, float a) {
    if (age < 0) return;
    for (int i = 0; i < 90; ++i) {
        float r1 = sinf(i*12.9f), r2 = sinf(i*39.3f), r3 = fabsf(sinf(i*7.7f)), born = fmodf(i*.0137f, .35f), q = age - born;
        if (q < 0) continue;
        V3 v = dir*(1.2f + 2.4f*r3) + V3{r1*.9f, r2*.9f, .6f + r3*1.8f};
        float zq = o.z + v.z*q - 4.9f*q*q;
        V3 x = o + V3{v.x*q, v.y*q, v.z*q - 4.9f*q*q};
        float size = .014f + .022f*fabsf(r2);
        if (zq > floor + .03f) Cone(solid, x, x - Norm(v + V3{0,0,-9.8f*q})*(size*5), size, .002f, Rgb(.5f, 0, .015f, a), 7);
        else {                                             // sudah jatuh: bercak di lantai
            float land = (v.z + sqrtf(v.z*v.z + 19.6f*(o.z - floor))) / 9.8f;
            V3 m{o.x + v.x*land, o.y + v.y*land, floor + .025f + i*.00012f};
            float grow = size*(2.5f + fminf(2.f, (q - land)*6));
            for (int k = 0; k < 10; ++k) { float g = k*.6283f, h = g + .6283f, w1 = 1 + .4f*sinf(i + k*3.f), w2 = 1 + .4f*sinf(i + (k+1)%10*3.f);
                Tri(fade, m, m + V3{cosf(g)*grow*w1, sinf(g)*grow*w1, 0}, m + V3{cosf(h)*grow*w2, sinf(h)*grow*w2, 0}, Rgb(.32f, 0, .008f, a*.95f)); }
        }
    }
}

// ===== Malaikat Pencabut Nyawa 3D =====
static float SwingAngle(float t) { return -1.9f - .5f*Ease((t - .3f)/.18f) + 4.6f*Ease((t - .5f)/.1f); }
static void Reaper(V3 p, float t, float a, float s, V3 fw) {    // fw: arah wajah (ke pemain)
    float show = Ease((t - .08f)/.18f)*(1 - Ease((t - .86f)/.12f));
    if (show <= 0) return;
    V3 up{0,0,1}, e1 = Cross(fw, up);
    V3 o = p - fw*(1.75f*s) + V3{0,0,.15f + .1f*sinf(clockT*2.2f) - 1.6f*(1 - show)};
    uint32_t robe = Rgb(.075f,.035f,.115f,a*show), inner = Rgb(.012f,0,.02f,a*show), trim = Rgb(.45f,.18f,.7f,a*show), bone = Rgb(.86f,.82f,.7f,a*show);
    auto Robe = [&](float g, float v, float grow) {                  // jubah berlipat, ujung compang-camping
        float r = (.62f - .4f*v + .13f*sinf(v*3.14f)*(v > .6f))*s*grow;
        r *= 1 + (.2f*(1 - v) + .04f)*sinf(g*9 + v*4 + clockT*2);
        float z = -1.05f + v*2.f; if (v < .01f) z += .28f*sinf(g*7 + 1) + .12f*sinf(g*13 + clockT*3);
        return o + e1*(cosf(g)*r) + fw*(sinf(g)*r*.62f - (1 - v)*.22f) + V3{0,0,z*s};
    };
    Surface(solid, 56, 14, robe, [&](int i, int j, V3& v, V3& n) {
        float g = i*.11220f, h = j/14.f; v = Robe(g, h, 1); n = Norm(Cross(Robe(g + .05f, h, 1) - v, Robe(g, h + .03f, 1) - v)); });
    for (int k = 0; k < 4; ++k) { float g = 1.15f + k*.28f; V3 prev = Robe(g, .02f, 1.02f);   // jahitan ungu
        for (int i = 1; i <= 14; ++i) { V3 x = Robe(g, i/15.f, 1.03f); Tube(solid, prev, x, .011f, trim, 5); prev = x; } }
    V3 head = o + V3{0,0,1.2f*s} + fw*.05f;
    Surface(solid, 36, 18, robe, [&](int i, int j, V3& v, V3& n) {     // tudung terbuka di depan
        float g = 2.45f + i*(4.52f/36), w = -1.2f + j*(2.7f/18);       // g=pi/2 adalah depan
        n = Norm(e1*(cosf(g)*cosf(w)) + fw*(sinf(g)*cosf(w)) + up*sinf(w));
        float peak = w > .9f ? (w - .9f)*.3f : 0; v = head + n*((.33f + peak)*s); });
    Sphere(solid, head - fw*.06f, .25f*s, inner, 18, 12);
    V3 face = head + fw*(.14f*s);
    Sphere(solid, face + V3{0,0,.02f}, .17f*s, bone, 20, 14);
    Sphere(solid, face + fw*.06f + V3{0,0,-.13f*s}, .095f*s, bone, 16, 10);
    for (int e = -1; e <= 1; e += 2) { V3 eye = face + fw*(.145f*s) + e1*(.062f*e*s) + V3{0,0,.035f*s};
        Sphere(solid, eye, .048f*s, inner, 10, 8); Spark(eye + fw*.04f, .022f, Rgb(.85f,.35f,1,a*show)); }
    Cone(solid, face + fw*(.17f*s) + V3{0,0,-.035f*s}, face + fw*(.16f*s) + V3{0,0,.0f}, .025f*s, .004f, inner, 6);
    for (int i = -3; i <= 3; ++i) { V3 q = face + fw*((.15f - .006f*i*i)*s) + e1*(.022f*i*s) + V3{0,0,-.11f*s};
        Cone(solid, q, q + V3{0,0,-.05f*s}, .011f*s, .007f, bone, 6); }
    float ang = SwingAngle(t); V3 H = fw*cosf(ang) + e1*sinf(ang), pivot = p - fw*(1.45f*s) + V3{0,0,.35f};
    V3 hands[2] = {pivot + H*.12f, pivot - H*.33f};
    for (int k = 0; k < 2; ++k) {                                     // lengan jubah dan jari tulang
        float side = k ? -1.f : 1.f;
        V3 sh = o + e1*(.3f*side*s) + V3{0,0,.72f*s}, el = (sh + hands[k])*.5f + e1*(.22f*side) + V3{0,0,-.18f};
        Cone(solid, sh, el, .15f*s, .11f*s, robe, 16); Sphere(solid, el, .11f*s, robe, 12, 8);
        V3 cuff = el + (hands[k] - el)*.65f; Cone(solid, el, cuff, .11f*s, .14f*s, robe, 16);
        Cone(solid, cuff, hands[k], .035f, .028f, bone, 8); Sphere(solid, hands[k], .06f*s, bone, 10, 8);
        for (int i = 0; i < 4; ++i) { V3 prev = hands[k] + H*((i - 1.5f)*.035f);
            for (int j = 1; j <= 3; ++j) { V3 x = hands[k] + H*((i - 1.5f)*.045f) + fw*(cosf(j*1.25f)*.085f) + V3{0,0,sinf(j*1.25f)*.085f};
                Cone(solid, prev, x, .017f, .012f, bone, 6); prev = x; } }
    }
    for (int i = 0; i < 40; ++i) { float ph = fmodf(clockT*.45f + i*.618f, 1.f), g = i*2.4f;   // asap jiwa
        V3 x = o + e1*(cosf(g)*(.45f + ph*.3f)) + fw*(sinf(g)*.4f) + V3{0,0,-1.f + ph*.8f};
        Soft(fade, x, .2f + ph*.2f, Rgb(.09f,.02f,.15f,a*show*.55f*(1 - ph))); if (i % 4 == 0) Spark(x, .014f, Rgb(.75f,.35f,1,a*show*(1 - ph))); }
}

// ===== Hujan Pedang =====
static void Sword(V3 tip, V3 dir, float len, float a, uint32_t aura) {
    V3 u = Norm(Cross(dir, fabsf(dir.z) < .9f ? V3{0,0,1} : V3{1,0,0})), w = Cross(dir, u);
    float W = len*.055f, T = len*.016f;
    V3 hilt = tip - dir*(len*.76f), mid = tip - dir*(len*.13f);
    V3 ring0[4] = {hilt + u*W, hilt + w*T, hilt - u*W, hilt - w*T}, ring1[4] = {mid + u*(W*.85f), mid + w*T, mid - u*(W*.85f), mid - w*T};
    for (int i = 0; i < 4; ++i) { int j = (i + 1) % 4; uint32_t c = (i & 1) ? Rgb(.93f,.96f,1,a) : Rgb(.45f,.5f,.62f,a);
        Quad(solid, ring0[i], ring0[j], ring1[j], ring1[i], c); Tri(solid, ring1[i], ring1[j], tip, c); }
    Tube(glow, hilt, tip - dir*(len*.05f), T*1.25f, aura, 5);
    uint32_t gold = Rgb(.95f,.72f,.22f,a);
    Cone(solid, hilt, hilt + u*(W*3.2f) + dir*(len*.045f), len*.022f, len*.008f, gold, 10);
    Cone(solid, hilt, hilt - u*(W*3.2f) + dir*(len*.045f), len*.022f, len*.008f, gold, 10);
    Sphere(solid, hilt, len*.03f, aura | 0xFF000000, 10, 8);
    V3 end = hilt - dir*(len*.2f);
    Cone(solid, hilt, end, len*.018f, len*.016f, Rgb(.2f,.08f,.06f,a), 10);
    for (int i = 1; i < 5; ++i) Torus(solid, hilt - dir*(len*.038f*i), u*(len*.019f), w*(len*.019f), len*.004f, gold, 10, 5);
    Sphere(solid, end, len*.03f, gold, 10, 8);
}
static void SwordRain(const Fx& f, V3 g, float t, float a, float s) {
    V3 body = f.pos; body.z = g.z + 1.f + Offset(f);
    float boom = (t - .74f)*cfg.duration;
    for (int i = 0; i < 16; ++i) {
        float q = i*.3927f, hit = .34f + i*.019f, in = Ease((t - .02f - i*.006f)/.16f);
        V3 home = body + V3{cosf(q + clockT*2.5f)*1.9f*s, sinf(q + clockT*2.5f)*1.9f*s, .5f + .45f*sinf(i*2.1f + clockT*3)};
        home.z += 5*(1 - in);
        V3 target = body + V3{0, 0, .45f*sinf(i*5.7f)}, dir = Norm(target - home);
        float k = (t - hit)/.045f; k = k < 0 ? 0 : k > 1 ? 1 : k;
        V3 stuck = target + dir*.38f, tip = home + (stuck - home)*(k*k);
        uint32_t col = i & 1 ? Rgb(.3f,.75f,1,a*.7f) : Rgb(1,.3f,.15f,a*.7f);
        if (boom > 0) { V3 out = dir*-1.f; tip = stuck + out*(boom*4.5f) + V3{0,0,boom*(1.5f + .2f*i) - 5*boom*boom}; if (tip.z < g.z + .1f) tip.z = g.z + .1f; }
        Sword(tip, dir, 1.25f*s, a, col);
        if (k > 0 && k < 1) Tube(glow, home, tip, .025f, col, 4);                      // jejak lesatan
        if (boom <= 0 && k >= 1 && i % 3 == 0) Blood(target, dir, (t - hit - .045f)*cfg.duration, g.z, a);
    }
    float drop = (t - .62f)/.11f; drop = drop < 0 ? 0 : drop > 1 ? 1 : drop;          // pedang raksasa
    if (t > .5f) {
        V3 tip{f.pos.x, f.pos.y, g.z + 9 - 9.45f*drop*drop};
        Sword(tip, {0,0,-1}, 4.6f*s, a*Ease((t - .5f)/.08f), Rgb(1,.82f,.25f,a*.85f));
        Soft(glow, tip + V3{0,0,2.6f}, 1.7f*s, Rgb(1,.7f,.15f,a*.3f));
    }
    if (boom > 0) {
        float fd = fmaxf(0, 1 - boom/.8f);
        for (int i = 0; i < 3; ++i) { float r = boom*(8 - i*2) - i*.2f; if (r > 0) Ring(g + V3{0,0,.06f}, r, Rgb(1,.8f - i*.2f,.2f,a*fd), .08f*fd); }
        for (int i = 0; i < 12; ++i) { float q = i*.5236f; Tube(glow, g + V3{0,0,.05f}, g + V3{cosf(q)*2.2f, sinf(q)*2.2f, .05f}, .05f*fd, Rgb(1,.55f,.05f,a*fd), 4); }
        Soft(glow, body, 2 + boom*7, Rgb(1,.9f,.6f,a*fmaxf(0, 1 - boom*4)));
    }
    Ring(g + V3{0,0,.05f}, 1.9f*s*Ease(t/.2f), Rgb(1,.75f,.2f,a*.8f), .025f, clockT*2);
    for (int i = 0; i < 24; ++i) { float q = i*.2618f - clockT; V3 x = g + V3{cosf(q)*1.55f*s, sinf(q)*1.55f*s, .06f}; Tube(glow, x, x + V3{cosf(q)*.3f, sinf(q)*.3f, 0}, .012f, Rgb(1,.75f,.2f,a*Ease(t/.2f)), 3); }
}

// ===== Sabit 3D: gagang kayu berukir dan bilah baja melengkung =====
static void Scythe(V3 p, float t, float a, float s, V3 e2) {
    float show = Ease((t - .22f)/.12f)*(1 - Ease((t - .72f)/.1f));
    if (show <= 0) return;
    V3 e1 = Cross(e2, {0,0,1});
    V3 pivot = p - e2*(1.45f*s) + V3{0,0,.35f};
    float ang = SwingAngle(t);
    auto H = [&](float q) { return e2*cosf(q) + e1*sinf(q); };          // q=0 : mengenai korban
    V3 grip = pivot - H(ang)*.45f, head = pivot + H(ang)*(1.25f*s);
    uint32_t wood = Rgb(.24f,.13f,.07f,a*show), bone = Rgb(.85f,.8f,.68f,a*show), gold = Rgb(.8f,.6f,.22f,a*show);
    Cone(solid, grip, head, .045f, .06f, wood, 16);
    for (int i = 0; i < 7; ++i) { V3 x = grip + (head - grip)*(.08f + i*.135f); Torus(solid, x, camRight*.062f, {0,0,.062f}, .012f, gold, 14, 6); }
    Sphere(solid, head, .13f*s, bone, 18, 12);
    for (int e = -1; e <= 1; e += 2) Sphere(solid, head + H(ang)*(.1f*s) + V3{0,0,.02f} + Cross({0,0,1}, H(ang))*(.05f*e), .033f*s, Rgb(.7f,.2f,1,a*show), 8, 6);
    V3 fwd = Cross({0,0,1}, H(ang)) * -1.f; if (Dot(fwd, H(ang + .2f) - H(ang)) < 0) fwd = fwd*-1.f;
    V3 ps{}, pe{}, pm{};
    for (int i = 0; i <= 28; ++i) {                        // bilah: punggung tebal, mata tajam
        float k = i/28.f;
        V3 spine = head + fwd*(k*1.25f*s) - H(ang)*(k*k*.75f*s);
        float w = (.34f*(1 - k*k) + .004f)*s;
        V3 edge = spine - H(ang)*w, ridge = (spine + edge)*.5f + V3{0,0,.035f*(1 - k)};
        if (i) {
            Quad(solid, ps, spine, ridge, pm, Rgb(.34f,.36f,.44f,a*show)); Quad(solid, pm, ridge, edge, pe, Rgb(.82f,.86f,.93f,a*show));
            V3 dn{0,0,.022f};
            Quad(solid, ps - dn, spine - dn, edge, pe, Rgb(.4f,.42f,.5f,a*show));
            Tube(glow, pe, edge, .011f, Rgb(.75f,.45f,1,a*show), 5);
        }
        ps = spine; pe = edge; pm = ridge;
    }
    if (t > .5f && t < .63f) for (int i = 1; i <= 8; ++i) {       // jejak tebasan
        float q0 = ang - i*.12f, q1 = q0 + .12f;
        Quad(glow, pivot + H(q0)*(.9f*s), pivot + H(q0)*(1.5f*s), pivot + H(q1)*(1.5f*s), pivot + H(q1)*(.9f*s), Rgb(.7f,.4f,1,a*.3f*(1 - i/9.f)));
    }
}

// ===== Tentakel Kraken =====
static void Kraken(const Fx& f, V3 g, float t, float a, float s) {
    float rise = Ease((t - .05f)/.3f)*(1 - Ease((t - .9f)/.1f)), wrap = Ease((t - .25f)/.3f);
    V3 center = f.pos; center.z = g.z + .95f + Offset(f);
    for (int i = 0; i < 44; ++i) { float q = i*2.4f, r = 1.6f*s*sqrtf((i + .5f)/44.f);       // kolam jurang
        Soft(fade, g + V3{cosf(q + clockT)*r, sinf(q + clockT)*r, .05f}, .48f, Rgb(.02f, .01f + .05f*(i % 3 == 0), .09f, a*.85f)); }
    for (int i = 0; i < 3; ++i) Ring(g + V3{0,0,.07f}, (.6f + i*.45f)*s, Rgb(.1f,.9f,.8f,a*.5f), .018f, clockT*(i & 1 ? 2 : -2));
    for (int n = 0; n < 6; ++n) {
        float base = n*1.0472f + .5f;
        V3 prev = g; float pr = 0;
        for (int i = 0; i <= 26; ++i) {
            float k = i/26.f, q = base + wrap*k*k*4.2f + sinf(clockT*2.5f + n + k*4)*.22f*(1 - wrap*.6f);
            float rad = (1.35f*(1 - k) + (.27f + .9f*(1 - wrap))*k)*s;
            float z = k*(1.1f + .25f*(n % 3))*rise + sinf(k*3.1416f)*.45f*rise + wrap*k*Offset(f);
            V3 x = g + V3{cosf(q)*rad, sinf(q)*rad, z > 0 ? z : 0};
            float r = (.19f*(1 - k) + .022f)*s;
            if (i) {
                Cone(solid, prev, x, pr, r, Rgb(.22f + .25f*k, .06f + .1f*(n & 1), .34f + .2f*k, a), 12);
                Sphere(solid, x, r, Rgb(.22f + .25f*k, .06f + .1f*(n & 1), .34f + .2f*k, a), 8, 4);
                if (i % 2) { V3 in = Norm(center - x); Torus(solid, x + in*r, Norm(Cross(in, {0,0,1}))*(r*.42f), {0,0,r*.42f}, r*.15f, Rgb(.95f,.55f,.7f,a), 10, 5); }
            }
            prev = x; pr = r;
        }
        Spark(prev, .03f, Rgb(.3f,1,.9f,a));
    }
    for (int i = 0; i < 30; ++i) { float ph = fmodf(clockT*.6f + i*.618f, 1.f), q = i*2.4f;
        Spark(g + V3{cosf(q)*1.1f*s, sinf(q)*1.1f*s, ph*2}, .014f, Rgb(.35f,1,.9f,a*(1 - ph))); }
}

// ===== Rahang Neraka: dua rahang raksasa keluar dari tanah lalu mencaplok =====
static void Jaws(const Fx& f, V3 g, float t, float a, float s) {
    float rise = Ease((t - .1f)/.25f), close = Ease((t - .53f)/.09f), sink = Ease((t - .78f)/.17f);
    V3 X{1,0,0}, Y{0,1,0}, Z{0,0,1}, o = g + V3{0,0,.08f - 2.6f*sink};
    float R = 1.55f*s*(.35f + .65f*rise);
    for (int i = 0; i < 40; ++i) { float q = i*2.4f, r = 2.1f*s*sqrtf((i + .5f)/40.f)*rise;      // kawah
        Soft(fade, g + V3{cosf(q)*r, sinf(q)*r, .05f}, .55f, Rgb(.16f,.01f,0,a*.85f)); }
    for (int e = -1; e <= 1; e += 2) {
        float ang = (.12f + .88f*close - (close < 1 ? .05f*sinf(clockT*9)*(1 - close) : 0))*1.5708f;
        V3 D = Y*(cosf(ang)*e) + Z*sinf(ang), N = Y*(sinf(ang)*e) - Z*cosf(ang);
        auto P = [&](float q, float w, float k) { return o + (X*(cosf(q)*cosf(w)) + D*(sinf(q)*cosf(w)) + N*(sinf(w)*.62f))*(R*k); };
        Surface(solid, 32, 10, Rgb(.17f,.07f,.07f,a), [&](int i, int j, V3& v, V3& n) {           // kulit luar bersisik
            float q = i*.098175f, w = j*.14137f, bump = 1 + ((i + j) % 2)*.045f;
            v = P(q, w, bump); n = Norm(v - o); });
        Surface(solid, 32, 10, Rgb(.55f,.03f,.06f,a), [&](int i, int j, V3& v, V3& n) {           // bagian dalam mulut
            float q = i*.098175f, w = j*.14137f; v = P(q, w, .9f); n = Norm(o - v); });
        for (int i = 0; i <= 18; ++i) {                                                           // gusi dan taring
            float q = .08f + i*.1657f;
            V3 root = P(q, 0, .97f), inward = Norm(o - root);
            float len = (i % 3 == 0 ? .52f : .3f)*s*(.4f + .6f*rise);
            V3 mid = root - N*(len*.62f) + inward*(len*.08f), tip = root - N*len + inward*(len*.32f);
            Cone(solid, root, mid, .085f*s, .05f*s, Rgb(.93f,.87f,.68f,a), 10);
            Cone(solid, mid, tip, .05f*s, .002f, Rgb(.98f,.95f,.85f,a), 10);
            Sphere(solid, root, .1f*s, Rgb(.4f,.02f,.05f,a), 10, 7);
            if (i) Tube(solid, P(q - .1657f, 0, 1), P(q, 0, 1), .075f*s, Rgb(.3f,.03f,.04f,a), 8);
        }
        for (int k = -1; k <= 1; k += 2) { V3 eye = P(1.5708f + k*.42f, .62f, 1.06f);
            Sphere(solid, eye, .14f*s, Rgb(1,.75f,.05f,a), 14, 10); Sphere(solid, eye + Norm(eye - o)*(.11f*s), .055f*s, Rgb(0,0,0,a), 8, 6);
            Soft(glow, eye, .42f*s, Rgb(1,.45f,0,a*.5f)); }
    }
    if (t < .55f) for (int i = 0; i < 24; ++i) { float ph = fmodf(clockT*.8f + i*.618f, 1.f), q = i*2.4f;
        Spark(g + V3{cosf(q)*R*.75f, sinf(q)*R*.75f, ph*1.6f}, .018f, Rgb(1,.35f,.02f,a*(1 - ph))); }
    Blood(g + V3{0,0,1.5f}, camRight, (t - .61f)*cfg.duration, g.z, a);
    Blood(g + V3{0,0,1.3f}, camRight*-1.f, (t - .63f)*cfg.duration, g.z, a);
    if (t > .61f && t < .75f) Ring(g + V3{0,0,.1f}, 1.6f + (t - .61f)*14, Rgb(.9f,.1f,.05f,a*(.75f - t)*7), .05f);
}

// ===== Es Beku, Meleleh Lava, Kupu-Kupu Jiwa =====
static void NewFx(const Fx& f, float t, float a, V3 g) {
    int slot = (int)(&f - fxs);
    V3 p = f.pos;
    if (f.type == 13) {
        float ice = Ease((t - .12f)/.3f), gone = Ease((t - .68f)/.18f);
        for (int i = 0; i < posedN[slot]; ++i) {                  // kristal menempel di kulit
            V3 b = *(V3*)(posed[slot] + i*16 + 12);
            V3 d = Norm(V3{sinf(i*12.9f), sinf(i*39.3f), sinf(i*7.7f)*.6f});
            float len = (.08f + .1f*fabsf(sinf(i*5.f)))*ice*(1 - gone);
            if (len > .004f) { Cone(fade, b, b + d*len, .045f*ice, .002f, Rgb(.72f,.92f,1,a*.6f), 7); Spark(b + d*len, .006f, Rgb(1,1,1,a)); }
            if (i % 3 == 0) Soft(glow, b, .2f, Rgb(.35f,.7f,1,a*.14f*ice*(1 - gone)));
            if (t > .68f) for (int j = 0; j < 4; ++j) { float q = (t - .68f)*cfg.duration, r1 = sinf(i*12.9f + j*7.f), r2 = sinf(i*39.f + j*3.f);
                V3 x = b + V3{r1*2.f*q, r2*2.f*q, (1.2f + r1)*q - 4.5f*q*q}; if (x.z < g.z + .03f) x.z = g.z + .03f;
                Cone(fade, x, x + Norm(V3{r2, r1, .4f})*(.1f + .06f*fabsf(r1)), .028f, .001f, Rgb(.78f,.94f,1,a*.85f), 4); }
            if (gone > 0) for (int j = 0; j < 5; ++j) { float q = (t - .68f)*cfg.duration;        // luluh jadi salju halus
                V3 x = b + V3{sinf(i + j*2.4f)*q*.6f, cosf(i*2.f + j)*q*.6f, sinf(j*4.f + i)*.2f - q*q*.7f};
                if (x.z < g.z + .02f) x.z = g.z + .02f; Spark(x, .012f, Rgb(.85f,.96f,1,a)); }
        }
        for (int i = 0; i < 30; ++i) { float q = i*2.4f + clockT*.3f, r = (.25f + fmodf(i*.37f, 1.f))*(ice + gone*.8f);
            Soft(fade, g + V3{cosf(q)*r, sinf(q)*r, .08f + .08f*sinf(clockT + i)}, .36f, Rgb(.75f,.9f,1,a*.3f)); }
        Ring(g + V3{0,0,.04f}, 1.2f*ice, Rgb(.7f,.9f,1,a), .02f);
    }
    if (f.type == 14) {
        float melt = Ease((t - .25f)/.55f);
        for (int i = 0; i < 46; ++i) { float q = i*2.4f, r = 1.25f*sqrtf((i + .5f)/46.f)*(.25f + .75f*melt);
            Soft(fade, g + V3{cosf(q)*r, sinf(q)*r, .04f + i*.0002f}, .36f, Rgb(.9f, .2f + .25f*(i % 4)/4.f, 0, a*.85f*melt)); }
        for (int i = 0; i < posedN[slot]; i += 2) { V3 b = *(V3*)(posed[slot] + i*16 + 12);
            float ph = fmodf(clockT*1.5f + i*.31f, 1.f), z = b.z - (b.z - g.z)*ph*ph;          // tetesan lava
            if (melt > 0 && melt < 1) { Sphere(glow, {b.x, b.y, z}, .025f, Rgb(1,.55f,.05f,a), 8, 5); Soft(glow, b, .22f, Rgb(1,.35f,0,a*.2f)); } }
        for (int i = 0; i < 14; ++i) { float ph = fmodf(clockT*.8f + i*.618f, 1.f), q = i*2.4f, r = melt*(.2f + fmodf(i*.29f, .9f));
            V3 x = g + V3{cosf(q)*r, sinf(q)*r, .05f};
            if (melt > .2f) { Sphere(glow, x, .06f*sinf(ph*3.1416f), Rgb(1,.6f,.1f,a*.8f), 10, 7); Spark(x + V3{0,0,ph*1.3f}, .012f, Rgb(1,.5f,.1f,a*(1 - ph))); } }
        Soft(glow, g + V3{0,0,.3f}, 1.7f*melt, Rgb(1,.3f,0,a*.25f));
    }
    if (f.type == 15) {
        float q = (t - .42f)*cfg.duration;
        for (int i = 0; i < 70; ++i) {
            float born = fmodf(i*.0131f, .5f), age = q - born;
            if (age < 0) continue;
            V3 src = posedN[slot] ? *(V3*)(posed[slot] + (i % posedN[slot])*16 + 12) : p;
            float ang = i*2.4f + age*1.6f, r = age*(.35f + fmodf(i*.17f, .5f));
            V3 c = src + V3{cosf(ang)*r, sinf(ang)*r, age*(.5f + fmodf(i*.23f, .7f)) + .08f*sinf(age*7 + i)};
            float flap = sinf(clockT*17 + i), fa = a*fminf(1, age*5);
            V3 side{-sinf(ang), cosf(ang), 0}, fwd{cosf(ang), sinf(ang), 0};
            uint32_t col = Hue(.52f + fmodf(i*.019f, .38f), fa);
            for (int e = -1; e <= 1; e += 2) {                    // sayap atas dan bawah
                V3 out = side*(e*.085f*cosf(flap*1.1f)) + V3{0,0,.065f*flap};
                Tri(fade, c, c + out + fwd*.06f, c + out*.9f - fwd*.005f, col);
                Tri(fade, c, c + out*.65f - fwd*.065f, c + out*.25f - fwd*.045f, col);
            }
            Tube(solid, c - fwd*.035f, c + fwd*.04f, .006f, Rgb(.1f,.05f,.15f,fa), 4);
            if (i % 5 == 0) Spark(c, .02f, col);
        }
        Soft(glow, p, 1.2f*Ease((t - .3f)/.2f)*(1 - Ease((t - .6f)/.3f)), Rgb(.7f,.85f,1,a*.5f));
    }
}

// ===== Supernova dan Erupsi Vulkanik =====
static void Extra2(const Fx& f, float t, float a, V3 g) {
    V3 p = f.pos;
    if (f.type == 16) {
        V3 c = p + V3{0,0,1.5f};
        float charge = Ease((t - .1f)/.45f), q = (t - .62f)*cfg.duration;
        if (q < 0) {                                          // energi terhisap ke korban
            for (int i = 0; i < 90; ++i) { float ph = fmodf(clockT*1.4f + i*.618f, 1.f), u = i*2.4f, w = sinf(i*3.7f)*1.4f, d = (1 - ph)*3.2f;
                V3 dir{cosf(u)*cosf(w), sinf(u)*cosf(w), sinf(w)};
                Tube(glow, c + dir*d, c + dir*(d + .28f*(1 - ph)), .008f, Hue(.55f + fmodf(i*.007f, .3f), a*ph*charge), 3); }
            for (int i = 0; i < 4; ++i) { float u = clockT*(3 + i) + i; Torus(glow, c, V3{cosf(u), sinf(u), 0}*(1.35f - charge*.7f),
                V3{-sinf(u)*cosf(i*.8f), cosf(u)*cosf(i*.8f), sinf(i*.8f + .4f)}*(1.35f - charge*.7f), .014f, Hue(.58f + i*.07f, a), 40, 5); }
            Soft(glow, c, .3f + charge*1.1f, Rgb(.75f,.85f,1,a*.75f*charge));
        } else {
            float k = fmaxf(0, 1 - q/1.25f);
            Soft(glow, c, .8f + q*5, Rgb(1,.95f,1,a*k*k));
            for (int i = 0; i < 3; ++i) Sphere(glow, c, .2f + q*(4.5f - i), Hue(.6f + i*.14f, a*k*(.16f - i*.03f)), 28, 18);
            for (int i = 0; i < 4; ++i) { float r = q*(6 - i); Torus(glow, c, {r, 0, 0}, {0, r*cosf(i*.7f), r*sinf(i*.7f)}, .045f*k, Hue(.52f + i*.12f, a*k), 56, 5); }
            for (int i = 0; i < 220; ++i) { float u = i*2.4f, w = asinf(sinf(i*7.31f)), sp = 2 + fmodf(i*.173f, 4.f);
                V3 d{cosf(u)*cosf(w), sinf(u)*cosf(w), sinf(w)};
                V3 x = c + d*(sp*q/(1 + q*.6f)); x.z -= .5f*q*q; if (x.z < g.z + .03f) x.z = g.z + .03f;
                Spark(x, .018f*k + .004f, Hue(fmodf(i*.0113f, 1.f), a*k)); }
        }
        Ring(g + V3{0,0,.05f}, 1.6f*charge, Hue(clockT*.2f + .6f, a*.8f), .02f);
    }

}

// ===== Gergaji Neraka =====
static void Blade(V3 c, V3 x, V3 y, float r, float spin, float a) {
    V3 n = Norm(Cross(x, y));
    for (int e = -1; e <= 1; e += 2) for (int i = 0; i < 48; ++i) {
        float g = spin + i*.1309f, h = g + .1309f; V3 o = c + n*(.025f*e);
        V3 u = x*cosf(g) + y*sinf(g), v = x*cosf(h) + y*sinf(h);
        float shade = .42f + .2f*sinf(i*1.57f) + (e > 0 ? .06f : 0);
        Tri(solid, o, o + u*(r*.55f), o + v*(r*.55f), Rgb(.25f,.2f,.18f,a));
        Quad(solid, o + u*(r*.55f), o + u*r, o + v*r, o + v*(r*.55f), Rgb(shade, shade, shade + .05f, a));
    }
    for (int i = 0; i < 28; ++i) { float g = spin + i*.2244f;
        V3 u = x*cosf(g) + y*sinf(g), v = x*cosf(g + .2244f) + y*sinf(g + .2244f), tip = c + (x*cosf(g + .05f) + y*sinf(g + .05f))*(r*1.2f);
        Tri(solid, c + u*r, c + v*r, tip, i % 3 ? Rgb(.75f,.77f,.82f,a) : Rgb(.5f,.02f,.02f,a));
        Tube(glow, c + u*r, tip, .008f, Rgb(1,.6f,.2f,a*.6f), 3); }
    Sphere(solid, c, r*.14f, Rgb(.6f,.42f,.15f,a), 14, 10);
    Torus(solid, c, x*(r*.55f), y*(r*.55f), .028f, Rgb(.35f,.15f,.08f,a), 40, 6);
}
static void Saws(const Fx& f, float t, float a, V3 g) {
    V3 p = f.pos, X = camRight; X.z = 0; X = Norm(X); V3 up{0,0,1};
    float in = Ease((t - .16f)/.34f), out = Ease((t - .58f)/.3f), spin = clockT*22;
    for (int e = -1; e <= 1; e += 2) {
        V3 c = p + X*(e*(3.4f - 2.55f*in + 2.8f*out)) + up*(e < 0 ? .32f : -.02f);
        Blade(c, X, up, .82f, spin*-e, a);
        Tube(solid, c, c + X*(e*1.6f), .06f, Rgb(.3f,.18f,.12f,a), 10);
        if (t > .42f && t < .62f) for (int i = 0; i < 40; ++i) { float ph = fmodf(clockT*3 + i*.618f, 1.f);     // percikan
            V3 s = p + V3{sinf(i*7.f)*ph*1.6f, cosf(i*5.f)*ph*1.6f, .2f + sinf(i*3.f)*ph - ph*ph};
            Tube(glow, s, s + Norm(s - p)*.14f, .007f, Rgb(1,.75f,.25f,a*(1 - ph)), 3); }
    }
    Blood(p + up*.3f, X, (t - .46f)*cfg.duration, g.z, a); Blood(p, X*-1.f, (t - .49f)*cfg.duration, g.z, a);
    Blood(p + up*.4f, up, (t - .5f)*cfg.duration, g.z, a);
}
// barang korban jatuh: sepasang sepatu dan celana dalam
static void Loot(V3 from, float ground, float age, float a) {
    if (age < 0) return;
    for (int i = 0; i < 3; ++i) {
        float q = fminf(age - i*.25f, 2.f); if (q < 0) continue;
        float side = i == 0 ? -.55f : i == 1 ? .6f : .12f, z = from.z - .6f - 4.f*q*q;
        float floor = ground + .09f; V3 c{from.x + side*fminf(q*1.6f, 1.f), from.y + (i - 1)*.3f, z > floor ? z : floor};
        float rot = z > floor ? q*9 + i : i*2.f;
        V3 u{cosf(rot), sinf(rot), 0}, w{-u.y, u.x, 0}, up{0,0,1};
        if (i < 2) {
            Cone(solid, c - u*.12f, c + u*.14f, .09f, .065f, i ? Rgb(.85f,.1f,.12f,a) : Rgb(.1f,.35f,.9f,a), 14);
            Sphere(solid, c + u*.14f, .066f, Rgb(.95f,.95f,.95f,a), 12, 8); Sphere(solid, c - u*.12f, .09f, Rgb(.16f,.16f,.18f,a), 12, 8);
            Cone(solid, c - u*.14f - up*.07f, c + u*.18f - up*.06f, .06f, .055f, Rgb(.96f,.96f,.92f,a), 10);
            for (int k = 0; k < 3; ++k) { V3 s = c + u*(k*.055f - .04f) + up*.085f; Tube(solid, s - w*.04f, s + w*.04f, .008f, Rgb(1,1,1,a), 5); }
        } else {
            V3 tl = c - u*.2f + up*.14f, tr = c + u*.2f + up*.14f, bl = c - u*.05f - up*.1f, br = c + u*.05f - up*.1f;
            uint32_t cloth = Rgb(.97f,.97f,.99f,a);
            Quad(solid, tl, tr, br, bl, cloth); Tube(solid, tl, tr, .028f, Rgb(.9f,.15f,.2f,a), 8);
            Tube(solid, tl, bl, .018f, cloth, 6); Tube(solid, tr, br, .018f, cloth, 6);
            for (int k = 0; k < 5; ++k) Sphere(solid, c + u*(k*.055f - .11f) + up*(.05f - .03f*(k & 1)) + w*.01f, .017f, Rgb(.95f,.2f,.35f,a), 6, 4);
        }
    }
}

static void DrawOne(const Fx& f) {
    float t = f.age / cfg.duration, s = cfg.scale;
    float a = t > .8f ? (1-t)*5 : 1, rise = t < .55f ? t/.55f : 1;
    V3 p = f.pos, ground = p + V3{0,0,-.95f};
    uint32_t c = Col(a), soft = Col(a*.35f, .1f);
    switch (f.type) {
    case 0: SwordRain(f, {p.x, p.y, p.z - .97f}, t, a, s); break;
    case 1: {                                      // sabit malaikat maut: kabut dan arwah
        for (int i = 0; i < 22; ++i) { float q = i*.286f + clockT*.4f, r = .5f + fmodf(i*.37f, 1.3f);
            Soft(fade, ground + V3{cosf(q)*r*s, sinf(q)*r*s, .15f}, .55f, Rgb(.06f,0,.1f,a*.6f)); }
        static V3 facing[8]; int slot = (int)(&f - fxs);
        if (f.age < .1f || Dot(facing[slot], facing[slot]) < .5f) { V3 d = camPos - p; d.z = 0; facing[slot] = Norm(d); }
        Reaper(p, t, a, s, facing[slot]);
        Scythe(p, t, a, s, facing[slot]);
        Blood(p + V3{0,0,.3f}, camRight, (t - .555f)*cfg.duration, ground.z, a);
        if (t > .52f && t < .66f) { float k = (t - .52f)/.14f; V3 prev = p;
            for (int i = 0; i <= 20; ++i) { float q = -1.3f + 2.6f*(i/20.f)*Ease(k*2);
                V3 x = p + camRight*(sinf(q)*1.5f) + V3{0,0,.3f + cosf(q)*.5f - q*.4f};
                if (i) Tube(glow, prev, x, .05f*(1 - k) + .008f, Rgb(.85f,.6f,1,a*(1 - k)), 6); prev = x; } }
        if (t > .55f) for (int i = 0; i < 4; ++i) { float q = (t - .55f)*cfg.duration, g2 = i*1.57f + q*4;
            for (int k = 0; k < 12; ++k) Spark(p + V3{cosf(g2 - k*.22f)*.45f, sinf(g2 - k*.22f)*.45f, q*1.7f - k*.1f}, .055f*(1 - k/12.f), Rgb(.55f,.95f,1,a*(1 - k/12.f))); }
        break; }
    case 2: {                                      // meteor kiamat
        float fall = (t - .15f)/.4f;
        if (fall > 0 && fall < 1) {
            V3 from = p + V3{7, 4, 14}, m = from + (p - from)*(fall*fall);
            lampPos = m;
            Surface(solid, 20, 14, Rgb(.3f,.14f,.08f,1), [&](int i, int j, V3& v, V3& n) {
                float u = (i % 20)*.31416f, w = -1.5708f + j*.22440f, r = .75f*s*(1 + .22f*sinf((i % 20)*2.7f + j*4.1f));
                n = {cosf(u)*cosf(w), sinf(u)*cosf(w), sinf(w)}; v = m + n*r; });
            V3 back = Norm(from - p);
            for (int i = 0; i < 26; ++i) { float k = i/25.f, j = clockT*30 + i;
                V3 x = m + back*(k*5) + V3{sinf(j*1.7f)*.15f, cosf(j*2.3f)*.15f, sinf(j)*.15f};
                Soft(glow, x, (1.25f - k)*s, Rgb(1, .75f - .6f*k, .1f*(1 - k), a*(.8f - .7f*k))); }
            Ring(ground + V3{0,0,.04f}, 1.8f*(1 - fall) + .4f, Rgb(1,.2f,.05f,a), .04f, clockT*3);
            lampPos = {0,0,-1000};
        }
        if (t >= .55f) {
            float q = (t - .55f)*cfg.duration, fade1 = fmaxf(0, 1 - q/1.4f);
            for (int i = 0; i < 4; ++i) { float r = q*(7 - i) - i*.3f; if (r > 0) Ring(ground + V3{0,0,.06f + i*.12f}, r, Rgb(1,.7f - i*.15f,.1f,fade1*a), .09f*fade1); }
            for (int i = 0; i < 12; ++i) { float g = i*.5236f + .2f; V3 prev = ground + V3{0,0,.03f};     // retakan lava
                for (int k = 1; k <= 6; ++k) { float d = k*.42f*s, w = g + sinf(i*7.f + k*3.f)*.25f;
                    V3 x = ground + V3{cosf(w)*d, sinf(w)*d, .03f}; Tube(glow, prev, x, .045f*(1 - k/7.f), Rgb(1,.35f,0,a), 4); prev = x; } }
            for (int i = 0; i < 26; ++i) { float g = i*2.4f, sp = 1.5f + fmodf(i*.37f, 3.f);
                V3 x = ground + V3{cosf(g)*sp*q, sinf(g)*sp*q, fmaxf(.05f, (2 + fmodf(i*.71f, 3.f))*q - 4.5f*q*q)};
                Shard(x, .07f + .06f*fmodf(i*.13f, 1.f), q*7 + i, Rgb(.22f,.12f,.08f,a)); Spark(x, .03f, Rgb(1,.5f,.05f,a*fade1)); }
            for (int i = 0; i < 16; ++i) { float g = i*.39f; Soft(fade, ground + V3{cosf(g)*q*1.6f, sinf(g)*q*1.6f, .3f + q*(.4f + .1f*(i % 5))}, .5f + q*.6f, Rgb(.1f,.07f,.06f,a*.6f*fade1)); }
            for (int i = 0; i < 14; ++i) { float g = i*.449f; Flame(ground + V3{cosf(g)*1.4f*s, sinf(g)*1.4f*s, 0}, .25f, 1.3f*fade1 + .3f, i*1.3f, Rgb(1,.35f,.02f,a*.6f)); }
        }
        break; }
    case 13: case 14: case 15: NewFx(f, t, a, {p.x, p.y, p.z - .97f}); break;
    case 17: Saws(f, t, a, {p.x, p.y, p.z - .97f}); break;
    case 16: Extra2(f, t, a, {p.x, p.y, p.z - .97f}); break;
    case 12: Jaws(f, {p.x, p.y, p.z - .97f}, t, a, s); break;
    case 8: case 9: case 10: case 11: Extra(f, t, a, s, {p.x, p.y, p.z - .97f}); break;
    case 4: Spikes({p.x, p.y, p.z - .97f}, t, a, s); break;
    case 7: Coffin({p.x, p.y, p.z - .97f}, Facing((int)(&f - fxs)), t, a, s); break;
    case 6: Bell({p.x, p.y, p.z - .97f}, t, a, s); break;
    case 5: {                                      // tali menarik korban ke langit
        V3 base = f.victim && IsDead(f.victim) ? PedPos(f.victim) : p;
        V3 top = p + V3{0,0,5.6f}, neck = BoneOf((int)(&f - fxs), 4, base + V3{0,0,Offset(f) + .55f});
        V3 end = top + (neck - top) * Ease(t/.2f);
        uint32_t rope = Rgb(.78f, .6f, .34f, a);
        Loot(neck, p.z - .97f, (t - .45f)*cfg.duration, a);
        float roll = clockT*.25f, flash = sinf(clockT*23) > .93f ? 1.f : 0.f;
        for (int i = 0; i < 46; ++i) {                   // awan badai tempat tali muncul
            float g = i*2.4f + roll, r = 2.2f*sqrtf((i + .5f)/46.f)*s;
            V3 x = top + V3{cosf(g)*r, sinf(g)*r, .25f + .35f*sinf(i*5.1f) - r*.08f};
            float shade = .2f + .12f*(i % 4) + flash*.4f;
            Soft(fade, x, .75f - r*.08f, Rgb(shade, shade, shade + .08f, a*.85f));
        }
        if (flash > 0) Bolt(top, top + V3{sinf(clockT*7)*2, cosf(clockT*9)*2, -1.2f}, Rgb(.8f,.85f,1,a), 3);
        lampPos = top;
        for (int strand = 0; strand < 3; ++strand) {   // tiga pilinan
            V3 prev = top;
            for (int i = 1; i <= 36; ++i) {
                float k = i/36.f, ang = k*55 + strand*2.094f;
                V3 q = top + (end - top)*k + V3{cosf(ang)*.028f, sinf(ang)*.028f, 0};
                Tube(solid, prev, q, .022f, rope, 6);
                prev = q;
            }
        }
        Torus(solid, end, {.12f, 0, 0}, {0, .12f, 0}, .028f, rope, 24, 8);
        for (int i = 1; i <= 4; ++i) Torus(solid, end + V3{0,0,.035f*i}, {.04f, 0, 0}, {0, .04f, 0}, .018f, rope, 10, 6);   // simpul
        for (int i = 0; i < 3; ++i) Ring(top + V3{0,0,-i*.25f}, (.5f + i*.3f)*s, Rgb(1,.85f,.4f,a*.8f), .03f, clockT);
        Soft(glow, top, 1.6f*s, Rgb(1,.85f,.45f,a*.6f));
        lampPos = {0,0,-1000};
        break; }
    default: Kraken(f, {p.x, p.y, p.z - .97f}, t, a, s); break;
    }
}

// ===== Klon skin korban: model ID yang sama + pose terakhir saat hidup =====
struct Pose { uint16_t model; int n; V3 base; int ids[64]; float m[64*16]; ULONGLONG time; };
static Pose snap[512], lastPose, fxPose[8];
static uint8_t* hidden[8];                     // mayat asli disembunyikan selama klon tampil
static uint8_t* clones[800];                   // satu klon per model, dipakai ulang
static const char* cloneState = "belum ada korban";
static int styles[8];                          // gaya animasi per efek

static uint8_t* Hier(uint8_t* clump) { return clump ? ((uint8_t*(__cdecl*)(void*))0x734A40)(clump) : nullptr; }

static void Capture(uint8_t* ped) {            // dipanggil tiap korban potensial digambar
    Pool* pool = At<Pool*>(0xB74490);
    if (!pool || ped == At<uint8_t*>(0xB6F5F0)) return;
    int i = (int)((ped - pool->objects) / PED_SIZE);
    if (i < 0 || i >= 512) return;
    uint8_t* h = Hier(At<uint8_t*>((uintptr_t)ped + 0x18));
    if (!h) return;
    int n = At<int>((uintptr_t)h + 4);
    float* mats = At<float*>((uintptr_t)h + 8);
    uint8_t* info = At<uint8_t*>((uintptr_t)h + 0x10);
    if (!mats || !info || n < 1 || n > 64) return;
    Pose& s = snap[i];
    V3 at = PedPos(ped); float dx = at.x - s.base.x, dy = at.y - s.base.y;
    ULONGLONG now = GetTickCount64();
    if (s.n && dx*dx + dy*dy > 225 && now - s.time < 500) return;   // baru respawn: simpan pose lama
    s.time = now; s.model = At<uint16_t>((uintptr_t)ped + 0x22); s.n = n; s.base = at;
    for (int k = 0; k < n; ++k) s.ids[k] = At<int>((uintptr_t)info + k*16);
    memcpy(s.m, mats, n * 64);
}

// Membuat model lewat CClumpModelInfo::CreateInstance, hanya jika fungsinya cocok
static uint8_t* GetClone(int model) {
    if (model < 0 || model >= 800) return nullptr;
    if (clones[model]) return clones[model];
    uint8_t* info = At<uint8_t*>(0xA9B0C8 + model*4);
    if (!info) return nullptr;
    void** vt = *(void***)info;
    uintptr_t a = (uintptr_t)vt[10], b = (uintptr_t)vt[11], other = a == 0x4C5110 ? b : b == 0x4C5110 ? a : 0;
    const uint8_t* code = (const uint8_t*)0x4C5110;
    bool takesArg = false;
    for (int i = 0; i < 46; ++i) if (code[i] == 0xC2 && code[i+1] == 4 && code[i+2] == 0) takesArg = true;
    if (!takesArg || other <= 0x4C5110 || other >= 0x4C5200) { cloneState = "exe tidak cocok, klon dimatikan"; return nullptr; }
    using Create = uint8_t*(__fastcall*)(void*, void*);
    return clones[model] = ((Create)other)(info, nullptr);
}

static void Rotate(float* m, V3 pivot, V3 k, float ang) {      // putar satu tulang pada sendi
    float c = cosf(ang), s = sinf(ang);
    for (int row = 0; row < 4; ++row) {
        V3& v = *(V3*)(m + row*4);
        V3 o = row == 3 ? v - pivot : v;
        V3 r = o*c + Cross(k, o)*s + k*((k.x*o.x + k.y*o.y + k.z*o.z)*(1 - c));
        v = row == 3 ? r + pivot : r;
    }
}

// IK dua tulang: tangan diletakkan tepat di sasaran, tidak menembus badan
static void Align(const Pose& p, float* m, int first, int last, V3 pivot, V3 from, V3 to, float weight) {
    V3 a = Norm(from), b = Norm(to), axis = Cross(a, b);
    float s = sqrtf(axis.x*axis.x + axis.y*axis.y + axis.z*axis.z), c = a.x*b.x + a.y*b.y + a.z*b.z;
    if (s < 1e-4f) return;
    for (int i = 0; i < p.n; ++i)
        if (p.ids[i] >= first && p.ids[i] <= last) Rotate(m + i*16, pivot, axis*(1/s), atan2f(s, c)*weight);
}
static void Reach(const Pose& p, float* m, int upper, V3 target, V3 pole, float weight) {
    auto at = [&](int id) { for (int i = 0; i < p.n; ++i) if (p.ids[i] == id) return *(V3*)(m + i*16 + 12); return p.base; };
    auto len = [](V3 v) { return sqrtf(v.x*v.x + v.y*v.y + v.z*v.z); };
    V3 S = at(upper), E = at(upper+1), H = at(upper+2), d = target - S;
    float a = len(E - S), b = len(H - E), dist = len(d);
    if (a < .01f || b < .01f || dist < .01f) return;
    if (dist > a + b - .005f) dist = a + b - .005f;
    V3 dir = Norm(d);
    float x = (a*a - b*b + dist*dist) / (2*dist), h = sqrtf(fmaxf(0, a*a - x*x));
    V3 side = Norm(pole - dir*(pole.x*dir.x + pole.y*dir.y + pole.z*dir.z));
    Align(p, m, upper, upper+4, S, E - S, dir*x + side*h, weight);
    E = at(upper+1); H = at(upper+2);
    Align(p, m, upper+1, upper+4, E, H - E, target - E, weight);
}
// ===== Tubuh terbagi: klon digambar per bagian, dipotong clip plane =====
static bool usesShader;                                  // dicek setelah render normal
static float BreakAt(int type) { return type == 4 ? .55f : type == 13 ? .68f : type == 17 ? .5f : 2.f; }
static bool InvertM(const D3DMATRIX& a, D3DMATRIX& out) {
    float m[4][8] = {};
    for (int r = 0; r < 4; ++r) { for (int c = 0; c < 4; ++c) m[r][c] = a.m[r][c]; m[r][4 + r] = 1; }
    for (int c = 0; c < 4; ++c) {
        int best = c; for (int r = c + 1; r < 4; ++r) if (fabsf(m[r][c]) > fabsf(m[best][c])) best = r;
        if (fabsf(m[best][c]) < 1e-9f) return false;
        for (int k = 0; k < 8; ++k) { float t = m[c][k]; m[c][k] = m[best][k]; m[best][k] = t; }
        float inv = 1 / m[c][c]; for (int k = 0; k < 8; ++k) m[c][k] *= inv;
        for (int r = 0; r < 4; ++r) if (r != c) { float f = m[r][c]; for (int k = 0; k < 8; ++k) m[r][k] -= f*m[c][k]; }
    }
    for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) out.m[r][c] = m[r][4 + c];
    return true;
}
static V3 Turn(V3 v, V3 k, float ang) {
    float c = cosf(ang), s = sinf(ang);
    return v*c + Cross(k, v)*s + k*((k.x*v.x + k.y*v.y + k.z*v.z)*(1 - c));
}
static void DrawPieces(const Fx& f, float t, V3 center, V3 left, const float* m, float* out, int n, uint8_t* clump) {
    IDirect3DDevice9* dev = *(IDirect3DDevice9**)0xC97C28;
    D3DMATRIX view, proj, vp{}, inv{};
    dev->GetTransform(D3DTS_VIEW, &view); dev->GetTransform(D3DTS_PROJECTION, &proj);
    for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) for (int k = 0; k < 4; ++k) vp.m[r][c] += view.m[r][k]*proj.m[k][c];
    if (usesShader && !InvertM(vp, inv)) return;
    V3 up{0,0,1}, fwd = Cross(left, up);
    struct Part { int side; float lo, hi; V3 mid, vel; };
    const Part parts[5] = {
        {0, .46f, 9.f, {0,0,.68f}, fwd*.5f + up*3.2f},
        {1, .02f, .46f, left*.16f + up*.25f, left*1.6f + up*2.f + fwd*.4f},
        {-1, .02f, .46f, left*-.16f + up*.25f, left*-1.6f + up*1.7f - fwd*.3f},
        {1, -9.f, .02f, left*.14f - up*.45f, left*.9f + up*.6f + fwd*.7f},
        {-1, -9.f, .02f, left*-.14f - up*.45f, left*-.9f + up*.9f - fwd*.5f}};
    float q = (t - BreakAt(f.type))*cfg.duration, ground = f.pos.z - .95f;
    uint32_t inner = f.type == 13 ? Rgb(.75f,.93f,1,1) : Rgb(.45f,.01f,.02f,1), bone = f.type == 13 ? Rgb(1,1,1,1) : Rgb(.9f,.85f,.72f,1);
    DWORD planes = 0; dev->GetRenderState(D3DRS_CLIPPLANEENABLE, &planes);
    for (int i = 0; i < 5; ++i) {
        const Part& a = parts[i];
        V3 pc = center + a.mid;
        V3 move = a.vel*q - up*(4.f*q*q);
        float floor = ground + .14f - pc.z; bool landed = move.z < floor; if (landed) { move = a.vel*fminf(q, .75f); move.z = floor; }
        V3 axis = Norm(Cross(up, a.vel)); float ang = fminf(q*(2.2f + i*.4f), i ? 1.5f : 4.f);
        for (int b = 0; b < n; ++b) for (int r = 0; r < 4; ++r) {
            V3 v = *(const V3*)(m + b*16 + r*4);
            *(V3*)(out + b*16 + r*4) = r == 3 ? Turn(v - pc, axis, ang) + pc + move : Turn(v, axis, ang);
        }
        int count = 0;
        auto plane = [&](V3 normal, float d) {
            V3 nn = Turn(normal, axis, ang);
            V3 moved = pc + move;
            float w[4] = {nn.x, nn.y, nn.z, normal.x*pc.x + normal.y*pc.y + normal.z*pc.z + d - (nn.x*moved.x + nn.y*moved.y + nn.z*moved.z)}, cp[4];
            for (int r = 0; r < 4; ++r) cp[r] = usesShader ? inv.m[r][0]*w[0] + inv.m[r][1]*w[1] + inv.m[r][2]*w[2] + inv.m[r][3]*w[3] : w[r];
            dev->SetClipPlane(count++, cp);
        };
        if (a.lo > -5) plane(up, -(center.z + a.lo));
        if (a.hi < 5) plane(up*-1.f, center.z + a.hi);
        if (a.side) { V3 ln = left*(float)a.side; plane(ln, -(ln.x*center.x + ln.y*center.y)); }
        dev->SetRenderState(D3DRS_CLIPPLANEENABLE, (1u << count) - 1);
        ((void*(__cdecl*)(void*))0x749B20)(clump);
        // penampang potongan: daging / es dengan inti tulang
        V3 cut = center + V3{0,0,i == 0 ? .46f : i < 3 ? .02f : .02f} + left*(.1f*a.side);
        V3 cc = Turn(cut - pc, axis, ang) + pc + move, nz = Turn(up, axis, ang), x = Turn(left, axis, ang), y = Turn(fwd, axis, ang);
        float rr = i == 0 ? .065f : i < 3 ? .11f : .08f;
        for (int k = 0; k < 14; ++k) { float g = k*.4488f, h = g + .4488f, j = 1 + .25f*sinf(k*5.f + i);
            Tri(solid, cc, cc + x*(cosf(g)*rr*j) + y*(sinf(g)*rr), cc + x*(cosf(h)*rr) + y*(sinf(h)*rr*j), inner); }
        Sphere(solid, cc, rr*.28f, bone, 8, 5);
    }
    dev->SetRenderState(D3DRS_CLIPPLANEENABLE, planes);
}

static void DrawClone(const Fx& f, const Pose& p) {
    int slot = (int)(&f - fxs);
    posedN[slot] = 0;
    if (p.n < 1) return;
    float t = f.age / cfg.duration;
    uint8_t* clump = GetClone(p.model);
    uint8_t* h = Hier(clump);
    if (!h || At<int>((uintptr_t)h + 4) != p.n) return;
    float* out = At<float*>((uintptr_t)h + 8);
    uint8_t* frame = At<uint8_t*>((uintptr_t)clump + 4);
    if (!out || !frame) return;
    cloneState = "klon tampil";
    float* m = posed[slot];
    memcpy(m, p.m, p.n * 64);
    auto pos = [&](int id) { for (int i = 0; i < p.n; ++i) if (p.ids[i] == id) return *(V3*)(m + i*16 + 12); return p.base; };
    float age = f.type == 2 ? fminf(f.age, .56f*cfg.duration) : f.type == 113 ? 0 : f.age;   // kubus: beku saat pecah
    if (f.type == 13) age = fminf(f.age, .22f*cfg.duration);     // membeku
    float act = f.type == 13 ? Ease((t - .08f) / .12f)*.4f : f.type == 14 ? Ease((t - .1f) / .2f)*.6f : f.type == 1 ? Ease((t - .55f) / .2f) : f.type == 113 || (f.type == 112 && t > .45f) ? 0.f : Ease((t - .18f) / .2f), w = age * 9;
    V3 left = pos(32) - pos(22); left.z = 0; left = Norm(left);
    V3 up{0,0,1}, fwd = Cross(left, up);
    auto bend = [&](int first, int last, V3 axis, float ang) {
        V3 pivot = pos(first);
        for (int i = 0; i < p.n; ++i) if (p.ids[i] >= first && p.ids[i] <= last) Rotate(m + i*16, pivot, axis, ang);
    };
    auto arms = [&](float l, float r) { bend(32, 36, fwd, act*l); bend(22, 26, fwd * -1.f, act*r); };
    auto legs = [&](float l, float r) { bend(41, 44, left, act*l); bend(51, 54, left, act*r); };
    auto hands = [&](V3 L, V3 R, float k) {
        Reach(p, m, 32, L, left - up*.8f + fwd*.3f, k);
        Reach(p, m, 22, R, left*-1.f - up*.8f + fwd*.3f, k);
    };
    float spin = 0, lean = 0; V3 shake{0, 0, 0};
    int style = f.type == 3 || f.type == 0 ? 0 : f.type == 1 ? 3 : f.type == 2 ? 9 : f.type == 9 ? 2 : f.type == 11 ? 1 : f.type >= 8 ? 0 : f.type == 7 ? 5 : f.type == 5 ? 6 : f.type == 6 ? 7 : f.type == 4 || f.type == 2 ? 0 : styles[slot];
    switch (style) {
    case 0:                                            // meronta
        arms(1.9f + .5f*sinf(w), 1.9f + .5f*sinf(w+2));
        bend(33, 36, left, -act*(.5f + .4f*sinf(w*1.3f))); bend(23, 26, left, -act*(.5f + .4f*sinf(w*1.3f+2)));
        legs(.6f*sinf(w*.8f), -.6f*sinf(w*.8f)); bend(42, 44, left, act*.6f); bend(4, 8, left, -act*.35f);
        break;
    case 1:                                            // melayang
        arms(1.55f, 1.55f); legs(.08f, -.05f); bend(4, 8, left, -act*.6f); spin = act*sinf(f.age*.9f)*1.2f; break;
    case 2:                                            // tersetrum
        arms(.9f + .7f*sinf(w*5), .9f + .7f*sinf(w*6+1)); legs(.4f*sinf(w*5.5f), .4f*sinf(w*4.7f));
        bend(4, 8, left, act*.4f*sinf(w*7)); shake = {act*.05f*sinf(w*9), act*.05f*sinf(w*11), 0}; break;
    case 3:
        arms(2.4f, 2.1f); legs(-.5f, -.15f); bend(42, 44, left, act*.9f); lean = -act*1.35f; break;
    case 5: {                                          // peti: tangan bersilang X di dada, lalu rebah
        float grab = Ease((t - .1f) / .22f), fall = Ease((t - .42f) / .2f), buckle = grab*(1 - fall);
        V3 chest = (pos(32) + pos(22))*.5f - up*.13f;
        hands(chest - left*.13f + fwd*.19f + up*.03f, chest + left*.13f + fwd*.25f, grab);
        bend(4, 8, left, .35f*grab*(1 - fall));
        bend(41, 44, left, -.35f*buckle); bend(51, 54, left, -.35f*buckle);
        bend(42, 44, left, .65f*buckle); bend(52, 54, left, .65f*buckle);
        lean = -1.5708f*fall; break; }
    case 6: {                                          // tercekik: tangan mencoba membuka tali
        legs(.7f*sinf(w*1.2f), -.7f*sinf(w*1.2f)); bend(42, 44, left, act*(.5f + .4f*sinf(w*1.2f))); bend(52, 54, left, act*(.5f - .4f*sinf(w*1.2f)));
        bend(4, 8, left, -act*.3f);
        V3 neck = pos(4) + fwd*.12f + up*(.04f*sinf(w*2.3f));
        hands(neck + left*(.09f + .03f*sinf(w*2)), neck - left*(.09f + .03f*sinf(w*2 + 1)) - up*.03f, act);
        spin = sinf(f.age*1.7f)*.9f*act; break; }
    case 7: {                                          // memukul-mukul dinding lonceng
        float punch = 0; int k = 0;
        for (int q = 0; q < 5; ++q) { float d = (t - HITS[q]) / .035f; punch = fmaxf(punch, expf(-d*d)); if (t > HITS[q] - .045f) k = q; }
        V3 chest = (pos(32) + pos(22))*.5f - up*.05f;
        float in = Ease((t - .18f) / .1f), L = k & 1 ? 0 : punch, R = k & 1 ? punch : 0;
        V3 gl = chest + left*.17f + fwd*.25f, gr = chest - left*.17f + fwd*.25f;
        hands(gl + (chest + left*.1f + fwd*.65f + up*.15f - gl)*L, gr + (chest - left*.1f + fwd*.65f + up*.15f - gr)*R, in);
        legs(.15f*sinf(f.age*5), -.15f*sinf(f.age*5)); bend(4, 8, left, .2f*punch);
        spin = k*1.25f; break; }
    case 8: {                                          // terpasung: meronta, kaki tak bisa diam
        arms(2.45f + .35f*sinf(w*1.7f), 2.45f + .35f*sinf(w*1.7f + 1.6f));
        bend(33, 36, left, -act*(.35f + .3f*sinf(w*2.1f))); bend(23, 26, left, -act*(.35f + .3f*cosf(w*2.1f)));
        legs(1.f*sinf(w*1.9f), -1.f*sinf(w*1.9f));
        bend(42, 44, left, act*(.7f + .6f*sinf(w*1.9f + 1))); bend(52, 54, left, act*(.7f - .6f*sinf(w*1.9f + 1)));
        bend(4, 8, left, -act*(.45f + .25f*sinf(w)));
        spin = act*.3f*sinf(f.age*4); break; }
    case 9: {                                          // melindungi diri dari meteor
        bend(32, 36, left, -act*2.f); bend(22, 26, left, -act*2.f);
        bend(33, 36, left, -act*.8f); bend(23, 26, left, -act*.8f);
        bend(4, 8, left, -act*.6f); legs(-.45f, .2f); bend(42, 44, left, act*.7f); break; }
    default:                                           // pusaran
        arms(1.2f + .3f*sinf(w), 2.6f); legs(.35f, -.35f); bend(52, 54, left, act*1.1f);
        spin = Ease((t - .18f) / .8f)*14.f; break;
    }
    if (f.type == 2 && t > .42f && t < .56f) shake = {.06f*sinf(f.age*90), .06f*sinf(f.age*77), 0};
    float raise = f.type == 1 ? -act*.75f : f.type == 7 ? .22f*Ease((t - .42f) / .2f) : lean != 0 ? act*.5f : 0;
    V3 off = V3{0, 0, Offset(f) + raise} + shake;
    V3 pivot = f.type == 7 ? p.base + V3{0,0,-.95f} : p.base;
    for (int i = 0; i < p.n; ++i) {
        Rotate(m + i*16, pivot, left, lean);
        Rotate(m + i*16, p.base, up, spin);
        *(V3*)(m + i*16 + 12) = *(V3*)(m + i*16 + 12) + off;
        posedIds[slot][i] = p.ids[i];
    }
    Warp(f, t, m, p.base, p.n);
    posedN[slot] = p.n;
    if (t >= BurstAt(f.type)) return;              // sudah hancur jadi serpihan
    memcpy(out, m, p.n * 64);
    At<V3>((uintptr_t)frame + 0x40) = p.base + off;
    ((void(__cdecl*)(void*))0x7F0910)(frame);          // RwFrameUpdateObjects
    Rs(6, 1); Rs(8, 1); Rs(12, 0); Rs(20, 2);
    uint8_t* me = At<uint8_t*>(0xB6F5F0);
    void** vt = *(void***)me;
    bool charred = f.type == 9 && t > .35f;
    bool lit = false;
    if (!charred) lit = ((bool(__fastcall*)(void*, void*))vt[19])(me, nullptr);
    // es / lava menyatu dengan kulit: warna dicampur ke tekstur lewat texture stage
    float mix = f.type == 13 ? Ease((t - .12f)/.3f)*.86f : f.type == 14 ? Ease((t - .15f)/.35f)*.8f : 0;
    IDirect3DDevice9* dev = *(IDirect3DDevice9**)0xC97C28;
    DWORD oldFactor = 0, op = D3DTOP_DISABLE, a1 = 0, a2 = 0;
    if (mix > 0) {
        dev->GetRenderState(D3DRS_TEXTUREFACTOR, &oldFactor);
        dev->GetTextureStageState(1, D3DTSS_COLOROP, &op); dev->GetTextureStageState(1, D3DTSS_COLORARG1, &a1); dev->GetTextureStageState(1, D3DTSS_COLORARG2, &a2);
        dev->SetRenderState(D3DRS_TEXTUREFACTOR, (Rgb(1,1,1,mix) & 0xFF000000) | (f.type == 13 ? 0x00A8E4FFu : 0x00FF5A08u));
        dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_BLENDFACTORALPHA);
        dev->SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TFACTOR); dev->SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_CURRENT);
    }
    if (t >= BreakAt(f.type)) {
        if (t < .96f) DrawPieces(f, t, p.base + off, left, m, out, p.n, clump);
    } else {
        ((void*(__cdecl*)(void*))0x749B20)(clump);     // RpClumpRender
        IDirect3DVertexShader9* vs = nullptr; dev->GetVertexShader(&vs); usesShader = vs != nullptr; if (vs) vs->Release();
    }
    if (mix > 0) {
        dev->SetRenderState(D3DRS_TEXTUREFACTOR, oldFactor);
        dev->SetTextureStageState(1, D3DTSS_COLOROP, op); dev->SetTextureStageState(1, D3DTSS_COLORARG1, a1); dev->SetTextureStageState(1, D3DTSS_COLORARG2, a2);
    }
    if (!charred) ((void(__fastcall*)(void*, void*, bool))vt[20])(me, nullptr, lit);
}

// ===== Api di tubuh (neraka) dan serpihan (kubus) =====
static void Shard(V3 c, float r, float ang, uint32_t col) {
    V3 a = c + V3{cosf(ang)*r, sinf(ang)*r, 0}, b = c + V3{cosf(ang+2.1f)*r, sinf(ang+2.1f)*r, r*.4f*sinf(ang)};
    V3 d = c + V3{cosf(ang+4.2f)*r, 0, sinf(ang+4.2f)*r}, e = c + V3{0, r*.3f, r*cosf(ang)};
    Tri(solid, a, b, d, col); Tri(solid, a, b, e, col); Tri(solid, b, d, e, col); Tri(solid, d, a, e, col);
}
static void BodyFx(const Fx& f, int slot, float t, float a) {
    float ground = f.pos.z - .95f;
    for (int i = 0; i < posedN[slot]; ++i) {
        V3 b = *(V3*)(posed[slot] + i*16 + 12);
        if (f.type == 4) {
            float q = t > .55f ? (t - .55f)*cfg.duration : (t - .24f)*cfg.duration;
            if (q > 0 && q < 1.1f && i % 3 == 0) for (int j = 0; j < 7; ++j) {      // semburan darah
                float r1 = sinf(i*12.9f + j*78.2f), r2 = sinf(i*39.3f + j*11.1f), r3 = fabsf(sinf(i*7.7f + j*53.7f));
                V3 x = b + V3{r1*1.1f*q, r2*1.1f*q, (.6f + r3*1.6f)*q - 4.f*q*q};
                if (x.z < ground + .03f) x.z = ground + .03f;
                Sphere(solid, x, .018f + .018f*r3, Rgb(.42f, 0, .01f, a), 6, 4);
            }

        }
        if ((f.type == 0 || f.type == 2 || f.type == 6 || f.type == 113) && t >= BurstAt(f.type)) {                        // meledak jadi serpihan, jatuh, memantul
            float s = (t - BurstAt(f.type)) * cfg.duration;
            for (int j = 0; j < 9; ++j) {
                float r1 = sinf(i*12.9f + j*78.2f), r2 = sinf(i*39.3f + j*11.1f), r3 = sinf(i*7.7f + j*53.7f);
                V3 q = b + V3{r1*1.7f*s + r2*.06f, r2*1.7f*s + r3*.06f, (1.6f + r3*1.5f)*s - 4.5f*s*s + r1*.06f};
                if (q.z < ground + .03f) q.z = ground + .03f + fabsf(sinf(s*9 + j))*.12f*fmaxf(0, 1 - s);
                Shard(q, .035f + .025f*fabsf(r1), s*9*r2 + j, f.type == 0 ? Rgb(j % 3 ? .45f : .85f, j % 3 ? .02f : .75f, j % 3 ? .02f : .62f, a) : f.type == 6 ? Rgb(.2f + .2f*(j % 3), .9f, .45f, a) : f.type == 113 ? Rgb(.7f,.9f,1,a) : j % 3 ? Rgb(.16f,.1f,.08f,a) : Rgb(1,.45f,.05f,a));
                if (j == 0) Spark(q, .014f, Col(a*.8f));
            }
        }
    }
    if (f.type == 9 && t >= .7f) for (int i = 0; i < posedN[slot]; ++i) {      // jadi abu tertiup angin
        V3 b = *(V3*)(posed[slot] + i*16 + 12); float q = (t - .7f)*cfg.duration;
        for (int j = 0; j < 8; ++j) { V3 x = b + V3{q*(1.2f + sinf(i + j*3.f)*.6f), sinf(i*7.f + j)*.5f*q, sinf(j*5.f + i)*.3f - q*.5f};
            if (x.z < ground + .03f) x.z = ground + .03f; Shard(x, .028f, q*5 + j, Rgb(.13f,.12f,.12f,a)); }
    }
    if (f.type == 2 && t > .55f && t < .7f) Soft(glow, f.pos + V3{0,0,.7f}, 2.6f*(t - .5f)*5, Rgb(1,.55f,.1f,(.7f - t)*6));
}

static V3 Facing(int slot) {                  // arah hadap dari posisi kedua bahu
    const Pose& p = fxPose[slot];
    V3 l{0,0,0}, r{0,0,0};
    for (int i = 0; i < p.n; ++i) {
        if (p.ids[i] == 32) l = *(const V3*)(p.m + i*16 + 12);
        if (p.ids[i] == 22) r = *(const V3*)(p.m + i*16 + 12);
    }
    V3 left = l - r; left.z = 0;
    return p.n ? Norm(Cross(left, {0,0,1})) : V3{0,1,0};
}
static bool Hidden(uint8_t* ped) {
    for (int i = 0; i < 8; ++i) if (fxs[i].live && hidden[i] == ped && fxPose[i].n > 0 && clones[fxPose[i].model % 800]) return true;
    return false;
}
static bool SelfPose(Pose& s) {
    uint8_t* me = At<uint8_t*>(0xB6F5F0);
    uint8_t* h = me ? Hier(At<uint8_t*>((uintptr_t)me + 0x18)) : nullptr;
    if (!h) return false;
    int n = At<int>((uintptr_t)h + 4); float* mats = At<float*>((uintptr_t)h + 8); uint8_t* info = At<uint8_t*>((uintptr_t)h + 0x10);
    int model = At<uint16_t>((uintptr_t)me + 0x22);
    if (!mats || !info || n < 1 || n > 64 || model == 0) return false;     // CJ (model 0) tidak bisa dikloning
    s.model = (uint16_t)model; s.n = n; s.base = PedPos(me);
    for (int k = 0; k < n; ++k) s.ids[k] = At<int>((uintptr_t)info + k*16);
    memcpy(s.m, mats, n*64);
    return true;
}
static void UsePose(int slot, uint8_t* victim) {
    Pool* pool = At<Pool*>(0xB74490);
    hidden[slot] = victim; fxPose[slot].n = 0;
    static int next; styles[slot] = next++ % 5;
    if (victim && pool) {
        int i = (int)((victim - pool->objects) / PED_SIZE);
        if (i >= 0 && i < 512 && snap[i].n > 0) { fxPose[slot] = lastPose = snap[i]; snap[i].n = 0; }
    } else if (SelfPose(fxPose[slot])) {       // preview: kloningan karakter sendiri
        V3 d = fxs[slot].pos - fxPose[slot].base;
        for (int k = 0; k < fxPose[slot].n; ++k) *(V3*)(fxPose[slot].m + k*16 + 12) = *(V3*)(fxPose[slot].m + k*16 + 12) + d;
        fxPose[slot].base = fxs[slot].pos;
    }
    if (fxPose[slot].n > 0) { fxs[slot].pos = fxPose[slot].base; fxs[slot].victim = nullptr; }
}

// aura kemenangan di badan pemain saat kill effect berjalan

static void Impact(const Fx& f) {             // kilatan, gelombang, dan bara saat efek dimulai
    if (f.age > .7f) return;
    static const float HUE[13] = {.1f, .76f, .06f, .5f, .0f, .1f, .36f, .08f, .76f, .6f, .42f, .9f, .01f};
    float k = f.age/.7f, fade1 = (1 - k)*(1 - k), h = HUE[f.type % 13];
    V3 g = f.pos + V3{0,0,-.92f};
    Ring(g, .2f + 3.2f*Ease(k), Hue(h, fade1), .05f*(1 - k) + .005f);
    Ring(g + V3{0,0,.5f}, .1f + 2.f*Ease(k), Hue(h + .06f, fade1*.7f), .02f);
    Soft(glow, f.pos, .6f + 2.2f*k, Hue(h, fade1*.5f));
    for (int i = 0; i < 40; ++i) { float q = i*2.4f, sp = 1.4f + fmodf(i*.37f, 1.8f);
        V3 d{cosf(q)*sp, sinf(q)*sp, .5f + fmodf(i*.71f, 2.2f)}, x = g + d*f.age*1.6f; x.z -= 3*f.age*f.age;
        Tube(glow, x, x - Norm(d)*(.18f*(1 - k)), .008f, Hue(h + fmodf(i*.013f, .1f), 1 - k), 3); }
}
void RenderWorld() {
    uint8_t* me = At<uint8_t*>(0xB6F5F0);
    if (!me) return;
    HookPedOnce(me);
    if (uint8_t* cm = At<uint8_t*>(0xB6F028 + 0x14)) {
        camRight = At<V3>((uintptr_t)cm); camPos = At<V3>((uintptr_t)cm + 0x30);
    }
    for (int i = 0; i < 8; ++i) if (fxs[i].live) {
        DrawClone(fxs[i], fxPose[i]);
        float t = fxs[i].age / cfg.duration;
        BodyFx(fxs[i], i, t, t > .85f ? (1 - t)/.15f : 1);
    }
    Cosmetics();
    for (auto& f : fxs) if (f.live) DrawOne(f);
    float newest = 99;
    for (auto& f : fxs) if (f.live && f.age < newest) newest = f.age;
    
    Flush(solid); Flush(fade); Flush(glow);
}

// ===== Gambar RIP dari RawaRontok/rip.png (boleh diganti) =====
static IDirect3DTexture9* Tex(int id) {
    static IDirect3DTexture9* cache[4]; static bool done[4];
    static const char* NAME[4] = {"rip.png", "reaper.png", "eye.png", "boom.png"};
    IDirect3DTexture9*& tex = cache[id];
    if (done[id]) return tex;
    done[id] = true;
    ULONG_PTR token; Gdiplus::GdiplusStartupInput in;
    if (Gdiplus::GdiplusStartup(&token, &in, nullptr) != Gdiplus::Ok) return nullptr;
    std::string path = assetDir + NAME[id];
    {
        Gdiplus::Bitmap bmp(std::wstring(path.begin(), path.end()).c_str());
        int w = (int)bmp.GetWidth(), h = (int)bmp.GetHeight();
        Gdiplus::Rect rect(0, 0, w, h); Gdiplus::BitmapData data;
        IDirect3DDevice9* dev = *(IDirect3DDevice9**)0xC97C28;
        if (w > 0 && w <= 1024 && h > 0 && h <= 1024 && bmp.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) == Gdiplus::Ok) {
            D3DLOCKED_RECT lr;
            if (SUCCEEDED(dev->CreateTexture(w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, nullptr)) && SUCCEEDED(tex->LockRect(0, &lr, nullptr, 0))) {
                for (int y = 0; y < h; ++y) memcpy((char*)lr.pBits + y*lr.Pitch, (char*)data.Scan0 + y*data.Stride, w*4);
                tex->UnlockRect(0);
            }
            bmp.UnlockBits(&data);
        }
    }
    Gdiplus::GdiplusShutdown(token);
    return tex;
}
static void DrawRip(ImDrawList* d) {
    using Screen = bool(__cdecl*)(const V3&, V3*, float*, float*, bool, bool);
    for (auto& f : fxs) {
        float t = f.age / cfg.duration;
        if (!f.live || f.type != 7 || t < .7f) continue;
        V3 at = f.pos + V3{0, 0, .2f + Ease((t - .7f) / .3f)*.7f}, s; float sw, sh;
        IDirect3DTexture9* tex = Tex(0);
        if (!tex || !((Screen)0x70CE30)(at, &s, &sw, &sh, false, false)) continue;
        float k = (t - .7f) / .1f, pop = k < 1 ? k*(1.6f - .6f*k) : 1;    // muncul membal
        float w = 150*pop, h = 175*pop, a = t > .92f ? (1 - t)/.08f : 1;
        d->AddImage((ImTextureID)tex, {s.x - w/2, s.y - h}, {s.x + w/2, s.y}, {0,0}, {1,1}, IM_COL32(255,255,255,(int)(255*(a < 0 ? 0 : a))));
    }
}

// ===== Gambar PNG 2D: malaikat maut, sabit, ledakan =====
static void DrawSprites(ImDrawList* d) {
    using Screen = bool(__cdecl*)(const V3&, V3*, float*, float*, bool, bool);
    auto quad = [&](int id, V3 at, float meters, float ang, float alpha) {
        V3 s0, s1; float w, h;
        IDirect3DTexture9* tex = Tex(id);
        if (!tex || alpha <= 0 || !((Screen)0x70CE30)(at, &s0, &w, &h, false, false) || !((Screen)0x70CE30)(at + V3{0,0,1}, &s1, &w, &h, false, false)) return;
        float r = fabsf(s0.y - s1.y)*meters*.5f, c = cosf(ang)*r, s = sinf(ang)*r;
        d->AddImageQuad((ImTextureID)tex, {s0.x - c + s, s0.y - s - c}, {s0.x + c + s, s0.y + s - c}, {s0.x + c - s, s0.y + s + c}, {s0.x - c - s, s0.y - s + c},
            {0,0}, {1,0}, {1,1}, {0,1}, IM_COL32(255,255,255,(int)(255*(alpha > 1 ? 1 : alpha))));
    };
    for (auto& f : fxs) {
        if (!f.live) continue;
        float t = f.age / cfg.duration;
        if (f.type == 1) {
        }
        if (f.type == 3) quad(2, f.pos + V3{0, 0, 3.3f + sinf(f.age*2)*.1f}, 2.4f, sinf(f.age*1.3f)*.08f, Ease((t - .15f)/.25f)*(1 - Ease((t - .85f)/.13f)));
        if (f.type == 2 && t >= .55f) {
            float q = (t - .55f)/.22f;
            if (q < 1) {
                quad(3, f.pos + V3{0,0,.6f}, 3 + 7*Ease(q), q*.6f, 1 - q*q);
                if (q < .35f) d->AddRectFilled({0,0}, ImGui::GetIO().DisplaySize, IM_COL32(255,220,160,(int)(110*(1 - q/.35f))));
            }
        }
    }
}

// Dipanggil sekali per frame dari Present: waktu efek dan tulisan ELIMINATED
void DrawEffects(ImDrawList* d, float dt) {
    for (auto& s : steps) s.age += dt;
    for (auto& f : fxs) if (f.live && (f.age += dt) >= cfg.duration) f.live = false;
    if (ImGui::GetIO().MouseDrawCursor) {
        std::string info = "Kematian terdeteksi: " + std::to_string(deaths) + " | milik saya: " + std::to_string(mineCount) + " | " + cloneState;
        d->AddText({20, ImGui::GetIO().DisplaySize.y * .6f}, IM_COL32(255, 220, 80, 255), info.c_str());
    }
    DrawRip(d);
    {   // bantuan PvP: hanya menampilkan info milik sendiri
        static int lastKills; static float mark, session; static bool wasDead;
        uint8_t* me = At<uint8_t*>(0xB6F5F0);
        session += dt;
        bool dead = me && IsDead(me); if (dead && !wasDead) ++myDeaths; wasDead = dead;
        if (mineCount > lastKills) mark = .45f;
        lastKills = mineCount;
        ImVec2 screen = ImGui::GetIO().DisplaySize;
        ImVec2 aim{screen.x*At<float>(0xB6EC14), screen.y*At<float>(0xB6EC10)};      // titik bidik game
        bool armed = me && At<uint8_t>((uintptr_t)me + 0x718) > 1;
        ImU32 cc = ImGui::ColorConvertFloat4ToU32({cfg.color[0], cfg.color[1], cfg.color[2], 1});
        if (cfg.cross && armed && (GetAsyncKeyState(VK_RBUTTON) & 0x8000)) {
            float r = screen.y*.012f;
            if (cfg.cross == 1) { d->AddCircleFilled(aim, 3.2f, IM_COL32_BLACK); d->AddCircleFilled(aim, 2.f, cc); }
            if (cfg.cross == 2) for (int q = 0; q < 4; ++q) { float x = q == 0 ? 1.f : q == 1 ? -1.f : 0.f, y = q == 2 ? 1.f : q == 3 ? -1.f : 0.f;
                d->AddLine({aim.x + x*r*.5f, aim.y + y*r*.5f}, {aim.x + x*r*1.7f, aim.y + y*r*1.7f}, cc, 2); }
            if (cfg.cross == 3) { d->AddCircle(aim, r*1.2f, cc, 0, 1.8f); d->AddCircleFilled(aim, 1.8f, cc); }
        }
        if (mark > 0) { mark -= dt; float r = screen.y*.018f*(1.4f - mark); ImU32 c = IM_COL32(255,70,70,(int)(255*fminf(1, mark*4 > 0 ? mark*4 : 0)));
            for (int x = -1; x <= 1; x += 2) for (int y = -1; y <= 1; y += 2) d->AddLine({aim.x + x*r*.5f, aim.y + y*r*.5f}, {aim.x + x*r, aim.y + y*r}, c, 2.5f); }
        if (cfg.hud) {
            char text[96]; int mm = (int)session/60, ss = (int)session % 60;
            snprintf(text, sizeof text, "K %d   D %d   K/D %.2f   %02d:%02d   %.0f FPS", mineCount, myDeaths, (float)mineCount/(myDeaths ? myDeaths : 1), mm, ss, ImGui::GetIO().Framerate);
            ImVec2 ts = ImGui::CalcTextSize(text); float x = (screen.x - ts.x)/2, y = screen.y - ts.y - 14;
            d->AddRectFilled({x - 12, y - 6}, {x + ts.x + 12, y + ts.y + 6}, IM_COL32(12,12,18,185), 7);
            d->AddRectFilled({x - 12, y - 6}, {x - 8, y + ts.y + 6}, cc, 2); d->AddText({x, y}, IM_COL32_WHITE, text);
        }
    }
    if (bannerTime > 0 && cfg.banner) {          // kartu kecil di sisi kanan, tengah layar tetap bersih
        float age = 2.4f - bannerTime; bannerTime -= dt;
        ImVec2 screen = ImGui::GetIO().DisplaySize;
        float in = Ease(age/.2f)*Ease(bannerTime/.3f), w = 170, x = screen.x - (w + 14)*in, y = screen.y*.38f;
        char line[32]; snprintf(line, sizeof line, "Kill ke-%d", mineCount);
        d->AddRectFilled({x, y}, {x + w, y + 44}, IM_COL32(14,14,22,(int)(215*in)), 8);
        d->AddRectFilled({x, y}, {x + 4, y + 44}, IM_COL32(255,60,80,(int)(255*in)), 2);
        ImVec2 c{x + 24, y + 22};
        d->AddCircle(c, 10 + 5*fmaxf(0, .4f - age)*5, IM_COL32(255,200,60,(int)(255*in)), 0, 2);
        d->AddLine({c.x - 5, c.y - 5}, {c.x + 5, c.y + 5}, IM_COL32(255,255,255,(int)(255*in)), 2);
        d->AddLine({c.x + 5, c.y - 5}, {c.x - 5, c.y + 5}, IM_COL32(255,255,255,(int)(255*in)), 2);
        d->AddText({x + 44, y + 6}, IM_COL32(255,215,90,(int)(255*in)), "ELIMINATED");
        d->AddText({x + 44, y + 23}, IM_COL32(180,180,200,(int)(255*in)), line);
        d->AddRectFilled({x + 4, y + 42}, {x + 4 + (w - 4)*(bannerTime/2.4f), y + 44}, IM_COL32(255,60,80,(int)(200*in)));
    }
    if (cfg.mark) {                              // watermark kecil
        const char* label = "STILL WORK BY WILDAN";
        ImVec2 ts = ImGui::CalcTextSize(label); float x = ImGui::GetIO().DisplaySize.x*.5f - ts.x/2;
        float hue = fmodf((float)ImGui::GetTime()*.1f, 1.f), r, gg, b; ImGui::ColorConvertHSVtoRGB(hue, .7f, 1, r, gg, b);
        d->AddRectFilled({x - 12, 6}, {x + ts.x + 12, 12 + ts.y}, IM_COL32(12,12,18,190), 7);
        d->AddRectFilled({x - 4, 11 + ts.y}, {x + ts.x + 4, 13 + ts.y}, ImGui::ColorConvertFloat4ToU32({r, gg, b, 1}), 1);
        d->AddText({x, 9}, IM_COL32_WHITE, label);
    }
    DrawSprites(d);

}
