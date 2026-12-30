#include "common.h"
#include <MinHook.h>
#include "imgui_impl_dx9.h"
#include "imgui_impl_win32.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
using PresentFn = HRESULT(__stdcall*)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
using ResetFn = HRESULT(__stdcall*)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
using MouseFn = void(__fastcall*)(void*, void*);
static PresentFn oPresent; static ResetFn oReset; static MouseFn oMouse;
static WNDPROC oWndProc; static bool ready, menu; static HMODULE self;

// Perintah chat: dikenali dari ketikan, lalu Enter diganti Esc agar tidak terkirim ke server
static std::string typed;
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CHAR) {
        if (w == '/') typed = "/";
        else if (w == 8) { if (!typed.empty()) typed.pop_back(); }
        else if (!typed.empty() && w > 32 && w < 127 && typed.size() < 20) typed += (char)tolower((int)w);
    }
    if (m == WM_KEYDOWN) {
        if (w == VK_ESCAPE) { typed.clear(); if (menu) { menu = false; SaveConfig(); return 0; } }
        if (w == 'K' && (GetKeyState(VK_CONTROL) & 0x8000) && !(l & (1 << 30))) { menu = !menu; return 0; }
        if (w == VK_RETURN) {
            bool hit = typed == "/kefek" || typed == "/rawarontek" || typed == "/killeffects";
            typed.clear();
            if (hit) { menu = true; return CallWindowProcA(oWndProc, h, WM_KEYDOWN, VK_ESCAPE, 0); }
        }
    }
    if (m == WM_KILLFOCUS) typed.clear();
    if (ready) ImGui_ImplWin32_WndProcHandler(h, m, w, l);
    if (menu && ((m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) || (m >= WM_KEYFIRST && m <= WM_KEYLAST && m != WM_KEYUP))) return 0;
    return CallWindowProcA(oWndProc, h, m, w, l);
}

static void __fastcall HookMouse(void* pad, void* edx) { if (!menu) oMouse(pad, edx); }

static HRESULT __stdcall HookPresent(IDirect3DDevice9* dev, const RECT* a, const RECT* b, HWND c, const RGNDATA* d) {
    if (!ready) {
        D3DDEVICE_CREATION_PARAMETERS p;
        if (SUCCEEDED(dev->GetCreationParameters(&p))) {
            ImGui::CreateContext(); ImGui::GetIO().IniFilename = nullptr; SetupStyle();
            ImGui_ImplWin32_Init(p.hFocusWindow); ImGui_ImplDX9_Init(dev);
            oWndProc = (WNDPROC)SetWindowLongPtrA(p.hFocusWindow, GWLP_WNDPROC, (LONG_PTR)WndProc);
            ready = true;
        }
    }
    if (ready && dev->TestCooperativeLevel() == D3D_OK) {   // lewati saat Alt+Tab
        ImGui_ImplDX9_NewFrame(); ImGui_ImplWin32_NewFrame();
        ImGui::GetIO().MouseDrawCursor = menu;
        ImGui::NewFrame();
        bool paused = *(uint8_t*)0xBA67A4 != 0;
        float dt = ImGui::GetIO().DeltaTime; if (dt > .1f) dt = .1f;
        if (!paused) { UpdateEffects(dt); DrawEffects(ImGui::GetBackgroundDrawList(), dt); }
        if (menu) { DrawGui(menu); if (!menu) SaveConfig(); }
        ImGui::Render();
        if (SUCCEEDED(dev->BeginScene())) { ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData()); dev->EndScene(); }
    }
    return oPresent(dev, a, b, c, d);
}
static HRESULT __stdcall HookReset(IDirect3DDevice9* dev, D3DPRESENT_PARAMETERS* pp) {
    if (ready) ImGui_ImplDX9_InvalidateDeviceObjects();
    return oReset(dev, pp);   // objek dibuat ulang otomatis pada NewFrame berikutnya
}

static DWORD WINAPI Init(LPVOID) {
    if (*(uint32_t*)0x82457C != 0x94BF) return 0;   // bukan 1.0 US: tidak aktif
    IDirect3DDevice9** dev = (IDirect3DDevice9**)0xC97C28;
    while (!*dev) Sleep(100);
    Sleep(3000);                                    // beri waktu SA-MP memasang hook-nya
    char path[MAX_PATH]; GetModuleFileNameA(self, path, MAX_PATH);
    assetDir = path; assetDir = assetDir.substr(0, assetDir.find_last_of('\\') + 1) + "RawaRontok\\";
    LoadConfig();
    void** vt = *(void***)*dev;
    if (MH_Initialize() != MH_OK) return 0;
    MH_CreateHook(vt[17], (void*)HookPresent, (void**)&oPresent);
    MH_CreateHook(vt[16], (void*)HookReset, (void**)&oReset);
    MH_CreateHook((void*)0x53F3C0, (void*)HookMouse, (void**)&oMouse);
    MH_EnableHook(MH_ALL_HOOKS);
    return 0;
}
BOOL WINAPI DllMain(HMODULE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { self = h; DisableThreadLibraryCalls(h); CloseHandle(CreateThread(nullptr, 0, Init, nullptr, 0, nullptr)); }
    return TRUE;
}
