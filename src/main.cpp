#define DIRECTINPUT_VERSION 0x0800
#include "common.h"
#include <dinput.h>
#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")
#include <MinHook.h>
#include "imgui_impl_dx9.h"

using PresentFn = HRESULT(__stdcall*)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
using ResetFn = HRESULT(__stdcall*)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
using StateFn = HRESULT(__stdcall*)(IDirectInputDevice8A*, DWORD, LPVOID);
static PresentFn oPresent; static ResetFn oReset; static StateFn oState;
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
    if (menu && ((m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) || (m >= WM_KEYFIRST && m <= WM_KEYLAST && m != WM_KEYUP))) return 0;
    return CallWindowProcA(oWndProc, h, m, w, l);
}

// Mouse dibaca langsung dari DirectInput (GTA mengunci kursor Windows)
static float mx, my, wheel;
static bool down[2], clicked[2], wasOpen;
static HRESULT __stdcall HookState(IDirectInputDevice8A* dev, DWORD size, LPVOID data) {
    HRESULT hr = oState(dev, size, data);
    if (menu && SUCCEEDED(hr) && data && (size == sizeof(DIMOUSESTATE) || size == sizeof(DIMOUSESTATE2))) {
        DIMOUSESTATE* m = (DIMOUSESTATE*)data;   // awal struktur keduanya sama
        mx += m->lX; my += m->lY; wheel += m->lZ / 120.f;
        for (int i = 0; i < 2; ++i) {
            down[i] = (m->rgbButtons[i] & 0x80) != 0;
            clicked[i] |= down[i];
        }
        ZeroMemory(data, size);                  // game tidak menerima input: kamera diam
    }
    return hr;
}
static void FeedMouse() {
    ImGuiIO& io = ImGui::GetIO();
    if (menu && !wasOpen) { mx = io.DisplaySize.x / 2; my = io.DisplaySize.y / 2; wheel = 0; }
    wasOpen = menu;
    if (!menu) return;
    mx = mx < 0 ? 0 : mx > io.DisplaySize.x ? io.DisplaySize.x : mx;
    my = my < 0 ? 0 : my > io.DisplaySize.y ? io.DisplaySize.y : my;
    io.AddMousePosEvent(mx, my);
    for (int i = 0; i < 2; ++i) { io.AddMouseButtonEvent(i, down[i] || clicked[i]); clicked[i] = false; }
    if (wheel != 0) { io.AddMouseWheelEvent(0, wheel); wheel = 0; }
}

// Ukuran layar dan waktu diisi sendiri, tanpa backend Win32 (ia membaca kursor Windows)
static void FrameInfo(IDirect3DDevice9* dev) {
    ImGuiIO& io = ImGui::GetIO();
    IDirect3DSurface9* bb = nullptr; D3DSURFACE_DESC desc;
    if (SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) {
        if (SUCCEEDED(bb->GetDesc(&desc))) io.DisplaySize = ImVec2((float)desc.Width, (float)desc.Height);
        bb->Release();
    }
    static ULONGLONG last = GetTickCount64();
    ULONGLONG now = GetTickCount64();
    io.DeltaTime = now > last ? (now - last) / 1000.f : 1.f / 60;
    last = now;
}
static HRESULT __stdcall HookPresent(IDirect3DDevice9* dev, const RECT* a, const RECT* b, HWND c, const RGNDATA* d) {
    if (!ready) {
        D3DDEVICE_CREATION_PARAMETERS p;
        if (SUCCEEDED(dev->GetCreationParameters(&p))) {
            ImGui::CreateContext(); ImGui::GetIO().IniFilename = nullptr; SetupStyle();
            ImGui_ImplDX9_Init(dev);
            oWndProc = (WNDPROC)SetWindowLongPtrA(p.hFocusWindow, GWLP_WNDPROC, (LONG_PTR)WndProc);
            ready = true;
        }
    }
    if (ready && dev->TestCooperativeLevel() == D3D_OK) {   // lewati saat Alt+Tab
        ImGui_ImplDX9_NewFrame(); FrameInfo(dev);
        FeedMouse();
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
// Gambar efek di dalam pass 3D game
void RenderWorld();
static void (__cdecl* oEffects)();
static void __cdecl HookEffects() { oEffects(); RenderWorld(); }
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
    IDirectInput8A* di = nullptr; IDirectInputDevice8A* mouse = nullptr;   // hanya untuk mengambil alamat fungsi
    if (SUCCEEDED(DirectInput8Create(GetModuleHandleA(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A, (void**)&di, nullptr))) {
        if (SUCCEEDED(di->CreateDevice(GUID_SysMouse, &mouse, nullptr))) {
            MH_CreateHook((*(void***)mouse)[9], (void*)HookState, (void**)&oState);
            mouse->Release();
        }
        di->Release();
    }
    MH_CreateHook((void*)0x53E170, (void*)HookEffects, (void**)&oEffects);
    MH_EnableHook(MH_ALL_HOOKS);
    return 0;
}
BOOL WINAPI DllMain(HMODULE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { self = h; DisableThreadLibraryCalls(h); CloseHandle(CreateThread(nullptr, 0, Init, nullptr, 0, nullptr)); }
    return TRUE;
}
