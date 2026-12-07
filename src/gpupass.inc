// 2.2.0-dev.460 (GamePassesGpu 718): the game's own passes' GPU time, from the engine's command buffer (ENGINE_RECON.md
// 4.4). The engine sets its render targets with token 27 (~150 a frame); its handler wrapped for the run puts a GPU
// timestamp before each change: a segment = the GPU time from one target change to the next (the game's draws there and
// whatever of ours runs between them), named by its targets (size, format). A frame starts where the engine's playback
// starts over (its buffer or read pointer goes back). 10 s with the mod as it is, 10 s with it off (as Y): B is the game
// alone, A - B what ours adds where. NewLook_gamepasses.txt. Draws per segment: the engine's DrawIndexed(Instanced).
// (g_gpxRun: in engtok.inc)
static volatile int g_gpxState;   // 0 off; 1 window A, 2 window B (the wrapper resets itself on a change)
static int g_gpxCurWin;
static const int kGpSeg = 224, kGpRing = 6, kGpAgg = 1024, kGpSigs = 256;
struct GpFrame { ID3D11Query* dj; ID3D11Query* ts[kGpSeg + 1]; short sig[kGpSeg]; unsigned short draws[kGpSeg]; int n; bool used; };
static GpFrame g_gpxF[kGpRing];
static int g_gpxCur = -1;
static bool g_gpxMade;
struct GpSigE { void* rtv; void* dsv; char s[72]; };
static GpSigE g_gpxSig[kGpSigs];
static int g_gpxSigN;
struct GpAgg { short sig, ord; double ms, draws, pos; unsigned n; };
static GpAgg g_gpxAgg[2][kGpAgg];
static int g_gpxAggN[2];
static unsigned g_gpxFrames[2], g_gpxDrop[2];
static double g_gpxTotal[2];
static TkFn g_gpxReal27;
static DWORD* g_gpxBufLast;
static DWORD g_gpxPtrLast;

