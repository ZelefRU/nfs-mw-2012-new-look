// 2.2.0-dev.267 (LampBaked, 592): the map lamps' light baked by NewLookBake.exe, read back by the lamp shaders.
//
// The file: NewLook_bake\light.nlb, or area_light.nlb (a test square: the newer of the two is read; checked every 2 s, so
// a bake made with the game running comes in by itself). Version 3 (dev.268, "baked shadows"): the baked lamps (lit at
// night or always on, all 6 shadow faces on disk), every cell (0.5 m, apart by its normal's side: a board's two faces)
// within their radius: its 4 strongest lamps that light it (file index) with their shadow over the cell (lit / an edge),
// the rest's irradiance at its normal, its main direction and share, the always-on lamps' share; tiles of 64 x 64 cells.
// A thread reads the tiles round the camera (kBkR) into a hash table (2^19 cells of 32 bytes, 16 MB; built again each
// kBkMove the camera goes), uploaded to t116 (Buffer<uint4>, two a cell: NewLook.hlsl BakeGather). A pixel with cells of
// its surface round it works out the listed lamps' light itself, exactly (highlights, its own normal), with the shadow
// from the bake (lit: none to work out; an edge: the live one), adds the rest's light and leaves the other baked lamps
// (bit 19 of their flags; BakeI: their file index) out. One without cells (the cars: the car mask, and the ground within
// 6 m of one while LampCarShadows is on (their shadows); what was never scanned, beyond the table) has every lamp live;
// a light zone or a live sphere: the listed lamps as above, no rest, every other lamp live.
// A baked lamp out now (knocked down, its game lamp gone, dimmed) or one changed since the bake (colour, power, radius,
// aim, shape, place, group off, always on): the bake still has its light; the pixels within its radius go live
// (BakeK: the 16 nearest such spheres) until it is baked again.
struct BkLampF { unsigned hash; float p[3], R, col[3], dir[3], cosc, hw, hh; int on, pad; };   // (64 bytes, as NewLookBake.exe writes them; on: 1 at night, 2 always)
struct BkTileF { int tx, tz, n, pad; long long off; };                             // (24 bytes)
struct BkTc { int tx, tz, n; unsigned* c; };                                       // a tile read: its cells, 8 words each
static const int kBkBits = 19, kBkSize = 1 << kBkBits, kBkProbe = 32, kBkTc = 256, kBkW = 8;   // (kBkW: words a cell)
static const float kBkR = 96.0f, kBkMove = 16.0f;
static CRITICAL_SECTION g_bkCs;
static HANDLE g_bkThread, g_bkWake;
static volatile LONG g_bkQuit;
// what the thread is asked (under g_bkCs)
static float g_bkReqC[3];
static char g_bkReqFile[MAX_PATH];
static unsigned long long g_bkReqStamp;
static unsigned g_bkReqGen;
// what it gives back (under g_bkCs): the table made (g_bkTab[g_bkReadyIdx]), its corner and centre; the file's lamps
static unsigned* g_bkTab[2];
static int g_bkReadyIdx;
static bool g_bkReady;
static bool g_bkUploading;   // (g_bkTab[g_bkUpIdx] going up a part a frame: the thread waits to make its next one there)
static int g_bkUpIdx;
static float g_bkResO[4], g_bkResC[4];
static int g_bkResCells, g_bkResTiles, g_bkResDrop;
static BkLampF* g_bkLampsT;
static int g_bkLampsTN;
static volatile unsigned g_bkLampsGen;
static char g_bkInfo[200];
// the render thread's
// two tables on the GPU: the shaders read g_bkGpu[g_bkAct]; a new one goes up into the other 2 MB a frame (8 MB at once
// was a 1-2 ms hitch every 16 m), then they swap
static ID3D11Buffer* g_bkGpu[2];
static ID3D11ShaderResourceView* g_bkSrv[2];
static int g_bkAct, g_bkUpAt = -1;
static float g_bkUpO[4], g_bkUpC[4];
static int g_bkUpCells, g_bkUpTiles, g_bkUpDrop;
static bool g_bkValid, g_bkFail;
static float g_bkO[4], g_bkC[4];
static int g_bkCells, g_bkTiles, g_bkDrop;   // (g_bkLive: newlook.cpp, by BakeTick's declaration)
static BkLampF* g_bkLamps;
static int g_bkLampsN;
static unsigned g_bkLampsSeen = ~0u;
static unsigned long long* g_bkByHash;   // (hash << 32 | index), sorted
static unsigned char* g_bkMatched;
static int* g_bkStale;
static int g_bkStaleN, g_bkBakedN;
static float g_bkKnock[64][4];
static int g_bkKnockN;
static float g_bkLastC[3];
static bool g_bkReqd;
static DWORD g_bkFileAt;
static char g_bkFile[MAX_PATH];
static unsigned long long g_bkStamp;
static unsigned g_bkMatchAt;
static int g_bkMatchCur, g_bkPassBaked;   // (BakeMatchStep's pass)

