#define _SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS
#include "common.h"
#include <cstdio>
#include <vector>
#include <mutex>
#include <thread>
#include <chrono>
#include <algorithm>
#include <objidl.h>
#include <shlwapi.h>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>
#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "gdiplus.lib")
#include <cstdlib>
#include <cstring>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")

static const int ICON[] = {0, 1, 11, 4, 7, 8, 9, 10};
static const char* PAGES[] = {"Dashboard", "Kill Effects", "Spotify", "Aura", "Sounds", "Favorites", "Settings", "About"};

#define FIELDS(X) X(fx) X(favorites) X(pet) X(aura) X(wpnAura) X(steps) X(enabled) X(onlyMine) X(randomFav) X(rainbow) X(sound) X(banner) X(cycle) X(streak) X(theme) X(mark) X(killAura) X(hud) X(cross)
void SaveConfig() {
    FILE* f = fopen((assetDir + "config.ini").c_str(), "w");
    if (!f) return;
    #define W(n) fprintf(f, #n "=%d\n", cfg.n);
    FIELDS(W)
    fprintf(f, "visual=%f %f %f %f %f %f\n", cfg.color[0], cfg.color[1], cfg.color[2], cfg.scale, cfg.duration, cfg.volume);
    fprintf(f, "weapon=%f %f\n", cfg.wpnUp, cfg.wpnFwd);
    fclose(f);
}
void LoadConfig() {
    FILE* f = fopen((assetDir + "config.ini").c_str(), "r");
    if (!f) return;
    char line[160];
    while (fgets(line, sizeof line, f)) {
        #define R(n) sscanf(line, #n "=%d", &cfg.n);
        FIELDS(R)
        sscanf(line, "weapon=%f %f", &cfg.wpnUp, &cfg.wpnFwd);
        sscanf(line, "visual=%f %f %f %f %f %f", &cfg.color[0], &cfg.color[1], &cfg.color[2], &cfg.scale, &cfg.duration, &cfg.volume);
    }
    fclose(f);
    if (cfg.fx < 0 || cfg.fx >= FX_COUNT) cfg.fx = 0;
    if (!(cfg.duration >= 1.f && cfg.duration <= 8.f)) cfg.duration = 3.5f;
}

void SetupStyle() {
    ImGuiIO& fontIo = ImGui::GetIO();                     // huruf tebal bawaan Windows
    const char* font = "C:\\Windows\\Fonts\\segoeuib.ttf";
    if (GetFileAttributesA(font) != INVALID_FILE_ATTRIBUTES) fontIo.Fonts->AddFontFromFileTTF(font, 17.f);
    ImGuiStyle& s = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    s.WindowRounding = 14; s.FrameRounding = 8; s.ChildRounding = 10; s.GrabRounding = 8;
    s.FramePadding = {10, 7}; s.ItemSpacing = {10, 10};
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = {.03f, .02f, .06f, .96f}; c[ImGuiCol_ChildBg] = {.07f, .05f, .12f, .72f};
    c[ImGuiCol_Button] = {.28f, .08f, .5f, 1}; c[ImGuiCol_ButtonHovered] = {.15f, .45f, 1, 1};
    c[ImGuiCol_ButtonActive] = {.85f, .1f, .25f, 1}; c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] = {1, .78f, .25f, 1};
    c[ImGuiCol_FrameBg] = {.13f, .09f, .22f, 1};
}

