// 2.2.0-dev.454 (EngineTokens 717): the engine's own command buffer, logged (ENGINE_RECON.md 1.4, the first step of
// "going into the engine" instead of hooking Direct3D on every draw).
// NFS13 records its draws as tokens (u32 number + its arguments) on the update thread; the render thread plays them
// back: interpreter 0xd9abc0 reads a token and calls [0x10e6c50 + 4 * token] (70 handlers, in .data) with ecx = the
// player (this: [0] the buffer (+0 start, +8 read pointer), [4] the D3D11 context); a handler reads its own arguments
// by moving the read pointer. Here: every handler entry swapped for TkWrap for 10 s (one generic wrapper: the token is
// the dword before the read pointer; its argument length is how far the handler moved it), then put back.
// NewLook_engtok.txt: per token a frame's count, argument bytes, time in it; one whole playback pass, token by token,
// with its first arguments (PSSetShader: the shader's samplers as NewLook knows them). Nothing changed in the game.
// 2.2.0-dev.456: then 10 s more with the mod off (as Y): the difference is our part under each token.
static volatile LONG g_tkRun;
static volatile LONG g_gpxRun;   // 2.2.0-dev.460 (gpupass.inc: its run; one at a time)
static const DWORD kTkTable = 0x10e6c50, kTkLoad = 0xd9abe7;   // the table; the interpreter's "mov eax, [edx*4 + table]"
static const int kTkN = 70;
typedef void(__fastcall* TkFn)(void* self, void* edx);   // the handlers are __thiscall, no stack arguments: ecx = self
static TkFn g_tkOrig[kTkN];
struct TkStat { unsigned n; unsigned long long bytes, ticks; int lmin, lmax; };
static TkStat g_tkStat[kTkN];
static unsigned g_tkPasses, g_tkOdd;   // playback passes started; tokens out of range (should stay 0)
struct TkRec { unsigned short tok; short len; unsigned ticks; DWORD a[8]; };
static const int kTkRecMax = 120000;
static TkRec* g_tkRec;
static volatile LONG g_tkRecState;   // 0 off, 1 armed (from the next pass's start), 2 recording, 3 done
static int g_tkRecN;
static unsigned g_tkRecPass;

static void __fastcall TkWrap(void* self, void*)
{
    DWORD* buf = *(DWORD**)self;
    const DWORD* p = (const DWORD*)(size_t)buf[2];
    DWORD tok = p[-1];
    if (tok >= (DWORD)kTkN) { ++g_tkOdd; return; }   // (cannot be: the interpreter indexed the table with it)
    bool first = (DWORD)(size_t)(p - 1) == buf[0];   // the interpreter set the read pointer to the buffer's start
    if (first) {
        ++g_tkPasses;
        if (g_tkRecState == 1) { g_tkRecState = 2; g_tkRecN = 0; }
        else if (g_tkRecState == 2) g_tkRecState = 3;
    }
    unsigned long long t0 = __rdtsc();
    g_tkOrig[tok](self, 0);
    unsigned long long dt = __rdtsc() - t0;
    const DWORD* q = (const DWORD*)(size_t)buf[2];
    int len = (int)((const char*)q - (const char*)p);
    TkStat& s = g_tkStat[tok];
    if (!s.n) { s.lmin = len; s.lmax = len; }
    else { if (len < s.lmin) s.lmin = len; if (len > s.lmax) s.lmax = len; }
    ++s.n; s.bytes += (unsigned long long)(len > 0 ? len : 0); s.ticks += dt;
    if (g_tkRecState == 2 && g_tkRec && g_tkRecN < kTkRecMax) {
        TkRec& r = g_tkRec[g_tkRecN++];
        r.tok = (unsigned short)tok; r.len = (short)(len < -32768 ? -32768 : len > 32767 ? 32767 : len); r.ticks = (unsigned)dt;
        int nd = len > 0 ? len / 4 : 0; if (nd > 8) nd = 8;
        for (int k = 0; k < 8; ++k) r.a[k] = k < nd ? p[k] : 0;
    }
}

