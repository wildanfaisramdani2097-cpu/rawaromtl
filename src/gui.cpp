#include "common.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")

static const int ICON[] = {0, 1, 11, 4, 7, 8, 9, 10};
static const char* PAGES[] = {"Dashboard", "Kill Effects", "Spotify", "Aura", "Sounds", "Favorites", "Settings", "About"};

#define FIELDS(X) X(fx) X(favorites) X(pet) X(aura) X(wpnAura) X(steps) X(enabled) X(onlyMine) X(randomFav) X(rainbow) X(sound) X(banner) X(cycle) X(streak)
void SaveConfig() {
    FILE* f = fopen((assetDir + "config.ini").c_str(), "w");
    if (!f) return;
    #define W(n) fprintf(f, #n "=%d\n", cfg.n);
    FIELDS(W)
    fprintf(f, "visual=%f %f %f %f %f %f\n", cfg.color[0], cfg.color[1], cfg.color[2], cfg.scale, cfg.duration, cfg.volume);
    fclose(f);
}
void LoadConfig() {
    FILE* f = fopen((assetDir + "config.ini").c_str(), "r");
    if (!f) return;
    char line[160];
    while (fgets(line, sizeof line, f)) {
        #define R(n) sscanf(line, #n "=%d", &cfg.n);
        FIELDS(R)
        sscanf(line, "visual=%f %f %f %f %f %f", &cfg.color[0], &cfg.color[1], &cfg.color[2], &cfg.scale, &cfg.duration, &cfg.volume);
    }
    fclose(f);
    if (cfg.fx < 0 || cfg.fx >= FX_COUNT) cfg.fx = 0;
    if (!(cfg.duration >= 1.f && cfg.duration <= 8.f)) cfg.duration = 3.5f;
}