static float Anim(const char* key, float target, float speed = 12) {   // nilai yang bergerak halus
    float* v = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID(key), target);
    float k = ImGui::GetIO().DeltaTime * speed;
    *v += (target - *v) * (k > 1 ? 1 : k);
    return *v;
}
static ImU32 Mix(ImVec4 a, ImVec4 b, float t, float alpha = 1) {
    return ImGui::GetColorU32(ImVec4(a.x+(b.x-a.x)*t, a.y+(b.y-a.y)*t, a.z+(b.z-a.z)*t, (a.w+(b.w-a.w)*t)*alpha));
}
static void Toggle(const char* label, int& v) {          // sakelar geser
    ImVec2 p = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton(label, {46 + 10 + ImGui::CalcTextSize(label).x, 24})) v = !v;
    ImGui::PushID(label);
    float t = Anim("t", v ? 1.f : 0.f);
    ImGui::PopID();
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x+46, p.y+24}, Mix({.16f,.12f,.25f,1}, {.55f,.15f,.95f,1}, t), 12);
    d->AddCircleFilled({p.x+12+22*t, p.y+12}, 9, Mix({.6f,.6f,.7f,1}, {1,.82f,.35f,1}, t));
    d->AddText({p.x+56, p.y+4}, ImGui::GetColorU32(ImGuiCol_Text), label);
}
static void Card(int i) {
    ImGui::PushID(i); ImGui::BeginGroup();
    ImVec2 p = ImGui::GetCursorScreenPos(), q{p.x+160, p.y+92};
    if (ImGui::InvisibleButton("card", {160, 92})) { cfg.fx = i; cfg.randomFav = 0; SaveConfig(); PreviewEffect(i); }
    float h = Anim("h", ImGui::IsItemHovered() ? 1.f : 0.f), s = Anim("s", cfg.fx == i ? 1.f : 0.f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    float lift = h * 3, t = (float)ImGui::GetTime();
    p.y -= lift; q.y -= lift;
    d->AddRectFilled(p, q, Mix({.09f,.06f,.16f,1}, {.24f,.08f,.45f,1}, s > h ? s : h), 12);
    d->AddRect(p, q, Mix({.3f,.2f,.5f,1}, {.35f,.6f,1,1}, s), 12, 0, 1 + s);
    static const ImVec4 tint[FX_COUNT] = {{1,.2f,.25f,1}, {1,.78f,.25f,1}, {.25f,.9f,1,1}, {.75f,.35f,1,1}, {.75f,.4f,.18f,1}, {.85f,.68f,.4f,1}, {.3f,1,.5f,1}, {.65f,.4f,.2f,1}, {.6f,.3f,1,1}, {.6f,.8f,1,1}, {.4f,1,.75f,1}, {1,.45f,.75f,1}, {.9f,.12f,.1f,1}, {.6f,.9f,1,1}, {1,.45f,.05f,1}, {.6f,.6f,1,1}, {.7f,.5f,1,1}, {1,.35f,0,1}};
    ImVec2 c{p.x+80, p.y+34};
    ImU32 col = ImGui::GetColorU32(tint[i]);
    d->AddCircle(c, 20 + 2*sinf(t*3+i), col, 3 + i, 2);      // ikon berputar halus
    d->AddNgonFilled(c, 9 + 3*h, col, 3 + i);
    ImVec2 ts = ImGui::CalcTextSize(FX_NAME[i]);
    d->AddText({c.x - ts.x/2, p.y+66}, ImGui::GetColorU32(ImGuiCol_Text), FX_NAME[i]);
    if (ImGui::Button((cfg.favorites & (1<<i)) ? "* Favorit" : "+ Favorit", {160, 24})) cfg.favorites ^= 1 << i;
    ImGui::EndGroup(); ImGui::PopID();
}
// ===== Preview beranimasi di dalam menu =====
static void Demo(int fx, int aura) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetCursorScreenPos(), e{o.x + 250, o.y + 240};
    ImGui::Dummy({250, 240});
    d->AddRectFilledMultiColor(o, e, IM_COL32(16,20,40,255), IM_COL32(16,20,40,255), IM_COL32(46,36,70,255), IM_COL32(46,36,70,255));
    d->PushClipRect(o, e, true);
    float T = (float)ImGui::GetTime(), t = fmodf(T/3.5f, 1.f), g = o.y + 205, x = o.x + 125;
    d->AddEllipseFilled({x, g}, {80, 12}, IM_COL32(0,0,0,140));
    auto ease = [](float v) { v = v < 0 ? 0 : v > 1 ? 1 : v; return v*v*(3 - 2*v); };
    auto man = [&](float cx, float cy, float arm, ImU32 c) {      // cy = posisi kaki
        d->AddCircleFilled({cx, cy - 92}, 11, c); d->AddLine({cx, cy - 80}, {cx, cy - 42}, c, 9);
        for (int s = -1; s <= 1; s += 2) {
            d->AddLine({cx, cy - 74}, {cx + s*(14 + 12*sinf(arm)), cy - 74 + 30*cosf(arm)}, c, 6);
            d->AddLine({cx, cy - 42}, {cx + s*13.f, cy - 2}, c, 7);
        }
    };
    ImU32 body = IM_COL32(225,225,240,255);
    if (aura >= 0) {
        if (aura == 4) for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 16; ++i) {
            float k = i/15.f, fl = sinf(T*2.6f)*8;
            d->AddBezierQuadratic({x, g - 70}, {x + s*(20 + 62*k), g - 120 + 40*k*k - fl}, {x + s*(30 + 60*k), g - 75 + 55*k - fl}, IM_COL32(255, 245 - i*4, 225 - i*9, 230), 4);
        }
        auto hue = [&](float h, int al) { float r, gg, b; ImGui::ColorConvertHSVtoRGB(fmodf(fmodf(h, 1.f) + 1, 1.f), .85f, 1, r, gg, b); return IM_COL32((int)(r*255), (int)(gg*255), (int)(b*255), al); };
        man(x, g, .35f, body);
        if (aura == 5) for (int i = 0; i < 14; ++i) { float fx0 = x - 42 + i*6.5f, h = 95 + 45*fabsf(sinf(T*11 + i*2.3f)); d->AddTriangleFilled({fx0 - 9, g}, {fx0 + 9, g}, {fx0 + sinf(T*7 + i)*6, g - h}, IM_COL32(255,205,30,60)); }
        if (aura == 6) for (int i = 0; i < 60; ++i) { float q = i*2.4f + T*.8f, r = 25.f + i%45; d->AddCircleFilled({x + cosf(q)*r, g - 60 + sinf(i*7.f)*55 + sinf(q)*9}, 2, hue(.55f + i*.006f, 255)); }
        if (aura == 7) for (int i = 0; i < 40; ++i) { float ph = fmodf(T*.25f + i*.618f, 1.f); d->AddEllipseFilled({x + sinf(i*2.4f + T)*55, g - 135 + ph*135}, {4, 2.5f}, IM_COL32(255,150,200,255), T*3 + i); }
        if (aura == 8) for (int i = 0; i < 6; ++i) { ImVec2 pt{x, g - 100 + i*12.f}; for (int k = 0; k < 5; ++k) { ImVec2 q{pt.x + (i & 1 ? 11.f : -11.f) + sinf(floorf(T*12) + i + k*7)*8, pt.y + (g - pt.y)*.3f}; d->AddLine(pt, q, IM_COL32(200,110,255,255), 2); pt = q; } }
        if (aura == 9) { for (int i = 0; i < 30; ++i) { float ph = fmodf(T*.5f + i*.618f, 1.f); d->AddCircleFilled({x + sinf(i*2.4f)*30, g - ph*140}, 8 + 8*ph, IM_COL32(15,0,25,(int)(170*(1-ph)))); }
            d->AddCircleFilled({x - 6, g - 118}, 3, IM_COL32(255,20,20,255)); d->AddCircleFilled({x + 6, g - 118}, 3, IM_COL32(255,20,20,255)); }
        if (cfg.wpnAura) { d->AddLine({x + 14, g - 45}, {x + 62, g - 52}, IM_COL32(90,90,100,255), 6);
            for (int i = 0; i < 24; ++i) d->AddCircleFilled({x + 14 + i*2.f, g - 45 - i*.29f + sinf(i*.8f - T*9)*7}, 2.2f, hue(cfg.wpnAura == 7 ? i*.04f - T : cfg.wpnAura == 6 ? .55f : cfg.wpnAura == 2 ? .06f : cfg.wpnAura == 5 ? .33f : .75f, 255)); }
        if (cfg.steps) for (int i = 0; i < 4; ++i) { float ph = fmodf(T*.6f + i*.25f, 1.f); ImVec2 m{x - 25 - ph*80, g + 2 + (i & 1)*7.f}; int al = (int)(255*(1 - ph));
            d->AddEllipse(m, {6 + (cfg.steps == 6 ? ph*16 : 0), 3 + (cfg.steps == 6 ? ph*6 : 0)}, hue(cfg.steps == 6 ? .55f : cfg.steps == 3 ? i*.25f + T*.2f : cfg.steps == 5 ? .9f : .07f, al), 0, 0, 3); }
        if (aura == 2) for (int i = 0; i < 70; ++i) { float ph = fmodf(T*1.2f + i*.618f, 1.f);
            d->AddCircleFilled({x + sinf(i*2.4f)*22*(1 - ph*.6f), g - (i%9)*11 - ph*30}, 5*(1 - ph), IM_COL32(255, (int)(200*(1-ph)) + 30, 20, (int)(190*(1-ph)))); }
        if (aura == 3) for (int i = 0; i < 7; ++i) { ImVec2 p{x + sinf(i*5.f)*24, g - 10 - i*14.f};
            for (int k = 0; k < 4; ++k) { ImVec2 q{p.x + sinf(floorf(T*14) + i*3 + k*9)*11, p.y - 7}; d->AddLine(p, q, IM_COL32(120,200,255,255), 2); p = q; } }
    } else if (fx == 12) {
        float up = ease((t - .1f)/.25f), shut = ease((t - .53f)/.09f), down = ease((t - .78f)/.17f)*90;
        d->AddEllipseFilled({x, g}, {85*up, 15*up}, IM_COL32(60,5,0,230));
        if (t < .61f) man(x, g, 1.8f + sinf(T*9)*.5f, body);
        for (int s = -1; s <= 1; s += 2) { float cx = x + s*(75 - 45*shut), top = g - (60 + 55*shut)*up + down;
            if (down < 80) { d->AddBezierQuadratic({cx, g}, {cx + s*45.f, g - 60*up + down}, {x + s*(45 - 45*shut), top}, IM_COL32(110,25,25,255), 20*up);
                for (int k = 1; k <= 5; ++k) { float v = k/6.f; ImVec2 p{cx + (x + s*(45 - 45*shut) - cx)*v, g + (top - g)*v}; d->AddTriangleFilled({p.x, p.y - 7}, {p.x, p.y + 7}, {p.x - s*22.f, p.y}, IM_COL32(245,232,180,255)); } } }
    } else if (fx >= 8) {
        float lift = fx == 10 ? ease((t - .3f)/.5f)*90 : fx == 11 ? ease((t - .25f)/.5f)*40 : fx == 8 ? ease((t - .25f)/.6f)*60 : 0;
        bool gone = (fx == 9 && t > .7f) || (fx == 11 && t > .75f) || (fx == 113 && t > .7f) || (fx == 114 && t > .5f) || (fx == 8 && t > .85f);
        if (fx == 112 && t > .45f) d->AddEllipseFilled({x, g - 4}, {46, 6}, body);
        else if (!gone) man(x, g - lift, fx == 113 ? .3f : 1.6f + sinf(T*9)*.7f, fx == 9 && t > .35f ? IM_COL32(25,22,22,255) : body);
        else for (int i = 0; i < 40; ++i) { float q = t - .5f; d->AddNgonFilled({x + cosf(i*2.4f)*220*q, g - 80 + sinf(i*3.7f)*50 + 200*q*q}, 3.5f, ImGui::GetColorU32(ImVec4(.5f + .5f*sinf(i*1.f), .6f, .5f + .5f*cosf(i*1.f), 1)), 4); }
        if (fx == 8) { d->AddCircleFilled({x, o.y + 60}, 20, IM_COL32_BLACK); for (int i = 1; i <= 3; ++i) d->AddEllipse({x, o.y + 60}, {20 + i*14.f, 5 + i*4.f}, IM_COL32(180,90,255,230), T*i*.4f, 0, 2); }
        if (fx == 9 && t > .18f && t < .55f) { ImVec2 p{x, o.y}; for (int k = 1; k <= 8; ++k) { ImVec2 q{x + sinf(floorf(T*18) + k*4)*16, o.y + (g - 90 - o.y)*k/8}; d->AddLine(p, q, IM_COL32(190,220,255,255), 4); p = q; } }
        if (fx == 10) { d->AddEllipseFilled({x, o.y + 45}, {55, 13}, IM_COL32(170,180,200,255)); d->AddCircleFilled({x, o.y + 33}, 16, IM_COL32(90,230,255,190)); if (t > .25f && t < .82f) d->AddTriangleFilled({x, o.y + 50}, {x - 55, g}, {x + 55, g}, IM_COL32(120,255,180,55)); }
        if (fx == 112) { float y = g - 45 - 170*(1 - ease((t - .25f)/.2f)) - 180*ease((t - .72f)/.2f); d->AddRectFilled({x - 45, y}, {x + 45, y + 35}, IM_COL32(238,175,135,255), 16); d->AddRectFilled({x - 14, y - 90}, {x + 14, y + 5}, IM_COL32(238,175,135,255), 10); }
        if (fx == 113 && t < .7f) for (int i = -3; i <= 3; ++i) d->AddTriangleFilled({x + i*14.f - 9, g}, {x + i*14.f + 9, g}, {x + i*18.f, g - ease(t/.35f)*(120 - abs(i)*22)}, IM_COL32(170,225,255,120));
        if (fx == 114) { float y = o.y + 25 + 150*ease((t - .32f)/.18f); d->AddLine({x - 48, o.y}, {x - 48, g}, IM_COL32(110,70,40,255), 7); d->AddLine({x + 48, o.y}, {x + 48, g}, IM_COL32(110,70,40,255), 7); d->AddQuadFilled({x - 44, y}, {x + 44, y}, {x + 44, y + 14}, {x - 44, y + 34}, IM_COL32(190,200,215,255)); }
    } else if (fx == 6) {                                          // lonceng
        float down = 1 - ease(t/.2f), hit = 0, shake = 0;
        for (int k = 0; k < 5; ++k) { float q = t - (.3f + .093f*k); if (q >= 0 && q < .07f) { hit = 1 - q/.07f; shake = sinf(q*700)*4*hit; } }
        man(x, g, 1.4f + hit, body);
        if (t < .76f) {
            float cx = x + shake, top = g - 150 - down*160, bot = g - down*160;
            ImVec2 p[9] = {{cx-62,bot}, {cx-48,bot-30}, {cx-42,top+50}, {cx-28,top+12}, {cx,top}, {cx+28,top+12}, {cx+42,top+50}, {cx+48,bot-30}, {cx+62,bot}};
            d->AddConvexPolyFilled(p, 9, IM_COL32(40,230,120,70 + (int)(60*hit)));
            d->AddPolyline(p, 9, IM_COL32(150,255,170,255), ImDrawFlags_Closed, 3);
            for (int k = 0; k < 8; ++k) d->AddNgon({cx - 38 + k*11.f, top + 70}, 4, IM_COL32(150,255,170,220), 3 + k%3, 1.5f);
        } else for (int i = 0; i < 30; ++i) { float q = (t - .76f)*4; ImVec2 p{x + cosf(i*2.4f)*(40 + 130*q), g - 80 + sinf(i*3.7f)*60 + 140*q*q};
            d->AddTriangleFilled(p, {p.x + 9, p.y + 3}, {p.x + 2, p.y + 11}, IM_COL32(90,255,140,200)); }
    } else if (fx == 4) {                                          // besi karatan
        float up = ease((t - .2f)/.1f), sp = ease((t - .53f)/.14f)*26, lift = up*30;
        if (t < .55f) man(x, g - lift, 1.2f + sinf(T*9), body);
        else if (t < .75f) for (int s = -1; s <= 1; s += 2) { d->PushClipRect({s < 0 ? o.x : x + sp, o.y}, {s < 0 ? x - sp : e.x, e.y}, true); man(x + s*sp, g - lift, 1.8f, body); d->PopClipRect(); }
        else for (int i = 0; i < 40; ++i) { float q = (t - .75f)*4; d->AddCircleFilled({x + cosf(i*2.4f)*90*q, g - 90 + sinf(i*3.1f)*40 + 120*q*q}, 3.5f, IM_COL32(170,10,15,255)); }
        for (int s = -1; s <= 1; ++s) d->AddTriangleFilled({x + s*55.f - 7, g}, {x + s*55.f + 7, g}, {x + s*(55 - 50*up + sp*2), g - 150*up}, IM_COL32(130,75,40,255));
    } else {
        float lift = fx == 0 || fx == 5 || fx == 1 ? ease((t - .25f)/.6f)*45 : fx == 7 ? -ease((t - .86f)/.12f)*40 : 0;
        if (!(fx == 2 && t > .56f) && !(fx == 0 && t > .74f)) man(x, g - lift, fx == 7 ? .1f : fx == 5 ? 2.6f : 1.8f + sinf(T*8)*.5f, body);
        ImU32 col = fx == 0 ? IM_COL32(230,40,50,255) : fx == 1 ? IM_COL32(255,200,60,255) : fx == 2 ? IM_COL32(80,220,255,255) : fx == 3 ? IM_COL32(190,90,255,255) : IM_COL32(190,140,85,255);
        if (fx == 0) { for (int i = 0; i < 10; ++i) { float q = i*.628f + T*2, k = ease((t - .34f - i*.02f)/.06f), r = 85*(1 - k) + 22; ImVec2 c0{x + cosf(q)*r, g - 65 - lift + sinf(q)*r*.6f}, c1{c0.x + cosf(q)*26, c0.y + sinf(q)*16}; if (t < .74f) { d->AddLine(c0, c1, IM_COL32(215,230,255,255), 3); d->AddCircleFilled(c1, 3, IM_COL32(255,190,50,255)); } }
            if (t > .55f) { float y = o.y - 20 + (g - 20 - o.y)*ease((t - .62f)/.11f); d->AddTriangleFilled({x - 9, y - 30}, {x + 9, y - 30}, {x, y + 10}, IM_COL32(240,245,255,255)); d->AddRectFilled({x - 9, y - 100}, {x + 9, y - 30}, IM_COL32(200,215,240,255)); d->AddRectFilled({x - 30, y - 108}, {x + 30, y - 100}, IM_COL32(255,195,60,255)); } }
        if (fx == 1) { d->AddCircleFilled({x, o.y + 55}, 20, IM_COL32(20,8,30,255)); d->AddTriangleFilled({x, o.y + 30}, {x - 48, o.y + 135}, {x + 48, o.y + 135}, IM_COL32(20,8,30,235));
            for (int s = -1; s <= 1; s += 2) d->AddCircleFilled({x + s*7.f, o.y + 56}, 3, IM_COL32(180,90,255,255));
            float q = -1.9f + 3.5f*ease((t - .46f)/.12f); d->PathArcTo({x, g - 75}, 62, q - .9f, q + .2f); d->PathStroke(IM_COL32(220,200,255,255), 0, 5); }
        if (fx == 2) { float k = (t - .15f)/.4f;
            if (k > 0 && k < 1) { ImVec2 m{x + 100*(1 - k*k), o.y + (g - 80 - o.y)*k*k};
                for (int i = 8; i >= 0; --i) d->AddCircleFilled({m.x + i*9.f, m.y - i*8.f}, 18.f - i*1.6f, IM_COL32(255, 200 - i*18, 30, 230 - i*22)); }
            else if (t >= .55f) { float q = (t - .55f)*3; d->AddCircle({x, g - 40}, 20 + 120*q, IM_COL32(255,150,30,(int)(255*fmaxf(0, 1 - q))), 0, 6);
                for (int i = 0; i < 45; ++i) d->AddCircleFilled({x + cosf(i*2.4f)*110*q, g - 70 + sinf(i*3.7f)*40 + 110*q*q}, 4, IM_COL32(255, 80 + i*3, 20, 255)); } }
        if (fx == 3) { d->AddEllipseFilled({x, g}, {75, 14}, IM_COL32(20,5,45,230)); for (int n = -2; n <= 2; ++n) { ImVec2 p{x + n*34.f, g}; for (int k = 1; k <= 10; ++k) { float u = k/10.f; ImVec2 q{x + n*34.f*(1 - u*u) + sinf(T*3 + n + u*5)*14*u, g - u*(95 - abs(n)*8)*ease(t/.3f)}; d->AddLine(p, q, IM_COL32(110 + k*8, 40, 170, 255), 12 - k); p = q; } }
            d->AddEllipseFilled({x, o.y + 40}, {32, 16}, IM_COL32(40,230,210,230)); d->AddEllipseFilled({x + sinf(T)*8, o.y + 40}, {5, 14}, IM_COL32(5,0,15,255)); }
        if (fx == 5) { d->AddLine({x, o.y}, {x, g - lift - 80}, col, 4); d->AddCircle({x, g - lift - 80}, 8, col, 0, 3); }
        if (fx == 7) { float lid = ease((t - .66f)/.16f); d->AddRectFilled({x - 40, g - 22 - lift}, {x + 40, g - lift}, IM_COL32(120,70,30,255), 4);
            d->AddRectFilled({x - 40, g - 130 + lid*25}, {x + 40, g - 22}, IM_COL32(120,70,30,(int)(240*lid)), 8);
            if (t > .72f) d->AddText({x - 12, g - 165}, IM_COL32_WHITE, "RIP"); }
    }
    d->PopClipRect();
    d->AddRect(o, e, IM_COL32(90,140,255,200), 12, 0, 2);
}

