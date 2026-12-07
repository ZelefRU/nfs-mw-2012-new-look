// NewLookBake.exe (x64, 2.2.0-dev.264): the map lamps' light baked into the map, step 1 (the data, what is missing, the
// pictures to check it by).
// 2.2.0-dev.268: light.nlb version 3 (the baked shadows): per cell its 4 strongest lamps by index and their shadow there
// (lit, dark, or an edge the game works out), the rest of the lamps' light summed (as version 2's), the cells of the two
// sides of a thin board (a sign, a wall's corner) apart; the lamps always on baked too. The game works out those 4
// lamps' light per pixel as live (their highlights, their falloff) with the shadow from here.
// 2.2.0-dev.267: light.nlb version 2, read by NewLook's "Lamps: baked light" (bake.inc):
//   - baked are the lamps lit at night (not always on) with all 6 shadow faces on disk; the rest stay live in the game
//   - every receiver cell within a baked lamp's radius is written, lit or not (the game takes the bake there and leaves
//     the baked lamps out of its live loop); per cell its irradiance at its normal, the normal, the light's main
//     direction and how much of it comes from there (for the normal maps and the highlights)
//   - the baked lamps' list (their shadow file hash and what they were baked with: the game finds those changed since)
//   - a tile index (the game reads only the tiles round the camera)
//
// Two things are needed for every surface a lamp lights: the surface (a receiver) and whether the lamp sees it.
// - Whether it sees it: every lamp's shadow cube map is on disk (NewLook_lampshadows\<hash>_<face>.lsm, LampShadowCache:
//   drawn with the game's own shadow casters): the same test the shaders make at run time.
// - Receivers: (1) the casters themselves (a face texel's depth is the nearest caster that way: walls, posts, props),
//   (2) what the camera saw (NewLook's BakeScan: NewLook_bake\scan.bin): the ground and the roads, which the game does not
//   draw as shadow casters (a street lamp's face down is ~94 % empty).
// Receivers go into a grid of cells (0.5 m: the average point and normal of what fell in it); each cell gets every lamp's
// light within its radius (the shaders' maths: colour x power, the radius window, the cone, the rectangle; n.l; the
// shadow map's test, 2 x 2 texels), summed: the irradiance there and the light's main direction (for normal maps later).
//
// Usage: NewLookBake.exe [scripts folder] [--cell 0.5] [--px 3] [--at x z] [--r 80] [--threads N] [--cover] [--noscan]
//                        [--area x z] [--here] [--stats] [--noflat]
//   the folder: default the exe's own (it sits beside NewLook.asi)
//   --stats: more counts in bake.log (the shadow states by other footprints, edges looked at whole; slower)
//   --noflat: edges kept as State has them (dev.268), not looked at with the game's filter (dev.269: flat ones lit / dark)
//   --at x z: a close-up picture (at.png) of +- r m round x z (the whole map baked)
//   --area x z: only that square (+- r m, default 150) baked: its receivers, the lamps reaching it (a test, quick)
//   --here: --area at the player's car (the camera) read from the running game (NewLook's lamp map link, 127.0.0.1:27060)
// Reads:  NewLook_bake_lamps.txt (NewLook 2.2.0-dev.264+ writes it with the lamp map), NewLook_lampshadows\*.lsm,
//         NewLook_bake\scan.bin (BakeScan)
// Writes: NewLook_bake\bake.log, cover.png, top.png, at.png + at_src.png (with --at / --area), missing.txt, light.nlb
//         (--area: area_light.nlb, no top.png)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <thread>
#include <atomic>
#include <algorithm>
#include <functional>
#include <string>

#pragma comment(lib, "ws2_32.lib")

static const int kRes = 256;
static const float kTan = 1.08f;
// --area: the square baked (x0 x1 z0 z1)
static bool g_areaOn;
static float g_area[4];
static inline bool InArea(const float* W) { return !g_areaOn || (W[0] >= g_area[0] && W[0] < g_area[1] && W[2] >= g_area[2] && W[2] < g_area[3]); }
static char g_dir[MAX_PATH], g_out[MAX_PATH];
static FILE* g_log;
static void Log(const char* fmt, ...)
{
    char b[2048];
    va_list a; va_start(a, fmt); _vsnprintf(b, sizeof(b) - 1, fmt, a); va_end(a); b[sizeof(b) - 1] = 0;
    printf("%s\n", b);
    if (g_log) { fprintf(g_log, "%s\n", b); fflush(g_log); }
}

struct BLamp {
    int idx; float p[3], col[3], R, dir[3], cosc, hw, hh; int on, group; unsigned hash; float nearM;
    int faces;          // bit per face found and valid
    float fFar[6], fNear[6], fPos[6][3];
    int bad;            // faces present but not usable (version, size, made for another place)
    std::vector<uint16_t> z[6];   // the faces' distances (along each face's axis) / far x 65534
    float U[3], V[3], dirN[3];    // its rectangle's axes, its aim normalised
    std::vector<uint16_t> bmn[6], bmx[6];   // (dev.268) per 8 x 8 texels the nearest and the furthest caster
};
static std::vector<BLamp> g_l;

struct Head { char magic[4]; int ver, res, face; float tan_, pos[3], far_, near_, dist, flags; };

static void FaceName(char* out, unsigned hash, int face) { sprintf(out, "%sNewLook_lampshadows\\%08x_%d.lsm", g_dir, hash, face); }

static bool ReadHead(unsigned hash, int face, Head& h)
{
    char p[MAX_PATH]; FaceName(p, hash, face);
    FILE* f = fopen(p, "rb");
    if (!f) return false;
    bool ok = fread(&h, sizeof(h), 1, f) == 1;
    fclose(f);
    return ok;
}
// run-length packed (0xFFFF, run, value)
static bool ReadFace(unsigned hash, int face, std::vector<uint16_t>& z)
{
    char p[MAX_PATH]; FaceName(p, hash, face);
    FILE* f = fopen(p, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, sizeof(Head), SEEK_SET);
    long cnt = (n - (long)sizeof(Head)) / 2;
    if (cnt <= 0) { fclose(f); return false; }
    std::vector<uint16_t> buf(cnt);
    size_t got = fread(buf.data(), 2, cnt, f);
    fclose(f);
    z.resize(kRes * kRes);
    size_t o = 0;
    for (size_t i = 0; i < got && o < z.size();) {
        if (buf[i] == 0xFFFF && i + 2 < got) { unsigned run = buf[i + 1]; uint16_t v = buf[i + 2]; for (unsigned r = 0; r < run && o < z.size(); ++r) z[o++] = v; i += 3; }
        else z[o++] = buf[i++];
    }
    if (o != z.size()) { z.clear(); return false; }
    return true;
}

static void Axes(int face, float* f, float* r, float* u)
{
    static const float t[6][9] = {
        { 1, 0, 0,   0, 0, -1,  0, 1, 0 },
        { -1, 0, 0,  0, 0, 1,   0, 1, 0 },
        { 0, 0, 1,   1, 0, 0,   0, 1, 0 },
        { 0, 0, -1,  -1, 0, 0,  0, 1, 0 },
        { 0, -1, 0,  1, 0, 0,   0, 0, 1 },
        { 0, 1, 0,   1, 0, 0,   0, 0, -1 } };   // (lampshadow.inc LsAxes)
    memcpy(f, t[face], 12); memcpy(r, t[face] + 3, 12); memcpy(u, t[face] + 6, 12);
}
static float s_ax[6][3][3];   // [face][f r u][xyz]

static bool LoadLamps()
{
    char p[MAX_PATH]; sprintf(p, "%sNewLook_bake_lamps.txt", g_dir);
    FILE* f = fopen(p, "r");
    if (!f) { Log("no %s: run the game with NewLook 2.2.0-dev.264 or later once (it writes it with the lamp map)", p); return false; }
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#') { if (strstr(line, "NewLook")) { line[strcspn(line, "\r\n")] = 0; Log("lamps: %s", line + 2); } continue; }
        BLamp L = {};
        int n = sscanf(line, "%d %f %f %f %f %f %f %f %f %f %f %f %f %f %d %d %x %f", &L.idx, &L.p[0], &L.p[1], &L.p[2], &L.col[0], &L.col[1], &L.col[2],
                       &L.R, &L.dir[0], &L.dir[1], &L.dir[2], &L.cosc, &L.hw, &L.hh, &L.on, &L.group, &L.hash, &L.nearM);
        if (n != 18) continue;
        float d[3] = { L.dir[0], L.dir[1] + 1e-5f, L.dir[2] };
        float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        for (int j = 0; j < 3; ++j) L.dirN[j] = d[j] / (dl > 0 ? dl : 1);
        L.U[0] = 1; L.U[1] = 0; L.U[2] = 0;
        float h = sqrtf(L.dirN[0] * L.dirN[0] + L.dirN[2] * L.dirN[2]);
        if (h > 1e-6f) { L.U[0] = L.dirN[2] / h; L.U[1] = 0; L.U[2] = -L.dirN[0] / h; }
        const float* D = L.dirN; const float* U = L.U;
        L.V[0] = D[1] * U[2] - D[2] * U[1]; L.V[1] = D[2] * U[0] - D[0] * U[2]; L.V[2] = D[0] * U[1] - D[1] * U[0];
        g_l.push_back(std::move(L));
    }
    fclose(f);
    return !g_l.empty();
}

static inline float Lum(const float* c) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }

// ---- the grid: cells of g_cell m in tiles of kTile x kTile columns (a map each, its own lock)
static float g_cell = 0.5f;
static const int kTile = 64;
// receiver: point (within its cell) and normal sums, the point's second moments (xx yy zz xy xz yz: its spread along the
// normal), weight; 1 caster, 2 scan. (dev.267) within a baked lamp's radius. (dev.268) lid / st: its 4 strongest lamps
// (file index, -1 none) and their shadow state (0 dark, 1 lit, 2 edge); e, d, ls: the rest's light, its main direction,
// luminance; la: the always-on lamps' part of ls; ea: all its light at the centre (the pictures)
struct Rec { float p[3], m[6], n[3], w; float e[3], d[3]; int src; float ls; int tested; int lid[4]; unsigned char st[4]; float la, ea[3]; };
struct Tile { std::mutex m; std::unordered_map<uint32_t, Rec> c; int tx, tz; };
static std::mutex g_tilesM;
static std::unordered_map<uint64_t, Tile*> g_tiles;
static uint64_t TileKey(int tx, int tz) { return ((uint64_t)(uint32_t)(tx + 1000000) << 32) | (uint32_t)(tz + 1000000); }
static Tile* GetTile(int tx, int tz)
{
    std::lock_guard<std::mutex> g(g_tilesM);
    Tile*& t = g_tiles[TileKey(tx, tz)];
    if (!t) { t = new Tile; t->tx = tx; t->tz = tz; }
    return t;
}
// (dev.268: + the normal's side, 1..6: its main axis and sign; a thin board's two faces, a corner's two walls: cells apart)
static inline int Bucket(const float* n)
{
    float ax = fabsf(n[0]), ay = fabsf(n[1]), az = fabsf(n[2]);
    if (ay >= ax && ay >= az) return n[1] >= 0 ? 1 : 2;
    if (ax >= az) return n[0] >= 0 ? 3 : 4;
    return n[2] >= 0 ? 5 : 6;
}
static uint32_t CellKey(int lx, int iy, int lz, int b) { return (uint32_t)lx | ((uint32_t)lz << 6) | (((uint32_t)(iy + (1 << 16)) & 0x1FFFF) << 12) | ((uint32_t)b << 29); }
static inline int CellY(uint32_t key) { return (int)((key >> 12) & 0x1FFFF) - (1 << 16); }
static int FloorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

