// ---------------------------------------------------------------- dev.58l: the traffic's paths (NewLook.hlsl: VS_TrPath, PS_TrPath)
// A debug view (TrafficPaths, 423): what the traffic does, from the cars we follow (carlights.inc: their matrices read
// back from their draws). Each car: where it went over the last TrafficPathsSecs (its records, Car.hp: fading with
// age), an arrow where it goes now (its velocity, 2 s ahead), its footprint. The colour its state: green driving,
// yellow standing after it drove (waiting: going red over 15 s standing), grey parked (never seen driving), white not
// known yet. Not the game's planned routes (its AI's): only what the cars did. Drawn in the air pass, over everything.
static const int kTvSegs = 16384;   // (dev.58p: and the lanes)
static ID3D11Buffer* g_tvBuf;
static ID3D11ShaderResourceView* g_tvSrv;
static ID3D11BlendState* g_tvBlend;
static float g_tvSeg[kTvSegs * 12];

// a car's record (CarsReadOne, after it moved it): a point each 0.4 s it moved 0.75 m, or each 2 s
static void TvRecord(Car& C, double tw)
{
    if (!TvOn()) return;
    if (C.hn) {
        int l = (C.hh + kTvHist - 1) % kTvHist;
        float dx = C.p[0] - C.hp[l][0], dz = C.p[2] - C.hp[l][2];
        double dt = tw - C.ht[l];
        if (!((dx * dx + dz * dz > 0.75f * 0.75f && dt > 0.4) || dt > 2.0)) return;
    }
    memcpy(C.hp[C.hh], C.p, 12); C.ht[C.hh] = tw;
    C.hh = (unsigned char)((C.hh + 1) % kTvHist);
    if (C.hn < kTvHist) ++C.hn;
}

static int g_tvN, g_tvDrawN, g_tvCur = -1;
static unsigned g_tvFrame;
static ID3D11ShaderResourceView* g_tvDepth;
static void TvSeg(const float* a, const float* b, const float* col, float aA, float aB, float wPx)
{
    if (g_tvN >= kTvSegs) return;
    float* s = g_tvSeg + g_tvN++ * 12;
    s[0] = a[0]; s[1] = a[1]; s[2] = a[2]; s[3] = aA;
    s[4] = b[0]; s[5] = b[1]; s[6] = b[2]; s[7] = aB;
    s[8] = col[0]; s[9] = col[1]; s[10] = col[2]; s[11] = wPx;
}

// ---- dev.58p: the traffic's lanes, the game's own (HAWAII\TRAFFIC.BNDL's TrafficData, as in Burnout Paradise: hulls of
// sections, a section one lane's piece, its rungs across it (left, right point, 32 bytes), up to 3 sections it leads on
// to (its forward hull + section: the turns at a junction)). Found once in the game's memory (it keeps it loaded: the
// header u16 version 3, u16 hulls, u32 size; its pointers fixed up or offsets), copied, its lanes' middles kept.
// Each car followed: the lane nearest it going its way, from it on to the lane's end, then every way it can go on
// (the turns it may take; which one, the game decides as it comes to it), ~70 m ahead.
struct TlSec { int p0, np; unsigned short fh[3]; unsigned char fs[3]; float bb[4]; };
static TlSec* g_tlSec;
static int* g_tlHullSec;   // a hull's first section (NH + 1)
static float* g_tlPt;      // the lanes' middles (x, y, z)
static float (*g_tlHullBB)[4];
static int g_tlNH, g_tlNS, g_tlNP;
static volatile LONG g_tlState;   // 0 not looked for, 1 looking, 2 found, 3 not found
static unsigned *g_tlHullAddr, *g_tlRungLo, *g_tlRungHi;   // (dev.58u) per hull: its address, its rungs' span
static unsigned* g_tlSecAddr;     // (dev.58q) per section: its address in the game's copy; sorted, with the sections
static unsigned g_tlBase, g_tlSize;
static unsigned* g_tlSorted; static int* g_tlSortedIdx;
static int TlSecOf(int h, int s) { return h >= 0 && h < g_tlNH && s >= 0 && g_tlHullSec[h] + s < g_tlHullSec[h + 1] ? g_tlHullSec[h] + s : -1; }

