// 2.2.0-dev.446 test rig: our clouds (sky.inc's clouds + resolve, then the sky draw's upsampling) outside the game, on
// a fixed sunset view with the player's settings, frame after frame; per pixel the mean and the spread of the shown
// picture (tone-mapped), for the cloud grain (tools/cloudrig.py makes the shader text and reads the results).
// NewLookCloudRig.exe <hlsl> <out prefix> <frames> <warm> <ini-like key=value file>
#define _CRT_SECURE_NO_WARNINGS
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <string>
#include <map>
#include <vector>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

// ---- the noises: as sky.inc's SkyNoises
static unsigned SkyH(int x, int y, int z) { unsigned h = (unsigned)(x * 73856093 ^ y * 19349663 ^ z * 83492791); h ^= h >> 13; h *= 0x5bd1e995; h ^= h >> 15; return h; }
static float SkyR(int x, int y, int z, int s) { return (SkyH(x + s * 101, y + s * 37, z + s * 59) & 0xffff) / 65535.0f; }
static int Wrap(int a, int n) { return ((a % n) + n) % n; }
static float SkyPerlin(float x, float y, float z, int n)
{
    int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
    float fx = x - ix, fy = y - iy, fz = z - iz;
    auto g = [&](int a, int b, int c, float dx, float dy, float dz) {
        unsigned h = SkyH(Wrap(a, n), Wrap(b, n), Wrap(c, n)) % 12;
        static const float G[12][3] = { {1,1,0},{-1,1,0},{1,-1,0},{-1,-1,0},{1,0,1},{-1,0,1},{1,0,-1},{-1,0,-1},{0,1,1},{0,-1,1},{0,1,-1},{0,-1,-1} };
        return G[h][0] * dx + G[h][1] * dy + G[h][2] * dz;
    };
    auto f = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    float u = f(fx), v = f(fy), w = f(fz);
    float x00 = g(ix, iy, iz, fx, fy, fz) + u * (g(ix + 1, iy, iz, fx - 1, fy, fz) - g(ix, iy, iz, fx, fy, fz));
    float x10 = g(ix, iy + 1, iz, fx, fy - 1, fz) + u * (g(ix + 1, iy + 1, iz, fx - 1, fy - 1, fz) - g(ix, iy + 1, iz, fx, fy - 1, fz));
    float x01 = g(ix, iy, iz + 1, fx, fy, fz - 1) + u * (g(ix + 1, iy, iz + 1, fx - 1, fy, fz - 1) - g(ix, iy, iz + 1, fx, fy, fz - 1));
    float x11 = g(ix, iy + 1, iz + 1, fx, fy - 1, fz - 1) + u * (g(ix + 1, iy + 1, iz + 1, fx - 1, fy - 1, fz - 1) - g(ix, iy + 1, iz + 1, fx, fy - 1, fz - 1));
    float y0 = x00 + v * (x10 - x00), y1 = x01 + v * (x11 - x01);
    return y0 + w * (y1 - y0);
}
static float SkyWorley(float x, float y, float z, int n, int seed)
{
    int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
    float best = 9;
    for (int c = -1; c <= 1; ++c) for (int b = -1; b <= 1; ++b) for (int a = -1; a <= 1; ++a) {
        int X = ix + a, Y = iy + b, Z = iz + c;
        int wx = Wrap(X, n), wy = Wrap(Y, n), wz = Wrap(Z, n);
        float px = X + SkyR(wx, wy, wz, seed), py = Y + SkyR(wx, wy, wz, seed + 1), pz = Z + SkyR(wx, wy, wz, seed + 2);
        float d2 = (px - x) * (px - x) + (py - y) * (py - y) + (pz - z) * (pz - z);
        if (d2 < best) best = d2;
    }
    return 1 - fminf(sqrtf(best), 1.0f);
}
static float Sat(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static ID3D11Device* dev;
static ID3D11DeviceContext* ctx;
static ID3D11ShaderResourceView* Tex3D(const unsigned char* px, int n)
{
    D3D11_TEXTURE3D_DESC d = {};
    d.Width = d.Height = d.Depth = n; d.MipLevels = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.Usage = D3D11_USAGE_IMMUTABLE; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA s = { px, (UINT)n * 4, (UINT)(n * n * 4) };
    ID3D11Texture3D* t = 0; ID3D11ShaderResourceView* v = 0;
    dev->CreateTexture3D(&d, &s, &t); dev->CreateShaderResourceView(t, 0, &v);
    return v;
}
static void Noises(ID3D11ShaderResourceView** out)
{
    const int W = 512;
    std::vector<unsigned char> w(W * W * 4);
    for (int y = 0; y < W; ++y) for (int x = 0; x < W; ++x) {
        float fx = (float)x / W, fy = (float)y / W, r = 0, b = 0, a = 0.5f;
        for (int o = 0; o < 5; ++o) { int n = 4 << o; r += a * SkyPerlin(fx * n, fy * n, 0.5f, n); a *= 0.5f; }
        a = 0.5f;
        for (int o = 0; o < 6; ++o) { int n = 8 << o; b += a * SkyPerlin(fx * n, fy * n, 3.5f, n); a *= 0.5f; }
        float g = SkyPerlin(fx * 2, fy * 2, 7.5f, 2) + 0.5f * SkyPerlin(fx * 4, fy * 4, 7.5f, 4);
        float fine = SkyPerlin(fx * 32, fy * 32, 9.5f, 32) + 0.5f * SkyPerlin(fx * 64, fy * 64, 9.5f, 64);
        unsigned char* p = &w[(y * W + x) * 4];
        p[0] = (unsigned char)(Sat(r * 0.9f + 0.5f) * 255); p[1] = (unsigned char)(Sat(g * 0.7f + 0.5f) * 255);
        p[2] = (unsigned char)(Sat(b * 0.9f + 0.5f) * 255); p[3] = (unsigned char)(Sat(fine * 0.7f + 0.5f) * 255);
    }
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = td.Height = W; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sd = { w.data(), W * 4 };
    ID3D11Texture2D* t2 = 0;
    dev->CreateTexture2D(&td, &sd, &t2); dev->CreateShaderResourceView(t2, 0, &out[0]);
    const int S = 64;
    std::vector<unsigned char> s(S * S * S * 4);
    for (int z = 0; z < S; ++z) for (int y = 0; y < S; ++y) for (int x = 0; x < S; ++x) {
        float fx = (x + 0.5f) / S, fy = (y + 0.5f) / S, fz = (z + 0.5f) / S;
        float p = 0, a = 0.5f;
        for (int o = 0; o < 3; ++o) { int n = 4 << o; p += a * SkyPerlin(fx * n, fy * n, fz * n, n); a *= 0.5f; }
        p = Sat(p * 0.8f + 0.5f);
        float w1 = SkyWorley(fx * 4, fy * 4, fz * 4, 4, 11), w2 = SkyWorley(fx * 8, fy * 8, fz * 8, 8, 21), w3 = SkyWorley(fx * 16, fy * 16, fz * 16, 16, 31);
        float wf = w1 * 0.625f + w2 * 0.25f + w3 * 0.125f;
        float pw = Sat((p - (wf - 1)) / (1 - (wf - 1)));
        pw = Sat((pw - 0.55f) * 3.0f);
        unsigned char* q = &s[((z * S + y) * S + x) * 4];
        q[0] = (unsigned char)(pw * 255); q[1] = (unsigned char)(w1 * 255); q[2] = (unsigned char)(w2 * 255); q[3] = (unsigned char)(w3 * 255);
    }
    out[1] = Tex3D(s.data(), S);
    const int D = 32;
    std::vector<unsigned char> dd(D * D * D * 4);
    for (int z = 0; z < D; ++z) for (int y = 0; y < D; ++y) for (int x = 0; x < D; ++x) {
        float fx = (x + 0.5f) / D, fy = (y + 0.5f) / D, fz = (z + 0.5f) / D;
        unsigned char* q = &dd[((z * D + y) * D + x) * 4];
        q[0] = (unsigned char)(SkyWorley(fx * 2, fy * 2, fz * 2, 2, 41) * 255);
        q[1] = (unsigned char)(SkyWorley(fx * 4, fy * 4, fz * 4, 4, 51) * 255);
        q[2] = (unsigned char)(SkyWorley(fx * 8, fy * 8, fz * 8, 8, 61) * 255);
        q[3] = 255;
    }
    out[2] = Tex3D(dd.data(), D);
}

static const char* kVS = R"HLSL(
cbuffer V : register(b0) { float4 F, R, U; };
struct O { float4 pos : SV_Position; float4 t0 : TEXCOORD0; float4 t1 : TEXCOORD1; float4 t2 : TEXCOORD2; float4 t3 : TEXCOORD3; };
O main(uint id : SV_VertexID)
{
    O o;
    float2 n = float2(id == 1 ? 3 : -1, id == 2 ? -3 : 1);
    o.pos = float4(n, 0.5, 1);
    o.t0 = float4(F.xyz + n.x * R.xyz + n.y * U.xyz, 1);
    o.t1 = 0; o.t2 = 0; o.t3 = float4(0, 0, 0.5, 1);
    return o;
}
)HLSL";
// the sky draw's part for the clouds (main: SampleCR of the cloud picture over the sky)
static const char* kComp = R"HLSL(
cbuffer RigC : register(b2) { float4 RigSky; };
float4 rigcomp(PSIn i) : SV_Target
{
    if (RigSky.w > 0.5) return tMarch.Load(int3(int2(i.pos.xy * SK5.xy / SK8.zw * 0.5), 0));   // (Raw: the march itself)
    float4 cl = SampleCR(tClouds, i.pos.xy * SK5.xy);
    return float4(RigSky.rgb * saturate(cl.a) + cl.rgb, cl.a);
}
)HLSL";