struct LRec { float p[3], m[6], n[3], w; };
static inline void LAdd(LRec& a, const float* q, const float* n, float w)
{
    for (int k = 0; k < 3; ++k) { a.p[k] += q[k] * w; a.n[k] += n[k]; }
    a.m[0] += q[0] * q[0] * w; a.m[1] += q[1] * q[1] * w; a.m[2] += q[2] * q[2] * w;
    a.m[3] += q[0] * q[1] * w; a.m[4] += q[0] * q[2] * w; a.m[5] += q[1] * q[2] * w;
    a.w += w;
}
static inline void KeyUnpack(uint64_t key, int& ix, int& iy, int& iz, int& b)
{
    ix = (int)(key & 0xFFFFF) - (1 << 19); iy = (int)((key >> 20) & 0xFFFFF) - (1 << 19); iz = (int)((key >> 40) & 0xFFFFF) - (1 << 19); b = (int)(key >> 60);
}
// receivers gathered elsewhere (a lamp's faces, a block of the scan) into the tiles: sorted by tile, one lock a tile
static void AddRecs(std::vector<std::pair<uint64_t, LRec>>& v, int src)
{
    auto unpack = [](uint64_t key, int& ix, int& iy, int& iz) { int b; KeyUnpack(key, ix, iy, iz, b); };
    std::sort(v.begin(), v.end(), [&](const std::pair<uint64_t, LRec>& a, const std::pair<uint64_t, LRec>& b) {
        int ax, ay, az, bx, by, bz;
        unpack(a.first, ax, ay, az); unpack(b.first, bx, by, bz);
        int atx = FloorDiv(ax, kTile), atz = FloorDiv(az, kTile), btx = FloorDiv(bx, kTile), btz = FloorDiv(bz, kTile);
        return atx != btx ? atx < btx : atz < btz;
    });
    size_t s = 0;
    while (s < v.size()) {
        int ix, iy, iz;
        unpack(v[s].first, ix, iy, iz);
        int tx = FloorDiv(ix, kTile), tz = FloorDiv(iz, kTile);
        Tile* T = GetTile(tx, tz);
        std::lock_guard<std::mutex> g(T->m);
        size_t e = s;
        while (e < v.size()) {
            unpack(v[e].first, ix, iy, iz);
            if (FloorDiv(ix, kTile) != tx || FloorDiv(iz, kTile) != tz) break;
            const LRec& a = v[e].second;
            Rec& c = T->c[CellKey(ix - tx * kTile, iy, iz - tz * kTile, (int)(v[e].first >> 60))];
            for (int q = 0; q < 3; ++q) { c.p[q] += a.p[q]; c.n[q] += a.n[q]; }
            for (int q = 0; q < 6; ++q) c.m[q] += a.m[q];
            c.w += a.w;
            c.src |= src;
            ++e;
        }
        s = e;
    }
}
// a point's cell and its normal's side (20 bits an axis, the side << 60); q: the point within its cell
static uint64_t WorldKey(const float* W, const float* n, float* q)
{
    int ix = (int)floorf(W[0] / g_cell), iy = (int)floorf(W[1] / g_cell), iz = (int)floorf(W[2] / g_cell);
    q[0] = W[0] - ix * g_cell; q[1] = W[1] - iy * g_cell; q[2] = W[2] - iz * g_cell;
    return ((uint64_t)(uint32_t)(ix + (1 << 19)) & 0xFFFFF) | (((uint64_t)(uint32_t)(iy + (1 << 19)) & 0xFFFFF) << 20) |
           (((uint64_t)(uint32_t)(iz + (1 << 19)) & 0xFFFFF) << 40) | ((uint64_t)Bucket(n) << 60);
}

// ---- receivers (1): the casters a lamp's faces see (each texel a point; its normal from its neighbours)
static std::atomic<long long> g_casterPts;
static void CasterRecs(const BLamp& L, std::unordered_map<uint64_t, LRec>& loc)
{
    loc.clear();
    long long np = 0;
    for (int face = 0; face < 6; ++face) {
        if (L.z[face].empty()) continue;
        const float* F = s_ax[face][0]; const float* Rr = s_ax[face][1]; const float* Uu = s_ax[face][2];
        const float* O = L.fPos[face];
        float farM = L.fFar[face], nearM = L.fNear[face];
        const uint16_t* z = L.z[face].data();
        auto P = [&](int i, int j, float* out) -> float {
            uint16_t q = z[j * kRes + i];
            if (q >= 65530) return -1;
            float d = q / 65534.0f * farM;
            if (d <= nearM * 1.01f || d > L.R) return -1;
            float x = (i + 0.5f) / (kRes * 0.5f) - 1, y = 1 - (j + 0.5f) / (kRes * 0.5f);
            for (int k = 0; k < 3; ++k) out[k] = O[k] + d * (F[k] + Rr[k] * x * kTan + Uu[k] * y * kTan);
            return d;
        };
        for (int j = 0; j < kRes; ++j)
            for (int i = 0; i < kRes; ++i) {
                float W[3];
                float d = P(i, j, W);
                if (d < 0 || !InArea(W)) continue;
                float l[3] = { O[0] - W[0], O[1] - W[1], O[2] - W[2] };
                float ll = sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]); ll = ll > 1e-6f ? ll : 1e-6f;
                for (int k = 0; k < 3; ++k) l[k] /= ll;
                float n[3] = { l[0], l[1], l[2] };
                float A[3], B[3];
                int i2 = i + 1 < kRes ? i + 1 : i - 1, j2 = j + 1 < kRes ? j + 1 : j - 1;
                float da = P(i2, j, A), db = P(i, j2, B);
                float tol = d * 0.04f + 0.02f;
                bool good = false;
                if (da > 0 && db > 0 && fabsf(da - d) < tol && fabsf(db - d) < tol) {
                    float ea[3] = { A[0] - W[0], A[1] - W[1], A[2] - W[2] }, eb[3] = { B[0] - W[0], B[1] - W[1], B[2] - W[2] };
                    float c[3] = { ea[1] * eb[2] - ea[2] * eb[1], ea[2] * eb[0] - ea[0] * eb[2], ea[0] * eb[1] - ea[1] * eb[0] };
                    float cl = sqrtf(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
                    if (cl > 1e-9f) {
                        for (int k = 0; k < 3; ++k) n[k] = c[k] / cl;
                        if (n[0] * l[0] + n[1] * l[1] + n[2] * l[2] < 0) for (int k = 0; k < 3; ++k) n[k] = -n[k];
                        good = true;
                    }
                }
                float q[3], nw[3];
                for (int k = 0; k < 3; ++k) nw[k] = good ? n[k] : n[k] * 0.25f;
                LAdd(loc[WorldKey(W, n, q)], q, nw, 1.0f);
                ++np;
            }
    }
    g_casterPts += np;
}

// ---- receivers (2): the scan (NewLook BakeScan blocks: "NLSC", ver, cell, count, then 16 bytes a cell)
struct ScCell { uint64_t key; uint16_t n; uint8_t off[3], hits; uint16_t pad; };
static long long LoadScan(long long& blocksOut, long long& rawOut)
{
    char p[MAX_PATH]; sprintf(p, "%sscan.bin", g_out);
    FILE* f = fopen(p, "rb");
    if (!f) return 0;
    long long cells = 0, blocks = 0, raw = 0;
    std::vector<ScCell> b;
    for (;;) {
        struct { char m[4]; int ver; float cell; int count; } H;
        if (fread(&H, sizeof(H), 1, f) != 1) break;
        if (memcmp(H.m, "NLSC", 4) || H.ver != 1 || H.count < 0 || H.count > (1 << 22)) { Log("scan.bin: a bad block after %lld (left out from here)", blocks); break; }
        b.resize(H.count);
        if (fread(b.data(), sizeof(ScCell), H.count, f) != (size_t)H.count) break;
        ++blocks; raw += H.count;
        std::vector<std::pair<uint64_t, LRec>> v;
        v.reserve(H.count);
        for (const ScCell& c : b) {
            int ix = (int)(c.key & 0x1FFFFF) - (1 << 20), iy = (int)((c.key >> 21) & 0x1FFFFF) - (1 << 20), iz = (int)((c.key >> 42) & 0x1FFFFF) - (1 << 20);
            float W[3] = { (ix + c.off[0] / 255.0f) * H.cell, (iy + c.off[1] / 255.0f) * H.cell, (iz + c.off[2] / 255.0f) * H.cell };
            if (!InArea(W)) continue;
            float ox = (c.n & 255) / 255.0f * 2 - 1, oz = (c.n >> 8) / 255.0f * 2 - 1;
            float n[3] = { ox, 1 - fabsf(ox) - fabsf(oz), oz };
            if (n[1] < 0) { float a = (1 - fabsf(oz)) * (ox >= 0 ? 1 : -1), bb = (1 - fabsf(ox)) * (oz >= 0 ? 1 : -1); n[0] = a; n[2] = bb; }
            float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); nl = nl > 1e-6f ? nl : 1;
            LRec r = {};
            float w = c.hits < 4 ? (float)c.hits : 4.0f;   // (seen more often: a surer place; capped)
            float nn[3] = { n[0] / nl, n[1] / nl, n[2] / nl }, nw[3] = { nn[0] * w, nn[1] * w, nn[2] * w }, q[3];
            uint64_t key = WorldKey(W, nn, q);
            LAdd(r, q, nw, w);
            v.push_back(std::make_pair(key, r));
        }
        cells += (long long)v.size();
        AddRecs(v, 2);
    }
    fclose(f);
    blocksOut = blocks; rawOut = raw;
    return cells;
}

// ---- a lamp's shadow map test at a point (the face along the main axis, 2 x 2 texels): 1 lit .. 0 in shadow; -1: no face
static float Vis(const BLamp& L, const float* P)
{
    float v[3] = { P[0] - L.p[0], P[1] - L.p[1], P[2] - L.p[2] };
    float ax = fabsf(v[0]), ay = fabsf(v[1]), az = fabsf(v[2]);
    int face = ax >= ay && ax >= az ? (v[0] >= 0 ? 0 : 1) : az >= ay ? (v[2] >= 0 ? 2 : 3) : (v[1] < 0 ? 4 : 5);
    if (L.z[face].empty()) return -1;
    const float* F = s_ax[face][0]; const float* R = s_ax[face][1]; const float* U = s_ax[face][2];
    const float* O = L.fPos[face];
    float w[3] = { P[0] - O[0], P[1] - O[1], P[2] - O[2] };
    float d = w[0] * F[0] + w[1] * F[1] + w[2] * F[2];
    if (d <= 1e-4f) return 1;
    float x = (w[0] * R[0] + w[1] * R[1] + w[2] * R[2]) / (d * kTan), y = (w[0] * U[0] + w[1] * U[1] + w[2] * U[2]) / (d * kTan);
    float fi = (x + 1) * (kRes * 0.5f) - 0.5f, fj = (1 - y) * (kRes * 0.5f) - 0.5f;
    int i0 = (int)floorf(fi), j0 = (int)floorf(fj);
    float tx = fi - i0, ty = fj - j0;
    float farM = L.fFar[face], bias = 0.06f + 0.015f * d;
    if (d >= farM) return 1;
    const uint16_t* z = L.z[face].data();
    float s = 0;
    for (int q = 0; q < 4; ++q) {
        int i = i0 + (q & 1), j = j0 + (q >> 1);
        i = i < 0 ? 0 : i >= kRes ? kRes - 1 : i; j = j < 0 ? 0 : j >= kRes ? kRes - 1 : j;
        float zz = z[j * kRes + i] / 65534.0f * farM;
        float lit = d <= zz + bias ? 1.0f : 0.0f;
        s += lit * ((q & 1) ? tx : 1 - tx) * ((q >> 1) ? ty : 1 - ty);
    }
    return s;
}

// ---- 2.2.0-dev.268: a lamp's shadow over a whole cell, as the game's would be there: its plane within +-foot of P (every
// pixel taking from this cell lies there), its surfaces +-ext along the normal; the game's blocker search and filter reach
// (margin texels) round it. 1 lit: no caster in front of any of it; 0 dark: casters all over it, clearly in front; 2 an
// edge (the game works the shadow out there). Wrong guesses can only go to 2 (live)
static const int kBlk = 8, kBlkN = kRes / kBlk;
static float g_lampSize = 0.3f, g_blur = 3.0f;   // (the game's LampSize, LampShadowBlur: NewLook.ini)
static void Blocks(BLamp& L)
{
    for (int f = 0; f < 6; ++f) {
        if (L.z[f].empty()) continue;
        L.bmn[f].assign(kBlkN * kBlkN, 65535); L.bmx[f].assign(kBlkN * kBlkN, 0);
        for (int j = 0; j < kRes; ++j)
            for (int i = 0; i < kRes; ++i) {
                uint16_t z = L.z[f][j * kRes + i];
                int b = (j / kBlk) * kBlkN + i / kBlk;
                if (z < L.bmn[f][b]) L.bmn[f][b] = z;
                if (z > L.bmx[f][b]) L.bmx[f][b] = z;
            }
    }
}
static int g_stN[3];
static std::atomic<long long> g_why[16];
static bool g_stats;   // (--stats: the shadow states' other footprints counted, the file as before)
static std::atomic<long long> g_diagN, g_dg[8][6], g_dgN;   // (--stats: the mixed edges looked at whole: by the share of texels in front)
static std::atomic<long long> g_dDist[6], g_dFrontCnt[6];
// the game's soft map shadow at a point (NewLook.hlsl LampMapVis, soft): the blocker search (6 point reads within
// search texels), the penumbra from their mean depth, 2 or 6 filtered reads (2 x 2 each) within it; averaged over 16
// turns of the pattern (the game turns it by a per-pixel noise: what the eye takes in round a pixel)
static const float kPois[16][2] = { { -0.94201624f, -0.39906216f }, { 0.94558609f, -0.76890725f }, { -0.09418410f, -0.92938870f },
    { 0.34495938f, 0.29387760f }, { -0.91588581f, 0.45771432f }, { -0.81544232f, -0.87912464f }, { -0.38277543f, 0.27676845f },
    { 0.97484398f, 0.75648379f }, { 0.44323325f, -0.97511554f }, { 0.53742981f, -0.47373420f }, { -0.26496911f, -0.41893023f },
    { 0.79197514f, 0.19090188f }, { -0.24188840f, 0.99706507f }, { -0.81409955f, 0.91437590f }, { 0.19984126f, 0.78641367f },
    { 0.14383161f, -0.14100790f } };
