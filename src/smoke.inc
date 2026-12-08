// ---------------------------------------------------------------- dev.54: tyre smoke (NewLook.hlsl: VS_Smoke, PS_Smoke)
// DroneCam 0.61 says where the rear wheels touch the road and how much they smoke (a burnout, a drift: DroneCam_GetSmoke).
// Here: puffs born there, carried a little with the car, slowed by the air, rising, growing and thinning over SmokeLife
// seconds (simulated on the CPU, a frame at a time), sorted far to near, drawn in the air pass (after the trails) as
// round soft puffs facing the eye: their density by a noise (a puff's own), lit by our sun (a ball's light: brighter on
// the sun's side, darker inside), the sky and the scene round them; soft against what stands behind (the depth) and near
// the eye. Blended dest x (1 - a) + c. Constants b10: (puffs, -, -, -), then 2 a puff: (place, radius), (alpha, seed, age / life, -).
typedef int(__cdecl* DcSmokeFn)(float* out12);
// 2.2.0-dev.202: + kind (0 smoke, 1 the wheels' spray on a wet road), grow (its radius' growth: the size setting it was
// born with)
struct Puff { float p[3], v[3], age, life, s0, seed, a0, ground, grow; int kind; };
static const int kSmMax = 2000;   // (dev.55: more, thinner puffs: a cloud, not balls; 2.2.0-dev.202: 1000 -> 2000 with the spray; the shader's SmP[4000])
static Puff g_sm[kSmMax];
static int g_smN;
static float g_smAcc[2];
static unsigned g_smRnd = 12345;
static ID3D11Buffer* g_smCb;
static ID3D11BlendState* g_smBlend;
static ID3D11BlendState* g_smBlendHalf;   // (dev.57b: into the half-size target: its alpha too (the cover), or nothing was laid over)
static HalfRT g_smRT; static UINT g_smRtW, g_smRtH;   // (dev.57: the smoke drawn at half size, then laid over the scene)
static float g_smData[4 + 8 * kSmMax];
static LARGE_INTEGER g_smLast;
static float SmRand() { g_smRnd = g_smRnd * 1664525u + 1013904223u; return (g_smRnd >> 8) * (1.0f / 16777216.0f); }

// (dev.204: kind 2: the drops thrown off the tyre: a streak along its motion, its half-width s0 widening a little)
static float PuffR(const Puff& q) { return q.kind == 2 ? q.s0 + q.grow * q.age : q.s0 + q.grow * (q.kind ? 0.25f + 0.8f * sqrtf(q.age) : 0.4f + 1.3f * sqrtf(q.age)); }