static const char* const kTkName[kTkN] = {
    "end", "VSSetConstantBuffers", "PSSetShaderResources", "PSSetShader", "PSSetSamplers", "VSSetShader", "DrawIndexed", "Draw",
    "own 8", "CB write (Map+copy)", "PSSetConstantBuffers", "IASetInputLayout", "IASetVertexBuffers", "IASetIndexBuffer",
    "DrawIndexedInstanced", "DrawInstanced", "GS 16", "GS 17", "IASetPrimitiveTopology", "VSSetShaderResources", "VSSetSamplers",
    "Begin", "End", "GetData", "SetPredication", "GS 25", "GS 26", "OMSetRenderTargets", "OMSetRTAndUAV", "OMSetBlendState",
    "OMSetDepthStencilState", "SOSetTargets", "DrawAuto", "DrawIndexedInstancedIndirect", "DrawInstancedIndirect", "Dispatch",
    "DispatchIndirect", "RSSetState", "RSSetViewports", "RSSetScissorRects", "CopySubresourceRegion", "CopyResource",
    "UpdateSubresource", "CopyStructureCount", "ClearRenderTargetView", "ClearUAVUint", "ClearUAVFloat", "ClearDepthStencilView",
    "GenerateMips", "SetResourceMinLOD", "ResolveSubresource", "ExecuteCommandList", "HS 52", "HS 53", "HS 54", "HS 55", "DS 56",
    "DS 57", "DS 58", "DS 59", "CS 60", "CS 61", "CS 62", "CS 63", "CS 64", "ClearState", "Flush", "PSSetShaderResources 2",
    "own 68", "own 69" };

// 2.2.0-dev.456: one window's numbers
struct TkWin { TkStat st[kTkN]; double secs, tpms; unsigned frames, passes; unsigned long long all, allT; };
static void TkMeasure(TkWin& W, bool rec)
{
    memset(g_tkStat, 0, sizeof(g_tkStat)); g_tkPasses = 0;
    LARGE_INTEGER qf, q0, q1; QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&q0);
    unsigned long long r0 = __rdtsc();
    unsigned f0 = g_frame;
    if (rec) { Sleep(4000); if (g_tkRec) g_tkRecState = 1; Sleep(6000); }
    else Sleep(10000);
    QueryPerformanceCounter(&q1);
    W.secs = (double)(q1.QuadPart - q0.QuadPart) / (double)qf.QuadPart;
    W.tpms = (double)(__rdtsc() - r0) / (W.secs * 1000.0);   // rdtsc ticks a millisecond
    W.frames = g_frame - f0; if (!W.frames) W.frames = 1;
    memcpy(W.st, g_tkStat, sizeof(g_tkStat)); W.passes = g_tkPasses;
    W.all = 0; W.allT = 0;
    for (int k = 0; k < kTkN; ++k) { W.all += W.st[k].n; W.allT += W.st[k].ticks; }
}