static float VisLive(const BLamp& L, const float* Pt, const float* N, int turns = 16)
{
    float q[3] = { Pt[0] + N[0] * 0.04f, Pt[1] + N[1] * 0.04f, Pt[2] + N[2] * 0.04f };
    float v[3] = { q[0] - L.p[0], q[1] - L.p[1], q[2] - L.p[2] };
    float ax = fabsf(v[0]), ay = fabsf(v[1]), az = fabsf(v[2]);
    int face = ax >= ay && ax >= az ? (v[0] >= 0 ? 0 : 1) : az >= ay ? (v[2] >= 0 ? 2 : 3) : (v[1] < 0 ? 4 : 5);
    if (L.z[face].empty()) return -1;
    const float* F = s_ax[face][0]; const float* R = s_ax[face][1]; const float* U = s_ax[face][2];
    const float* O = L.fPos[face];
    float w[3] = { q[0] - O[0], q[1] - O[1], q[2] - O[2] };
    float d = w[0] * F[0] + w[1] * F[1] + w[2] * F[2];
    if (d <= 0.05f) return 1;
    float farM = L.fFar[face];
    if (d >= farM) return 1;
    float x = (w[0] * R[0] + w[1] * R[1] + w[2] * R[2]) / (d * kTan), y = (w[0] * U[0] + w[1] * U[1] + w[2] * U[2]) / (d * kTan);
    float fi = (x + 1) * (kRes * 0.5f) - 0.5f, fj = (1 - y) * (kRes * 0.5f) - 0.5f;
    const uint16_t* z = L.z[face].data();
    auto at = [&](int i, int j) { i = i < 0 ? 0 : i > kRes - 1 ? kRes - 1 : i; j = j < 0 ? 0 : j > kRes - 1 ? kRes - 1 : j; return z[j * kRes + i] / 65534.0f * farM; };
    float texelW = 2 * kTan * d / kRes;
    float dr = d - (0.03f + d * 0.01f + texelW * 1.5f);
    float search = std::min(std::max(g_lampSize * 0.5f / texelW + 1.5f, 1.5f), g_blur + 1.5f);
    float sum = 0;
    for (int t = 0; t < turns; ++t) {
        float an = 6.2831853f * (t + 0.5f) / turns, cs = cosf(an), sn = sinf(an);
        float bs = 0, bn = 0;
        for (int b = 0; b < 6; ++b) {
            float px = kPois[b * 2 + 1][0], py = kPois[b * 2 + 1][1];
            float ox = (cs * px - sn * py) * search, oy = (sn * px + cs * py) * search;
            float od = at((int)floorf(fi + 0.5f + ox), (int)floorf(fj + 0.5f + oy));
            if (od < dr) { bs += od; bn += 1; }
        }
        if (bn == 0) { sum += 1; continue; }
        float db = bs / bn;
        float pen = g_lampSize * (dr - db) / std::max(db, 0.1f) / texelW;
        pen = pen < 1 ? 1 : pen > g_blur ? g_blur : pen;
        int nt = pen < 2 ? 2 : 6;
        float lit = 0;
        for (int k = 0; k < nt; ++k) {
            int pi = pen < 2 ? (k == 0 ? 1 : 6) : k * 2;
            float px = kPois[pi][0], py = kPois[pi][1];
            float sx = fi + (cs * px - sn * py) * pen, sy = fj + (sn * px + cs * py) * pen;
            int i0 = (int)floorf(sx), j0 = (int)floorf(sy);
            float tx = sx - i0, ty = sy - j0;
            float c00 = at(i0, j0) >= dr, c10 = at(i0 + 1, j0) >= dr, c01 = at(i0, j0 + 1) >= dr, c11 = at(i0 + 1, j0 + 1) >= dr;
            lit += (c00 * (1 - tx) + c10 * tx) * (1 - ty) + (c01 * (1 - tx) + c11 * tx) * ty;
        }
        sum += lit / nt;
    }
    return sum / turns;
}
static std::atomic<long long> g_vf[4][4], g_vfN[4], g_vc[5];   // (--stats: the edges whose game shadow over the cell's reach is a plane within 0.02 / 0.03 / 0.05)

// --stats (2026-11-24): could an edge lamp's shadow be baked as a finer grid over the cell (no live shadow left) with no
// change seen? The game's soft shadow (VisLive) at 9 x 9 nodes over the cell's plane (every cell / 8), 8-bit; bilinear
// from every 1st / 2nd / 4th node (0.0625 / 0.125 / 0.25 m at 0.5 m cells) against VisLive itself at 16 points in the
// cell: on its plane, and off it by the surfaces' spread along the normal (a kerb: two heights in one cell)
static const float kSubTau[4] = { 0.004f, 0.01f, 0.02f, 0.05f };
static std::atomic<long long> g_sgN, g_sgOn[3][4], g_sgOff[3][4], g_sgFlat;
static std::atomic<long long> g_sgSumOn[3], g_sgSumOff[3], g_sgPts;   // (mean errors, x 1e6)
// 2.2.0-dev.269: an "edge" (State: a mixed texel within the filter's reach) whose game shadow (VisLive: the game's own
// filter, 16 turns) is one value over all the pixels that take this cell (the game's trilinear weights: +- 1 cell round
// its middle, its plane every cell / 8 (17 x 17) + 5 x 5 off it by the surfaces' spread), within 0.004 (under an 8-bit
// step): 1 lit, 2 dark (the bake takes them so: no live shadow; no change seen), 3 one value between (kept an edge);
// 0 a real edge, -1 no face. (--stats: on the area 34.5 % of the edges were flat over the cell alone)
static bool g_flatOn = true;   // (--noflat: as dev.268)
static std::atomic<long long> g_flat[5], g_fcell[3];
static int FlatTest(const BLamp& L, const float* P, const float* N, int cx, int iy, int cz, float ext)
{
    int sd = Bucket(N), axn = sd <= 2 ? 1 : sd <= 4 ? 0 : 2, e1 = axn == 0 ? 1 : 0, e2 = axn == 2 ? 1 : 2;
    if (fabsf(N[axn]) < 0.3f) return 0;
    const float org[3] = { cx * g_cell, iy * g_cell, cz * g_cell };
    float sig = (ext - 0.02f) / 2.5f;
    float vmin = 2, vmax = -1;
    for (int pass = 0; pass < 3; ++pass) {
        int n = pass == 0 ? 17 : 5;
        float off = pass == 0 ? 0 : pass == 1 ? sig : -sig;
        if (pass > 0 && sig <= 0.005f) break;
        for (int b = 0; b < n; ++b)
            for (int a = 0; a < n; ++a) {
                float Q[3] = { org[0], org[1], org[2] };
                Q[e1] += (a * 2.0f / (n - 1.0f) - 0.5f) * g_cell; Q[e2] += (b * 2.0f / (n - 1.0f) - 0.5f) * g_cell; Q[axn] = P[axn];
                float dd = (Q[0] - P[0]) * N[0] + (Q[1] - P[1]) * N[1] + (Q[2] - P[2]) * N[2];
                Q[axn] -= dd / N[axn];
                for (int j = 0; j < 3; ++j) Q[j] += N[j] * off;
                float v = VisLive(L, Q, N);
                if (v < 0) return -1;
                vmin = std::min(vmin, v); vmax = std::max(vmax, v);
                if (vmax - vmin >= 0.004f) return 0;
            }
    }
    return vmin > 0.996f ? 1 : vmax < 0.004f ? 2 : 3;
}
static void SubGridTest(const BLamp& L, const float* P, const float* N, int cx, int iy, int cz, float ext)
{
    int sd = Bucket(N), axn = sd <= 2 ? 1 : sd <= 4 ? 0 : 2, e1 = axn == 0 ? 1 : 0, e2 = axn == 2 ? 1 : 2;
    if (fabsf(N[axn]) < 0.3f) return;
    const float org[3] = { cx * g_cell, iy * g_cell, cz * g_cell };
    auto at = [&](float u, float v, float off, float* Q) {   // (u, v in 0..1 over the cell; onto its plane; off along N)
        Q[0] = org[0]; Q[1] = org[1]; Q[2] = org[2];
        Q[e1] += u * g_cell; Q[e2] += v * g_cell; Q[axn] = P[axn];
        float dd = (Q[0] - P[0]) * N[0] + (Q[1] - P[1]) * N[1] + (Q[2] - P[2]) * N[2];
        Q[axn] -= dd / N[axn];
        for (int j = 0; j < 3; ++j) Q[j] += N[j] * off;
    };
    float g[9][9], vmin = 2, vmax = -1;
    for (int b = 0; b < 9; ++b)
        for (int a = 0; a < 9; ++a) {
            float Q[3]; at(a / 8.0f, b / 8.0f, 0, Q);
            float v = VisLive(L, Q, N);
            if (v < 0) return;
            g[b][a] = floorf(v * 255 + 0.5f) / 255;
            vmin = std::min(vmin, v); vmax = std::max(vmax, v);
        }
    float sig = (ext - 0.02f) / 2.5f;   // (the surfaces' spread along the normal, 1 sigma)
    float eOn[3] = {}, eOff[3] = {};
    double sOn[3] = {}, sOff[3] = {};
    for (int t = 0; t < 16; ++t) {
        uint32_t h = (uint32_t)(cx * 73856093) ^ (uint32_t)(cz * 19349663) ^ (uint32_t)(iy * 83492791) ^ (uint32_t)(t * 2654435761u);
        h ^= h >> 13; h *= 0x5bd1e995; h ^= h >> 15;
        float u = ((t & 3) + (h & 1023) / 1024.0f) / 4, v = ((t >> 2) + ((h >> 10) & 1023) / 1024.0f) / 4;
        float Q[3]; at(u, v, 0, Q);
        float ex = VisLive(L, Q, N);
        float exO[2] = { ex, ex };
        if (sig > 0.005f) { for (int k = 0; k < 2; ++k) { at(u, v, k ? -sig : sig, Q); exO[k] = VisLive(L, Q, N); } }
        if (ex < 0 || exO[0] < 0 || exO[1] < 0) return;
        for (int r = 0; r < 3; ++r) {
            int st = 1 << r, n = 8 / st;   // (nodes every st)
            float fu = u * n, fv = v * n;
            int iu = std::min((int)fu, n - 1), iv = std::min((int)fv, n - 1);
            float tu = fu - iu, tv = fv - iv;
            float b0 = g[iv * st][iu * st] * (1 - tu) + g[iv * st][(iu + 1) * st] * tu;
            float b1 = g[(iv + 1) * st][iu * st] * (1 - tu) + g[(iv + 1) * st][(iu + 1) * st] * tu;
            float bi = b0 * (1 - tv) + b1 * tv;
            float d = fabsf(bi - ex), dO = std::max(fabsf(bi - exO[0]), fabsf(bi - exO[1]));
            eOn[r] = std::max(eOn[r], d); eOff[r] = std::max(eOff[r], dO);
            sOn[r] += d; sOff[r] += dO;
        }
    }
    ++g_sgN; g_sgPts += 16;
    if (vmax - vmin < 0.004f) ++g_sgFlat;
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 4; ++k) { if (eOn[r] <= kSubTau[k]) ++g_sgOn[r][k]; if (eOff[r] <= kSubTau[k]) ++g_sgOff[r][k]; }
        g_sgSumOn[r] += (long long)(sOn[r] * 1e6); g_sgSumOff[r] += (long long)(sOff[r] * 1e6);
    }
}