static void Cards(bool onlyFav) {
    int n = 0;
    for (int i = 0; i < FX_COUNT; ++i) {
        if (onlyFav && !(cfg.favorites & (1<<i))) continue;
        if (n++ % 2) ImGui::SameLine();
        Card(i);
    }
    if (!n) ImGui::TextDisabled("Belum ada favorit.");
}

// ===== Menu gaya head unit: rel ikon, bar atas, kartu, dock =====
static void Icon(ImDrawList* d, int i, ImVec2 c, ImU32 col) {
    auto L = [&](float a, float b, float x, float y) { d->AddLine({c.x+a, c.y+b}, {c.x+x, c.y+y}, col, 2); };
    switch (i) {
    case 0: L(-9,0,0,-9); L(0,-9,9,0); d->AddRect({c.x-6,c.y-1}, {c.x+6,c.y+9}, col, 2, 0, 2); break;
    case 1: L(-7,-7,7,7); L(7,-7,-7,7); d->AddCircle(c, 10, col, 0, 1.5f); break;
    case 2: d->AddCircle({c.x,c.y-5}, 4, col, 0, 2); L(0,-1,0,5); L(0,5,-5,10); L(0,5,5,10); L(-7,1,7,1); break;
    case 3: d->AddCircleFilled({c.x,c.y+3}, 5, col); for (int k = -1; k <= 1; ++k) d->AddCircleFilled({c.x+k*7.f, c.y-5.f+abs(k)*3}, 2.5f, col); break;
    case 4: d->AddCircle(c, 4, col, 0, 2); d->AddCircle(c, 10, col, 8, 1.5f); break;
    case 5: L(-9,8,6,-7); L(2,-9,9,-2); L(-9,2,-3,8); break;
    case 6: d->AddEllipseFilled({c.x-4,c.y-3}, {3,6}, col); d->AddEllipseFilled({c.x+4,c.y+4}, {3,6}, col); break;
    case 7: d->AddCircleFilled({c.x-4,c.y+6}, 4, col); L(0,6,0,-9); L(0,-9,8,-6); break;
    case 8: d->AddNgon(c, 9, col, 5, 2); d->AddCircleFilled(c, 3, col); break;
    case 9: d->AddCircle(c, 6, col, 0, 3); for (int k = 0; k < 8; ++k) { float a = k*.785f; L(cosf(a)*7, sinf(a)*7, cosf(a)*11, sinf(a)*11); } break;
    case 11: d->AddCircle(c, 11, col, 0, 2); for (int k = 0; k < 3; ++k) d->AddBezierQuadratic({c.x-7+k, c.y-3+k*4.f}, {c.x, c.y-7+k*4.f}, {c.x+7-k, c.y-2+k*4.f}, col, 2); break;
    default: d->AddCircle(c, 10, col, 0, 2); L(0,-1,0,6); d->AddCircleFilled({c.x,c.y-5}, 1.8f, col);
    }
}
static ImU32 Neon(float h, float a = 1) {
    float r, g, b; ImGui::ColorConvertHSVtoRGB(fmodf((float)ImGui::GetTime()*.12f + h, 1.f), .85f, 1.f, r, g, b);
    return ImGui::GetColorU32(ImVec4(r, g, b, a));
}
// judul lagu diambil dari judul jendela Spotify desktop
static BOOL CALLBACK FindSpotify(HWND w, LPARAM out) {
    char title[256]; DWORD pid = 0;
    if (!IsWindowVisible(w) || !GetWindowTextA(w, title, sizeof title)) return TRUE;
    GetWindowThreadProcessId(w, &pid);
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc) return TRUE;
    char path[MAX_PATH]; DWORD n = MAX_PATH;
    bool hit = QueryFullProcessImageNameA(proc, 0, path, &n) && strstr(path, "Spotify.exe");
    CloseHandle(proc);
    if (hit) *(std::string*)out = title;
    return !hit;
}
static std::string SpotifyTitle() { std::string s; EnumWindows(FindSpotify, (LPARAM)&s); return s; }
static void Panel(ImDrawList* d, ImVec2 a, ImVec2 b, ImU32 top, ImU32 bottom) {   // kartu bergradasi, sudut bulat
    d->AddRectFilled(a, b, bottom, 14);
    d->AddRectFilledMultiColor({a.x+4, a.y+10}, {b.x-4, a.y+(b.y-a.y)*.65f}, top, top, top & 0x00FFFFFF, top & 0x00FFFFFF);
    d->AddRectFilled(a, {b.x, a.y+16}, top, 14, ImDrawFlags_RoundCornersTop);
    float h = a.x*.0015f + a.y*.001f;
    d->AddRect(a, b, Neon(h, .22f), 14, 0, 6); d->AddRect(a, b, Neon(h + .12f), 14, 0, 1.6f);
    d->AddRectFilledMultiColor({a.x+14, a.y}, {b.x-14, a.y+3}, Neon(h), Neon(h+.33f), Neon(h+.33f), Neon(h));
}
static bool Hit(const char* id, ImVec2 a, ImVec2 size) {
    ImGui::SetCursorScreenPos(a);
    return ImGui::InvisibleButton(id, size);
}