// the interpreter's table load as expected (or through MW2012FpsUnlock's range check, the same table)
static bool TkCheck(char* base, bool* guardOut)
{
    const unsigned char* ld = (const unsigned char*)(base + (kTkLoad - 0x400000));
    static const unsigned char want[7] = { 0x8b, 0x04, 0x95, 0x50, 0x6c, 0x0e, 0x01 };
    bool ok = memcmp(ld, want, 7) == 0;
    // 2.2.0-dev.455: MW2012FpsUnlock ("command replay guards") puts a jmp at 0xd9abe3 (test / je / the load) to its stub:
    // test edx / je / cmp edx, 0x45 / ja / mov eax, [edx*4 + 0x10e6c50] / jmp back: the same table, a range check before
    const unsigned char* jp = ld - 4;
    bool guard = false;
    if (!ok && jp[0] == 0xe9) {
        const unsigned char* st = jp + 5 + *(const int*)(jp + 1);
        __try { for (int k = 0; k < 32 && !ok; ++k) if (memcmp(st + k, want + 3, 4) == 0 && st[k - 3] == 0x8b) ok = guard = true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    }
    *guardOut = guard;
    return ok;
}

// 2.2.0-dev.458: the first step into the engine, kept on: three handlers wrapped for good (VSSetConstantBuffers 1,
// DrawIndexed 6, DrawIndexedInstanced 14). The engine binds the VS constant buffers ~700 times a frame and draws ~13k:
// the bindings are kept here as it makes them, and inside its draw handler TkVsCb answers which buffer is bound at a
// slot without asking Direct3D (VSGetConstantBuffers + Release on every draw: WeBefore, WeInstKey). Checked against
// Direct3D: every draw of the first 3000, then every 64th; one mismatch and it is not used again (logged).
static TkFn g_tkReal[kTkN];
static bool g_tkPerm;
static ID3D11DeviceContext* g_tkDrawCtx;   // set while the engine's draw handler runs (its playback thread)
static ID3D11Buffer* g_tkVsCb[14];
static unsigned g_tkVsKnown;   // slots bound by the engine since the wrappers went in
static bool g_tkVsBad;
static unsigned g_tkVsChecks, g_tkVsAsked, g_tkVsUsed, g_tkVsMis;
// 2.2.0-dev.459: dev.458 in game: slot 1 not as the engine's commands said after ~28 s (someone else binds VS buffers on
// the immediate context: our own passes, another mod). Now every VSSetConstantBuffers on it is mirrored (an inline hook,
// ~1k calls a frame), the engine's and everyone's: the binding is what Direct3D has. A mismatch (ClearState, a state
// swap) forgets the slots till they are bound again; 50 of them: not used again
typedef void(STDMETHODCALLTYPE* VSSetCBFn)(ID3D11DeviceContext*, UINT, UINT, ID3D11Buffer* const*);
static VSSetCBFn oVSSetCB;
static void STDMETHODCALLTYPE HkVSSetCB(ID3D11DeviceContext* ctx, UINT start, UINT n, ID3D11Buffer* const* b)
{
    if (ctx == g_immCtx) for (UINT k = 0; k < n && start + k < 14; ++k) { g_tkVsCb[start + k] = b ? b[k] : 0; g_tkVsKnown |= 1u << (start + k); }
    oVSSetCB(ctx, start, n, b);
}
static void __fastcall TkPermVsCb(void* self, void*)
{
    DWORD* buf = *(DWORD**)self;
    const DWORD* p = (const DWORD*)(size_t)buf[2];
    unsigned start = p[0], n = p[1];
    const DWORD* arr = (const DWORD*)(((size_t)(p + 2) + 15) & ~(size_t)15);   // (the handler's own alignment)
    g_tkReal[1](self, 0);
    for (unsigned k = 0; k < n && start + k < 14; ++k) { g_tkVsCb[start + k] = (ID3D11Buffer*)(size_t)arr[k]; g_tkVsKnown |= 1u << (start + k); }
}
static void GpCountDraw();   // 2.2.0-dev.460 (gpupass.inc)
static void __fastcall TkPermDraw(void* self, void*)
{
    GpCountDraw();
    g_tkDrawCtx = *(ID3D11DeviceContext**)((char*)self + 4);
    g_tkReal[6](self, 0);
    g_tkDrawCtx = 0;
}
static void __fastcall TkPermDrawInst(void* self, void*)
{
    GpCountDraw();
    g_tkDrawCtx = *(ID3D11DeviceContext**)((char*)self + 4);
    g_tkReal[14](self, 0);
    g_tkDrawCtx = 0;
}
static bool TkVsCb(ID3D11DeviceContext* ctx, int slot, ID3D11Buffer** out)
{
    if (!g_tkPerm || !oVSSetCB || g_tkVsBad || ctx != g_tkDrawCtx || slot < 0 || slot > 13 || !((g_tkVsKnown >> slot) & 1)) return false;
    ++g_tkVsAsked;
    ID3D11Buffer* mine = g_tkVsCb[slot];
    if (g_tkVsChecks < 3000 || (g_tkVsAsked & 63) == 0) {
        ++g_tkVsChecks;
        ID3D11Buffer* real = 0;
        ctx->VSGetConstantBuffers(slot, 1, &real);
        if (real) real->Release();
        if (real != mine) {
            g_tkVsKnown = 0;   // (dev.459: forgotten till bound again)
            if (++g_tkVsMis <= 3 || g_tkVsMis == 50)
                Log("engine: the VS constant buffer at slot %d is %p, the mirror said %p (after %u checks, mismatch %u)%s", slot, real, mine, g_tkVsChecks, g_tkVsMis,
                    g_tkVsMis >= 50 ? ": Direct3D asked again from now on" : ": the slots forgotten till bound again");
            if (g_tkVsMis >= 50) g_tkVsBad = true;
            return false;
        }
    }
    ++g_tkVsUsed;
    *out = mine;
    return true;
}
static void TkPermInstall()
{
    static bool tried;
    if (tried) return;
    tried = true;
    char* base = (char*)GetModuleHandleA(0);
    DWORD* table = (DWORD*)(base + (kTkTable - 0x400000));
    bool guard = false;
    if (!TkCheck(base, &guard)) { Log("engine: the command interpreter is not as expected: our engine wrappers not put in (Direct3D asked as before)"); return; }
    for (int k = 0; k < kTkN; ++k) g_tkReal[k] = (TkFn)(size_t)table[k];
    // (dev.459: 1 not wrapped: the binding is mirrored by HkVSSetCB, everyone's)
    InterlockedExchange((volatile LONG*)&table[6], (LONG)(size_t)&TkPermDraw);
    InterlockedExchange((volatile LONG*)&table[14], (LONG)(size_t)&TkPermDrawInst);
    g_tkPerm = true;
    Log("engine: VS constant buffer binding and draw handlers wrapped (the world editor reads the binding from the engine%s)",
        guard ? "; through MW2012FpsUnlock's range check" : "");
}
static void TkPermLogTick()
{
    static DWORD next;
    DWORD now = GetTickCount();
    if (!g_tkPerm || (LONG)(now - next) < 0) return;
    if (next) Log("engine: the last 30 s: %u bindings known without asking Direct3D, %u checked in all, %u mismatches%s", g_tkVsUsed, g_tkVsChecks, g_tkVsMis, g_tkVsBad ? ", not used (too many)" : "");
    next = now + 30000; g_tkVsUsed = 0;
}

static DWORD WINAPI TkThread(void*)
{
    char* base = (char*)GetModuleHandleA(0);
    DWORD* table = (DWORD*)(base + (kTkTable - 0x400000));
    bool guard = false;
    bool ok = TkCheck(base, &guard);
    const unsigned char* ld = (const unsigned char*)(base + (kTkLoad - 0x400000));
    DWORD exeSize = ((const IMAGE_NT_HEADERS*)(base + ((const IMAGE_DOS_HEADER*)base)->e_lfanew))->OptionalHeader.SizeOfImage;
    int foreign = 0;
    for (int k = 0; ok && k < kTkN; ++k) if (table[k] - (DWORD)(size_t)base >= exeSize) ++foreign;
    if (!ok) Log("engine tokens: the interpreter is not as expected (%02x %02x %02x ..): not touched", ld[0], ld[1], ld[2]);
    if (ok) {
        memset(g_tkStat, 0, sizeof(g_tkStat)); g_tkPasses = 0; g_tkOdd = 0; g_tkRecN = 0; g_tkRecState = 0;
        g_tkRec = (TkRec*)calloc(kTkRecMax, sizeof(TkRec));
        for (int k = 0; k < kTkN; ++k) g_tkOrig[k] = (TkFn)(size_t)table[k];
        for (int k = 1; k < kTkN; ++k) InterlockedExchange((volatile LONG*)&table[k], (LONG)(size_t)&TkWrap);   // (0: the end, never called)
        Log("engine tokens: %d handlers wrapped (%d of them pointed outside NFS13.exe already%s), 10 s + 10 s with the mod off", kTkN - 1, foreign,
            guard ? "; the interpreter goes through another mod's range check (MW2012FpsUnlock), the same table" : "");
        // 2.2.0-dev.456: two windows of 10 s: A as the mod is, B with the mod off as Y does (g_userOn; FxRefresh makes
        // g_enabled of it next frame; our draw hooks then return early), then put back: what of the handlers' time is ours
        TkWin W[2] = {};
        bool wasOn = g_userOn;
        TkMeasure(W[0], true);
        int nw = 1;
        if (wasOn && !g_bsOn && g_benchPhase < 0) {
            g_userOn = false; Log("engine tokens: the mod off (as Y) for the second 10 s");
            Sleep(1000);   // (a frame or two to settle; not counted)
            TkMeasure(W[1], false);
            g_userOn = true; Log("engine tokens: the mod back on");
            nw = 2;
        }
        for (int k = 1; k < kTkN; ++k) InterlockedExchange((volatile LONG*)&table[k], (LONG)(size_t)g_tkOrig[k]);
        Sleep(200);   // (a wrapper still running finishes)
        char path[MAX_PATH] = "";
        _snprintf(path, MAX_PATH - 1, "%sNewLook_engtok.txt", g_dir); path[MAX_PATH - 1] = 0;
        FILE* f = fopen(path, "w");
        if (f) {
            fprintf(f, "NewLook %s engine tokens, out of range %u, wrapped before us %d%s\n", NL_VERSION, g_tkOdd, foreign,
                    guard ? ", through MW2012FpsUnlock's range check" : "");
            static const char* const wn[2] = { "A: the mod as it is", "B: the mod off (as Y)" };
            for (int w = 0; w < nw; ++w) {
                const TkWin& X = W[w];
                fprintf(f, "\n%s: %.1f s, %u frames (%.1f FPS), %u playback passes (%.2f a frame), %.0f tokens a frame, "
                           "in the handlers %.2f ms a frame (incl. Direct3D + our draw hooks under them)\n",
                        wn[w], X.secs, X.frames, X.frames / X.secs, X.passes, X.passes / (double)X.frames, X.all / (double)X.frames, X.allT / X.tpms / X.frames);
                fprintf(f, " tok  name                          a frame   arg bytes avg  min  max   ms a frame  us each\n");
                for (int k = 0; k < kTkN; ++k) {
                    const TkStat& s = X.st[k];
                    if (!s.n) continue;
                    fprintf(f, " %3d  %-28s %8.1f   %13.1f %4d %4d   %10.3f  %7.2f\n", k, kTkName[k], s.n / (double)X.frames,
                            s.bytes / (double)s.n, s.lmin, s.lmax, s.ticks / X.tpms / X.frames, s.ticks / X.tpms * 1000.0 / s.n);
                }
            }
            if (nw == 2) {
                fprintf(f, "\nA - B, ms a frame (the mod's part under each token; + = the mod's)\n");
                for (int k = 0; k < kTkN; ++k) {
                    const TkStat &a = W[0].st[k], &b = W[1].st[k];
                    if (!a.n && !b.n) continue;
                    double ma = a.ticks / W[0].tpms / W[0].frames, mb = b.ticks / W[1].tpms / W[1].frames;
                    double ua = a.n ? a.ticks / W[0].tpms * 1000.0 / a.n : 0, ub = b.n ? b.ticks / W[1].tpms * 1000.0 / b.n : 0;
                    fprintf(f, " %3d  %-28s %+8.3f   (us each %.2f vs %.2f)\n", k, kTkName[k], ma - mb, ua, ub);
                }
            }
            double tpms = W[0].tpms;
            fprintf(f, "\none playback pass (A), %d tokens%s (tok name len us | first argument dwords)\n", g_tkRecN,
                    g_tkRecState == 3 ? "" : g_tkRecN >= kTkRecMax ? " (cut: the record full)" : " (not a whole pass)");
            for (int i = 0; i < g_tkRecN; ++i) {
                const TkRec& r = g_tkRec[i];
                fprintf(f, "%6d %2u %-22.22s %5d %7.2f |", i, r.tok, kTkName[r.tok], r.len, r.ticks / tpms * 1000.0);
                int nd = r.len > 0 ? r.len / 4 : 0; if (nd > 8) nd = 8;
                for (int k = 0; k < nd; ++k) fprintf(f, " %08lx", (unsigned long)r.a[k]);
                if (r.tok == 3 && r.a[0]) fprintf(f, "   ps %s", PsNameOf((ID3D11PixelShader*)(size_t)r.a[0]));
                fprintf(f, "\n");
            }
            fclose(f);
        }
        for (int w = 0; w < nw; ++w)
            Log("engine tokens %c: %u frames (%.1f FPS), %.0f tokens a frame, %.2f ms a frame in the handlers", 'A' + w, W[w].frames,
                W[w].frames / W[w].secs, W[w].all / (double)W[w].frames, W[w].allT / W[w].tpms / W[w].frames);
        Log("engine tokens: one pass %d tokens -> %s", g_tkRecN, path);
        free(g_tkRec); g_tkRec = 0; g_tkRecState = 0;
    }
    g_p[717].v = 0; g_textDirty = true;
    InterlockedExchange(&g_tkRun, 0);
    return 0;
}
// once a frame (Present)
static void EngTokTick()
{
    if (g_frame > 300) TkPermInstall();   // 2.2.0-dev.458
    TkPermLogTick();

    if (g_p[717].v < 0.5f || g_tkRun || g_gpxRun) return;
    if (InterlockedCompareExchange(&g_tkRun, 1, 0) != 0) return;
    HANDLE h = CreateThread(0, 0, TkThread, 0, 0, 0);
    if (h) CloseHandle(h); else InterlockedExchange(&g_tkRun, 0);
}