static void BakeBind(ID3D11DeviceContext* ctx)
{
    ID3D11ShaderResourceView* s = g_bkValid ? g_bkSrv[g_bkAct] : 0;
    ctx->PSSetShaderResources(116, 1, &s);
}

// the newer of light.nlb and area_light.nlb (its name, a stamp of its time and size)
static void BakeFileNow(char* out, unsigned long long& stamp)
{
    char a[MAX_PATH], b[MAX_PATH];
    sprintf(a, "%sNewLook_bake\\light.nlb", g_dir);
    sprintf(b, "%sNewLook_bake\\area_light.nlb", g_dir);
    WIN32_FILE_ATTRIBUTE_DATA fa, fb;
    bool ha = GetFileAttributesExA(a, GetFileExInfoStandard, &fa) != 0, hb = GetFileAttributesExA(b, GetFileExInfoStandard, &fb) != 0;
    out[0] = 0; stamp = 0;
    if (!ha && !hb) return;
    bool useB = hb && (!ha || CompareFileTime(&fb.ftLastWriteTime, &fa.ftLastWriteTime) > 0);
    const WIN32_FILE_ATTRIBUTE_DATA& f = useB ? fb : fa;
    strcpy(out, useB ? b : a);
    stamp = (((unsigned long long)f.ftLastWriteTime.dwHighDateTime << 32) | f.ftLastWriteTime.dwLowDateTime) ^ ((unsigned long long)f.nFileSizeLow << 7) ^ f.nFileSizeHigh;
}

static int BkTileCmp(const void* a, const void* b)
{
    const BkTileF* x = (const BkTileF*)a; const BkTileF* y = (const BkTileF*)b;
    if (x->tz != y->tz) return x->tz < y->tz ? -1 : 1;
    return x->tx < y->tx ? -1 : x->tx > y->tx ? 1 : 0;
}
static const BkTileF* BkIdxFind(const BkTileF* idx, int n, int tx, int tz)
{
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        const BkTileF& e = idx[m];
        int c = e.tz != tz ? (e.tz < tz ? -1 : 1) : e.tx != tx ? (e.tx < tx ? -1 : 1) : 0;
        if (!c) return &e;
        if (c < 0) lo = m + 1; else hi = m - 1;
    }
    return 0;
}
static bool BkRead(HANDLE h, long long off, void* d, DWORD n)
{
    if (!n) return true;
    LARGE_INTEGER li; li.QuadPart = off;
    if (!SetFilePointerEx(h, li, 0, FILE_BEGIN)) return false;
    DWORD got = 0;
    return ReadFile(h, d, n, &got, 0) && got == n;
}
static float BkTileDist(int tx, int tz, float tw, const float* C)
{
    float x0 = tx * tw, z0 = tz * tw;
    float dx = C[0] < x0 ? x0 - C[0] : C[0] > x0 + tw ? C[0] - x0 - tw : 0.0f;
    float dz = C[2] < z0 ? z0 - C[2] : C[2] > z0 + tw ? C[2] - z0 - tw : 0.0f;
    return sqrtf(dx * dx + dz * dz);
}
struct BkWant { int tx, tz; float d; };
static int BkWantCmp(const void* a, const void* b) { float x = ((const BkWant*)a)->d, y = ((const BkWant*)b)->d; return x < y ? -1 : x > y ? 1 : 0; }

