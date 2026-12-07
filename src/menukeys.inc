// ---------------------------------------------------------------- menu keys held back from the game (2.2.0-dev.301)
// While NewLook's menu shows (g_overlay), the keys it uses (I O K L J U H; ini [NewLook] MenuBlockKeys) do not reach
// the game: NFS13's I starts / stops the car's engine and has no rebind. The game reads the keyboard through
// DirectInput 8: the keyboard device's GetDeviceState / GetDeviceData (dinput8's shared vtable, A and W, patched once at
// the first frame, so devices made earlier count too) get those keys' presses taken out (releases kept: no key stuck
// down in the game). Window messages (WM_KEYDOWN / WM_CHAR of them) are held back too, in case the game reads those.
// Our own keys come from GetAsyncKeyState: not touched.
struct MkDIDOD { DWORD ofs, data, stamp, seq; UINT_PTR app; };   // DIDEVICEOBJECTDATA (DirectInput 8)
typedef HRESULT (WINAPI* MkStateFn)(void* dev, DWORD cb, void* data);
typedef HRESULT (WINAPI* MkDataFn)(void* dev, DWORD cb, MkDIDOD* od, DWORD* inOut, DWORD flags);
typedef HRESULT (WINAPI* MkCapsFn)(void* dev, void* caps);
static MkStateFn g_mkState[2];
static MkDataFn g_mkData[2];
static void** g_mkVt[2];
static bool g_mkDik[256];          // DirectInput scan codes held back
static bool g_mkVk[256];           // virtual keys held back (window messages)
static volatile LONG g_mkOn;       // the menu shows and our window is in front
static volatile LONG g_mkEsc;      // 2.2.0-dev.335: the lamp editor shows (menu in windows): Esc is ours (it leaves the editor)
static volatile LONG g_mkCntState, g_mkCntData, g_mkCntMsg;
static WNDPROC g_mkOldProc;
static HWND g_mkHwnd;
static char g_mkKeys[64] = "IOKLJUH";

