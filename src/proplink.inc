// ---------------------------------------------------------------- lamps tied to breakable props
// Found with the object tools (NewLook_objects.log, two lamp posts): a breakable prop's runtime instance in the
// game's memory, around the address A of its position:
//   A-48, A-32, A-16  its axes (rows of its world matrix, w = 1), A+0 position, A+12 = 1.0
//   A+16 .. A+44      velocity and spin, all 0 while it stands
//   A+140             flags: 0x01010400 standing; bit 0x800 set once hit (0x01010C00, later 0x00000C00)
//   A+156             bounding radius (2.5 for a lamp post), A+172: 0x00FF0003 standing
// A lamp tied to a prop is found by the prop's standing position (exact float match + this pattern), then read
// every frame: hit -> the lamp flickers and goes out (or falls with the post, KnockedLamp = 1). When the game puts
// the post back, it is found standing again and the lamp is lit again. The search runs on a worker thread:
// first in the memory blocks props were found in before, the whole address space at most every 15 s.


static bool ReadProp(const unsigned char* a, float* f /* 60 floats from A-48 */)
{
    return SafeCopy(f, a - 48, 240);
}
static unsigned U32(const float* f, int i) { unsigned u; memcpy(&u, &f[i], 4); return u; }
// f[12] = A+0. Offsets: A+140 = f[12 + 35], A+156 = f[12 + 39], A+172 = f[12 + 43]
static bool PropStanding(const float* f, const float* T)
{
    if (f[12] != T[0] || f[13] != T[1] || f[14] != T[2] || f[15] != 1.0f) return false;
    for (int k = 16; k < 24; ++k) if (f[k] != 0.0f) return false;
    unsigned fl = U32(f, 47);   // standing: not hit (other prop kinds have other flag bits)
    if ((fl & 0x800) || !(fl & 0x400) || (fl & 0xFF)) return false;
    float r1 = f[4] * f[4] + f[5] * f[5] + f[6] * f[6];
    return r1 > 0.9f && r1 < 1.1f;
}
// Other kinds of props may use other flag bits: a prop found by its matrix alone ("loose", only inside the memory the
// game keeps its props in, standing still) is judged by its position and its up axis only.
static bool PropLooseStanding(const float* f, const float* T)
{
    if (f[12] != T[0] || f[13] != T[1] || f[14] != T[2] || f[15] != 1.0f) return false;
    for (int k = 16; k < 24; ++k) if (f[k] != 0.0f) return false;   // standing still (render copies hold pointers there)
    for (int r = 0; r < 3; ++r) {
        float l = f[r * 4] * f[r * 4] + f[r * 4 + 1] * f[r * 4 + 1] + f[r * 4 + 2] * f[r * 4 + 2];
        if (!(l > 0.98f && l < 1.02f)) return false;
    }
    float d01 = f[0] * f[4] + f[1] * f[5] + f[2] * f[6], d12 = f[4] * f[8] + f[5] * f[9] + f[6] * f[10];
    return fabsf(d01) < 0.02f && fabsf(d12) < 0.02f;   // a rotation
}

// still the same prop (standing or hit): the pattern holds and it is near where it stood
static bool PropAlive(const float* f, const float* T, bool loose)
{
    if (f[15] != 1.0f) return false;
    unsigned fl = U32(f, 47);
    if (!loose && (!(fl & 0x400) || (fl & 0xFF))) return false;
    for (int r = 0; r < 3; ++r) {
        float l = f[r * 4] * f[r * 4] + f[r * 4 + 1] * f[r * 4 + 1] + f[r * 4 + 2] * f[r * 4 + 2];
        if (!(l > 0.8f && l < 1.2f)) return false;
    }
    float dx = f[12] - T[0], dy = f[13] - T[1], dz = f[14] - T[2];
    return dx * dx + dy * dy + dz * dz < 40.0f * 40.0f;
}
// 2.2.0-dev.139: the hit flag alone is not a knock: dev.138's log had two posts flagged 0x800 with the car 11 m off,
// not moved (0.00 m) and upright (1.000, 0.998), and they went out (the user: lamps out driving past). The game sets it
// when its physics wakes the prop (a near car, a light touch). Knocked = moved 0.3 m or tipped past 14 degrees, both
// kinds; a flagged post still standing is logged (the first 20)
static int g_propFlagOnly;
static bool PropHit(const float* f, const float* T, bool loose)
{
    float dx = f[12] - T[0], dy = f[13] - T[1], dz = f[14] - T[2];
    if (dx * dx + dy * dy + dz * dz > 0.3f * 0.3f) return true;
    if (f[5] < 0.97f) return true;   // tipped over
    if (!loose && (U32(f, 47) & 0x800) && g_propFlagOnly < 20) {
        static const float* seen[20];
        bool known = false;
        for (int k = 0; k < g_propFlagOnly; ++k) if (seen[k] == T) known = true;
        if (!known) { seen[g_propFlagOnly++] = T;
            Log("props: a post at %.1f %.1f %.1f flagged hit by the game but standing (moved %.2f m, up %.3f): kept lit",
                T[0], T[1], T[2], sqrtf(dx * dx + dy * dy + dz * dz), f[5]); }
    }
    return false;
}