void SetupStyle() {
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
    static const ImVec4 tint[FX_COUNT] = {{1,.2f,.25f,1}, {1,.78f,.25f,1}, {.25f,.9f,1,1}, {.75f,.35f,1,1}, {.75f,.4f,.18f,1}, {.85f,.68f,.4f,1}, {.3f,1,.5f,1}, {.65f,.4f,.2f,1}, {.6f,.3f,1,1}, {.6f,.8f,1,1}, {.4f,1,.75f,1}, {1,.45f,.75f,1}, {.9f,.12f,.1f,1}};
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

static void Dashboard() {
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetCursorScreenPos(); float t = (float)ImGui::GetTime();
    ImU32 white = ImGui::GetColorU32(ImGuiCol_Text), dim = ImGui::GetColorU32(ImVec4(1,1,1,.6f));
    // kartu biru: efek aktif
    ImVec2 a = o, b{a.x+180, a.y+250};
    Panel(d, a, b, IM_COL32(80,200,255,255), IM_COL32(38,104,215,255));
    d->AddText({a.x+14, a.y+12}, white, "EFEK AKTIF");
    ImVec2 c{a.x+90, a.y+95};
    for (int i = 0; i < 3; ++i) { float p = fmodf(t*.6f + i/3.f, 1.f); d->AddCircle(c, 18 + p*45, IM_COL32(255,255,255,(int)((1-p)*120)), 0, 2); }
    d->AddCircleFilled(c, 26, white); Icon(d, 1, c, IM_COL32(30,110,220,255));
    d->AddText({a.x+14, a.y+168}, white, FX_NAME[cfg.fx]);
    if (Hit("pv", {a.x+14, a.y+196}, {152, 40})) PreviewEffect(cfg.fx);
    d->AddRectFilled({a.x+14, a.y+196}, {a.x+166, a.y+236}, IM_COL32(0,30,90,ImGui::IsItemHovered() ? 210 : 140), 12);
    d->AddText({a.x+62, a.y+209}, white, "PREVIEW");
    // kartu toska: pemutar efek
    a = {o.x+192, o.y}; b = {a.x+180, a.y+250};
    Panel(d, a, b, IM_COL32(110,190,190,255), IM_COL32(36,95,110,255));
    d->AddText({a.x+14, a.y+12}, white, "SUARA & EFEK");
    for (int i = 0; i < 24; ++i) {
        float h = 8 + 42*fabsf(sinf(t*3 + i*.7f) * sinf(t*1.3f + i*.31f)) * (cfg.sound ? cfg.volume : .05f);
        d->AddRectFilled({a.x+18+i*6.2f, a.y+100-h}, {a.x+22+i*6.2f, a.y+100+h*.4f}, IM_COL32(255,255,255,190), 2);
    }
    d->AddText({a.x+14, a.y+140}, white, FX_NAME[cfg.fx]);
    d->AddText({a.x+14, a.y+158}, dim, cfg.sound ? "Suara mengikuti efek" : "Suara mati");
    const char* id[3] = {"prev", "play", "next"};
    for (int i = 0; i < 3; ++i) {
        ImVec2 m{a.x+40+i*50.f, a.y+214};
        if (Hit(id[i], {m.x-20, m.y-20}, {40, 40})) {
            cfg.fx = (cfg.fx + (i == 0 ? FX_COUNT-1 : i == 2 ? 1 : 0)) % FX_COUNT;
            PreviewEffect(cfg.fx);
        }
        d->AddCircleFilled(m, ImGui::IsItemHovered() ? 21.f : 18.f, IM_COL32(0,40,50,150));
        if (i == 1) d->AddTriangleFilled({m.x-5,m.y-8}, {m.x-5,m.y+8}, {m.x+9,m.y}, white);
        else { float s = i ? 1.f : -1.f; d->AddTriangleFilled({m.x-5*s,m.y-7}, {m.x-5*s,m.y+7}, {m.x+5*s,m.y}, white); d->AddLine({m.x+7*s,m.y-7}, {m.x+7*s,m.y+7}, white, 2); }
    }
    // kartu statistik dan pintasan
    a = {o.x+384, o.y}; b = {a.x+236, a.y+119};
    Panel(d, a, b, IM_COL32(52,62,84,255), IM_COL32(30,36,52,255));
    d->AddText({a.x+14, a.y+12}, dim, "Kill terhitung sesi ini");
    std::string n = std::to_string(mineCount);
    d->AddText(nullptr, 46, {a.x+14, a.y+38}, IM_COL32(255,200,80,255), n.c_str());
    d->AddText({a.x+14, a.y+94}, dim, ("Kematian terdeteksi: " + std::to_string(deaths)).c_str());
    a.y += 131; b.y += 131;
    Panel(d, a, b, IM_COL32(52,62,84,255), IM_COL32(30,36,52,255));
    d->AddText({a.x+14, a.y+12}, dim, "Pintasan");
    const int target[4] = {1, 3, 4, 5};
    for (int i = 0; i < 4; ++i) {
        ImVec2 m{a.x+36+i*55.f, a.y+70};
        ImGui::PushID(100+i);
        if (Hit("q", {m.x-22, m.y-22}, {44, 44})) ImGui::GetIO().UserData = (void*)(intptr_t)(target[i]+1);
        d->AddRectFilled({m.x-22,m.y-22}, {m.x+22,m.y+22}, ImGui::IsItemHovered() ? IM_COL32(70,130,255,255) : IM_COL32(20,26,40,255), 12);
        Icon(d, ICON[target[i]], m, white);
        ImGui::PopID();
    }
    ImGui::SetCursorScreenPos({o.x, o.y+262}); ImGui::Dummy({620, 1});
}

void DrawGui(bool& open) {
    static int page = 0;
    static float show = 0, barY = 0;
    static double last = 0;
    ImGuiIO& io = ImGui::GetIO();
    if (io.UserData) { page = (int)(intptr_t)io.UserData - 1; io.UserData = nullptr; }
    if (ImGui::GetTime() - last > .2) show = 0;
    last = ImGui::GetTime();
    show += (1 - show) * fminf(1, io.DeltaTime*9);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, show);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::SetNextWindowSize({730, 440});
    ImGui::SetNextWindowPos({io.DisplaySize.x*.5f, io.DisplaySize.y*.5f + (1-show)*40}, show < .98f ? ImGuiCond_Always : ImGuiCond_Appearing, {.5f, .5f});
    ImGui::Begin("STILL WORK BY WILDAN", &open, ImGuiWindowFlags_NoDecoration);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetWindowPos();
    ImU32 white = ImGui::GetColorU32(ImGuiCol_Text), dim = ImGui::GetColorU32(ImVec4(1,1,1,.55f));
    d->AddRectFilledMultiColor({o.x+70, o.y}, {o.x+730, o.y+440}, IM_COL32(22,28,44,255), IM_COL32(30,36,58,255), IM_COL32(52,62,88,255), IM_COL32(20,24,38,255));
    d->AddRectFilled(o, {o.x+70, o.y+440}, IM_COL32(10,12,20,255));
    // rel ikon
    barY += (56 + page*44.f - barY) * fminf(1, io.DeltaTime*14);
    d->AddRectFilled({o.x+13, o.y+barY-16}, {o.x+57, o.y+barY+16}, Neon(page*.09f), 10);
    d->AddCircleFilled({o.x+35, o.y+18}, 12, IM_COL32(170,60,255,255)); d->AddText({o.x+31, o.y+11}, white, "R");
    for (int i = 0; i < 8; ++i) {
        ImGui::PushID(i);
        if (Hit("nav", {o.x+13, o.y+40+i*44.f}, {44, 32})) page = i;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", PAGES[i]);
        ImGui::PopID();
        Icon(d, ICON[i], {o.x+35, o.y+56+i*44.f}, i == page ? white : Neon(i*.12f));
    }
    // bar atas
    SYSTEMTIME st; GetLocalTime(&st); char clock[8]; snprintf(clock, sizeof clock, "%02d:%02d", st.wHour, st.wMinute);
    Panel(d, {o.x+86, o.y+14}, {o.x+346, o.y+68}, IM_COL32(48,56,78,255), IM_COL32(34,40,58,255));
    d->AddCircleFilled({o.x+114, o.y+41}, 16, IM_COL32(15,20,32,255));
    for (int e : {-6, 6}) d->AddCircleFilled({o.x+114.f+e, o.y+41}, 3.5f, IM_COL32(90,230,255,255));
    d->AddText({o.x+140, o.y+24}, dim, "Created by Rawarontek"); d->AddText({o.x+140, o.y+42}, white, PAGES[page]);
    Panel(d, {o.x+358, o.y+14}, {o.x+602, o.y+68}, IM_COL32(48,56,78,255), IM_COL32(34,40,58,255));
    d->AddText({o.x+374, o.y+24}, white, "STILL WORK BY WILDAN");
    d->AddText({o.x+374, o.y+42}, dim, cfg.enabled ? "Aktif" : "Nonaktif");
    d->AddText(nullptr, 30, {o.x+630, o.y+24}, Neon(.5f), clock);
    for (int i = 0; i < 40; ++i) {                        // bingkai pelangi berjalan
        float x0 = o.x + i*18.25f, x1 = x0 + 18.25f;
        d->AddRectFilledMultiColor({x0, o.y}, {x1, o.y+3}, Neon(i/40.f), Neon((i+1)/40.f), Neon((i+1)/40.f), Neon(i/40.f));
        d->AddRectFilledMultiColor({x0, o.y+437}, {x1, o.y+440}, Neon(1-i/40.f), Neon(1-(i+1)/40.f), Neon(1-(i+1)/40.f), Neon(1-i/40.f));
    }
    for (int i = 0; i < 26; ++i) {                        // gelembung warna di latar
        float t = (float)ImGui::GetTime(), y = o.y + 430 - fmodf(t*(14 + i%5*6) + i*61.f, 420.f);
        d->AddCircleFilled({o.x + 86 + fmodf(i*97.f, 630.f) + sinf(t + i)*9, y}, 2.f + i%4, Neon(i*.07f, .45f));
    }
    // isi
    ImGui::SetCursorScreenPos({o.x+86, o.y+82});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {page ? 12.f : 0.f, page ? 12.f : 0.f});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, page ? ImVec4(.06f,.08f,.14f,.75f) : ImVec4(0,0,0,0));
    ImGui::BeginChild("body", {630, 274}, ImGuiChildFlags_AlwaysUseWindowPadding);
    switch (page) {
    case 0: Dashboard(); break;
    case 1: case 5:
        if (page == 5) Toggle("Acak dari favorit saat kill", cfg.randomFav);
        ImGui::BeginChild("list", {345, 0}); Cards(page == 5); ImGui::EndChild(); ImGui::SameLine();
        ImGui::BeginGroup(); ImGui::TextColored({1,.78f,.25f,1}, "PREVIEW: %s", FX_NAME[cfg.fx]); Demo(cfg.fx, -1); ImGui::EndGroup();
        break;
    case 2: {
        static std::string song; static double checked = -10;
        if (ImGui::GetTime() - checked > 2) { checked = ImGui::GetTime(); song = SpotifyTitle(); }
        ImGui::TextColored({.2f,1,.45f,1}, "SPOTIFY");
        ImGui::TextWrapped("%s", song.empty() ? "Spotify desktop belum memutar lagu." : song.c_str());
        ImGui::Spacing();
        auto key = [](BYTE k) { keybd_event(k, 0, 0, 0); keybd_event(k, 0, KEYEVENTF_KEYUP, 0); };
        ImGui::PushStyleColor(ImGuiCol_Button, {.1f,.65f,.3f,1});
        if (ImGui::Button("<< Sebelumnya", {170, 46})) key(VK_MEDIA_PREV_TRACK);
        ImGui::SameLine(); if (ImGui::Button("Putar / Jeda", {170, 46})) key(VK_MEDIA_PLAY_PAUSE);
        ImGui::SameLine(); if (ImGui::Button("Berikutnya >>", {170, 46})) key(VK_MEDIA_NEXT_TRACK);
        if (ImGui::Button("Buka aplikasi Spotify", {255, 40})) ShellExecuteA(nullptr, "open", "spotify:", nullptr, nullptr, SW_SHOWNORMAL);
        ImGui::SameLine(); if (ImGui::Button("Buka Spotify Web", {255, 40})) ShellExecuteA(nullptr, "open", "https://open.spotify.com", nullptr, nullptr, SW_SHOWNORMAL);
        ImGui::PopStyleColor();
        ImGui::TextDisabled("Membuka aplikasi/web akan keluar sementara dari game (Alt+Tab).");
        break; }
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
        static const char* body[] = {"Mati", "Terbakar", "Petir", "Sayap", "Super Emas", "Galaksi", "Sakura", "Listrik", "Iblis"}; static const int bv[] = {0, 2, 3, 4, 5, 6, 7, 8, 9};
        static const char* weapon[] = {"Mati", "Orb", "Api", "Petir", "Plasma", "Galaksi", "Es", "Pelangi"};
        static const char* foot[] = {"Mati", "Cincin", "Api", "Tapak", "Ledakan", "Bunga", "Riak"};
        static const int val[] = {0, 1, 2, 3, 4, 5, 6, 7};
        row("Aura Badan", cfg.aura, body, bv, 9); row("Aura Senjata", cfg.wpnAura, weapon, val, 8); row("Aura Kaki", cfg.steps, foot, val, 7);
        ImGui::EndChild(); ImGui::SameLine();
        ImGui::BeginGroup(); ImGui::TextColored({1,.78f,.25f,1}, "PREVIEW AURA"); Demo(0, cfg.aura == 1 ? 2 : cfg.aura); ImGui::EndGroup();
        break; }
    case 4: Toggle("Suara efek", cfg.sound); ImGui::SliderFloat("Volume", &cfg.volume, 0, 1, "%.2f"); break;
    case 6:
        Toggle("Kill effect aktif", cfg.enabled); 
        Toggle("Hanya kill saya", cfg.onlyMine); 
        Toggle("Suara Eliminated", cfg.streak); if (ImGui::Button("Tes Aura Emas", {180, 32})) streakTest = 1;
        Toggle("Warna pelangi", cfg.rainbow); ImGui::ColorEdit3("Warna RGB", cfg.color);
        ImGui::SliderFloat("Ukuran", &cfg.scale, .5f, 2.f); ImGui::SliderFloat("Durasi (detik)", &cfg.duration, 2, 8);
        break;
    default: ImGui::TextWrapped("Still work by Wildan. Buka: CTRL+K, /kefek, /rawarontek, /killeffects");
    }
    ImGui::EndChild(); ImGui::PopStyleColor(); ImGui::PopStyleVar();
    // dock bawah
    d = ImGui::GetWindowDrawList();
    Panel(d, {o.x+86, o.y+372}, {o.x+716, o.y+426}, IM_COL32(40,48,70,255), IM_COL32(26,32,48,255));
    struct { const char* name; int* v; } dock[4] = {{"Kill FX", &cfg.enabled}, {"Aura", &cfg.aura}, {"Senjata", &cfg.wpnAura}, {"Jejak", &cfg.steps}};
    for (int i = 0; i < 4; ++i) {
        ImVec2 a{o.x+98+i*104.f, o.y+382};
        if (Hit(dock[i].name, a, {96, 34})) *dock[i].v = !*dock[i].v;
        d->AddRectFilled(a, {a.x+96, a.y+34}, *dock[i].v ? Neon(i*.17f, .85f) : IM_COL32(255,255,255,ImGui::IsItemHovered() ? 40 : 16), 11);
        d->AddText({a.x+48-ImGui::CalcTextSize(dock[i].name).x/2, a.y+10}, white, dock[i].name);
    }
    if (Hit("save", {o.x+626, o.y+382}, {78, 34})) { SaveConfig(); open = false; }
    d->AddRectFilled({o.x+626, o.y+382}, {o.x+704, o.y+416}, IM_COL32(230,60,90,ImGui::IsItemHovered() ? 255 : 190), 11);
    d->AddText({o.x+644, o.y+392}, white, "Simpan");
    ImGui::End(); ImGui::PopStyleVar(2);
}