static ID3D11PixelShader* PS(const std::string& src, const char* entry)
{
    ID3DBlob *code = 0, *err = 0;
    if (FAILED(D3DCompile(src.data(), src.size(), "sky", 0, 0, entry, "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
        printf("compile %s: %s\n", entry, err ? (const char*)err->GetBufferPointer() : "?"); exit(1);
    }
    ID3D11PixelShader* p = 0;
    dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &p);
    return p;
}
struct RT { ID3D11Texture2D* t; ID3D11RenderTargetView* rtv; ID3D11ShaderResourceView* srv; UINT w, h; };
static RT MakeRT(UINT w, UINT h)
{
    RT r = {}; r.w = w; r.h = h;
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = w; td.Height = h; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; td.SampleDesc.Count = 1;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    dev->CreateTexture2D(&td, 0, &r.t); dev->CreateRenderTargetView(r.t, 0, &r.rtv); dev->CreateShaderResourceView(r.t, 0, &r.srv);
    return r;
}
static ID3D11Buffer* CB(UINT size)
{
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = size; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ID3D11Buffer* b = 0; dev->CreateBuffer(&bd, 0, &b); return b;
}
static void Put(ID3D11Buffer* b, const void* p, size_t n)
{
    D3D11_MAPPED_SUBRESOURCE m; ctx->Map(b, 0, D3D11_MAP_WRITE_DISCARD, 0, &m); memcpy(m.pData, p, n); ctx->Unmap(b, 0);
}
static float Half(unsigned short h)
{
    unsigned s = (h >> 15) & 1, e = (h >> 10) & 31, m = h & 1023;
    float v = e == 0 ? ldexpf((float)m, -24) : e == 31 ? 65504.0f : ldexpf((float)(m | 1024), (int)e - 25);
    return s ? -v : v;
}
static void Norm(float* v) { float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); v[0] /= l; v[1] /= l; v[2] /= l; }