static void MkKeysLoad()
{
    GetPrivateProfileStringA("NewLook", "MenuBlockKeys", "IOKLJUH", g_mkKeys, sizeof(g_mkKeys), g_iniPath);
    memset(g_mkDik, 0, sizeof(g_mkDik)); memset(g_mkVk, 0, sizeof(g_mkVk));
    for (const char* c = g_mkKeys; *c; ++c) {
        int vk = toupper((unsigned char)*c);
        if (!((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9'))) continue;
        g_mkVk[vk] = true;
        UINT sc = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
        if (sc && sc < 256) g_mkDik[sc] = true;
    }
}

// which of our two vtables a device uses (-1 none)
static int MkWhich(void* dev) { void** vt = *(void***)dev; return vt == g_mkVt[0] ? 0 : vt == g_mkVt[1] ? 1 : -1; }
static bool MkIsKeyboard(void* dev)
{
    static void* devs[16]; static signed char kind[16]; static int n;
    for (int k = 0; k < n; ++k) if (devs[k] == dev) return kind[k] == 1;
    struct { DWORD size, flags, devType, axes, buttons, povs, ffPeriod, ffRes, ffDelay, fw, hw; } caps = {};
    caps.size = sizeof(caps);
    bool kb = false;
    MkCapsFn f = (MkCapsFn)(*(void***)dev)[3];
    if (SUCCEEDED(f(dev, &caps))) kb = (caps.devType & 0xFF) == 0x13;   // DI8DEVTYPE_KEYBOARD
    if (n < 16) { devs[n] = dev; kind[n] = kb ? 1 : 0; ++n; }
    return kb;
}
static HRESULT WINAPI MkGetState(void* dev, DWORD cb, void* data)
{
    int w = MkWhich(dev);
    HRESULT hr = g_mkState[w < 0 ? 0 : w](dev, cb, data);
    if (SUCCEEDED(hr) && g_mkOn && cb == 256 && data) {
        unsigned char* s = (unsigned char*)data;
        for (int k = 0; k < 256; ++k) if ((g_mkDik[k] || (k == 1 && g_mkEsc) || g_profBlock) && (s[k] & 0x80)) { s[k] = 0; InterlockedIncrement(&g_mkCntState); }   // (DIK_ESCAPE 1)
    }
    return hr;
}
static HRESULT WINAPI MkGetData(void* dev, DWORD cb, MkDIDOD* od, DWORD* inOut, DWORD flags)
{
    int w = MkWhich(dev);
    HRESULT hr = g_mkData[w < 0 ? 0 : w](dev, cb, od, inOut, flags);
    if (SUCCEEDED(hr) && g_mkOn && od && inOut && *inOut && cb >= 8 && MkIsKeyboard(dev)) {
        DWORD n = *inOut, kept = 0;
        unsigned char* b = (unsigned char*)od;
        for (DWORD i = 0; i < n; ++i) {
            MkDIDOD* e = (MkDIDOD*)(b + i * cb);
            if (e->ofs < 256 && (g_mkDik[e->ofs] || (e->ofs == 1 && g_mkEsc) || g_profBlock) && (e->data & 0x80)) { InterlockedIncrement(&g_mkCntData); continue; }   // a press: dropped
            if (kept != i) memmove(b + kept * cb, e, cb);
            ++kept;
        }
        *inOut = kept;
    }
    return hr;
}
static LRESULT CALLBACK MkWndProc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    if (g_mkOn && (m == WM_KEYDOWN || m == WM_SYSKEYDOWN) && wp < 256 && (g_mkVk[wp] || (wp == VK_ESCAPE && g_mkEsc) || g_profBlock)) { InterlockedIncrement(&g_mkCntMsg); return 0; }
    if (g_mkOn && m == WM_CHAR && (g_profBlock || (wp < 256 && g_mkVk[toupper((int)wp) & 0xFF]))) return 0;   // (2.2.0-dev.469: a name typed)
    return CallWindowProcA(g_mkOldProc, h, m, wp, lp);
}

static void MkInstallDI()
{
    char path[MAX_PATH];
    GetSystemDirectoryA(path, MAX_PATH);
    strcat(path, "\\dinput8.dll");
    HMODULE m = LoadLibraryA(path);
    typedef HRESULT (WINAPI* CreateFn)(HINSTANCE, DWORD, REFIID, void**, void*);
    CreateFn create = m ? (CreateFn)GetProcAddress(m, "DirectInput8Create") : 0;
    if (!create) { Log("menu keys: no dinput8 (%s): only window messages held back", path); return; }
    static const GUID iidA = { 0xBF798030, 0x483A, 0x4DA2, { 0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00 } };   // IID_IDirectInput8A
    static const GUID iidW = { 0xBF798031, 0x483A, 0x4DA2, { 0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00 } };   // IID_IDirectInput8W
    static const GUID sysKb = { 0x6F1D2B61, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };   // GUID_SysKeyboard
    for (int w = 0; w < 2; ++w) {
        void* di = 0;
        if (FAILED(create(GetModuleHandleA(0), 0x0800, w ? iidW : iidA, &di, 0)) || !di) { Log("menu keys: DirectInput8Create %c failed", w ? 'W' : 'A'); continue; }
        typedef HRESULT (WINAPI* CreateDevFn)(void*, REFGUID, void**, void*);
        typedef ULONG (WINAPI* RelFn)(void*);
        void* dev = 0;
        if (SUCCEEDED(((CreateDevFn)(*(void***)di)[3])(di, sysKb, &dev, 0)) && dev) {
            void** vt = *(void***)dev;
            if (vt == g_mkVt[0]) { Log("menu keys: W keyboard shares the A vtable"); }
            else if ((void*)vt[9] == (void*)MkGetState) { Log("menu keys: vtable already ours"); }
            else {
                DWORD old;
                if (VirtualProtect(vt + 9, 8, PAGE_EXECUTE_READWRITE, &old)) {
                    g_mkVt[w] = vt;
                    g_mkState[w] = (MkStateFn)vt[9];
                    g_mkData[w] = (MkDataFn)vt[10];
                    InterlockedExchangePointer(&vt[9], (void*)MkGetState);
                    InterlockedExchangePointer(&vt[10], (void*)MkGetData);
                    VirtualProtect(vt + 9, 8, old, &old);
                    Log("menu keys: DirectInput keyboard %c hooked (vtable %p)", w ? 'W' : 'A', vt);
                }
            }
            ((RelFn)(*(void***)dev)[2])(dev);
        } else Log("menu keys: no keyboard device %c", w ? 'W' : 'A');
        ((RelFn)(*(void***)di)[2])(di);
    }
    // (the module stays loaded: the vtables live in it)
}

// 2.2.0-dev.336: the game reads its keys with GetAsyncKeyState too (dev.335's log: DirectInput 0 held back, the
// engine still went on / off on I). NFS13.exe has no import of it (it takes it with GetProcAddress): user32's
// GetAsyncKeyState itself is hooked (its hot-patch area, or after another hook's jump) and only the calls made from
// NFS13.exe's code get the held keys as up; ours, DroneCam's and the rest pass as they are
typedef SHORT (WINAPI* MkGaksFn)(int);
static MkGaksFn g_mkGaksReal;
static volatile LONG g_mkCntGaks, g_mkCntGaksCalls;
static unsigned char *g_mkExeLo, *g_mkExeHi;
#include <intrin.h>
#pragma intrinsic(_ReturnAddress)
static SHORT WINAPI MkGaks(int vk)
{
    SHORT r = g_mkGaksReal(vk);
    unsigned char* ra = (unsigned char*)_ReturnAddress();
    if (ra >= g_mkExeLo && ra < g_mkExeHi && vk > 0 && vk < 256) {
        if (g_mkVk[vk]) InterlockedIncrement(&g_mkCntGaksCalls);
        if (r && g_mkOn && (g_mkVk[vk] || (vk == VK_ESCAPE && g_mkEsc) || g_profBlock)) { InterlockedIncrement(&g_mkCntGaks); return 0; }
    }
    return r;
}
static void MkInstallGaks()
{
    unsigned char* base = (unsigned char*)GetModuleHandleA(0);
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    g_mkExeLo = base; g_mkExeHi = base + nt->OptionalHeader.SizeOfImage;
    unsigned char* f = (unsigned char*)GetProcAddress(GetModuleHandleA("user32.dll"), "GetAsyncKeyState");
    if (!f) { Log("menu keys: no user32 GetAsyncKeyState"); return; }
    DWORD old;
    if (f[0] == 0x8B && f[1] == 0xFF && (f[-5] == 0xCC || f[-5] == 0x90) && f[-5] == f[-4] && f[-4] == f[-3] && f[-3] == f[-2] && f[-2] == f[-1]) {
        // hot patch: a long jump in the 5 bytes before, then "jmp -7" over mov edi, edi (one 2-byte write)
        if (!VirtualProtect(f - 5, 7, PAGE_EXECUTE_READWRITE, &old)) return;
        g_mkGaksReal = (MkGaksFn)(f + 2);
        f[-5] = 0xE9; *(LONG*)(f - 4) = (LONG)((unsigned char*)MkGaks - f);
        InterlockedExchange16((volatile SHORT*)f, (SHORT)0xF9EB);
        VirtualProtect(f - 5, 7, old, &old);
        Log("menu keys: GetAsyncKeyState hooked (hot patch at %p); the game's calls filtered (exe %p..%p)", f, g_mkExeLo, g_mkExeHi);
    } else if (f[0] == 0xE9) {   // another hook's jump (the Steam overlay's?): ours first, then that one
        if (!VirtualProtect(f, 5, PAGE_EXECUTE_READWRITE, &old)) return;
        g_mkGaksReal = (MkGaksFn)(f + 5 + *(LONG*)(f + 1));
        InterlockedExchange((volatile LONG*)(f + 1), (LONG)((unsigned char*)MkGaks - (f + 5)));
        VirtualProtect(f, 5, old, &old);
        Log("menu keys: GetAsyncKeyState hooked (after another hook's jump to %p)", (void*)g_mkGaksReal);
    } else if (f[0] == 0xEB && f[1] == 0xF9 && f[-5] == 0xE9) {   // another hot patch there
        if (!VirtualProtect(f - 5, 7, PAGE_EXECUTE_READWRITE, &old)) return;
        g_mkGaksReal = (MkGaksFn)(f + *(LONG*)(f - 4));
        InterlockedExchange((volatile LONG*)(f - 4), (LONG)((unsigned char*)MkGaks - f));
        VirtualProtect(f - 5, 7, old, &old);
        Log("menu keys: GetAsyncKeyState hooked (after another hot patch to %p)", (void*)g_mkGaksReal);
    } else Log("menu keys: GetAsyncKeyState not hooked: its start %02x %02x %02x %02x %02x %02x", f[0], f[1], f[2], f[3], f[4], f[5]);
}

// once a frame (Present, after Keys): the switch, the hooks at the first frame, the window's procedure
static void MkTick()
{
    static bool tried;
    if (!tried) { tried = true; MkKeysLoad(); MkInstallDI(); MkInstallGaks(); }
    if (g_hwnd && g_hwnd != g_mkHwnd) {
        if (g_mkHwnd && g_mkOldProc && (WNDPROC)GetWindowLongPtrA(g_mkHwnd, GWLP_WNDPROC) == MkWndProc)
            SetWindowLongPtrA(g_mkHwnd, GWLP_WNDPROC, (LONG_PTR)g_mkOldProc);
        g_mkHwnd = g_hwnd;
        g_mkOldProc = (WNDPROC)SetWindowLongPtrA(g_hwnd, GWLP_WNDPROC, (LONG_PTR)MkWndProc);
        Log("menu keys: window %p procedure wrapped (keys held back while the menu shows: %s)", g_hwnd, g_mkKeys);
    }
    LONG on = g_overlay && OurWindowActive() ? 1 : 0;
    LONG esc = on && g_menuStyle && g_view == 24 ? 1 : 0;
    if (esc != g_mkEsc) InterlockedExchange(&g_mkEsc, esc);
    if (on != g_mkOn) {
        InterlockedExchange(&g_mkOn, on);
        if (!on) Log("menu keys: menu closed; presses held back: DirectInput state %ld, events %ld, window messages %ld, GetAsyncKeyState %ld (the game asked %ld times)",
                     g_mkCntState, g_mkCntData, g_mkCntMsg, g_mkCntGaks, g_mkCntGaksCalls);
    }
}