// 2.2.0-dev.145: a post flagged hit (0x800) but not moved: its memory snapshotted (A-48 .. A+352) and compared 2 s later
// (8 a session): what the game changes in a knocked post's instance when its position here stays (the user: a post lying
// on the road, its lamp lit; the log: "flagged hit but standing", never knocked)
struct PropFlagWatch { unsigned char* a; int lamp; DWORD at; unsigned w[100]; };
static PropFlagWatch g_propFW[8];
static int g_propFWN;
static void PropFlagWatchStart(unsigned char* a, int lamp)
{
    if (g_propFWN >= 8) return;
    PropFlagWatch& W = g_propFW[g_propFWN];
    if (!SafeCopy(W.w, a - 48, 400)) return;
    W.a = a; W.lamp = lamp; W.at = GetTickCount() | 1;
    ++g_propFWN;
}
static void PropFlagWatchTick()
{
    DWORD now = GetTickCount();
    for (int k = 0; k < g_propFWN; ++k) {
        PropFlagWatch& W = g_propFW[k];
        if (!W.at || now - W.at < 2000) continue;
        W.at = 0;
        unsigned w[100];
        if (!SafeCopy(w, W.a - 48, 400)) { Log("props: flag watch lamp %d (%p): its memory not readable 2 s on", W.lamp, W.a); continue; }
        char b[1400]; int n = 0, ch = 0;
        for (int i = 0; i < 100 && n < (int)sizeof(b) - 48; ++i) if (w[i] != W.w[i]) {
            ++ch;
            if (ch <= 24) n += _snprintf(b + n, sizeof(b) - 1 - n, " A%+d:%08x>%08x", i * 4 - 48, W.w[i], w[i]);
        }
        b[n] = 0;
        float p[3]; memcpy(p, &w[12], 12);
        Log("props: flag watch lamp %d (%p) 2 s on: %d words changed, at %.2f %.2f %.2f, flags %08x:%s", W.lamp, W.a, ch, p[0], p[1], p[2], w[47], n ? b : " none");
    }
}

// ---- worker: find standing props by position
struct PropFind { float T[3]; unsigned char* addr; int loose; int isNear; };   // (2.2.0-dev.143: near: within 80 m of the camera)
static CRITICAL_SECTION g_propLock;
static PropFind g_propReq[256], g_propRes[256];
static int g_propReqN, g_propResN;
static unsigned char* g_propPool[16];   // allocations the game keeps its props in (learnt from exact matches)
static volatile LONG g_propPoolN;
static DWORD g_propLastFull;
static volatile LONG g_propThreadOn, g_propSearches, g_propFound, g_propFull;

static bool InPool(const unsigned char* a)
{
    MEMORY_BASIC_INFORMATION mi;
    if (VirtualQuery(a, &mi, sizeof(mi)) != sizeof(mi)) return false;
    for (int i = 0; i < g_propPoolN; ++i) if (g_propPool[i] == (unsigned char*)mi.AllocationBase) return true;
    return false;
}