// the region of a mixed edge, every texel: no caster, the surface itself (within 0.1 m of its plane or behind), a near
// caster (0.1 .. 0.5 m in front), a caster well in front; bucketed by the share in front (any)
static void Diag(const BLamp& L, int face0, int a0, int a1, int b0, int b1, float i0, float i1, float j0, float j1, float K,
                 float nF, float nR, float nU, float step, float ext, float farM, float dmin)
{
    const uint16_t* z = L.z[face0].data();
    const float reachMax = g_blur + 1.5f;
    long long nT = 0, nE = 0, nS = 0, nN = 0, nF2 = 0;
    for (int j = b0; j <= b1; ++j)
        for (int i = a0; i <= a1; ++i) {
            float ci = i < i0 ? i0 : i > i1 ? i1 : (float)i, cj = j < j0 ? j0 : j > j1 ? j1 : (float)j;
            float r = std::max(fabsf(i - ci), fabsf(j - cj));
            if (r > reachMax) continue;
            float x = (i + 0.5f) / (kRes * 0.5f) - 1, y = 1 - (j + 0.5f) / (kRes * 0.5f);
            float nd = nF + (nR * x + nU * y) * kTan;
            if (!(nd < -0.02f && K / nd > 0)) continue;
            float dt = K / nd;
            ++nT;
            uint16_t q = z[j * kRes + i];
            if (q >= 65530) { ++nE; continue; }
            float zz = q / 65534.0f * farM;
            float g = dt - ext - zz;
            if (g < 0.1f) ++nS; else if (g < 0.5f) ++nN; else ++nF2;
        }
    if (!nT) return;
    double fr = (double)(nN + nF2) / nT;
    int b = fr == 0 ? 0 : fr <= 0.05 ? 1 : fr <= 0.25 ? 2 : fr <= 0.75 ? 3 : fr < 1 ? 4 : 5;
    ++g_dgN;
    g_dg[0][b] += 1;
    g_dg[1][b] += nT; g_dg[2][b] += nE; g_dg[3][b] += nS; g_dg[4][b] += nN; g_dg[5][b] += nF2;
    int db = dmin < 5 ? 0 : dmin < 10 ? 1 : dmin < 15 ? 2 : dmin < 20 ? 3 : dmin < 30 ? 4 : 5;
    ++g_dDist[db];
    if (nN + nF2 > 0) ++g_dFrontCnt[db];
}
static std::atomic<long long> g_sv[3][3], g_cv[4];
static int State(const BLamp& L, const float* P, const float* N, const float* T1, const float* T2, float foot, float ext, bool noSelf = false)
{
    float pts[5][3];
    for (int k = 0; k < 3; ++k) pts[0][k] = P[k] + N[k] * 0.04f;   // (as the game's LampMapVis: 4 cm off the surface)
    for (int c = 1; c < 5; ++c) {
        float a = (c & 1) ? foot : -foot, b = (c & 2) ? foot : -foot;
        for (int k = 0; k < 3; ++k) pts[c][k] = pts[0][k] + T1[k] * a + T2[k] * b;
    }
    int face0 = -1;
    float i0 = 1e9f, i1 = -1e9f, j0 = 1e9f, j1 = -1e9f, dmin = 1e9f, dmax = -1e9f;
    for (int c = 0; c < 5; ++c) {
        const float* Pt = pts[c];
        float v[3] = { Pt[0] - L.p[0], Pt[1] - L.p[1], Pt[2] - L.p[2] };
        float ax = fabsf(v[0]), ay = fabsf(v[1]), az = fabsf(v[2]);
        int face = ax >= ay && ax >= az ? (v[0] >= 0 ? 0 : 1) : az >= ay ? (v[2] >= 0 ? 2 : 3) : (v[1] < 0 ? 4 : 5);
        if (face0 < 0) face0 = face; else if (face != face0) { ++g_why[1]; return 2; }   // (over two faces)
        const float* F = s_ax[face][0]; const float* R = s_ax[face][1]; const float* U = s_ax[face][2];
        const float* O = L.fPos[face];
        float w[3] = { Pt[0] - O[0], Pt[1] - O[1], Pt[2] - O[2] };
        float d = w[0] * F[0] + w[1] * F[1] + w[2] * F[2];
        if (d <= 0.05f) { ++g_why[2]; return 2; }
        float x = (w[0] * R[0] + w[1] * R[1] + w[2] * R[2]) / (d * kTan), y = (w[0] * U[0] + w[1] * U[1] + w[2] * U[2]) / (d * kTan);
        float fi = (x + 1) * (kRes * 0.5f) - 0.5f, fj = (1 - y) * (kRes * 0.5f) - 0.5f;
        i0 = std::min(i0, fi); i1 = std::max(i1, fi); j0 = std::min(j0, fj); j1 = std::max(j1, fj);
        dmin = std::min(dmin, d); dmax = std::max(dmax, d);
    }
    if (L.bmn[face0].empty()) { ++g_why[3]; return 2; }
    float farM = L.fFar[face0];
    float dlo = dmin - ext, dhi = dmax + ext;
    if (dlo <= L.fNear[face0] + 0.35f) { ++g_why[4]; return 2; }   // (at the lamp: its near plane)
    if (dlo >= farM) return 1;
    if (dhi >= farM) { ++g_why[5]; return 2; }
    float tw = 2 * kTan * dlo / kRes;   // (a texel at the nearest: the widest reach in texels)
    float search = std::min(std::max(g_lampSize * 0.5f / tw + 1.5f, 1.5f), g_blur + 1.5f);
    int mg = (int)ceilf(std::max(search, g_blur) + 1.5f);   // (the quick test's reach; the texels' own below)
    int a0 = (int)floorf(i0) - mg, a1 = (int)ceilf(i1) + mg, b0 = (int)floorf(j0) - mg, b1 = (int)ceilf(j1) + mg;
    if (a0 < 0 || b0 < 0 || a1 > kRes - 1 || b1 > kRes - 1) { ++g_why[6]; return 2; }   // (at the face's border)
    uint16_t zn = 65535, zx = 0;
    for (int bj = b0 / kBlk; bj <= b1 / kBlk; ++bj)
        for (int bi = a0 / kBlk; bi <= a1 / kBlk; ++bi) {
            int b = bj * kBlkN + bi;
            zn = std::min(zn, L.bmn[face0][b]); zx = std::max(zx, L.bmx[face0][b]);
        }
    float zmin = zn / 65534.0f * farM, zmax = zx / 65534.0f * farM;
    auto bias = [](float d) { return 0.03f + 0.01f * d + 1.5f * (2 * kTan * d / kRes); };   // (NewLook.hlsl LampMapVis: dr)
    if (zmin >= dhi - bias(dhi)) return 1;   // (quick: nothing near enough in the blocks)
    if (zx < 65530 && zmax < dlo - bias(dlo)) return 0;
    // texel by texel, as the game's soft shadow takes them (NewLook.hlsl LampMapVis): a pixel's filter reaches as far as
    // its penumbra (1 .. LampShadowBlur texels, from how far in front its blockers are) + the 2 x 2 fetch. So a texel
    // shadows the pixels within its own reach (pen + 1.5: a wall's own texels seen at a slant reach ~2, a post in front
    // up to the blur): against the deepest of those pixels (the cell's plane there + its slope over the reach + the
    // surfaces' spread) for lit; dark: every texel within the widest reach of the cell in front of its nearest pixels
    const float* F = s_ax[face0][0]; const float* R = s_ax[face0][1]; const float* U = s_ax[face0][2];
    const float* O = L.fPos[face0];
    float K = N[0] * (pts[0][0] - O[0]) + N[1] * (pts[0][1] - O[1]) + N[2] * (pts[0][2] - O[2]);
    float nF = N[0] * F[0] + N[1] * F[1] + N[2] * F[2], nR = N[0] * R[0] + N[1] * R[1] + N[2] * R[2], nU = N[0] * U[0] + N[1] * U[1] + N[2] * U[2];
    float step = (fabsf(nR) + fabsf(nU)) * kTan * 2.0f / kRes;
    const uint16_t* z = L.z[face0].data();
    const float reachMax = g_blur + 1.5f;
    bool allLit = true, allDark = true;
    for (int j = b0; j <= b1; ++j)
        for (int i = a0; i <= a1; ++i) {
            float ci = i < i0 ? i0 : i > i1 ? i1 : (float)i, cj = j < j0 ? j0 : j > j1 ? j1 : (float)j;   // (the cell's nearest texel)
            float r = std::max(fabsf(i - ci), fabsf(j - cj));   // (how far out of it, texels)
            if (r > reachMax) continue;
            // the plane's depth at this texel (or at the cell's nearest, + the slope out to here, if the ray misses it)
            float x = (i + 0.5f) / (kRes * 0.5f) - 1, y = 1 - (j + 0.5f) / (kRes * 0.5f);
            float nd = nF + (nR * x + nU * y) * kTan, dt, g1;
            if (nd < -0.02f && K / nd > 0) { dt = K / nd; g1 = fabsf(dt / nd) * step; }
            else {
                float xc = (ci + 0.5f) / (kRes * 0.5f) - 1, yc = 1 - (cj + 0.5f) / (kRes * 0.5f);
                float ndc = nF + (nR * xc + nU * yc) * kTan;
                if (ndc > -0.02f || K / ndc <= 0) { ++g_why[7]; return 2; }   // (the plane edge-on to the lamp in the cell)
                dt = K / ndc; g1 = fabsf(dt / ndc) * step;
                dt += g1 * r;
            }
            uint16_t q = z[j * kRes + i];
            if (q >= 65530) { allDark = false; if (!allLit) { ++g_why[9]; return 2; } continue; }   // (no caster that way)
            float zz = q / 65534.0f * farM;
            if (allLit && noSelf && zz > dt - ext - 0.1f) { allDark = false; if (!allLit) return 2; continue; }   // (--stats: the surface's own texels as no blocker)
            if (allLit) {
                float twd = 2 * kTan * dt / kRes;
                float gap = dt - bias(dt) - zz;   // (how far in front of the pixel's depth: the game's dr - db)
                float pen = gap > 0 ? g_lampSize * gap / std::max(zz, 0.1f) / twd : 0;
                pen = pen < 1 ? 1 : pen > g_blur ? g_blur : pen;
                float reach = pen + 1.5f;
                if (r <= reach) {
                    float d1 = dt + g1 * reach + ext;
                    if (zz < d1 - bias(d1)) allLit = false;
                }
            }
            if (allDark) {
                float d0 = dt - g1 * reachMax - ext;
                if (!(zz < d0 - bias(d0))) allDark = false;
            }
            if (!allLit && !allDark) {
                ++g_why[9];
                if (g_stats && (g_diagN++ % 37) == 0) Diag(L, face0, a0, a1, b0, b1, i0, i1, j0, j1, K, nF, nR, nU, step, ext, farM, dmin);
                return 2;
            }
        }
    return allLit ? 1 : allDark ? 0 : 2;
}

