// NewLookCC.exe (2.2.0-dev.260): NewLook.hlsl's shaders compiled outside the game, 64-bit, on all cores, into
// scripts\NewLook_cache with the keys newlook.cpp's CachedCompile uses (FNV-1a 64 of the source, entry, target, the
// defines, the flags). The game (32-bit) compiled them a few at a time to keep its address space (~2.5-5 min after
// each update); here all at once. Started by NewLook.asi at the game's start (StartHelperCompile), or by hand:
//   NewLookCC.exe [scripts folder] [NewLook.hlsl]    (default: this exe's folder, its NewLook.hlsl)
// Log: NewLook_cache\NewLookCC.log
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "cloudcommon.inc"
#include "shlist.inc"

typedef HRESULT(WINAPI* D3DCompileFn)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR,
                                      LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
static D3DCompileFn g_compile;
static char g_cache[MAX_PATH];
static char* g_src;
static size_t g_n;
static bool g_fl41 = false, g_fl11 = false;   // (2.2.0-dev.526: g_fl11: the compute shaders, cs_5_0)
// (the game asks for feature level 10.0: ps_4_0; NewLook.asi notes the real one in featurelevel.txt)
static volatile LONG g_next, g_made, g_had, g_failed;
static FILE* g_log;
// 2.2.0-dev.310: the progress for the game's status line (NewLook.asi reads it): a shared page "Local\\NewLookCCProgress",
// written by the one run holding the mutex (the same layout in newlook.cpp's CcProgress)
struct NlccShared { volatile LONG running, total, done, t0, pid, expect; };   // (expect: the last full run's ms, 0 unknown)
static NlccShared* g_sh;
static void Prog() { if (g_sh) g_sh->done = g_made + g_had + g_failed; }
static CRITICAL_SECTION g_cs;

static void Log(const char* fmt, ...)
{
    va_list a; va_start(a, fmt);
    EnterCriticalSection(&g_cs);
    if (g_log) { vfprintf(g_log, fmt, a); fputc('\n', g_log); fflush(g_log); }
    va_end(a); va_start(a, fmt);
    vprintf(fmt, a); putchar('\n');
    LeaveCriticalSection(&g_cs);
    va_end(a);
}
static unsigned long long Fnv(unsigned long long h, const void* p, size_t n)
{
    const unsigned char* b = (const unsigned char*)p;
    for (size_t k = 0; k < n; ++k) h = (h ^ b[k]) * 1099511628211ull;
    return h;
}
// the heavy ones (PS_Sun, ~1 min each) first, so the light ones fill the cores while they run
static int g_order[kShN];
static DWORD WINAPI Worker(LPVOID)
{
    for (;;) {
        Prog();
        LONG q = InterlockedIncrement(&g_next) - 1;
        if (q >= kShN) return 0;
        int k = g_order[q];
        if (kShList[k].target[0] == 'c' && !g_fl11) continue;   // (2.2.0-dev.526: compute only at FL 11, as the game's ShWorker)
        D3D_SHADER_MACRO mac[5] = {};
        int nm = 0;
        if (kShList[k].depth) { mac[nm].Name = "WRITE_DEPTH"; mac[nm++].Definition = "1"; }
        if (kShList[k].blend) { mac[nm].Name = "BLEND_OUT"; mac[nm++].Definition = "1"; }
        if (kShList[k].lean) { mac[nm].Name = "SUN_LEAN"; mac[nm++].Definition = kShList[k].lean == 2 ? "2" : "1"; }
        const char* tgt = kShList[k].target;
        if (g_fl41 && !strcmp(tgt, "ps_4_0")) { tgt = "ps_4_1"; mac[nm].Name = "LS_CMP"; mac[nm++].Definition = "1"; }
        // the key: as CachedCompile (newlook.cpp)
        unsigned long long h = 14695981039346656037ull;
        h = Fnv(h, g_src, g_n);
        h = Fnv(h, kShList[k].entry, strlen(kShList[k].entry) + 1);
        h = Fnv(h, tgt, strlen(tgt) + 1);
        for (int m = 0; m < nm; ++m) { h = Fnv(h, mac[m].Name, strlen(mac[m].Name) + 1); h = Fnv(h, mac[m].Definition, strlen(mac[m].Definition) + 1); }
        UINT fl[2] = { D3DCOMPILE_OPTIMIZATION_LEVEL3, 0 };
        h = Fnv(h, fl, sizeof(fl));
        char path[MAX_PATH];
        _snprintf(path, MAX_PATH - 1, "%s%016llx.cso", g_cache, h);
        path[MAX_PATH - 1] = 0;
        if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) { InterlockedIncrement(&g_had); continue; }
        DWORD t0 = GetTickCount();
        ID3DBlob *code = 0, *err = 0;
        HRESULT hr = g_compile(g_src, g_n, "NewLook.hlsl", mac, 0, kShList[k].entry, tgt, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err);
        if (SUCCEEDED(hr) && code) {
            char tmp[MAX_PATH];
            _snprintf(tmp, MAX_PATH - 1, "%s.cc%lu.tmp", path, GetCurrentThreadId());
            tmp[MAX_PATH - 1] = 0;
            bool ok = false;
            if (FILE* f = fopen(tmp, "wb")) {
                ok = fwrite(code->GetBufferPointer(), 1, code->GetBufferSize(), f) == code->GetBufferSize();
                ok = fclose(f) == 0 && ok;
                if (!ok || !MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING)) { DeleteFileA(tmp); ok = false; }
            }
            InterlockedIncrement(ok ? &g_made : &g_failed);
            Log("%-16s %-7s%s%s%s  %5lu ms%s", kShList[k].entry, tgt, kShList[k].depth ? " depth" : "", kShList[k].blend ? " blend" : "",
                kShList[k].lean ? (kShList[k].lean == 2 ? " lean2" : " lean1") : "", GetTickCount() - t0, ok ? "" : "  (not written)");
        } else {
            InterlockedIncrement(&g_failed);
            Log("%s %s: FAILED %08lx\n%s", kShList[k].entry, tgt, (unsigned long)hr, err ? (const char*)err->GetBufferPointer() : "");
        }
        if (code) code->Release();
        if (err) err->Release();
    }
}