static void GpCountDraw()
{
    if (!g_gpxState || g_gpxCur < 0) return;
    GpFrame& F = g_gpxF[g_gpxCur];
    if (F.n > 0 && F.draws[F.n - 1] < 65535) ++F.draws[F.n - 1];
}
static int GpSigOf(ID3D11DeviceContext* ctx)
{
    ID3D11RenderTargetView* rtv[4] = {}; ID3D11DepthStencilView* dsv = 0;
    ctx->OMGetRenderTargets(4, rtv, &dsv);
    int i = 0;
    for (; i < g_gpxSigN; ++i) if (g_gpxSig[i].rtv == rtv[0] && g_gpxSig[i].dsv == dsv) break;
    if (i == g_gpxSigN && g_gpxSigN < kGpSigs) {
        GpSigE& e = g_gpxSig[g_gpxSigN++];
        e.rtv = rtv[0]; e.dsv = dsv;
        int nrt = 0; for (int k = 0; k < 4; ++k) if (rtv[k]) ++nrt;
        int n = 0; e.s[0] = 0;
        if (rtv[0]) {
            ID3D11Resource* r = 0; rtv[0]->GetResource(&r);
            ID3D11Texture2D* t = 0;
            if (r && SUCCEEDED(r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t)) && t) { D3D11_TEXTURE2D_DESC d; t->GetDesc(&d); n += _snprintf(e.s + n, 71 - n, "RT %ux%u f%d x%d", d.Width, d.Height, (int)d.Format, nrt); t->Release(); }
            else n += _snprintf(e.s + n, 71 - n, "RT ? x%d", nrt);
            if (r) r->Release();
        } else n += _snprintf(e.s + n, 71 - n, "no RT");
        if (dsv && n < 60) {
            ID3D11Resource* r = 0; dsv->GetResource(&r);
            ID3D11Texture2D* t = 0;
            if (r && SUCCEEDED(r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t)) && t) { D3D11_TEXTURE2D_DESC d; t->GetDesc(&d); _snprintf(e.s + n, 71 - n, " | DS %ux%u", d.Width, d.Height); t->Release(); }
            if (r) r->Release();
        }
        e.s[71] = 0;
    }
    for (int k = 0; k < 4; ++k) if (rtv[k]) rtv[k]->Release();
    if (dsv) dsv->Release();
    return i < kGpSigs ? i : kGpSigs - 1;
}
static void GpCollect(ID3D11DeviceContext* ctx, GpFrame& F, int w)
{
    F.used = false;
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj;
    if (ctx->GetData(F.dj, &dj, sizeof(dj), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK || dj.Disjoint || !dj.Frequency) { ++g_gpxDrop[w]; return; }
    static UINT64 t[kGpSeg + 1];
    for (int i = 0; i <= F.n; ++i) if (ctx->GetData(F.ts[i], &t[i], sizeof(UINT64), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) { ++g_gpxDrop[w]; return; }
    ++g_gpxFrames[w];
    g_gpxTotal[w] += (double)(t[F.n] - t[0]) * 1000.0 / (double)dj.Frequency;
    short seen[kGpSigs] = {};
    for (int i = 0; i < F.n; ++i) {
        int sg = F.sig[i]; int ord = seen[sg] < 63 ? seen[sg]++ : 63;
        double ms = (double)(t[i + 1] - t[i]) * 1000.0 / (double)dj.Frequency;
        int a = 0;
        for (; a < g_gpxAggN[w]; ++a) if (g_gpxAgg[w][a].sig == sg && g_gpxAgg[w][a].ord == ord) break;
        if (a == g_gpxAggN[w]) { if (g_gpxAggN[w] >= kGpAgg) continue; GpAgg& G = g_gpxAgg[w][g_gpxAggN[w]++]; memset(&G, 0, sizeof(G)); G.sig = (short)sg; G.ord = (short)ord; }
        GpAgg& G = g_gpxAgg[w][a];
        G.ms += ms; G.draws += F.draws[i]; G.pos += i; ++G.n;
    }
}
static void GpFrameStart(ID3D11DeviceContext* ctx)
{
    int w = g_gpxCurWin - 1;
    if (g_gpxCur >= 0) {   // the open frame closed: its last mark, the disjoint query ended
        GpFrame& F = g_gpxF[g_gpxCur];
        ctx->End(F.ts[F.n]);
        ctx->End(F.dj);
        F.used = true;
    }
    g_gpxCur = (g_gpxCur + 1) % kGpRing;
    GpFrame& N = g_gpxF[g_gpxCur];
    if (N.used) GpCollect(ctx, N, w);   // (kGpRing - 1 frames old)
    N.n = 0; N.used = false;
    ctx->Begin(N.dj);
}
static void __fastcall GpRt(void* self, void*)
{
    ID3D11DeviceContext* ctx = *(ID3D11DeviceContext**)((char*)self + 4);
    DWORD* buf = *(DWORD**)self;
    DWORD rp = buf[2];
    int st = g_gpxState;
    bool on = st && g_gpxMade && ctx == g_immCtx;
    if (on && st != g_gpxCurWin) {
        if (g_gpxCur >= 0) { GpFrame& O = g_gpxF[g_gpxCur]; ctx->End(O.ts[O.n]); ctx->End(O.dj); }   // (the open frame's queries closed)
        g_gpxCurWin = st; g_gpxCur = -1; for (int k = 0; k < kGpRing; ++k) g_gpxF[k].used = false;
    }
    if (on) {
        if (g_gpxCur < 0 || buf != g_gpxBufLast || rp < g_gpxPtrLast) GpFrameStart(ctx);
        GpFrame& F = g_gpxF[g_gpxCur];
        if (F.n < kGpSeg) { ctx->End(F.ts[F.n]); F.draws[F.n] = 0; F.sig[F.n] = 0; ++F.n; }
    }
    g_gpxBufLast = buf; g_gpxPtrLast = rp;
    g_gpxReal27(self, 0);
    if (on) { GpFrame& F = g_gpxF[g_gpxCur]; if (F.n > 0) F.sig[F.n - 1] = (short)GpSigOf(ctx); }
}

static void GpWrite(int nw)
{
    char path[MAX_PATH] = "";
    _snprintf(path, MAX_PATH - 1, "%sNewLook_gamepasses.txt", g_dir); path[MAX_PATH - 1] = 0;
    FILE* f = fopen(path, "w");
    if (!f) return;
    static const char* const wn[2] = { "A: the mod as it is", "B: the mod off (as Y): the game alone" };
    fprintf(f, "NewLook %s: the game's passes' GPU time (segments between the engine's render target changes)\n", NL_VERSION);
    for (int w = 0; w < nw; ++w) {
        unsigned fr = g_gpxFrames[w] ? g_gpxFrames[w] : 1;
        fprintf(f, "\n%s: %u frames timed (%u dropped), GPU from the first target change to the next frame's: %.2f ms a frame\n",
                wn[w], g_gpxFrames[w], g_gpxDrop[w], g_gpxTotal[w] / fr);
        int ord[kGpAgg];
        int n = g_gpxAggN[w];
        for (int i = 0; i < n; ++i) ord[i] = i;
        std::sort(ord, ord + n, [w](int a, int b) { return g_gpxAgg[w][a].pos / g_gpxAgg[w][a].n < g_gpxAgg[w][b].pos / g_gpxAgg[w][b].n; });
        fprintf(f, "  pos   seen%%   ms a frame   ms each   draws   targets (#: the n-th time this frame)\n");
        for (int q = 0; q < n; ++q) {
            const GpAgg& G = g_gpxAgg[w][ord[q]];
            double msF = G.ms / fr;
            if (msF < 0.005 && G.draws / G.n < 1) continue;
            fprintf(f, " %5.1f  %5.1f   %9.3f   %7.3f  %6.0f   %s #%d\n", G.pos / G.n, 100.0 * G.n / fr, msF, G.ms / G.n, G.draws / G.n,
                    G.sig < g_gpxSigN ? g_gpxSig[G.sig].s : "?", G.ord);
        }
        // by targets (all their segments together)
        fprintf(f, "  by targets:\n");
        double bySig[kGpSigs] = {}, drSig[kGpSigs] = {};
        for (int i = 0; i < n; ++i) { bySig[g_gpxAgg[w][i].sig] += g_gpxAgg[w][i].ms; drSig[g_gpxAgg[w][i].sig] += g_gpxAgg[w][i].draws; }
        int so[kGpSigs]; for (int i = 0; i < kGpSigs; ++i) so[i] = i;
        std::sort(so, so + kGpSigs, [&](int a, int b) { return bySig[a] > bySig[b]; });
        for (int q = 0; q < kGpSigs && q < 40; ++q) {
            int s = so[q]; if (bySig[s] / fr < 0.01) break;
            fprintf(f, "   %8.3f ms  %7.0f draws   %s\n", bySig[s] / fr, drSig[s] / fr, s < g_gpxSigN ? g_gpxSig[s].s : "?");
        }
    }
    fclose(f);
    Log("game passes GPU: A %.2f ms a frame (%u frames)%s -> %s", g_gpxTotal[0] / (g_gpxFrames[0] ? g_gpxFrames[0] : 1), g_gpxFrames[0],
        nw > 1 ? "" : " (no B: the mod was off)", path);
    if (nw > 1) Log("game passes GPU: B (the mod off) %.2f ms a frame (%u frames)", g_gpxTotal[1] / (g_gpxFrames[1] ? g_gpxFrames[1] : 1), g_gpxFrames[1]);
}

static DWORD WINAPI GpThread(void*)
{
    char* base = (char*)GetModuleHandleA(0);
    DWORD* table = (DWORD*)(base + (kTkTable - 0x400000));
    bool guard = false;
    if (!TkCheck(base, &guard) || !g_dev) { Log("game passes GPU: the command interpreter is not as expected: not run"); }
    else {
        if (!g_gpxMade) {
            bool ok = true;
            for (int k = 0; k < kGpRing && ok; ++k) {
                D3D11_QUERY_DESC qd = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
                ok = SUCCEEDED(g_dev->CreateQuery(&qd, &g_gpxF[k].dj));
                qd.Query = D3D11_QUERY_TIMESTAMP;
                for (int i = 0; i <= kGpSeg && ok; ++i) ok = SUCCEEDED(g_dev->CreateQuery(&qd, &g_gpxF[k].ts[i]));
            }
            g_gpxMade = ok;
            if (!ok) Log("game passes GPU: no timestamp queries");
        }
        if (g_gpxMade) {
            memset(g_gpxAggN, 0, sizeof(g_gpxAggN)); memset(g_gpxFrames, 0, sizeof(g_gpxFrames)); memset(g_gpxDrop, 0, sizeof(g_gpxDrop)); g_gpxTotal[0] = g_gpxTotal[1] = 0;
            g_gpxReal27 = (TkFn)(size_t)table[27];
            InterlockedExchange((volatile LONG*)&table[27], (LONG)(size_t)&GpRt);
            Log("game passes GPU: the engine's render target handler wrapped, 10 s + 10 s with the mod off");
            bool wasOn = g_userOn;
            g_gpxState = 1; Sleep(10000); g_gpxState = 0; Sleep(300);
            int nw = 1;
            if (wasOn && !g_bsOn && g_benchPhase < 0) {
                g_userOn = false; Log("game passes GPU: the mod off (as Y) for the second 10 s");
                Sleep(1000);
                g_gpxState = 2; Sleep(10000); g_gpxState = 0; Sleep(300);
                g_userOn = true; Log("game passes GPU: the mod back on");
                nw = 2;
            }
            InterlockedExchange((volatile LONG*)&table[27], (LONG)(size_t)g_gpxReal27);
            Sleep(200);
            GpWrite(nw);
        }
    }
    g_p[718].v = 0; g_textDirty = true;
    InterlockedExchange(&g_gpxRun, 0);
    return 0;
}
// once a frame (Present)
static void GamePassTick()
{
    if (g_p[718].v < 0.5f || g_gpxRun || g_tkRun) return;
    if (InterlockedCompareExchange(&g_gpxRun, 1, 0) != 0) return;
    HANDLE h = CreateThread(0, 0, GpThread, 0, 0, 0);
    if (h) CloseHandle(h); else InterlockedExchange(&g_gpxRun, 0);
}