// 2.2.0-dev.202: the wheels' spray on a wet road (the user: as in Driveclub, the mist behind the cars in the rain): the
// player's car (DroneCam's frame: its 4 wheels, the rear ones most) and the traffic's (carlights.inc: their places, speed,
// bounds; the rear wheels, the front a little), from ~25 km/h, more with the speed and the road's wetness (WET: 65, the
// weather sets it). Thrown up, back and out, slowed hard by the air (the wind), settling slowly, spreading into a cloud
// that hangs behind; drawn as the smoke's puffs (kind 1: its own look, PS_Smoke)
typedef int(__cdecl* DcNitroFn)(float* out18);
static float g_spAccP[4], g_spAccD[4], g_spAccT[128][4];
// 2.2.0-dev.204: two kinds (the user: dev.203 was a small smoke): 1 the mist (our texture's torn clumps, R), 2 the drops
// thrown back off the tyre (its streaks, G; flying, falling, gone at the road); neither taken by the wind any more (the
// user: blown half across the map): they slow to still air
// 2.2.0-dev.225: how much of the car's own speed a puff keeps (the traffic's: SprayTrafficCarry (555), 0.1: the user: it
// followed its car; it should come up where the wheels are and stay there)
static float g_spCarry = 1.0f;
static void SprayEmitOne(const float* wp, const float* v, const float* fwd, const float* right, float side, float spf, float W, int kind)
{
    if (g_smN >= kSmMax) return;   // (full: the spray waits; the smoke takes the oldest)
    Puff& q = g_sm[g_smN++];
    float size = g_p[534].v, L = g_p[535].v, k = spf > 1.2f ? 1.2f : spf, k1 = spf > 1 ? 1.0f : spf;
    float r1 = SmRand(), r2 = SmRand(), r3 = SmRand(), r4 = SmRand();
    if (kind == 2) {
        float ru = SmRand(), rs = SmRand(), rb = SmRand();
        for (int j = 0; j < 3; ++j) {
            float up = j == 1 ? 1.0f : 0.0f;
            q.p[j] = wp[j] + up * (0.06f + 0.18f * r1) - fwd[j] * (0.3f + 0.2f * r2) + right[j] * side * (0.12f * r3);
            q.v[j] = v[j] * (0.5f + 0.15f * r4) * g_spCarry + up * (0.8f + 2.6f * ru) * k + right[j] * side * (0.3f + 1.8f * rs) * k - fwd[j] * (0.5f + 2.0f * rb) * k;
        }
        q.ground = wp[1];
        q.age = 0; q.life = 0.25f + 0.4f * SmRand();
        q.s0 = (0.18f + 0.12f * SmRand()) * size * g_p[539].v; q.grow = 0.25f * size * g_p[539].v;   // (dev.210: the texture's clusters smaller in their cells now)   // (dev.209: x SprayDropSize)   // (dev.208: half: too big, the user)
        q.seed = SmRand(); q.kind = 2;
        q.a0 = (0.12f + 0.12f * k1) * (0.6f + 0.4f * W) * g_p[540].v;   // (dev.209: x2 (hardly seen at half size, the user); x SprayDropVis)   // (dev.205: half: walls of white, the user)
        return;
    }
    for (int j = 0; j < 3; ++j) {
        float up = j == 1 ? 1.0f : 0.0f;
        q.p[j] = wp[j] + up * (0.12f + 0.2f * r1) - fwd[j] * (0.3f + 0.4f * r2) + right[j] * side * (0.05f + 0.15f * r3);
        q.v[j] = v[j] * (0.3f + 0.2f * r4) * g_spCarry + up * (0.2f + 0.6f * SmRand()) * k + right[j] * side * (0.2f + 0.7f * SmRand()) * k;
    }
    q.ground = wp[1];
    q.age = 0; q.life = L * (0.4f + 0.6f * SmRand());
    q.s0 = (0.2f + 0.12f * SmRand()) * size * g_p[542].v; q.grow = size * g_p[542].v * (0.55f + 0.3f * SmRand());   // (dev.209: x SprayMistSize)   // (dev.205: wider, overlapping: a veil)
    q.seed = SmRand(); q.kind = 1;
    q.a0 = (0.012f + 0.02f * k1) * (0.6f + 0.4f * W) * g_p[543].v;   // (dev.209: x SprayMistVis)   // (dev.205: fainter, more of them: the traffic's were puffs of smoke on the road, the user)   // (dev.204: the texture's clumps have holes: more than dev.203's)
}
// (dev.207: born at a moment within the frame: where the wheel was then, moved on since by its own speed)
static void SprayBack(int n0, const float* carV, float dt)
{
    if (g_smN <= n0) return;
    Puff& q = g_sm[g_smN - 1];
    float t = SmRand() * dt;
    for (int j = 0; j < 3; ++j) q.p[j] += (q.v[j] - carV[j]) * t;
    q.age = t;
}
static void SprayEmit(float dt, float W)
{
    float amount = g_p[533].v;
    // the player's car
    static DcNitroFn getF; static bool tried;
    if (!tried) { tried = true; HMODULE m = GetModuleHandleA("version.dll"); if (m) getF = (DcNitroFn)GetProcAddress(m, "DroneCam_GetNitro"); }
    float o[18];
    g_spCarry = g_p[559].v;   // (2.2.0-dev.227: SprayPlayerCarry: at speed it was left too far behind to be seen, the user)
    if (getF && getF(o)) {
        const float *cp = o + 3, *cr = o + 6, *cf = o + 12;
        // (dev.208: its velocity from its place frame to frame (smoothed ~0.1 s), not the physics': in a crash that kept
        // going, and the spray flew on forward; a jump of over 80 m/s: a reset)
        static float lastP[3], vs[3]; static bool have;
        if (dt > 0) {
            float d[3] = { cp[0] - lastP[0], cp[1] - lastP[1], cp[2] - lastP[2] };
            float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            // (2.2.0-dev.228: a reset only for a jump of over 25 m: at 180 km/h (50 m/s) the place, updated by the game's
            // own steps, now and then moved two of them in one of our frames: over 80 m/s, reset to 0: no spray, the user)
            if (!have || dl > 25.0f) { vs[0] = vs[1] = vs[2] = 0; have = true; }
            else { float k = 1.0f - expf(-dt / 0.1f); for (int j = 0; j < 3; ++j) vs[j] += (d[j] / dt - vs[j]) * k; }
            lastP[0] = cp[0]; lastP[1] = cp[1]; lastP[2] = cp[2];
        }
        const float* v = vs;
        float sp = sqrtf(v[0] * v[0] + v[2] * v[2]), spf = (sp - 6.0f) / 22.0f;
        spf = spf < 0 ? 0 : spf > 1.6f ? 1.6f : spf;
        for (int w = 0; w < 4; ++w) {
            if (spf <= 0) { g_spAccP[w] = g_spAccD[w] = 0; continue; }
            bool rear = w < 2;
            float side = (w & 1) ? 1.0f : -1.0f, ax = rear ? -1.35f : 1.3f;
            float wp[3] = { cp[0] + cf[0] * ax + cr[0] * side * 0.78f, cp[1], cp[2] + cf[2] * ax + cr[2] * side * 0.78f };
            g_spAccP[w] += (rear ? 12.0f : 3.0f) * amount * g_p[541].v * W * spf * dt;   // (dev.207: 22 / 6)   // (the mist)
            while (g_spAccP[w] >= 1.0f) { g_spAccP[w] -= 1.0f; int n0 = g_smN; SprayEmitOne(wp, v, cf, cr, side, spf, W, 1); SprayBack(n0, v, dt); }
            g_spAccD[w] += (rear ? 18.0f : 4.0f) * amount * g_p[538].v * W * spf * dt;   // (dev.205: 70 / 25: too much, the user)   // (dev.204: the drops)
            while (g_spAccD[w] >= 1.0f) { g_spAccD[w] -= 1.0f; int n0 = g_smN; SprayEmitOne(wp, v, cf, cr, side, spf, W, 2); SprayBack(n0, v, dt); }
        }
    }
    // the traffic (their places as last read moved on by their speed; parked ones and those not seen lately left out)
    float tk = g_p[536].v;
    if (tk <= 0 || !g_camKnown) { g_spCarry = 1.0f; return; }
    struct CarryBack { ~CarryBack() { g_spCarry = 1.0f; } } carryBack;
    g_spCarry = g_p[555].v;
    double now = NowS();
    const float* E = g_cam[3];
    for (int t = 0; t < g_carN && t < 128; ++t) {
        const Car& C = g_car[t];
        float dtc = (float)(now - C.t);
        float sp = sqrtf(C.v[0] * C.v[0] + C.v[2] * C.v[2]), spf = (sp - 6.0f) / 22.0f;
        if (C.age < 2 || C.parked || dtc > 1.0f || spf <= 0) { g_spAccT[t][0] = g_spAccT[t][1] = g_spAccT[t][2] = g_spAccT[t][3] = 0; continue; }
        spf = spf > 1.6f ? 1.6f : spf;
        float pos[3] = { C.p[0] + C.v[0] * dtc, C.p[1] + C.v[1] * dtc, C.p[2] + C.v[2] * dtc };
        float dx = pos[0] - E[0], dz = pos[2] - E[2], d = sqrtf(dx * dx + dz * dz);
        float fd = (130.0f - d) / 50.0f;
        if (fd <= 0) continue;
        fd = fd > 1 ? 1 : fd;
        float xl = sqrtf(C.x[0] * C.x[0] + C.x[1] * C.x[1] + C.x[2] * C.x[2]) + 1e-6f, zl = sqrtf(C.z[0] * C.z[0] + C.z[1] * C.z[1] + C.z[2] * C.z[2]) + 1e-6f;
        float X[3] = { C.x[0] / xl, C.x[1] / xl, C.x[2] / xl }, Z[3] = { C.z[0] / zl, C.z[1] / zl, C.z[2] / zl };
        float hw = C.hasB ? (C.bmax[0] - C.bmin[0]) * 0.5f * 0.82f : 0.8f, cx = C.hasB ? (C.bmax[0] + C.bmin[0]) * 0.5f : 0.0f;
        float len = C.hasB ? C.bmax[2] - C.bmin[2] : 4.4f;
        float zr = C.hasB ? C.bmin[2] + 0.2f * len : -1.35f, zf = C.hasB ? C.bmax[2] - 0.2f * len : 1.3f;
        for (int a = 0; a < 4; ++a) {   // (the rear axle, the front: less; a 0, 1 the mist, 2, 3 the drops (dev.204))
            float za = (a & 1) ? zf : zr;
            static const float rate[4] = { 0.0f, 0.0f, 22.0f, 6.0f };   // (dev.207: the traffic: drops only (its mist was smoke on the road, the user))   // (dev.205: the mist finer (fainter, more), the drops fewer)
            g_spAccT[t][a] += rate[a] * amount * (a < 2 ? g_p[541].v : g_p[538].v) * tk * W * spf * fd * dt;
            while (g_spAccT[t][a] >= 1.0f) {
                g_spAccT[t][a] -= 1.0f;
                float side = SmRand() < 0.5f ? -1.0f : 1.0f;
                float wp[3];
                for (int j = 0; j < 3; ++j) wp[j] = pos[j] + X[j] * (cx + side * hw) + Z[j] * za;
                wp[1] = pos[1];
                int n0 = g_smN; SprayEmitOne(wp, C.v, Z, X, side, spf, W, a < 2 ? 1 : 2); SprayBack(n0, C.v, dt);
            }
        }
    }
}
static float SprayWet() { float w = SecOn(S_WET) ? g_p[65].v : 0.0f; return w < 0 ? 0 : w > 1 ? 1 : w; }