static bool TlParse(const unsigned char* d, unsigned size, unsigned base)
{
    auto P = [&](unsigned v) -> unsigned { return v >= base && v - base < size ? v - base : v; };
    unsigned NH = *(const unsigned short*)(d + 2), hpo = P(*(const unsigned*)(d + 0xc));
    if (NH < 16 || NH > 4096 || hpo + NH * 4 > size) return false;   // (dev.58t: 16 hulls at least, was 1: a false one taken)
    int ns = 0, np = 0;
    for (unsigned h = 0; h < NH; ++h) {
        unsigned o = P(((const unsigned*)(d + hpo))[h]);
        if (o + 0x30 > size) return false;
        unsigned n = d[o], nr = *(const unsigned short*)(d + o + 6), so = P(*(const unsigned*)(d + o + 0x10)), ro = P(*(const unsigned*)(d + o + 0x14));
        if (n && (so + n * 48 > size || ro + nr * 32 > size)) return false;
        ns += n;
        for (unsigned s = 0; s < n; ++s) np += d[so + 48 * s + 4];
    }
    if (ns < 100 || np < 1000) return false;
    TlSec* sec = (TlSec*)malloc(sizeof(TlSec) * ns);
    int* hs = (int*)malloc(sizeof(int) * (NH + 1));
    float* pt = (float*)malloc(12 * (size_t)np);
    float (*hb)[4] = (float (*)[4])malloc(16 * NH);
    unsigned* sa = (unsigned*)malloc(4 * (size_t)ns); unsigned* so_ = (unsigned*)malloc(4 * (size_t)ns); int* si = (int*)malloc(4 * (size_t)ns);
    if (!sec || !hs || !pt || !hb || !sa || !so_ || !si) { free(sec); free(hs); free(pt); free(hb); free(sa); free(so_); free(si); return false; }
    int k = 0, q = 0;
    unsigned* ha = (unsigned*)malloc(12 * NH);
    if (!ha) { free(sec); free(hs); free(pt); free(hb); free(sa); free(so_); free(si); return false; }
    for (unsigned h = 0; h < NH; ++h) {
        unsigned o = P(((const unsigned*)(d + hpo))[h]);
        unsigned n = d[o], nr = *(const unsigned short*)(d + o + 6), so = P(*(const unsigned*)(d + o + 0x10)), ro = P(*(const unsigned*)(d + o + 0x14));
        hs[h] = k;
        ha[h] = base + o; ha[NH + h] = base + ro; ha[2 * NH + h] = base + ro + 32 * nr;
        hb[h][0] = hb[h][1] = 1e9f; hb[h][2] = hb[h][3] = -1e9f;
        for (unsigned s = 0; s < n; ++s, ++k) {
            const unsigned char* S = d + so + 48 * s;
            unsigned r0 = *(const unsigned*)S, rn = S[4];
            TlSec& T = sec[k];
            sa[k] = base + so + 48 * s;
            T.p0 = q; T.np = 0;
            T.bb[0] = T.bb[1] = 1e9f; T.bb[2] = T.bb[3] = -1e9f;
            for (int j = 0; j < 3; ++j) { T.fh[j] = ((const unsigned short*)(S + 8))[j]; T.fs[j] = S[0x14 + j]; }
            for (unsigned r = 0; r < rn && r0 + r < nr; ++r) {
                const float* R = (const float*)(d + ro + 32 * (r0 + r));
                float* p = pt + 3 * q++;
                p[0] = (R[0] + R[4]) * 0.5f; p[1] = (R[1] + R[5]) * 0.5f; p[2] = (R[2] + R[6]) * 0.5f;
                if (!(p[0] == p[0]) || fabsf(p[0]) > 1e5f || fabsf(p[2]) > 1e5f) { --q; continue; }
                ++T.np;
                T.bb[0] = fminf(T.bb[0], p[0]); T.bb[1] = fminf(T.bb[1], p[2]); T.bb[2] = fmaxf(T.bb[2], p[0]); T.bb[3] = fmaxf(T.bb[3], p[2]);
            }
            for (int j = 0; j < 2; ++j) { hb[h][j] = fminf(hb[h][j], T.bb[j]); hb[h][2 + j] = fmaxf(hb[h][2 + j], T.bb[2 + j]); }
        }
    }
    hs[NH] = k;
    if (q < 1000 || k < 100) { free(ha); free(sec); free(hs); free(pt); free(hb); free(sa); free(so_); free(si); return false; }   // (dev.58t: real points)
    for (int i = 0; i < k; ++i) { so_[i] = sa[i]; si[i] = i; }   // (sorted for the research's lookups)
    for (int i = 1; i < k; ++i) { unsigned a = so_[i]; int b = si[i], j = i; for (; j > 0 && so_[j - 1] > a; --j) { so_[j] = so_[j - 1]; si[j] = si[j - 1]; } so_[j] = a; si[j] = b; }
    g_tlHullAddr = ha; g_tlRungLo = ha + NH; g_tlRungHi = ha + 2 * NH;
    g_tlSecAddr = sa; g_tlSorted = so_; g_tlSortedIdx = si; g_tlBase = base; g_tlSize = size;
    g_tlSec = sec; g_tlHullSec = hs; g_tlPt = pt; g_tlHullBB = hb; g_tlNH = (int)NH; g_tlNS = k; g_tlNP = q;
    return true;
}
static int TlTry(const unsigned char* p, unsigned char* buf, unsigned bufN)   // (SEH: memory that may go)
{
    __try {
        unsigned size = *(const unsigned*)(p + 4);
        if (size < 0x10000 || size > bufN) return 0;
        memcpy(buf, p, size);
        return (int)size;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static DWORD WINAPI TlScan(void*)
{
    DWORD t0 = GetTickCount();
    const unsigned bufN = 16u << 20;
    unsigned char* buf = (unsigned char*)VirtualAlloc(0, bufN, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    bool ok = false;
    unsigned at = 0, regions = 0, cand = 0;
    if (buf) {
        MEMORY_BASIC_INFORMATION mi;
        for (unsigned char* a = (unsigned char*)0x10000; !ok && VirtualQuery(a, &mi, sizeof(mi)) == sizeof(mi); a = (unsigned char*)mi.BaseAddress + mi.RegionSize) {
            if ((uintptr_t)mi.BaseAddress + mi.RegionSize <= (uintptr_t)a) break;
            if (mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_WRITECOPY))) continue;
            if ((unsigned char*)mi.BaseAddress == buf || mi.RegionSize < 0x10000) continue;
            ++regions;
            const unsigned char* b = (const unsigned char*)mi.BaseAddress;
            size_t n = mi.RegionSize;
            __try {
                for (size_t o = 0; o + 0x80 <= n && !ok; o += 4) {   // (dev.58r: each 4 bytes, was 16)
                    const unsigned* u = (const unsigned*)(b + o);
                    // version 3, hulls 1..4095, a size from 64 KB to 16 MB that fits the region
                    if ((u[0] & 0xffff) != 3 || (u[0] >> 16) == 0 || (u[0] >> 16) > 4095 || u[1] < 0x10000 || u[1] > bufN || o + u[1] > n) continue;
                    ++cand;
                    unsigned size = (unsigned)TlTry(b + o, buf, bufN);
                    if (size && TlParse(buf, size, (unsigned)(uintptr_t)(b + o))) { ok = true; at = (unsigned)(uintptr_t)(b + o); }
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {}
        }
        VirtualFree(buf, 0, MEM_RELEASE);
    }
    if (ok) Log("traffic lanes: the game's TrafficData at %08x: %d hulls, %d sections, %d points (%u ms, %u regions, %u candidates)", at, g_tlNH, g_tlNS, g_tlNP, GetTickCount() - t0, regions, cand);
    else Log("traffic lanes: TrafficData not found (%u ms, %u regions, %u candidates)", GetTickCount() - t0, regions, cand);
    MemoryBarrier();
    g_tlState = ok ? 2 : 3;
    return 0;
}
static bool TlReady()
{
    // dev.58r: looked for again each 10 s while not found (its first look can come before the world has loaded it)
    static DWORD lastTry; static int tries;
    if (g_tlState == 3 && tries < 60 && GetTickCount() - lastTry > 10000) g_tlState = 0;
    if (g_tlState == 0) { lastTry = GetTickCount(); ++tries; }
    if (g_tlState == 0 && InterlockedCompareExchange(&g_tlState, 1, 0) == 0) {
        HANDLE th = CreateThread(0, 1 << 20, TlScan, 0, 0, 0);
        if (th) CloseHandle(th); else g_tlState = 3;
    }
    return g_tlState == 2;
}
// the lanes round the camera, faint, a notch at each section's middle (its way)
static unsigned char* g_tlHide; static int g_tlHideN;   // dev.58z9: ours not drawn (the connectors of links taken off)
static void TlDrawLanes(const float* cam, float R)
{
    static const float col[3] = { 0.25f, 0.65f, 1.0f };
    for (int h = 0; h < g_tlNH; ++h) {
        const float* b = g_tlHullBB[h];
        if (cam[0] < b[0] - R || cam[0] > b[2] + R || cam[2] < b[1] - R || cam[2] > b[3] + R) continue;
        for (int s = g_tlHullSec[h]; s < g_tlHullSec[h + 1]; ++s) {
            const TlSec& T = g_tlSec[s];
            if (g_tlHide && s < g_tlHideN && g_tlHide[s]) continue;
            if (T.np < 2 || cam[0] < T.bb[0] - R || cam[0] > T.bb[2] + R || cam[2] < T.bb[1] - R || cam[2] > T.bb[3] + R) continue;
            for (int j = 0; j + 1 < T.np; ++j) {
                const float* a = g_tlPt + 3 * (T.p0 + j); const float* c = a + 3;
                float A[3] = { a[0], a[1] + 0.15f, a[2] }, C[3] = { c[0], c[1] + 0.15f, c[2] };
                TvSeg(A, C, col, 0.45f, 0.45f, 1.5f);
            }
            {   // dev.58z11: where a section starts (and ends, with no way on), a point: a short bright post
                static const float cP[3] = { 0.75f, 0.95f, 1.0f };
                const float* a = g_tlPt + 3 * T.p0;
                float A[3] = { a[0], a[1] + 0.1f, a[2] }, B[3] = { a[0], a[1] + 0.7f, a[2] };
                TvSeg(A, B, cP, 0.9f, 0.9f, 5.0f);
                if (T.fh[0] == 0xffff && T.fh[1] == 0xffff && T.fh[2] == 0xffff) {
                    const float* e = g_tlPt + 3 * (T.p0 + T.np - 1);
                    float E0[3] = { e[0], e[1] + 0.1f, e[2] }, E1[3] = { e[0], e[1] + 0.7f, e[2] };
                    TvSeg(E0, E1, cP, 0.9f, 0.9f, 5.0f);
                }
            }
            int m = (T.np - 1) / 2;
            const float* a = g_tlPt + 3 * (T.p0 + m); const float* c = a + 3;
            float dx = c[0] - a[0], dz = c[2] - a[2], l = sqrtf(dx * dx + dz * dz);
            if (l < 0.1f) continue;
            dx /= l; dz /= l;
            float M[3] = { (a[0] + c[0]) * 0.5f, (a[1] + c[1]) * 0.5f + 0.15f, (a[2] + c[2]) * 0.5f };
            for (int sd = -1; sd <= 1; sd += 2) {
                float W[3] = { M[0] - dx * 0.8f + dz * 0.6f * sd, M[1], M[2] - dz * 0.8f - dx * 0.6f * sd };
                TvSeg(W, M, col, 0.6f, 0.6f, 1.5f);
            }
        }
    }
}
// ---- dev.58q: looking for the traffic cars' own lane and chosen turn in the game's memory (a research pass, logged).
// Each section's place in the game's copy (g_tlSecAddr); a scan of its writable memory for words pointing at one; the
// ones pointing at the section a car is seen on (TlCarLane's, the snapshot below), and near each, others pointing at
// that section's next ones (its turns): the same offset for most cars = the field of the turn chosen. Logged: the
// offsets with how many cars, the holders' spacing (a pool's stride), a dump round two of them.
struct TlSnap { int k; float p[3], tol; };   // (dev.58s: tol, m: 2 + its speed x 1.5 s, the scan's time)
static TlSnap g_tlSnap[64];
static volatile LONG g_tlSnapN, g_tlResRuns, g_tlResBusy;
static DWORD g_tlResLast;
struct TlHit { unsigned a; int k; };
static int TlHitCmp(const void* x, const void* y) { unsigned a = ((const TlHit*)x)->a, b = ((const TlHit*)y)->a; return a < b ? -1 : a > b; }
static int TlAddrFind(unsigned v, const unsigned* sorted, const int* idx, int n)
{
    int lo = 0, hi = n - 1;
    while (lo <= hi) { int m = (lo + hi) >> 1; if (sorted[m] == v) return idx[m]; if (sorted[m] < v) lo = m + 1; else hi = m - 1; }
    return -1;
}
static int TlScanRegion(const unsigned* b, size_t n, unsigned lo, unsigned hi, TlHit* hits, int nh, int maxH)
{
    __try {
        for (size_t i = 0; i < n && nh < maxH; ++i) {
            unsigned v = b[i];
            if (v < lo || v > hi) continue;
            int k = TlAddrFind(v, g_tlSorted, g_tlSortedIdx, g_tlNS);
            if (k >= 0) { hits[nh].a = (unsigned)(uintptr_t)(b + i); hits[nh].k = k; ++nh; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return nh;
}
static void TlDumpAt(unsigned a)
{
    __try {
        const unsigned* u = (const unsigned*)(uintptr_t)(a - 0x40);
        for (int r = 0; r < 12; ++r) {
            char line[160]; int L = sprintf(line, "  %08x:", a - 0x40 + r * 16);
            for (int c = 0; c < 4; ++c) L += sprintf(line + L, " %08x", u[r * 4 + c]);
            Log("%s", line);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
// dev.58s: the second way. The section pointers found were the game's lists of all sections (in rows, 0x30 apart), not
// the cars'. Now: each car's place in memory (x, y, z floats within 2 m of where we see it), and round each copy
// (-0x800 .. +0x800) its lane by number: u16 hull with u8 / u16 section after it, the two as one u32 (hull | s << 16),
// or a pointer to the section (not in a row of them); the same for its next sections (its turns). The (kind, offset)
// most cars share is the field.
struct TlFind { int kind, d, cars, next; };
static TlFind g_tlFind[2048]; static int g_tlFindN;
static void TlFindAdd(int kind, int d, int next, int car, unsigned char* seen)   // (seen: per entry, which cars counted)
{
    int i = 0; while (i < g_tlFindN && !(g_tlFind[i].kind == kind && g_tlFind[i].d == d && g_tlFind[i].next == next)) ++i;
    if (i == g_tlFindN) { if (g_tlFindN >= 2048) return; g_tlFind[i].kind = kind; g_tlFind[i].d = d; g_tlFind[i].next = next; g_tlFind[i].cars = 0; ++g_tlFindN; memset(seen + i * 64, 0, 64); }
    if (!seen[i * 64 + car]) { seen[i * 64 + car] = 1; ++g_tlFind[i].cars; }
}
static int TlHullOf(int k) { int h = 0; while (h < g_tlNH && g_tlHullSec[h + 1] <= k) ++h; return h; }
static bool TlIsSecPtr(unsigned v) { return v >= g_tlBase && v < g_tlBase + g_tlSize && TlAddrFind(v, g_tlSorted, g_tlSortedIdx, g_tlNS) >= 0; }
// round one copy of car c's place: its lane's numbers (next = 0) and its turns' (next = 1)
static void TlLook(const unsigned char* A, int c, const int* hh, const int* ss, int nk, unsigned char* seen)
{
    __try {
        for (int d = -0x800; d < 0x800; d += 2) {
            const unsigned char* q = A + d;
            unsigned short u0 = *(const unsigned short*)q;
            unsigned u = *(const unsigned*)q;
            for (int j = 0; j < nk; ++j) {
                int next = j > 0;
                if (u0 == hh[j]) {
                    if (q[2] == ss[j]) TlFindAdd(1, d, next, c, seen);                                   // u16 hull, u8 section
                    if (*(const unsigned short*)(q + 2) == ss[j]) TlFindAdd(2, d, next, c, seen);       // u16 hull, u16 section
                }
                if (!(d & 3) && u == g_tlSecAddr[g_tlHullSec[hh[j]] + ss[j]]) {
                    bool row = TlIsSecPtr(*(const unsigned*)(q - 4)) || TlIsSecPtr(*(const unsigned*)(q + 4));
                    if (!row) TlFindAdd(3, d, next, c, seen);                                            // a pointer, alone
                }
                if (!(d & 3) && u == (unsigned)(g_tlHullSec[hh[j]] + ss[j])) TlFindAdd(4, d, next, c, seen);   // a global section number
                // dev.58u: more ways
                if (!(d & 3) && u == g_tlHullAddr[hh[j]]) TlFindAdd(5, d, next, c, seen);                      // a pointer to its hull
                if (u0 == ss[j] && *(const unsigned short*)(q + 2) == hh[j]) TlFindAdd(6, d, next, c, seen);   // u16 section, u16 hull
                if (!(d & 3) && u == (unsigned)hh[j] && *(const unsigned*)(q + 4) == (unsigned)ss[j]) TlFindAdd(7, d, next, c, seen);   // u32 hull, u32 section
                if (!(d & 3) && j == 0 && u >= g_tlRungLo[hh[j]] && u < g_tlRungHi[hh[j]] && !((u - g_tlRungLo[hh[j]]) & 31)) TlFindAdd(8, d, 0, c, seen);   // a pointer to one of its hull's rungs
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static int TlPlaces(const float* b, size_t n, const TlSnap* snap, int nc, float xlo, float xhi, unsigned* at, int* car, int na, int maxA)
{
    __try {
        for (size_t i = 0; i + 2 < n && na < maxA; ++i) {
            float x = b[i];
            if (!(x >= xlo && x <= xhi)) continue;
            for (int c = 0; c < nc; ++c)
                if (fabsf(x - snap[c].p[0]) < snap[c].tol && fabsf(b[i + 2] - snap[c].p[2]) < snap[c].tol && fabsf(b[i + 1] - snap[c].p[1]) < 2.5f) {
                    at[na] = (unsigned)(uintptr_t)(b + i); car[na] = c; ++na; break;
                }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return na;
}
// dev.58x: the fourth way (58v's third found it: the cars' global section numbers, u32, close together in a few
// places, e.g. 7 cars within 0x200 bytes). Here only those: each car's section number (>= 200: small ones are
// everywhere) anywhere in the game's writable memory, the dense windows (0x400 bytes, 3+ different cars), and round
// each number in them the words from -0x40 to +0x7c, each marked: C its own section again, F one of its next sections
// (a turn), S another section; the offsets of the F ones counted over the cars (the field of the turn chosen).
static int TlScanU32(const unsigned* b, size_t n, unsigned rb, const unsigned* want, int nw, unsigned* ma, unsigned char* mc, int nm, int maxM)
{
    __try {
        for (size_t i = 0; i < n && nm < maxM; ++i) {
            unsigned v = b[i];
            if (v < 200 || v >= (unsigned)g_tlNS) continue;
            for (int z = 0; z < nw; ++z) if (v == want[z]) { ma[nm] = rb + (unsigned)(i * 4); mc[nm] = (unsigned char)z; ++nm; break; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return nm;
}
static bool TlIsFwd(int k, unsigned v)
{
    const TlSec& T = g_tlSec[k];
    for (int q = 0; q < 3; ++q) if (T.fh[q] != 0xffff && TlSecOf(T.fh[q], T.fs[q]) == (int)v) return true;
    return false;
}
static void TlAnnotate(unsigned a, int k, int* fwdHist)
{
    __try {
        const unsigned* u = (const unsigned*)(uintptr_t)(a - 0x40);
        char line[900]; int L = 0;
        for (int i = 0; i < 48; ++i) {
            unsigned v = u[i]; int d = i * 4 - 0x40;
            char tag = v == (unsigned)k ? 'C' : (v < (unsigned)g_tlNS && TlIsFwd(k, v)) ? 'F' : (v >= 200 && v < (unsigned)g_tlNS) ? 'S' : ' ';
            if (tag == 'F' && fwdHist) ++fwdHist[i];
            L += sprintf(line + L, "%s%08x%c", (i & 7) ? " " : (i ? " |" : ""), v, tag);
            if ((i & 15) == 15) { Log("traffic research 4:     %+04x: %s", d - 0x3c, line); L = 0; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
// dev.58y: the fifth way, from the game's code (its lane walk, 0x7ca0e0 forward / 0x7ca430 back): a lane cursor is
// { +0 vec4, +0x10 float, +0x14 float (the place along the rungs), +0x18 u32 hull, +0x1c u8 section, +0x1d u8 rung,
// +0x1e u8 }; going on past a section's end it takes the next one by a choice index (0..2) given to it. 58v..58x's
// numbers were index lists (0, 1, 2, ...). Here: each car's (hull, section) as such a cursor anywhere in the game's
// writable memory (u32 hull, its section byte after, a rung byte within the section), the vec4 before it near the car
// (8 m: the cursor's place?); logged per car with the gap to the next car's (a pool's stride) and a dump round two
// (H marks another cursor-like (hull, section) in it, e.g. one ahead, the turn taken).
static bool TlCursorAt(const unsigned char* q)   // (q at the u32 hull)
{
    unsigned h = *(const unsigned*)q;
    if (h >= (unsigned)g_tlNH) return false;
    int k = TlSecOf((int)h, q[4]);
    return k >= 0 && q[5] < g_tlSec[k].np + 1;
}
static void TlDump5(unsigned a)
{
    __try {
        const unsigned* u = (const unsigned*)(uintptr_t)(a - 0x80);
        for (int r = 0; r < 24; ++r) {
            char line[200]; int L = sprintf(line, "traffic research 5:     %+04x:", r * 16 - 0x80);
            for (int c = 0; c < 4; ++c) {
                const unsigned char* q = (const unsigned char*)(u + r * 4 + c);
                L += sprintf(line + L, " %08x%c", u[r * 4 + c], TlCursorAt(q) ? 'H' : ' ');
            }
            Log("%s", line);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
struct TlCur { unsigned a; int c; float d; };
static int TlScanCur(const unsigned* b, size_t n, unsigned rb, const TlSnap* snap, const int* hh, const int* ss, int nc, TlCur* out, int no, int maxO)
{
    __try {
        for (size_t i = 6; i + 2 < n && no < maxO; ++i) {
            unsigned v = b[i];
            if (v >= (unsigned)g_tlNH) continue;
            const unsigned char* q = (const unsigned char*)(b + i);
            for (int c = 0; c < nc; ++c) {
                if ((int)v != hh[c] || q[4] != ss[c]) continue;
                int k = snap[c].k;
                if (q[5] > g_tlSec[k].np) continue;
                const float* p = (const float*)(b + i - 6);
                float dx = p[0] - snap[c].p[0], dy = p[1] - snap[c].p[1], dz = p[2] - snap[c].p[2];
                float d = sqrtf(dx * dx + dy * dy + dz * dz);
                if (!(d < 1e6f)) d = 1e6f;
                out[no].a = rb + (unsigned)(i * 4); out[no].c = c; out[no].d = d; ++no;
                break;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return no;
}
// dev.58z: the sixth way, straight from the game's code: its traffic manager (the pointer at 0x10edae8; at +0x697fc /
// +0x69800 its TrafficData) keeps 256 vehicle slots, 0x80 bytes each at +0x1bf80 (+0 u16 hull, +2 u8 section, +0x54
// flags: bit 0 in use) and their places, 0x40 each at +0x23f80 (a vec4 first). Logged per slot in use: its place,
// its lane, the nearest car we see and its lane (TlCarLane's), and the slot's bytes with each (u16 hull, u8 section)
// in it marked: F one of its section's next ones (a turn), L its own; the F offsets counted.
static const unsigned kTmGlobal = 0x10edae8, kTmData = 0x697fc, kTmSlots = 0x1bf80, kTmPlaces = 0x23f80;
static int TlPairAt(const unsigned char* q) { unsigned h = *(const unsigned short*)q; return h < (unsigned)g_tlNH ? TlSecOf((int)h, q[2]) : -1; }
static int TlSlots(unsigned char* M, const TlSnap* snap, int nc, bool verbose)   // (the score: slots in use near a car we see)
{
    DWORD t0 = GetTickCount();
    int fHist[0x80] = {}, bHist[0x80] = {}, used = 0, agree = 0, nearN = 0;
    __try {
        int shown = verbose ? 0 : 1 << 30;
        for (int i = 0; i < 256; ++i) {
            const unsigned char* R = M + kTmSlots + i * 0x80;
            if (!(R[0x54] & 1)) continue;
            ++used;
            const float* P = (const float*)(M + kTmPlaces + i * 0x40);
            int k = TlPairAt(R);
            int bc = -1; float bd = 1e9f;
            for (int c = 0; c < nc; ++c) {
                float dx = P[0] - snap[c].p[0], dy = P[1] - snap[c].p[1], dz = P[2] - snap[c].p[2];
                float d = dx * dx + dy * dy + dz * dz; if (d < bd) { bd = d; bc = c; }
            }
            bd = sqrtf(bd);
            bool isNear = bc >= 0 && bd < 6;
            if (isNear) { ++nearN; if (snap[bc].k == k) ++agree; }
            char marks[0x80]; memset(marks, ' ', sizeof(marks));
            if (k >= 0) {
                const TlSec& T = g_tlSec[k];
                for (int o = 0; o + 3 <= 0x80; ++o) {
                    int kk = TlPairAt(R + o); if (kk < 0) continue;
                    char m = 0;
                    if (kk == k) m = 'L';
                    for (int q = 0; q < 3 && !m; ++q) if (T.fh[q] != 0xffff && TlSecOf(T.fh[q], T.fs[q]) == kk) m = 'F';
                    if (!m) continue;
                    marks[o] = m;
                    if (o && m == 'F') ++fHist[o];
                    if (o && m == 'B') ++bHist[o];
                }
            }
            if (shown < 24) {
                const TlSec* T = k >= 0 ? &g_tlSec[k] : 0;
                int f[3] = { -1, -1, -1 };
                if (T) for (int z = 0; z < 3; ++z) f[z] = T->fh[z] != 0xffff ? TlSecOf(T->fh[z], T->fs[z]) : -1;
                Log("traffic research 6:   slot %d at %.1f %.1f %.1f: lane %d (hull %d section %d; next %d %d %d); nearest seen car %.1f m, its lane %d",
                    i, P[0], P[1], P[2], k, *(const unsigned short*)R, R[2], f[0], f[1], f[2], bd, bc >= 0 ? snap[bc].k : -1);
                for (int r = 0; r < 4; ++r) {
                    char line[300]; int L = sprintf(line, "traffic research 6:     +%02x:", r * 32);
                    for (int b = 0; b < 32; ++b) L += sprintf(line + L, "%s%02x%c", (b & 3) ? "" : " ", R[r * 32 + b], marks[r * 32 + b]);
                    Log("%s", line);
                }
                ++shown;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { if (verbose) Log("traffic research 6: the manager not readable"); return 0; }
    if (!verbose) return nearN;
    char line[700]; int L = sprintf(line, "traffic research 6: %d slots in use, %d near a car we see, %d of them on the same lane; F by offset:", used, nearN, agree);
    for (int o = 0; o < 0x80; ++o) if (fHist[o]) L += sprintf(line + L, " +%x:%d", o, fHist[o]);
    L += sprintf(line + L, "; B:");
    for (int o = 0; o < 0x80; ++o) if (bHist[o]) L += sprintf(line + L, " +%x:%d", o, bHist[o]);
    Log("%s (%u ms)", line, GetTickCount() - t0);
    return nearN;
}
static unsigned g_tmMgr;   // (dev.58z3) the game's traffic manager, once found
// dev.58z2: the pointer at 0x10edae8 was not it (another object). The manager found by what it holds: at +0x697fc a
// handle P and at +0x69800 an offset O with [P + 0x28] + O = the TrafficData we found (its code reads the hulls so).
static int TlMgrScan(const unsigned* b, size_t n, unsigned rb, unsigned* out, int no)
{
    __try {
        for (size_t i = 0; i + 1 < n && no < 16; ++i) {
            unsigned P = b[i], O = b[i + 1];
            if (P < 0x10000 || P >= 0x7fff0000 || (P & 3) || O >= g_tlSize + 0x100000) continue;
            unsigned v;
            __try { v = *(const unsigned*)(uintptr_t)(P + 0x28); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
            if (v + O != g_tlBase) continue;
            unsigned M = rb + (unsigned)(i * 4) - kTmData;
            out[no++] = M;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return no;
}
static DWORD WINAPI TlResearch(void*)
{
    DWORD t0 = GetTickCount();
    int nc = g_tlSnapN; if (nc > 64) nc = 64;
    TlSnap snap[64]; memcpy(snap, g_tlSnap, sizeof(TlSnap) * nc);
    unsigned& s_M = g_tmMgr;   // (found once: kept)
    if (!s_M) {
        unsigned cand[16]; int no = 0;
        MEMORY_BASIC_INFORMATION mi;
        void* myStack = 0; if (VirtualQuery(snap, &mi, sizeof(mi)) == sizeof(mi)) myStack = mi.AllocationBase;
        for (unsigned char* a = (unsigned char*)0x10000; VirtualQuery(a, &mi, sizeof(mi)) == sizeof(mi); a = (unsigned char*)mi.BaseAddress + mi.RegionSize) {
            if ((uintptr_t)mi.BaseAddress + mi.RegionSize <= (uintptr_t)a) break;
            if (mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & (PAGE_READWRITE | PAGE_WRITECOPY))) continue;
            if (mi.AllocationBase == myStack) continue;
            no = TlMgrScan((const unsigned*)mi.BaseAddress, mi.RegionSize / 4, (unsigned)(uintptr_t)mi.BaseAddress, cand, no);
        }
        int best = -1, bs = -1;
        for (int i = 0; i < no; ++i) {
            int sc = TlSlots((unsigned char*)(uintptr_t)cand[i], snap, nc, false);
            Log("traffic research 6: a manager? %08x: %d slots near a car we see", cand[i], sc);
            if (sc > bs) { bs = sc; best = i; }
        }
        Log("traffic research 6: %d candidates (%u ms)", no, GetTickCount() - t0);
        if (best >= 0 && bs > 0) s_M = cand[best];
    }
    if (s_M) { Log("traffic research 6: the manager at %08x", s_M); if (g_tlResRuns <= 2) TlSlots((unsigned char*)(uintptr_t)s_M, snap, nc, true); }
    g_tlResLast = GetTickCount();
    g_tlResBusy = 0;
    return 0;
}
static void TlResearchMaybe(int nSnap)
{
    g_tlSnapN = nSnap;
    if (g_tlResRuns >= 20 || g_tmMgr || nSnap < 4 || g_tlResBusy || !g_tlSecAddr || GetTickCount() - g_tlResLast < 15000) return;
    g_tlResBusy = 1; ++g_tlResRuns;
    HANDLE th = CreateThread(0, 1 << 20, TlResearch, 0, 0, 0);
    if (th) CloseHandle(th); else g_tlResBusy = 0;
}

// a car's lane: the nearest piece within 2.5 m going its way (z its forward); out: the section, the point's index, its
// share along that piece, the point on it
static int TlCarLane(const float* p, const float* fz, int* seg, float* tt)
{
    int best = -1; float bd = 2.5f * 2.5f;
    float fl = sqrtf(fz[0] * fz[0] + fz[2] * fz[2]);
    if (fl < 1e-3f) return -1;
    for (int h = 0; h < g_tlNH; ++h) {
        const float* b = g_tlHullBB[h];
        if (p[0] < b[0] - 3 || p[0] > b[2] + 3 || p[2] < b[1] - 3 || p[2] > b[3] + 3) continue;
        for (int s = g_tlHullSec[h]; s < g_tlHullSec[h + 1]; ++s) {
            const TlSec& T = g_tlSec[s];
            if (p[0] < T.bb[0] - 3 || p[0] > T.bb[2] + 3 || p[2] < T.bb[1] - 3 || p[2] > T.bb[3] + 3) continue;
            for (int j = 0; j + 1 < T.np; ++j) {
                const float* a = g_tlPt + 3 * (T.p0 + j); const float* c = a + 3;
                float dx = c[0] - a[0], dz = c[2] - a[2], l2 = dx * dx + dz * dz;
                if (l2 < 1e-4f || fabsf(p[1] - a[1]) > 3.0f) continue;
                if ((dx * fz[0] + dz * fz[2]) / (sqrtf(l2) * fl) < 0.6f) continue;   // (its way)
                float t = ((p[0] - a[0]) * dx + (p[2] - a[2]) * dz) / l2;
                t = t < 0 ? 0 : t > 1 ? 1 : t;
                float ex = a[0] + dx * t - p[0], ez = a[2] + dz * t - p[2], d2 = ex * ex + ez * ez;
                if (d2 < bd) { bd = d2; best = s; *seg = j; *tt = t; }
            }
        }
    }
    return best;
}
// dev.58z3: a car's own route, from the game's traffic manager: the slot in use nearest p (within 5 m); its +0 u16 hull,
// +2 u8 section (the lane it is on), from +8 up to 5 next ones as u32 (u8 -, u8 section, u16 hull; 0x7fffffff ends):
// the turns it has chosen. Out: the sections, its own first; -1 with no slot there.
// dev.58z4: a moving car's slot place lags it (they were found only standing: the routes blinked), so: the slot it had
// kept while in use within 30 m; else one within 30 m on its lane (its own or a listed section = s, the one we see it
// on), else the nearest within 6 m. *slot: in, the one it had (-1 none); out, the one now.
static int TmRouteSecs(const unsigned char* R, int* ks, int maxK)
{
    int k = TlPairAt(R);
    if (k < 0) return 0;
    int n = 0; ks[n++] = k;
    for (int q = 0; q < 5 && n < maxK; ++q) {
        unsigned e = *(const unsigned*)(R + 8 + 4 * q);
        if (e == 0x7fffffff) break;
        int kk = (e >> 16) < (unsigned)g_tlNH ? TlSecOf((int)(e >> 16), (e >> 8) & 0xff) : -1;
        if (kk < 0) break;
        ks[n++] = kk;
    }
    return n;
}
static int TmRoute(const float* p, int s, int* slot, int* ks, int maxK)
{
    if (!g_tmMgr) return -1;
    int n = -1;
    __try {
        const unsigned char* M = (const unsigned char*)(uintptr_t)g_tmMgr;
        int bi = -1;
        if (*slot >= 0 && *slot < 256) {
            const unsigned char* R = M + kTmSlots + *slot * 0x80;
            const float* P = (const float*)(M + kTmPlaces + *slot * 0x40);
            if ((R[0x54] & 1) && Dist2(P, p) < 30.0f * 30.0f && TlPairAt(R) >= 0) bi = *slot;
        }
        if (bi < 0) {
            float bOn = 30.0f * 30.0f, bAny = 6.0f * 6.0f; int iOn = -1, iAny = -1;
            for (int i = 0; i < 256; ++i) {
                const unsigned char* R = M + kTmSlots + i * 0x80;
                if (!(R[0x54] & 1)) continue;
                const float* P = (const float*)(M + kTmPlaces + i * 0x40);
                float d = Dist2(P, p);
                if (d >= bOn && d >= bAny) continue;
                if (d < bAny) { bAny = d; iAny = i; }
                if (s >= 0 && d < bOn) {
                    int rk[6], rn = TmRouteSecs(R, rk, 6); bool on = false;
                    for (int q = 0; q < rn; ++q) on |= rk[q] == s;
                    if (on) { bOn = d; iOn = i; }
                }
            }
            bi = iOn >= 0 ? iOn : iAny;
        }
        *slot = bi;
        if (bi < 0) return -1;
        const unsigned char* R = M + kTmSlots + bi * 0x80;
        n = TmRouteSecs(R, ks, maxK);
        if (n <= 0) n = -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_tmMgr = 0; return -1; }
    return n;
}
// along one section from point j at share t (all of it from 0), up to `left` metres; out: what is left
static float TlAlong(int s, int j, float t, float left, const float* col, float al, float w)
{
    const TlSec& T = g_tlSec[s];
    for (; j + 1 < T.np && left > 0; ++j, t = 0) {
        const float* a = g_tlPt + 3 * (T.p0 + j); const float* c = a + 3;
        float A[3] = { a[0] + (c[0] - a[0]) * t, a[1] + (c[1] - a[1]) * t + 0.3f, a[2] + (c[2] - a[2]) * t };
        float C[3] = { c[0], c[1] + 0.3f, c[2] };
        float l = sqrtf(Dist2(A, C));
        if (l > left) { float k = left / l; for (int q = 0; q < 3; ++q) C[q] = A[q] + (C[q] - A[q]) * k; }
        TvSeg(A, C, col, al, al, w);
        left -= l;
    }
    return left;
}
// ---- dev.58z5: the car under the aim (nearest the screen centre, 200 m): its route bright (yellow, thick), the one it
// would take after a change (magenta: at its first junction with more than one way on, the next way after the one it
// chose), the others dimmed. N (with the traffic paths on): that change written into its slot (the game's traffic
// manager: the route entries from that junction on); a second later the slot read again: kept or changed, logged.
static volatile LONG g_tvReroute;   // (Keys: N)
struct TvCheck { int slot, idx; unsigned want; DWORD at; };
static TvCheck g_tvCheck;
static int TlFirstFwd(int k) { const TlSec& T = g_tlSec[k]; for (int q = 0; q < 3; ++q) if (T.fh[q] != 0xffff) { int n = TlSecOf(T.fh[q], T.fs[q]); if (n >= 0) return n; } return -1; }
// the length along a section from point j at share t, taken off `left` (TlAlong without drawing)
static float TlLen(int s, int j, float t, float left)
{
    const TlSec& T = g_tlSec[s];
    for (; j + 1 < T.np && left > 0; ++j, t = 0) {
        const float* a = g_tlPt + 3 * (T.p0 + j); const float* c = a + 3;
        float A[3] = { a[0] + (c[0] - a[0]) * t, a[1] + (c[1] - a[1]) * t, a[2] + (c[2] - a[2]) * t };
        left -= sqrtf(Dist2(A, c));
    }
    return left;
}
// the alternative: at ks[q] (the first with 2+ ways on and its next listed), the way after ks[q + 1]; -1 none
static int TlAltAt(const int* ks, int nk, int* qOut)
{
    for (int q = 0; q + 1 < nk; ++q) {
        const TlSec& T = g_tlSec[ks[q]];
        int nx[3], nb = 0, cur = -1;
        for (int z = 0; z < 3; ++z) if (T.fh[z] != 0xffff) { int n = TlSecOf(T.fh[z], T.fs[z]); if (n >= 0) { if (n == ks[q + 1]) cur = nb; nx[nb++] = n; } }
        if (nb < 2 || cur < 0) continue;
        *qOut = q;
        return nx[(cur + 1) % nb];
    }
    return -1;
}
static unsigned TlEntry(int k, unsigned keep) { int h = TlHullOf(k); return (keep & 0xff) | ((unsigned)(k - g_tlHullSec[h]) << 8) | ((unsigned)h << 16); }
// dev.58z14: a route entry's byte 0: the way (0..2) of the section before it that leads to it? Seen in the game's own
// routes (TcFrame); once they say so (90 %+ of 200 pairs), the routes written by us carry it (g_tlB0Way).
static int g_tlB0Way = -1;   // -1 not known yet, 0 no, 1 yes
static int TlWayTo(int from, int to) { if (from < 0 || to < 0) return -1; const TlSec& T = g_tlSec[from]; for (int z = 0; z < 3; ++z) if (T.fh[z] != 0xffff && TlSecOf(T.fh[z], T.fs[z]) == to) return z; return -1; }
static unsigned TlEntryFrom(int prev, int k, unsigned keep) { int z = g_tlB0Way == 1 ? TlWayTo(prev, k) : -1; return TlEntry(k, z >= 0 ? (unsigned)z : keep); }
// written: the entries from q on = alt, then its first ways on, as many as there were (5 at most)
static void TmReroute(int slot, const int* ks, int nk, int q, int alt)
{
    __try {
        unsigned char* R = (unsigned char*)(uintptr_t)g_tmMgr + kTmSlots + slot * 0x80;
        unsigned* E = (unsigned*)(R + 8);
        int n = nk - 1; if (n > 5) n = 5;
        int k = alt, pk = ks[q];
        unsigned first = 0;
        for (int i = q; i < n; ++i) {
            unsigned e = k >= 0 ? TlEntryFrom(pk, k, E[i]) : 0x7fffffff;
            pk = k;
            if (i == q) first = e;
            E[i] = e;
            if (k >= 0) k = TlFirstFwd(k);
        }
        g_tvCheck.slot = slot; g_tvCheck.idx = q; g_tvCheck.want = first; g_tvCheck.at = GetTickCount();
        Log("traffic reroute: slot %d, at section %d it had chosen %d; now %d (entry %d = %08x)", slot, ks[q], ks[q + 1], alt, q, first);
        sprintf(g_lampMsg, "traffic: the car's turn at section %d changed: %d (was %d)", ks[q], alt, ks[q + 1]);
    } __except (EXCEPTION_EXECUTE_HANDLER) { Log("traffic reroute: the slot not writable"); }
}
static void TmCheck()
{
    if (!g_tvCheck.at || GetTickCount() - g_tvCheck.at < 1000) return;
    __try {
        const unsigned char* R = (const unsigned char*)(uintptr_t)g_tmMgr + kTmSlots + g_tvCheck.slot * 0x80;
        unsigned now = *(const unsigned*)(R + 8 + 4 * g_tvCheck.idx);
        Log("traffic reroute: a second later slot %d is on section %d, its entry %d %08x: %s", g_tvCheck.slot, TlPairAt(R), g_tvCheck.idx, now,
            now == g_tvCheck.want ? "kept" : "changed (taken, the list moved on, or overwritten: see the route drawn)");
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    g_tvCheck.at = 0;
}
// on from there along the lanes, every way at the turns, up to `left` metres
static void TlRoute(int s, int j, float t, float left, const float* col, int depth)
{
    if (s < 0 || depth > 6 || left <= 0) return;
    const TlSec& T = g_tlSec[s];
    float al = depth == 0 ? 0.95f : 0.8f;
    for (; j + 1 < T.np && left > 0; ++j, t = 0) {
        const float* a = g_tlPt + 3 * (T.p0 + j); const float* c = a + 3;
        float A[3] = { a[0] + (c[0] - a[0]) * t, a[1] + (c[1] - a[1]) * t + 0.3f, a[2] + (c[2] - a[2]) * t };
        float C[3] = { c[0], c[1] + 0.3f, c[2] };
        float l = sqrtf(Dist2(A, C));
        if (l > left) { float k = left / l; for (int q = 0; q < 3; ++q) C[q] = A[q] + (C[q] - A[q]) * k; }
        TvSeg(A, C, col, al, al, 4.0f);
        left -= l;
    }
    if (left <= 0) return;
    int nb = 0, nx[3];
    for (int q = 0; q < 3; ++q) if (T.fh[q] != 0xffff) { int n = TlSecOf(T.fh[q], T.fs[q]); if (n >= 0) nx[nb++] = n; }
    for (int q = 0; q < nb; ++q) TlRoute(nx[q], 0, 0, left, col, depth + 1);
}

// ---- dev.58z6: routes by points and new links between lanes (the traffic paths on).
// G: aimed at a car, it is picked (an orange mast); then aimed at a road, G again: its way there by the lanes (shortest,
// Dijkstra over the sections' next links, by length) given to it, the game's route entries kept filled from it as it
// goes (5 ahead), green with a mast at the end; done there. Ctrl+G: all such cars let go.
// M: aimed at a lane's end, it is picked (orange); then at another lane's start, M again: a link from the one to the
// other (dev.58z7: a curved lane of its own, below); kept in NewLook_traffic_links.txt (hull section > hull section),
// put in again each start. Ctrl+M: the pick dropped, else the last link taken off; Del (or RMB in the editor): the
// link under the aim taken off (red).
// dev.58z7: the traffic editor, Ctrl+T: the traffic paths on, the lanes shown, LMB = M, RMB = Del, Ctrl+Z = Ctrl+M.
static volatile LONG g_tcKey;   // (Keys: 1 G, 2 Ctrl+G, 3 M, 4 Ctrl+M, 5 Del)
static float* g_tlLen;          // per section: its length (m)
static float TlSecLen(int k)
{
    if (!g_tlLen) {
        g_tlLen = (float*)malloc(4 * (size_t)g_tlNS);
        if (!g_tlLen) return 10.0f;
        for (int i = 0; i < g_tlNS; ++i) {
            const TlSec& T = g_tlSec[i]; float l = 0;
            for (int j = 0; j + 1 < T.np; ++j) l += sqrtf(Dist2(g_tlPt + 3 * (T.p0 + j), g_tlPt + 3 * (T.p0 + j + 1)));
            g_tlLen[i] = l > 0.5f ? l : 0.5f;
        }
    }
    return g_tlLen[k];
}
// the lane point under the aim (the screen centre's ray, 250 m): which = 0 any point, 1 a section's last, 2 its first
static int TlAimPick(int which, int* jOut)
{
    float d[3]; CamRay(0.5f, 0.5f, d);
    const float* E = g_cam[3];
    int best = -1, bj = 0; float bs = 1e9f;
    for (int h = 0; h < g_tlNH; ++h) {
        const float* b = g_tlHullBB[h];
        if (E[0] < b[0] - 250 || E[0] > b[2] + 250 || E[2] < b[1] - 250 || E[2] > b[3] + 250) continue;
        for (int s = g_tlHullSec[h]; s < g_tlHullSec[h + 1]; ++s) {
            const TlSec& T = g_tlSec[s];
            if (T.np < 2) continue;
            int j0 = which == 1 ? T.np - 1 : 0, j1 = which == 2 ? 0 : T.np - 1;
            for (int j = j0; j <= j1; ++j) {
                const float* p = g_tlPt + 3 * (T.p0 + j);
                float r[3] = { p[0] - E[0], p[1] - E[1], p[2] - E[2] };
                float t = r[0] * d[0] + r[1] * d[1] + r[2] * d[2];
                if (t < 2 || t > 250) continue;
                float e2 = r[0] * r[0] + r[1] * r[1] + r[2] * r[2] - t * t, e = sqrtf(e2 > 0 ? e2 : 0);
                float sc = e / t;   // (its angle off the aim)
                if (e < 3.0f + 0.03f * t && sc < bs) { bs = sc; best = s; bj = j; }
            }
        }
    }
    if (jOut) *jOut = bj;
    return best;
}
// links (dev.58z7: each a lane of its own, a curve, not a straight jump): the connectors are the sections of one hull
// of ours, put in place of an empty one (164 of the game's hulls have no sections; the highest one is taken, its
// number stays the same, so the game's tables per hull fit): 0x30 bytes of hull (counts: sections, 1 neighbour,
// rungs; the rest 0), the sections (48 bytes each, A's copied: its +0x1a / +0x24 / +0x25 kept; first rung, count,
// next = B, back = A, length), the rungs (32 bytes: left, right; a Bezier from A's end along its way to B's start
// along its), their running lengths, one neighbour entry (none). Rebuilt in a new block at each change (the old one
// kept: cars may be on it), the hull's pointer swapped; A's next way z = the connector. Ours (g_tlSec ...) parsed
// again from the game's copy with the block appended. Taken off: A's way back to none; its connector stays till the
// next start (cars on it), not saved.
struct TlLink { int ha, sa, hb, sb, z, conn, zb; bool dead, built; };   // (dev.58z15: zb, B's way back to the connector)
static int g_tcN;                 // (the cars on their way, below)
static int g_tcSel = -1;          // the picked car's slot
static TlLink g_tlLink[64]; static int g_tlLinkN;
static bool g_tlLinksLoaded;
static int g_tlLinkA = -1;        // the picked lane end (a section, ours)
static int g_tlConnHull = -1;     // the hull of ours (an empty one of the game's)
static unsigned g_tlConnBlock;    // the block now in use (the game's memory)
static unsigned g_tlRealSize;     // the TrafficData's own size
static bool OurWindowActive();
static bool TlPokeU32(unsigned a, unsigned v)
{
    DWORD old = 0; bool prot = VirtualProtect((void*)(uintptr_t)a, 4, PAGE_READWRITE, &old) != 0;
    bool ok = false;
    __try { *(unsigned*)(uintptr_t)a = v; ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (prot) { DWORD o2; VirtualProtect((void*)(uintptr_t)a, 4, old, &o2); }
    return ok;
}
static bool TlWriteNextHS(int a, int z, int hb, int sb)   // a's next way z = (hb, sb) (hb < 0: none) in the game's copy
{
    if (!g_tlSecAddr || a < 0) return false;
    unsigned char* S = (unsigned char*)(uintptr_t)g_tlSecAddr[a];
    unsigned short hv = hb < 0 ? 0xffff : (unsigned short)hb; unsigned char sv = hb < 0 ? 0xff : (unsigned char)sb;
    DWORD old = 0; bool prot = VirtualProtect(S, 0x30, PAGE_READWRITE, &old) != 0;
    bool ok = false;
    __try { ((unsigned short*)(S + 8))[z] = hv; S[0x14 + z] = sv; ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (prot) { DWORD o2; VirtualProtect(S, 0x30, old, &o2); }
    if (ok) { g_tlSec[a].fh[z] = hv; g_tlSec[a].fs[z] = sv; }
    return ok;
}
static bool TlReadRung(int k, int j, float* R)   // section k's rung j (from its end when j < 0), 8 floats, the game's
{
    __try {
        int h = TlHullOf(k), s = k - g_tlHullSec[h];
        const unsigned char* H = (const unsigned char*)(uintptr_t)g_tlHullAddr[h];
        const unsigned char* S = *(const unsigned char* const*)(H + 0x10) + 48 * s;
        int r0 = *(const int*)S, n = S[4];
        if (j < 0) j += n;
        if (j < 0 || j >= n) return false;
        memcpy(R, *(const unsigned char* const*)(H + 0x14) + 32 * (r0 + j), 32);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// one connector's rungs: A's end to B's start; out: the count (<= 32)
// dev.58z22: a test: the odd links dense (a rung each 1.5 m, up to 24), the even ones as before (6 m, up to 12); the
// game's own 90 deg turns are driven at 15..25 km/h, ours (twice their radius) the same: is it the angle per rung?
static int TlConnRungs(int a, int b, float (*out)[8], bool dense)
{
    float A1[8], A0[8], B0[8], B1[8];
    if (!TlReadRung(a, -1, A1) || !TlReadRung(a, -2, A0) || !TlReadRung(b, 0, B0) || !TlReadRung(b, 1, B1)) return 0;
    float P0[3], P3[3], T0[3], T3[3], s0[3];
    for (int j = 0; j < 3; ++j) {
        P0[j] = (A1[j] + A1[4 + j]) * 0.5f; P3[j] = (B0[j] + B0[4 + j]) * 0.5f;
        T0[j] = P0[j] - (A0[j] + A0[4 + j]) * 0.5f; T3[j] = (B1[j] + B1[4 + j]) * 0.5f - P3[j];
        s0[j] = A1[j] - A1[4 + j];
    }
    float l0 = sqrtf(T0[0] * T0[0] + T0[2] * T0[2]) + 1e-6f, l3 = sqrtf(T3[0] * T3[0] + T3[2] * T3[2]) + 1e-6f;
    for (int j = 0; j < 3; j += 2) { T0[j] /= l0; T3[j] /= l3; }
    T0[1] = T3[1] = 0;
    float L = sqrtf(Dist2(P0, P3));
    float wA = sqrtf(s0[0] * s0[0] + s0[2] * s0[2]) * 0.5f;
    float sB[3] = { B0[0] - B0[4], 0, B0[2] - B0[6] }, wB = sqrtf(sB[0] * sB[0] + sB[2] * sB[2]) * 0.5f;
    float side = (T0[2] * s0[0] - T0[0] * s0[2]) >= 0 ? 1.0f : -1.0f;   // (which side "left" is: as A's)
    float P1[3], P2[3];
    for (int j = 0; j < 3; ++j) { P1[j] = P0[j] + T0[j] * L * 0.45f; P2[j] = P3[j] - T3[j] * L * 0.45f; }
    P1[1] = P0[1]; P2[1] = P3[1];
    int n = dense ? (int)(L / 1.5f) + 2 : (int)(L / 6.0f) + 2; if (n < 3) n = 3; if (n > (dense ? 24 : 12)) n = dense ? 24 : 12;   // (dev.58z18: rougher, was each 2.5 m, 4..32: the cars slowed on them)
    for (int i = 0; i < n; ++i) {
        float t = (float)i / (n - 1), u = 1 - t;
        float b0 = u * u * u, b1 = 3 * u * u * t, b2 = 3 * u * t * t, b3 = t * t * t;
        float d0 = -3 * u * u, d1 = 3 * u * u - 6 * u * t, d2 = 6 * u * t - 3 * t * t, d3 = 3 * t * t;
        float M[3], D[3];
        for (int j = 0; j < 3; ++j) { M[j] = b0 * P0[j] + b1 * P1[j] + b2 * P2[j] + b3 * P3[j]; D[j] = d0 * P0[j] + d1 * P1[j] + d2 * P2[j] + d3 * P3[j]; }
        float dl = sqrtf(D[0] * D[0] + D[2] * D[2]) + 1e-6f;
        float nx = D[2] / dl * side, nz = -D[0] / dl * side, w = wA + (wB - wA) * t;
        float* R = out[i];
        R[0] = M[0] + nx * w; R[1] = M[1]; R[2] = M[2] + nz * w; R[3] = A1[3];
        R[4] = M[0] - nx * w; R[5] = M[1]; R[6] = M[2] - nz * w; R[7] = A1[7];
    }
    return n;
}
static unsigned TlHullArray() { __try { return *(const unsigned*)(uintptr_t)(g_tlBase + 0xc); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static bool TlCopyReal(unsigned char* buf, unsigned n) { __try { memcpy(buf, (const void*)(uintptr_t)g_tlBase, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
// dev.58z8: the connectors in A's own hull (in a hull of their own the cars were taken off the road on them: its
// spans, its junctions ... none). Per hull with links: a block of ours: its 0x40 bytes (counts: sections + ours, rungs
// + ours), its sections (the game's copied, then ours; A's next way z = its connector here), its rungs and running
// lengths (the game's, then ours); its other pointers the game's own. The hull's pointer in the list swapped (the old
// block kept: cars may be on it). A link taken off: A's way none at once, its connector kept while a car is on it or
// has it in its route, then gone (looked at each 2 s).
struct TlOrigHull { unsigned addr; int ns, nr; };
static TlOrigHull* g_tlOrig;      // per hull: the game's own (0 addr: not seen yet)
static bool TlReadOrig(int h)
{
    if (!g_tlOrig) { g_tlOrig = (TlOrigHull*)calloc(g_tlNH, sizeof(TlOrigHull)); if (!g_tlOrig) return false; }
    if (g_tlOrig[h].addr) return true;
    __try {
        unsigned hpa = *(const unsigned*)(uintptr_t)(g_tlBase + 0xc);
        const unsigned char* H = *(const unsigned char* const*)(uintptr_t)(hpa + 4 * h);
        g_tlOrig[h].addr = (unsigned)(uintptr_t)H; g_tlOrig[h].ns = H[0]; g_tlOrig[h].nr = *(const unsigned short*)(H + 6);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return g_tlOrig[h].addr != 0;
}
static int TlLinkSec(int i)   // a link's connector, ours (-1 none)
{
    const TlLink& L = g_tlLink[i];
    if (!L.built || !g_tlOrig || !g_tlOrig[L.ha].addr) return -1;
    return TlSecOf(L.ha, g_tlOrig[L.ha].ns + L.conn);
}
static bool TlIsConn(int k) { int h = TlHullOf(k); return g_tlOrig && g_tlOrig[h].addr && k - g_tlHullSec[h] >= g_tlOrig[h].ns; }
struct TlHullPlan { int h, m, nr; int li[64], r0[64], rn[64]; float rung[512][8]; };
static TlHullPlan g_tlPlan[16];
static unsigned TlHullLay(const TlHullPlan& P, unsigned* oSec, unsigned* oRung, unsigned* oCum)
{
    const TlOrigHull& O = g_tlOrig[P.h];
    *oSec = 0x40; *oRung = (*oSec + 48 * (O.ns + P.m) + 15) & ~15u; *oCum = *oRung + 32 * (O.nr + P.nr);
    return (*oCum + 4 * (O.nr + P.nr) + 15) & ~15u;
}
static bool TlHullFill(unsigned char* blk, unsigned addr, const TlHullPlan& P)
{
    const TlOrigHull& O = g_tlOrig[P.h];
    unsigned oSec, oRung, oCum, size = TlHullLay(P, &oSec, &oRung, &oCum);
    memset(blk, 0, size);
    __try {
        const unsigned char* H = (const unsigned char*)(uintptr_t)O.addr;
        memcpy(blk, H, 0x40);
        memcpy(blk + oSec, *(const void* const*)(H + 0x10), 48 * O.ns);
        memcpy(blk + oRung, *(const void* const*)(H + 0x14), 32 * O.nr);
        memcpy(blk + oCum, *(const void* const*)(H + 0x18), 4 * O.nr);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    blk[0] = (unsigned char)(O.ns + P.m); *(unsigned short*)(blk + 6) = (unsigned short)(O.nr + P.nr);
    unsigned* ptr = (unsigned*)(blk + 0x10);
    ptr[0] = addr + oSec; ptr[1] = addr + oRung; ptr[2] = addr + oCum;
    for (int c = 0; c < P.m; ++c) {
        const TlLink& L = g_tlLink[P.li[c]];
        unsigned char* S = blk + oSec + 48 * (O.ns + c);
        memcpy(S, blk + oSec + 48 * L.sa, 48);   // (A's, as the game has it)
        int r0 = O.nr + P.r0[c];
        *(int*)S = r0; S[4] = (unsigned char)P.rn[c]; S[5] = 0xff; S[6] = 0;
        unsigned short* fh = (unsigned short*)(S + 8); unsigned short* bh = (unsigned short*)(S + 0xe);
        fh[0] = (unsigned short)L.hb; fh[1] = fh[2] = 0xffff; S[0x14] = (unsigned char)L.sb; S[0x15] = S[0x16] = 0xff;
        bh[0] = (unsigned short)L.ha; bh[1] = bh[2] = 0xffff; S[0x17] = (unsigned char)L.sa; S[0x18] = S[0x19] = 0xff;
        float* cum = (float*)(blk + oCum) + r0;
        float len = 0;
        for (int r = 0; r < P.rn[c]; ++r) {
            const float* R = P.rung[P.r0[c] + r];
            memcpy(blk + oRung + 32 * (r0 + r), R, 32);
            if (r) { const float* Q = P.rung[P.r0[c] + r - 1]; float m1[3], m0[3]; for (int j = 0; j < 3; ++j) { m1[j] = (R[j] + R[4 + j]) * 0.5f; m0[j] = (Q[j] + Q[4 + j]) * 0.5f; } len += sqrtf(Dist2(m0, m1)); }
            cum[r] = len;
        }
        *(float*)(S + 0x20) = len;
    }
    for (int c = 0; c < P.m; ++c) {   // A's next way z: its connector (a live link)
        const TlLink& L = g_tlLink[P.li[c]];
        if (L.dead || L.z < 0) continue;
        unsigned char* AS = blk + oSec + 48 * L.sa;
        ((unsigned short*)(AS + 8))[L.z] = (unsigned short)L.ha; AS[0x14 + L.z] = (unsigned char)(O.ns + c);
    }
    return true;
}
static bool g_tlConnPending;
static int g_tlSwapped[16], g_tlSwappedN;   // hulls swapped by us (put back when they have no links)
// a car on, or about to go on, a connector of hull h? (the game's traffic manager's slots)
// (dev.58z9: section s of hull h, that one only: the whole hull had always a car on some connector)
static bool TlConnBusy(int h, int s)
{
    if (!g_tmMgr) return false;
    __try {
        const unsigned char* M = (const unsigned char*)(uintptr_t)g_tmMgr;
        for (int i = 0; i < 256; ++i) {
            const unsigned char* R = M + kTmSlots + i * 0x80;
            if (!(R[0x54] & 1)) continue;
            if (*(const unsigned short*)R == h && R[2] == s) return true;
            for (int q = 0; q < 5; ++q) { unsigned e = *(const unsigned*)(R + 8 + 4 * q); if (e == 0x7fffffff) break; if ((int)(e >> 16) == h && (int)((e >> 8) & 0xff) == s) return true; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return true; }
    return false;
}
// a link taken off whose connector can go: no car on it, and it is its hull's last one (dropping one before others
// would move their numbers under the cars on them; those stay, not drawn, till the next start)
static bool TlDeadDroppable(int i)
{
    const TlLink& L = g_tlLink[i];
    if (!L.dead) return false;
    if (!L.built || !g_tlOrig || !g_tlOrig[L.ha].addr) return true;
    for (int j = 0; j < g_tlLinkN; ++j) if (j != i && g_tlLink[j].ha == L.ha && g_tlLink[j].built && g_tlLink[j].conn > L.conn) return false;
    return !TlConnBusy(L.ha, g_tlOrig[L.ha].ns + L.conn);
}
// dev.58z9: A's next way in the game's own section too (the cars choose their turn from it, not from the hull's
// list: with ours only, none took a link by themselves)
// dev.58z15: B's way back to the connector too (in the game's own section: the blocks copy it), a free one of its 3;
// the cars froze at the connector's end (B had no way back to it), then were taken off the road and wandered
static void TlOrigBack(TlLink& L, bool on)
{
    if (!g_tlOrig || !TlReadOrig(L.hb) || !TlReadOrig(L.ha)) return;
    __try {
        unsigned char* Sx = *(unsigned char* const*)(uintptr_t)(g_tlOrig[L.hb].addr + 0x10) + 48 * L.sb;
        unsigned short* bh = (unsigned short*)(Sx + 0xe);
        if (on && L.zb < 0) for (int q = 0; q < 3 && L.zb < 0; ++q) if (bh[q] == 0xffff) L.zb = q;
        if (L.zb < 0) return;
        DWORD old = 0; bool prot = VirtualProtect(Sx, 0x30, PAGE_READWRITE, &old) != 0;
        bh[L.zb] = on ? (unsigned short)L.ha : (unsigned short)0xffff;
        Sx[0x17 + L.zb] = on ? (unsigned char)(g_tlOrig[L.ha].ns + L.conn) : (unsigned char)0xff;
        if (prot) { DWORD o2; VirtualProtect(Sx, 0x30, old, &o2); }
        if (!on) L.zb = -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void TlOrigWay(const TlLink& L, bool on)
{
    if (L.z < 0 || !g_tlOrig || !g_tlOrig[L.ha].addr) return;
    __try {
        unsigned char* Sx = *(unsigned char* const*)(uintptr_t)(g_tlOrig[L.ha].addr + 0x10) + 48 * L.sa;
        DWORD old = 0; bool prot = VirtualProtect(Sx, 0x30, PAGE_READWRITE, &old) != 0;
        ((unsigned short*)(Sx + 8))[L.z] = on ? (unsigned short)L.ha : (unsigned short)0xffff;
        Sx[0x14 + L.z] = on ? (unsigned char)(g_tlOrig[L.ha].ns + L.conn) : (unsigned char)0xff;
        if (prot) { DWORD o2; VirtualProtect(Sx, 0x30, old, &o2); }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
// dev.58z10: the turn's odds. A section's +0x24 is an index into the TrafficData's table at +0x10 (8 bytes each: an
// attrib collection, an offset; its data at [collection + 0x28] + offset: +0x20 ?, +0x24 the speed, +0x28 way 1's odds,
// +0x2c way 2's (0..1); the game: way 1 if r < w1, else way 2 if r < w2, else way 0; r 0..1). A lane with one way of
// its own has w1 0 most likely: no car took a link there. So: the table copied with entries of ours appended (A's data
// copied, the odds set: the ways shared evenly), A's +0x24 to its own; put back when its links go.
struct TlW24 { int h, s; unsigned char orig; };
static TlW24 g_tlW24[64]; static int g_tlW24N;
static unsigned g_tlWTab0; static int g_tlWTabN;   // the game's table, its count (the sections' highest index + 1)
static bool TlWData(unsigned tab, int idx, unsigned* data)
{
    __try {
        const unsigned* E = (const unsigned*)(uintptr_t)(tab + 8 * idx);
        *data = *(const unsigned*)(uintptr_t)(E[0] + 0x28) + E[1];
        return *data != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static unsigned char* TlOrigSecPtr(int h, int s)
{
    __try { return *(unsigned char* const*)(uintptr_t)(g_tlOrig[h].addr + 0x10) + 48 * s; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static void TlPokeU8(unsigned char* p, unsigned char v)
{
    DWORD old = 0; bool prot = VirtualProtect(p, 1, PAGE_READWRITE, &old) != 0;
    __try { *p = v; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (prot) { DWORD o2; VirtualProtect(p, 1, old, &o2); }
}
static void TlOdds()
{
    if (!g_tlBase || !g_tlOrig) return;
    if (!g_tlWTab0) {
        __try { g_tlWTab0 = *(const unsigned*)(uintptr_t)(g_tlBase + 0x10); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
        int mx = -1;
        for (int k = 0; k < g_tlNS; ++k) { if (TlIsConn(k)) continue; __try { int v = ((const unsigned char*)(uintptr_t)g_tlSecAddr[k])[0x24]; if (v > mx) mx = v; } __except (EXCEPTION_EXECUTE_HANDLER) {} }
        g_tlWTabN = mx + 1;
        Log("traffic odds: the table at %08x, %d entries", g_tlWTab0, g_tlWTabN);
    }
    if (!g_tlWTab0 || g_tlWTabN <= 0) return;
    // the sections with links: theirs put back first
    for (int i = 0; i < g_tlW24N; ++i) { unsigned char* p = TlOrigSecPtr(g_tlW24[i].h, g_tlW24[i].s); if (p) TlPokeU8(p + 0x24, g_tlW24[i].orig); }
    int nOur = 0;
    unsigned* tab = 0;
    for (int i = 0; i < g_tlLinkN; ++i) {
        const TlLink& L = g_tlLink[i];
        if (L.dead || !L.built || L.z < 0) continue;
        unsigned char* A = TlOrigSecPtr(L.ha, L.sa);
        if (!A) continue;
        int w = 0; while (w < g_tlW24N && !(g_tlW24[w].h == L.ha && g_tlW24[w].s == L.sa)) ++w;
        if (w == g_tlW24N) { if (w >= 64) continue; g_tlW24[w].h = L.ha; g_tlW24[w].s = L.sa; g_tlW24[w].orig = A[0x24]; ++g_tlW24N; }
        if (A[0x24] != g_tlW24[w].orig) continue;   // (done for this section: another link of it)
        int n = 0; bool way[3] = {};
        for (int q = 0; q < 3; ++q) { way[q] = A[0x14 + q] != 0xff; n += way[q]; }
        unsigned src = 0;
        if (!TlWData(g_tlWTab0, g_tlW24[w].orig, &src)) continue;
        if (!tab) { tab = (unsigned*)VirtualAlloc(0, 8 * 256, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!tab) return; __try { memcpy(tab, (const void*)(uintptr_t)g_tlWTab0, 8 * g_tlWTabN); } __except (EXCEPTION_EXECUTE_HANDLER) { return; } }
        int idx = g_tlWTabN + nOur;
        if (idx > 255) break;
        unsigned char* blk = (unsigned char*)VirtualAlloc(0, 0x200, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);   // (a collection of ours: +0x28 its data)
        if (!blk) break;
        unsigned char* data = blk + 0x40;
        __try { memcpy(data, (const void*)(uintptr_t)src, 0x100); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        float w1o = ((float*)data)[10], w2o = ((float*)data)[11];
        *(unsigned*)(blk + 0x28) = (unsigned)(uintptr_t)data;
        // the ways shared evenly (way 0 always there): 2 ways 1/2; 3: 1/3 each
        float w1 = way[1] ? (way[2] ? 1.0f / 3 : 0.5f) : 0, w2 = way[2] ? (way[1] ? 2.0f / 3 : 0.5f) : 0;
        ((float*)data)[10] = w1; ((float*)data)[11] = w2;
        tab[2 * idx] = (unsigned)(uintptr_t)blk; tab[2 * idx + 1] = 0;
        TlPokeU8(A + 0x24, (unsigned char)idx);
        Log("traffic odds: %d %d (ways %d%d%d): index %d (w1 %.3f w2 %.3f, sp %.2f, +20 %.2f) -> %d (w1 %.3f w2 %.3f)", L.ha, L.sa,
            way[0], way[1], way[2], g_tlW24[w].orig, w1o, w2o, ((float*)data)[9], ((float*)data)[8], idx, w1, w2);
        ++nOur;
    }
    if (tab) TlPokeU32(g_tlBase + 0x10, (unsigned)(uintptr_t)tab);
    else TlPokeU32(g_tlBase + 0x10, g_tlWTab0);
}
// dev.58z16: the traffic manager's objects of the hulls near (160 of 0x498 bytes at +0x37f08; [+0x2ae00 + hull] = which,
// 0xff none; set up by 0x5eafa0 when a hull comes near: +0x50 u16 per section = the car on it (0xffff none), +0x250 u8
// per ?, +0x40 per junction, +0x490 u16 the hull, +0x492 in use, +0x493 its section count). One set up before our
// rebuild kept the old count and junk in the connectors' places (cars of before): the cars froze at a connector's end
// (a car "ahead" that is not there), were taken off and put back elsewhere; went through each other. So: the places
// from its count to the hull's now set to none, the count to the hull's (each rebuild and each second).
static void TlHullObjFix(bool verbose)
{
    if (!g_tmMgr || !g_tlOrig) return;
    unsigned hpa = TlHullArray();
    if (!hpa) return;
    __try {
        unsigned char* M = (unsigned char*)(uintptr_t)g_tmMgr;
        for (int h = 0; h < g_tlNH; ++h) {
            if (!g_tlOrig[h].addr) continue;
            int i = M[0x2ae00 + h];
            if (i == 0xff || i >= 160) continue;
            unsigned char* O = M + 0x37f08 + i * 0x498;
            if (!O[0x492] || *(unsigned short*)(O + 0x490) != h) continue;
            int ns = *(const unsigned char*)(uintptr_t)*(const unsigned*)(uintptr_t)(hpa + 4 * h);
            int was = O[0x493];
            if (was == ns) continue;
            for (int s = was; s < ns; ++s) *(unsigned short*)(O + 0x50 + 2 * s) = 0xffff;
            O[0x493] = (unsigned char)ns;
            if (verbose) Log("traffic links: hull %d's object (%d): sections %d -> %d", h, i, was, ns);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
// dev.58z17: a trace of the cars sent on links (the first 6, 15 s each): its slot as it drives (section, rung, the
// float after, flags, its place), the manager's car-per-section entry of where it is; a dump when it stands still
struct TlTrace { int slot, link; DWORD t0, last, still; float p[3]; int h, s; bool dumped; };
static TlTrace g_tlTr[6]; static int g_tlTrN;
static void TlTraceStart(int slot, int link) { if (g_tlTrN < 6) { TlTrace& T = g_tlTr[g_tlTrN++]; memset(&T, 0, sizeof(T)); T.slot = slot; T.link = link; T.t0 = GetTickCount(); T.h = -1; } }
static void TlTraceStep()
{
    if (!g_tmMgr) return;
    DWORD now = GetTickCount();
    for (int i = 0; i < g_tlTrN; ++i) {
        TlTrace& T = g_tlTr[i];
        if (!T.t0 || now - T.t0 > 15000) { if (T.t0) Log("traffic trace %d: end", i); T.t0 = 0; continue; }
        __try {
            unsigned char* M = (unsigned char*)(uintptr_t)g_tmMgr;
            const unsigned char* R = M + kTmSlots + T.slot * 0x80;
            const float* P = (const float*)(M + kTmPlaces + T.slot * 0x40);
            int h = *(const unsigned short*)R, s = R[2];
            bool inUse = (R[0x54] & 1) != 0;
            float d2 = (P[0] - T.p[0]) * (P[0] - T.p[0]) + (P[2] - T.p[2]) * (P[2] - T.p[2]);
            if (d2 > 0.04f) { T.still = now; memcpy(T.p, P, 12); }
            bool secCh = h != T.h || s != T.s;
            int oi = h < g_tlNH ? M[0x2ae00 + h] : 0xff;
            int occ = oi != 0xff && oi < 160 ? *(const unsigned short*)(M + 0x37f08 + oi * 0x498 + 0x50 + 2 * s) : -1;
            int ocnt = oi != 0xff && oi < 160 ? M[0x37f08 + oi * 0x498 + 0x493] : -1;
            if (secCh || now - T.last > 500) {
                T.last = now;
                const TlLink& L = g_tlLink[T.link < g_tlLinkN ? T.link : 0];
                Log("traffic trace %d (slot %d, link %d %d>%d %d conn %d): %.1fs %s sec %d %d +3 %d +4 %.2f fl54 %02x +55 %02x place %.1f %.1f %.1f, car-on-section %d (count %d), route %08x %08x %08x",
                    i, T.slot, L.ha, L.sa, L.hb, L.sb, g_tlOrig ? g_tlOrig[L.ha].ns + L.conn : -1, (now - T.t0) / 1000.0f, inUse ? "" : "FREE",
                    h, s, R[3], *(const float*)(R + 4), R[0x54], R[0x55], P[0], P[1], P[2], occ, ocnt,
                    *(const unsigned*)(R + 8), *(const unsigned*)(R + 12), *(const unsigned*)(R + 16));
                T.h = h; T.s = s;
            }
            if (!T.dumped && now - T.still > 1500 && now - T.t0 > 2000) {
                T.dumped = true;
                char line[600]; int n = 0;
                for (int b = 0; b < 0x80; b += 4) n += sprintf(line + n, "%s%08x", b % 32 ? " " : " | ", *(const unsigned*)(R + b));
                Log("traffic trace %d: standing 1.5 s: slot:%s", i, line);
                n = 0; for (int b = 0; b < 0x40; b += 4) n += sprintf(line + n, " %08x", *(const unsigned*)((const unsigned char*)P + b));
                Log("traffic trace %d:   place:%s", i, line);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { T.t0 = 0; }
    }
}
// dev.58z18: the cars standing 2 s near a link (on its A, its connector, its B, or one in their next 2 entries): logged
// once per standing (25 at most): where, what the manager has on that section and on the next, the slot's dump
static void TlStuckLook()
{
    static DWORD at[256], lastLook; static float pp[256][3]; static bool told[256]; static int nTold;
    if (!g_tmMgr || nTold >= 25 || GetTickCount() - lastLook < 250) return;
    lastLook = GetTickCount();
    DWORD now = GetTickCount();
    __try {
        unsigned char* M = (unsigned char*)(uintptr_t)g_tmMgr;
        for (int c = 0; c < 256; ++c) {
            const unsigned char* R = M + kTmSlots + c * 0x80;
            const float* P = (const float*)(M + kTmPlaces + c * 0x40);
            if (!(R[0x54] & 1)) { at[c] = 0; told[c] = false; continue; }
            float d2 = (P[0] - pp[c][0]) * (P[0] - pp[c][0]) + (P[2] - pp[c][2]) * (P[2] - pp[c][2]);
            if (d2 > 0.04f || !at[c]) { at[c] = now; memcpy(pp[c], P, 12); told[c] = false; continue; }
            if (told[c] || now - at[c] < 2000) continue;
            int h = *(const unsigned short*)R, s = R[2];
            unsigned e0 = *(const unsigned*)(R + 8), e1 = *(const unsigned*)(R + 12);
            int why = -1; const char* what = "";
            for (int i = 0; i < g_tlLinkN && why < 0; ++i) {
                const TlLink& L = g_tlLink[i];
                if (L.dead || !L.built || !g_tlOrig) continue;
                int cs = g_tlOrig[L.ha].ns + L.conn;
                auto is = [&](unsigned e, int hh, int ss) { return e != 0x7fffffff && (int)(e >> 16) == hh && (int)((e >> 8) & 0xff) == ss; };
                if (h == L.ha && s == cs) { why = i; what = "ON the connector"; }
                else if (h == L.hb && s == L.sb) { why = i; what = "on B"; }
                else if (h == L.ha && s == L.sa) { why = i; what = "on A"; }
                else if (is(e0, L.ha, cs) || is(e1, L.ha, cs)) { why = i; what = "the connector next"; }
            }
            if (why < 0) continue;
            told[c] = true; ++nTold;
            const TlLink& L = g_tlLink[why];
            int k = TlSecOf(h, s);
            float len = k >= 0 ? TlLen(k, 0, 0, 1e9f) : 0; len = 1e9f - len;
            float left = k >= 0 ? TlLen(k, R[3], *(const float*)(R + 4) - R[3], 1e9f) : 0; left = 1e9f - left;
            int oi = M[0x2ae00 + h];
            int occ = oi != 0xff && oi < 160 ? *(const unsigned short*)(M + 0x37f08 + oi * 0x498 + 0x50 + 2 * s) : -1;
            int nh = (int)(e0 >> 16), ns = (int)((e0 >> 8) & 0xff), occN = -1;
            if (e0 != 0x7fffffff && nh < g_tlNH) { int on = M[0x2ae00 + nh]; if (on != 0xff && on < 160) occN = *(const unsigned short*)(M + 0x37f08 + on * 0x498 + 0x50 + 2 * ns); }
            Log("traffic stuck: slot %d %s (link %d %d>%d %d): sec %d %d at %.2f (%.1f of %.1f m left), car-on-section %d, next %d %d car-on-it %d, route %08x %08x %08x",
                c, what, L.ha, L.sa, L.hb, L.sb, h, s, *(const float*)(R + 4), left, len, occ, nh, ns, occN, e0, e1, *(const unsigned*)(R + 16));
            if (occ >= 0 && occ < 256 && occ != c) {
                const unsigned char* O = M + kTmSlots + occ * 0x80; const float* OP = (const float*)(M + kTmPlaces + occ * 0x40);
                Log("traffic stuck:   that car (slot %d): %s sec %d %d at %.2f, %.1f m away", occ, (O[0x54] & 1) ? "in use" : "FREE",
                    *(const unsigned short*)O, O[2], *(const float*)(O + 4), sqrtf((OP[0] - P[0]) * (OP[0] - P[0]) + (OP[2] - P[2]) * (OP[2] - P[2])));
            }
            char line[600]; int n = 0;
            for (int b = 0; b < 0x80; b += 4) n += sprintf(line + n, "%s%08x", b % 32 ? " " : " | ", *(const unsigned*)(R + b));
            Log("traffic stuck:   slot:%s", line);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
// dev.58z19: F on the aimed car: its last 20 s (each slot's state kept every 250 ms) and the next 20 s in the log
struct TlHist { DWORD t; float t4, p[3]; unsigned e0, e1, e2; unsigned short h, occ; unsigned char s, f54; };
static TlHist g_tlHist[256][80]; static unsigned char g_tlHistI[256];
static volatile LONG g_tcMark;
static int g_tlMarkSlot = -1; static DWORD g_tlMarkAt;
static const char* TlSecTag(int h, int s)   // what a section is to the links ("" none)
{
    if (!g_tlOrig) return "";
    for (int i = 0; i < g_tlLinkN; ++i) {
        const TlLink& L = g_tlLink[i];
        if (L.dead || !L.built) continue;
        if (h == L.ha && s == g_tlOrig[L.ha].ns + L.conn) return " CONNECTOR";
        if (h == L.hb && s == L.sb) return " B";
        if (h == L.ha && s == L.sa) return " A";
    }
    return "";
}
static void TlHistLine(const char* pre, int c, const TlHist& H, DWORD t0)
{
    Log("%s slot %d %+.2fs: %s sec %d %d%s at %.2f, place %.1f %.1f %.1f, car-on-section %d, route %08x %08x %08x, fl %02x", pre, c,
        ((int)(H.t - t0)) / 1000.0f, (H.f54 & 1) ? "" : "FREE", H.h, H.s, TlSecTag(H.h, H.s), H.t4, H.p[0], H.p[1], H.p[2], H.occ == 0xffff ? -1 : H.occ, H.e0, H.e1, H.e2, H.f54);
}
static void TlHistStep(int aimSlot)
{
    static DWORD last;
    DWORD now = GetTickCount();
    if (!g_tmMgr) return;
    if (InterlockedExchange(&g_tcMark, 0)) {
        if (aimSlot < 0 || aimSlot > 255) strcpy(g_lampMsg, "traffic: aim at a car first (white box), then F");
        else {
            int c = aimSlot;
            Log("traffic mark: slot %d marked: its last 20 s:", c);
            for (int k = 0; k < 80; ++k) { const TlHist& H = g_tlHist[c][(g_tlHistI[c] + k) % 80]; if (H.t && now - H.t < 21000) TlHistLine("traffic mark:", c, H, now); }
            __try {
                const unsigned char* R = (const unsigned char*)(uintptr_t)g_tmMgr + kTmSlots + c * 0x80;
                char line[600]; int n = 0;
                for (int b = 0; b < 0x80; b += 4) n += sprintf(line + n, "%s%08x", b % 32 ? " " : " | ", *(const unsigned*)(R + b));
                Log("traffic mark:   slot now:%s", line);
            } __except (EXCEPTION_EXECUTE_HANDLER) {}
            g_tlMarkSlot = c; g_tlMarkAt = now;
            sprintf(g_lampMsg, "traffic: car marked (slot %d): its last 20 s in the log, the next 20 s too", c);
        }
    }
    if (now - last < 250) return;
    last = now;
    __try {
        const unsigned char* M = (const unsigned char*)(uintptr_t)g_tmMgr;
        for (int c = 0; c < 256; ++c) {
            const unsigned char* R = M + kTmSlots + c * 0x80;
            TlHist& prev = g_tlHist[c][(g_tlHistI[c] + 79) % 80];
            bool inUse = (R[0x54] & 1) != 0;
            if (!inUse && !(prev.t && (prev.f54 & 1))) continue;   // (free: one entry when it frees)
            TlHist& H = g_tlHist[c][g_tlHistI[c]];
            g_tlHistI[c] = (unsigned char)((g_tlHistI[c] + 1) % 80);
            H.t = now; H.h = *(const unsigned short*)R; H.s = R[2]; H.t4 = *(const float*)(R + 4); H.f54 = R[0x54];
            memcpy(H.p, M + kTmPlaces + c * 0x40, 12);
            H.e0 = *(const unsigned*)(R + 8); H.e1 = *(const unsigned*)(R + 12); H.e2 = *(const unsigned*)(R + 16);
            int oi = H.h < g_tlNH ? M[0x2ae00 + H.h] : 0xff;
            H.occ = oi != 0xff && oi < 160 ? *(const unsigned short*)(M + 0x37f08 + oi * 0x498 + 0x50 + 2 * H.s) : 0xfffe;
            if (c == g_tlMarkSlot) {
                if (now - g_tlMarkAt > 20000) { Log("traffic mark: slot %d: end", c); g_tlMarkSlot = -1; }
                else TlHistLine("traffic mark: (after)", c, H, g_tlMarkAt);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
// dev.58z20: each link as the game has it now (its hull's block): the connector's ways on / back, rungs; A's ways;
// ours; logged at each rebuild ("traffic check:"), a mismatch marked
static void TlLinkCheck()
{
    unsigned hpa = TlHullArray();
    if (!hpa || !g_tlOrig) return;
    int bad = 0;
    for (int i = 0; i < g_tlLinkN; ++i) {
        const TlLink& L = g_tlLink[i];
        if (!L.built) continue;
        __try {
            const unsigned char* H = *(const unsigned char* const*)(uintptr_t)(hpa + 4 * L.ha);
            int cs = g_tlOrig[L.ha].ns + L.conn;
            const unsigned char* C = *(const unsigned char* const*)(H + 0x10) + 48 * cs;
            const unsigned char* A = *(const unsigned char* const*)(H + 0x10) + 48 * L.sa;
            const unsigned short* cf = (const unsigned short*)(C + 8); const unsigned short* cb = (const unsigned short*)(C + 0xe);
            const unsigned short* af = (const unsigned short*)(A + 8);
            int k = TlLinkSec(i);
            bool ok = cf[0] == L.hb && C[0x14] == L.sb && cf[1] == 0xffff && cf[2] == 0xffff && cb[0] == L.ha && C[0x17] == L.sa && H[0] > cs;
            bool aok = L.dead || (L.z >= 0 && af[L.z] == L.ha && A[0x14 + L.z] == cs);
            bool ours = k >= 0 && g_tlSec[k].fh[0] == L.hb && g_tlSec[k].fs[0] == L.sb && g_tlSec[k].fh[1] == 0xffff && g_tlSec[k].fh[2] == 0xffff;
            if (!ok || !aok || !ours) ++bad;
            Log("traffic check: %s%d %d>%d %d%s conn %d (hull count %d): on %d %d | %d %d | %d %d, back %d %d | %d %d | %d %d, rungs %d+%d; A way %d: %d %d (A: %d %d | %d %d | %d %d)%s",
                (!ok || !aok || !ours) ? "BAD " : "", L.ha, L.sa, L.hb, L.sb, L.dead ? " (taken off)" : "", cs, H[0],
                cf[0] == 0xffff ? -1 : cf[0], C[0x14], cf[1] == 0xffff ? -1 : cf[1], C[0x15], cf[2] == 0xffff ? -1 : cf[2], C[0x16],
                cb[0] == 0xffff ? -1 : cb[0], C[0x17], cb[1] == 0xffff ? -1 : cb[1], C[0x18], cb[2] == 0xffff ? -1 : cb[2], C[0x19],
                *(const int*)C, C[4], L.z, L.z >= 0 ? af[L.z] : -1, L.z >= 0 ? A[0x14 + L.z] : -1,
                af[0] == 0xffff ? -1 : af[0], A[0x14], af[1] == 0xffff ? -1 : af[1], A[0x15], af[2] == 0xffff ? -1 : af[2], A[0x16],
                ours ? "" : " (OURS differ)");
        } __except (EXCEPTION_EXECUTE_HANDLER) { Log("traffic check: link %d not readable", i); }
    }
    Log("traffic check: %d links, %d bad", g_tlLinkN, bad);
}
static void TlConnRebuild()
{
    if (g_tlResBusy) { g_tlConnPending = true; return; }   // (the research reads ours: after it)
    g_tlConnPending = false;
    if (!g_tlRealSize) g_tlRealSize = g_tlSize;
    unsigned hpa = TlHullArray();
    if (!hpa) return;
    // the dead links no car is on any more: gone
    for (bool again = true; again; ) {
        again = false;
        for (int i = 0; i < g_tlLinkN && !again; ++i)
            if (TlDeadDroppable(i)) { TlOrigWay(g_tlLink[i], false); TlOrigBack(g_tlLink[i], false); for (int j = i; j + 1 < g_tlLinkN; ++j) g_tlLink[j] = g_tlLink[j + 1]; --g_tlLinkN; again = true; }
    }
    // the plans, per hull
    int np = 0;
    for (int i = 0; i < g_tlLinkN; ++i) {
        TlLink& L = g_tlLink[i];
        L.built = false;
        if (!TlReadOrig(L.ha)) { L.dead = true; continue; }
        int a = TlSecOf(L.ha, L.sa), b = TlSecOf(L.hb, L.sb);
        int p = 0; while (p < np && g_tlPlan[p].h != L.ha) ++p;
        if (p == np) { if (np >= 16) continue; g_tlPlan[p].h = L.ha; g_tlPlan[p].m = g_tlPlan[p].nr = 0; ++np; }
        TlHullPlan& Q = g_tlPlan[p];
        if (g_tlOrig[L.ha].ns + Q.m >= 255 || Q.m >= 64 || Q.nr + 32 > 512) continue;
        int n = a >= 0 && b >= 0 ? TlConnRungs(a, b, Q.rung + Q.nr, (i & 1) != 0) : 0;
        if (n < 2) {
            if (a < 0 || b < 0 || !TlReadRung(a, -1, Q.rung[Q.nr]) || !TlReadRung(b, 0, Q.rung[Q.nr + 1])) { L.dead = true; continue; }
            n = 2;
        }
        if (!L.dead && L.z < 0) {   // a free next way of A (the game's own)
            __try { const unsigned char* S = *(const unsigned char* const*)(uintptr_t)(g_tlOrig[L.ha].addr + 0x10) + 48 * L.sa;
                    for (int q = 0; q < 3 && L.z < 0; ++q) {
                        if (((const unsigned short*)(S + 8))[q] != 0xffff) continue;
                        bool taken = false;   // (dev.58z20: by another link of this A: two on one lane had the same way, one lost)
                        for (int j = 0; j < g_tlLinkN; ++j) if (j != i && g_tlLink[j].ha == L.ha && g_tlLink[j].sa == L.sa && g_tlLink[j].z == q && !g_tlLink[j].dead) taken = true;
                        if (!taken) L.z = q;
                    } } __except (EXCEPTION_EXECUTE_HANDLER) {}
            if (L.z < 0) { L.dead = true; strcpy(g_lampMsg, "traffic: that lane has 3 ways on already"); }
        }
        Q.li[Q.m] = i; Q.r0[Q.m] = Q.nr; Q.rn[Q.m] = n; L.conn = Q.m; L.built = true;
        ++Q.m; Q.nr += n;
    }
    for (int i = 0; i < g_tlLinkN; ++i) TlOrigWay(g_tlLink[i], g_tlLink[i].built && !g_tlLink[i].dead);
    for (int i = 0; i < g_tlLinkN; ++i) if (g_tlLink[i].dead || !g_tlLink[i].built) TlOrigBack(g_tlLink[i], false);   // (the frees first)
    { int nb = 0, full = 0;
      for (int i = 0; i < g_tlLinkN; ++i) if (g_tlLink[i].built && !g_tlLink[i].dead) { TlOrigBack(g_tlLink[i], true); if (g_tlLink[i].zb >= 0) ++nb; else ++full; }
      Log("traffic links: B's way back to the connector: %d set, %d with no free one", nb, full); }
    TlOdds();   // (before the blocks: they copy the game's sections)
    // the blocks in the game's memory, the hulls' pointers swapped
    unsigned blkAddr[16] = {}, blkSize[16] = {};
    for (int p = 0; p < np; ++p) {
        const TlHullPlan& Q = g_tlPlan[p];
        unsigned oSec, oRung, oCum; blkSize[p] = TlHullLay(Q, &oSec, &oRung, &oCum);
        unsigned char* blk = (unsigned char*)VirtualAlloc(0, blkSize[p], MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);   // (never freed: cars may be on it)
        if (!blk) continue;
        if (!TlHullFill(blk, (unsigned)(uintptr_t)blk, Q) || !TlPokeU32(hpa + 4 * Q.h, (unsigned)(uintptr_t)blk)) continue;
        blkAddr[p] = (unsigned)(uintptr_t)blk;
        bool known = false; for (int u = 0; u < g_tlSwappedN; ++u) known |= g_tlSwapped[u] == Q.h;
        if (!known && g_tlSwappedN < 16) g_tlSwapped[g_tlSwappedN++] = Q.h;
    }
    // hulls of ours with no links now: the game's own back
    for (int u = 0; u < g_tlSwappedN; ++u) {
        int h = g_tlSwapped[u]; bool has = false;
        for (int p = 0; p < np; ++p) has |= g_tlPlan[p].h == h && blkAddr[p];
        if (!has) { TlPokeU32(hpa + 4 * h, g_tlOrig[h].addr); g_tlSwapped[u--] = g_tlSwapped[--g_tlSwappedN]; }
    }
    // ours again: the game's copy with the blocks appended (their pointers as if in it; the hulls put back: the game's)
    unsigned real = g_tlRealSize, total = (real + 15) & ~15u, at[16] = {};
    for (int p = 0; p < np; ++p) if (blkAddr[p]) { at[p] = total; total += blkSize[p]; }
    unsigned char* buf = (unsigned char*)VirtualAlloc(0, total, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!buf) return;
    if (TlCopyReal(buf, real)) {
        unsigned hpo = hpa - g_tlBase;
        for (int h = 0; h < g_tlNH && g_tlOrig && hpo + 4 * (h + 1) <= real; ++h) if (g_tlOrig[h].addr) *(unsigned*)(buf + hpo + 4 * h) = g_tlOrig[h].addr;
        for (int p = 0; p < np; ++p) {
            if (!blkAddr[p]) continue;
            TlHullFill(buf + at[p], g_tlBase + at[p], g_tlPlan[p]);
            if (hpo + 4 * (g_tlPlan[p].h + 1) <= real) *(unsigned*)(buf + hpo + 4 * g_tlPlan[p].h) = g_tlBase + at[p];
        }
        TlSec* oSecs = g_tlSec; int* oHs = g_tlHullSec; float* oPt = g_tlPt; float (*oHb)[4] = g_tlHullBB;
        unsigned* oSa = g_tlSecAddr; unsigned* oSo = g_tlSorted; int* oSi = g_tlSortedIdx; unsigned* oHa = g_tlHullAddr;
        if (TlParse(buf, total, g_tlBase)) {
            free(oSecs); free(oHs); free(oPt); free(oHb); free(oSa); free(oSo); free(oSi); free(oHa);
            for (int p = 0; p < np; ++p) {
                if (!blkAddr[p]) continue;
                int h = g_tlPlan[p].h; unsigned oSec, oRung, oCum; TlHullLay(g_tlPlan[p], &oSec, &oRung, &oCum);
                for (int s = g_tlHullSec[h]; s < g_tlHullSec[h + 1]; ++s) g_tlSecAddr[s] = blkAddr[p] + oSec + 48 * (s - g_tlHullSec[h]);
                g_tlHullAddr[h] = blkAddr[p]; g_tlRungLo[h] = blkAddr[p] + oRung; g_tlRungHi[h] = blkAddr[p] + oRung + 32 * (g_tlOrig[h].nr + g_tlPlan[p].nr);
            }
            free(g_tlLen); g_tlLen = 0;
            g_tcN = 0; g_tcSel = -1; g_tlLinkA = -1;   // (the sections' numbers moved)
            free(g_tlHide); g_tlHideN = g_tlNS; g_tlHide = (unsigned char*)calloc(g_tlNS > 0 ? g_tlNS : 1, 1);
            for (int i = 0; i < g_tlLinkN && g_tlHide; ++i) if (g_tlLink[i].dead) { int k = TlLinkSec(i); if (k >= 0 && k < g_tlHideN) g_tlHide[k] = 1; }
        } else Log("traffic links: ours not parsed again (kept as they were)");
    }
    VirtualFree(buf, 0, MEM_RELEASE);
    int live = 0, dead = 0; for (int i = 0; i < g_tlLinkN; ++i) { if (g_tlLink[i].dead) ++dead; else ++live; }
    Log("traffic links: %d live, %d taken off with cars still on them, in %d hulls", live, dead, np);
    TlHullObjFix(true);
    TlLinkCheck();
}
static bool TlDeadLeft() { for (int i = 0; i < g_tlLinkN; ++i) if (g_tlLink[i].dead) return true; return false; }
static void TlLinksSave()
{
    char path[MAX_PATH]; sprintf(path, "%sNewLook_traffic_links.txt", g_dir);
    FILE* f = fopen(path, "w"); if (!f) return;
    fprintf(f, "# NewLook traffic links: hull section > hull section (a lane's end on to another lane's start, by a curve)\n");
    for (int i = 0; i < g_tlLinkN; ++i) if (!g_tlLink[i].dead) fprintf(f, "%d %d > %d %d\n", g_tlLink[i].ha, g_tlLink[i].sa, g_tlLink[i].hb, g_tlLink[i].sb);
    fclose(f);
}
static bool TlLinkAdd(int a, int b, bool rebuild)
{
    if (a < 0 || b < 0 || a == b || g_tlLinkN >= 64) return false;
    int ha = TlHullOf(a), hb = TlHullOf(b);
    if (TlIsConn(a) || TlIsConn(b)) { strcpy(g_lampMsg, "traffic: a link joins the game's lanes (not the links)"); return false; }
    const TlSec& T = g_tlSec[a];
    int free_ = 0; for (int q = 0; q < 3; ++q) free_ += T.fh[q] == 0xffff;
    if (!free_) { strcpy(g_lampMsg, "traffic: that lane has 3 ways on already"); return false; }
    TlLink& L = g_tlLink[g_tlLinkN++];
    L.ha = ha; L.sa = a - g_tlHullSec[ha]; L.hb = hb; L.sb = b - g_tlHullSec[hb]; L.z = -1; L.zb = -1; L.dead = false; L.built = false; L.conn = -1;
    Log("traffic link: %d %d > %d %d", L.ha, L.sa, L.hb, L.sb);
    if (rebuild) { TlConnRebuild(); TlLinksSave(); sprintf(g_lampMsg, "traffic: link made (%d)", g_tlLinkN); }
    return true;
}
static void TlLinkKill(int i)
{
    if (i < 0 || i >= g_tlLinkN || g_tlLink[i].dead) return;
    g_tlLink[i].dead = true;
    Log("traffic link: %d %d > %d %d taken off", g_tlLink[i].ha, g_tlLink[i].sa, g_tlLink[i].hb, g_tlLink[i].sb);
    TlConnRebuild(); TlLinksSave();
    strcpy(g_lampMsg, "traffic: link taken off");
}
static void TlLinksLoad()
{
    g_tlLinksLoaded = true;
    char path[MAX_PATH]; sprintf(path, "%sNewLook_traffic_links.txt", g_dir);
    FILE* f = fopen(path, "r"); if (!f) return;
    char line[256]; int n = 0;
    while (fgets(line, sizeof(line), f)) {
        int ha, sa, hb, sb;
        if (line[0] == '#' || sscanf(line, "%d %d > %d %d", &ha, &sa, &hb, &sb) != 4) continue;
        if (TlLinkAdd(TlSecOf(ha, sa), TlSecOf(hb, sb), false)) ++n;
    }
    fclose(f);
    if (n) TlConnRebuild();
    Log("traffic links: %d put in from NewLook_traffic_links.txt", n);
}
// the live link under the aim: its connector's points nearest the aim ray (-1 none)
static int TlLinkAimed()
{
    float d[3]; CamRay(0.5f, 0.5f, d);
    const float* E = g_cam[3];
    int best = -1; float bs = 0.05f;
    for (int i = 0; i < g_tlLinkN; ++i) {
        if (g_tlLink[i].dead || !g_tlLink[i].built) continue;
        int k = TlLinkSec(i);
        if (k < 0) continue;
        const TlSec& T = g_tlSec[k];
        for (int j = 0; j < T.np; ++j) {
            const float* p = g_tlPt + 3 * (T.p0 + j);
            float r[3] = { p[0] - E[0], p[1] - E[1], p[2] - E[2] };
            float t = r[0] * d[0] + r[1] * d[1] + r[2] * d[2];
            if (t < 2) continue;
            float e2 = r[0] * r[0] + r[1] * r[1] + r[2] * r[2] - t * t, sc = sqrtf(e2 > 0 ? e2 : 0) / t;
            if (sc < bs) { bs = sc; best = i; }
        }
    }
    return best;
}
// routes by points
struct TcCmd { int slot, target, n, at; int path[512]; };
static TcCmd g_tc[8];
static int TlPathFind(int from, int to, int* out, int maxN)   // the sections from `from` to `to`; their count, 0 none
{
    if (from < 0 || to < 0) return 0;
    static float* dist; static int* prev; static int* heap; static int ns;
    if (ns != g_tlNS) { free(dist); free(prev); free(heap); ns = g_tlNS; dist = (float*)malloc(4 * ns); prev = (int*)malloc(4 * ns); heap = (int*)malloc(4 * (ns * 3 + 4)); }
    if (!dist || !prev || !heap) return 0;
    for (int i = 0; i < ns; ++i) { dist[i] = 1e30f; prev[i] = -1; }
    int hn = 0;
    auto push = [&](int v) { int i = hn++; heap[i] = v; while (i && dist[heap[(i - 1) / 2]] > dist[heap[i]]) { int p = (i - 1) / 2, t = heap[p]; heap[p] = heap[i]; heap[i] = t; i = p; } };
    auto pop = [&]() { int v = heap[0]; heap[0] = heap[--hn]; int i = 0; for (;;) { int l = 2 * i + 1, r = l + 1, m = i; if (l < hn && dist[heap[l]] < dist[heap[m]]) m = l; if (r < hn && dist[heap[r]] < dist[heap[m]]) m = r; if (m == i) break; int t = heap[m]; heap[m] = heap[i]; heap[i] = t; i = m; } return v; };
    dist[from] = 0; push(from);
    while (hn) {
        int u = pop();
        if (u == to) break;
        const TlSec& T = g_tlSec[u];
        for (int q = 0; q < 3; ++q) {
            if (T.fh[q] == 0xffff) continue;
            int v = TlSecOf(T.fh[q], T.fs[q]); if (v < 0) continue;
            float nd = dist[u] + TlSecLen(v);
            if (nd < dist[v] && hn < ns * 3) { dist[v] = nd; prev[v] = u; push(v); }
        }
    }
    if (dist[to] >= 1e30f) return 0;
    int n = 0; for (int v = to; v >= 0 && n < 4096; v = prev[v]) ++n;
    if (n > maxN) return 0;
    int i = n; for (int v = to; v >= 0; v = prev[v]) out[--i] = v;
    return n;
}
// the game's route entries of a slot from path[i + 1] on (5 at most; byte 0 kept), only when they differ
static bool TmWritePath(int slot, const int* path, int n, int i)
{
    __try {
        unsigned char* R = (unsigned char*)(uintptr_t)g_tmMgr + kTmSlots + slot * 0x80;
        unsigned* E = (unsigned*)(R + 8);
        for (int q = 0; q < 5; ++q) {
            int k = i + 1 + q < n ? path[i + 1 + q] : -1;
            int pk = i + q >= 0 && i + q < n ? path[i + q] : -1;
            unsigned e = k >= 0 ? TlEntryFrom(pk, k, E[q] == 0x7fffffff ? 0 : E[q]) : 0x7fffffff;
            if (E[q] != e) E[q] = e;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static int TmSlotSec(int slot, float* place)
{
    __try {
        const unsigned char* M = (const unsigned char*)(uintptr_t)g_tmMgr;
        const unsigned char* R = M + kTmSlots + slot * 0x80;
        if (!(R[0x54] & 1)) return -2;
        if (place) memcpy(place, M + kTmPlaces + slot * 0x40, 12);
        return TlPairAt(R);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -2; }
}
static void TlDrawSecs(const int* ks, int n, const float* col, float al, float w)
{
    for (int q = 0; q < n; ++q) TlAlong(ks[q], 0, 0, 1e9f, col, al, w);
}
static void TlMast(const float* p, const float* col, float h)
{
    float a[3] = { p[0], p[1] + 0.3f, p[2] }, b[3] = { p[0], p[1] + h, p[2] };
    TvSeg(a, b, col, 1.0f, 0.3f, 5.0f);
}
// each frame (the traffic paths on): the keys, the cars on their way, what is to be seen
static void TcFrame(int aimSlot)
{
    static const float cG[3] = { 0.2f, 1.0f, 0.35f }, cO[3] = { 1.0f, 0.55f, 0.1f }, cW[3] = { 1.0f, 1.0f, 1.0f };
    if (!g_tlLinksLoaded) TlLinksLoad();
    if (g_tlConnPending) TlConnRebuild();
    { static DWORD lastFix; if (GetTickCount() - lastFix > 1000) { lastFix = GetTickCount(); TlHullObjFix(true); } }
    TlTraceStep();
    TlStuckLook();
    TlHistStep(aimSlot);
    // dev.58z11: what the cars choose after a link's lane (A): the link or the game's way (each car's route, once per A).
    // dev.58z12: the cars drive to a goal of theirs (a link is taken only when it is on their shortest way: 2 of 25 were),
    // so ours: a car with A in its route and not the link: 1 in (A's ways) sent by it (its entries: the connector, B,
    // B's first ways on); looked at 2 s later (kept: on it or still routed by it).
    {
        static int lastA[256], lastN[256]; static int took[64], other[64], sent[64], kept[64], lost[64]; static DWORD lastLog, lastLook; static bool any;
        static DWORD sentAt[256]; static int sentL[256]; static unsigned rng = 0x9e3779b9u;
        // dev.58z13: each car decides once per A (two A's in its route had it re-rolled each 250 ms: routes written
        // over and over while it drove, the cars stuck and slid); and only with A ahead (not the lane it is on)
        static int done[256][8]; static unsigned char doneN[256];
        static unsigned char touched[256]; static int b0Same, b0Diff, b0Hist[8][4]; static char b0Samp[6][96]; static int b0SampN;
        if (g_tmMgr && GetTickCount() - lastLook > 250) {
            lastLook = GetTickCount();
            __try {
                const unsigned char* M = (const unsigned char*)(uintptr_t)g_tmMgr;
                for (int c = 0; c < 256; ++c) {
                    unsigned char* R = (unsigned char*)M + kTmSlots + c * 0x80;
                    if (!(R[0x54] & 1)) { lastA[c] = 0; sentAt[c] = 0; doneN[c] = 0; touched[c] = 0; continue; }
                    if (!touched[c] && g_tlB0Way < 0) {   // the game's own route: byte 0 against the way taken
                        int pk = TlPairAt(R);
                        for (int q = 0; q < 5 && pk >= 0; ++q) {
                            unsigned e = *(const unsigned*)(R + 8 + 4 * q);
                            if (e == 0x7fffffff) break;
                            int k = (e >> 16) < (unsigned)g_tlNH ? TlSecOf((int)(e >> 16), (e >> 8) & 0xff) : -1;
                            if (k < 0) break;
                            int z = TlWayTo(pk, k), b = (int)(e & 0xff), nw = 0;
                            for (int y = 0; y < 3; ++y) nw += g_tlSec[pk].fh[y] != 0xffff;
                            if (z >= 0) { if (b == z) ++b0Same; else ++b0Diff; b0Hist[b & 7][z] += 1; }
                            else b0Hist[b & 7][3] += 1;
                            if (nw >= 2 && b0SampN < 6) sprintf(b0Samp[b0SampN++], "(%d %d -> %d %d: byte %d, way %d of %d)", TlHullOf(pk), pk - g_tlHullSec[TlHullOf(pk)], (int)(e >> 16), (int)((e >> 8) & 0xff), b, z, nw);
                            pk = k;
                        }
                        if (b0Same + b0Diff >= 200) {
                            g_tlB0Way = b0Same * 10 >= (b0Same + b0Diff) * 9 ? 1 : 0;
                            char h[400]; int n = 0;
                            for (int y = 0; y < 8; ++y) n += sprintf(h + n, " %d:[%d %d %d -%d]", y, b0Hist[y][0], b0Hist[y][1], b0Hist[y][2], b0Hist[y][3]);
                            Log("traffic entries: byte 0 = the way taken in %d of %d pairs: %s (byte: [way 0 1 2, none]):%s", b0Same, b0Same + b0Diff, g_tlB0Way ? "used now in ours" : "not that", h);
                            for (int y = 0; y < b0SampN; ++y) Log("traffic entries:   %s", b0Samp[y]);
                        }
                    }
                    if (sentAt[c] && GetTickCount() - sentAt[c] > 2000) {
                        int i = sentL[c]; sentAt[c] = 0;
                        if (i < g_tlLinkN && g_tlOrig) {
                            const TlLink& L = g_tlLink[i]; int cs = g_tlOrig[L.ha].ns + L.conn; bool on = false;
                            if (*(const unsigned short*)R == L.ha && R[2] == cs) on = true;
                            if (*(const unsigned short*)R == L.hb && R[2] == L.sb) on = true;
                            for (int q = 0; q < 5 && !on; ++q) { unsigned e = *(const unsigned*)(R + 8 + 4 * q); if (e == 0x7fffffff) break; if ((int)(e >> 16) == L.ha && (int)((e >> 8) & 0xff) == cs) on = true; }
                            if (on) ++kept[i]; else ++lost[i];
                        }
                    }
                    unsigned prev = ((unsigned)*(const unsigned short*)R << 16) | ((unsigned)R[2] << 8);
                    bool wrote = false;   // (dev.58z21: after a forced route stop: the next entries are ours now, the old ones
                                          // matched a second link's A and put its connector after ours: the jump off the road)
                    for (int q = 0; q < 5 && !wrote; ++q) {
                        unsigned e = *(const unsigned*)(R + 8 + 4 * q);
                        if (e == 0x7fffffff) break;
                        int ph = (int)(prev >> 16), ps = (int)((prev >> 8) & 0xff), nh = (int)(e >> 16), ns = (int)((e >> 8) & 0xff);
                        for (int i = 0; i < g_tlLinkN && i < 64; ++i) {
                            const TlLink& L = g_tlLink[i];
                            if (L.dead || !L.built || L.ha != ph || L.sa != ps) continue;
                            int key = (ph << 8 | ps) + 1;
                            bool seen = false;
                            for (int d = 0; d < doneN[c] && d < 8; ++d) seen |= done[c][d] == key;
                            if (seen || q == 0) break;
                            bool lk = nh == L.ha && g_tlOrig && ns == g_tlOrig[L.ha].ns + L.conn;
                            done[c][doneN[c] & 7] = key; ++doneN[c]; if (doneN[c] > 8) doneN[c] = 8;
                            {
                                if (lk) ++took[i]; else ++other[i];
                                any = true;
                                int a = TlSecOf(L.ha, L.sa), cn = TlLinkSec(i);
                                int nw = 0; if (a >= 0) for (int z = 0; z < 3; ++z) nw += g_tlSec[a].fh[z] != 0xffff;
                                rng = rng * 1664525u + 1013904223u;
                                if (!lk && cn >= 0 && nw >= 2 && (rng >> 8) % (unsigned)nw == 0) {
                                    unsigned* E = (unsigned*)(R + 8);
                                    int k = cn, pk = a, kb = TlSecOf(L.hb, L.sb);
                                    for (int w = q; w < 5; ++w) { E[w] = k >= 0 ? TlEntryFrom(pk, k, E[w] == 0x7fffffff ? 0 : E[w]) : 0x7fffffff; pk = k; if (k >= 0) k = k == cn ? kb : TlFirstFwd(k); }
                                    touched[c] = 1;

                                    ++sent[i]; sentAt[c] = GetTickCount(); if (!sentAt[c]) sentAt[c] = 1; sentL[c] = i;
                                    nh = L.ha; ns = g_tlOrig[L.ha].ns + L.conn;
                                    wrote = true;
                                }
                            }
                            lastA[c] = key; lastN[c] = nh << 8 | ns;
                            break;
                        }
                        prev = e;
                    }
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {}
        }
        if (any && GetTickCount() - lastLog > 20000) {
            lastLog = GetTickCount(); any = false;
            char line[2400]; int n = 0;
            for (int i = 0; i < g_tlLinkN && i < 64 && n < 2300; ++i) if (took[i] || other[i]) n += sprintf(line + n, " [%d %d>%d %d: link %d, other %d, sent %d kept %d lost %d]", g_tlLink[i].ha, g_tlLink[i].sa, g_tlLink[i].hb, g_tlLink[i].sb, took[i], other[i], sent[i], kept[i], lost[i]);
            Log("traffic choice:%s", line);
        }
    }
    { static DWORD lastClean;   // dev.58z8: links taken off: their connectors gone once no car is on them
      if (GetTickCount() - lastClean > 2000 && TlDeadLeft()) {
          lastClean = GetTickCount(); bool free_ = false;
          for (int i = 0; i < g_tlLinkN; ++i) if (TlDeadDroppable(i)) free_ = true;
          if (free_) TlConnRebuild();
      } }
    int key = (int)InterlockedExchange(&g_tcKey, 0);
    if (g_teOn) {   // dev.58z7: the editor's mouse: LMB = M, RMB = Del
        static bool lD, rD;
        bool act = OurWindowActive();
        bool l = act && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0, r = act && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
        if (l && !lD && !key) key = 3;
        if (r && !rD && !key) key = 5;
        lD = l; rD = r;
    }
    int aimedLink = TlLinkAimed();
    if (key == 5) { if (aimedLink >= 0) TlLinkKill(aimedLink); else strcpy(g_lampMsg, "traffic: no link under the aim"); aimedLink = -1; }
    if (key == 2) { g_tcN = 0; g_tcSel = -1; strcpy(g_lampMsg, "traffic: every car let go"); Log("traffic routes: all let go"); }
    if (key == 4) {
        if (g_tlLinkA >= 0) { g_tlLinkA = -1; strcpy(g_lampMsg, "traffic: link pick dropped"); }
        else { int i = g_tlLinkN - 1; while (i >= 0 && g_tlLink[i].dead) --i; if (i >= 0) TlLinkKill(i); else strcpy(g_lampMsg, "traffic: no links"); }
    }
    if (key == 3) {
        if (g_tlLinkA < 0) {
            g_tlLinkA = TlAimPick(1, 0);
            strcpy(g_lampMsg, g_tlLinkA >= 0 ? "traffic: lane end picked; aim at the lane to go on to, M" : "traffic: no lane end under the aim");
        } else {
            int b = TlAimPick(2, 0);
            if (b < 0) strcpy(g_lampMsg, "traffic: no lane start under the aim");
            else { TlLinkAdd(g_tlLinkA, b, true); g_tlLinkA = -1; }
        }
    }
    if (key == 1 && g_tmMgr) {
        if (aimSlot >= 0 && aimSlot != g_tcSel) { g_tcSel = aimSlot; strcpy(g_lampMsg, "traffic: car picked; aim at where it is to go, G"); }
        else if (g_tcSel >= 0) {
            int to = TlAimPick(0, 0), from = TmSlotSec(g_tcSel, 0);
            int slot = -1;
            for (int i = 0; i < g_tcN; ++i) if (g_tc[i].slot == g_tcSel) slot = i;
            if (slot < 0 && g_tcN < 8) slot = g_tcN++;
            if (slot < 0) strcpy(g_lampMsg, "traffic: 8 cars on their way already (Ctrl+G lets them go)");
            else {
                TcCmd& C = g_tc[slot];
                C.n = TlPathFind(from, to, C.path, 512);
                if (C.n >= 2) {
                    C.slot = g_tcSel; C.target = to; C.at = 0;
                    float l = 0; for (int q = 1; q < C.n; ++q) l += TlSecLen(C.path[q]);
                    Log("traffic routes: slot %d from section %d to %d: %d sections, %.0f m", C.slot, from, to, C.n, l);
                    sprintf(g_lampMsg, "traffic: on its way, %d sections, %.0f m", C.n, l);
                    g_tcSel = -1;
                } else {
                    for (int i = slot; i + 1 < g_tcN; ++i) g_tc[i] = g_tc[i + 1];
                    --g_tcN;
                    strcpy(g_lampMsg, to < 0 ? "traffic: no lane under the aim" : "traffic: no way there by the lanes");
                }
            }
        } else strcpy(g_lampMsg, "traffic: aim at a car first, G");
    }
    // the cars on their way
    for (int i = 0; i < g_tcN; ++i) {
        TcCmd& C = g_tc[i];
        float place[3];
        int k = TmSlotSec(C.slot, place);
        bool drop = k == -2;
        if (!drop && k >= 0) {
            int at = -1;
            for (int q = C.at; q < C.n && at < 0; ++q) if (C.path[q] == k) at = q;
            if (at < 0) {   // off it (a lane change, or it went its own way): again from where it is
                int n = TlPathFind(k, C.target, C.path, 512);
                if (n >= 1) { C.n = n; at = 0; Log("traffic routes: slot %d off its way, again from section %d: %d sections", C.slot, k, n); }
                else { drop = true; Log("traffic routes: slot %d off its way at section %d, no way on to %d", C.slot, k, C.target); }
            }
            if (!drop) {
                C.at = at;
                if (at >= C.n - 1) { drop = true; Log("traffic routes: slot %d there (section %d)", C.slot, k); }
                else TmWritePath(C.slot, C.path, C.n, at);
            }
        }
        if (drop) { for (int j = i; j + 1 < g_tcN; ++j) g_tc[j] = g_tc[j + 1]; --g_tcN; --i; continue; }
        TlDrawSecs(C.path + C.at, C.n - C.at, cG, 0.9f, 5.0f);
        const TlSec& T = g_tlSec[C.target];
        if (T.np) TlMast(g_tlPt + 3 * (T.p0 + T.np / 2), cG, 8.0f);
        TlMast(place, cG, 5.0f);
    }
    if (g_tcSel >= 0) { float p[3]; if (TmSlotSec(g_tcSel, p) >= 0) TlMast(p, cO, 6.0f); else g_tcSel = -1; }
    // the links made, and what the aim is on
    static const float cR[3] = { 1.0f, 0.15f, 0.1f };
    for (int i = 0; i < g_tlLinkN; ++i) {
        if (g_tlLink[i].dead || !g_tlLink[i].built) continue;
        int k = TlLinkSec(i);
        if (k < 0 || !g_tlSec[k].np) continue;
        bool hot = i == aimedLink;
        TlAlong(k, 0, 0, 1e9f, hot ? cR : cG, 1.0f, hot ? 8.0f : 5.0f);
        TlMast(g_tlPt + 3 * g_tlSec[k].p0, hot ? cR : cG, 2.0f);
    }
    if (g_tlLinkA >= 0) {
        const TlSec& A = g_tlSec[g_tlLinkA];
        if (A.np) TlMast(g_tlPt + 3 * (A.p0 + A.np - 1), cO, 4.0f);
        TlAlong(g_tlLinkA, 0, 0, 1e9f, cO, 0.9f, 5.0f);
    }
    {   // the aim: the lane point a key would take (a cross)
        int j = 0, which = g_tlLinkA >= 0 ? 2 : g_tcSel >= 0 ? 0 : 1;
        int k = TlAimPick(which, &j);
        if (k >= 0) {
            const float* p = g_tlPt + 3 * (g_tlSec[k].p0 + j);
            const float* c = g_tlLinkA >= 0 || g_tcSel >= 0 ? cG : cW;
            for (int ax = 0; ax < 2; ++ax) {
                float a[3] = { p[0] - (ax ? 0 : 1.2f), p[1] + 0.4f, p[2] - (ax ? 1.2f : 0) }, b[3] = { p[0] + (ax ? 0 : 1.2f), p[1] + 0.4f, p[2] + (ax ? 1.2f : 0) };
                TvSeg(a, b, c, 1.0f, 1.0f, 3.0f);
            }
        }
    }
}

static void TrPathDraw(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth)   // (dev.58o: builds them; TrPathPresent draws)
{
    if (!TvOn() || !g_vsTrPath || !g_psTrPath || !depth) return;
    if (g_camFrame[cur] != g_frame + 1 || !g_camKnown) return;
    double now = NowS();
    float H = g_p[424].v;
    g_tvN = 0;
    int shown = 0, drv = 0, wait = 0, park = 0, onLane = 0, nSnap = 0, onRoute = 0;
    bool lanes = TlReady();   // (dev.58p: the game's lanes, found once in its memory)
    if (lanes && g_p[425].v > 0.5f) TlDrawLanes(g_cam[3], 120.0f);
    // dev.58z5: the car under the aim
    int aim = -1;
    { float bd = 0.12f * 0.12f;
      for (int t = 0; t < g_carN; ++t) {
          const Car& C = g_car[t];
          if (now - C.t > 2.0 || Dist2(C.p, g_cam[3]) > 200.0f * 200.0f) continue;
          float u, v; if (!ProjectUV(C.p, &u, &v)) continue;
          float d = (u - 0.5f) * (u - 0.5f) + (v - 0.5f) * (v - 0.5f);
          if (d < bd) { bd = d; aim = t; }
      } }
    bool reroute = InterlockedExchange(&g_tvReroute, 0) != 0;
    int aimSlot = -1;   // (dev.58z6: for G)
    if (g_tmMgr) TmCheck();
    for (int t = 0; t < g_carN; ++t) {
        const Car& C = g_car[t];
        bool isAim = t == aim;
        float dim = aim < 0 || isAim ? 1.0f : 0.4f;
        double late = now - C.t;
        if (late > 2.0) continue;   // (not seen lately: out of view)
        if (g_camKnown && Dist2(C.p, g_cam[3]) > 250.0f * 250.0f) continue;
        float sp = sqrtf(C.v[0] * C.v[0] + C.v[2] * C.v[2]);
        float col[3];
        if (sp > 2.0f) { col[0] = 0.2f; col[1] = 1.0f; col[2] = 0.3f; ++drv; }
        else if (C.lit) { float k = C.still / 15.0f; if (k > 1) k = 1; col[0] = 1.0f; col[1] = 0.85f - 0.7f * k; col[2] = 0.1f; ++wait; }
        else if (C.parked) { col[0] = 0.45f; col[1] = 0.5f; col[2] = 0.65f; ++park; }
        else { col[0] = col[1] = col[2] = 0.9f; }
        if (aim >= 0 && !isAim) for (int j = 0; j < 3; ++j) col[j] = col[j] * 0.5f + 0.15f;   // (dev.58z5: dimmed)
        if (isAim) { col[0] = 1.0f; col[1] = 1.0f; col[2] = 1.0f; }
        ++shown;
        float lt = (float)(late < 1.5 ? late : 1.5);
        float pn[3] = { C.p[0] + C.v[0] * lt, C.p[1] + C.v[1] * lt + 0.25f, C.p[2] + C.v[2] * lt };
        // where it went: oldest to newest, then to now
        float prev[3]; bool hasPrev = false; float aPrev = 0;
        for (int q = 0; q < C.hn; ++q) {
            int k = (C.hh + kTvHist - C.hn + q) % kTvHist;
            float age = (float)(now - C.ht[k]);
            if (age > H) continue;
            float pt[3] = { C.hp[k][0], C.hp[k][1] + 0.25f, C.hp[k][2] };
            float al = (0.15f + 0.75f * (1 - age / H)) * dim;
            if (hasPrev) TvSeg(prev, pt, col, aPrev, al, 3.0f);
            memcpy(prev, pt, 12); aPrev = al; hasPrev = true;
        }
        if (hasPrev) TvSeg(prev, pn, col, aPrev, 0.9f * dim, 3.0f);
        // its footprint (its own bounds when known)
        float ax[3] = { C.x[0], 0, C.x[2] }, az[3] = { C.z[0], 0, C.z[2] };
        float lx = sqrtf(ax[0] * ax[0] + ax[2] * ax[2]), lz = sqrtf(az[0] * az[0] + az[2] * az[2]);
        if (lx > 1e-3f && lz > 1e-3f) {
            for (int j = 0; j < 3; j += 2) { ax[j] /= lx; az[j] /= lz; }
            float x0 = C.hasB ? C.bmin[0] : -0.9f, x1 = C.hasB ? C.bmax[0] : 0.9f, z0 = C.hasB ? C.bmin[2] : -2.2f, z1 = C.hasB ? C.bmax[2] : 2.2f;
            float cx[4] = { x0, x1, x1, x0 }, cz[4] = { z0, z0, z1, z1 }, cp[4][3];
            for (int c = 0; c < 4; ++c) for (int j = 0; j < 3; ++j) cp[c][j] = pn[j] + ax[j] * cx[c] + az[j] * cz[c];
            float fw = isAim ? 4.0f : 2.0f;
            for (int c = 0; c < 4; ++c) TvSeg(cp[c], cp[(c + 1) & 3], col, 0.9f * dim, 0.9f * dim, fw);
            // a notch at its front (which way it faces)
            float f0[3], f1[3];
            for (int j = 0; j < 3; ++j) { f0[j] = pn[j] + az[j] * z1; f1[j] = pn[j] + az[j] * (z1 + 0.8f); }
            TvSeg(f0, f1, col, 0.9f * dim, 0.9f * dim, fw);
            if (isAim) { float top[3] = { pn[0], pn[1] + 4.0f, pn[2] }; TvSeg(pn, top, col, 1.0f, 0.2f, 4.0f); }   // (a mast over it)
        }
        // (dev.58z5: the velocity arrows taken off: the routes say it better)
        // dev.58p: its lane and every way on from it (the turns it may take), 70 m
        if (lanes && (C.lit || sp > 0.5f || isAim)) {
            float fz[3] = { C.z[0], 0, C.z[2] }, at[3] = { pn[0], pn[1] - 0.25f, pn[2] };
            if (sp > 0.5f) { fz[0] = C.v[0]; fz[2] = C.v[2]; }
            int j = 0; float tt = 0;
            int s = TlCarLane(at, fz, &j, &tt);
            if (s >= 0 && nSnap < 64) { g_tlSnap[nSnap].k = s; memcpy(g_tlSnap[nSnap].p, at, 12); g_tlSnap[nSnap].tol = 2.0f + 1.5f * sp; ++nSnap; }   // (dev.58q: the research)
            // dev.58z3: the route it has chosen (the game's traffic manager), bright; else every way on, as before
            static int s_slot[256];   // (dev.58z4: per car, the slot it had; +1, 0 none)
            int sl = t < 256 ? s_slot[t] - 1 : -1;
            int ks[8], nk = TmRoute(at, s, &sl, ks, 8);
            if (t < 256) s_slot[t] = sl + 1;
            if (isAim) aimSlot = sl;
            if (nk > 0) {
                ++onRoute;
                static const float rc[3] = { 0.35f, 0.9f, 1.0f }, ry[3] = { 1.0f, 0.9f, 0.1f }, rm[3] = { 1.0f, 0.2f, 0.9f };
                int j0 = 0; float t0 = 0;
                if (ks[0] == s) { j0 = j; t0 = tt; }
                else { int jj = 0; float t2 = 0; if (TlCarLane(at, fz, &jj, &t2) == ks[0]) { j0 = jj; t0 = t2; } }
                const float* c = isAim ? ry : rc;
                float w = isAim ? 7.0f : 4.0f, a0 = isAim ? 1.0f : 0.95f * dim;
                float left = 150.0f;
                for (int q = 0; q < nk && left > 0; ++q) left = TlAlong(ks[q], q ? 0 : j0, q ? 0 : t0, left, c, a0, w);
                if (isAim) {   // what a change would make of it, and N makes it
                    int qa = -1, alt = TlAltAt(ks, nk, &qa);
                    if (alt >= 0) {
                        float l2 = 150.0f;
                        for (int q = 0; q <= qa && l2 > 0; ++q) l2 = TlLen(ks[q], q ? 0 : j0, q ? 0 : t0, l2);   // (its length to there)
                        int k = alt;
                        for (int g = 0; g < 8 && k >= 0 && l2 > 0; ++g) { l2 = TlAlong(k, 0, 0, l2, rm, 1.0f, 5.0f); k = TlFirstFwd(k); }
                        if (reroute && sl >= 0) TmReroute(sl, ks, nk, qa, alt);
                    } else if (reroute) strcpy(g_lampMsg, "traffic: no junction with another way on its route yet");
                }
            }
            else if (s >= 0) { ++onLane; float rc[3] = { col[0] * 0.6f + 0.4f, col[1] * 0.6f + 0.4f, col[2] * 0.6f + 0.4f }; for (int q = 0; q < 3; ++q) rc[q] *= dim; TlRoute(s, j, tt, 70.0f, rc, 0); }
            else if (isAim && reroute) strcpy(g_lampMsg, "traffic: that car is not on a lane we know");
        }
    }
    if (lanes) TlResearchMaybe(nSnap);
    if (lanes) TcFrame(aimSlot);   // dev.58z6: routes by points, new links
    { static DWORD said; if (GetTickCount() - said > 5000) { said = GetTickCount(); Log("traffic paths: %d cars shown (%d driving, %d waiting, %d parked, %d with their route, %d on a lane only), %d segments, lanes %s, manager %08x", shown, drv, wait, park, onRoute, onLane, g_tvN, lanes ? "found" : g_tlState == 1 ? "looking" : "not found", g_tmMgr); } }
    // dev.58o: drawn at the frame's end (TrPathPresent: over everything, after the tone map and the glow: they shone white)
    g_tvDrawN = g_tvN; g_tvCur = cur; g_tvDepth = depth; g_tvFrame = g_frame + 1;
}

// dev.58o: at Present, on the back buffer: this frame's segments, by its camera record; the depth (dim behind the scene)
// by the back buffer's own pixel (the header, element 0: its size)
static ID3D11Texture2D* g_tvBb;
static ID3D11RenderTargetView* g_tvBbRtv;
static void TrPathPresent(IDXGISwapChain* sc, ID3D11DeviceContext* ctx)
{
    if ((!TvOn() && !LampDbgOn() && !KnockDbgOn() && !LpTestOn()) || !g_vsTrPath || !g_psTrPath || !g_tvDrawN || !g_tvFrame || g_frame + 1 - g_tvFrame > 2 || g_tvCur < 0) return;
    if (!g_camRec[g_tvCur].srv || !g_tvDepth) return;
    ID3D11Texture2D* bb = 0;
    if (FAILED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb)) || !bb) return;
    if (bb != g_tvBb || !g_tvBbRtv) {
        if (g_tvBbRtv) { g_tvBbRtv->Release(); g_tvBbRtv = 0; }
        g_dev->CreateRenderTargetView(bb, 0, &g_tvBbRtv);
        g_tvBb = bb;
    }
    D3D11_TEXTURE2D_DESC bd; bb->GetDesc(&bd);
    bb->Release();
    if (!g_tvBbRtv) return;
    if (!g_tvBuf) {
        D3D11_BUFFER_DESC d = {};
        d.ByteWidth = sizeof(g_tvSeg) + 16; d.Usage = D3D11_USAGE_DYNAMIC; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
        sv.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; sv.Buffer.NumElements = kTvSegs * 3 + 1;
        if (FAILED(NlBuf(__FILE__, __LINE__, &d, 0, &g_tvBuf)) || FAILED(g_dev->CreateShaderResourceView(g_tvBuf, &sv, &g_tvSrv))) {
            if (g_tvBuf) g_tvBuf->Release();
            g_tvBuf = 0; g_tvSrv = 0;
            return;
        }
    }
    if (!g_tvBlend) {
        D3D11_BLEND_DESC b = {};
        b.RenderTarget[0].BlendEnable = TRUE;
        b.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; b.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA; b.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        b.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO; b.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; b.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        b.RenderTarget[0].RenderTargetWriteMask = 7;
        if (FAILED(g_dev->CreateBlendState(&b, &g_tvBlend))) { g_tvBlend = 0; return; }
    }
    static ID3D11RasterizerState* rs; static ID3D11DepthStencilState* dss;   // (no culling, no depth)
    if (!rs) { D3D11_RASTERIZER_DESC rd = { D3D11_FILL_SOLID, D3D11_CULL_NONE, FALSE, 0, 0.0f, 0.0f, TRUE, FALSE, FALSE, FALSE }; if (FAILED(g_dev->CreateRasterizerState(&rd, &rs))) { rs = 0; return; } }
    if (!dss) { D3D11_DEPTH_STENCIL_DESC dd = {}; dd.DepthEnable = FALSE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; dd.DepthFunc = D3D11_COMPARISON_ALWAYS; if (FAILED(g_dev->CreateDepthStencilState(&dd, &dss))) { dss = 0; return; } }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_tvBuf, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    float hdr[4] = { (float)bd.Width, (float)bd.Height, 0, 0 };
    memcpy(m.pData, hdr, 16);
    memcpy((char*)m.pData + 16, g_tvSeg, g_tvDrawN * 48);
    ctx->Unmap(g_tvBuf, 0);
    // save, ours, draw, back
    ID3D11RenderTargetView* sRtv = 0; ID3D11DepthStencilView* sDsv = 0; ctx->OMGetRenderTargets(1, &sRtv, &sDsv);
    D3D11_VIEWPORT sVp[16]; UINT nVp = 16; ctx->RSGetViewports(&nVp, sVp);
    ID3D11Buffer* sVcb = 0; ctx->VSGetConstantBuffers(5, 1, &sVcb);
    ID3D11Buffer* sPcb = 0; ctx->PSGetConstantBuffers(5, 1, &sPcb);
    ID3D11ShaderResourceView* sV[2] = {}; ctx->VSGetShaderResources(79, 1, &sV[0]); ctx->VSGetShaderResources(97, 1, &sV[1]);
    ID3D11ShaderResourceView* sP[3] = {}; ctx->PSGetShaderResources(79, 1, &sP[0]); ctx->PSGetShaderResources(17, 1, &sP[1]); ctx->PSGetShaderResources(97, 1, &sP[2]);
    ID3D11SamplerState* sSm = 0; ctx->PSGetSamplers(11, 1, &sSm);
    ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
    ID3D11VertexShader* sVs = 0; ctx->VSGetShader(&sVs, 0, 0);
    ID3D11PixelShader* sPs = 0; ctx->PSGetShader(&sPs, 0, 0);
    ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
    D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
    ID3D11RasterizerState* sRs = 0; ctx->RSGetState(&sRs);
    ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
    D3D11_VIEWPORT vp = { 0, 0, (float)bd.Width, (float)bd.Height, 0, 1 };
    OmSet(ctx, 1, &g_tvBbRtv, 0);
    ctx->RSSetViewports(1, &vp);
    ctx->VSSetConstantBuffers(5, 1, &g_cb); ctx->PSSetConstantBuffers(5, 1, &g_cb);
    ctx->VSSetShaderResources(79, 1, &g_camRec[g_tvCur].srv); ctx->VSSetShaderResources(97, 1, &g_tvSrv);
    ctx->PSSetShaderResources(79, 1, &g_camRec[g_tvCur].srv); ctx->PSSetShaderResources(17, 1, &g_tvDepth); ctx->PSSetShaderResources(97, 1, &g_tvSrv);
    PsSmp(ctx, 11, 1, &g_sPoint);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->OMSetBlendState(g_tvBlend, 0, 0xffffffff);
    ctx->RSSetState(rs);
    ctx->OMSetDepthStencilState(dss, 0);
    ctx->VSSetShader(g_vsTrPath, 0, 0);
    oPSSetShader(ctx, g_psTrPath, 0, 0);
    oDrawInstanced(ctx, 4, g_tvDrawN, 0, 0);
    OmSet(ctx, 1, &sRtv, sDsv);
    ctx->RSSetViewports(nVp, sVp);
    ctx->RSSetState(sRs); ctx->OMSetDepthStencilState(sDs, sRef);
    ctx->VSSetConstantBuffers(5, 1, &sVcb); ctx->PSSetConstantBuffers(5, 1, &sPcb);
    ctx->VSSetShaderResources(79, 1, &sV[0]); ctx->VSSetShaderResources(97, 1, &sV[1]);
    ctx->PSSetShaderResources(79, 1, &sP[0]); ctx->PSSetShaderResources(17, 1, &sP[1]); ctx->PSSetShaderResources(97, 1, &sP[2]);
    PsSmp(ctx, 11, 1, &sSm);
    ctx->OMSetBlendState(sBl, sBf, sBm);
    ctx->VSSetShader(sVs, 0, 0); oPSSetShader(ctx, sPs, 0, 0); ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop);
    IUnknown* rel[] = { sRtv, sDsv, sVcb, sPcb, sV[0], sV[1], sP[0], sP[1], sP[2], sSm, sBl, sVs, sPs, sIl, sRs, sDs };
    for (int i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); ++i) if (rel[i]) rel[i]->Release();
}

// 2.2.0-dev.177 (LampDebug 504): a dot on each map lamp LampsUpload looked at this frame (g_lampSt), drawn with the
// traffic paths' lines on the back buffer (dimmed behind the scene, not hidden): green in the list (full light), yellow
// the far lamps (cheap light), red cut (in reach and in view, no room in the list), grey out (knocked down, no post),
// blue (dev.179) hidden behind the scene and given way (not in the list)
// 2.2.0-dev.343 (LampKnockDebug 624): why a lamp goes out or stays lit, over the picture. The player's car: its "touch"
// box (GlCarHitTick: + 0.6 m, yellow) and its "into the post" box (+ 0.05 sides / + 0.25 nose and tail, red). Each tied
// or breakable lamp within 80 m: a line from its post to the lamp in the colour of what decides it, a ring on the post
static void KnockRing(const float* c, float r, const float* col, float w)
{
    float a[3], b[3];
    for (int k = 0; k < 12; ++k) {
        float t0 = k * 0.5236f, t1 = (k + 1) * 0.5236f;
        a[0] = c[0] + r * cosf(t0); a[1] = c[1]; a[2] = c[2] + r * sinf(t0);
        b[0] = c[0] + r * cosf(t1); b[1] = c[1]; b[2] = c[2] + r * sinf(t1);
        TvSeg(a, b, col, 1.0f, 1.0f, w);
    }
}
static void KnockDbgFill()
{
    static const float cOut[3] = { 1.0f, 0.1f, 0.1f }, cNo[3] = { 0.5f, 0.5f, 0.5f }, cPost[3] = { 0.2f, 1.0f, 0.3f },
                       cFlag[3] = { 1.0f, 0.55f, 0.0f }, cLost[3] = { 0.1f, 0.9f, 1.0f }, cGame[3] = { 0.3f, 0.45f, 1.0f },
                       cTouch[3] = { 1.0f, 0.2f, 1.0f }, cYel[3] = { 1.0f, 0.9f, 0.1f }, cWhite[3] = { 1, 1, 1 };
    int cnt[6] = {};
    // the car's boxes (as GlCarHitTick: its matrix rows 0 / 2 the side / forward axes)
    if (g_playerSeen && g_frame + 1 - g_playerSeen <= 2) {
        const float* m = g_playerMat;
        float ax[3][3];
        for (int r = 0; r < 3; ++r) {
            float l = sqrtf(m[r * 4] * m[r * 4] + m[r * 4 + 1] * m[r * 4 + 1] + m[r * 4 + 2] * m[r * 4 + 2]);
            for (int j = 0; j < 3; ++j) ax[r][j] = l > 1e-5f ? m[r * 4 + j] / l : (r == j ? 1.0f : 0.0f);
        }
        const float mg[2] = { 0.6f, 0.05f };   // (2.2.0-dev.344: rain.inc InCarShape, rounded)
        for (int b = 0; b < 2; ++b) {
            float hx = kCarHX + mg[b], hz = kCarHZ + mg[b], r = kCarRound + mg[b], prev[3], first[3];
            static const float sx[4] = { 1, -1, -1, 1 }, sz[4] = { 1, 1, -1, -1 };
            for (int q = 0, n = 0; q < 4; ++q)
                for (int s = 0; s <= 4; ++s, ++n) {
                    float t = (q + s / 4.0f) * 1.5708f, cx = sx[q] * (hx - r) + r * cosf(t), cz = sz[q] * (hz - r) + r * sinf(t), pt[3];
                    for (int j = 0; j < 3; ++j) pt[j] = m[12 + j] + (j == 1 ? 0.3f : 0) + ax[0][j] * cx + ax[2][j] * cz;
                    if (n) TvSeg(prev, pt, b ? cOut : cYel, 0.9f, 0.9f, b ? 3.0f : 2.0f); else memcpy(first, pt, 12);
                    memcpy(prev, pt, 12);
                }
            TvSeg(prev, first, b ? cOut : cYel, 0.9f, 0.9f, b ? 3.0f : 2.0f);
        }
    }
    for (int i = 0; i < g_mapCount; ++i) {
        MapLamp& L = g_map[i];
        bool brk = LampShownBreakable(L) && L.breakable != 2;
        if (!L.hasObj && !brk) continue;
        if (Dist2(L.p, g_cam[3]) > 80.0f * 80.0f) continue;
        bool deep = L.glCarDeep && g_frame + 1 - L.glCarDeep < 480;
        bool out = L.glKnock > 0.5f || deep || L.propState == PS_KNOCKED || L.propState == PS_GONE;
        const float* col; int k;
        if (!brk) { col = cNo; k = 0; }                                   // "breakable: no": never out
        else if (out) { col = cOut; k = 1; }                              // out now
        else if (L.hasObj && L.propAddr && L.propFlagAt) { col = cFlag; k = 2; }   // post found, flagged by the game, standing: lit
        else if (L.hasObj && L.propAddr) { col = cPost; k = 3; }          // post found standing: the post decides
        else if (L.hasObj) { col = cLost; k = 4; }                        // post not found: only the car into it
        else { col = cGame; k = 5; }                                      // untied breakable: the game's lamp drawn or not
        ++cnt[k];
        float base[3] = { L.hasObj ? L.obj[0] : L.p[0], L.hasObj ? L.obj[1] : L.p[1] - 6.0f, L.hasObj ? L.obj[2] : L.p[2] };
        TvSeg(base, L.p, col, 0.9f, 0.9f, out ? 4.0f : 2.5f);
        bool touch = L.glCarHit && g_frame + 1 - L.glCarHit < 120;
        float rb[3] = { base[0], base[1] + 0.3f, base[2] };
        KnockRing(rb, 0.35f, touch ? cTouch : col, touch ? 4.0f : 2.0f);
        if (out) KnockRing(rb, 0.8f, cOut, 3.0f);
        // the game-lamp path counting up (0 .. 0.5 lit, out above): a white bar over the lamp, its length the count
        // (2.2.0-dev.345: a post not found: its 120 frames in a row counted the same way, 0 .. 2 m)
        float cntK = L.glKnock > (float)L.glMiss / 240.0f ? L.glKnock : (float)L.glMiss / 240.0f;
        if (!out && cntK > 0.01f) { float t0[3] = { L.p[0], L.p[1] + 0.5f, L.p[2] }, t1[3] = { L.p[0], L.p[1] + 0.5f + 4.0f * cntK, L.p[2] }; TvSeg(t0, t1, cWhite, 1.0f, 1.0f, 4.0f); }
        TvSeg(L.p, L.p, col, 1.0f, 1.0f, 7.0f);
    }
    { static DWORD said; if (GetTickCount() - said > 5000) { said = GetTickCount(); Log("lamp knock debug (80 m): never out %d, out %d, post flagged (lit) %d, post standing %d, post not found %d, untied by the game's lamp %d", cnt[0], cnt[1], cnt[2], cnt[3], cnt[4], cnt[5]); } }
}
static void LampDbgFill(int cur, ID3D11ShaderResourceView* depth)
{
    if ((!LampDbgOn() && !KnockDbgOn() && !LpTestOn()) || !g_vsTrPath || !g_psTrPath || !depth || g_camFrame[cur] != g_frame + 1) return;
    if (!TvOn()) g_tvN = 0;
    if (KnockDbgOn()) KnockDbgFill();   // (2.2.0-dev.343)
    if (LpTestOn()) LpTestFill();   // (2.2.0-dev.448: lamps by sample, the test's boxes)
    if (!LampDbgOn()) { g_tvDrawN = g_tvN; g_tvCur = cur; g_tvDepth = depth; g_tvFrame = g_frame + 1; return; }
    // (2.2.0-dev.431: 3 yellow = in the list past the green reach (the yellow tier); 7 = cut, no light at all: dim brown)
    static const float kCol[8][3] = { { 0, 0, 0 }, { 0.2f, 1.0f, 0.3f }, { 1.0f, 0.15f, 0.1f }, { 1.0f, 0.85f, 0.1f },   /* (dev.183: 2 red, 3 yellow: swapped, the user read red as worse) */ { 0.55f, 0.55f, 0.55f }, { 0.25f, 0.5f, 1.0f }, { 0, 0, 0 }, { 0.45f, 0.3f, 0.12f } };
    int cnt[8] = {};   // (dev.179: 5 blue: hidden behind the scene, given way, not in the list)
    for (int i = 0; i < g_mapCount; ++i) {
        int st = g_lampSt[i];
        if (!st || st > 7 || st == 6) continue;
        ++cnt[st];
        const float* p = g_map[i].p;
        TvSeg(p, p, kCol[st], 1.0f, 1.0f, st == 1 ? 9.0f : 7.0f);
    }
    g_lampCutN = cnt[3];
    { static DWORD said; if (GetTickCount() - said > 5000) { said = GetTickCount(); Log("lamp debug: in the list %d (+ %d car lights; %d hidden, %d out of the view), far (cheap) %d, yellow tier %d, cut (no light) %d, out %d, hidden (gave way) %d, far skipped (nothing to light / hidden) %d; lighting nothing seen (LampSeenCull) %d, looked at %d, came back %d; CPU near loop %.2f ms, far loop %.2f ms", cnt[1], g_carLit, g_carHid, g_carOut, cnt[2], cnt[3], cnt[7], cnt[4], cnt[5], g_farNothing, g_snCut, g_snN, g_snBack, g_lcpuNear, g_lcpuFar); g_snBack = 0; } }
    g_tvDrawN = g_tvN; g_tvCur = cur; g_tvDepth = depth; g_tvFrame = g_frame + 1;
}