static void PropScan(unsigned char* base, size_t size, PropFind* q, int n, bool* found, bool pool)
{
    __try {
        const unsigned* u = (const unsigned*)base;
        size_t cnt = size / 4;
        unsigned lo = 0xFFFFFFFFu, hi = 0;   // quick reject: outside the range of the x values looked for
        for (int k = 0; k < n; ++k) {
            unsigned x = ((const unsigned*)q[k].T)[0];
            if (x < lo) lo = x;
            if (x > hi) hi = x;
        }
        for (size_t i = 12; i + 48 < cnt; ++i) {
            if (u[i] - lo > hi - lo) continue;
            for (int k = 0; k < n; ++k) {
                if (found[k]) continue;
                const unsigned* t = (const unsigned*)q[k].T;
                if (u[i] != t[0] || u[i + 1] != t[1] || u[i + 2] != t[2]) continue;
                float f[60];
                unsigned char* a = (unsigned char*)(u + i);
                if (!ReadProp(a, f)) continue;
                if (PropStanding(f, q[k].T)) { q[k].addr = a; q[k].loose = 0; found[k] = true; }
                else if (pool && PropLooseStanding(f, q[k].T)) { q[k].addr = a; q[k].loose = 1; found[k] = true; }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void PropLearnPool(unsigned char* a)
{
    MEMORY_BASIC_INFORMATION mi;
    if (VirtualQuery(a, &mi, sizeof(mi)) != sizeof(mi)) return;
    unsigned char* ab = (unsigned char*)mi.AllocationBase;
    for (int i = 0; i < g_propPoolN; ++i) if (g_propPool[i] == ab) return;
    int slot = g_propPoolN < 16 ? (int)InterlockedIncrement(&g_propPoolN) - 1 : (int)(GetTickCount() % 16);
    g_propPool[slot] = ab;
    Log("props: the game keeps props in the memory allocation at %p", ab);
}

// every committed read/write region of the allocation at ab
static void ScanAllocation(unsigned char* ab, PropFind* q, int n, bool* found)
{
    MEMORY_BASIC_INFORMATION mi;
    unsigned char* a = ab;
    while (VirtualQuery(a, &mi, sizeof(mi)) == sizeof(mi) && mi.AllocationBase == ab) {
        if (mi.State == MEM_COMMIT && (mi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) && !(mi.Protect & PAGE_GUARD))
            PropScan((unsigned char*)mi.BaseAddress, mi.RegionSize, q, n, found, true);
        a = (unsigned char*)mi.BaseAddress + mi.RegionSize;
    }
}

// 2.2.0-dev.143: a probe (the user: one block's posts never found, its lamps went out by the game-lamp path): a tied
// lamp near the camera still not found after a whole scan: every place in memory within 0.1 m of where its post should
// be is logged (address, position, its pattern), to see why the exact match fails. 6 lamps a session at most
static volatile LONG g_propProbeOn;
static float g_propProbeT[3];
static int g_propProbeLamp;
static void PropProbe()
{
    float T[3];
    memcpy(T, g_propProbeT, 12);
    int lamp = g_propProbeLamp, hits = 0;
    unsigned char* a = 0;
    MEMORY_BASIC_INFORMATION mi;
    while ((size_t)a < 0xFFFF0000u && VirtualQuery(a, &mi, sizeof(mi)) == sizeof(mi)) {
        unsigned char* next = (unsigned char*)mi.BaseAddress + mi.RegionSize;
        if (mi.State == MEM_COMMIT && mi.Type == MEM_PRIVATE && (mi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) && !(mi.Protect & PAGE_GUARD)) {
            __try {
                const float* u = (const float*)mi.BaseAddress;
                size_t cnt = mi.RegionSize / 4;
                for (size_t i = 12; i + 48 < cnt && hits < 8; ++i) {
                    if (!(fabsf(u[i] - T[0]) <= 0.1f && fabsf(u[i + 1] - T[1]) <= 0.1f && fabsf(u[i + 2] - T[2]) <= 0.1f)) continue;   // (dev.145: NaN out)
                    float f[60];
                    unsigned char* p = (unsigned char*)(u + i);
                    if (!ReadProp(p, f)) continue;
                    ++hits;
                    Log("props: probe lamp %d: at %p (%s): %.4f %.4f %.4f (off %.4f %.4f %.4f) w %.3f, up %.3f, still %d, flags %08x %08x, radius %.2f; standing %d, loose %d",
                        lamp, p, InPool(p) ? "in a known pool" : "not in a known pool", f[12], f[13], f[14], f[12] - T[0], f[13] - T[1], f[14] - T[2],
                        f[15], f[5], f[16] == 0 && f[17] == 0 && f[18] == 0 && f[19] == 0, U32(f, 47), U32(f, 55), f[51],
                        (int)PropStanding(f, T), (int)PropLooseStanding(f, T));
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {}
        }
        if (next <= a) break;
        a = next;
    }
    Log("props: probe lamp %d (its post at %.3f %.3f %.3f): %d places within 0.1 m%s", lamp, T[0], T[1], T[2], hits, hits >= 8 ? " (8 shown)" : "");
}

static DWORD WINAPI PropThread(void*)
{
    static PropFind q[256];
    for (;;) {
        Sleep(400);
        int n;
        EnterCriticalSection(&g_propLock);
        n = g_propReqN;
        memcpy(q, g_propReq, n * sizeof(PropFind));
        g_propReqN = 0;
        LeaveCriticalSection(&g_propLock);
        if (g_propProbeOn == 1) { PropProbe(); g_propProbeOn = 2; }
        if (!n) continue;
        InterlockedIncrement(&g_propSearches);
        bool found[256] = {};
        for (int k = 0; k < n; ++k) { q[k].addr = 0; q[k].loose = 0; }
        // the allocations props were found in before (fast)
        for (int r = 0; r < g_propPoolN; ++r) ScanAllocation(g_propPool[r], q, n, found);
        int left = 0;
        for (int k = 0; k < n; ++k) if (!found[k]) ++left;
        // everything (slow), at most every 15 s: exact matches teach where the pool is. 1.65: a whole scan that found
        // nothing waits twice as long next time (to 2 min): a prop not in memory (its area not loaded) had the whole
        // address space read every 15 s for as long as the game ran; the known pools are still read every 0.4 s
        static DWORD gap = 15000;
        // (2.2.0-dev.143: a post near the camera not found: the whole scan every 15 s, the gap not grown: a block streamed
        // in has its props in an allocation not known yet)
        bool nearLeft = false;
        for (int k = 0; k < n; ++k) if (!found[k] && q[k].isNear) nearLeft = true;
        if (left && GetTickCount() - g_propLastFull > (nearLeft ? 15000u : gap)) {
            InterlockedIncrement(&g_propFull);
            g_propLastFull = GetTickCount();
            int before = 0;
            for (int k = 0; k < n; ++k) if (found[k]) ++before;
            unsigned char* a = 0;
            HMODULE self = 0;
            GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)&PropThread, &self);
            MEMORY_BASIC_INFORMATION mi;
            while ((size_t)a < 0xFFFF0000u && VirtualQuery(a, &mi, sizeof(mi)) == sizeof(mi)) {
                unsigned char* next = (unsigned char*)mi.BaseAddress + mi.RegionSize;
                if (mi.State == MEM_COMMIT && mi.Type == MEM_PRIVATE && (mi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) &&
                    !(mi.Protect & PAGE_GUARD) && (HMODULE)mi.AllocationBase != self)
                    PropScan((unsigned char*)mi.BaseAddress, mi.RegionSize, q, n, found, InPool((unsigned char*)mi.BaseAddress));
                if (next <= a) break;
                a = next;
            }
            for (int k = 0; k < n; ++k) if (found[k] && !q[k].loose) PropLearnPool(q[k].addr);
            // with a pool known now, the rest may be loose matches in it
            bool again = false;
            for (int k = 0; k < n; ++k) if (!found[k]) again = true;
            if (again) for (int r = 0; r < g_propPoolN; ++r) ScanAllocation(g_propPool[r], q, n, found);
            int after = 0;
            for (int k = 0; k < n; ++k) if (found[k]) ++after;
            gap = after > before ? 15000 : (gap < 60000 ? gap * 2 : 120000);
        }
        EnterCriticalSection(&g_propLock);
        for (int k = 0; k < n; ++k)
            if (found[k] && g_propResN < 256) {
                g_propRes[g_propResN++] = q[k];
                if (!q[k].loose) PropLearnPool(q[k].addr);
                InterlockedIncrement(&g_propFound);
            }
        LeaveCriticalSection(&g_propLock);
    }
}

static bool PropRequest(const float* T, bool isNear)
{
    if (!InterlockedExchange(&g_propThreadOn, 1)) {
        InitializeCriticalSection(&g_propLock);
        CloseHandle(CreateThread(0, 0, PropThread, 0, 0, 0));
    }
    EnterCriticalSection(&g_propLock);
    bool dup = false, ok = true;
    for (int i = 0; i < g_propReqN && !dup; ++i) dup = !memcmp(g_propReq[i].T, T, 12);
    if (!dup && g_propReqN < 256) { memcpy(g_propReq[g_propReqN].T, T, 12); g_propReq[g_propReqN].addr = 0; g_propReq[g_propReqN].isNear = isNear; ++g_propReqN; }
    else if (!dup) ok = false;
    LeaveCriticalSection(&g_propLock);
    return ok;
}

// ---- every frame (render thread): results in, every tied lamp near the camera checked
// 2.2.0-dev.143: the posts looked for, nearest first. Before, every lamp due asked in index order, all every 2 s in step:
// with more than 256 waiting (1508 lamps from templates, far ones never found) the same first 256 by index went every
// time, the rest dropped: one block's posts were never looked for (the user: its lamps went out by the game-lamp path)
struct PropWant { int i; float d2; };
static PropWant g_propWant[kMaxMap];
static DWORD g_propSearchFrom[kMaxMap];
static unsigned g_propDropped, g_propAsked;
static int g_propProbed[6], g_propProbedN;
static void PropTick()
{
    DWORD now = GetTickCount();
    int wantN = 0;
    if (g_propThreadOn) {
        EnterCriticalSection(&g_propLock);
        for (int r = 0; r < g_propResN; ++r)
            for (int i = 0; i < g_mapCount; ++i) {
                MapLamp& L = g_map[i];
                if (!L.hasObj || L.obj[0] != g_propRes[r].T[0] || L.obj[1] != g_propRes[r].T[1] || L.obj[2] != g_propRes[r].T[2]) continue;
                L.propAddr = g_propRes[r].addr;
                L.propLoose = g_propRes[r].loose;
                if (L.propState != PS_LIT) {
                    float f[60];
                    if (L.propLoose && ReadProp(L.propAddr, f))
                        Log("props: lamp %d tied to its prop at %p (standing, by its matrix; flags %08x %08x)", i + 1, L.propAddr, U32(f, 47), U32(f, 55));
                    else Log("props: lamp %d tied to its prop at %p (standing)", i + 1, L.propAddr);
                }
                L.propState = PS_LIT;
                g_propSearchFrom[i] = 0;   // (2.2.0-dev.143)
            }
        g_propResN = 0;
        LeaveCriticalSection(&g_propLock);
    }
    for (int i = 0; i < g_mapCount; ++i) {
        MapLamp& L = g_map[i];
        if (!L.hasObj) { L.propState = PS_NONE; L.propFade = 1; continue; }
        float farM = g_p[P_LAMP_REACH].v + g_p[P_LAMP_RADIUS].v + 50;
        if (farM < 300) farM = 300;
        if (g_camKnown && Dist2(L.obj, g_cam[3]) > farM * farM) continue;   // far away: left as it is
        float f[60];
        if (L.propAddr) {
            bool alive = ReadProp(L.propAddr, f) && PropAlive(f, L.obj, L.propLoose != 0);
            if (alive) {   // 2.2.0-dev.138: moved but standing still, upright, not flagged hit: the game's memory holds
                // another prop now (its instances are reused as the city streams): not a knock (the user: lamps out driving
                // past); looked for again
                float dx = f[12] - L.obj[0], dy = f[13] - L.obj[1], dz = f[14] - L.obj[2];
                bool moved = dx * dx + dy * dy + dz * dz > 0.3f * 0.3f, still = true;
                for (int k = 16; k < 24; ++k) if (f[k] != 0.0f) still = false;
                bool flagged = !L.propLoose && (U32(f, 47) & 0x800) != 0;
                if (moved && still && f[5] > 0.97f && !flagged) {
                    Log("props: lamp %d: its prop's memory now holds another (at %.1f %.1f %.1f, %.1f m away, standing): looked for again",
                        i + 1, f[12], f[13], f[14], sqrtf(dx * dx + dy * dy + dz * dz));
                    alive = false;
                    if (L.propState == PS_KNOCKED) L.propState = PS_LIT;
                }
            }
            bool flaggedNow = alive && !L.propLoose && (U32(f, 47) & 0x800) != 0;
            if (flaggedNow && !L.propFlagAt) {
                L.propFlagAt = now | 1;
                PropFlagWatchStart(L.propAddr, i + 1);
                // 2.2.0-dev.147: the flag came with the player's car near: a hit (dev.146's log: posts flagged one after
                // another along the road as the user drove through them, their instances never changing: kept lit)
                float cd = -1;
                if (g_carNowFrame && g_frame + 1 - g_carNowFrame < 30) { float ex = g_carNow[0] - L.obj[0], ez = g_carNow[2] - L.obj[2]; cd = sqrtf(ex * ex + ez * ez); }
                // (2.2.0-dev.341: and the car touching its post (GlCarHitTick's box): the user, lamp 2425 out driving by
                // 4.2 m off, flagged, its post not moved in 2 s; hit for real 6 s later; lamp 2386 the same at 5.7 m)
                // (2.2.0-dev.342: the car in its post (glCarDeep), not only near it (glCarHit, + 0.6 m): lamp 2425 out at
                // 2.8 m, "touching it", hit 7 s later)
                bool touched = L.glCarDeep && g_frame + 1 - L.glCarDeep < 120;
                L.propFlagCar = cd >= 0 && cd < 8.0f && touched;
                static int flagLog;
                if (flagLog < 40) { ++flagLog; Log("props: lamp %d: its post flagged hit, the player's car %.1f m away%s: %s", i + 1, cd, touched ? ", touching it" : "", L.propFlagCar ? "knocked" : "kept lit"); }
            }
            if (!flaggedNow) L.propFlagCar = 0;
            // (2.2.0-dev.145: the flag with the player's car in its post, this second: knocked at once (the game moves it
            // a few frames later))
            bool carOn = flaggedNow && ((L.glCarDeep && g_frame + 1 - L.glCarDeep < 120) || L.propFlagCar);   // (dev.342: glCarDeep, was glCarHit)
            if (alive) {
                if (!carOn && !PropHit(f, L.obj, L.propLoose != 0)) {
                    if (!flaggedNow) L.propFlagAt = 0;
                    if (!flaggedNow && L.glCarDeep && g_frame + 1 - L.glCarDeep > 480) L.glCarDeep = 0;   // (2.2.0-dev.147: standing, not hit)
                    // standing: where the lamp sits in the prop's own axes (it may have been moved in the editor)
                    float d[3] = { L.p[0] - f[12], L.p[1] - f[13], L.p[2] - f[14] };
                    for (int r = 0; r < 3; ++r) L.propLocal[r] = d[0] * f[r * 4] + d[1] * f[r * 4 + 1] + d[2] * f[r * 4 + 2];
                    if (L.propState == PS_KNOCKED || L.propState == PS_GONE) Log("props: lamp %d: its prop stands again", i + 1);
                    L.propState = PS_LIT;
                } else {
                    if (L.propState == PS_LIT) {
                        L.propFlicker = now + 450;
                        float dx = f[12] - L.obj[0], dy = f[13] - L.obj[1], dz = f[14] - L.obj[2];
                        Log("props: lamp %d: its prop was knocked down (moved %.2f m, up %.3f, flags %08x, %s%s; the camera %.0f m away)", i + 1,
                            sqrtf(dx * dx + dy * dy + dz * dz), f[5], U32(f, 47), L.propLoose ? "by its matrix" : "exact",
                            carOn ? ", flagged with the car in it" : "", sqrtf(Dist2(L.obj, g_cam[3])));
                    }
                    L.propState = PS_KNOCKED;
                }
                memcpy(L.propM, f, 16 * sizeof(float));
                continue;
            }
            // the instance is gone (streamed out, or a hit prop removed): look for it standing again
            // 2.2.0-dev.145: a post flagged hit whose instance then goes (the game takes a knocked post out and drops a
            // loose one of its own): out, not looked for lit (before: a lit lamp over the post lying on the road). It is lit
            // again when its post is found standing
            {
                static int lostLog;
                float cd = g_camKnown ? sqrtf(Dist2(L.obj, g_cam[3])) : -1;
                if (L.propState == PS_LIT && L.propFlagAt) {
                    Log("props: lamp %d: its post, flagged hit %.1f s ago, gone from memory: out (the camera %.0f m away)", i + 1, (now - L.propFlagAt) / 1000.0f, cd);
                    L.propFlicker = now + 450;
                    L.propState = PS_KNOCKED;
                } else if (L.propState == PS_LIT && cd >= 0 && cd < 60 && lostLog < 30) {
                    ++lostLog;
                    Log("props: lamp %d: its post's instance gone, not flagged (the camera %.0f m away): looked for again, lit", i + 1, cd);
                }
            }
            L.propAddr = 0;
            L.propFlagAt = 0;
            L.propFlagCar = 0;
            if (L.propState == PS_KNOCKED) L.propState = PS_GONE;
            else if (L.propState != PS_GONE) L.propState = PS_SEARCH;
        }
        if (L.propState == PS_NONE) L.propState = PS_SEARCH;
        if (!g_propSearchFrom[i]) g_propSearchFrom[i] = now | 1;
        if ((LONG)(now - L.propNext) >= 0) { g_propWant[wantN].i = i; g_propWant[wantN].d2 = g_camKnown ? Dist2(L.obj, g_cam[3]) : 0; ++wantN; }
    }
    if (wantN) {
        std::sort(g_propWant, g_propWant + wantN, [](const PropWant& a, const PropWant& b) { return a.d2 < b.d2; });
        for (int w = 0; w < wantN; ++w) {
            MapLamp& L = g_map[g_propWant[w].i];
            if (PropRequest(L.obj, g_propWant[w].d2 < 80.0f * 80.0f)) { L.propNext = now + 2000; ++g_propAsked; }
            else { L.propNext = now + 300; g_propDropped += wantN - w; break; }   // (full: the rest again soon, nearest first)
        }
    }
    PropFlagWatchTick();
    // a probe: the nearest tied lamp within 30 m still searched for 25 s, a whole scan done since
    static LONG fullAt;
    static DWORD logAt;
    if (g_propProbeOn != 1 && g_propProbedN < 6) {
        int best = -1; float bd = 30.0f * 30.0f;
        for (int i = 0; i < g_mapCount; ++i) {
            const MapLamp& L = g_map[i];
            if (!L.hasObj || L.propAddr || !g_propSearchFrom[i] || now - g_propSearchFrom[i] < 25000) continue;
            bool done = false;
            for (int k = 0; k < g_propProbedN; ++k) if (g_propProbed[k] == i) done = true;
            if (done) continue;
            float d = Dist2(L.obj, g_cam[3]);
            if (d < bd) { bd = d; best = i; }
        }
        if (best >= 0 && g_propFull > fullAt) {
            fullAt = g_propFull;
            g_propProbed[g_propProbedN++] = best;
            memcpy(g_propProbeT, g_map[best].obj, 12); g_propProbeLamp = best + 1;
            g_propProbeOn = 1;
        }
    }
    if (now - logAt > 15000) {
        logAt = now;
        int searching = 0, nearS = 0, lit = 0;
        for (int i = 0; i < g_mapCount; ++i) {
            const MapLamp& L = g_map[i];
            if (!L.hasObj) continue;
            if (L.propAddr) { ++lit; continue; }
            ++searching;
            if (g_camKnown && Dist2(L.obj, g_cam[3]) < 80.0f * 80.0f) ++nearS;
        }
        Log("props: tied lamps with their post found %d, looked for %d (%d within 80 m); asked %u, put off (the queue full) %u; whole scans %ld, pools %ld",
            lit, searching, nearS, g_propAsked, g_propDropped, g_propFull, g_propPoolN);
        g_propAsked = g_propDropped = 0;
    }
}

// shown power (0..1) and where the light is, for a tied map lamp
static float PropLight(MapLamp& L, float* pos)
{
    memcpy(pos, L.p, 12);
    if (!L.hasObj || L.breakable == 2) return 1;   // (2.2.0-dev.80: made unbreakable: always lit where it is)
    DWORD now = GetTickCount();
    bool follow = g_p[P_KNOCK].v > 0.5f;
    float target = 1;
    // 2.2.0-dev.140: a knocked-down lamp is out either way (the user: knocked lamps no light at all); "falls with the
    // post" now only moves its editor dot with the post
    if (L.propState == PS_KNOCKED) {
        if (follow) {
            const float* f = L.propM;
            for (int j = 0; j < 3; ++j) pos[j] = f[12 + j] + L.propLocal[0] * f[j] + L.propLocal[1] * f[4 + j] + L.propLocal[2] * f[8 + j];
        }
        target = 0;
    } else if (L.propState == PS_GONE) target = 0;
    L.propFade += (target - L.propFade) * 0.25f;
    float k = L.propFade;
    if ((LONG)(L.propFlicker - now) > 0) k *= ((now / 40) % 3) ? 1.0f : 0.15f;   // the bulb flickers as the post goes down
    return k;
}