static DWORD WINAPI BkThreadFn(LPVOID)
{
    HANDLE fh = INVALID_HANDLE_VALUE;
    char fname[MAX_PATH] = "";
    unsigned long long fstamp = 1;   // (never a real one: the first request opens it)
    float cell = 0.5f;
    BkTileF* idx = 0;
    int idxN = 0;
    static BkTc tc[kBkTc];
    int tcN = 0;
    unsigned lastGen = 0;
    static BkWant want[1024];
    while (!g_bkQuit) {
        WaitForSingleObject(g_bkWake, 1000);
        if (g_bkQuit) break;
        float C[3];
        char wantF[MAX_PATH];
        unsigned long long wst;
        unsigned gen;
        EnterCriticalSection(&g_bkCs);
        memcpy(C, g_bkReqC, 12); strcpy(wantF, g_bkReqFile); wst = g_bkReqStamp; gen = g_bkReqGen;
        LeaveCriticalSection(&g_bkCs);
        if (gen == lastGen) continue;
        lastGen = gen;
        if (strcmp(wantF, fname) || wst != fstamp) {   // a new file (or a new bake of it): open it, its lamps and index
            if (fh != INVALID_HANDLE_VALUE) CloseHandle(fh);
            fh = INVALID_HANDLE_VALUE;
            for (int k = 0; k < tcN; ++k) free(tc[k].c);
            tcN = 0;
            free(idx); idx = 0; idxN = 0;
            strcpy(fname, wantF); fstamp = wst;
            BkLampF* lamps = 0;
            int lampsN = 0;
            char info[200];
            const char* sn = strrchr(wantF, '\\') ? strrchr(wantF, '\\') + 1 : wantF;
            if (wantF[0]) {
                // (FILE_SHARE_DELETE: NewLookBake.exe replaces it while we have it open)
                fh = CreateFileA(wantF, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
                struct { char m[4]; int ver; float cell; int tile, tiles, lamps, r0, r1; } H;
                bool ok = fh != INVALID_HANDLE_VALUE && BkRead(fh, 0, &H, sizeof(H)) && !memcmp(H.m, "NLBK", 4);
                bool v2 = ok && H.ver == 3 && H.cell >= 0.125f && H.cell <= 4 && H.tile == 64 && H.tiles >= 0 && H.tiles < 4000000 && H.lamps >= 0 && H.lamps <= 65534;   // (dev.268: version 3)
                if (v2) {
                    lamps = (BkLampF*)malloc(sizeof(BkLampF) * (H.lamps + 1));
                    idx = (BkTileF*)malloc(sizeof(BkTileF) * (H.tiles + 1));
                    v2 = lamps && idx && BkRead(fh, sizeof(H), lamps, (DWORD)(sizeof(BkLampF) * H.lamps)) &&
                         BkRead(fh, (long long)sizeof(H) + (long long)sizeof(BkLampF) * H.lamps, idx, (DWORD)(sizeof(BkTileF) * H.tiles));
                }
                if (v2) {
                    cell = H.cell; lampsN = H.lamps; idxN = H.tiles;
                    qsort(idx, idxN, sizeof(BkTileF), BkTileCmp);
                    long long cells = 0;
                    for (int k = 0; k < idxN; ++k) cells += idx[k].n;
                    sprintf(info, "%s: %d lamps baked, %lld cells in %d tiles (%.2f m; shadows as LampShadowBlur %.2f, LampSize %.3f)", sn, lampsN, cells, idxN, cell, H.r0 / 100.0f, H.r1 / 1000.0f);
                } else {
                    sprintf(info, "%s: %s", sn, fh == INVALID_HANDLE_VALUE ? "cannot be opened" : ok ? "an old bake (version 1 or 2): bake it again with NewLookBake.exe 2.2.0-dev.268 or later" : "not a bake");
                    if (fh != INVALID_HANDLE_VALUE) CloseHandle(fh);
                    fh = INVALID_HANDLE_VALUE;
                    free(lamps); lamps = 0; lampsN = 0;
                    free(idx); idx = 0; idxN = 0;
                }
            } else strcpy(info, "no bake yet (NewLook_bake\\light.nlb: run NewLookBake.exe)");
            EnterCriticalSection(&g_bkCs);
            free(g_bkLampsT); g_bkLampsT = lamps; g_bkLampsTN = lampsN; ++g_bkLampsGen;
            strcpy(g_bkInfo, info);
            LeaveCriticalSection(&g_bkCs);
            Log("lamps baked: %s", info);
        }
        if (fh == INVALID_HANDLE_VALUE) continue;
        // the tiles round C, the nearest first
        float tw = cell * 64;
        int t0x = (int)floorf((C[0] - kBkR) / tw), t1x = (int)floorf((C[0] + kBkR) / tw);
        int t0z = (int)floorf((C[2] - kBkR) / tw), t1z = (int)floorf((C[2] + kBkR) / tw);
        int wn = 0;
        for (int tz = t0z; tz <= t1z; ++tz)
            for (int tx = t0x; tx <= t1x; ++tx) {
                float d = BkTileDist(tx, tz, tw, C);
                if (d <= kBkR && wn < 1024) { want[wn].tx = tx; want[wn].tz = tz; want[wn].d = d; ++wn; }
            }
        qsort(want, wn, sizeof(BkWant), BkWantCmp);
        for (int k = 0; k < tcN;) {   // those far off out
            if (BkTileDist(tc[k].tx, tc[k].tz, tw, C) > kBkR + 64) { free(tc[k].c); tc[k] = tc[--tcN]; }
            else ++k;
        }
        // the table (into the one not waiting to go up)
        int w = -1;
        for (int tries = 0; tries < 400 && !g_bkQuit; ++tries) {   // (not the one going up to the GPU: ~8 frames)
            EnterCriticalSection(&g_bkCs);
            w = g_bkReadyIdx ^ 1;
            if (g_bkUploading && w == g_bkUpIdx) w = -1;
            LeaveCriticalSection(&g_bkCs);
            if (w >= 0) break;
            Sleep(5);
        }
        if (w < 0) { lastGen = 0; continue; }   // (asked again next time)
        unsigned* T = g_bkTab[w];
        memset(T, 0, (size_t)kBkSize * kBkW * 4);
        int oX = (int)floorf(C[0] / cell) - 512, oZ = (int)floorf(C[2] / cell) - 512, oY = (int)floorf(C[1] / cell) - 256;   // (dev.268: 512 cells up: 9 bits)
        int cap = (int)(kBkSize * 0.6f), cnt = 0, drop = 0, tiles = 0;
        float Reff = kBkR;
        for (int q = 0; q < wn && !g_bkQuit; ++q) {
            BkTc* t = 0;
            for (int k = 0; k < tcN; ++k) if (tc[k].tx == want[q].tx && tc[k].tz == want[q].tz) { t = &tc[k]; break; }
            if (!t) {
                const BkTileF* e = BkIdxFind(idx, idxN, want[q].tx, want[q].tz);
                if (!e || e->n <= 0 || e->n > 64 * 64 * 64) continue;   // (none there)
                if (tcN >= kBkTc) continue;
                unsigned* c = (unsigned*)malloc((size_t)e->n * kBkW * 4);
                if (!c) continue;
                if (!BkRead(fh, e->off, c, (DWORD)e->n * kBkW * 4)) { free(c); continue; }
                t = &tc[tcN++];
                t->tx = want[q].tx; t->tz = want[q].tz; t->n = e->n; t->c = c;
            }
            if (cnt + t->n > cap) { Reff = want[q].d; break; }   // (full: the table holds no further than this tile)
            ++tiles;
            for (int j = 0; j < t->n; ++j) {
                const unsigned* e = t->c + (size_t)j * kBkW;
                int lx = (int)(e[0] & 63), lz = (int)((e[0] >> 6) & 63), iy = (int)((e[0] >> 12) & 0x1FFFF) - (1 << 16);
                unsigned side = e[0] >> 29;
                int wx = t->tx * 64 + lx - oX, wz = t->tz * 64 + lz - oZ, wy = iy - oY;
                if (wx < 0 || wz < 0 || wy < 0 || wx > 1023 || wz > 1023 || wy > 511 || side < 1 || side > 6) continue;
                unsigned key = (unsigned)wx | ((unsigned)wz << 10) | ((unsigned)wy << 20) | (side << 29);   // (never 0: side 1..6)
                unsigned h = (key * 2654435761u) >> (32 - kBkBits);
                int s = 0;
                for (; s < kBkProbe; ++s) {
                    unsigned* o = T + (size_t)((h + (unsigned)s) & (kBkSize - 1)) * kBkW;
                    if (!o[0]) { o[0] = key; for (int q2 = 1; q2 < kBkW; ++q2) o[q2] = e[q2]; ++cnt; break; }
                }
                if (s == kBkProbe) ++drop;   // (the shader looks this far only)
            }
        }
        EnterCriticalSection(&g_bkCs);
        g_bkReadyIdx = w; g_bkReady = true;
        g_bkResO[0] = oX * cell; g_bkResO[1] = oY * cell; g_bkResO[2] = oZ * cell; g_bkResO[3] = cell;
        g_bkResC[0] = C[0]; g_bkResC[1] = C[1]; g_bkResC[2] = C[2]; g_bkResC[3] = Reff;
        g_bkResCells = cnt; g_bkResTiles = tiles; g_bkResDrop = drop;
        LeaveCriticalSection(&g_bkCs);
    }
    if (fh != INVALID_HANDLE_VALUE) CloseHandle(fh);
    for (int k = 0; k < tcN; ++k) free(tc[k].c);
    free(idx);
    return 0;
}

static void BakeStop()
{
    if (g_bkThread) {
        InterlockedExchange(&g_bkQuit, 1);
        SetEvent(g_bkWake);
        if (WaitForSingleObject(g_bkThread, 5000) != WAIT_OBJECT_0) {   // (stuck: its tables left to it)
            Log("lamps baked: the reading thread did not stop");
            g_bkTab[0] = g_bkTab[1] = 0;
        }
        CloseHandle(g_bkThread);
        g_bkThread = 0;
    }
    free(g_bkTab[0]); free(g_bkTab[1]); g_bkTab[0] = g_bkTab[1] = 0;
    g_bkReady = false; g_bkValid = false; g_bkReadyIdx = 0; g_bkUploading = false; g_bkUpAt = -1; g_bkAct = 0;
    for (int k = 0; k < 2; ++k) {
        if (g_bkSrv[k]) { g_bkSrv[k]->Release(); g_bkSrv[k] = 0; }
        if (g_bkGpu[k]) { g_bkGpu[k]->Release(); g_bkGpu[k] = 0; }
    }
    for (int i = 0; i < g_mapCount; ++i) { g_map[i].baked = false; g_map[i].bkIdx = -1; }
    free(g_bkLampsT); g_bkLampsT = 0; g_bkLampsTN = 0; ++g_bkLampsGen;
    free(g_bkLamps); g_bkLamps = 0; g_bkLampsN = 0; g_bkLampsSeen = ~0u;
    free(g_bkByHash); g_bkByHash = 0; free(g_bkMatched); g_bkMatched = 0; free(g_bkStale); g_bkStale = 0;
    g_bkBakedN = g_bkStaleN = g_bkKnockN = 0;
    g_bkFile[0] = 0; g_bkStamp = 0; g_bkReqd = false; g_bkFileAt = 0;
    g_bkInfo[0] = 0; g_bkLive = 0; g_bkMatchAt = 0; g_bkMatchCur = 0;
}

static bool BakeStart()
{
    static bool csInit;
    if (!csInit) { InitializeCriticalSection(&g_bkCs); csInit = true; }
    if (!g_bkWake) g_bkWake = CreateEventA(0, FALSE, FALSE, 0);
    if (!g_bkTab[0]) g_bkTab[0] = (unsigned*)malloc((size_t)kBkSize * kBkW * 4);
    if (!g_bkTab[1]) g_bkTab[1] = (unsigned*)malloc((size_t)kBkSize * kBkW * 4);
    if (!g_bkWake || !g_bkTab[0] || !g_bkTab[1]) { Log("lamps baked: no memory for the tables (2 x %d MB)", kBkSize * kBkW * 4 >> 20); return false; }
    for (int k = 0; k < 2; ++k) {
        if (g_bkGpu[k]) continue;
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = kBkSize * kBkW * 4; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
        sv.Format = DXGI_FORMAT_R32G32B32A32_UINT; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; sv.Buffer.NumElements = kBkSize * kBkW / 4;
        if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_bkGpu[k])) || FAILED(g_dev->CreateShaderResourceView(g_bkGpu[k], &sv, &g_bkSrv[k]))) {
            Log("lamps baked: the table's buffer failed");
            return false;
        }
    }
    g_bkReadyIdx = 0; g_bkReady = false; g_bkUploading = false; g_bkUpAt = -1; g_bkAct = 0;
    InterlockedExchange(&g_bkQuit, 0);
    g_bkThread = CreateThread(0, 0, BkThreadFn, 0, 0, 0);
    if (!g_bkThread) { Log("lamps baked: no thread"); return false; }
    Log("lamps baked: on (the cells within %.0f m of the camera, a table of %d)", kBkR, kBkSize);
    return true;
}