// ===== Menu gaya "script hub": judul, tab samping, kotak bagian =====
static const ImVec4 THEME[5] = {{.55f,.36f,1,1}, {0,.78f,1,1}, {1,.28f,.45f,1}, {.2f,.9f,.55f,1}, {1,.68f,.15f,1}};
static ImVec4 Accent() {
    if (cfg.theme < 0 || cfg.theme > 4) {                      // 5 = pelangi
        ImVec4 c(0,0,0,1); ImGui::ColorConvertHSVtoRGB(fmodf((float)ImGui::GetTime()*.12f, 1.f), .75f, 1, c.x, c.y, c.z); return c;
    }
    return THEME[cfg.theme];
}
static ImU32 Acc(float al = 1) { ImVec4 c = Accent(); c.w = al; return ImGui::GetColorU32(c); }
static std::string toast; static double toastAt = -10;
static void Notify(const std::string& s) { toast = s; toastAt = ImGui::GetTime(); }

static void Section(const char* title) {                       // judul bagian bergaris aksen
    ImDrawList* d = ImGui::GetWindowDrawList(); ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x;
    d->AddRectFilled(p, {p.x + 3, p.y + 18}, Acc(), 2); d->AddText({p.x + 10, p.y + 2}, IM_COL32_WHITE, title);
    d->AddRectFilledMultiColor({p.x + 14 + ImGui::CalcTextSize(title).x, p.y + 9}, {p.x + w, p.y + 10}, Acc(.7f), Acc(0), Acc(0), Acc(.7f));
    ImGui::Dummy({w, 20});
}
static void Row(const char* label, const char* hint, int& v) {  // baris sakelar
    ImDrawList* d = ImGui::GetWindowDrawList(); ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x;
    ImGui::PushID(label);
    if (ImGui::InvisibleButton("row", {w, 46})) { v = !v; Notify(std::string(label) + (v ? ": ON" : ": OFF")); }
    float h = Anim("h", ImGui::IsItemHovered() ? 1.f : 0.f), t = Anim("t", v ? 1.f : 0.f);
    ImGui::PopID();
    d->AddRectFilled(p, {p.x + w, p.y + 46}, IM_COL32(26 + (int)(h*10), 26 + (int)(h*10), 36 + (int)(h*14), 255), 8);
    d->AddRect(p, {p.x + w, p.y + 46}, Acc(.12f + .45f*h), 8);
    d->AddText({p.x + 14, p.y + 7}, IM_COL32_WHITE, label); d->AddText({p.x + 14, p.y + 25}, IM_COL32(140,140,160,255), hint);
    ImVec2 s{p.x + w - 58, p.y + 12};
    d->AddRectFilled(s, {s.x + 44, s.y + 22}, IM_COL32(48,48,62,255), 11); d->AddRectFilled(s, {s.x + 44, s.y + 22}, Acc(t), 11);
    d->AddCircleFilled({s.x + 11 + 22*t, s.y + 11}, 8, IM_COL32_WHITE);
}
static void EffectRows(bool onlyFav) {
    ImDrawList* d = ImGui::GetWindowDrawList(); int shown = 0;
    for (int i = 0; i < FX_COUNT; ++i) {
        if (onlyFav && !(cfg.favorites & (1 << i))) continue;
        ++shown; ImGui::PushID(i);
        ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x;
        if (ImGui::InvisibleButton("pick", {w - 40, 38})) { cfg.fx = i; cfg.randomFav = 0; SaveConfig(); PreviewEffect(i); Notify(std::string("Efek: ") + FX_NAME[i]); }
        float h = Anim("h", ImGui::IsItemHovered() ? 1.f : 0.f), s = Anim("s", cfg.fx == i ? 1.f : 0.f);
        d->AddRectFilled(p, {p.x + w, p.y + 38}, IM_COL32(26,26,36,255), 8);
        d->AddRectFilledMultiColor(p, {p.x + w*(.25f + .75f*s), p.y + 38}, Acc(.45f*s + .2f*h), Acc(0), Acc(0), Acc(.45f*s + .2f*h));
        d->AddRectFilled(p, {p.x + 3, p.y + 38}, Acc(s), 2);
        char num[8]; snprintf(num, sizeof num, "%02d", i + 1);
        d->AddText({p.x + 12 + 4*h, p.y + 11}, Acc(), num); d->AddText({p.x + 40 + 4*h, p.y + 11}, IM_COL32_WHITE, FX_NAME[i]);
        ImGui::SameLine(0, 0);
        if (ImGui::InvisibleButton("fav", {40, 38})) cfg.favorites ^= 1 << i;
        d->AddNgonFilled({p.x + w - 20, p.y + 19}, 8, (cfg.favorites & (1 << i)) ? IM_COL32(255,200,50,255) : IM_COL32(70,70,88,255), 5);
        ImGui::PopID();
    }
    if (!shown) ImGui::TextDisabled("Belum ada favorit. Klik ikon segi lima di daftar efek.");
}