int main(int argc, char** argv)
{
    InitializeCriticalSection(&g_cs);
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);   // (the game, if running, first)
    char dir[MAX_PATH];
    if (argc > 1) {
        strncpy(dir, argv[1], MAX_PATH - 2); dir[MAX_PATH - 2] = 0;
    } else {
        GetModuleFileNameA(0, dir, MAX_PATH);
        char* s = strrchr(dir, '\\'); if (s) s[1] = 0;
    }
    size_t dl = strlen(dir);
    if (dl && dir[dl - 1] != '\\' && dir[dl - 1] != '/') strcat(dir, "\\");
    // one at a time (the game may start it while one from a build still runs)
    HANDLE mx = CreateMutexA(0, TRUE, "Local\\NewLookCC");
    if (mx && GetLastError() == ERROR_ALREADY_EXISTS) { WaitForSingleObject(mx, 15 * 60 * 1000); }
    sprintf(g_cache, "%sNewLook_cache\\", dir);
    CreateDirectoryA(g_cache, 0);
    char lp[MAX_PATH];
    sprintf(lp, "%sNewLookCC.log", g_cache);
    g_log = fopen(lp, "w");
    char fp[MAX_PATH];
    sprintf(fp, "%sfeaturelevel.txt", g_cache);
    if (FILE* f = fopen(fp, "r")) { unsigned v = 0; if (fscanf(f, "%x", &v) == 1) { g_fl41 = v >= 0xa100; g_fl11 = v >= 0xb000; } fclose(f); }
    HMODULE m = LoadLibraryA("d3dcompiler_47.dll");
    g_compile = m ? (D3DCompileFn)GetProcAddress(m, "D3DCompile") : 0;
    if (!g_compile) { Log("d3dcompiler_47.dll not found"); return 2; }
    char hp[MAX_PATH];
    if (argc > 2) { strncpy(hp, argv[2], MAX_PATH - 1); hp[MAX_PATH - 1] = 0; } else sprintf(hp, "%sNewLook.hlsl", dir);
    FILE* f = fopen(hp, "rb");
    if (!f) { Log("%s not found", hp); return 3; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    size_t nc = strlen(kCloudCommon);
    g_src = (char*)malloc(nc + n + 1);
    memcpy(g_src, kCloudCommon, nc);
    fread(g_src + nc, 1, n, f);
    fclose(f);
    g_src[nc + n] = 0;
    g_n = nc + n;
    int o = 0;
    for (int k = 0; k < kShN; ++k) if (!strcmp(kShList[k].entry, "PS_Sun")) g_order[o++] = k;
    for (int k = 0; k < kShN; ++k) if (strcmp(kShList[k].entry, "PS_Sun")) g_order[o++] = k;
    SYSTEM_INFO si; GetSystemInfo(&si);
    int nt = (int)si.dwNumberOfProcessors;
    nt = nt < 1 ? 1 : nt > 32 ? 32 : nt;
    DWORD t0 = GetTickCount();
    HANDLE shm = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, 4096, "Local\\NewLookCCProgress");
    g_sh = shm ? (NlccShared*)MapViewOfFile(shm, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(NlccShared)) : 0;
    char lastp[MAX_PATH];
    sprintf(lastp, "%scc_last_ms.txt", g_cache);
    long lastMs = 0;
    if (FILE* lf = fopen(lastp, "r")) { if (fscanf(lf, "%ld", &lastMs) != 1) lastMs = 0; fclose(lf); }
    if (g_sh) { g_sh->total = kShN; g_sh->done = 0; g_sh->t0 = (LONG)t0; g_sh->pid = (LONG)GetCurrentProcessId(); g_sh->expect = lastMs; g_sh->running = 1; }
    Log("NewLookCC: %s, %d shaders, %d threads, %s", hp, kShN, nt, g_fl41 ? "ps_4_1" : "ps_4_0");
    HANDLE th[32];
    int made = 0;
    for (int t = 0; t < nt; ++t) if ((th[made] = CreateThread(0, 1 << 20, Worker, 0, 0, 0)) != 0) ++made;
    if (!made) Worker(0);
    WaitForMultipleObjects(made, th, TRUE, INFINITE);
    Prog();
    if (g_sh) g_sh->running = 0;
    if (g_made > kShN / 2) if (FILE* lf = fopen(lastp, "w")) { fprintf(lf, "%lu\n", GetTickCount() - t0); fclose(lf); }   // (a full run: the next one's estimate)
    Log("NewLookCC: %lu ms: %ld compiled, %ld already there, %ld failed", GetTickCount() - t0, g_made, g_had, g_failed);
    if (g_log) fclose(g_log);
    if (mx) ReleaseMutex(mx);
    return g_failed ? 1 : 0;
}
