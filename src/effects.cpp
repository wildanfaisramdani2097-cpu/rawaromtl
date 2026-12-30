#include "common.h"
#include <MinHook.h>
#include <mmsystem.h>
#include <fstream>
#include <vector>
#include <cstring>
#include <cstdlib>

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
static int deaths, mineCount;                 // penghitung diagnosa
static uint8_t* lastPlayer;
static std::vector<char> wav;
static float bannerTime, density = 1.f, clockT;

static void Play(int type) {
    if (!cfg.sound) return;
    PlaySoundA(nullptr, nullptr, 0);   // hentikan dulu sebelum buffer diubah
    std::ifstream f(assetDir + "fx" + std::to_string(type < 4 ? type + 1 : 4) + ".wav", std::ios::binary);
    wav.assign(std::istreambuf_iterator<char>(f), {});
    if (wav.size() <= 44) return;
    for (size_t i = 44; i + 1 < wav.size(); i += 2) {
        int16_t s; memcpy(&s, &wav[i], 2); s = (int16_t)(s * cfg.volume); memcpy(&wav[i], &s, 2);
    }
    PlaySoundA(wav.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

static void Spawn(V3 p, int type, uint8_t* victim = nullptr) {
    int slot = 0;
    for (int i = 0; i < MAX_FX; ++i) {
        if (!fxs[i].live) { slot = i; break; }
        if (fxs[i].age > fxs[slot].age) slot = i;
    }
    fxs[slot] = {p, 0.f, type, true, victim};
    Play(type);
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
    V3 mine_pos = PedPos(me);
    uint8_t* mat = At<uint8_t*>((uintptr_t)me + 0x14);
    V3 fwd = mat ? At<V3>((uintptr_t)mat + 0x10) : V3{0, 1, 0};
    auto aimed = [&](V3 q) {                      // musuh di depan pemain, maks. 60 m
        float x = q.x - mine_pos.x, y = q.y - mine_pos.y, l = sqrtf(x*x + y*y);
        return l < 60 && (l < 2 || (x*fwd.x + y*fwd.y) / l > .9f);
    };
    auto kill = [&](V3 at, bool mine, uint8_t* victim = nullptr) {
        ++deaths; if (mine) ++mineCount;
        if (cfg.enabled && (mine || !cfg.onlyMine)) { Spawn(at, PickFx(), victim); bannerTime = 1.8f; }
    };
    for (int i = 0; i < pool->size && i < 512; ++i) {
        auto& e = seen[i];
        uint8_t flag = pool->flags[i];
        uint8_t* p = pool->objects + i * PED_SIZE;
        bool gone = (flag & 0x80) || p == me || (e.alive && e.flag != flag);
        if (gone) {                               // server FFA kadang langsung menghapus korban
            if (e.alive && e.hit < .8f) kill(e.pos, true);
            e.alive = false;
            if ((flag & 0x80) || p == me) continue;
        }
        V3 now = PedPos(p);
        bool dead = IsDead(p);
        if (!e.alive) e.hit = 99;
        float x = now.x - e.pos.x, y = now.y - e.pos.y;
        if (e.alive && e.hit < .8f && !dead && x*x + y*y > 225) {   // langsung respawn di tempat lain
            kill(e.pos, true); e.hit = 99;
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
static Batch solid, glow;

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
    bool add = &b == &glow;
    Rs(1, 0); Rs(6, 1); Rs(8, add ? 0 : 1); Rs(12, 1); Rs(10, 5); Rs(11, add ? 2 : 6); Rs(20, 1);
    if (((Transform)0x7EF450)(b.v.data(), (unsigned)b.v.size(), nullptr, 0)) {
        ((Render)0x7EF550)(3, b.i.data(), (int)b.i.size());
        ((End)0x7EF520)();
    }
    Rs(8, 1); Rs(11, 6); Rs(20, 2);
    b.v.clear(); b.i.clear();
}
static void Tri(Batch& out, V3 a, V3 b, V3 c, uint32_t col) {
    if (out.v.size() > 1500) Flush(out);
    V3 n = Norm(Cross(b - a, c - a));
    if (&out == &solid) {                              // bayangan sederhana agar berbentuk
        float k = .45f + .55f * fabsf(n.x*.4f + n.y*.3f + n.z*.86f);
        col = (col & 0xFF000000) | ((uint32_t)(((col>>16)&255)*k) << 16) |
              ((uint32_t)(((col>>8)&255)*k) << 8) | (uint32_t)((col&255)*k);
    }
    for (V3 p : {a, b, c}) { out.i.push_back((uint16_t)out.v.size()); out.v.push_back({p, n, col, 0, 0}); }
}
static void Quad(Batch& o, V3 a, V3 b, V3 c, V3 d, uint32_t col) { Tri(o, a, b, c, col); Tri(o, a, c, d, col); }
static void Tube(Batch& o, V3 a, V3 b, float r, uint32_t col, int sides = 6) {
    V3 dir = Norm(b - a), u = Norm(Cross(dir, fabsf(dir.z) < .9f ? V3{0,0,1} : V3{1,0,0})), w = Cross(dir, u);
    for (int i = 0; i < sides; ++i) {
        float p = i * 6.2832f / sides, q = (i+1) * 6.2832f / sides;
        V3 x = (u*cosf(p) + w*sinf(p)) * r, y = (u*cosf(q) + w*sinf(q)) * r;
        Quad(o, a + x, a + y, b + y, b + x, col);
    }
}
// cincin tebal; ax dan ay menentukan bidangnya (dipakai juga untuk mata rantai)
static void Torus(Batch& o, V3 c, V3 ax, V3 ay, float thick, uint32_t col, int seg = 12, int sides = 5) {
    V3 up = Norm(Cross(ax, ay));
    auto P = [&](int i, int j) {
        float a = i * 6.2832f / seg, b = j * 6.2832f / sides;
        V3 ring = ax * cosf(a) + ay * sinf(a);
        return c + ring + Norm(ring) * (cosf(b) * thick) + up * (sinf(b) * thick);
    };
    for (int i = 0; i < seg; ++i) for (int j = 0; j < sides; ++j)
        Quad(o, P(i,j), P(i+1,j), P(i+1,j+1), P(i,j+1), col);
}
static void Ring(V3 c, float r, uint32_t col, float thick = .03f, float rot = 0, Batch& o = glow) {
    Torus(o, c, {cosf(rot)*r, sinf(rot)*r, 0}, {-sinf(rot)*r, cosf(rot)*r, 0}, thick, col, 24, 4);
}
static void Sphere(Batch& o, V3 c, float r, uint32_t col, int seg = 10, int rows = 7) {
    auto P = [&](int i, int j) {
        float a = i * 6.2832f / seg, b = -1.5708f + j * 3.1416f / rows;
        return c + V3{cosf(a)*cosf(b)*r, sinf(a)*cosf(b)*r, sinf(b)*r};
    };
    for (int i = 0; i < seg; ++i) for (int j = 0; j < rows; ++j)
        Quad(o, P(i,j), P(i+1,j), P(i+1,j+1), P(i,j+1), col);
}
static void Spark(V3 c, float r, uint32_t col) { Sphere(glow, c, r, col, 4, 2); }
// figur 3D (bukan salinan model ped)
static void Figure(V3 o, float s, uint32_t c) {
    auto P = [&](float x, float z) { return o + V3{x*s, 0, z*s}; };
    Tube(solid, P(0,0), P(0,.6f), .17f*s, c, 8); Sphere(solid, P(0,.85f), .17f*s, c);
    for (float side : {-1.f, 1.f}) {
        Tube(solid, P(.17f*side,.55f), P(.5f*side,.05f), .065f*s, c);
        Tube(solid, P(.1f*side,0), P(.22f*side,-.85f), .085f*s, c);
    }
}
static void Skull(V3 c, float r, uint32_t col, V3 face) {
    V3 f = Norm({face.x, face.y, 0}), right = Cross(f, {0,0,1});
    Sphere(solid, c, r, col);
    Sphere(solid, c + f * (r*.25f) + V3{0,0,-r*.75f}, r*.58f, col);
    uint32_t dark = Rgb(.05f, 0, .1f, (col >> 24) / 255.f);
    for (float side : {-1.f, 1.f})
        Sphere(solid, c + f * (r*.82f) + right * (r*.38f*side) + V3{0,0,-r*.08f}, r*.26f, dark, 8, 5);
}
static void Chain(V3 from, V3 to, uint32_t col) {
    V3 d = to - from; float len = sqrtf(d.x*d.x + d.y*d.y + d.z*d.z);
    int n = (int)(len / .24f); if (n > 34) n = 34; if (n < 1) return;
    V3 dir = Norm(d), u = Norm(Cross(dir, {0,0,1})), w = Cross(dir, u);
    for (int i = 0; i < n; ++i)
        Torus(solid, from + d * ((i + .5f) / n), dir * .16f, ((i & 1) ? w : u) * .085f, .028f, col, 8, 4);
}

// ===== Tangan Neraka =====
static float Sink(float t) { return t < .45f ? 0 : (t - .45f) / .55f * 1.6f; }

// Skin asli korban digambar turun ke tanah: hanya matriks animasi saat render, lalu dikembalikan
static void (__fastcall* oPedRender)(uint8_t*, void*);
static void __fastcall HookPedRender(uint8_t* ped, void* edx) {
    float sink = 0;
    for (auto& f : fxs) if (f.live && f.type == 4 && f.victim == ped && IsDead(ped)) sink = Sink(f.age / cfg.duration) * cfg.scale;
    uint8_t* clump = At<uint8_t*>((uintptr_t)ped + 0x18);
    uint8_t* hier = sink > 0 && clump ? ((uint8_t*(__cdecl*)(void*))0x734A40)(clump) : nullptr;
    int n = hier ? At<int>((uintptr_t)hier + 4) : 0;
    uintptr_t mats = hier ? At<uintptr_t>((uintptr_t)hier + 8) : 0;
    if (!mats || n < 1 || n > 64) { oPedRender(ped, edx); return; }
    float old[64];
    for (int i = 0; i < n; ++i) { float& z = At<float>(mats + i*64 + 0x38); old[i] = z; z -= sink; }
    oPedRender(ped, edx);
    for (int i = 0; i < n; ++i) At<float>(mats + i*64 + 0x38) = old[i];
}
static void HookPedOnce(uint8_t* me) {
    static bool done;
    if (done) return;
    done = true;
    void* render = (*(void***)me)[18];            // CEntity::Render
    if (MH_CreateHook(render, (void*)HookPedRender, (void**)&oPedRender) == MH_OK) MH_EnableHook(render);
}

static void BoneHand(V3 root, V3 wrist, V3 toward, float curl, float s, uint32_t bone) {
    V3 f = Norm({toward.x, toward.y, 0}), side = Cross(f, {0,0,1});
    Tube(solid, root + side*(.05f*s), wrist + side*(.04f*s), .035f*s, bone, 5);     // dua tulang lengan
    Tube(solid, root - side*(.05f*s), wrist - side*(.04f*s), .03f*s, bone, 5);
    Sphere(solid, wrist, .075f*s, bone, 8, 5);
    for (int i = 0; i < 5; ++i) {                  // 4 jari + jempol
        float off = i < 4 ? (i - 1.5f) * .07f : .2f;
        V3 p = wrist + side*(off*s);
        float bend = .15f + curl*.5f;
        for (int k = 0; k < 3; ++k) {
            float ang = 1.35f - bend*(k+1);
            V3 q = p + (f*cosf(ang) + V3{0,0,sinf(ang)} + side*(off*.6f)) * ((.17f - k*.035f) * s);
            Tube(solid, p, q, (.028f - k*.005f)*s, bone, 5);
            Sphere(solid, q, (.033f - k*.006f)*s, bone, 6, 4);
            p = q;
        }
    }
}
static void HellHands(const Fx& f, float t, float a, float s) {
    V3 c = f.victim && IsDead(f.victim) ? PedPos(f.victim) : f.pos;
    V3 ground{c.x, c.y, f.pos.z - .97f};
    float rise = t < .3f ? t/.3f : 1, curl = t < .3f ? 0 : t < .45f ? (t-.3f)/.15f : 1, sink = Sink(t);
    for (int i = 0; i < 20; ++i) {                 // lubang gelap dan api
        float g = i*.314f, h = (.3f + .35f*fabsf(sinf(clockT*8 + i*1.9f)))*s*rise;
        V3 e0{cosf(g)*1.2f*s, sinf(g)*1.2f*s, .02f}, e1{cosf(g+.314f)*1.2f*s, sinf(g+.314f)*1.2f*s, .02f};
        Tri(solid, ground + V3{0,0,.02f}, ground + e0*rise, ground + e1*rise, Rgb(.12f, 0, 0, a*.85f));
        Tri(glow, ground + e0, ground + e1, ground + (e0+e1)*.5f + V3{0,0,h}, Rgb(1, .3f, .03f, a*.55f));
    }
    Ring(ground + V3{0,0,.05f}, 1.25f*s*rise, Rgb(1,.15f,.02f,a), .05f, clockT);
    uint32_t bone = Rgb(.9f, .85f, .7f, a);
    for (int i = 0; i < 5; ++i) {
        float g = i*1.2566f + .4f, reach = (1.f - .55f*curl)*.95f*s;
        V3 root = ground + V3{cosf(g)*.95f*s, sinf(g)*.95f*s, -.35f};
        float height = (.3f + (i&1)*.3f) * rise * s - sink*.75f;
        V3 wrist = ground + V3{cosf(g)*reach, sinf(g)*reach, height};
        BoneHand(root, wrist, c - wrist, curl, s, bone);
    }
    if (!f.victim) Figure(c - V3{0,0,sink*s}, s, Col(a*.8f));   // preview: figur pengganti
}

static void DrawOne(const Fx& f) {
    float t = f.age / cfg.duration, s = cfg.scale;
    float a = t > .8f ? (1-t)*5 : 1, rise = t < .55f ? t/.55f : 1;
    V3 p = f.pos, ground = p + V3{0,0,-.95f};
    uint32_t c = Col(a), soft = Col(a*.35f, .1f);
    Ring(ground, (.3f + rise*1.5f) * s, c, .05f, clockT);
    int n = (int)(30 * density);
    for (int i = 0; i < n; ++i) {
        float ph = fmodf(f.age*.6f + i*.137f, 1.f), ang = i*2.4f + f.age;
        Spark(ground + V3{cosf(ang)*(.4f+ph)*s, sinf(ang)*(.4f+ph)*s, ph*2.8f*s}, .045f, soft);
    }
    switch (f.type) {
    case 0: {
        float down = t < .25f ? t/.25f : 1, lift = t < .25f ? 0 : (t-.25f)/.75f * 3.f;
        V3 body = p + V3{0,0,lift};
        uint32_t red = Rgb(.95f, .12f, .15f, a), flame = Rgb(1, .1f, .05f, a*.4f);
        for (int i = 0; i < 4; ++i) {
            float g = i*1.5708f + .78f;
            V3 top = p + V3{cosf(g)*2.4f*s, sinf(g)*2.4f*s, 7.f};
            V3 hit = body + V3{cosf(g)*.2f, sinf(g)*.2f, .25f};
            Chain(top, top + (hit - top) * down, red);
        }
        for (int i = 0; i < 18; ++i) {                   // api merah di tanah
            float g = i*.349f, h = (.35f + .3f * fabsf(sinf(clockT*9 + i*1.7f))) * s;
            V3 base = ground + V3{cosf(g)*1.3f*s, sinf(g)*1.3f*s, 0}, side{-sinf(g)*.2f, cosf(g)*.2f, 0};
            Tri(glow, base - side, base + side, base + V3{0,0,h*1.6f}, flame);
        }
        if (down >= 1) { Figure(body, 1.15f*s, c); Ring(body + V3{0,0,.25f}, .3f*s, red, .045f); }
        break; }
    case 1: {
        uint32_t gold = Rgb(1, .77f, .23f, a), face = Rgb(1, .7f, .15f, a*.22f);
        float r = 1.6f*s; V3 apex = ground + V3{0,0,2.4f*s*rise};
        V3 b[4] = {ground+V3{r,0,0}, ground+V3{0,r,0}, ground+V3{-r,0,0}, ground+V3{0,-r,0}};
        for (int i = 0; i < 4; ++i) {
            Tri(glow, b[i], b[(i+1)%4], apex, face);
            Tube(solid, b[i], b[(i+1)%4], .035f, gold); Tube(solid, b[i], apex, .035f, gold);
        }
        if (rise >= 1) {
            Tube(glow, apex, apex + V3{0,0,6}, .07f, gold); Sphere(glow, apex, .2f*s, gold);
            Ring(apex + V3{0,0,1.5f}, .6f*s, gold); Ring(apex + V3{0,0,2.6f}, .9f*s, gold);
        }
        break; }
    case 2: {
        float r = .8f*s, h = 2.3f*s*rise;
        V3 q[4] = {{-r,-r,0}, {r,-r,0}, {r,r,0}, {-r,r,0}}, up{0,0,h};
        for (int i = 0; i < 4; ++i) {
            V3 lo = ground + q[i], nx = ground + q[(i+1)%4];
            Tube(solid, lo, nx, .035f, c); Tube(solid, lo+up, nx+up, .035f, c); Tube(solid, lo, lo+up, .035f, c);
            Quad(glow, lo, nx, nx+up, lo+up, Col(a*.12f));
        }
        Figure(p + V3{0,0,rise*.5f}, s, Col(a*.75f));
        break; }
    case 4: HellHands(f, t, a, s); break;
    default: {
        for (int i = 0; i < 4; ++i)
            Ring(p + V3{0,0,2.2f*s}, (.35f + i*.3f)*s*rise, Col(a, i*.1f), .045f, clockT*((i&1) ? 2 : -2));
        uint8_t* me = At<uint8_t*>(0xB6F5F0);
        Skull(p + V3{0,0,rise*2.2f*s}, .42f*s, c, me ? PedPos(me) - p : V3{0,1,0});
        }
    }
}

static void Cosmetics() {
    uint8_t* me = At<uint8_t*>(0xB6F5F0);
    if (!me || IsDead(me)) return;
    V3 p = PedPos(me);
    if (cfg.aura) for (int i = 0; i < 3; ++i) {
        float ph = fmodf(clockT*.5f + i/3.f, 1.f);
        Ring(p + V3{0,0,-.95f + ph*1.9f}, .55f, Col((1-ph)*.7f, i*.2f), .025f);
    }
    if (cfg.wpnAura && At<uint8_t>((uintptr_t)me + 0x718) > 0) {
        using Bone = void(__thiscall*)(void*, V3*, unsigned, bool);
        V3 hand; ((Bone)0x5E4280)(me, &hand, 24, false);
        Sphere(glow, hand, .11f, Col(.35f));
        for (int i = 0; i < 6; ++i) Spark(hand + V3{cosf(clockT*4+i)*.18f, sinf(clockT*4+i)*.18f, sinf(clockT*3+i*2)*.12f}, .025f, Col(.9f));
    }
    if (cfg.pet) {
        V3 q = p + V3{cosf(clockT)*1.1f, sinf(clockT)*1.1f, .7f + sinf(clockT*2.5f)*.12f};
        if (cfg.pet == 1) Skull(q, .17f, Col(1), p - q);
        else { Sphere(solid, q, .11f, Col(1)); Sphere(glow, q, .22f, Col(.3f)); }
    }
    for (auto& s : steps) if (s.age < 1.5f) Ring(s.pos, .1f + s.age*.25f, Col(1 - s.age/1.5f), .02f);
}

void RenderWorld() {
    uint8_t* me = At<uint8_t*>(0xB6F5F0);
    if (!me) return;
    HookPedOnce(me);
    Cosmetics();
    for (auto& f : fxs) if (f.live) DrawOne(f);
    Flush(solid); Flush(glow);
}

// Dipanggil sekali per frame dari Present: waktu efek dan tulisan ELIMINATED
void DrawEffects(ImDrawList* d, float dt) {
    for (auto& s : steps) s.age += dt;
    for (auto& f : fxs) if (f.live && (f.age += dt) >= cfg.duration) f.live = false;
    if (ImGui::GetIO().MouseDrawCursor) {
        std::string info = "Kematian terdeteksi: " + std::to_string(deaths) + " | milik saya: " + std::to_string(mineCount);
        d->AddText({20, ImGui::GetIO().DisplaySize.y * .6f}, IM_COL32(255, 220, 80, 255), info.c_str());
    }
    if (bannerTime > 0 && cfg.banner) {
        bannerTime -= dt;
        const char* text = "ELIMINATED";
        float size = 42, w = ImGui::GetFont()->CalcTextSizeA(size, 9999, 0, text).x;
        ImVec2 at{(ImGui::GetIO().DisplaySize.x - w) / 2, ImGui::GetIO().DisplaySize.y * .18f};
        ImU32 col = ImGui::ColorConvertFloat4ToU32({cfg.color[0], cfg.color[1], cfg.color[2], bannerTime > 1 ? 1.f : bannerTime < 0 ? 0.f : bannerTime});
        d->AddText(nullptr, size, {at.x+3, at.y+3}, IM_COL32_BLACK, text);
        d->AddText(nullptr, size, at, col, text);
    }
}
