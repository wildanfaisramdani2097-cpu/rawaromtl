#pragma once
#include <windows.h>
#include <d3d9.h>
#include <cmath>
#include <cstdint>
#include <string>
#include "imgui.h"

struct V3 { float x, y, z; };
inline V3 operator+(V3 a, V3 b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }

constexpr int FX_COUNT = 18;
inline const char* FX_NAME[FX_COUNT] = {"Hujan Pedang", "Sabit Malaikat Maut", "Meteor Kiamat", "Tentakel Kraken", "Besi Karatan", "Tali Langit", "Lonceng Hantu", "Peti Mati", "Lubang Hitam", "Petir Hukuman",
    "Penculikan UFO", "Balon Meletus", "Rahang Neraka", "Es Beku",
    "Meleleh Lava", "Kupu-Kupu Jiwa",
    "Supernova", "Erupsi Vulkanik"};

struct Config {
    int fx = 0, favorites = 0, pet = 0, aura = 0, wpnAura = 0, steps = 0;
    int enabled = 1, onlyMine = 1, randomFav = 0, rainbow = 0, sound = 1, banner = 1, cycle = 1, streak = 1, theme = 0, mark = 1, killAura = 1, hud = 1, cross = 0;
    float wpnUp = .09f, wpnFwd = 0.f;
    float color[3] = {0.65f, 0.2f, 1.f}, scale = 1.f, duration = 3.5f, volume = 0.7f;
};
inline Config cfg;
inline int streakTest;                 // diisi tombol tes di menu
inline int deaths, mineCount, myDeaths;   // statistik sesi
inline std::string assetDir;   // ...\RawaRontok\  (diakhiri backslash)

void UpdateEffects(float dt);                 // deteksi eliminasi, kosmetik pemain
void DrawEffects(ImDrawList* d, float dt);
void PreviewEffect(int fx);
void DrawGui(bool& open);
void SetupStyle();
void LoadConfig();
void SaveConfig();