// ---- pictures (stored-block PNG, as NewLook's)
static unsigned Crc(const unsigned char* d, size_t n, unsigned c = 0xFFFFFFFFu)
{
    static unsigned t[256]; static bool made;
    if (!made) { for (unsigned i = 0; i < 256; ++i) { unsigned k = i; for (int j = 0; j < 8; ++j) k = k & 1 ? 0xEDB88320u ^ (k >> 1) : k >> 1; t[i] = k; } made = true; }
    for (size_t i = 0; i < n; ++i) c = t[(c ^ d[i]) & 255] ^ (c >> 8);
    return c;
}
static void Chunk(FILE* f, const char* type, const unsigned char* d, unsigned n)
{
    unsigned char b[4] = { (unsigned char)(n >> 24), (unsigned char)(n >> 16), (unsigned char)(n >> 8), (unsigned char)n };
    fwrite(b, 1, 4, f); fwrite(type, 1, 4, f); if (n) fwrite(d, 1, n, f);
    unsigned c = Crc((const unsigned char*)type, 4); c = Crc(d, n, c) ^ 0xFFFFFFFFu;
    unsigned char e[4] = { (unsigned char)(c >> 24), (unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c };
    fwrite(e, 1, 4, f);
}
static void WritePng(const char* path, const unsigned char* rgb, int w, int h)
{
    FILE* f = fopen(path, "wb");
    if (!f) return;
    static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    fwrite(sig, 1, 8, f);
    unsigned char ih[13] = { (unsigned char)(w >> 24), (unsigned char)(w >> 16), (unsigned char)(w >> 8), (unsigned char)w,
                             (unsigned char)(h >> 24), (unsigned char)(h >> 16), (unsigned char)(h >> 8), (unsigned char)h, 8, 2, 0, 0, 0 };
    Chunk(f, "IHDR", ih, 13);
    size_t row = (size_t)w * 3 + 1, raw = (size_t)h * row;
    std::vector<unsigned char> r(raw), z;
    for (int y = 0; y < h; ++y) { r[y * row] = 0; memcpy(&r[y * row + 1], rgb + (size_t)y * w * 3, (size_t)w * 3); }
    z.reserve(raw + raw / 65535 * 5 + 16);
    z.push_back(0x78); z.push_back(0x01);
    unsigned a = 1, b = 0;
    for (size_t i = 0; i < raw; ++i) { a = (a + r[i]) % 65521; b = (b + a) % 65521; }
    for (size_t p = 0; p < raw; p += 65535) {
        unsigned len = (unsigned)(raw - p < 65535 ? raw - p : 65535);
        z.push_back(p + len >= raw ? 1 : 0);
        z.push_back((unsigned char)(len & 255)); z.push_back((unsigned char)(len >> 8));
        z.push_back((unsigned char)(~len & 255)); z.push_back((unsigned char)((~len >> 8) & 255));
        z.insert(z.end(), r.begin() + p, r.begin() + p + len);
    }
    unsigned ad = (b << 16) | a;
    z.push_back((unsigned char)(ad >> 24)); z.push_back((unsigned char)(ad >> 16)); z.push_back((unsigned char)(ad >> 8)); z.push_back((unsigned char)ad);
    Chunk(f, "IDAT", z.data(), (unsigned)z.size());
    Chunk(f, "IEND", 0, 0);
    fclose(f);
}
static void Tone(const float* e, float expo, unsigned char* o)
{
    for (int k = 0; k < 3; ++k) { float v = e[k] * expo; v = v / (1 + v); v = powf(v, 1 / 2.2f); o[k] = (unsigned char)(v * 255 + 0.5f); }
}
static uint16_t Half(float f)
{
    uint32_t x; memcpy(&x, &f, 4);
    uint32_t s = (x >> 16) & 0x8000; int e = (int)((x >> 23) & 255) - 127 + 15; uint32_t m = x & 0x7FFFFF;
    if (e <= 0) return (uint16_t)s;
    if (e >= 31) return (uint16_t)(s | 0x7BFF);
    return (uint16_t)(s | (e << 10) | (m >> 13));
}

static void Parallel(int n, int threads, const std::function<void(int, int)>& fn)   // fn(item, thread)
{
    std::atomic<int> next(0);
    std::vector<std::thread> th;
    for (int t = 0; t < threads; ++t) th.emplace_back([&, t]() { for (;;) { int k = next++; if (k >= n) break; fn(k, t); } });
    for (auto& t : th) t.join();
}

// the running game's player car (else camera) position: NewLook's lamp map link (GET /pos on 127.0.0.1:27060)
static bool GamePos(float* out)
{
    WSADATA wd;
    if (WSAStartup(MAKEWORD(2, 2), &wd)) return false;
    bool ok = false;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s != INVALID_SOCKET) {
        DWORD to = 3000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof(to));
        sockaddr_in a = {};
        a.sin_family = AF_INET; a.sin_port = htons(27060); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (!connect(s, (sockaddr*)&a, sizeof(a))) {
            const char* req = "GET /pos HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n";
            send(s, req, (int)strlen(req), 0);
            char b[4096]; int n = 0, k;
            while (n < (int)sizeof(b) - 1 && (k = recv(s, b + n, (int)sizeof(b) - 1 - n, 0)) > 0) n += k;
            b[n] = 0;
            const char* c = strstr(b, "\"car\": [");
            const char* m = strstr(b, "\"cam\": [");
            if (c && sscanf(c + 8, "%f, %f, %f", &out[0], &out[1], &out[2]) == 3) ok = true;
            else if (m && sscanf(m + 8, "%f, %f, %f", &out[0], &out[1], &out[2]) == 3) ok = true;
        }
        closesocket(s);
    }
    WSACleanup();
    return ok;
}

