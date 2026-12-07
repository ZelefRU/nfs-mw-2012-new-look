// 2.2.0-dev.434 (CpuProfile 716): a sampling CPU profile of the render thread. The draw hooks' own timing (HKT) is
// mostly its rdtsc pairs at ~0.1 ms a hook, and the frame's CPU (ours round the game's draws ~7 ms) was spread over
// ~60 of them: where it really goes, sampled. A thread of ours suspends the render thread every ~1 ms for 10 s, reads
// its EIP; in our module: the offset; elsewhere: the module, and the nearest return address into our module on its
// stack (our caller, e.g. a hook asking Direct3D). NewLook_cpuprof.txt: offsets to map with tools\cpuprof.py and the
// build's NewLook.pdb (build\pdb\<version>).
static volatile LONG g_cpRun;
static const int kCpOurs = 8192, kCpFor = 2048, kCpMods = 32;
struct CpOurs { DWORD off; DWORD n; };
struct CpFor { DWORD mod, off; DWORD n; };   // a foreign module (index), our caller's offset (0: none found)
// 2.2.0-dev.436: two threads: [0] the one drawing (the first immediate draw of a frame: g_drawTid), [1] the one calling
// Present. dev.435's profile sampled Present's: 74 % waiting in ntdll, ours 1.5 %: the game draws from another thread
static CpOurs* g_cpOursT[2];
static CpFor* g_cpForT[2];
static CpOurs* g_cpOurs;
static CpFor* g_cpFor;
static char g_cpModName[kCpMods][64];
static void* g_cpModBase[kCpMods];
static DWORD g_cpModSize[kCpMods];
static int g_cpModN;

static void CpAddOurs(DWORD off)
{
    unsigned h = (off >> 2) * 2654435761u;
    for (int k = 0; k < 64; ++k) {
        CpOurs& e = g_cpOurs[(h + k) & (kCpOurs - 1)];
        if (e.n && e.off == off) { ++e.n; return; }
        if (!e.n) { e.off = off; e.n = 1; return; }
    }
}
static void CpAddFor(DWORD mod, DWORD off)
{
    unsigned h = (off >> 2) * 2654435761u ^ mod * 40503u;
    for (int k = 0; k < 64; ++k) {
        CpFor& e = g_cpFor[(h + k) & (kCpFor - 1)];
        if (e.n && e.off == off && e.mod == mod) { ++e.n; return; }
        if (!e.n) { e.mod = mod; e.off = off; e.n = 1; return; }
    }
}
static int CpModOf(DWORD a)
{
    for (int i = 0; i < g_cpModN; ++i) if (a - (DWORD)(size_t)g_cpModBase[i] < g_cpModSize[i]) return i;
    HMODULE m = 0;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(size_t)a, &m) || !m)
        return kCpMods - 1;   // (no module: JIT / heap: "?")
    if (g_cpModN >= kCpMods - 1) return kCpMods - 1;
    int i = g_cpModN++;
    char path[MAX_PATH] = "?";
    GetModuleFileNameA(m, path, MAX_PATH);
    const char* b = strrchr(path, 92);
    strncpy(g_cpModName[i], b ? b + 1 : path, 63);
    const IMAGE_DOS_HEADER* dh = (const IMAGE_DOS_HEADER*)m;
    const IMAGE_NT_HEADERS* nh = (const IMAGE_NT_HEADERS*)((const char*)m + dh->e_lfanew);
    g_cpModBase[i] = m; g_cpModSize[i] = nh->OptionalHeader.SizeOfImage;
    return i;
}