static int BkU64Cmp(const void* a, const void* b) { unsigned long long x = *(const unsigned long long*)a, y = *(const unsigned long long*)b; return x < y ? -1 : x > y ? 1 : 0; }

// which map lamps are in the bake as they are now (by their shadow files' hash, then what they were baked with), and the
// file's lamps that are not (changed, moved, removed, off since: their light is still in the cells). 256 lamps a frame
// (a pass over ~6500 every ~25 frames; all at once only for a new file)
static void BakeMatchStep(bool all)
{
    if (!g_bkLampsN || !g_bkByHash) {
        if (g_bkBakedN) for (int i = 0; i < g_mapCount; ++i) { g_map[i].baked = false; g_map[i].bkIdx = -1; }
        g_bkBakedN = g_bkStaleN = 0; g_bkMatchCur = 0;
        return;
    }
    if (all) g_bkMatchCur = 0;
    if (g_bkMatchCur == 0) { memset(g_bkMatched, 0, g_bkLampsN); g_bkPassBaked = 0; }
    int end = all ? g_mapCount : (g_bkMatchCur + 256 < g_mapCount ? g_bkMatchCur + 256 : g_mapCount);
    for (int i = g_bkMatchCur; i < end; ++i) {
        MapLamp& M = g_map[i];
        M.baked = false; M.bkIdx = -1;
        float col[3], R, d[4], hw, hh;
        int on;
        unsigned h;
        BakeLampParams(M, col, R, d, hw, hh, on, h);
        if (on != 1 && on != 2) continue;   // (dev.268: the always-on ones baked too)
        int lo = 0, hi = g_bkLampsN;   // (the first of that hash)
        while (lo < hi) { int m = (lo + hi) / 2; if ((unsigned)(g_bkByHash[m] >> 32) < h) lo = m + 1; else hi = m; }
        for (int q = lo; q < g_bkLampsN && (unsigned)(g_bkByHash[q] >> 32) == h; ++q) {
            int j = (int)(g_bkByHash[q] & 0xFFFFFFFFu);
            if (g_bkMatched[j]) continue;
            const BkLampF& B = g_bkLamps[j];
            bool same = B.on == on && fabsf(B.p[0] - M.p[0]) + fabsf(B.p[1] - M.p[1]) + fabsf(B.p[2] - M.p[2]) < 0.15f && fabsf(B.R - R) < 0.05f &&
                        fabsf(B.cosc - d[3]) < 1e-3f && fabsf(B.hw - hw) < 0.01f && fabsf(B.hh - hh) < 0.01f;
            for (int k = 0; k < 3 && same; ++k) {
                float a = B.col[k], b = col[k], m = a > b ? a : b;
                if (fabsf(a - b) > 0.01f * (m > 1e-3f ? m : 1e-3f) || fabsf(B.dir[k] - d[k]) > 2e-3f) same = false;
            }
            if (!same) continue;
            M.baked = true; M.bkIdx = j; g_bkMatched[j] = 1; ++g_bkPassBaked;
            break;
        }
    }
    g_bkMatchCur = end;
    if (g_bkMatchCur >= g_mapCount) {   // (a pass done)
        g_bkStaleN = 0;
        for (int j = 0; j < g_bkLampsN; ++j) if (!g_bkMatched[j]) g_bkStale[g_bkStaleN++] = j;
        g_bkBakedN = g_bkPassBaked;
        g_bkMatchCur = 0;
    }
}

