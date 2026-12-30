#include "common.h"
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
static bool Project(V3 w, ImVec2& out) {
    using Fn = bool(__cdecl*)(const V3&, V3*, float*, float*, bool, bool);
    V3 s; float a, b;
    if (!((Fn)0x70CE30)(w, &s, &a, &b, false, false)) return false;
    out = {s.x, s.y}; return true;
}

struct Fx { V3 pos; float age; int type; bool live; };
static Fx fxs[MAX_FX];
struct Step { V3 pos; float age; };
static Step steps[24]; static int stepNext;
static struct { uint8_t flag; bool alive; } seen[512];
static uint8_t* lastPlayer;
static std::vector<char> wav;
static float bannerTime, density = 1.f, clockT;

static void Play(int type) {
    if (!cfg.sound) return;
    PlaySoundA(nullptr, nullptr, 0);   // hentikan dulu sebelum buffer diubah
    std::ifstream f(assetDir + "fx" + std::to_string(type + 1) + ".wav", std::ios::binary);
    wav.assign(std::istreambuf_iterator<char>(f), {});
    if (wav.size() <= 44) return;
    for (size_t i = 44; i + 1 < wav.size(); i += 2) {
        int16_t s; memcpy(&s, &wav[i], 2); s = (int16_t)(s * cfg.volume); memcpy(&wav[i], &s, 2);
    }
    PlaySoundA(wav.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

static void Spawn(V3 p, int type) {
    int slot = 0;
    for (int i = 0; i < MAX_FX; ++i) {
        if (!fxs[i].live) { slot = i; break; }
        if (fxs[i].age > fxs[slot].age) slot = i;
    }
    fxs[slot] = {p, 0.f, type, true};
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
    for (int i = 0; i < pool->size && i < 512; ++i) {
        uint8_t flag = pool->flags[i];
        uint8_t* p = pool->objects + i * PED_SIZE;
        if ((flag & 0x80) || p == me) { seen[i].alive = false; continue; }
        bool dead = IsDead(p);
        if (cfg.enabled && seen[i].alive && seen[i].flag == flag && dead &&
            (!cfg.onlyMine || At<uint8_t*>((uintptr_t)p + 0x764) == me)) {
            Spawn(PedPos(p), PickFx()); bannerTime = 1.8f;
        }
        seen[i] = {flag, !dead};
    }
    V3 pos = PedPos(me);
    static V3 last;
    float dx = pos.x - last.x, dy = pos.y - last.y;
    if (cfg.steps && dx*dx + dy*dy > 0.8f) {
        steps[stepNext++ % 24] = {{pos.x, pos.y, pos.z - 0.95f}, 0.f}; last = pos;
    }
}

static ImU32 Col(float alpha, float hueShift = 0) {
    float r = cfg.color[0], g = cfg.color[1], b = cfg.color[2];
    if (cfg.rainbow) ImGui::ColorConvertHSVtoRGB(fmodf(clockT * 0.25f + hueShift, 1.f), 0.8f, 1.f, r, g, b);
    return ImGui::ColorConvertFloat4ToU32({r, g, b, alpha < 0 ? 0 : alpha > 1 ? 1 : alpha});
}
static void Line(ImDrawList* d, V3 a, V3 b, ImU32 c, float w = 2.f) {
    ImVec2 p, q;
    if (!Project(a, p) || !Project(b, q)) return;
    d->AddLine(p, q, (c & 0x00FFFFFF) | ((c >> 26) << 24), w * 4);  // glow
    d->AddLine(p, q, c, w);
}
static void Ring(ImDrawList* d, V3 c, float r, ImU32 col, int n = 24, float rot = 0) {
    for (int i = 0; i < n; ++i) {
        float a = rot + i * 6.2832f / n, b = rot + (i + 1) * 6.2832f / n;
        Line(d, c + V3{cosf(a)*r, sinf(a)*r, 0}, c + V3{cosf(b)*r, sinf(b)*r, 0}, col);
    }
}
static void Orb(ImDrawList* d, V3 w, float px, ImU32 c) {
    ImVec2 p;
    if (Project(w, p)) { d->AddCircleFilled(p, px * 2.2f, c & 0x30FFFFFF); d->AddCircleFilled(p, px, c); }
}
// Representasi karakter: figur hologram (bukan salinan model ped)
static void Figure(ImDrawList* d, V3 o, float s, ImU32 c) {
    auto P = [&](float x, float z) { return o + V3{x * s, 0, z * s}; };
    Line(d, P(0,0), P(0,.6f), c, 7); Orb(d, P(0,.85f), 9 * s, c);
    Line(d, P(0,.5f), P(-.45f,.05f), c, 4); Line(d, P(0,.5f), P(.45f,.05f), c, 4);
    Line(d, P(0,0), P(-.22f,-.8f), c, 5); Line(d, P(0,0), P(.22f,-.8f), c, 5);
}
static void Skull(ImDrawList* d, V3 w, float r, ImU32 c) {
    ImVec2 p, q;
    if (!Project(w, p) || !Project(w + V3{0, 0, r}, q)) return;
    float s = fabsf(p.y - q.y); if (s < 3) return;
    d->AddCircleFilled(p, s, c);
    d->AddRectFilled({p.x - s*.55f, p.y + s*.5f}, {p.x + s*.55f, p.y + s*1.3f}, c, s*.2f);
    ImU32 k = IM_COL32(10, 0, 20, 230);
    d->AddCircleFilled({p.x - s*.4f, p.y}, s*.27f, k); d->AddCircleFilled({p.x + s*.4f, p.y}, s*.27f, k);
    d->AddTriangleFilled({p.x, p.y + s*.3f}, {p.x - s*.14f, p.y + s*.6f}, {p.x + s*.14f, p.y + s*.6f}, k);
}
static void Chain(ImDrawList* d, V3 top, V3 end, ImU32 c) {
    for (int i = 0; i < 16; ++i) {           // mata rantai selang-seling
        float t = (i + .5f) / 16;
        V3 m{top.x + (end.x-top.x)*t, top.y + (end.y-top.y)*t, top.z + (end.z-top.z)*t};
        ImVec2 p;
        if (!Project(m, p)) continue;
        ImVec2 q;
        if (!Project(m + V3{0, 0, .16f}, q)) continue;
        float h = fabsf(p.y - q.y) + 2;
        d->AddEllipse(p, {(i & 1) ? h*.25f : h*.6f, h}, c, 0, 12, h*.28f + 1);
    }
}

static void DrawOne(ImDrawList* d, const Fx& f) {
    float t = f.age / cfg.duration, s = cfg.scale;
    float a = t > .8f ? (1 - t) * 5 : 1, rise = t < .55f ? t / .55f : 1;
    V3 p = f.pos, ground = p + V3{0, 0, -.95f};
    ImU32 c = Col(a), soft = Col(a * .45f, .1f);
    Ring(d, ground, (.3f + rise * 1.5f) * s, c, 32, clockT);
    int n = (int)(36 * density);
    for (int i = 0; i < n; ++i) {
        float ph = fmodf(f.age * .6f + i * .137f, 1.f), ang = i * 2.4f + f.age;
        Orb(d, ground + V3{cosf(ang)*(.4f + ph)*s, sinf(ang)*(.4f + ph)*s, ph * 2.8f * s}, 2.5f, soft);
    }
    switch (f.type) {
    case 0: {                                    // rantai turun, lalu mengangkat figur
        float down = t < .25f ? t / .25f : 1, lift = t < .25f ? 0 : (t - .25f) / .75f * 3.f;
        V3 body = p + V3{0, 0, lift};
        ImU32 red = IM_COL32(235, 35, 45, (int)(255 * (a < 0 ? 0 : a)));
        for (int i = 0; i < 4; ++i) {
            float g = i * 1.5708f + .78f;
            V3 top = p + V3{cosf(g)*2.2f*s, sinf(g)*2.2f*s, 7.f};
            V3 hit = body + V3{cosf(g)*.2f, sinf(g)*.2f, .2f};
            Chain(d, top, {top.x + (hit.x-top.x)*down, top.y + (hit.y-top.y)*down, top.z + (hit.z-top.z)*down}, red);
        }
        if (down >= 1) { Figure(d, body, 1.15f * s, c); Ring(d, body + V3{0,0,.2f}, .45f*s, red, 16); }
        break; }
    case 1: {                                    // piramida + sinar
        ImU32 gold = IM_COL32(255, 196, 60, (int)(255 * (a < 0 ? 0 : a)));
        float r = 1.6f * s; V3 apex = ground + V3{0, 0, 2.4f * s * rise};
        V3 b[4] = {ground+V3{r,0,0}, ground+V3{0,r,0}, ground+V3{-r,0,0}, ground+V3{0,-r,0}};
        for (int i = 0; i < 4; ++i) {
            ImVec2 x, y, z;
            if (Project(b[i], x) && Project(b[(i+1)%4], y) && Project(apex, z))
                d->AddTriangleFilled(x, y, z, (gold & 0x00FFFFFF) | (((gold >> 24) / 5) << 24));
            Line(d, b[i], b[(i+1)%4], gold); Line(d, b[i], apex, gold);
        }
        if (rise >= 1) { Line(d, apex, apex + V3{0,0,6}, gold, 4); Ring(d, apex + V3{0,0,1.5f}, .6f*s, gold); }
        break; }
    case 2: {                                    // kubus neon
        float r = .8f * s, h = 2.3f * s * rise;
        V3 q[4] = {{-r,-r,0}, {r,-r,0}, {r,r,0}, {-r,r,0}};
        for (int i = 0; i < 4; ++i) {
            V3 lo = ground + q[i], nx = ground + q[(i+1)%4];
            Line(d, lo, nx, c); Line(d, lo + V3{0,0,h}, nx + V3{0,0,h}, c); Line(d, lo, lo + V3{0,0,h}, c);
        }
        Figure(d, p + V3{0, 0, rise * .5f}, s, soft);
        break; }
    default:                                     // portal + tengkorak
        for (int i = 0; i < 4; ++i)
            Ring(d, p + V3{0, 0, 2.2f * s}, (.35f + i * .3f) * s * rise, Col(a, i * .1f), 24, clockT * (i & 1 ? 2 : -2));
        Skull(d, p + V3{0, 0, rise * 2.2f * s}, .45f * s, c);
    }
}

static void Cosmetics(ImDrawList* d, float dt) {
    uint8_t* me = At<uint8_t*>(0xB6F5F0);
    if (!me || IsDead(me)) return;
    V3 p = PedPos(me);
    if (cfg.aura) for (int i = 0; i < 3; ++i) {
        float ph = fmodf(clockT * .5f + i / 3.f, 1.f);
        Ring(d, p + V3{0, 0, -.95f + ph * 1.9f}, .55f, Col(1 - ph, i * .2f));
    }
    if (cfg.wpnAura && At<uint8_t>((uintptr_t)me + 0x718) > 0) {
        using Bone = void(__thiscall*)(void*, V3*, unsigned, bool);
        V3 hand; ((Bone)0x5E4280)(me, &hand, 24, false);
        Orb(d, hand, 5, Col(.8f));
        for (int i = 0; i < 6; ++i) Orb(d, hand + V3{cosf(clockT*4+i)*.18f, sinf(clockT*4+i)*.18f, sinf(clockT*3+i*2)*.12f}, 2, Col(.9f));
    }
    if (cfg.pet) {
        V3 q = p + V3{cosf(clockT)*1.1f, sinf(clockT)*1.1f, .7f + sinf(clockT*2.5f)*.12f};
        if (cfg.pet == 1) Skull(d, q, .18f, Col(.95f)); else Orb(d, q, 9, Col(.95f));
    }
    for (auto& s : steps) if (s.age < 1.5f) { s.age += dt; Ring(d, s.pos, .1f + s.age * .25f, Col(1 - s.age / 1.5f), 12); }
}

void DrawEffects(ImDrawList* d, float dt) {
    Cosmetics(d, dt);
    for (auto& f : fxs) if (f.live) {
        DrawOne(d, f); f.age += dt;
        if (f.age >= cfg.duration) f.live = false;
    }
    if (bannerTime > 0 && cfg.banner) {
        bannerTime -= dt;
        const char* text = "ELIMINATED";
        float size = 42, w = ImGui::GetFont()->CalcTextSizeA(size, 9999, 0, text).x;
        ImVec2 at{(ImGui::GetIO().DisplaySize.x - w) / 2, ImGui::GetIO().DisplaySize.y * .18f};
        d->AddText(nullptr, size, {at.x + 3, at.y + 3}, IM_COL32_BLACK, text);
        d->AddText(nullptr, size, at, Col(bannerTime), text);
    }
}
