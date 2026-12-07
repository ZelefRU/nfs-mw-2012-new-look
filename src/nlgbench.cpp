// 2.2.0-dev.268 experiment: the bake lookup (NewLook.hlsl BakeGather) timed on the GPU outside the game, with the real
// table (area_light.nlb, built as bake.inc does round a point) and a top-down view of its ground as the pixels.
// NewLookGBench.exe <scripts dir> [x z] [width height]
#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <algorithm>
#include <random>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

static const int kBits = 19, kSize = 1 << kBits;
struct Cell { int wx, wy, wz, side; unsigned e[8]; };

static const char* kSrc = R"HLSL(
cbuffer B : register(b0) { float4 BakeO; float4 BakeC; float4 BakeM; float4 Misc; };
Texture2D<float4> tPos : register(t0);
Texture2D<float4> tNrm : register(t1);
Buffer<uint4> tBake : register(t2);   // (old: 2 a cell, key in [0].x)
Buffer<uint4> tKeys : register(t3);   // (new: 4 keys a load)
Buffer<uint4> tData : register(t4);   // (new: 2 a cell, as old)
float Lum(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
float3 BakeOct(uint u)
{
    float2 o = (float2(u & 255, (u >> 8) & 255) - 128) / 127.0;
    float3 v = float3(o.x, 1 - abs(o.x) - abs(o.y), o.y);
    if (v.y < 0) v.xz = float2((1 - abs(o.y)) * (o.x >= 0 ? 1 : -1), (1 - abs(o.x)) * (o.y >= 0 ? 1 : -1));
    return normalize(v);
}
float3 BakeHalf3(uint a, uint b)
{
    uint3 h = uint3(a & 65535, a >> 16, b & 65535);
    float3 v = asfloat(((h & 0x7fff) << 13) + 0x38000000);
    return (h & 0x7c00) != 0 ? v : 0;
}
uint BakeSideOf(float3 n, float3 a)
{
    if (a.y >= a.x && a.y >= a.z) return n.y >= 0 ? 1 : 2;
    if (a.x >= a.z) return n.x >= 0 ? 3 : 4;
    return n.z >= 0 ? 5 : 6;
}
static float3 gBkE = 0, gBkD = float3(0, 1, 0);
static float gBkK = 0, gBkAf = 0;
static float4 gBkI0 = -1, gBkI1 = -1, gBkW0 = 0, gBkW1 = 0;
// ---- now (dev.268)
int BakeFind(int3 c, uint side)
{
    uint key = (uint)c.x | ((uint)c.z << 10) | ((uint)c.y << 20) | (side << 29);
    uint h = (key * 2654435761u) >> (uint)BakeM.z, mask = (uint)BakeM.y;
    [loop] for (uint s = 0; s < 32; ++s) {
        uint ix = (h + s) & mask;
        uint k = tBake.Load((int)(ix * 2)).x;
        if (k == key) return (int)ix;
        if (k == 0) break;
    }
    return -1;
}
bool BakeGather(float3 world, float3 n)
{
    gBkI0 = -1; gBkI1 = -1; gBkW0 = 0; gBkW1 = 0; gBkE = 0; gBkK = 0; gBkAf = 0; gBkD = n;
    float3 rc = world - BakeC.xyz;
    if (dot(rc.xz, rc.xz) > BakeC.w * BakeC.w) return false;
    float3 p = (world - BakeO.xyz) / BakeO.w - 0.5;
    float3 bf = floor(p);
    float3 f = p - bf;
    int3 b = (int3)bf;
    if (any(b < 0) || b.x > 1022 || b.z > 1022 || b.y > 510) return false;
    float3 an = abs(n);
    uint s1 = BakeSideOf(n, an);
    float3 m1 = s1 <= 2 ? float3(0, 1, 0) : s1 <= 4 ? float3(1, 0, 0) : float3(0, 0, 1);
    uint s2 = BakeSideOf(n, an - m1 * 4);
    float ws = 0, kw = 0, al = 0, aon = 0;
    float3 E = 0, Dv = 0;
    int cnt = 0;
    [loop] for (int c = 0; c < 8; ++c) {
        int3 o = int3(c & 1, (c >> 1) & 1, c >> 2);
        float3 wv = lerp(1 - f, f, (float3)o);
        float wt = wv.x * wv.y * wv.z;
        if (wt <= 0) continue;
        int ix = BakeFind(b + o, s1);
        if (ix < 0) ix = BakeFind(b + o, s2);
        if (ix < 0) continue;
        uint4 e0 = tBake.Load(ix * 2), e1 = tBake.Load(ix * 2 + 1);
        float3 N = BakeOct(e0.w >> 8);
        float w = wt * saturate(dot(n, N) * 1.5 - 0.5);
        if (w <= 0) continue;
        ws += w;
        uint nl = min((e1.z >> 16) & 7, 4);
        [loop] for (uint j = 0; j < nl; ++j) {
            uint id2 = j < 2 ? e0.y : e0.z;
            float id = (float)(((j & 1) != 0 ? id2 >> 16 : id2) & 65535);
            bool ed = ((e0.w >> (2 * j)) & 3) == 2;
            float4 q0 = gBkI0 == id, q1 = gBkI1 == id;
            if (!any(q0) && !any(q1)) {
                if (cnt >= 8) continue;
                q0 = float4(cnt == 0, cnt == 1, cnt == 2, cnt == 3); q1 = float4(cnt == 4, cnt == 5, cnt == 6, cnt == 7);
                gBkI0 = q0 > 0 ? id : gBkI0; gBkI1 = q1 > 0 ? id : gBkI1;
                ++cnt;
            }
            float4 a0 = abs(gBkW0) + q0 * w, a1 = abs(gBkW1) + q1 * w;
            gBkW0 = (gBkW0 < 0 || (q0 > 0 && ed)) ? -a0 : a0;
            gBkW1 = (gBkW1 < 0 || (q1 > 0 && ed)) ? -a1 : a1;
        }
        float3 Ec = BakeHalf3(e1.x, e1.y);
        float3 D = BakeOct(e1.y >> 16);
        float k = (e1.z & 255) / 255.0;
        float rN = k * saturate(dot(N, D)) + (1 - k);
        float rn = k * saturate(dot(n, D)) + (1 - k) * saturate(dot(n, N));
        Ec *= min(rn / max(rN, 0.05), 2);
        float le = Lum(Ec);
        E += Ec * w;
        Dv += D * (k * le + 1e-5) * w;
        kw += k * w;
        al += le * w;
        aon += le * w * (e0.w >> 24) / 255.0;
    }
    if (ws < 0.1) { gBkI0 = -1; gBkI1 = -1; gBkW0 = 0; gBkW1 = 0; return false; }
    gBkW0 /= ws; gBkW1 /= ws;
    gBkE = E / ws; gBkK = kw / ws; gBkAf = al > 1e-9 ? aon / al : 0;
    float dl = length(Dv);
    gBkD = dl > 1e-12 ? Dv / dl : n;
    return true;
}
// ---- new: the 4 cells in the surface's plane (its own layer, else the next along the normal), keys 4 to a load, the
// lamps packed (id * 1024 + share * 1000, negative: an edge) in 2 vectors
static float4 gU0 = 0, gU1 = 0;
int FindB(uint key)
{
    uint h = (key * 2654435761u) >> (uint)BakeM.z;
    uint bm = ((uint)BakeM.y) >> 2;
    uint b = h >> 2;
    [loop] for (uint s = 0; s < 8; ++s) {
        uint bi = (b + s) & bm;
        uint4 k = tKeys.Load((int)bi);
        bool4 m = k == key;
        if (any(m)) return (int)(bi * 4 + (m.x ? 0 : m.y ? 1 : m.z ? 2 : 3));
        if (any(k == 0)) return -1;
    }
    return -1;
}
int3 PlaneCell(uint s, int L, int2 t) { return s <= 2 ? int3(t.x, L, t.y) : s <= 4 ? int3(L, t.x, t.y) : int3(t.x, t.y, L); }
bool BakeGather2(float3 world, float3 n)
{
    gU0 = 0; gU1 = 0; gBkE = 0; gBkK = 0; gBkAf = 0; gBkD = n;
    float3 rc = world - BakeC.xyz;
    if (dot(rc.xz, rc.xz) > BakeC.w * BakeC.w) return false;
    float3 p = (world - BakeO.xyz) / BakeO.w;
    if (any(p < 1) || p.x > 1022 || p.z > 1022 || p.y > 510) return false;
    float3 an = abs(n);
    uint s1 = BakeSideOf(n, an);
    float3 m1 = s1 <= 2 ? float3(0, 1, 0) : s1 <= 4 ? float3(1, 0, 0) : float3(0, 0, 1);
    uint s2 = BakeSideOf(n, an - m1 * 4);
    float ws = 0, kw = 0, al = 0, aon = 0;
    float3 E = 0, Dv = 0;
    int cnt = 0;
    [loop] for (int ps2 = 0; ps2 < 2; ++ps2) {
        uint sd = ps2 == 0 ? s1 : s2;
        float pa = sd <= 2 ? p.y : sd <= 4 ? p.x : p.z;
        float2 pt = (sd <= 2 ? p.xz : sd <= 4 ? p.yz : p.xy) - 0.5;
        int L = (int)floor(pa), L2 = L + (frac(pa) >= 0.5 ? 1 : -1);
        float2 bf = floor(pt), f = pt - bf;
        int2 b = (int2)bf;
        [loop] for (int c = 0; c < 4; ++c) {
            int2 o = int2(c & 1, c >> 1);
            float2 wv = lerp(1 - f, f, (float2)o);
            float wt = wv.x * wv.y;
            if (wt <= 0) continue;
            int3 q = PlaneCell(sd, L, b + o);
            uint key = (uint)q.x | ((uint)q.z << 10) | ((uint)q.y << 20) | (sd << 29);
            int ix = FindB(key);
            if (ix < 0) { q = PlaneCell(sd, L2, b + o); ix = FindB((uint)q.x | ((uint)q.z << 10) | ((uint)q.y << 20) | (sd << 29)); }
            if (ix < 0) continue;
            uint4 e0 = tData.Load(ix * 2), e1 = tData.Load(ix * 2 + 1);
            float3 N = BakeOct(e0.w >> 8);
            float w = wt * saturate(dot(n, N) * 1.5 - 0.5);
            if (w <= 0) continue;
            ws += w;
            float wq = round(w * 1000);
            uint nl = min((e1.z >> 16) & 7, 4);
            [loop] for (uint j = 0; j < nl; ++j) {
                uint id2 = j < 2 ? e0.y : e0.z;
                float id = (float)(((j & 1) != 0 ? id2 >> 16 : id2) & 65535);
                bool ed = ((e0.w >> (2 * j)) & 3) == 2;
                float4 q0 = floor(abs(gU0) / 1024) == id && gU0 != 0, q1 = floor(abs(gU1) / 1024) == id && gU1 != 0;
                if (!any(q0) && !any(q1)) {
                    if (cnt >= 8) continue;
                    q0 = float4(cnt == 0, cnt == 1, cnt == 2, cnt == 3); q1 = float4(cnt == 4, cnt == 5, cnt == 6, cnt == 7);
                    gU0 = q0 > 0 ? id * 1024 : gU0; gU1 = q1 > 0 ? id * 1024 : gU1;
                    ++cnt;
                }
                float4 a0 = abs(gU0) + q0 * wq, a1 = abs(gU1) + q1 * wq;
                gU0 = (gU0 < 0 || (q0 > 0 && ed)) ? -a0 : a0;
                gU1 = (gU1 < 0 || (q1 > 0 && ed)) ? -a1 : a1;
            }
            float3 Ec = BakeHalf3(e1.x, e1.y);
            float3 D = BakeOct(e1.y >> 16);
            float k = (e1.z & 255) / 255.0;
            float rN = k * saturate(dot(N, D)) + (1 - k);
            float rn = k * saturate(dot(n, D)) + (1 - k) * saturate(dot(n, N));
            Ec *= min(rn / max(rN, 0.05), 2);
            float le = Lum(Ec);
            E += Ec * w;
            Dv += D * (k * le + 1e-5) * w;
            kw += k * w;
            al += le * w;
            aon += le * w * (e0.w >> 24) / 255.0;
        }
        if (ws >= 0.1) break;   // (the next side only when its own has nothing)
    }
    if (ws < 0.1) { gU0 = 0; gU1 = 0; return false; }
    gBkE = E / ws; gBkK = kw / ws; gBkAf = al > 1e-9 ? aon / al : 0;
    float dl = length(Dv);
    gBkD = dl > 1e-12 ? Dv / dl : n;
    return true;
}
struct VO { float4 pos : SV_Position; };
VO VS(uint id : SV_VertexID) { VO o; float2 t = float2((id << 1) & 2, id & 2); o.pos = float4(t * float2(2, -2) + float2(-1, 1), 0, 1); return o; }
float4 PS_Base(VO i) : SV_Target { int3 p = int3(i.pos.xy, 0); float4 a = tPos.Load(p), b = tNrm.Load(p); return float4(a.xyz * 1e-6 + b.xyz, 1); }
float4 PS_Old(VO i) : SV_Target
{
    int3 p = int3(i.pos.xy, 0);
    float4 a = tPos.Load(p), b = tNrm.Load(p);
    if (a.w < 0.5) return 0;
    bool ok = BakeGather(a.xyz, normalize(b.xyz));
    return float4(gBkE + gBkD * gBkK, (ok ? 1 : 0) + dot(gBkW0, 1) + dot(gBkW1, 1) + dot(gBkI0, 1e-6) + dot(gBkI1, 1e-6));
}
float4 PS_New(VO i) : SV_Target
{
    int3 p = int3(i.pos.xy, 0);
    float4 a = tPos.Load(p), b = tNrm.Load(p);
    if (a.w < 0.5) return 0;
    bool ok = BakeGather2(a.xyz, normalize(b.xyz));
    return float4(gBkE + gBkD * gBkK, (ok ? 1 : 0) + dot(gU0, 1e-6) + dot(gU1, 1e-6));
}
// the pre-pass as it would run: the gather, its results to 3 targets (the rest's light RGBA16F, the listed lamps 2 x uint4)
struct MO { float4 r : SV_Target0; uint4 u0 : SV_Target1; uint4 u1 : SV_Target2; };
MO PS_NewMRT(VO i)
{
    MO o; o.r = 0; o.u0 = 0; o.u1 = 0;
    int3 p = int3(i.pos.xy, 0);
    float4 a = tPos.Load(p), b = tNrm.Load(p);
    if (a.w < 0.5) return o;
    bool ok = BakeGather2(a.xyz, normalize(b.xyz));
    o.r = float4(gBkE + gBkD * gBkK, ok ? 1 : 2);
    o.u0 = asuint(gU0); o.u1 = asuint(gU1);
    return o;
}
)HLSL";

