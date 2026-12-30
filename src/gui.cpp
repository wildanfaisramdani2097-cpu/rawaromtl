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
    c[ImGuiCol_WindowBg] = {.03f, .02f, .06f, .96f}; c[ImGuiCol_ChildBg] = {.07f, .05f, .12f, 1};
    c[ImGuiCol_Button] = {.28f, .08f, .5f, 1}; c[ImGuiCol_ButtonHovered] = {.15f, .45f, 1, 1};
    c[ImGuiCol_ButtonActive] = {.85f, .1f, .25f, 1}; c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrab] = {1, .78f, .25f, 1};
    c[ImGuiCol_FrameBg] = {.13f, .09f, .22f, 1};
}

static bool GlowButton(const char* label, bool selected, ImVec2 size) {
    if (selected) ImGui::PushStyleColor(ImGuiCol_Button, {.55f, .12f, .9f, 1});
    bool hit = ImGui::Button(label, size);
    if (selected) ImGui::PopStyleColor();
    if (selected || ImGui::IsItemHovered()) {
        ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        float pulse = .6f + .4f * sinf((float)ImGui::GetTime() * 4);
        for (int i = 1; i <= 3; ++i)
            ImGui::GetWindowDrawList()->AddRect({a.x-i, a.y-i}, {b.x+i, b.y+i}, IM_COL32(120, 80, 255, (int)(90 * pulse / i)), 9, 0, 2);
    }
    return hit;
}
static void Toggle(const char* label, int& v) { bool b = v != 0; if (ImGui::Checkbox(label, &b)) v = b; }

static void EffectList(bool onlyFav) {
    for (int i = 0; i < FX_COUNT; ++i) {
        if (onlyFav && !(cfg.favorites & (1 << i))) continue;
        ImGui::PushID(i);
        if (GlowButton(FX_NAME[i], cfg.fx == i, {230, 34})) cfg.fx = i;
        ImGui::SameLine(); if (ImGui::Button("Preview")) PreviewEffect(i);
        ImGui::SameLine(); if (ImGui::Button((cfg.favorites & (1 << i)) ? "* Favorit" : "+ Favorit")) cfg.favorites ^= 1 << i;
        ImGui::PopID();
    }
    if (onlyFav && !cfg.favorites) ImGui::TextDisabled("Belum ada favorit.");
}

void DrawGui(bool& open) {
    static int page = 0;
    ImGui::SetNextWindowSize({760, 510}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("KILL EFEK RAWA RONTOK 3.0", &open, ImGuiWindowFlags_NoCollapse)) { ImGui::End(); return; }
    ImVec2 a = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddRectFilledMultiColor(a, {a.x + w, a.y + 5},
        IM_COL32(170,40,255,255), IM_COL32(30,140,255,255), IM_COL32(255,190,50,255), IM_COL32(230,30,60,255));
    ImGui::Dummy({w, 8});
    ImGui::BeginChild("side", {190, 0}, ImGuiChildFlags_Border);
    for (int i = 0; i < 11; ++i) {
        if (GlowButton((std::string("     ") + PAGES[i]).c_str(), page == i, {-1, 30})) page = i;
        ImVec2 m = ImGui::GetItemRectMin();
        ImGui::GetWindowDrawList()->AddNgonFilled({m.x + 15, m.y + 15}, 6, IM_COL32(255,195,60,255), 3 + i % 4);  // ikon
    }
    ImGui::EndChild(); ImGui::SameLine();
    ImGui::BeginChild("body", {0, 0}, ImGuiChildFlags_Border);
    ImGui::TextColored({1, .78f, .25f, 1}, "%s", PAGES[page]); ImGui::Separator();
    switch (page) {
    case 0:
        Toggle("Kill effect aktif", cfg.enabled);
        ImGui::Text("Efek terpilih: %s", FX_NAME[cfg.fx]);
        ImGui::Text("FPS: %.0f", ImGui::GetIO().Framerate);
        if (GlowButton("Preview efek", false, {180, 36})) PreviewEffect(cfg.fx);
        break;
    case 1: case 2: EffectList(false); break;
    case 3: ImGui::RadioButton("Tanpa pet", &cfg.pet, 0); ImGui::RadioButton("Tengkorak", &cfg.pet, 1); ImGui::RadioButton("Orb roh", &cfg.pet, 2); break;
    case 4: Toggle("Aura karakter (cincin energi)", cfg.aura); break;
    case 5: Toggle("Aura senjata (di tangan kanan)", cfg.wpnAura); break;
    case 6: Toggle("Jejak kaki bercahaya", cfg.steps); break;
    case 7:
        Toggle("Suara efek", cfg.sound);
        ImGui::SliderFloat("Volume", &cfg.volume, 0, 1, "%.2f");
        ImGui::TextWrapped("Setiap efek memakai RawaRontok/fx1.wav - fx4.wav (PCM 16-bit).");
        break;
    case 8: Toggle("Acak dari favorit saat kill", cfg.randomFav); EffectList(true); break;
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
        if (GlowButton("Simpan", false, {120, 32})) { SaveConfig(); saved = ImGui::GetTime(); }
        if (ImGui::GetTime() - saved < 2) { ImGui::SameLine(); ImGui::TextColored({.3f, 1, .5f, 1}, "Konfigurasi tersimpan"); }
    }
    ImGui::EndChild(); ImGui::End();
}