static DWORD WINAPI CpThread(void*)
{
    HMODULE self = 0;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&CpThread, &self);
    const IMAGE_NT_HEADERS* nh = (const IMAGE_NT_HEADERS*)((const char*)self + ((const IMAGE_DOS_HEADER*)self)->e_lfanew);
    DWORD base = (DWORD)(size_t)self, size = nh->OptionalHeader.SizeOfImage;
    DWORD tids[2] = { g_drawTid ? g_drawTid : g_renderTid, g_renderTid };
    int nT = tids[0] == tids[1] ? 1 : 2;
    HANDLE ths[2] = {};
    for (int t = 0; t < nT; ++t) ths[t] = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tids[t]);
    typedef UINT(WINAPI* TbpFn)(UINT);
    HMODULE wm = LoadLibraryA("winmm.dll");
    TbpFn tBegin = wm ? (TbpFn)GetProcAddress(wm, "timeBeginPeriod") : 0, tEnd = wm ? (TbpFn)GetProcAddress(wm, "timeEndPeriod") : 0;
    if (tBegin) tBegin(1);
    for (int t = 0; t < 2; ++t) { g_cpOursT[t] = (CpOurs*)calloc(kCpOurs, sizeof(CpOurs)); g_cpForT[t] = (CpFor*)calloc(kCpFor, sizeof(CpFor)); }
    g_cpModN = 0;
    unsigned totalT[2] = {}, oursT[2] = {}, failsT[2] = {}, viaT[2] = {};
    unsigned f0 = g_frame;
    DWORD t0 = GetTickCount();
    if (ths[0] && g_cpOursT[0] && g_cpForT[0] && g_cpOursT[1] && g_cpForT[1]) {
        while (GetTickCount() - t0 < 10000) {
            Sleep(1);
          for (int t = 0; t < nT; ++t) {
            HANDLE th = ths[t];
            if (!th) continue;
            g_cpOurs = g_cpOursT[t]; g_cpFor = g_cpForT[t];
            unsigned& total = totalT[t]; unsigned& ours = oursT[t]; unsigned& fails = failsT[t]; unsigned& oursVia = viaT[t];
            if (SuspendThread(th) == (DWORD)-1) { ++fails; continue; }
            CONTEXT c = {};
            c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
            BOOL ok = GetThreadContext(th, &c);
            DWORD eip = c.Eip, caller = 0;
            if (ok && eip - base >= size) {   // not ours: our caller on its stack
                __try {
                    const DWORD* sp = (const DWORD*)(size_t)c.Esp;
                    for (int k = 0; k < 512; ++k) { DWORD v = sp[k]; if (v - base < size && v - base > 0x1000) { caller = v - base; break; } }
                } __except (EXCEPTION_EXECUTE_HANDLER) {}
            }
            ResumeThread(th);
            if (!ok) { ++fails; continue; }
            ++total;
            if (eip - base < size) { ++ours; CpAddOurs(eip - base); }
            else { CpAddFor((DWORD)CpModOf(eip), caller); if (caller) ++oursVia; }
          }
        }
    }
    if (tEnd) tEnd(1);
    unsigned frames = g_frame - f0;
    char path[MAX_PATH] = "";
    for (int t = 0; t < nT; ++t) {
        g_cpOurs = g_cpOursT[t]; g_cpFor = g_cpForT[t];
        unsigned total = totalT[t], ours = oursT[t], fails = failsT[t], oursVia = viaT[t];
        _snprintf(path, MAX_PATH - 1, t == 0 ? "%sNewLook_cpuprof.txt" : "%sNewLook_cpuprof_present.txt", g_dir); path[MAX_PATH - 1] = 0;
        FILE* f = fopen(path, "w");
        if (f) {
            fprintf(f, "NewLook %s cpu profile, thread %lu (%s): %u samples in 10 s (%u failed), %u frames (%.1f FPS); ours %u (%.1f%%), others %u, of them called from ours %u\n",
                    NL_VERSION, tids[t], t == 0 ? (nT == 1 ? "draws + Present" : "draws") : "Present", total, fails, frames, frames / 10.0, ours, total ? ours * 100.0 / total : 0.0, total - ours, oursVia);
            unsigned per[kCpMods] = {};
            for (int k = 0; k < kCpFor; ++k) if (g_cpFor[k].n) per[g_cpFor[k].mod] += g_cpFor[k].n;
            for (int i = 0; i < kCpMods; ++i) if (per[i]) fprintf(f, "module %s %u\n", i == kCpMods - 1 ? "?" : g_cpModName[i], per[i]);
            for (int k = 0; k < kCpOurs; ++k) if (g_cpOurs[k].n) fprintf(f, "ours %08lx %lu\n", (unsigned long)g_cpOurs[k].off, (unsigned long)g_cpOurs[k].n);
            for (int k = 0; k < kCpFor; ++k) if (g_cpFor[k].n) fprintf(f, "via %s %08lx %lu\n", g_cpFor[k].mod == kCpMods - 1 ? "?" : g_cpModName[g_cpFor[k].mod], (unsigned long)g_cpFor[k].off, (unsigned long)g_cpFor[k].n);
            fclose(f);
        }
        Log("cpu profile: thread %lu (%s): %u samples, %u frames, ours %.1f%% (+ %.1f%% in others called from ours) -> %s", tids[t],
            t == 0 ? (nT == 1 ? "draws + Present" : "draws") : "Present", total, frames, total ? ours * 100.0 / total : 0.0, total ? oursVia * 100.0 / total : 0.0, path);
    }
    for (int t = 0; t < 2; ++t) { if (ths[t]) CloseHandle(ths[t]); free(g_cpOursT[t]); free(g_cpForT[t]); g_cpOursT[t] = 0; g_cpForT[t] = 0; }
    g_cpOurs = 0; g_cpFor = 0;
    g_p[716].v = 0; g_textDirty = true;
    InterlockedExchange(&g_cpRun, 0);
    return 0;
}
// once a frame (Present)
static void CpuProfTick()
{
    if (g_p[716].v < 0.5f || !g_renderTid || g_cpRun) return;
    if (InterlockedCompareExchange(&g_cpRun, 1, 0) != 0) return;
    Log("cpu profile: sampling the render thread for 10 s");
    HANDLE h = CreateThread(0, 0, CpThread, 0, 0, 0);
    if (h) CloseHandle(h); else InterlockedExchange(&g_cpRun, 0);
}