int main(int argc, char** argv)
{
    if (argc < 6) { printf("NewLookCloudRig.exe <hlsl> <out prefix> <frames> <warm> <settings>\n"); return 1; }
    std::map<std::string, float> P = {
        { "W", 1280 }, { "H", 720 }, { "Res", 0.8f }, { "Cover", 0.4f }, { "Bright", 0.25f }, { "Size", 1.05f }, { "Type", 0.55f },
        { "Cirrus", 0.2f }, { "Rain", 0 }, { "Quality", 0.5f }, { "Fast", 1 }, { "Dist", 20 }, { "Base", 800 }, { "Thick", 6000 },
        { "CamY", 30 }, { "Yaw", 200 }, { "Pitch", 6 }, { "FovY", 50 }, { "SunAz", 180 }, { "SunEl", 3 }, { "Expo", 1.4f },
        { "WindX", 0 }, { "WindZ", 0 }, { "Hist", 0 }, { "HalfMarch", 0 }, { "Raw", 0 }, { "RawA", 0 } };
    if (FILE* f = fopen(argv[5], "r")) {
        char k[64]; float v;
        while (fscanf(f, " %63[^=]=%f", k, &v) == 2) P[k] = v;
        fclose(f);
    }
    int frames = atoi(argv[3]), warm = atoi(argv[4]);
    FILE* hf = fopen(argv[1], "rb");
    if (!hf) { printf("no %s\n", argv[1]); return 1; }
    std::string src;
    { char b[65536]; size_t n; while ((n = fread(b, 1, sizeof(b), hf)) > 0) src.append(b, n); fclose(hf); }
    src += kComp;
    D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_10_0;
    if (FAILED(D3D11CreateDevice(0, D3D_DRIVER_TYPE_HARDWARE, 0, 0, &fl, 1, D3D11_SDK_VERSION, &dev, 0, &ctx))) { printf("no device\n"); return 1; }
    ID3D11PixelShader *psC = PS(src, "clouds"), *psR = PS(src, "resolve"), *psX = PS(src, "rigcomp");
    ID3D11VertexShader* vs = 0;
    {
        ID3DBlob *code = 0, *err = 0;
        if (FAILED(D3DCompile(kVS, strlen(kVS), "vs", 0, 0, "main", "vs_4_0", 0, 0, &code, &err))) { printf("vs: %s\n", (const char*)err->GetBufferPointer()); return 1; }
        dev->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &vs);
    }
    ID3D11ShaderResourceView* nz[3];
    Noises(nz);
    UINT W = (UINT)P["W"], H = (UINT)P["H"];
    UINT cw = (UINT)ceilf(W * P["Res"]), ch = (UINT)ceilf(H * P["Res"]);
    RT pic[2] = { MakeRT(cw, ch), MakeRT(cw, ch) }, march = MakeRT((cw + 1) / 2, (ch + 1) / 2), out = MakeRT(W, H);
    // the gradient (t5, t6): one colour (a sunset's)
    ID3D11ShaderResourceView* grad = 0;
    {
        float g[4][4] = { { P.count("GR") ? P["GR"] : 0.85f, P.count("GG") ? P["GG"] : 0.55f, P.count("GB") ? P["GB"] : 0.48f, 1 } };
        for (int k = 1; k < 4; ++k) memcpy(g[k], g[0], 16);
        D3D11_TEXTURE1D_DESC d = {}; d.Width = 4; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA s = { g, 64, 0 };
        ID3D11Texture1D* t = 0; dev->CreateTexture1D(&d, &s, &t); dev->CreateShaderResourceView(t, 0, &grad);
    }
    // the view
    const float rad = 3.14159265f / 180;
    float yaw = P["Yaw"] * rad, pitch = P["Pitch"] * rad;
    float Fw[3] = { cosf(pitch) * cosf(yaw), sinf(pitch), cosf(pitch) * sinf(yaw) };
    float Rw[3] = { -sinf(yaw), 0, cosf(yaw) };   // (right of the forward, y up)
    float Uw[3] = { Fw[1] * Rw[2] - Fw[2] * Rw[1], Fw[2] * Rw[0] - Fw[0] * Rw[2], Fw[0] * Rw[1] - Fw[1] * Rw[0] };
    Norm(Uw);
    if (Uw[1] < 0) { for (int k = 0; k < 3; ++k) Uw[k] = -Uw[k]; }
    float ty = tanf(P["FovY"] * 0.5f * rad), tx = ty * W / H;
    float cam[3] = { 0, P["CamY"], 0 };
    float vsk[12] = { Fw[0], Fw[1], Fw[2], 0, Rw[0] * tx, Rw[1] * tx, Rw[2] * tx, 0, Uw[0] * ty, Uw[1] * ty, Uw[2] * ty, 0 };
    ID3D11Buffer* vcb = CB(48); Put(vcb, vsk, sizeof(vsk));
    // tVP: viewProjection rows by the point's x, y, z, 1 (clip x, y, -, w); row 7 the camera
    float vp[32] = {};
    for (int k = 0; k < 3; ++k) { vp[k * 4 + 0] = Rw[k] / tx; vp[k * 4 + 1] = Uw[k] / ty; vp[k * 4 + 3] = Fw[k]; }
    vp[12] = -(cam[0] * Rw[0] + cam[1] * Rw[1] + cam[2] * Rw[2]) / tx; vp[13] = -(cam[0] * Uw[0] + cam[1] * Uw[1] + cam[2] * Uw[2]) / ty;
    vp[15] = -(cam[0] * Fw[0] + cam[1] * Fw[1] + cam[2] * Fw[2]);
    vp[28] = cam[0]; vp[29] = cam[1]; vp[30] = cam[2];
    ID3D11Buffer* vpb = 0; ID3D11ShaderResourceView* vpv = 0;
    {
        D3D11_BUFFER_DESC bd = {}; bd.ByteWidth = 128; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA s = { vp };
        dev->CreateBuffer(&bd, &s, &vpb);
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {}; sv.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; sv.Buffer.NumElements = 8;
        dev->CreateShaderResourceView(vpb, &sv, &vpv);
    }
    // the game's object constants at a sunset (from NewLook.log)
    float sa = P["SunAz"] * rad, se = P["SunEl"] * rad;
    float ob[20] = { 0.49f, 0.52f, 0.60f, P.count("BaseW") ? P["BaseW"] : 0.53f, 0.62f, 0.38f, 1, 1, 0, 0.93f, 0, 0,
                     cosf(se) * cosf(sa), sinf(se), cosf(se) * sinf(sa), 0, P.count("SunR") ? P["SunR"] : 1.22f, P.count("SunG") ? P["SunG"] : 0.47f, P.count("SunB") ? P["SunB"] : 0.20f, 1 };
    ID3D11Buffer* ocb = CB(80); Put(ocb, ob, sizeof(ob));
    float rig[4] = { P.count("GR") ? P["GR"] : 0.85f, P.count("GG") ? P["GG"] : 0.55f, P.count("GB") ? P["GB"] : 0.48f, P["Raw"] };
    ID3D11Buffer* rcb = CB(16); Put(rcb, rig, sizeof(rig));
    ID3D11Buffer* scb = CB(304);
    // samplers
    ID3D11SamplerState *sPt, *sLin, *sWr;
    {
        D3D11_SAMPLER_DESC sd = {};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT; sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sd.MaxLOD = D3D11_FLOAT32_MAX;
        dev->CreateSamplerState(&sd, &sPt);
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; dev->CreateSamplerState(&sd, &sLin);
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; dev->CreateSamplerState(&sd, &sWr);
    }
    ID3D11SamplerState* smp[10] = { sLin, sLin, sLin, sLin, sLin, sLin, sLin, sWr, sLin, sPt };
    ctx->PSSetSamplers(0, 10, smp);
    ctx->VSSetShader(vs, 0, 0); ctx->VSSetConstantBuffers(0, 1, &vcb);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->PSSetConstantBuffers(1, 1, &ocb); ctx->PSSetConstantBuffers(2, 1, &rcb); ctx->PSSetConstantBuffers(11, 1, &scb);
    ctx->PSSetShaderResources(47, 3, nz);
    ID3D11ShaderResourceView* gg[2] = { grad, grad };
    ctx->PSSetShaderResources(5, 2, gg);
    ID3D11Texture2D* stage = 0;
    {
        D3D11_TEXTURE2D_DESC td = {}; td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        dev->CreateTexture2D(&td, 0, &stage);
    }
    std::vector<double> sum(W * H * 3), sq(W * H);
    std::vector<float> last(W * H * 3);
    int cur = 0;
    bool hist = false, useHist = P["Hist"] > 0.5f;
    int n = 0;
    float E = P["Expo"];
    ID3D11Query *qd = 0, *qa = 0, *qb = 0;
    { D3D11_QUERY_DESC q = { D3D11_QUERY_TIMESTAMP_DISJOINT }; dev->CreateQuery(&q, &qd); q.Query = D3D11_QUERY_TIMESTAMP; dev->CreateQuery(&q, &qa); dev->CreateQuery(&q, &qb); }
    double msSum = 0; int msN = 0;
    for (int fr = 0; fr < frames; ++fr) {
        float k[76] = {};
        k[1] = P["Cover"]; k[2] = P["Bright"];
        k[4] = 0.05f; k[5] = 0.031f; k[6] = 0.019f;
        k[8] = 1.35f; k[9] = 1; k[10] = P["Size"]; k[11] = 1;
        k[12] = cam[0]; k[13] = cam[1]; k[14] = cam[2]; k[15] = 0.85f;
        k[16] = P["Type"]; k[17] = P["Cirrus"]; k[18] = P["Rain"]; k[19] = P["Quality"];
        k[20] = 1.0f / W; k[21] = 1.0f / H; k[22] = 1; k[23] = (float)(fr & 3);
        k[28] = hist ? 1.0f : 0.0f; k[29] = (float)(fr & 1); k[30] = (float)((fr >> 1) & 1); k[31] = 1.0f / (2 * ((cw + 1) / 2));
        k[32] = (float)(2 * ((cw + 1) / 2)) / (2 * ((ch + 1) / 2)); k[33] = (float)((fr >> 2) & 1023); k[34] = 1.0f / cw; k[35] = 1.0f / ch;
        k[47] = P["HalfMarch"];
        if (k[47] > 0.5f) k[29] = k[30] = 0.5f;
        k[48] = 0; k[49] = P["Fast"];
        k[53] = P["WindX"] * fr; k[54] = P["WindZ"] * fr;
        k[56] = P["Dist"]; k[57] = P["Base"]; k[58] = P["Thick"];
        for (auto& kv : P) if (kv.first.size() > 1 && kv.first[0] == 'k' && isdigit((unsigned char)kv.first[1])) k[atoi(kv.first.c_str() + 1)] = kv.second;
        Put(scb, k, sizeof(k));
        ID3D11ShaderResourceView* none[8] = {};
        ctx->PSSetShaderResources(10, 6, none);
        ID3D11ShaderResourceView* in[3] = { vpv, vpv, pic[cur ^ 1].srv };
        ctx->PSSetShaderResources(11, 3, in);
        // the march
        ctx->OMSetRenderTargets(1, &march.rtv, 0);
        D3D11_VIEWPORT mv = { 0, 0, k[47] > 0.5f ? (float)((march.w + 1) / 2) : cw * 0.5f, ch * 0.5f, 0, 1 };
        ctx->RSSetViewports(1, &mv);
        ctx->Begin(qd); ctx->End(qa);
        ctx->PSSetShader(psC, 0, 0); ctx->Draw(3, 0);
        ctx->End(qb); ctx->End(qd);
        {
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj; UINT64 a, b;
            while (ctx->GetData(qd, &dj, sizeof(dj), 0) != S_OK) {}
            ctx->GetData(qa, &a, 8, 0); ctx->GetData(qb, &b, 8, 0);
            if (!dj.Disjoint && fr >= 2) { msSum += (double)(b - a) * 1000.0 / dj.Frequency; ++msN; }
        }
        // the resolve
        ctx->OMSetRenderTargets(1, &pic[cur].rtv, 0);
        ctx->PSSetShaderResources(14, 1, &march.srv);
        D3D11_VIEWPORT cv = { 0, 0, (float)cw, (float)ch, 0, 1 };
        ctx->RSSetViewports(1, &cv);
        ctx->PSSetShader(psR, 0, 0); ctx->Draw(3, 0);
        // the sky draw's upsampling
        ctx->OMSetRenderTargets(1, &out.rtv, 0);
        ctx->PSSetShaderResources(13, 3, none);
        ctx->PSSetShaderResources(10, 1, &pic[cur].srv);
        ctx->PSSetShaderResources(14, 1, &march.srv);
        D3D11_VIEWPORT ov = { 0, 0, (float)W, (float)H, 0, 1 };
        ctx->RSSetViewports(1, &ov);
        ctx->PSSetShader(psX, 0, 0); ctx->Draw(3, 0);
        ctx->OMSetRenderTargets(0, 0, 0);
        hist = useHist || k[47] > 0.5f;
        cur ^= 1;
        if (fr < warm) continue;
        ctx->CopyResource(stage, out.t);
        D3D11_MAPPED_SUBRESOURCE m;
        ctx->Map(stage, 0, D3D11_MAP_READ, 0, &m);
        for (UINT y = 0; y < H; ++y) {
            const unsigned short* row = (const unsigned short*)((const char*)m.pData + y * m.RowPitch);
            for (UINT x = 0; x < W; ++x) {
                size_t i = y * W + x;
                float c[3];
                for (int ch3 = 0; ch3 < 3; ++ch3) { c[ch3] = P["Raw"] > 0.5f ? Half(row[x * 4 + ch3 + (ch3 == 2 && P["RawA"] > 0.5f ? 1 : 0)]) : 1 - expf(-Half(row[x * 4 + ch3]) * E); sum[i * 3 + ch3] += c[ch3]; last[i * 3 + ch3] = c[ch3]; }
                float l = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
                sq[i] += (double)l * l;
            }
        }
        ctx->Unmap(stage, 0);
        ++n;
    }
    // out: <prefix>.mean (rgb), .last (rgb), .sd (luma's spread over the frames): float32, W x H
    std::vector<float> mean(W * H * 3), sd(W * H);
    for (size_t i = 0; i < (size_t)W * H; ++i) {
        for (int c = 0; c < 3; ++c) mean[i * 3 + c] = (float)(sum[i * 3 + c] / n);
        float l = 0.2126f * mean[i * 3] + 0.7152f * mean[i * 3 + 1] + 0.0722f * mean[i * 3 + 2];
        double v = sq[i] / n - (double)l * l;
        sd[i] = (float)sqrt(v > 0 ? v : 0);
    }
    std::string pre = argv[2];
    auto wr = [&](const char* ext, const std::vector<float>& v) { FILE* f = fopen((pre + ext).c_str(), "wb"); fwrite(&W, 4, 1, f); fwrite(&H, 4, 1, f); fwrite(v.data(), 4, v.size(), f); fclose(f); };
    wr(".mean", mean); wr(".last", last); wr(".sd", sd);
    printf("OK %ux%u, cloud picture %ux%u, %d frames, march %.3f ms\n", W, H, cw, ch, n, msN ? msSum / msN : 0.0);
    return 0;
}