static void SmokeSim(float dt)
{
    static DcSmokeFn get;
    static bool tried;
    if (!tried) { tried = true; HMODULE m = GetModuleHandleA("version.dll"); if (m) get = (DcSmokeFn)GetProcAddress(m, "DroneCam_GetSmoke"); }
    float amount = g_p[412].v, size = g_p[413].v, life = g_p[414].v;
    float w[12];
    float W = SprayWet();
    if (g_p[533].v > 0 && W > 0.05f) SprayEmit(dt, W);   // (2.2.0-dev.202)
    if (g_p[411].v >= 0.5f && get && get(w)) {
        // 2.2.0-dev.210: on a wet road no tyre smoke (its slip throws up water: the spray's mist instead): the angular white
        // sheets round the car in the rain were this smoke (10 s life), not the spray (the user)
        bool wetMist = g_p[533].v > 0 && W > 0.05f;
        float dryK = wetMist ? 1.0f - W : 1.0f;
        for (int k = 0; k < 2; ++k) {
            float e = w[4 * k + 3];
            if (wetMist && e > 0.01f) {
                static float acc[2];
                acc[k] += e * 25.0f * W * g_p[533].v * g_p[541].v * dt;
                float vh = sqrtf(w[8] * w[8] + w[10] * w[10]);
                float fw[3] = { vh > 0.5f ? w[8] / vh : 0.0f, 0.0f, vh > 0.5f ? w[10] / vh : 1.0f }, rt[3] = { fw[2], 0.0f, -fw[0] };
                float vv[3] = { w[8] * 0.3f, 0.0f, w[10] * 0.3f };
                while (acc[k] >= 1.0f) { acc[k] -= 1.0f; SprayEmitOne(w + 4 * k, vv, fw, rt, SmRand() < 0.5f ? -1.0f : 1.0f, 1.0f, W, 1); }
            }
            e *= dryK;
            if (e <= 0.01f) { g_smAcc[k] = 0; continue; }
            g_smAcc[k] += e * 65.0f * amount * dt;   // (dev.57: 90: too thick, the user)
            while (g_smAcc[k] >= 1.0f) {
                g_smAcc[k] -= 1.0f;
                int i = g_smN < kSmMax ? g_smN++ : -1;
                if (i < 0) {   // (full: the oldest by its share of its life goes)
                    float most = -1;
                    for (int j = 0; j < kSmMax; ++j) { float f = g_sm[j].age / g_sm[j].life; if (f > most) { most = f; i = j; } }
                }
                Puff& q = g_sm[i];
                // (dev.55: low and spreading along the ground: thrown out to the sides and back, hardly up)
                q.p[0] = w[4 * k] + (SmRand() - 0.5f) * 0.3f; q.p[1] = w[4 * k + 1] + 0.1f + SmRand() * 0.15f; q.p[2] = w[4 * k + 2] + (SmRand() - 0.5f) * 0.3f;
                q.ground = w[4 * k + 1];
                float an = SmRand() * 6.2832f, sp = 1.0f + 2.2f * SmRand();
                q.v[0] = w[8] * 0.2f + cosf(an) * sp;
                q.v[1] = 0.05f + SmRand() * 0.25f;
                q.v[2] = w[10] * 0.2f + sinf(an) * sp;
                q.age = SmRand() * dt; q.life = life * (0.7f + 0.6f * SmRand());
                q.s0 = (0.55f + 0.3f * SmRand()) * size; q.seed = SmRand();   // (dev.56: born bigger: no small balls flying out)
                q.grow = size; q.kind = 0;
                q.a0 = 0.07f + 0.13f * (e > 1.0f ? 1.0f : e);
            }
        }
    }
    // (dev.55: the air's own motion is the wind (weather.inc, the same the trees, grass, leaves, snow and rain take): a
    // puff slows to it, not to rest; a little rise, a little stir; it stays over the ground it was born on)
    float drag = expf(-dt * 1.0f), dragS = expf(-dt * 2.0f);   // (dev.202: the spray's fine water slowed harder)
    float wv[3] = { g_wind[0], 0.0f, g_wind[2] }, still[3] = { 0, 0, 0 }, dragD = expf(-dt * 0.8f);
    for (int i = 0; i < g_smN; ) {
        Puff& q = g_sm[i];
        q.age += dt;
        if (q.age >= q.life) { g_sm[i] = g_sm[--g_smN]; continue; }
        float f = q.age / q.life;
        if (q.kind == 2) {   // (dev.204: the drops: thrown, a little air drag, falling; gone at the road)
            for (int j = 0; j < 3; ++j) q.v[j] *= dragD;
            q.v[1] -= 9.8f * dt;
            for (int j = 0; j < 3; ++j) q.p[j] += q.v[j] * dt;
            if (q.p[1] < q.ground && q.v[1] < 0) { g_sm[i] = g_sm[--g_smN]; continue; }
            ++i; continue;
        }
        const float* to = q.kind ? still : wv;   // (dev.204: the spray: still air, not the wind)
        float dr = q.kind ? dragS : drag;
        for (int j = 0; j < 3; ++j) q.v[j] = to[j] + (q.v[j] - to[j]) * dr + (SmRand() - 0.5f) * dt * (q.kind ? 0.6f : 1.5f);
        q.v[1] += q.kind ? -dt * 0.5f : dt * 0.12f * (1.0f - f);   // (the spray settles, the smoke rises)
        for (int j = 0; j < 3; ++j) q.p[j] += q.v[j] * dt;
        float r = PuffR(q);
        float low = q.ground + r * (q.kind ? 0.25f : 0.3f);
        if (q.p[1] < low) { q.p[1] = low; if (q.v[1] < 0) q.v[1] = 0; }
        ++i;
    }
}