int main(int argc, char** argv)
{
    DWORD t0 = GetTickCount();
    float atX = 0, atZ = 0, atR = 80, px = 3; bool at = false, coverOnly = false, noScan = false, rGiven = false, here = false; int threads = 0;
    GetModuleFileNameA(0, g_dir, MAX_PATH);
    { char* s = strrchr(g_dir, '\\'); if (s) s[1] = 0; }
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--cell") && i + 1 < argc) g_cell = (float)atof(argv[++i]);
        if (!strcmp(argv[i], "--stats")) g_stats = true;
        else if (!strcmp(argv[i], "--noflat")) g_flatOn = false;
        else if (!strcmp(argv[i], "--px") && i + 1 < argc) px = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--at") && i + 2 < argc) { atX = (float)atof(argv[++i]); atZ = (float)atof(argv[++i]); at = true; }
        else if (!strcmp(argv[i], "--r") && i + 1 < argc) { atR = (float)atof(argv[++i]); rGiven = true; }
        else if (!strcmp(argv[i], "--area") && i + 2 < argc) { atX = (float)atof(argv[++i]); atZ = (float)atof(argv[++i]); at = true; g_areaOn = true; }
        else if (!strcmp(argv[i], "--here")) { here = true; at = true; g_areaOn = true; }
        else if (!strcmp(argv[i], "--threads") && i + 1 < argc) threads = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--cover")) coverOnly = true;
        else if (!strcmp(argv[i], "--noscan")) noScan = true;
        else if (argv[i][0] != '-') { strncpy(g_dir, argv[i], MAX_PATH - 2); size_t n = strlen(g_dir); while (n && (g_dir[n - 1] == '"' || g_dir[n - 1] == '.')) g_dir[--n] = 0; if (n && g_dir[n - 1] != '\\') strcat(g_dir, "\\"); }
    }
    g_cell = g_cell < 0.125f ? 0.125f : g_cell > 4 ? 4 : g_cell;
    px = px < 0.25f ? 0.25f : px;
    for (int f = 0; f < 6; ++f) Axes(f, s_ax[f][0], s_ax[f][1], s_ax[f][2]);
    sprintf(g_out, "%sNewLook_bake\\", g_dir);
    CreateDirectoryA(g_out, 0);
    char p[MAX_PATH]; sprintf(p, "%sbake.log", g_out);
    g_log = fopen(p, "w");
    Log("NewLookBake 2.2.0-dev.269: %s, cell %.2f m", g_dir, g_cell);
    {   // (dev.268) the game's lamp size and shadow blur: how far its soft shadows reach round an edge (NewLook.ini)
        char ini[MAX_PATH]; sprintf(ini, "%sNewLook.ini", g_dir);
        FILE* f = fopen(ini, "r");
        if (f) {
            char line[256];
            while (fgets(line, sizeof(line), f)) {
                float v;
                if (sscanf(line, "LampSize=%f", &v) == 1 && v >= 0 && v < 10) g_lampSize = v;
                else if (sscanf(line, "LampShadowBlur=%f", &v) == 1 && v >= 1 && v <= 12) g_blur = v;
            }
            fclose(f);
        }
        Log("shadows as the game's: lamp size %.2f m, blur up to %.0f texels (NewLook.ini LampSize, LampShadowBlur: bake again after changing them)", g_lampSize, g_blur);
    }
    if (here) {
        float gp[3];
        if (!GamePos(gp)) { Log("--here: the game does not answer (running? NewLook's \"Lamp map page link\" on?)"); return 3; }
        atX = gp[0]; atZ = gp[2];
        Log("--here: the game's car at %.1f %.1f %.1f", gp[0], gp[1], gp[2]);
    }
    if (g_areaOn) {
        if (!rGiven) atR = 150;
        atR = atR < 10 ? 10 : atR > 2000 ? 2000 : atR;
        g_area[0] = atX - atR; g_area[1] = atX + atR; g_area[2] = atZ - atR; g_area[3] = atZ + atR;
        Log("area: x %.0f .. %.0f, z %.0f .. %.0f (+- %.0f m round %.0f %.0f): only this baked", g_area[0], g_area[1], g_area[2], g_area[3], atR, atX, atZ);
    }
    if (!LoadLamps()) return 2;
    int nt = threads > 0 ? threads : (int)std::thread::hardware_concurrency();
    nt = nt < 1 ? 1 : nt > 64 ? 64 : nt;

    // ---- coverage: which lamps have their 6 faces on disk (made for this very place, version 2)
    int nOn = 0, nFull = 0, nPart = 0, nNone = 0, nBad = 0, nOff = 0, nAlways = 0;
    float mn[3] = { 1e9f, 1e9f, 1e9f }, mx[3] = { -1e9f, -1e9f, -1e9f };
    for (BLamp& L : g_l) {
        for (int k = 0; k < 3; ++k) { mn[k] = std::min(mn[k], L.p[k]); mx[k] = std::max(mx[k], L.p[k]); }
        if (L.on <= 0) { ++nOff; continue; }
        ++nOn; if (L.on == 2) ++nAlways;
        for (int face = 0; face < 6; ++face) {
            Head h;
            if (!ReadHead(L.hash, face, h)) continue;
            float dp = fabsf(h.pos[0] - L.p[0]) + fabsf(h.pos[1] - L.p[1]) + fabsf(h.pos[2] - L.p[2]);
            if (memcmp(h.magic, "NLSM", 4) || h.ver != 2 || h.res != kRes || h.face != face || dp > 0.3f || h.far_ <= 0) { ++L.bad; continue; }
            L.faces |= 1 << face;
            L.fFar[face] = h.far_; L.fNear[face] = h.near_;
            memcpy(L.fPos[face], h.pos, 12);
        }
        if (L.faces == 63) ++nFull; else if (L.faces) ++nPart; else ++nNone;
        if (L.bad) ++nBad;
    }
    Log("lamps: %d (%d off: group off; %d lit, %d of them always on)", (int)g_l.size(), nOff, nOn, nAlways);
    Log("shadow maps on disk: %d lamps all 6 faces, %d some, %d none; %d with old / other faces (version 1, moved since)", nFull, nPart, nNone, nBad);
    Log("lamps' area: x %.0f .. %.0f, y %.0f .. %.0f, z %.0f .. %.0f m", mn[0], mx[0], mn[1], mx[1], mn[2], mx[2]);
    {
        sprintf(p, "%smissing.txt", g_out);
        FILE* f = fopen(p, "w");
        if (f) {
            fprintf(f, "# lamps without all 6 shadow faces on disk (drive or fly past them at night, NewLook's LampShadowCache on: each\n# face is saved once drawn within 40 m): index (1-based, as the lamp editor) x y z  faces found (bits)  group\n");
            for (const BLamp& L : g_l) if (L.on > 0 && L.faces != 63) fprintf(f, "%d %.1f %.1f %.1f %d %d\n", L.idx + 1, L.p[0], L.p[1], L.p[2], L.faces, L.group);
            fclose(f);
        }
    }

    std::vector<int> lit;
    for (int i = 0; i < (int)g_l.size(); ++i) {
        const BLamp& L = g_l[i];
        if (L.on <= 0 || !L.faces) continue;
        if (g_areaOn && (L.p[0] + L.R < g_area[0] || L.p[0] - L.R > g_area[1] || L.p[2] + L.R < g_area[2] || L.p[2] - L.R > g_area[3])) continue;
        lit.push_back(i);
    }
    // dev.267: the lamps baked (their light in the file; the game leaves them out where it has the bake): all 6 faces.
    // dev.268: the always-on ones too (the cells keep their part of the summed light apart: by day it stays)
    std::vector<int> bakedL, fileIdx(g_l.size(), -1);
    for (int i : lit) if (g_l[i].faces == 63) { fileIdx[i] = (int)bakedL.size(); bakedL.push_back(i); }
    if (bakedL.size() > 65534) { Log("more than 65534 lamps to bake: the file holds a lamp's index in 16 bits"); return 4; }
    { int al = 0; for (int i : bakedL) if (g_l[i].on == 2) ++al; Log("lamps baked: %d, %d of them always on (of %d with faces reaching in; those lacking faces stay live)", (int)bakedL.size(), al, (int)lit.size()); }
    if (g_areaOn) {   // the area's own lamps: how many are ready
        int a = 0, f = 0, p2 = 0, n0 = 0, off = 0;
        std::string miss;
        for (const BLamp& L : g_l) {
            if (!InArea(L.p)) continue;
            ++a;
            if (L.on <= 0) { ++off; continue; }
            if (L.faces == 63) { ++f; continue; }
            if (L.faces) ++p2; else ++n0;
            char b[32]; sprintf(b, "%s%d", miss.empty() ? "" : " ", L.idx + 1);
            if (miss.size() < 600) miss += b;
        }
        Log("area's lamps: %d (%d in groups off); all 6 faces %d, some %d, none %d; lamps reaching in: %d", a, off, f, p2, n0, (int)lit.size());
        if (!miss.empty()) Log("  without all faces (drive past at night, LampShadowCache on): %s%s", miss.c_str(), miss.size() >= 600 ? " ..." : "");
    }
    long long scanCells = 0, scanBlocks = 0, scanRaw = 0;
    if (!coverOnly) {
        // ---- the faces into memory (~130 KB each)
        std::atomic<long long> facesRead(0);
        Parallel((int)lit.size(), nt, [&](int k, int) {
            BLamp& L = g_l[lit[k]];
            for (int face = 0; face < 6; ++face) if ((L.faces & (1 << face)) && ReadFace(L.hash, face, L.z[face])) ++facesRead;
        });
        Log("faces read: %lld (%.0f MB)", (long long)facesRead, facesRead * kRes * kRes * 2 / 1048576.0);
        Parallel((int)bakedL.size(), nt, [&](int k, int) { Blocks(g_l[bakedL[k]]); });
        // ---- receivers
        {
            std::vector<std::unordered_map<uint64_t, LRec>> loc(nt);
            Parallel((int)lit.size(), nt, [&](int k, int t) {
                CasterRecs(g_l[lit[k]], loc[t]);
                std::vector<std::pair<uint64_t, LRec>> v(loc[t].begin(), loc[t].end());
                AddRecs(v, 1);
            });
        }
        long long cc = 0; for (auto& kv : g_tiles) cc += kv.second->c.size();
        Log("receivers from the casters: %lld points, %lld cells", (long long)g_casterPts, cc);
        if (!noScan) {
            scanCells = LoadScan(scanBlocks, scanRaw);
            long long c2 = 0; for (auto& kv : g_tiles) c2 += kv.second->c.size();
            if (scanBlocks) Log("receivers from the scan (BakeScan): %lld blocks, %lld cells in them, %lld new cells (%lld in all)", scanBlocks, scanRaw, c2 - cc, c2);
            else Log("no scan.bin yet: turn on \"Bake: record surfaces (drive)\" (lamps section) and drive round at any time: roads and the ground come from it");
        }
        // ---- the lamps by tile (those whose radius reaches into it). dev.267: only the baked ones light the cells (lit at
        // night, all 6 faces): the others stay live in the game (their faces still gave receivers above)
        std::unordered_map<uint64_t, std::vector<int>> lampsAt;
        for (int i : bakedL) {
            const BLamp& L = g_l[i];
            float R = L.R + 1;
            int x0 = (int)floorf((L.p[0] - R) / g_cell), x1 = (int)floorf((L.p[0] + R) / g_cell);
            int z0 = (int)floorf((L.p[2] - R) / g_cell), z1 = (int)floorf((L.p[2] + R) / g_cell);
            for (int tz = FloorDiv(z0, kTile); tz <= FloorDiv(z1, kTile); ++tz)
                for (int tx = FloorDiv(x0, kTile); tx <= FloorDiv(x1, kTile); ++tx) lampsAt[TileKey(tx, tz)].push_back(i);
        }
        // ---- the light
        std::vector<Tile*> tl;
        for (auto& kv : g_tiles) tl.push_back(kv.second);
        std::atomic<long long> evals(0), noFace(0), litCells(0), testedCells(0), topN(0), stN[3] = {};
        Parallel((int)tl.size(), nt, [&](int k, int) {
            Tile* T = tl[k];
            auto it = lampsAt.find(TileKey(T->tx, T->tz));
            if (it == lampsAt.end()) return;
            const std::vector<int>& ls = it->second;
            long long ev = 0, nf = 0, lc = 0, tc = 0, tn = 0, sn[3] = {};
            struct Cand { int li; float sc, ndl, kk, l[3]; };
            std::vector<Cand> cand;
            for (auto& kv : T->c) {
                Rec& c = kv.second;
                int lx = (int)(kv.first & 63), lz = (int)((kv.first >> 6) & 63), iy = CellY(kv.first);
                float q[3] = { c.p[0] / c.w, c.p[1] / c.w, c.p[2] / c.w };
                float P[3] = { (T->tx * kTile + lx) * g_cell + q[0], iy * g_cell + q[1], (T->tz * kTile + lz) * g_cell + q[2] };
                float nl = sqrtf(c.n[0] * c.n[0] + c.n[1] * c.n[1] + c.n[2] * c.n[2]);
                float N[3] = { 0, 1, 0 };
                if (nl > 1e-4f) for (int j = 0; j < 3; ++j) N[j] = c.n[j] / nl;
                // its surfaces' spread along the normal (two at different heights in one cell: a kerb)
                float C[6] = { c.m[0] / c.w - q[0] * q[0], c.m[1] / c.w - q[1] * q[1], c.m[2] / c.w - q[2] * q[2],
                               c.m[3] / c.w - q[0] * q[1], c.m[4] / c.w - q[0] * q[2], c.m[5] / c.w - q[1] * q[2] };
                float var = N[0] * N[0] * C[0] + N[1] * N[1] * C[1] + N[2] * N[2] * C[2] + 2 * (N[0] * N[1] * C[3] + N[0] * N[2] * C[4] + N[1] * N[2] * C[5]);
                float ext = 2.5f * sqrtf(var > 0 ? var : 0) + 0.02f;
                float T1[3], T2[3];   // (the cell's plane)
                {
                    float a[3] = { fabsf(N[1]) < 0.9f ? 0.0f : 1.0f, fabsf(N[1]) < 0.9f ? 1.0f : 0.0f, 0 };
                    T1[0] = a[1] * N[2] - a[2] * N[1]; T1[1] = a[2] * N[0] - a[0] * N[2]; T1[2] = a[0] * N[1] - a[1] * N[0];
                    float tl1 = sqrtf(T1[0] * T1[0] + T1[1] * T1[1] + T1[2] * T1[2]); for (int j = 0; j < 3; ++j) T1[j] /= tl1;
                    T2[0] = N[1] * T1[2] - N[2] * T1[1]; T2[1] = N[2] * T1[0] - N[0] * T1[2]; T2[2] = N[0] * T1[1] - N[1] * T1[0];
                }
                memset(c.e, 0, sizeof(c.e)); memset(c.d, 0, sizeof(c.d)); memset(c.ea, 0, sizeof(c.ea)); c.ls = 0; c.la = 0; c.tested = 0;
                for (int j = 0; j < 4; ++j) { c.lid[j] = -1; c.st[j] = 0; }
                float Pv[3] = { P[0] + N[0] * 0.05f, P[1] + N[1] * 0.05f, P[2] + N[2] * 0.05f };   // (off the surface a little: no self-shadow)
                cand.clear();
                for (int li : ls) {
                    const BLamp& L = g_l[li];
                    float Ln[3] = { L.p[0], L.p[1], L.p[2] };
                    if (L.hw + L.hh > 0) {
                        float qq[3] = { P[0] - L.p[0], P[1] - L.p[1], P[2] - L.p[2] };
                        float a = qq[0] * L.U[0] + qq[1] * L.U[1] + qq[2] * L.U[2], b = qq[0] * L.V[0] + qq[1] * L.V[1] + qq[2] * L.V[2];
                        a = a < -L.hw ? -L.hw : a > L.hw ? L.hw : a; b = b < -L.hh ? -L.hh : b > L.hh ? L.hh : b;
                        for (int j = 0; j < 3; ++j) Ln[j] += L.U[j] * a + L.V[j] * b;
                    }
                    float dv[3] = { Ln[0] - P[0], Ln[1] - P[1], Ln[2] - P[2] };
                    float r2 = dv[0] * dv[0] + dv[1] * dv[1] + dv[2] * dv[2], R2 = L.R * L.R;
                    if (r2 >= R2) continue;
                    c.tested = 1;   // (dev.267: within a baked lamp's radius: the game takes the bake here, lit or not)
                    float ri = 1.0f / sqrtf(r2 > 1e-6f ? r2 : 1e-6f);
                    Cand cd; cd.li = li;
                    for (int j = 0; j < 3; ++j) cd.l[j] = dv[j] * ri;
                    cd.ndl = N[0] * cd.l[0] + N[1] * cd.l[1] + N[2] * cd.l[2];
                    float f = 1 - r2 / R2; f *= f;
                    if (L.cosc > 0) {
                        float cc2 = (-(cd.l[0] * L.dirN[0] + cd.l[1] * L.dirN[1] + cd.l[2] * L.dirN[2]) - L.cosc) / (1 - L.cosc);
                        cc2 = cc2 < 0 ? 0 : cc2 > 1 ? 1 : cc2;
                        f *= cc2 * cc2;
                    }
                    if (f <= 0) continue;
                    cd.kk = f / (r2 + 0.25f);
                    // its rank here: its light, n.l eased (a normal map tilts a pixel's own normal off the cell's)
                    float e = cd.ndl + 0.3f; e = e < 0 ? 0 : e > 1 ? 1 : e;
                    cd.sc = Lum(L.col) * cd.kk * e;
                    if (cd.sc < 1e-6f) continue;
                    cand.push_back(cd);
                }
                std::sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.sc > b.sc; });
                // the 4 strongest that light the cell (dev.268: one dark over all of it is left out, no light anywhere there:
                // the next one taken; up to 12 tested): by index, their shadow state (the game works out their light)
                int nTop = 0, tests = 0;
                bool cEdge[3] = { false, false, false }, cReal = false;
                for (int qn = 0; qn < (int)cand.size(); ++qn) {
                    const Cand& cd = cand[qn];
                    const BLamp& L = g_l[cd.li];
                    float vis = -2;
                    bool isTop = false;
                    if (nTop < 4 && tests < 12) {
                        int st0 = State(L, P, N, T1, T2, g_cell, ext), st = st0;
                        if (st0 == 2 && g_flatOn) {   // (dev.269: flat over its reach: lit / dark)
                            int ft = FlatTest(L, P, N, T->tx * kTile + lx, iy, T->tz * kTile + lz, ext);
                            ++g_flat[ft + 1];
                            if (ft == 1) st = 1; else if (ft == 2) st = 0;
                        }
                        if (st == 2) cReal = true;
                        ++tests; ++sn[st]; ++tn;
                        if (g_stats) {   // the same over the cell itself (its box's share of the plane, + 0.1 m), and that with the surface's own texels left out
                            float C3[3] = { (T->tx * kTile + lx + 0.5f) * g_cell, (iy + 0.5f) * g_cell, (T->tz * kTile + lz + 0.5f) * g_cell };
                            float dn = (C3[0] - P[0]) * N[0] + (C3[1] - P[1]) * N[1] + (C3[2] - P[2]) * N[2];
                            float Pc[3] = { C3[0] - N[0] * dn, C3[1] - N[1] * dn, C3[2] - N[2] * dn };
                            float h1 = 0.5f * g_cell * (fabsf(T1[0]) + fabsf(T1[1]) + fabsf(T1[2])), h2 = 0.5f * g_cell * (fabsf(T2[0]) + fabsf(T2[1]) + fabsf(T2[2]));
                            float fo = std::max(h1, h2) + 0.1f;
                            int s1 = State(L, Pc, N, T1, T2, fo, ext), s2 = State(L, Pc, N, T1, T2, fo, ext, true);
                            if (st0 == 2 && ((lx * 11 + lz * 5 + (iy & 1023) * 3) % 10) == 0) SubGridTest(L, P, N, T->tx * kTile + lx, iy, T->tz * kTile + lz, ext);   // (1 in 10)
                            if (st0 == 2 && ((lx * 7 + lz * 13 + iy) % 5) == 0) {   // (1 cell in 5)
                                int sd = Bucket(N), axn = sd <= 2 ? 1 : sd <= 4 ? 0 : 2, e1 = axn == 0 ? 1 : 0, e2 = axn == 2 ? 1 : 2;
                                float vv[5][5]; bool bad = false;
                                float vmin = 2, vmax = -1;
                                for (int b = 0; b < 5 && !bad; ++b)
                                    for (int a = 0; a < 5; ++a) {
                                        float Q[3] = { Pc[0], Pc[1], Pc[2] };
                                        Q[e1] += (a - 2) * 0.5f * g_cell; Q[e2] += (b - 2) * 0.5f * g_cell;
                                        float dd2 = (Q[0] - P[0]) * N[0] + (Q[1] - P[1]) * N[1] + (Q[2] - P[2]) * N[2];
                                        if (fabsf(N[axn]) > 0.3f) Q[axn] -= dd2 / N[axn];   // (onto its plane)
                                        float vl = VisLive(L, Q, N);
                                        if (vl < 0) { bad = true; break; }
                                        vv[b][a] = vl; vmin = std::min(vmin, vl); vmax = std::max(vmax, vl);
                                    }
                                if (!bad) {
                                    double m0 = 0, ma = 0, mb = 0;
                                    for (int b = 0; b < 5; ++b) for (int a = 0; a < 5; ++a) { m0 += vv[b][a]; ma += vv[b][a] * (a - 2); mb += vv[b][a] * (b - 2); }
                                    m0 /= 25; ma /= 50; mb /= 50;   // (sum of (a-2)^2 over the grid: 50)
                                    double res = 0;
                                    for (int b = 0; b < 5; ++b) for (int a = 0; a < 5; ++a) res = std::max(res, fabs(vv[b][a] - (m0 + ma * (a - 2) + mb * (b - 2))));
                                    const float tau[4] = { 0.02f, 0.03f, 0.05f, 0.1f };
                                    for (int k = 0; k < 4; ++k) if (res <= tau[k]) ++g_vf[k][0];
                                    ++g_vfN[0];
                                    if (vmax - vmin < 0.01f) { if (vmax > 0.99f) ++g_vc[0]; else if (vmin < 0.01f) ++g_vc[1]; else ++g_vc[2]; }
                                    int db2 = (int)(sqrtf((Pc[0] - L.p[0]) * (Pc[0] - L.p[0]) + (Pc[1] - L.p[1]) * (Pc[1] - L.p[1]) + (Pc[2] - L.p[2]) * (Pc[2] - L.p[2])) / 10);
                                    db2 = db2 > 3 ? 3 : db2;
                                    ++g_vf[db2][3]; if (res <= 0.03f) ++g_vf[db2][2];
                                }
                            }
                            ++g_sv[0][st0]; ++g_sv[1][s1]; ++g_sv[2][s2];
                            if (st0 == 2) cEdge[0] = true;
                            if (s1 == 2) cEdge[1] = true;
                            if (s2 == 2) cEdge[2] = true;
                        }
                        if (st == 0) vis = 0;
                        else { c.lid[nTop] = fileIdx[cd.li]; c.st[nTop] = (unsigned char)st; ++nTop; isTop = true; vis = st == 1 ? 1.0f : -2; }
                    }
                    if (cd.ndl <= 0) continue;
                    if (Lum(L.col) * cd.kk < 1e-5f) continue;
                    ++ev;
                    if (vis < -1) {
                        vis = Vis(L, Pv);
                        if (vis < 0) { ++nf; continue; }   // (that face is not on disk: nothing known, no light)
                    }
                    float kk = cd.kk * cd.ndl * vis;
                    if (kk <= 0) continue;
                    float E[3] = { L.col[0] * kk, L.col[1] * kk, L.col[2] * kk };
                    float lum = Lum(E);
                    for (int j = 0; j < 3; ++j) c.ea[j] += E[j];
                    if (isTop) continue;
                    for (int j = 0; j < 3; ++j) { c.e[j] += E[j]; c.d[j] += cd.l[j] * lum; }   // (the rest: summed)
                    c.ls += lum;
                    if (L.on == 2) c.la += lum;
                }
                if (Lum(c.ea) > 1e-4f) ++lc;
                if (c.tested) ++tc;
                if (tests > 0) { ++g_cv[3]; for (int v = 0; v < 3; ++v) if (cEdge[v]) ++g_cv[v]; if (cReal) ++g_fcell[0]; }
            }
            evals += ev; noFace += nf; litCells += lc; testedCells += tc; topN += tn;
            for (int j = 0; j < 3; ++j) stN[j] += sn[j];
        });
        Log("light: %lld lamp x cell tests, %lld without a face on disk, %lld cells lit, %lld within a baked lamp's radius (written)", (long long)evals, (long long)noFace, (long long)litCells, (long long)testedCells);
        long long kept = stN[1] + stN[2];
        Log("the cells' strongest lamps: %lld tested, %lld kept (up to 4 a cell): lit %lld, an edge (worked out live) %lld (%.1f %%); dark (left out) %lld", (long long)topN,
            kept, (long long)stN[1], (long long)stN[2], kept ? 100.0 * stN[2] / kept : 0.0, (long long)stN[0]);
        if (g_stats) {
            const char* nm[3] = { "now (+- 0.5 m round the cell's middle)", "the cell itself (+ 0.1 m)", "the cell itself, its own texels no blocker" };
            for (int v = 0; v < 3; ++v) {
                long long d = g_sv[v][0], l = g_sv[v][1], e = g_sv[v][2], t = d + l + e;
                Log("stats %-44s dark %lld, lit %lld, edge %lld (%.1f %% of the lit + edge); cells with an edge lamp %.1f %%", nm[v], d, l, e, l + e ? 100.0 * e / (l + e) : 0.0,
                    g_cv[3] ? 100.0 * g_cv[v] / g_cv[3] : 0.0);
            }
        }
        if (g_stats && g_vfN[0]) {
            long long n = g_vfN[0];
            Log("vis: %lld edges (1 in 5) with the game's shadow worked out over the cell's reach (5 x 5 points, 16 turns): a plane within 0.02: %.1f %%, 0.03: %.1f %%, 0.05: %.1f %%, 0.1: %.1f %%",
                n, 100.0 * g_vf[0][0] / n, 100.0 * g_vf[1][0] / n, 100.0 * g_vf[2][0] / n, 100.0 * g_vf[3][0] / n);
            Log("vis: flat there (within 0.01): all lit %.1f %%, all dark %.1f %%, one value between %.1f %%", 100.0 * g_vc[0] / n, 100.0 * g_vc[1] / n, 100.0 * g_vc[2] / n);
            Log("vis: within 0.03 by distance: <10 m %lld of %lld, 10-20 %lld of %lld, 20-30 %lld of %lld, >30 %lld of %lld",
                (long long)g_vf[0][2], (long long)g_vf[0][3], (long long)g_vf[1][2], (long long)g_vf[1][3], (long long)g_vf[2][2], (long long)g_vf[2][3], (long long)g_vf[3][2], (long long)g_vf[3][3]);
        }
        {
            long long n = g_flat[0] + g_flat[1] + g_flat[2] + g_flat[3] + g_flat[4];
            if (n) Log("  edges flat over the cell's reach (the game's filter, within 0.004; dev.269): taken as lit %lld (%.1f %%), dark %lld (%.1f %%); one value between %.1f %%, a real edge %.1f %% (no face %.1f %%)",
                       (long long)g_flat[2], 100.0 * g_flat[2] / n, (long long)g_flat[3], 100.0 * g_flat[3] / n, 100.0 * g_flat[4] / n, 100.0 * g_flat[1] / n, 100.0 * g_flat[0] / n);
            else if (!g_flatOn) Log("  edges flat over the cell's reach: not looked for (--noflat, as dev.268)");
            if (g_cv[3]) Log("  cells with a lamp's edge (its shadow live in the game): %.1f %% of those with a lamp tested", 100.0 * g_fcell[0] / g_cv[3]);
            if (g_stats && g_cv[3]) Log("stats: cells with an edge lamp by State alone %.1f %%", 100.0 * g_cv[0] / g_cv[3]);
        }
        if (g_stats && g_sgN) {
            long long n = g_sgN;
            Log("subgrid: %lld edges (1 in 10): the game's shadow (16 turns) from a grid over the cell (8-bit, bilinear) vs itself at 16 points each; flat (< 0.004) over the cell %.1f %%", n, 100.0 * g_sgFlat / n);
            const char* rn[3] = { "every 0.0625 m (9 x 9)", "every 0.125 m (5 x 5)", "every 0.25 m (3 x 3)" };
            for (int r = 0; r < 3; ++r) {
                Log("subgrid: %-23s on the plane: max err <= 0.004 %5.1f %%, 0.01 %5.1f %%, 0.02 %5.1f %%, 0.05 %5.1f %%; mean %.4f", rn[r],
                    100.0 * g_sgOn[r][0] / n, 100.0 * g_sgOn[r][1] / n, 100.0 * g_sgOn[r][2] / n, 100.0 * g_sgOn[r][3] / n, g_sgSumOn[r] / 1e6 / g_sgPts);
                Log("subgrid: %-23s +- the spread:  max err <= 0.004 %5.1f %%, 0.01 %5.1f %%, 0.02 %5.1f %%, 0.05 %5.1f %%; mean %.4f", "",
                    100.0 * g_sgOff[r][0] / n, 100.0 * g_sgOff[r][1] / n, 100.0 * g_sgOff[r][2] / n, 100.0 * g_sgOff[r][3] / n, g_sgSumOff[r] / 1e6 / g_sgPts);
            }
        }
        if (g_stats && g_dgN) {
            const char* bn[6] = { "none in front", "<= 5 %", "5 .. 25 %", "25 .. 75 %", "75 .. <100 %", "all" };
            Log("diag: %lld mixed edges looked at whole (1 in 37), by the share of their texels with a caster in front (>= 0.1 m):", (long long)g_dgN);
            for (int b = 0; b < 6; ++b) if (g_dg[0][b])
                Log("diag:   %-14s %5.1f %% of them; texels each %.0f: no caster %.0f, the surface itself %.0f, 0.1-0.5 m in front %.0f, further %.0f", bn[b],
                    100.0 * g_dg[0][b] / g_dgN, (double)g_dg[1][b] / g_dg[0][b], (double)g_dg[2][b] / g_dg[0][b], (double)g_dg[3][b] / g_dg[0][b], (double)g_dg[4][b] / g_dg[0][b], (double)g_dg[5][b] / g_dg[0][b]);
            const char* dn[6] = { "<5 m", "5-10", "10-15", "15-20", "20-30", ">30" };
            char line[300]; int o = sprintf(line, "diag: by distance to the lamp:");
            for (int b = 0; b < 6; ++b) o += sprintf(line + o, " %s %lld (%lld with a caster)", dn[b], (long long)g_dDist[b], (long long)g_dFrontCnt[b]);
            Log("%s", line);
        }
        Log("  edges by reason: two faces %lld, at the face %lld, no blocks %lld, near plane %lld, past far %lld, face border %lld, edge-on %lld, behind %lld, mixed texels %lld",
            (long long)g_why[1], (long long)g_why[2], (long long)g_why[3], (long long)g_why[4], (long long)g_why[5], (long long)g_why[6], (long long)g_why[7], (long long)g_why[8], (long long)g_why[9]);
    }
    long long cells = 0;
    for (auto& kv : g_tiles) cells += kv.second->c.size();

    std::vector<Tile*> tl;
    for (auto& kv : g_tiles) tl.push_back(kv.second);
    std::sort(tl.begin(), tl.end(), [](Tile* a, Tile* b) { return a->tz != b->tz ? a->tz < b->tz : a->tx < b->tx; });
    if (!coverOnly) {
        // ---- the data (version 3, dev.268): the header; the baked lamps (64 bytes); the tile index; per tile its cells within
        // a baked lamp's radius (lit or not), 32 bytes each, as the game's table holds them:
        //   0: the cell in its tile (x | z << 6 | (y + 2^16) << 12 (17 bits) | its normal's side (1..6) << 29)
        //   1, 2: its 4 strongest lamps' file indices (16 bits each, 0xFFFF none)
        //   3: their shadow states (2 bits each: 0 dark, 1 lit, 2 an edge) | the normal (oct 8 + 8) << 8 | the always-on
        //      lamps' share of the rest (0..255) << 24
        //   4: the rest's irradiance r g (half)   5: b (half) | its main direction (oct) << 16
        //   6: how much of the rest comes from there (0..255) | the source (1 caster, 2 scan) << 8 | lamps by index << 16
        //   7: 0
        // (octahedral, y up: x z of v / (|x| + |y| + |z|), folded when y < 0; each 8 bits as 128 + 127 v)
        auto oct = [](const float* v) -> uint32_t {
            float s = fabsf(v[0]) + fabsf(v[1]) + fabsf(v[2]);
            if (s < 1e-12f) return 128u | (128u << 8);   // (straight up)
            float ox = v[0] / s, oz = v[2] / s;
            if (v[1] < 0) { float a = (1 - fabsf(oz)) * (ox >= 0 ? 1 : -1), b = (1 - fabsf(ox)) * (oz >= 0 ? 1 : -1); ox = a; oz = b; }
            int ix = (int)floorf(ox * 127 + 128.5f), iz = (int)floorf(oz * 127 + 128.5f);
            ix = ix < 1 ? 1 : ix > 255 ? 255 : ix; iz = iz < 1 ? 1 : iz > 255 ? 255 : iz;
            return (uint32_t)ix | ((uint32_t)iz << 8);
        };
        char tmp[MAX_PATH], fin[MAX_PATH];
        sprintf(fin, g_areaOn ? "%sarea_light.nlb" : "%slight.nlb", g_out);
        sprintf(tmp, "%s.tmp", fin);
        FILE* f = fopen(tmp, "wb");
        long long bytes = 0, written = 0, litW = 0;
        bool ok = false;
        if (f) {
            struct { char m[4]; int ver; float cell; int tile, tiles, lamps, res0, res1; } H = { { 'N', 'L', 'B', 'K' }, 3, g_cell, kTile, (int)tl.size(), (int)bakedL.size(),
                                                                                         (int)(g_blur * 100 + 0.5f), (int)(g_lampSize * 1000 + 0.5f) };
            fwrite(&H, sizeof(H), 1, f);
            for (int i : bakedL) {   // 64 bytes each: hash, place, radius, colour x power, aim, cone cosine, half width, half height, on (1 at night, 2 always)
                const BLamp& L = g_l[i];
                struct { uint32_t hash; float p[3], R, col[3], dir[3], cosc, hw, hh; int on, pad; } E = { L.hash, { L.p[0], L.p[1], L.p[2] }, L.R, { L.col[0], L.col[1], L.col[2] },
                                                                                                    { L.dir[0], L.dir[1], L.dir[2] }, L.cosc, L.hw, L.hh, L.on, 0 };
                fwrite(&E, sizeof(E), 1, f);
            }
            struct TI { int tx, tz, n, pad; long long off; };   // 24 bytes
            std::vector<TI> idx(tl.size());
            long long idxAt = _ftelli64(f);
            fwrite(idx.data(), sizeof(TI), idx.size(), f);   // (filled in after)
            std::vector<std::pair<uint32_t, const Rec*>> v;
            std::vector<uint32_t> out;
            for (size_t t = 0; t < tl.size(); ++t) {
                Tile* T = tl[t];
                v.clear();
                for (auto& c : T->c) if (c.second.tested) v.push_back(std::make_pair(c.first, &c.second));
                std::sort(v.begin(), v.end(), [](const std::pair<uint32_t, const Rec*>& a, const std::pair<uint32_t, const Rec*>& b) { return a.first < b.first; });
                idx[t].tx = T->tx; idx[t].tz = T->tz; idx[t].n = (int)v.size(); idx[t].pad = 0; idx[t].off = _ftelli64(f);
                out.resize(v.size() * 8);
                for (size_t q = 0; q < v.size(); ++q) {
                    const Rec& r = *v[q].second;
                    float N[3] = { r.n[0], r.n[1], r.n[2] };
                    float nl = sqrtf(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]);
                    if (nl > 1e-4f) for (int k = 0; k < 3; ++k) N[k] /= nl; else { N[0] = 0; N[1] = 1; N[2] = 0; }
                    float dl = sqrtf(r.d[0] * r.d[0] + r.d[1] * r.d[1] + r.d[2] * r.d[2]);
                    float kk = r.ls > 1e-9f ? dl / r.ls : 0;
                    kk = kk < 0 ? 0 : kk > 1 ? 1 : kk;
                    uint32_t k8 = (uint32_t)(kk * 255 + 0.5f);
                    float af = r.ls > 1e-9f ? r.la / r.ls : 0;
                    uint32_t a8 = (uint32_t)((af < 0 ? 0 : af > 1 ? 1 : af) * 255 + 0.5f);
                    uint32_t id[4], st = 0, nTop = 0;
                    for (int j = 0; j < 4; ++j) {
                        id[j] = r.lid[j] >= 0 ? (uint32_t)r.lid[j] : 0xFFFFu;
                        if (r.lid[j] >= 0) { st |= (uint32_t)(r.st[j] & 3) << (2 * j); ++nTop; }
                    }
                    uint32_t* o = &out[q * 8];
                    o[0] = v[q].first;
                    o[1] = id[0] | (id[1] << 16);
                    o[2] = id[2] | (id[3] << 16);
                    o[3] = st | (oct(N) << 8) | (a8 << 24);
                    o[4] = (uint32_t)Half(r.e[0]) | ((uint32_t)Half(r.e[1]) << 16);
                    o[5] = (uint32_t)Half(r.e[2]) | ((dl > 1e-12f ? oct(r.d) : oct(N)) << 16);
                    o[6] = k8 | ((uint32_t)(r.src & 255) << 8) | (nTop << 16);
                    o[7] = 0;
                    if (Lum(r.ea) > 1e-4f) ++litW;
                }
                if (!out.empty()) fwrite(out.data(), 4, out.size(), f);
                written += (long long)v.size();
            }
            bytes = _ftelli64(f);
            _fseeki64(f, idxAt, SEEK_SET);
            fwrite(idx.data(), sizeof(TI), idx.size(), f);
            ok = !ferror(f);
            fclose(f);
            // (replaced whole: the game may be reading the old one; it opens it with FILE_SHARE_DELETE)
            if (ok && !MoveFileExA(tmp, fin, MOVEFILE_REPLACE_EXISTING)) { Log("could not replace %s (error %lu): the new one is %s", fin, GetLastError(), tmp); ok = false; }
        }
        Log("%s (version 3): %d baked lamps, %lld cells (%lld lit) of %lld, %.1f MB (32 bytes a cell)", g_areaOn ? "area_light.nlb" : "light.nlb", (int)bakedL.size(), written, litW, cells, bytes / 1048576.0);
        for (int sc = 2; sc <= 4; sc *= 2) {   // (how big coarser cells would be)
            long long n2 = 0;
            for (Tile* T : tl) {
                std::vector<uint32_t> k;
                for (auto& c : T->c) if (Lum(c.second.ea) > 1e-4f) { uint32_t x = c.first & 63, z = (c.first >> 6) & 63, y = (c.first >> 12) & 0x1FFFF; k.push_back((x / sc) | ((z / sc) << 6) | ((y / sc) << 12)); }
                std::sort(k.begin(), k.end()); n2 += std::unique(k.begin(), k.end()) - k.begin();
            }
            Log("  at %.2f m cells: %lld cells, %.1f MB", g_cell * sc, n2, n2 * 12 / 1048576.0);
        }
    }

    // ---- pictures: from above (each column: the brightest lit cell; the scan's cells with no light grey-blue), the lamps on the cover map
    auto column = [&](float ox, float oz, float s, int W, int Hh, std::vector<unsigned char>& img) {
        std::vector<float> top((size_t)W * Hh * 3, 0.0f), topL((size_t)W * Hh, -1.0f);
        std::vector<unsigned char> kind((size_t)W * Hh, 0);
        for (Tile* T : tl)
            for (auto& c : T->c) {
                int lx = c.first & 63, lz = (c.first >> 6) & 63;
                float wx = (T->tx * kTile + lx + 0.5f) * g_cell, wz = (T->tz * kTile + lz + 0.5f) * g_cell;
                int x = (int)floorf((wx - ox) / s), y = Hh - 1 - (int)floorf((wz - oz) / s);
                if (x < 0 || y < 0 || x >= W || y >= Hh) continue;
                size_t q = (size_t)y * W + x;
                kind[q] |= (unsigned char)c.second.src;
                float l = Lum(c.second.ea);
                if (l > topL[q]) { topL[q] = l; memcpy(&top[q * 3], c.second.ea, 12); }
            }
        img.assign((size_t)W * Hh * 3, 0);
        for (size_t q = 0; q < (size_t)W * Hh; ++q) {
            unsigned char* o = &img[q * 3];
            if (topL[q] > 1e-4f) Tone(&top[q * 3], 4.0f, o);
            else if (kind[q] & 2) { o[0] = 34; o[1] = 40; o[2] = 58; }   // (a scanned surface, no lamp light)
            else if (kind[q]) { o[0] = 30; o[1] = 30; o[2] = 30; }
            else { o[0] = 12; o[1] = 12; o[2] = 14; }
        }
    };
    {
        float ox = mn[0] - 50, oz = mn[2] - 50;
        int W = (int)((mx[0] - mn[0] + 100) / px) + 1, Hh = (int)((mx[2] - mn[2] + 100) / px) + 1;
        if ((long long)W * Hh > 40000000LL) { float s = sqrtf((float)W * Hh / 40000000.0f); px *= s; W = (int)(W / s) + 1; Hh = (int)(Hh / s) + 1; }
        std::vector<unsigned char> img;
        column(ox, oz, px, W, Hh, img);
        if (!coverOnly && !g_areaOn) { sprintf(p, "%stop.png", g_out); WritePng(p, img.data(), W, Hh); Log("top.png: %d x %d, %.2f m a pixel, north (+z) up (blue-grey: scanned, no lamp light)", W, Hh, px); }
        for (auto& v : img) v = (unsigned char)(v / 3);
        for (const BLamp& L : g_l) {
            int x = (int)((L.p[0] - ox) / px), y = Hh - 1 - (int)((L.p[2] - oz) / px);
            unsigned char c[3] = { 60, 110, 255 };
            if (L.on > 0) { if (L.faces == 63) { c[0] = 40; c[1] = 230; c[2] = 60; } else if (L.faces) { c[0] = 250; c[1] = 210; c[2] = 30; } else { c[0] = 255; c[1] = 40; c[2] = 40; } }
            for (int yy = y - 1; yy <= y + 1; ++yy) for (int xx = x - 1; xx <= x + 1; ++xx)
                if (xx >= 0 && yy >= 0 && xx < W && yy < Hh) memcpy(&img[((size_t)yy * W + xx) * 3], c, 3);
        }
        sprintf(p, "%scover.png", g_out); WritePng(p, img.data(), W, Hh);
        Log("cover.png: lamps green = all 6 shadow faces, yellow = some, red = none (see missing.txt), blue = group off");
    }
    if (at && !coverOnly) {
        int W = (int)(2 * atR / g_cell);
        W = W < 16 ? 16 : W > 4096 ? 4096 : W;
        float s = 2 * atR / W;
        std::vector<unsigned char> img;
        column(atX - atR, atZ - atR, s, W, W, img);
        // the receivers' source under it (at_src.png): blue the scan only, orange the lamps' faces only, white both
        std::vector<unsigned char> src((size_t)W * W * 3, 0);
        {
            std::vector<unsigned char> kind((size_t)W * W, 0);
            float ox = atX - atR, oz = atZ - atR;
            for (Tile* T : tl)
                for (auto& c : T->c) {
                    int lx = c.first & 63, lz = (c.first >> 6) & 63;
                    float wx = (T->tx * kTile + lx + 0.5f) * g_cell, wz = (T->tz * kTile + lz + 0.5f) * g_cell;
                    int x = (int)floorf((wx - ox) / s), y = W - 1 - (int)floorf((wz - oz) / s);
                    if (x >= 0 && y >= 0 && x < W && y < W) kind[(size_t)y * W + x] |= (unsigned char)c.second.src;
                }
            static const unsigned char kc[4][3] = { { 10, 10, 12 }, { 230, 140, 40 }, { 60, 120, 255 }, { 230, 230, 230 } };
            for (size_t q = 0; q < kind.size(); ++q) memcpy(&src[q * 3], kc[kind[q] & 3], 3);
        }
        for (const BLamp& L : g_l) {   // the lamps: magenta all 6 faces, yellow some, red none, grey group off
            int x = (int)((L.p[0] - (atX - atR)) / s), y = W - 1 - (int)((L.p[2] - (atZ - atR)) / s);
            if (x < 2 || y < 2 || x >= W - 2 || y >= W - 2) continue;
            unsigned char c[3] = { 255, 0, 255 };
            if (L.on <= 0) { c[0] = 120; c[1] = 120; c[2] = 120; }
            else if (L.faces != 63) { c[0] = 255; c[1] = L.faces ? 200 : 40; c[2] = 40; }
            for (int k = -2; k <= 2; ++k) {
                memcpy(&img[((size_t)y * W + x + k) * 3], c, 3); memcpy(&img[((size_t)(y + k) * W + x) * 3], c, 3);
                memcpy(&src[((size_t)y * W + x + k) * 3], c, 3); memcpy(&src[((size_t)(y + k) * W + x) * 3], c, 3);
            }
        }
        sprintf(p, "%sat.png", g_out); WritePng(p, img.data(), W, W);
        sprintf(p, "%sat_src.png", g_out); WritePng(p, src.data(), W, W);
        Log("at.png: %.0f %.0f, +- %.0f m, %d x %d, %.2f m a pixel, north (+z) up (lamps: magenta all faces, yellow some, red none, grey group off)", atX, atZ, atR, W, W, s);
        Log("at_src.png: where the receivers came from: blue the scan (BakeScan) only, orange the lamps' shadow faces only, white both");
    }
    Log("done in %.1f s", (GetTickCount() - t0) / 1000.0);
    if (g_log) fclose(g_log);
    return 0;
}