static void BakeKnocked(const MapLamp& M)
{
    if (g_bkKnockN >= 64) return;
    const Preset* G = M.group >= 0 && M.group < g_presetCount ? &g_presets[M.group] : 0;
    float* k = g_bkKnock[g_bkKnockN++];
    memcpy(k, M.p, 12);
    k[3] = LampRad(M); (void)G;   // (2.2.0-dev.447: its own too)
}

static void BakeTick(ID3D11DeviceContext* ctx, LampCB& lc)
{
    int mode = (int)(g_p[592].v + 0.5f);
    if (g_viewR == 24) mode = 0;   // (the lamp editor: every lamp live, as it is edited)
    static int s_mode;
    if (mode != s_mode) { if (!mode || !s_mode) BakeStop(); g_bkFail = false; s_mode = mode; }
    g_bkLive = 0;
    if (!mode || g_bkFail || !g_camKnown) { g_bkKnockN = 0; return; }
    if (!g_bkThread && !BakeStart()) { BakeStop(); g_bkFail = true; g_bkKnockN = 0; return; }
    DWORD now = GetTickCount();
    bool req = false;
    if ((LONG)(now - g_bkFileAt) >= 0) {   // the file: every 2 s
        g_bkFileAt = now + 2000;
        char f[MAX_PATH];
        unsigned long long st;
        BakeFileNow(f, st);
        if (strcmp(f, g_bkFile) || st != g_bkStamp || !g_bkReqd) { strcpy(g_bkFile, f); g_bkStamp = st; req = true; }
    }
    if (!g_bkReqd || Dist2(g_cam[3], g_bkLastC) > kBkMove * kBkMove) req = true;
    if (req) {
        EnterCriticalSection(&g_bkCs);
        memcpy(g_bkReqC, g_cam[3], 12); strcpy(g_bkReqFile, g_bkFile); g_bkReqStamp = g_bkStamp; ++g_bkReqGen;
        LeaveCriticalSection(&g_bkCs);
        memcpy(g_bkLastC, g_cam[3], 12); g_bkReqd = true;
        SetEvent(g_bkWake);
    }
    // a table made: up to the GPU (into the table the shaders do not read, a part a frame); a new file's lamps
    const int kPart = 2 << 20;
    const int kBytes = kBkSize * kBkW * 4;
    if (g_bkUpAt >= 0) {
        int a = g_bkUpAt * kPart, b = a + kPart < kBytes ? a + kPart : kBytes;
        D3D11_BOX box = { (UINT)a, 0, 0, (UINT)b, 1, 1 };
        ctx->UpdateSubresource(g_bkGpu[g_bkAct ^ 1], 0, &box, (const char*)g_bkTab[g_bkUpIdx] + a, 0, 0);
        ++g_bkUpAt;
        if (b >= kBytes) {   // (all up: the shaders read it from now on, with its corner)
            g_bkAct ^= 1;
            memcpy(g_bkO, g_bkUpO, 16); memcpy(g_bkC, g_bkUpC, 16);
            g_bkCells = g_bkUpCells; g_bkTiles = g_bkUpTiles; g_bkDrop = g_bkUpDrop;
            g_bkValid = g_bkLampsN > 0;
            g_bkUpAt = -1;
            EnterCriticalSection(&g_bkCs); g_bkUploading = false; LeaveCriticalSection(&g_bkCs);
        }
    }
    if (((g_bkReady && g_bkUpAt < 0) || g_bkLampsGen != g_bkLampsSeen) && TryEnterCriticalSection(&g_bkCs)) {
        if (g_bkReady && g_bkUpAt < 0 && g_bkTab[g_bkReadyIdx]) {
            g_bkUpIdx = g_bkReadyIdx; g_bkUploading = true; g_bkUpAt = 0;
            memcpy(g_bkUpO, g_bkResO, 16); memcpy(g_bkUpC, g_bkResC, 16);
            g_bkUpCells = g_bkResCells; g_bkUpTiles = g_bkResTiles; g_bkUpDrop = g_bkResDrop;
            g_bkReady = false;
        }
        if (g_bkLampsGen != g_bkLampsSeen) {
            g_bkLampsSeen = g_bkLampsGen;
            free(g_bkLamps); free(g_bkByHash); free(g_bkMatched); free(g_bkStale);
            g_bkLampsN = g_bkLampsTN;
            int n1 = g_bkLampsN + 1;
            g_bkLamps = (BkLampF*)malloc(sizeof(BkLampF) * n1);
            g_bkByHash = (unsigned long long*)malloc(sizeof(unsigned long long) * n1);
            g_bkMatched = (unsigned char*)malloc(n1);
            g_bkStale = (int*)malloc(sizeof(int) * n1);
            if (!g_bkLamps || !g_bkByHash || !g_bkMatched || !g_bkStale) g_bkLampsN = 0;
            else {
                if (g_bkLampsN) memcpy(g_bkLamps, g_bkLampsT, sizeof(BkLampF) * g_bkLampsN);
                for (int j = 0; j < g_bkLampsN; ++j) g_bkByHash[j] = ((unsigned long long)g_bkLamps[j].hash << 32) | (unsigned)j;
                qsort(g_bkByHash, g_bkLampsN, sizeof(unsigned long long), BkU64Cmp);
            }
            if (!g_bkLampsN) g_bkValid = false;   // (no bake: nothing taken from it)
            g_bkMatchAt = 0;
        }
        LeaveCriticalSection(&g_bkCs);
    }
    BakeMatchStep(!g_bkMatchAt);   // (edits, groups on / off; a new file: all at once)
    g_bkMatchAt = 1;
    // (2.2.0-dev.338: + no cells in the table round the camera: every pixel live anyway (BakeGather finds none), so the
    // plain lamp shaders, no pre-pass: the bake cost +0.3 .. 0.5 ms everywhere outside the baked square for nothing)
    if (!g_bkValid || !g_bkLampsN || !g_bkBakedN || g_bkCells <= 0) { g_bkKnockN = 0; return; }
    memcpy(lc.bakeO, g_bkO, 16); memcpy(lc.bakeC, g_bkC, 16);
    lc.bakeM[0] = (float)mode; lc.bakeM[1] = (float)(kBkSize - 1); lc.bakeM[2] = (float)(32 - kBkBits);
    // the live spheres: the baked lamps out now and the file's lamps changed since; the 16 nearest that reach the table
    struct Sp { float p[4], d; } sp[16];
    int sn = 0;
    for (int q = 0; q < g_bkKnockN + g_bkStaleN; ++q) {
        float s[4];
        if (q < g_bkKnockN) memcpy(s, g_bkKnock[q], 16);
        else { const BkLampF& B = g_bkLamps[g_bkStale[q - g_bkKnockN]]; memcpy(s, B.p, 12); s[3] = B.R; }
        float dx = s[0] - g_bkC[0], dz = s[2] - g_bkC[2];
        if (dx * dx + dz * dz > (g_bkC[3] + s[3]) * (g_bkC[3] + s[3])) continue;   // (beyond the table)
        float d = sqrtf(Dist2(s, g_cam[3])) - s[3];
        int slot = sn < 16 ? sn++ : -1;
        if (slot < 0) { slot = 0; for (int k = 1; k < 16; ++k) if (sp[k].d > sp[slot].d) slot = k; if (sp[slot].d <= d) continue; }
        memcpy(sp[slot].p, s, 16); sp[slot].d = d;
    }
    for (int k = 0; k < sn; ++k) memcpy(lc.bakeK[k], sp[k].p, 16);
    lc.bakeM[3] = (float)sn;
    g_bkKnockN = 0;
    g_bkLive = 1;
}