static void SmokeDraw(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth)
{
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    float dt = g_smLast.QuadPart && g_qpf.QuadPart ? (float)((now.QuadPart - g_smLast.QuadPart) / (double)g_qpf.QuadPart) : 0.0f;
    g_smLast = now;
    if (dt > 0.1f) dt = 0.1f;
    dt *= g_timeMul;   // (2.2.0-dev.537: the game's time: stopped, nothing born or moved; slow motion, slowed)
    bool sprayOn = g_p[533].v > 0;
    g_sprayCars = sprayOn && g_p[536].v > 0 && SprayWet() > 0.05f;   // (2.2.0-dev.202: the traffic's places wanted by day too)
    if (g_p[411].v < 0.5f && !sprayOn) { g_smN = 0; return; }
    if (dt > 0.0f) SmokeSim(dt);
    {
        static DWORD said; static int most, mostS;
        int ns = 0; for (int i = 0; i < g_smN; ++i) ns += g_sm[i].kind ? 1 : 0;
        if (g_smN > most) most = g_smN;
        if (ns > mostS) mostS = ns;
        if (most && GetTickCount() - said > 5000) { said = GetTickCount(); Log("smoke: up to %d puffs (of %d) the last 5 s, %d of them spray (wet %.2f)", most, kSmMax, mostS, SprayWet()); most = mostS = 0; }
    }
    if (!g_smN || !g_vsSmoke || !g_psSmoke || g_camFrame[cur] != g_frame + 1 || !g_camKnown) return;
    // 2.2.0-dev.204: our spray's texture (NewLook_textures\spray.dds, made by _NFSLight\assets\make_spray.py: R the mist,
    // G the drops; 2 x 2 cells)
    static ID3D11ShaderResourceView* sprayTex; static bool sprayTried;
    if (sprayOn && !sprayTried) {
        sprayTried = true;
        char path[MAX_PATH]; sprintf(path, "%s\\spray.dds", g_txDir);
        sprayTex = HgtLoadFile(path);
        Log("spray: %s %s", path, sprayTex ? "loaded" : "NOT loaded (the spray drawn without it)");
    }
    // far to near
    const float* E = g_cam[3];
    static int ord[kSmMax]; static float dist[kSmMax];
    for (int i = 0; i < g_smN; ++i) {
        float dx = g_sm[i].p[0] - E[0], dy = g_sm[i].p[1] - E[1], dz = g_sm[i].p[2] - E[2];
        dist[i] = dx * dx + dy * dy + dz * dz; ord[i] = i;
    }
    struct SortCtx { static int Cmp(const void* a, const void* b) { float x = dist[*(const int*)a], y = dist[*(const int*)b]; return x < y ? 1 : x > y ? -1 : 0; } };
    qsort(ord, g_smN, sizeof(int), SortCtx::Cmp);
    for (int k = 0; k < g_smN; ++k) {
        const Puff& q = g_sm[ord[k]];
        float f = q.age / q.life;
        float r = PuffR(q);
        float tin = q.kind == 2 ? 0.03f : q.kind ? 0.12f : 0.4f;
        float in = q.age < tin ? q.age / tin : 1.0f;
        float a = q.a0 * in * powf(1.0f - f, q.kind == 2 ? 1.0f : q.kind ? 1.3f : 1.5f);
        float* o = g_smData + 4 + 8 * k;
        o[0] = q.p[0]; o[1] = q.p[1]; o[2] = q.p[2]; o[3] = r;
        o[4] = a; o[5] = q.seed; o[6] = f; o[7] = 1.0f + 10.0f * q.kind;
    }
    g_smData[0] = (float)g_smN; g_smData[1] = g_p[415].v; g_smData[2] = g_p[537].v; g_smData[3] = (float)((GetTickCount64() % 1000000) / 1000.0);   // (dev.56: time, s: the noise's drift)   // (dev.55: brightness; dev.202: z the spray's brightness (the smoke's flatness 0.6 now in the shader))
    if (!g_smCb) {
        D3D11_BUFFER_DESC d = {};
        d.ByteWidth = sizeof(g_smData); d.Usage = D3D11_USAGE_DYNAMIC; d.BindFlags = D3D11_BIND_CONSTANT_BUFFER; d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(NlBuf(__FILE__, __LINE__, &d, 0, &g_smCb))) { g_smCb = 0; return; }
    }
    if (!g_smBlend) {
        D3D11_BLEND_DESC bd = {};
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA; bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO; bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = 7;
        if (FAILED(g_dev->CreateBlendState(&bd, &g_smBlend))) { g_smBlend = 0; return; }
    }
    if (!g_smBlendHalf) {
        D3D11_BLEND_DESC bd = {};
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA; bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = 15;
        if (FAILED(g_dev->CreateBlendState(&bd, &g_smBlendHalf))) g_smBlendHalf = 0;
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_smCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, g_smData, 16 + 32 * g_smN);
    ctx->Unmap(g_smCb, 0);
    // save, ours (the trails' states: no culling, no depth test), draw, back
    ID3D11Buffer* sVcb[2] = {}; ctx->VSGetConstantBuffers(5, 1, &sVcb[0]); ctx->VSGetConstantBuffers(10, 1, &sVcb[1]);
    ID3D11Buffer* sPcb = 0; ctx->PSGetConstantBuffers(5, 1, &sPcb);
    ID3D11ShaderResourceView* sVsrv = 0; ctx->VSGetShaderResources(79, 1, &sVsrv);
    // dev.56: our sun's shadow maps (PS b7, s15, t57..t66) as the leaves take them (season.inc), the rain map's tops
    ID3D11Buffer* sSsCb = 0; ctx->PSGetConstantBuffers(7, 1, &sSsCb);
    ID3D11SamplerState* sSsSm = 0; ctx->PSGetSamplers(15, 1, &sSsSm);
    ID3D11ShaderResourceView* sSs[10] = {}; ctx->PSGetShaderResources(57, 10, sSs);
    {
        bool ss = g_p[P_SS].v >= 0.5f && g_ssNearSrv && g_ssCb && g_ssDrawnFrame && g_frame + 1 - g_ssDrawnFrame <= 8;
        ID3D11ShaderResourceView* v[10] = {};
        if (ss) {
            v[0] = g_ssNearSrv;
            v[4] = g_ssFar[1].valid ? g_ssFarSrv[1][g_ssFar[1].cur] : 0; v[5] = g_ssFar[2].valid ? g_ssFarSrv[2][g_ssFar[2].cur] : 0;
            v[7] = g_ssFar[0].valid ? g_ssFarSrv[0][g_ssFar[0].cur] : 0; v[8] = g_ssC1Srv; v[9] = g_ssC2Srv;
        }
        ID3D11Buffer* cb = ss ? g_ssCb : 0;
        ctx->PSSetConstantBuffers(7, 1, &cb);
        PsSmp(ctx, 15, 1, &g_ssCmp);
        ctx->PSSetShaderResources(57, 10, v);
    }
    RainBind(ctx);
    ID3D11ShaderResourceView* sPsrv[5] = {}; ctx->PSGetShaderResources(79, 1, &sPsrv[0]); ctx->PSGetShaderResources(17, 1, &sPsrv[1]);
    ctx->PSGetShaderResources(67, 2, &sPsrv[2]); ctx->PSGetShaderResources(80, 1, &sPsrv[4]);
    ID3D11SamplerState* sSm[3] = {}; ctx->PSGetSamplers(11, 3, sSm);
    ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
    ID3D11VertexShader* sVs = 0; ctx->VSGetShader(&sVs, 0, 0);
    ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
    D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
    ID3D11RasterizerState* sRs = 0; ctx->RSGetState(&sRs);
    ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
    ctx->VSSetConstantBuffers(5, 1, &g_cb); ctx->VSSetConstantBuffers(10, 1, &g_smCb);
    ctx->PSSetConstantBuffers(5, 1, &g_cb);
    ctx->VSSetShaderResources(79, 1, &g_camRec[cur].srv);
    ctx->PSSetShaderResources(79, 1, &g_camRec[cur].srv);
    ID3D11ShaderResourceView* sGm[2] = {}; ctx->VSGetShaderResources(86, 2, sGm);   // (dev.207: the lawns' map: no spray over grass)
    {
        bool map = g_enabled && g_grassSoftSrv && g_gm[0].srv && g_grassMapFrame && g_frame + 1 - g_grassMapFrame <= 2;
        ID3D11ShaderResourceView* v[2] = { map ? g_gm[0].srv : 0, map ? g_grassSoftSrv : 0 };
        ctx->VSSetShaderResources(86, 2, v);
    }
    ctx->PSSetShaderResources(17, 1, &depth);
    ID3D11ShaderResourceView* sky[2] = { g_panoSrv[g_panoLast], g_probeSrv };
    ctx->PSSetShaderResources(67, 2, sky);
    ctx->PSSetShaderResources(80, 1, &g_hrt[6].srv);
    ID3D11ShaderResourceView* sSpr = 0; ctx->PSGetShaderResources(19, 1, &sSpr);   // (dev.204: t19 (tDiffuse's) for our spray's texture)
    ctx->PSSetShaderResources(19, 1, &sprayTex);
    g_snapUsed = g_frame;   // (2.2.0-dev.22: keep it made)
    ID3D11SamplerState* smp[3] = { g_sPoint, g_sWrap, g_sText };
    PsSmp(ctx, 11, 3, smp);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->OMSetBlendState(g_smBlend, 0, 0xffffffff);
    if (g_trRs) ctx->RSSetState(g_trRs);
    if (g_trDss) ctx->OMSetDepthStencilState(g_trDss, 0);
    SplitSave ss;
    SplitBegin(ctx, ss, false);
    // dev.57: at half size (it was ~1 ms at 5120 x 1440, the user: heavy), then over the scene; the split view: as before
    D3D11_VIEWPORT vp; UINT nv = 1; ctx->RSGetViewports(&nv, &vp);
    ID3D11RenderTargetView* oRtv[8] = {}; ID3D11DepthStencilView* oDsv = 0;
    bool half = !ss.on && nv == 1 && g_vsSmokeUp && g_psSmokeUp && vp.Width > 16 && vp.Height > 16;
    UINT hw = (UINT)(vp.Width + 1) / 2, hh = (UINT)(vp.Height + 1) / 2;
    if (half && (!g_smRT.rtv || g_smRtW != hw || g_smRtH != hh)) {
        FreeRT(g_smRT); g_smRtW = g_smRtH = 0;
        if (MakeRT(g_smRT, hw, hh, DXGI_FORMAT_R16G16B16A16_FLOAT, false)) { g_smRtW = hw; g_smRtH = hh; Log("smoke: drawn at %ux%u", hw, hh); }
    }
    half = half && g_smRT.rtv && g_smBlendHalf;
    if (half) {
        for (int k = 0; k < g_smN; ++k) g_smData[4 + 8 * k + 7] = floorf(g_smData[4 + 8 * k + 7] / 10.0f) * 10.0f + 2.0f;   // (dev.204: the kind kept)
        if (SUCCEEDED(ctx->Map(g_smCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, g_smData, 16 + 32 * g_smN); ctx->Unmap(g_smCb, 0); }
        ctx->OMGetRenderTargets(8, oRtv, &oDsv);
        float z[4] = {};
        ctx->ClearRenderTargetView(g_smRT.rtv, z);
        OmSet(ctx, 1, &g_smRT.rtv, 0);
        D3D11_VIEWPORT hv = { 0, 0, (float)hw, (float)hh, 0, 1 };
        ctx->RSSetViewports(1, &hv);
        ctx->OMSetBlendState(g_smBlendHalf, 0, 0xffffffff);
    }
    ctx->VSSetShader(g_vsSmoke, 0, 0);
    oPSSetShader(ctx, g_psSmoke, 0, 0);
    oDrawInstanced(ctx, 4, g_smN, 0, 0);
    if (half) {
        OmSet(ctx, 8, oRtv, oDsv);
        ctx->RSSetViewports(1, &vp);
        ctx->OMSetBlendState(g_smBlend, 0, 0xffffffff);
        ctx->PSSetShaderResources(80, 1, &g_smRT.srv);
        ctx->VSSetShader(g_vsSmokeUp, 0, 0);
        oPSSetShader(ctx, g_psSmokeUp, 0, 0);
        oDrawInstanced(ctx, 3, 1, 0, 0);
        ID3D11ShaderResourceView* no = 0; ctx->PSSetShaderResources(80, 1, &no);
        for (int k = 0; k < 8; ++k) if (oRtv[k]) oRtv[k]->Release();
        if (oDsv) oDsv->Release();
    }
    SplitEnd(ctx, ss);
    ctx->RSSetState(sRs); ctx->OMSetDepthStencilState(sDs, sRef);
    ctx->VSSetConstantBuffers(5, 1, &sVcb[0]); ctx->VSSetConstantBuffers(10, 1, &sVcb[1]);
    ctx->PSSetConstantBuffers(5, 1, &sPcb);
    ctx->VSSetShaderResources(79, 1, &sVsrv);
    ctx->VSSetShaderResources(86, 2, sGm); for (int k = 0; k < 2; ++k) if (sGm[k]) sGm[k]->Release();
    ctx->PSSetShaderResources(79, 1, &sPsrv[0]); ctx->PSSetShaderResources(17, 1, &sPsrv[1]);
    ctx->PSSetShaderResources(67, 2, &sPsrv[2]); ctx->PSSetShaderResources(80, 1, &sPsrv[4]);
    ctx->PSSetShaderResources(19, 1, &sSpr); if (sSpr) sSpr->Release();
    PsSmp(ctx, 11, 3, sSm);
    ctx->PSSetConstantBuffers(7, 1, &sSsCb); if (sSsCb) sSsCb->Release();
    PsSmp(ctx, 15, 1, &sSsSm); if (sSsSm) sSsSm->Release();
    ctx->PSSetShaderResources(57, 10, sSs); for (int k = 0; k < 10; ++k) if (sSs[k]) sSs[k]->Release();
    ctx->OMSetBlendState(sBl, sBf, sBm);
    ctx->VSSetShader(sVs, 0, 0); ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop);
    IUnknown* rel[] = { sVcb[0], sVcb[1], sPcb, sVsrv, sPsrv[0], sPsrv[1], sPsrv[2], sPsrv[3], sPsrv[4], sSm[0], sSm[1], sSm[2], sBl, sVs, sIl, sRs, sDs };
    for (int i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); ++i) if (rel[i]) rel[i]->Release();
}
