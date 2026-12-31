#include "common.h"
#include <cstdio>
#include <cstdlib>

static const int ICON[] = {0, 1, 3, 4, 7, 8, 9, 10};
static const char* PAGES[] = {"Dashboard", "Kill Effects", "Pets", "Aura", "Sounds", "Favorites", "Settings", "About"};

#define FIELDS(X) X(fx) X(favorites) X(pet) X(aura) X(wpnAura) X(steps) X(enabled) X(onlyMine) X(randomFav) X(rainbow) X(sound) X(banner) X(cycle)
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
    if (ImGui::InvisibleButton("card", {160, 92})) { cfg.fx = i; PreviewEffect(i); }
    float h = Anim("h", ImGui::IsItemHovered() ? 1.f : 0.f), s = Anim("s", cfg.fx == i ? 1.f : 0.f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    float lift = h * 3, t = (float)ImGui::GetTime();
    p.y -= lift; q.y -= lift;
    d->AddRectFilled(p, q, Mix({.09f,.06f,.16f,1}, {.24f,.08f,.45f,1}, s > h ? s : h), 12);
    d->AddRect(p, q, Mix({.3f,.2f,.5f,1}, {.35f,.6f,1,1}, s), 12, 0, 1 + s);
    static const ImVec4 tint[FX_COUNT] = {{1,.2f,.25f,1}, {1,.78f,.25f,1}, {.25f,.9f,1,1}, {.75f,.35f,1,1}, {1,.45f,.1f,1}, {.85f,.68f,.4f,1}, {1,.95f,.75f,1}};
    ImVec2 c{p.x+80, p.y+34};
    ImU32 col = ImGui::GetColorU32(tint[i]);
    d->AddCircle(c, 20 + 2*sinf(t*3+i), col, 3 + i, 2);      // ikon berputar halus
    d->AddNgonFilled(c, 9 + 3*h, col, 3 + i);
    ImVec2 ts = ImGui::CalcTextSize(FX_NAME[i]);
    d->AddText({c.x - ts.x/2, p.y+66}, ImGui::GetColorU32(ImGuiCol_Text), FX_NAME[i]);
    if (ImGui::Button((cfg.favorites & (1<<i)) ? "* Favorit" : "+ Favorit", {160, 24})) cfg.favorites ^= 1 << i;
    ImGui::EndGroup(); ImGui::PopID();
}
static void Cards(bool onlyFav) {
    int n = 0;
    for (int i = 0; i < FX_COUNT; ++i) {
        if (onlyFav && !(cfg.favorites & (1<<i))) continue;
        if (n++ % 3) ImGui::SameLine();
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
    default: d->AddCircle(c, 10, col, 0, 2); L(0,-1,0,6); d->AddCircleFilled({c.x,c.y-5}, 1.8f, col);
    }
}
static void Panel(ImDrawList* d, ImVec2 a, ImVec2 b, ImU32 top, ImU32 bottom) {   // kartu bergradasi, sudut bulat
    d->AddRectFilled(a, b, bottom, 14);
    d->AddRectFilledMultiColor({a.x+4, a.y+10}, {b.x-4, a.y+(b.y-a.y)*.65f}, top, top, top & 0x00FFFFFF, top & 0x00FFFFFF);
    d->AddRectFilled(a, {b.x, a.y+16}, top, 14, ImDrawFlags_RoundCornersTop);
    d->AddRect(a, b, IM_COL32(255,255,255,28), 14);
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
    ImGui::Begin("KILL EFEK RAWA RONTOK 3.0", &open, ImGuiWindowFlags_NoDecoration);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetWindowPos();
    ImU32 white = ImGui::GetColorU32(ImGuiCol_Text), dim = ImGui::GetColorU32(ImVec4(1,1,1,.55f));
    d->AddRectFilledMultiColor({o.x+70, o.y}, {o.x+730, o.y+440}, IM_COL32(22,28,44,255), IM_COL32(30,36,58,255), IM_COL32(52,62,88,255), IM_COL32(20,24,38,255));
    d->AddRectFilled(o, {o.x+70, o.y+440}, IM_COL32(10,12,20,255));
    // rel ikon
    barY += (56 + page*44.f - barY) * fminf(1, io.DeltaTime*14);
    d->AddRectFilled({o.x+13, o.y+barY-16}, {o.x+57, o.y+barY+16}, IM_COL32(60,120,255,230), 10);
    d->AddCircleFilled({o.x+35, o.y+18}, 12, IM_COL32(170,60,255,255)); d->AddText({o.x+31, o.y+11}, white, "R");
    for (int i = 0; i < 8; ++i) {
        ImGui::PushID(i);
        if (Hit("nav", {o.x+13, o.y+40+i*44.f}, {44, 32})) page = i;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", PAGES[i]);
        ImGui::PopID();
        Icon(d, ICON[i], {o.x+35, o.y+56+i*44.f}, i == page ? white : dim);
    }
    // bar atas
    SYSTEMTIME st; GetLocalTime(&st); char clock[8]; snprintf(clock, sizeof clock, "%02d:%02d", st.wHour, st.wMinute);
    Panel(d, {o.x+86, o.y+14}, {o.x+346, o.y+68}, IM_COL32(48,56,78,255), IM_COL32(34,40,58,255));
    d->AddCircleFilled({o.x+114, o.y+41}, 16, IM_COL32(15,20,32,255));
    for (int e : {-6, 6}) d->AddCircleFilled({o.x+114.f+e, o.y+41}, 3.5f, IM_COL32(90,230,255,255));
    d->AddText({o.x+140, o.y+24}, dim, "Created by Rawarontek"); d->AddText({o.x+140, o.y+42}, white, PAGES[page]);
    Panel(d, {o.x+358, o.y+14}, {o.x+602, o.y+68}, IM_COL32(48,56,78,255), IM_COL32(34,40,58,255));
    d->AddText({o.x+374, o.y+24}, white, "KILL EFEK RAWA RONTOK 3.0");
    d->AddText({o.x+374, o.y+42}, dim, cfg.enabled ? "Aktif" : "Nonaktif");
    d->AddText(nullptr, 30, {o.x+630, o.y+24}, white, clock);
    // isi
    ImGui::SetCursorScreenPos({o.x+86, o.y+82});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {page ? 12.f : 0.f, page ? 12.f : 0.f});
    ImGui::PushStyleColor(ImGuiCol_ChildBg, page ? ImVec4(.06f,.08f,.14f,.75f) : ImVec4(0,0,0,0));
    ImGui::BeginChild("body", {630, 274}, ImGuiChildFlags_AlwaysUseWindowPadding);
    switch (page) {
    case 0: Dashboard(); break;
    case 1: Cards(false); break;
    case 2: ImGui::RadioButton("Tanpa pet", &cfg.pet, 0); ImGui::RadioButton("Tengkorak", &cfg.pet, 1); ImGui::RadioButton("Orb roh", &cfg.pet, 2); break;
    case 3: {
        auto row = [](const char* title, int& v, const char* const* names, int n) {
            ImGui::TextColored({1,.78f,.25f,1}, "%s", title);
            ImGui::PushID(title);
            for (int i = 0; i < n; ++i) {
                if (i) ImGui::SameLine();
                bool sel = v == i;
                if (sel) ImGui::PushStyleColor(ImGuiCol_Button, {.25f,.48f,1,1});
                if (ImGui::Button(names[i], {135, 44})) v = i;
                if (sel) ImGui::PopStyleColor();
            }
            ImGui::PopID(); ImGui::Spacing();
        };
        static const char* body[] = {"Mati", "Cincin", "Terbakar", "Petir"};
        static const char* weapon[] = {"Mati", "Orb", "Api", "Petir"};
        static const char* foot[] = {"Mati", "Cincin", "Api"};
        row("Aura Badan", cfg.aura, body, 4); row("Aura Senjata", cfg.wpnAura, weapon, 4); row("Aura Kaki", cfg.steps, foot, 3);
        break; }
    case 4: Toggle("Suara efek", cfg.sound); ImGui::SliderFloat("Volume", &cfg.volume, 0, 1, "%.2f"); break;
    case 5: Toggle("Acak dari favorit saat kill", cfg.randomFav); Cards(true); break;
    case 6:
        Toggle("Kill effect aktif", cfg.enabled); Toggle("Ganti efek tiap kill", cfg.cycle);
        Toggle("Hanya kill saya", cfg.onlyMine); Toggle("Tampilkan ELIMINATED", cfg.banner);
        Toggle("Warna pelangi", cfg.rainbow); ImGui::ColorEdit3("Warna RGB", cfg.color);
        ImGui::SliderFloat("Ukuran", &cfg.scale, .5f, 2.f); ImGui::SliderFloat("Durasi (detik)", &cfg.duration, 2, 8);
        break;
    default: ImGui::TextWrapped("Kill Efek Rawa Rontok 3.0. Created by Rawarontek. Buka: CTRL+K, /kefek, /rawarontek, /killeffects");
    }
    ImGui::EndChild(); ImGui::PopStyleColor(); ImGui::PopStyleVar();
    // dock bawah
    d = ImGui::GetWindowDrawList();
    Panel(d, {o.x+86, o.y+372}, {o.x+716, o.y+426}, IM_COL32(40,48,70,255), IM_COL32(26,32,48,255));
    struct { const char* name; int* v; } dock[5] = {{"Kill FX", &cfg.enabled}, {"Ganti-ganti", &cfg.cycle}, {"Aura", &cfg.aura}, {"Senjata", &cfg.wpnAura}, {"Jejak", &cfg.steps}};
    for (int i = 0; i < 5; ++i) {
        ImVec2 a{o.x+98+i*104.f, o.y+382};
        if (Hit(dock[i].name, a, {96, 34})) *dock[i].v = !*dock[i].v;
        d->AddRectFilled(a, {a.x+96, a.y+34}, *dock[i].v ? IM_COL32(60,120,255,220) : IM_COL32(255,255,255,ImGui::IsItemHovered() ? 40 : 16), 11);
        d->AddText({a.x+48-ImGui::CalcTextSize(dock[i].name).x/2, a.y+10}, white, dock[i].name);
    }
    if (Hit("save", {o.x+626, o.y+382}, {78, 34})) { SaveConfig(); open = false; }
    d->AddRectFilled({o.x+626, o.y+382}, {o.x+704, o.y+416}, IM_COL32(230,60,90,ImGui::IsItemHovered() ? 255 : 190), 11);
    d->AddText({o.x+644, o.y+392}, white, "Simpan");
    ImGui::End(); ImGui::PopStyleVar(2);
}