// ===== Spotify: data lagu dari kontrol media Windows =====
struct Song { std::string title, artist, album; std::vector<uint8_t> art; double pos = 0, len = 0; ULONGLONG at = 0; bool playing = false; int version = 0; };
static Song song; static std::mutex songLock;
static void MediaThread() {
    using namespace winrt::Windows::Media::Control;
    using namespace winrt::Windows::Storage::Streams;
    try { winrt::init_apartment(); } catch (...) { return; }
    for (;; Sleep(200)) try {
        auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
        GlobalSystemMediaTransportControlsSession session{nullptr};
        for (auto const& s : manager.GetSessions()) if (winrt::to_string(s.SourceAppUserModelId()).find("Spotify") != std::string::npos) session = s;
        if (!session) session = manager.GetCurrentSession();
        if (!session) { std::lock_guard<std::mutex> g(songLock); song.title.clear(); continue; }
        auto info = session.TryGetMediaPropertiesAsync().get();
        auto line = session.GetTimelineProperties();
        bool playing = session.GetPlaybackInfo().PlaybackStatus() == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
        std::string title = winrt::to_string(info.Title()), artist = winrt::to_string(info.Artist());
        std::vector<uint8_t> art; bool changed;
        { std::lock_guard<std::mutex> g(songLock); changed = title != song.title || artist != song.artist || song.art.empty(); }
        if (changed && info.Thumbnail()) {
            auto stream = info.Thumbnail().OpenReadAsync().get();
            uint32_t size = (uint32_t)stream.Size();
            if (size && size < 4000000) {
                Buffer buffer(size); stream.ReadAsync(buffer, size, InputStreamOptions::None).get();
                auto reader = DataReader::FromBuffer(buffer); art.resize(buffer.Length()); reader.ReadBytes(art);
            }
        }
        std::lock_guard<std::mutex> g(songLock);
        song.title = title; song.artist = artist; song.album = winrt::to_string(info.AlbumTitle()); song.playing = playing;
        double since = std::chrono::duration<double>(winrt::clock::now() - line.LastUpdatedTime()).count();
        if (!playing || since < 0 || since > 36000) since = 0;
        song.pos = std::chrono::duration<double>(line.Position()).count() + since; song.len = std::chrono::duration<double>(line.EndTime()).count(); song.at = GetTickCount64();
        if (!art.empty()) { song.art = art; ++song.version; }
    } catch (...) {}
}
static IDirect3DTexture9* CoverTexture(const std::vector<uint8_t>& bytes) {
    IDirect3DTexture9* tex = nullptr; ULONG_PTR token; Gdiplus::GdiplusStartupInput in;
    if (bytes.empty() || Gdiplus::GdiplusStartup(&token, &in, nullptr) != Gdiplus::Ok) return nullptr;
    if (IStream* stream = SHCreateMemStream(bytes.data(), (UINT)bytes.size())) {
        {
            Gdiplus::Bitmap source(stream), bmp(256, 256, PixelFormat32bppARGB);
            { Gdiplus::Graphics g(&bmp); g.DrawImage(&source, 0, 0, 256, 256); }
            Gdiplus::Rect rect(0, 0, 256, 256); Gdiplus::BitmapData data; D3DLOCKED_RECT lr;
            IDirect3DDevice9* dev = *(IDirect3DDevice9**)0xC97C28;
            if (bmp.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) == Gdiplus::Ok) {
                if (SUCCEEDED(dev->CreateTexture(256, 256, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, nullptr)) && SUCCEEDED(tex->LockRect(0, &lr, nullptr, 0))) {
                    for (int y = 0; y < 256; ++y) memcpy((char*)lr.pBits + y*lr.Pitch, (char*)data.Scan0 + y*data.Stride, 1024);
                    tex->UnlockRect(0);
                }
                bmp.UnlockBits(&data);
            }
        }
        stream->Release();
    }
    Gdiplus::GdiplusShutdown(token);
    return tex;
}
static void ClockText(char* time, char* date) {          // jam asli komputer
    SYSTEMTIME st; GetLocalTime(&st);
    static const char* DAY[] = {"Minggu", "Senin", "Selasa", "Rabu", "Kamis", "Jumat", "Sabtu"};
    static const char* MON[] = {"Januari", "Februari", "Maret", "April", "Mei", "Juni", "Juli", "Agustus", "September", "Oktober", "November", "Desember"};
    snprintf(time, 16, "%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
    snprintf(date, 48, "%s, %d %s %d", DAY[st.wDayOfWeek % 7], st.wDay, MON[(st.wMonth + 11) % 12], st.wYear);
}
static void SpotifyPage() {
    static bool started; if (!started) { started = true; std::thread(MediaThread).detach(); }
    static IDirect3DTexture9* cover; static int shown; static float zoom = 1;
    Song s; { std::lock_guard<std::mutex> g(songLock); s = song; }
    if (s.version != shown) { shown = s.version; if (cover) cover->Release(); cover = CoverTexture(s.art); }
    ImDrawList* d = ImGui::GetWindowDrawList(); ImVec2 o = ImGui::GetCursorScreenPos(), e{o.x + 600, o.y + 402};
    const ImU32 white = IM_COL32_WHITE, soft = IM_COL32(235,235,245,150);
    d->AddRectFilled(o, e, IM_COL32(28,28,32,255), 22);
    if (cover) d->AddImageRounded((ImTextureID)cover, o, e, {.3f,.34f}, {.7f,.6f}, IM_COL32(255,255,255,110), 22);   // latar dari sampul
    d->AddRectFilledMultiColor({o.x + 10, o.y + 10}, {e.x - 10, e.y - 10}, IM_COL32(0,0,0,20), IM_COL32(0,0,0,20), IM_COL32(0,0,0,170), IM_COL32(0,0,0,170));
    d->AddRect(o, e, IM_COL32(255,255,255,50), 22, 0, 1.5f);
    const ImU32 dots[3] = {IM_COL32(255,95,87,255), IM_COL32(254,188,46,255), IM_COL32(40,200,64,255)};
    for (int i = 0; i < 3; ++i) d->AddCircleFilled({o.x + 22 + i*20.f, o.y + 20}, 6, dots[i]);
    char now[16], date[48]; ClockText(now, date);
    ImVec2 ts = ImGui::CalcTextSize(date);
    d->AddText({o.x + 300 - ts.x/2, o.y + 12}, soft, date);
    d->AddText(nullptr, 24, {e.x - 112, o.y + 10}, white, now);
    zoom += ((s.playing ? 1.f : .86f) - zoom)*fminf(1, ImGui::GetIO().DeltaTime*9);   // sampul mengecil saat jeda
    float half = 105*zoom; ImVec2 c0{o.x + 145, o.y + 165};
    for (int i = 5; i >= 1; --i) d->AddRectFilled({c0.x - half - i*2.f, c0.y - half + i}, {c0.x + half + i*2.f, c0.y + half + i*4.f}, IM_COL32(0,0,0,18), 20);
    if (cover) d->AddImageRounded((ImTextureID)cover, {c0.x - half, c0.y - half}, {c0.x + half, c0.y + half}, {0,0}, {1,1}, white, 18);
    else { d->AddRectFilled({c0.x - half, c0.y - half}, {c0.x + half, c0.y + half}, IM_COL32(60,60,68,255), 18); d->AddText({c0.x - 44, c0.y - 8}, soft, "Tanpa sampul"); }
    d->PushClipRect({o.x + 276, o.y}, {e.x - 20, e.y}, true);
    const char* title = s.title.empty() ? "Putar lagu di Spotify" : s.title.c_str();
    float wide = ImGui::GetFont()->CalcTextSizeA(30, 9999, 0, title).x, room = 300, scroll = 0;
    if (wide > room) { float k = fmodf((float)ImGui::GetTime()*35, (wide - room)*2 + 100) - 50; scroll = k < 0 ? 0 : k > wide - room ? fmaxf(0, (wide - room)*2 - k) : k; }
    d->AddText(nullptr, 30, {o.x + 280 - scroll, o.y + 104}, white, title);
    d->AddText(nullptr, 21, {o.x + 280, o.y + 144}, soft, s.artist.c_str());
    d->AddText({o.x + 280, o.y + 176}, IM_COL32(235,235,245,100), s.album.c_str());
    d->PopClipRect();
    for (int i = 0; i < 20; ++i) { float h = s.playing ? 4 + 20*fabsf(sinf((float)ImGui::GetTime()*(3 + i%4) + i*.9f)) : 4.f;
        d->AddRectFilled({o.x + 282 + i*8.f, o.y + 232 - h}, {o.x + 286 + i*8.f, o.y + 232}, IM_COL32(30,215,96,220), 2); }
    double pos = s.pos + (s.playing ? (GetTickCount64() - s.at)/1000.0 : 0); if (pos > s.len) pos = s.len;
    float k = s.len > 0 ? (float)(pos/s.len) : 0; int remain = (int)(s.len - pos);
    char left[12], right[12]; snprintf(left, 12, "%d:%02d", (int)pos/60, (int)pos % 60); snprintf(right, 12, "-%d:%02d", remain/60, remain % 60);
    d->AddRectFilled({o.x + 40, o.y + 292}, {o.x + 560, o.y + 299}, IM_COL32(255,255,255,60), 4);
    d->AddRectFilled({o.x + 40, o.y + 292}, {o.x + 40 + 520*k, o.y + 299}, IM_COL32(255,255,255,235), 4);
    d->AddText({o.x + 40, o.y + 306}, soft, left); d->AddText({o.x + 525, o.y + 306}, soft, right);
    const BYTE keys[3] = {VK_MEDIA_PREV_TRACK, VK_MEDIA_PLAY_PAUSE, VK_MEDIA_NEXT_TRACK};
    for (int i = 0; i < 3; ++i) {
        ImVec2 c{o.x + 205 + i*95.f, o.y + 352}; ImGui::PushID(i);
        if (Hit("media", {c.x - 30, c.y - 30}, {60, 60})) {
            keybd_event(keys[i], 0, 0, 0); keybd_event(keys[i], 0, KEYEVENTF_KEYUP, 0);
            if (i == 1) { std::lock_guard<std::mutex> g(songLock); song.pos = pos; song.at = GetTickCount64(); song.playing = !song.playing; }   // langsung berubah
        }
        bool hot = ImGui::IsItemHovered(), held = ImGui::IsItemActive(); ImGui::PopID();
        float z = held ? .85f : 1.f;
        if (hot) d->AddCircleFilled(c, 30*z, IM_COL32(255,255,255,40));
        auto tri = [&](float x, float dir, float r) { d->AddTriangleFilled({c.x + x - r*dir*.6f, c.y - r}, {c.x + x - r*dir*.6f, c.y + r}, {c.x + x + r*dir*.8f, c.y}, white); };
        if (i == 1) { if (s.playing) { d->AddRectFilled({c.x - 11*z, c.y - 16*z}, {c.x - 3*z, c.y + 16*z}, white, 3); d->AddRectFilled({c.x + 3*z, c.y - 16*z}, {c.x + 11*z, c.y + 16*z}, white, 3); } else tri(2, 1, 17*z); }
        else { float dir = i ? 1.f : -1.f; tri(-7*dir, dir, 11*z); tri(8*dir, dir, 11*z); }
    }
    if (Hit("openapp", {o.x + 476, o.y + 338}, {104, 30})) ShellExecuteA(nullptr, "open", "spotify:", nullptr, nullptr, SW_SHOWNORMAL);
    d->AddRectFilled({o.x + 476, o.y + 338}, {o.x + 580, o.y + 368}, IM_COL32(255,255,255,ImGui::IsItemHovered() ? 60 : 28), 15);
    d->AddText({o.x + 493, o.y + 345}, white, "Buka app");
    ImGui::SetCursorScreenPos({o.x, o.y + 402}); ImGui::Dummy({600, 1});
}
void DrawGui(bool& open) {
    static int page = 0; static float show = 0, barY = 0, slide = 0; static double last = 0; static bool mini = false;
    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::GetTime() - last > .2) show = 0;
    last = ImGui::GetTime();
    show += (1 - show)*fminf(1, io.DeltaTime*10); slide += (1 - slide)*fminf(1, io.DeltaTime*9);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, show); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(.055f,.055f,.08f,.97f));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, Accent()); ImGui::PushStyleColor(ImGuiCol_CheckMark, Accent());
    ImGui::SetNextWindowSize({800, mini ? 46.f : 480.f});
    ImGui::SetNextWindowPos({io.DisplaySize.x/2 - 400, io.DisplaySize.y/2 - 240}, ImGuiCond_Appearing);
    ImGui::Begin("hub", &open, ImGuiWindowFlags_NoDecoration);
    ImDrawList* d = ImGui::GetWindowDrawList(); ImVec2 o = ImGui::GetWindowPos(); float time = (float)ImGui::GetTime();
    for (int i = 4; i >= 1; --i) ImGui::GetBackgroundDrawList()->AddRect({o.x - i*2.f, o.y - i*2.f}, {o.x + 800 + i*2.f, o.y + ImGui::GetWindowHeight() + i*2.f}, Acc(.09f), 12 + i*2.f, 0, 3);
    d->AddRect(o, {o.x + 800, o.y + ImGui::GetWindowHeight()}, Acc(.8f), 12, 0, 1.5f);
    d->PushClipRect(o, {o.x + 800, o.y + ImGui::GetWindowHeight()}, true);
    for (int i = 0; i < 38; ++i) {                          // segi enam melayang warna-warni
        float y = o.y + 500 - fmodf(time*(10 + i%7*5) + i*83.f, 520.f), px = o.x + 180 + fmodf(i*131.f, 610.f) + sinf(time*.8f + i)*18;
        float r, gg, b; ImGui::ColorConvertHSVtoRGB(fmodf(i*.061f + time*.05f, 1.f), .8f, 1, r, gg, b);
        d->AddNgon({px, y}, 5.f + i%5*4, ImGui::GetColorU32(ImVec4(r, gg, b, .3f)), 6, 1.5f);
        d->AddCircleFilled({px, y}, 2.f, ImGui::GetColorU32(ImVec4(r, gg, b, .6f)));
    }
    d->PopClipRect();
    // bar judul
    d->AddRectFilled(o, {o.x + 800, o.y + 46}, IM_COL32(20,20,29,255), 12, ImDrawFlags_RoundCornersTop);
    float x = o.x + fmodf(time*220, 680.f);
    d->AddRectFilledMultiColor({o.x, o.y + 45}, {o.x + 800, o.y + 46}, Acc(.35f), Acc(.35f), Acc(.35f), Acc(.35f));
    d->AddRectFilledMultiColor({x, o.y + 44}, {x + 60, o.y + 46}, Acc(0), Acc(1), Acc(1), Acc(0));
    d->AddRectFilledMultiColor({x + 60, o.y + 44}, {x + 120, o.y + 46}, Acc(1), Acc(0), Acc(0), Acc(1));
    d->AddNgonFilled({o.x + 24, o.y + 23}, 11, Acc(), 6); d->AddNgon({o.x + 24, o.y + 23}, 15, Acc(.5f), 6, 1.5f);
    d->AddText({o.x + 48, o.y + 15}, IM_COL32_WHITE, "STILL WORK BY WILDAN");
    d->AddRectFilled({o.x + 212, o.y + 13}, {o.x + 258, o.y + 33}, Acc(.25f), 10); d->AddText({o.x + 222, o.y + 16}, Acc(), "v3.0");
    {
        char now[16], date[48]; ClockText(now, date);
        d->AddRectFilled({o.x + 598, o.y + 11}, {o.x + 716, o.y + 35}, IM_COL32(255,255,255,18), 12);
        d->AddCircle({o.x + 613, o.y + 23}, 7, Acc(), 0, 1.6f); d->AddLine({o.x + 613, o.y + 23}, {o.x + 613, o.y + 18}, Acc(), 1.6f); d->AddLine({o.x + 613, o.y + 23}, {o.x + 617, o.y + 24}, Acc(), 1.6f);
        d->AddText({o.x + 628, o.y + 14}, IM_COL32_WHITE, now);
    }
    for (int i = 0; i < 2; ++i) {
        ImVec2 b{o.x + 728 + i*34.f, o.y + 10};
        if (Hit(i ? "close" : "mini", b, {28, 26})) { if (i) { open = false; SaveConfig(); } else mini = !mini; }
        d->AddRectFilled(b, {b.x + 28, b.y + 26}, ImGui::IsItemHovered() ? (i ? IM_COL32(220,50,70,255) : Acc(.6f)) : IM_COL32(38,38,50,255), 7);
        if (i) { d->AddLine({b.x + 9, b.y + 8}, {b.x + 19, b.y + 18}, IM_COL32_WHITE, 2); d->AddLine({b.x + 19, b.y + 8}, {b.x + 9, b.y + 18}, IM_COL32_WHITE, 2); }
        else d->AddLine({b.x + 8, b.y + 13}, {b.x + 20, b.y + 13}, IM_COL32_WHITE, 2);
    }
    if (!mini) {
        d->AddRectFilled({o.x, o.y + 46}, {o.x + 170, o.y + 480}, IM_COL32(17,17,25,255), 12, ImDrawFlags_RoundCornersBottomLeft);
        static const char* TAB[] = {"Beranda", "Kill Effect", "Spotify", "Aura", "Suara", "Favorit", "Pengaturan", "Tentang"};
        barY += (page*42.f - barY)*fminf(1, io.DeltaTime*16);
        d->AddRectFilled({o.x + 10, o.y + 58 + barY}, {o.x + 160, o.y + 94 + barY}, Acc(.22f), 9);
        d->AddRectFilled({o.x + 10, o.y + 66 + barY}, {o.x + 13, o.y + 86 + barY}, Acc(), 2);
        for (int i = 0; i < 8; ++i) {
            ImGui::PushID(i);
            if (Hit("tab", {o.x + 10, o.y + 58 + i*42.f}, {150, 36}) && page != i) { page = i; slide = 0; }
            float h = Anim("h", ImGui::IsItemHovered() ? 1.f : 0.f);
            ImGui::PopID();
            Icon(d, ICON[i], {o.x + 32 + 3*h, o.y + 76 + i*42.f}, i == page ? Acc() : IM_COL32(150,150,170,255));
            d->AddText({o.x + 52 + 3*h, o.y + 68 + i*42.f}, i == page ? IM_COL32_WHITE : IM_COL32(160,160,180,255), TAB[i]);
        }
        char info[48]; SYSTEMTIME st; GetLocalTime(&st);
        snprintf(info, sizeof info, "%.0f FPS   %02d:%02d", io.Framerate, st.wHour, st.wMinute);
        d->AddCircleFilled({o.x + 22, o.y + 455}, 4, IM_COL32(60,230,120,255)); d->AddText({o.x + 34, o.y + 447}, IM_COL32(150,150,170,255), info);

        ImGui::SetCursorScreenPos({o.x + 182 + (1 - slide)*40, o.y + 58});
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0,0,0,0)); ImGui::PushStyleVar(ImGuiStyleVar_Alpha, show*(.15f + .85f*slide));
        ImGui::BeginChild("body", {608, 410});
        switch (page) {
        case 0: {
            {
                char now[16], date[48]; ClockText(now, date);
                ImDrawList* w = ImGui::GetWindowDrawList(); ImVec2 p = ImGui::GetCursorScreenPos();
                w->AddRectFilled(p, {p.x + 596, p.y + 86}, IM_COL32(255,255,255,14), 20); w->AddRect(p, {p.x + 596, p.y + 86}, Acc(.4f), 20);
                w->AddText(nullptr, 50, {p.x + 22, p.y + 16}, IM_COL32_WHITE, now); w->AddText({p.x + 300, p.y + 34}, IM_COL32(190,190,210,255), date);
                ImGui::Dummy({596, 86});
            }
            Section("Aksi cepat");
            Row("Kill Effect", "Efek saat musuh tereliminasi", cfg.enabled);
            Row("Suara", "Suara efek dan penyiar", cfg.sound);
            Row("Hanya kill saya", "Abaikan kematian pemain lain", cfg.onlyMine);
            Section("Bantuan PvP");
            Row("Panel K/D", "Kill, mati, K/D, waktu, FPS", cfg.hud);
            static const char* CROSS[] = {"Mati", "Titik", "Garis", "Lingkar"};
            ImGui::Text("Crosshair (saat membidik)");
            for (int i = 0; i < 4; ++i) { if (i) ImGui::SameLine(); ImGui::PushStyleColor(ImGuiCol_Button, cfg.cross == i ? Accent() : ImVec4(.15f,.15f,.2f,1));
                if (ImGui::Button(CROSS[i], {144, 30})) cfg.cross = i; ImGui::PopStyleColor(); }
            Section("Efek terpilih");
            ImGui::Text("%s", FX_NAME[cfg.fx]);
            ImGui::PushStyleColor(ImGuiCol_Button, Accent());
            if (ImGui::Button("PREVIEW SEKARANG", {596, 40})) PreviewEffect(cfg.fx);
            ImGui::PopStyleColor();
            ImGui::TextDisabled("Kill sesi ini: %d", mineCount);
            break; }
        case 1: case 5:
            if (page == 5) Row("Acak dari favorit", "Pilih favorit secara acak tiap kill", cfg.randomFav);
            ImGui::BeginChild("list", {345, 0}); EffectRows(page == 5); ImGui::EndChild(); ImGui::SameLine();
            ImGui::BeginGroup(); Demo(cfg.fx, -1); ImGui::TextColored(Accent(), "%s", FX_NAME[cfg.fx]); ImGui::EndGroup();
            break;
    case 2: SpotifyPage(); break;
    case 3: {
        ImGui::BeginChild("list", {345, 0});
        auto row = [](const char* title, int& v, const char* const* names, const int* val, int n) {
            ImGui::TextColored({1,.78f,.25f,1}, "%s", title);
            ImGui::PushID(title);
            for (int i = 0; i < n; ++i) {
                if (i % 4) ImGui::SameLine();
                bool sel = v == val[i];
                ImVec4 nc(0,0,0,1); ImGui::ColorConvertHSVtoRGB(fmodf(i*.13f + (float)ImGui::GetTime()*.12f, 1.f), .8f, sel ? .95f : .45f, nc.x, nc.y, nc.z);
                ImGui::PushStyleColor(ImGuiCol_Button, nc);
                if (ImGui::Button(names[i], {74, 40})) v = val[i];
                ImGui::PopStyleColor();
            }
            ImGui::PopID(); ImGui::Spacing();
        };
        static const char* body[] = {"Mati", "Terbakar", "Petir", "Sayap", "Super Emas", "Galaksi", "Sakura", "Listrik", "Iblis", "Emas", "Kristal"}; static const int bv[] = {0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
        static const char* weapon[] = {"Mati", "Orb", "Api", "Petir", "Plasma", "Galaksi", "Es", "Pelangi", "Api Biru"};
        static const char* foot[] = {"Mati", "Cincin", "Api", "Tapak", "Ledakan", "Bunga", "Riak", "Kilat"};
        static const int val[] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
        row("Aura Badan", cfg.aura, body, bv, 11); row("Aura Senjata", cfg.wpnAura, weapon, val, 9); row("Aura Kaki", cfg.steps, foot, val, 8);
        ImGui::TextColored({1,.78f,.25f,1}, "Posisi aura senjata");
        ImGui::SliderFloat("Naik", &cfg.wpnUp, -.15f, .3f, "%.2f"); ImGui::SliderFloat("Maju", &cfg.wpnFwd, -.3f, .4f, "%.2f");
        ImGui::EndChild(); ImGui::SameLine();
        ImGui::BeginGroup(); ImGui::TextColored({1,.78f,.25f,1}, "PREVIEW AURA"); Demo(0, cfg.aura == 1 ? 2 : cfg.aura); ImGui::EndGroup();
        break; }
        case 4:
            Section("Audio"); Row("Suara efek", "Suara tiap kill effect", cfg.sound); 
            ImGui::SliderFloat("Volume", &cfg.volume, 0, 1, "%.2f");
            break;
        case 6: {
            Section("Warna tema");
            for (int i = 0; i < 6; ++i) {
                ImVec2 p = ImGui::GetCursorScreenPos(); ImGui::PushID(i);
                if (ImGui::InvisibleButton("theme", {40, 30})) cfg.theme = i;
                ImGui::PopID();
                ImU32 c = i < 5 ? ImGui::GetColorU32(THEME[i]) : ImGui::GetColorU32(ImVec4(.5f + .5f*sinf(time*2), .5f + .5f*sinf(time*2 + 2), .5f + .5f*sinf(time*2 + 4), 1));
                ImGui::GetWindowDrawList()->AddCircleFilled({p.x + 20, p.y + 15}, 11, c);
                if (cfg.theme == i) ImGui::GetWindowDrawList()->AddCircle({p.x + 20, p.y + 15}, 15, IM_COL32_WHITE, 0, 2);
                if (i < 5) ImGui::SameLine();
            }
            Section("Tampilan");
            Row("Notifikasi Eliminated", "Kartu kecil di sisi kanan", cfg.banner); Row("Watermark", "Label kecil di pojok layar", cfg.mark); Row("Warna efek pelangi", "Warna efek berganti", cfg.rainbow);
            ImGui::ColorEdit3("Warna efek", cfg.color);
            ImGui::SliderFloat("Ukuran efek", &cfg.scale, .5f, 2.f); ImGui::SliderFloat("Durasi (detik)", &cfg.duration, 2, 8);
            
            break; }
        default:
            Section("Tentang"); ImGui::TextWrapped("Still work by Wildan. Efek kosmetik lokal."); ImGui::TextWrapped("Buka: CTRL+K, /kefek, /rawarontek, /killeffects");
        }
        ImGui::EndChild(); ImGui::PopStyleVar(); ImGui::PopStyleColor();
    }
    ImGui::End(); ImGui::PopStyleColor(3); ImGui::PopStyleVar(3);
    float age = (float)(ImGui::GetTime() - toastAt);                   // notifikasi
    if (age < 2.2f) {
        ImDrawList* f = ImGui::GetForegroundDrawList();
        float in = fminf(1, age*6)*fminf(1, (2.2f - age)*4), w = ImGui::CalcTextSize(toast.c_str()).x + 40;
        ImVec2 p{io.DisplaySize.x - (w + 16)*in, io.DisplaySize.y - 70};
        f->AddRectFilled(p, {p.x + w, p.y + 40}, IM_COL32(20,20,29,240), 8);
        f->AddRectFilled(p, {p.x + 4, p.y + 40}, Acc(), 2); f->AddRectFilled({p.x, p.y + 37}, {p.x + w*(1 - age/2.2f), p.y + 40}, Acc());
        f->AddText({p.x + 18, p.y + 12}, IM_COL32_WHITE, toast.c_str());
    }
}