static ID3D11Device* g_dev;
static ID3D11DeviceContext* g_ctx;
static ID3DBlob* Compile(const char* entry, const char* target)
{
    ID3DBlob *b = 0, *e = 0;
    HRESULT hr = D3DCompile(kSrc, strlen(kSrc), "bench", 0, 0, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e);
    if (FAILED(hr)) { printf("%s: %s\n", entry, e ? (const char*)e->GetBufferPointer() : "?"); exit(1); }
    ID3DBlob* d = 0;
    if (SUCCEEDED(D3DDisassemble(b->GetBufferPointer(), b->GetBufferSize(), 0, 0, &d))) {
        const char* t = (const char*)d->GetBufferPointer();
        const char* tp = strstr(t, "dcl_temps ");
        const char* ic = strstr(t, "// Approximately ");
        printf("  %-8s temps %s, %s", entry, tp ? std::string(tp + 10, strcspn(tp + 10, "\r\n")).c_str() : "?", ic ? std::string(ic + 3, strcspn(ic + 3, "\r\n")).c_str() : "");
        printf("\n");
        d->Release();
    }
    return b;
}
#include <string>

int main(int argc, char** argv)
{
    std::string dir = argc > 1 ? argv[1] : ".";
    float CX = argc > 3 ? (float)atof(argv[2]) : 1265, CZ = argc > 3 ? (float)atof(argv[3]) : 1103;
    int W = argc > 5 ? atoi(argv[4]) : 960, H = argc > 5 ? atoi(argv[5]) : 540;
    std::string fn = dir + "\\NewLook_bake\\area_light.nlb";
    FILE* f = fopen(fn.c_str(), "rb");
    if (!f) { printf("no %s\n", fn.c_str()); return 1; }
    struct { char m[4]; int ver; float cell; int tile, tiles, lamps, r0, r1; } Hd;
    fread(&Hd, sizeof(Hd), 1, f);
    if (memcmp(Hd.m, "NLBK", 4) || Hd.ver != 3) { printf("not a version 3 bake\n"); return 1; }
    float cell = Hd.cell;
    struct TI { int tx, tz, n, pad; long long off; };
    std::vector<TI> idx(Hd.tiles);
    _fseeki64(f, 32 + 64LL * Hd.lamps, SEEK_SET);
    fread(idx.data(), sizeof(TI), Hd.tiles, f);
    float tw = cell * 64;
    auto tdist = [&](int tx, int tz) {
        float x0 = tx * tw, z0 = tz * tw;
        float dx = CX < x0 ? x0 - CX : CX > x0 + tw ? CX - x0 - tw : 0, dz = CZ < z0 ? z0 - CZ : CZ > z0 + tw ? CZ - z0 - tw : 0;
        return sqrtf(dx * dx + dz * dz);
    };
    std::vector<std::pair<float, int>> want;
    for (int t = 0; t < Hd.tiles; ++t) if (tdist(idx[t].tx, idx[t].tz) <= 96) want.push_back({ tdist(idx[t].tx, idx[t].tz), t });
    std::sort(want.begin(), want.end());
    // the camera's height: the ground there
    std::vector<Cell> cells;
    std::vector<unsigned> raw;
    int oX = (int)floorf(CX / cell) - 512, oZ = (int)floorf(CZ / cell) - 512, oY = 0;
    std::vector<std::vector<unsigned>> tilesRaw;
    for (auto& w : want) {
        const TI& t = idx[w.second];
        std::vector<unsigned> c((size_t)t.n * 8);
        _fseeki64(f, t.off, SEEK_SET);
        fread(c.data(), 4, c.size(), f);
        tilesRaw.push_back(c);
    }
    fclose(f);
    {   // the median height of the +y cells within 20 m
        std::vector<int> ys;
        for (size_t k = 0; k < want.size(); ++k) {
            const TI& t = idx[want[k].second];
            for (int j = 0; j < t.n; ++j) {
                const unsigned* e = &tilesRaw[k][(size_t)j * 8];
                if ((e[0] >> 29) != 1) continue;
                int gx = t.tx * 64 + (int)(e[0] & 63), gz = t.tz * 64 + (int)((e[0] >> 6) & 63);
                if (fabsf(gx * cell - CX) < 20 && fabsf(gz * cell - CZ) < 20) ys.push_back((int)((e[0] >> 12) & 0x1FFFF) - (1 << 16));
            }
        }
        std::sort(ys.begin(), ys.end());
        int my = ys.empty() ? 0 : ys[ys.size() / 2];
        oY = my + 4 - 256;
    }
    // the tables (as bake.inc: whole tiles, the nearest first, <= 60 %)
    std::vector<unsigned> tabOld((size_t)kSize * 8, 0), keys(kSize, 0), data((size_t)kSize * 8, 0);
    int cap = (int)(kSize * 0.6f), cnt = 0, dropO = 0, dropN = 0;
    std::vector<int> topY(1024 * 1024, -100000); std::vector<int> topIx(1024 * 1024, -1);
    for (size_t k = 0; k < want.size(); ++k) {
        const TI& t = idx[want[k].second];
        if (cnt + t.n > cap) break;
        cnt += t.n;
        for (int j = 0; j < t.n; ++j) {
            const unsigned* e = &tilesRaw[k][(size_t)j * 8];
            int lx = e[0] & 63, lz = (e[0] >> 6) & 63, iy = (int)((e[0] >> 12) & 0x1FFFF) - (1 << 16);
            unsigned side = e[0] >> 29;
            int wx = t.tx * 64 + lx - oX, wz = t.tz * 64 + lz - oZ, wy = iy - oY;
            if (wx < 0 || wz < 0 || wy < 0 || wx > 1023 || wz > 1023 || wy > 511) continue;
            unsigned key = (unsigned)wx | ((unsigned)wz << 10) | ((unsigned)wy << 20) | (side << 29);
            unsigned h = (key * 2654435761u) >> (32 - kBits);
            int s = 0;
            for (; s < 32; ++s) { unsigned* o = &tabOld[(size_t)((h + s) & (kSize - 1)) * 8]; if (!o[0]) { o[0] = key; for (int q = 1; q < 8; ++q) o[q] = e[q]; break; } }
            if (s == 32) ++dropO;
            bool put = false;
            for (int sb = 0; sb < 8 && !put; ++sb) {
                unsigned b = ((h >> 2) + sb) & (kSize / 4 - 1);
                for (int q = 0; q < 4; ++q) if (!keys[b * 4 + q]) { keys[b * 4 + q] = key; unsigned* o = &data[(size_t)(b * 4 + q) * 8]; o[0] = key; for (int r = 1; r < 8; ++r) o[r] = e[r]; put = true; break; }
            }
            if (!put) ++dropN;
            if (side == 1 && wy > topY[wz * 1024 + wx]) { topY[wz * 1024 + wx] = wy; topIx[wz * 1024 + wx] = (int)((e[3] >> 8) & 0xFFFF); }
        }
    }
    printf("table: %d cells (%.0f %% full), dropped: now %d, new %d\n", cnt, 100.0 * cnt / kSize, dropO, dropN);
    // the pixels: the ground seen from above, 10 cm a pixel round the point (a street's pixels: neighbours on one surface)
    std::vector<float> pos((size_t)W * H * 4, 0), nrm((size_t)W * H * 4, 0);
    std::mt19937 rng(1);
    std::normal_distribution<float> nd(0, 0.12f);
    float ppm = 10;   // pixels a metre
    int hit = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            float wxm = CX + (x - W * 0.5f) / ppm, wzm = CZ + (y - H * 0.5f) / ppm;
            int cx = (int)floorf(wxm / cell) - oX, cz = (int)floorf(wzm / cell) - oZ;
            float* P = &pos[((size_t)y * W + x) * 4]; float* Nn = &nrm[((size_t)y * W + x) * 4];
            if (cx < 0 || cz < 0 || cx > 1023 || cz > 1023 || topY[cz * 1024 + cx] < -1000) { P[3] = 0; Nn[1] = 1; continue; }
            int wy = topY[cz * 1024 + cx];
            unsigned u = (unsigned)topIx[cz * 1024 + cx];
            float ox = ((u & 255) - 128) / 127.0f, oz = (((u >> 8) & 255) - 128) / 127.0f, oy = 1 - fabsf(ox) - fabsf(oz);
            float nx = ox + nd(rng), ny = oy + nd(rng), nz = oz + nd(rng), nl = sqrtf(nx * nx + ny * ny + nz * nz);
            P[0] = wxm; P[1] = (wy + oY + 0.5f) * cell; P[2] = wzm; P[3] = 1;
            Nn[0] = nx / nl; Nn[1] = ny / nl; Nn[2] = nz / nl;
            ++hit;
        }
    printf("pixels: %d x %d, %.0f %% on the ground\n", W, H, 100.0 * hit / (W * H));

    D3D_FEATURE_LEVEL fl;
    if (FAILED(D3D11CreateDevice(0, D3D_DRIVER_TYPE_HARDWARE, 0, 0, 0, 0, D3D11_SDK_VERSION, &g_dev, &fl, &g_ctx))) { printf("no device\n"); return 1; }
    auto tex = [&](const std::vector<float>& v, ID3D11ShaderResourceView** srv) {
        D3D11_TEXTURE2D_DESC td = {}; td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA sd = { v.data(), (UINT)W * 16, 0 };
        ID3D11Texture2D* t; g_dev->CreateTexture2D(&td, &sd, &t); g_dev->CreateShaderResourceView(t, 0, srv);
    };
    auto buf = [&](const std::vector<unsigned>& v, ID3D11ShaderResourceView** srv) {
        D3D11_BUFFER_DESC bd = {}; bd.ByteWidth = (UINT)(v.size() * 4); bd.Usage = D3D11_USAGE_IMMUTABLE; bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA sd = { v.data(), 0, 0 };
        ID3D11Buffer* b; g_dev->CreateBuffer(&bd, &sd, &b);
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {}; sv.Format = DXGI_FORMAT_R32G32B32A32_UINT; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; sv.Buffer.NumElements = (UINT)(v.size() / 4);
        g_dev->CreateShaderResourceView(b, &sv, srv);
    };
    ID3D11ShaderResourceView* srv[5];
    tex(pos, &srv[0]); tex(nrm, &srv[1]); buf(tabOld, &srv[2]); buf(keys, &srv[3]); buf(data, &srv[4]);
    float cb[16] = { oX * cell, oY * cell, oZ * cell, cell, CX, 0, CZ, 96, 1, (float)(kSize - 1), (float)(32 - kBits), 0, 0, 0, 0, 0 };
    D3D11_BUFFER_DESC bd = {}; bd.ByteWidth = 64; bd.Usage = D3D11_USAGE_IMMUTABLE; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA sd = { cb, 0, 0 };
    ID3D11Buffer* cbuf; g_dev->CreateBuffer(&bd, &sd, &cbuf);
    printf("shaders (ps_4_0):\n");
    ID3DBlob* vb = Compile("VS", "vs_4_0");
    ID3D11VertexShader* vs; g_dev->CreateVertexShader(vb->GetBufferPointer(), vb->GetBufferSize(), 0, &vs);
    const char* names[4] = { "PS_Base", "PS_Old", "PS_New", "PS_NewMRT" };
    ID3D11PixelShader* ps[4];
    for (int k = 0; k < 4; ++k) { ID3DBlob* b = Compile(names[k], "ps_4_0"); g_dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), 0, &ps[k]); }
    D3D11_TEXTURE2D_DESC rd = {}; rd.Width = W; rd.Height = H; rd.MipLevels = 1; rd.ArraySize = 1; rd.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    rd.SampleDesc.Count = 1; rd.Usage = D3D11_USAGE_DEFAULT; rd.BindFlags = D3D11_BIND_RENDER_TARGET;
    ID3D11Texture2D* rt; g_dev->CreateTexture2D(&rd, 0, &rt);
    ID3D11RenderTargetView* rtv; g_dev->CreateRenderTargetView(rt, 0, &rtv);
    ID3D11RenderTargetView* rtvs[3] = { rtv, 0, 0 };
    for (int q = 1; q < 3; ++q) {   // (the pre-pass's listed lamps: 2 x RGBA32 uint; bound for all: the others write the first only)
        D3D11_TEXTURE2D_DESC ud = rd; ud.Format = DXGI_FORMAT_R32G32B32A32_UINT;
        ID3D11Texture2D* ut; g_dev->CreateTexture2D(&ud, 0, &ut); g_dev->CreateRenderTargetView(ut, 0, &rtvs[q]);
    }
    g_ctx->OMSetRenderTargets(3, rtvs, 0);
    D3D11_VIEWPORT vp = { 0, 0, (float)W, (float)H, 0, 1 }; g_ctx->RSSetViewports(1, &vp);
    g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_ctx->VSSetShader(vs, 0, 0);
    g_ctx->PSSetShaderResources(0, 5, srv);
    g_ctx->PSSetConstantBuffers(0, 1, &cbuf);
    D3D11_QUERY_DESC qd = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 }, qt = { D3D11_QUERY_TIMESTAMP, 0 };
    double best[4] = { 1e9, 1e9, 1e9, 1e9 }, med[4];
    std::vector<double> all[4];
    for (int round = 0; round < 40; ++round)
        for (int k = 0; k < 4; ++k) {
            ID3D11Query *dj, *a, *b;
            g_dev->CreateQuery(&qd, &dj); g_dev->CreateQuery(&qt, &a); g_dev->CreateQuery(&qt, &b);
            g_ctx->PSSetShader(ps[k], 0, 0);
            g_ctx->Begin(dj); g_ctx->End(a);
            for (int r = 0; r < 4; ++r) g_ctx->Draw(3, 0);
            g_ctx->End(b); g_ctx->End(dj);
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dd; UINT64 ta, tb;
            while (g_ctx->GetData(dj, &dd, sizeof(dd), 0) != S_OK) Sleep(0);
            g_ctx->GetData(a, &ta, 8, 0); g_ctx->GetData(b, &tb, 8, 0);
            if (!dd.Disjoint && round >= 3) { double ms = (tb - ta) * 1000.0 / dd.Frequency / 4; all[k].push_back(ms); best[k] = std::min(best[k], ms); }
            dj->Release(); a->Release(); b->Release();
        }
    for (int k = 0; k < 4; ++k) { std::sort(all[k].begin(), all[k].end()); med[k] = all[k][all[k].size() / 2]; }
    printf("GPU ms a pass (%d x %d), best / median of %zu:\n", W, H, all[0].size());
    for (int k = 0; k < 4; ++k) printf("  %-9s %.3f / %.3f\n", names[k], best[k], med[k]);
    printf("lookup cost: now %.3f ms, new %.3f ms (best, over the plain read); the pre-pass (new + 3 targets) %.3f ms\n", best[1] - best[0], best[2] - best[0], best[3]);
    return 0;
}
