#include "common.h"
#include <cstdio>

static const char* PAGES[] = {"Dashboard", "Kill Effects", "Character Finishers", "Pets", "Character Auras",
    "Weapon Auras", "Footstep Effects", "Sounds", "Favorites", "Settings", "About"};

#define FIELDS(X) X(fx) X(favorites) X(pet) X(aura) X(wpnAura) X(steps) X(enabled) X(onlyMine) X(randomFav) X(rainbow) X(sound) X(banner)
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
    static const ImVec4 tint[FX_COUNT] = {{1,.2f,.25f,1}, {1,.78f,.25f,1}, {.25f,.9f,1,1}, {.75f,.35f,1,1}, {1,.45f,.1f,1}, {.85f,.68f,.4f,1}};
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

void DrawGui(bool& open) {
    static int page = 0;
    static float show = 0, slide = 0, barY = -1;
    static double lastDraw = 0;
    float dt = ImGui::GetIO().DeltaTime;
    if (ImGui::GetTime() - lastDraw > .2) show = 0;          // baru dibuka: fade in
    lastDraw = ImGui::GetTime();
    show += (1 - show) * fminf(1, dt*10); slide += (1 - slide) * fminf(1, dt*10);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, show);
    ImGui::SetNextWindowSize({780, 520}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("KILL EFEK RAWA RONTOK 3.0", &open, ImGuiWindowFlags_NoCollapse)) { ImGui::End(); ImGui::PopStyleVar(); return; }
    ImVec2 a = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x;
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilledMultiColor(a, {a.x+w, a.y+4}, IM_COL32(170,40,255,255), IM_COL32(30,140,255,255), IM_COL32(255,190,50,255), IM_COL32(230,30,60,255));
    float x = a.x + fmodf((float)ImGui::GetTime()*260, w - 80);
    d->AddRectFilledMultiColor({x, a.y}, {x+80, a.y+4}, 0, IM_COL32(255,255,255,170), IM_COL32(255,255,255,170), 0);
    {   // latar bintang bergerak yang saling terhubung
        ImVec2 o = ImGui::GetWindowPos(), sz = ImGui::GetWindowSize(); float tm = (float)ImGui::GetTime();
        ImVec2 pt[36];
        for (int i = 0; i < 36; ++i) {
            pt[i] = {o.x + fmodf(i*97.3f + tm*(8 + i%5*4), sz.x), o.y + fmodf(i*53.7f + sinf(tm*.6f + i)*18 + sz.y, sz.y)};
            float r, gr, b; ImGui::ColorConvertHSVtoRGB(fmodf(.7f + i*.011f + tm*.03f, 1.f), .7f, 1.f, r, gr, b);
            d->AddCircleFilled(pt[i], 1.5f + (i%3), ImGui::GetColorU32(ImVec4(r, gr, b, .55f)));
            for (int j = 0; j < i; ++j) {
                float dx = pt[i].x - pt[j].x, dy = pt[i].y - pt[j].y, q = dx*dx + dy*dy;
                if (q < 8100) d->AddLine(pt[i], pt[j], ImGui::GetColorU32(ImVec4(r, gr, b, .25f*(1 - q/8100))));
            }
        }
    }
    ImGui::Dummy({w, 8});
    ImGui::BeginChild("side", {190, 0}, ImGuiChildFlags_Border);
    d = ImGui::GetWindowDrawList();
    float top = ImGui::GetCursorScreenPos().y - ImGui::GetWindowPos().y;
    float target = top + page * 36.f;
    barY = barY < 0 ? target : barY + (target - barY) * fminf(1, dt*14);
    ImVec2 b{ImGui::GetCursorScreenPos().x, ImGui::GetWindowPos().y + barY};
    d->AddRectFilledMultiColor(b, {b.x+174, b.y+30}, IM_COL32(150,40,240,230), IM_COL32(40,110,255,90), IM_COL32(40,110,255,90), IM_COL32(150,40,240,230));
    d->AddRectFilled(b, {b.x+4, b.y+30}, IM_COL32(255,195,60,255), 2);
    for (int i = 0; i < 11; ++i) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("nav", {174, 30}) && page != i) { page = i; slide = 0; }
        float h = Anim("h", ImGui::IsItemHovered() ? 1.f : 0.f);
        ImGui::PopID();
        d->AddNgonFilled({p.x+18+4*h, p.y+15}, 6, IM_COL32(255,195,60,255), 3 + i%4);
        d->AddText({p.x+34+4*h, p.y+7}, ImGui::GetColorU32(ImGuiCol_Text), PAGES[i]);
        ImGui::Dummy({0, 0});
        ImGui::SetCursorScreenPos({p.x, p.y+36});
    }
    ImGui::Dummy({0, 0});
    ImGui::EndChild(); ImGui::SameLine();
    ImGui::BeginChild("body", {0, 0}, ImGuiChildFlags_Border);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (1-slide)*40);
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, show * (.2f + .8f*slide));
    ImGui::TextColored({1,.78f,.25f,1}, "%s", PAGES[page]); ImGui::Separator();
    switch (page) {
    case 0:
        Toggle("Kill effect aktif", cfg.enabled);
        ImGui::Text("Efek terpilih: %s", FX_NAME[cfg.fx]);
        ImGui::Text("FPS: %.0f", ImGui::GetIO().Framerate);
        if (ImGui::Button("Preview efek", {180, 36})) PreviewEffect(cfg.fx);
        break;
    case 1: case 2: Cards(false); break;
    case 3: ImGui::RadioButton("Tanpa pet", &cfg.pet, 0); ImGui::RadioButton("Tengkorak", &cfg.pet, 1); ImGui::RadioButton("Orb roh", &cfg.pet, 2); break;
    case 4: Toggle("Aura karakter", cfg.aura); break;
    case 5: Toggle("Aura senjata", cfg.wpnAura); break;
    case 6: Toggle("Jejak kaki", cfg.steps); break;
    case 7: Toggle("Suara efek", cfg.sound); ImGui::SliderFloat("Volume", &cfg.volume, 0, 1, "%.2f"); break;
    case 8: Toggle("Acak dari favorit saat kill", cfg.randomFav); Cards(true); break;
    case 9:
        Toggle("Hanya kill saya", cfg.onlyMine); Toggle("Tampilkan ELIMINATED", cfg.banner);
        Toggle("Warna pelangi", cfg.rainbow); ImGui::ColorEdit3("Warna RGB", cfg.color);
        ImGui::SliderFloat("Ukuran", &cfg.scale, .5f, 2.f); ImGui::SliderFloat("Durasi (detik)", &cfg.duration, 1, 8);
        break;
    default:
        ImGui::Text("KILL EFEK RAWA RONTOK 3.0"); ImGui::Text("Created by Rawarontek");
        ImGui::TextWrapped("Kosmetik lokal. Buka: CTRL+K, /kefek, /rawarontek, /killeffects");
    }
    if (page != 10) {
        ImGui::Separator();
        static double saved = -10;
        if (ImGui::Button("Simpan", {120, 32})) { SaveConfig(); saved = ImGui::GetTime(); }
        if (ImGui::GetTime() - saved < 2) { ImGui::SameLine(); ImGui::TextColored({.3f,1,.5f,1}, "Konfigurasi tersimpan"); }
    }
    ImGui::PopStyleVar(); ImGui::EndGroup();
    ImGui::EndChild(); ImGui::End(); ImGui::PopStyleVar();
}
