// ---------------------------------------------------------------- 2.1.0: the season (autumn)
// The materials changed in the G-buffer before the game's lighting (its sun draw): lit, shadowed and bounced as any
// surface. Season (param 307): 0 summer (nothing done), 1 autumn:
// - the trees' leaves (the leaves' draws, wind.inc's WindIsLeaves) yellow, orange, red, brown, each tree its own
//   (a world noise ~6 m), some still green (AutumnStillGreen); their pixels marked by a replay of each leaves' draw
//   with the depth equal into g_snLeaf (the same VS and our wind's GS: the very pixels the leaves wrote); dev.21: the
//   mark is their depth (R32F): a surface drawn over them later is not a leaf (it kept the trees' colour: "the trees
//   show through the textures", the user);
// - the lawns (grass.inc's mask: the ground and our blades) dried to straw and brown in patches;
// - fallen leaves on the floors (a geometric normal up; not on cars, not on the leaves): leaf shapes in a world grid,
//   drifts by a noise, many under and round the trees, few away from them (dev.20: the trees' map), fewer on asphalt
//   (AutumnRoadLeaves), more on the lawns; far: their average colour.
// The albedo (o1: sqrt of the colour, alpha the game's AO) is copied, read and written whole (PS_Season over the sun
// draw's quad, before it). dev.20: with it the fallen leaves' cover (g_snCover: the wet passes, t127: no puddle's mirror
// under a leaf) and their gloss (the normal buffer's alpha toward matte); the leaves in the air (SeasonAirDraw).
// dev.21: the normal buffer's normal too under the leaves (the asphalt's stones showed through: its normal map); the
// swept map (where the player's car went: the leaves there fly up and are gone from the ground, back over 2 minutes);
// the ground's fallen leaves seen put on the trees' map (z, w: the leaves thrown up and the whirls only where they lie);
// the trees' map made in the air pass from this frame's camera record (it needed the lawns' view: none where no lawn
// was drawn)
static HalfRT g_snLeaf;
static UINT g_snLeafW, g_snLeafH, g_snLeafFrame, g_snFrame, g_snLeafDraws, g_snLeafFrames, g_snLog;
static ID3D11PixelShader* g_psSnLeaf;
static ID3D11PixelShader* g_psSnPave;   // dev.23e: the paving's mark (minus its depth)
static ID3D11DepthStencilState *g_snDsEq, *g_snDsOff;
static ID3D11Buffer* g_snCb;
static ID3D11Texture2D* g_snAlbCopy;
static ID3D11ShaderResourceView* g_snAlbCopySrv;
static ID3D11RenderTargetView* g_snAlbRtv;
static ID3D11Resource* g_snAlbRes;
static bool g_snInitFailed;
// dev.20
static HalfRT g_snCover;                        // the fallen leaves' cover (R8G8, the frame's size: x the cover, y their density before the sweep + 1/255)
static UINT g_snCoverW, g_snCoverH, g_snCoverFrame, g_snCbFrame;
static ID3D11RenderTargetView* g_snNrmRtv;      // a view on the normal buffer (dev.21: its normal and its alpha, the gloss code)
static ID3D11Resource* g_snNrmRes;
static ID3D11BlendState *g_snBlend, *g_snAirBlend;
// the trees' map: where the trees' leaves were seen, from above (x 1, y their top + 1000; the highest kept), 512^2 of
// 0.5 m round the camera, its corner in steps of 8 m (the last map moved with it), mips (the share round a place);
// dev.21: z the fallen leaves' density on the ground seen there, w the ground's height + 1000 (the latest)
static const UINT kSnCan = 512;
static const float kSnCanExt = 256.0f;
static HalfRT g_snCan[2];
static int g_snCanCur = -1;
static float g_snCanCorner[2];
static ID3D11VertexShader *g_vsSnSplat, *g_vsSnFull, *g_vsSnGround;
static ID3D11PixelShader *g_psSnSplat, *g_psSnKeep;
static ID3D11Buffer* g_snCanCb;
static ID3D11BlendState *g_snMaxBlend, *g_snGroundBlend;
static ID3D11RasterizerState* g_snRs;
static bool g_snCanFailed;
// dev.21: the swept map: where the player's car went (x the clock then, y the share of the leaves lying there when it
// came), 512^2 of 0.25 m round the camera, its corner in steps of 8 m; made again each frame from the last (moved), the
// car's place stamped in
static const UINT kSnSw = 512;
static const float kSnSwExt = 128.0f;
static HalfRT g_snSw[2];
static int g_snSwCur = -1;
static float g_snSwCorner[2];
static ID3D11PixelShader* g_psSnSweep;
static ID3D11Buffer* g_snSwCb;
static bool g_snSwFailed;
static double g_snT0;                            // (the clock's start: SN4.x = seconds from it + 200)
// the player's car's last 4 s (the leaves it throws up): a record each 0.1 s
struct SnRec { float p[3], v[2], speed; double t; unsigned serial; };
static const int kSnRecN = 40;
static SnRec g_snRec[kSnRecN];
static int g_snRecN, g_snRecHead;
static unsigned g_snRecSerial;
static const UINT kSnFall = 12000, kSnKickPer = 96, kSnWhirls = 6, kSnWhirlN = 64;   // (dev.23: kSnFall 6000 -> 12000 for the snow)

static const char* kSnLeafSrc = R"HLSL(
float main(float4 pos : SV_Position) : SV_Target { return pos.z; }
float pave(float4 pos : SV_Position) : SV_Target { return -pos.z; }
)HLSL";

// the trees' map: the leaves' pixels seen (every 4th each way, from a corner turning over 4 frames) put where they are,
// from above; the last map moved by the corner's step; dev.21: the ground's fallen leaves (the cover's y) the same way
// into z, w. The places from the camera record (this frame's: A + B u + C v, the eye)
static const char* kSnCanSrc = R"HLSL(
cbuffer SnCan : register(b0) { float4 SC, MP, SH; };
// SC: the screen w, h, 1/w, 1/h; MP: the map's corner x, z, 1 / extent, texels; SH: the last map's corner from this
// one's (texels) x, z, the splat's corner on the screen x, y
Texture2D<float> tLeaf : register(t0);
Texture2D<float> tDepth : register(t1);
Texture2D<float4> tPrev : register(t2);
Texture2D<float4> tCam : register(t3);
Texture2D<float2> tCover : register(t4);
struct SO { float4 pos : SV_Position; float4 v : TEXCOORD0; };
bool Pix(uint id, out int2 px, out float z)
{
    uint w4 = ((uint)SC.x + 3) >> 2;
    px = int2(id % w4, id / w4) * 4 + int2(SH.zw);
    z = 1;
    if (any(px >= (int2)SC.xy)) return false;
    z = tDepth.Load(int3(px, 0));
    return z < 0.99999;
}
bool World(int2 px, float z, out float3 p)
{
    float2 uv = (px + 0.5) * SC.zw;
    float4 t = tCam.Load(int3(0, 0, 0)) + tCam.Load(int3(1, 0, 0)) * uv.x + tCam.Load(int3(2, 0, 0)) * uv.y;
    float dd = z - t.w;
    p = abs(dd) < 1e-9 ? 0 : t.xyz / dd + tCam.Load(int3(3, 0, 0)).xyz;
    return abs(dd) >= 1e-9;
}
bool OnMap(float3 p, out float4 pos)
{
    float2 uv = (p.xz - MP.xy) * MP.z;
    pos = float4(uv.x * 2 - 1, 1 - uv.y * 2, 0.5, 1);
    return all(uv > 0) && all(uv < 1);
}
SO vsSplat(uint id : SV_VertexID)
{
    SO o;
    o.pos = float4(-2, -2, 0.5, 1); o.v = 0;
    int2 px; float z; float3 p;
    if (!Pix(id, px, z)) return o;
    float lz = tLeaf.Load(int3(px, 0));
    if (lz <= 0 || abs(z - lz) > max(1e-6, abs(z) * 2e-5)) return o;   // (a leaf, nothing drawn over it)
    float4 q;
    if (!World(px, z, p) || !OnMap(p, q)) return o;
    o.pos = q;
    o.v = float4(1, p.y + 1000, 0, 0);
    return o;
}
SO vsGround(uint id : SV_VertexID)
{
    SO o;
    o.pos = float4(-2, -2, 0.5, 1); o.v = 0;
    int2 px; float z; float3 p;
    if (!Pix(id, px, z)) return o;
    float c = tCover.Load(int3(px, 0)).y;
    float4 q;
    if (c <= 0 || !World(px, z, p) || !OnMap(p, q)) return o;
    o.pos = q;
    o.v = float4(0, 0, saturate((c * 255 - 1) / 254), p.y + 1000);
    return o;
}
float4 psSplat(SO i) : SV_Target { return i.v; }
float4 vsFull(uint id : SV_VertexID) : SV_Position
{
    float2 t = float2((id << 1) & 2, id & 2);
    return float4(t * float2(2, -2) + float2(-1, 1), 0.5, 1);
}
float4 psKeep(float4 pos : SV_Position) : SV_Target
{
    int2 q = int2(pos.xy) + int2(SH.xy);
    if (any(q < 0) || any(q >= (int)MP.w)) return 0;
    return tPrev.Load(int3(q, 0));
}
)HLSL";

// the swept map, once a frame: the last one moved (outside it: never swept), the player's car's place stamped in (its
// footprint + the air beside it, a ragged edge): there x = now; y = the share lying there when it came (the leaves
// come back over 120 s; 1 when never swept)
static const char* kSnSwSrc = R"HLSL(
cbuffer SnSw : register(b0) { float4 SW, CAR, AX, MS; };
// SW: the corner x, z, texel (m), texels | CAR: the car's place x, z, -, the clock | AX: its side axis x, z, its forward
// x, z | MS: the last map's corner from this one's (texels) x, z, the car stamped (1), the margin round it (m)
Texture2D<float2> tPrev : register(t0);
float SwHash(float2 p) { p = frac(p * float2(123.34, 456.21)); p += dot(p, p + 45.32); return frac(p.x * p.y); }
float SwNoise(float2 p)
{
    float2 c = floor(p), f = frac(p);
    f = f * f * (3 - 2 * f);
    return lerp(lerp(SwHash(c), SwHash(c + float2(1, 0)), f.x), lerp(SwHash(c + float2(0, 1)), SwHash(c + 1), f.x), f.y);
}
float2 psSweep(float4 pos : SV_Position) : SV_Target
{
    int2 q = int2(pos.xy) + int2(MS.xy);
    float2 o = any(q < 0) || any(q >= (int)SW.w) ? float2(0, 0) : tPrev.Load(int3(q, 0));
    if (MS.z > 0.5) {
        float2 w = SW.xy + pos.xy * SW.z;
        float2 l = w - CAR.xy;
        float lx = dot(l, AX.xy), lz = dot(l, AX.zw);
        float m = MS.w + (SwNoise(w / 0.9) - 0.5) * 0.5;
        // dev.23b: winter (CAR.z): the wheels' ruts only (the track ~1.6 m, ~0.4 m wide, ragged), not the whole car
        // dev.23d (the user: "the ruts still in steps"): their cover of the texel (its edge over one texel), kept as an
        // older time (the share back = 1 - cover now, then back over 120 s as before): bilinear, smooth along a diagonal
        if (CAR.z > 0.5) {
            float dl = abs(abs(lx) - 0.8) - (0.2 + m * 0.15);
            float cv = saturate(0.5 - dl / SW.z) * saturate(0.5 - (abs(lz) - 2.3) / SW.z);
            if (cv > 0.01) {
                float tx = CAR.w - 120 * (1 - cv);
                if (o.x <= 0 || tx > o.x) o.x = tx;
                o.y = 1;
            }
            return o;
        }
        bool inside = abs(lx) < 1.0 + m && abs(lz) < 2.3 + m * 0.4;
        if (inside) {
            if (o.x <= 0 || CAR.w - o.x > 0.6) o.y = o.x <= 0 ? 1 : saturate((CAR.w - o.x) / 120);   // (a new pass)
            o.x = CAR.w;
        }
    }
    return o;
}
)HLSL";

static bool SeasonOn() { return g_enabled && g_p[P_SEASON].v >= 0.5f; }
static void SnowMeshSeasonCb(float* sn9);                 // 2.2.0-dev.376 (snowmesh.inc)
static ID3D11ShaderResourceView* SnowMeshMapSrv(int L);   // (dev.377: 0 near, 1 far)
static bool SeasonWinter() { return g_p[P_SEASON].v >= 1.5f && g_p[P_SEASON].v < 2.5f; }   // dev.23 (2.2.0-dev.200: 3 is spring)
static bool SeasonSpring() { return g_p[P_SEASON].v >= 2.5f; }   // 2.2.0-dev.200

// the state our passes set, saved and put back
struct SnSave {
    ID3D11RenderTargetView* rtv[8]; ID3D11DepthStencilView* dsv;
    D3D11_VIEWPORT vp[16]; UINT nVp;
    ID3D11VertexShader* vs; ID3D11GeometryShader* gs; ID3D11PixelShader* ps;
    ID3D11InputLayout* il; D3D11_PRIMITIVE_TOPOLOGY top;
    ID3D11BlendState* bl; FLOAT bf[4]; UINT bm;
    ID3D11DepthStencilState* ds; UINT ref;
    ID3D11RasterizerState* rs;
    ID3D11ShaderResourceView *vsrv[5], *psrv[3];
    ID3D11Buffer *vcb, *pcb;
    void Save(ID3D11DeviceContext* c)
    {
        memset(this, 0, sizeof(*this));
        c->OMGetRenderTargets(8, rtv, &dsv);
        nVp = 16; c->RSGetViewports(&nVp, vp);
        c->VSGetShader(&vs, 0, 0); c->GSGetShader(&gs, 0, 0); c->PSGetShader(&ps, 0, 0);
        c->IAGetInputLayout(&il); c->IAGetPrimitiveTopology(&top);
        c->OMGetBlendState(&bl, bf, &bm); c->OMGetDepthStencilState(&ds, &ref); c->RSGetState(&rs);
        c->VSGetShaderResources(0, 5, vsrv); c->PSGetShaderResources(0, 3, psrv);
        c->VSGetConstantBuffers(0, 1, &vcb); c->PSGetConstantBuffers(0, 1, &pcb);
    }
    void Restore(ID3D11DeviceContext* c)
    {
        OmSet(c, 8, rtv, dsv);
        c->RSSetViewports(nVp, vp);
        c->VSSetShader(vs, 0, 0); c->GSSetShader(gs, 0, 0); oPSSetShader(c, ps, 0, 0);
        c->IASetInputLayout(il); c->IASetPrimitiveTopology(top);
        c->OMSetBlendState(bl, bf, bm); c->OMSetDepthStencilState(ds, ref); c->RSSetState(rs);
        c->VSSetShaderResources(0, 5, vsrv); c->PSSetShaderResources(0, 3, psrv);
        c->VSSetConstantBuffers(0, 1, &vcb); c->PSSetConstantBuffers(0, 1, &pcb);
        IUnknown* rel[] = { dsv, vs, gs, ps, il, bl, ds, rs, vsrv[0], vsrv[1], vsrv[2], vsrv[3], vsrv[4], psrv[0], psrv[1], psrv[2], vcb, pcb };
        for (int k = 0; k < (int)(sizeof(rel) / sizeof(rel[0])); ++k) if (rel[k]) rel[k]->Release();
        for (int k = 0; k < 8; ++k) if (rtv[k]) rtv[k]->Release();
    }
};

static bool SeasonInit()
{
    if (g_psSnLeaf && g_snDsEq && g_snDsOff && g_snCb && g_snBlend && g_snAirBlend) return true;
    if (g_snInitFailed || !g_compile || !g_dev) return false;
    ID3DBlob *code = 0, *err = 0;
    if (SUCCEEDED(g_compile(kSnLeafSrc, strlen(kSnLeafSrc), "seasonleaf", 0, 0, "main", "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
        g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_psSnLeaf);
        code->Release();
    } else if (err) { Log("season: the leaves' mask shader did not compile: %s", (const char*)err->GetBufferPointer()); err->Release(); }
    code = err = 0;
    if (SUCCEEDED(g_compile(kSnLeafSrc, strlen(kSnLeafSrc), "seasonpave", 0, 0, "pave", "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
        g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_psSnPave);
        code->Release();
    } else if (err) { Log("season: the paving's mark shader did not compile: %s", (const char*)err->GetBufferPointer()); err->Release(); }
    D3D11_DEPTH_STENCIL_DESC dd = {};
    dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; dd.DepthFunc = D3D11_COMPARISON_EQUAL;
    g_dev->CreateDepthStencilState(&dd, &g_snDsEq);
    dd.DepthEnable = FALSE; dd.DepthFunc = D3D11_COMPARISON_ALWAYS;
    g_dev->CreateDepthStencilState(&dd, &g_snDsOff);
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 116 * 16;   /* (2.2.0-dev.377: + SN10) */ bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;   // (2.2.0-dev.200: + SN8; dev.201: this comment had swallowed the flags)
    NlBuf(__FILE__, __LINE__, &bd, 0, &g_snCb);
    {   // the albedo and the cover written; the normal buffer: + c x (1 - a), its alpha (the gloss code) a x the blend
        // factor (a leaf's) + its own x (1 - a) (dev.21: its normal too: the asphalt's under the leaves showed its stones)
        D3D11_BLEND_DESC bl = {};
        bl.IndependentBlendEnable = TRUE;
        for (int k = 0; k < 2; ++k) bl.RenderTarget[k].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        D3D11_RENDER_TARGET_BLEND_DESC& g = bl.RenderTarget[2];
        g.BlendEnable = TRUE;
        g.SrcBlend = D3D11_BLEND_ONE; g.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; g.BlendOp = D3D11_BLEND_OP_ADD;
        g.SrcBlendAlpha = D3D11_BLEND_BLEND_FACTOR; g.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; g.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        g.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        g_dev->CreateBlendState(&bl, &g_snBlend);
        D3D11_BLEND_DESC ab = {};   // (the leaves in the air: dest x (1 - a) + c, as the rain's)
        ab.RenderTarget[0].BlendEnable = TRUE;
        ab.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; ab.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA; ab.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        ab.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO; ab.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; ab.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        ab.RenderTarget[0].RenderTargetWriteMask = 7;
        g_dev->CreateBlendState(&ab, &g_snAirBlend);
    }
    if (!g_psSnLeaf || !g_snDsEq || !g_snDsOff || !g_snCb || !g_snBlend || !g_snAirBlend) { g_snInitFailed = true; Log("season: not made (no shader or states)"); return false; }
    Log("season: ready");
    return true;
}

static bool SeasonCanInit()
{
    if (g_vsSnSplat && g_vsSnFull && g_vsSnGround && g_psSnSplat && g_psSnKeep && g_snCanCb && g_snMaxBlend && g_snGroundBlend && g_snRs && g_snCan[0].t && g_snCan[1].t) return true;
    if (g_snCanFailed || !g_compile || !g_dev) return false;
    g_snCanFailed = true;   // (once)
    static const char* const entry[5] = { "vsSplat", "psSplat", "vsFull", "psKeep", "vsGround" };
    for (int k = 0; k < 5; ++k) {
        ID3DBlob *code = 0, *err = 0;
        if (FAILED(g_compile(kSnCanSrc, strlen(kSnCanSrc), "seasoncan", 0, 0, entry[k], entry[k][0] == 'p' ? "ps_4_0" : "vs_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
            if (err) { Log("season: the trees' map shader %s did not compile: %s", entry[k], (const char*)err->GetBufferPointer()); err->Release(); }
            continue;
        }
        const void* c = code->GetBufferPointer();
        SIZE_T n = code->GetBufferSize();
        if (k == 0) g_dev->CreateVertexShader(c, n, 0, &g_vsSnSplat);
        if (k == 1) g_dev->CreatePixelShader(c, n, 0, &g_psSnSplat);
        if (k == 2) g_dev->CreateVertexShader(c, n, 0, &g_vsSnFull);
        if (k == 3) g_dev->CreatePixelShader(c, n, 0, &g_psSnKeep);
        if (k == 4) g_dev->CreateVertexShader(c, n, 0, &g_vsSnGround);
        code->Release();
    }
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 3 * 16; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    NlBuf(__FILE__, __LINE__, &bd, 0, &g_snCanCb);
    D3D11_BLEND_DESC bl = {};
    bl.RenderTarget[0].BlendEnable = TRUE;
    bl.RenderTarget[0].SrcBlend = bl.RenderTarget[0].DestBlend = D3D11_BLEND_ONE; bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_MAX;
    bl.RenderTarget[0].SrcBlendAlpha = bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_MAX;
    bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN;   // (dev.21: z, w the ground's)
    g_dev->CreateBlendState(&bl, &g_snMaxBlend);
    D3D11_BLEND_DESC gb = {};   // (the ground: z, w, the latest)
    gb.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_BLUE | D3D11_COLOR_WRITE_ENABLE_ALPHA;
    g_dev->CreateBlendState(&gb, &g_snGroundBlend);
    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE;
    g_dev->CreateRasterizerState(&rd, &g_snRs);
    bool ok = MakeRT(g_snCan[0], kSnCan, kSnCan, DXGI_FORMAT_R32G32B32A32_FLOAT, true) && MakeRT(g_snCan[1], kSnCan, kSnCan, DXGI_FORMAT_R32G32B32A32_FLOAT, true);
    if (!ok || !g_vsSnSplat || !g_vsSnFull || !g_vsSnGround || !g_psSnSplat || !g_psSnKeep || !g_snCanCb || !g_snMaxBlend || !g_snGroundBlend || !g_snRs) { Log("season: no trees' map (its parts not made)"); return false; }
    g_snCanFailed = false;
    Log("season: the trees' map ready (%u^2, %.1f m)", kSnCan, kSnCanExt / kSnCan);
    return true;
}

static bool SeasonSwInit()
{
    if (g_psSnSweep && g_snSwCb && g_snSw[0].t && g_snSw[1].t) return true;
    if (g_snSwFailed || !g_compile || !g_dev || !g_vsSnFull || !g_snRs || !g_snDsOff) return false;
    g_snSwFailed = true;   // (once)
    ID3DBlob *code = 0, *err = 0;
    if (SUCCEEDED(g_compile(kSnSwSrc, strlen(kSnSwSrc), "seasonsweep", 0, 0, "psSweep", "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
        g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_psSnSweep);
        code->Release();
    } else if (err) { Log("season: the swept map's shader did not compile: %s", (const char*)err->GetBufferPointer()); err->Release(); }
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 4 * 16; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    NlBuf(__FILE__, __LINE__, &bd, 0, &g_snSwCb);
    bool ok = MakeRT(g_snSw[0], kSnSw, kSnSw, DXGI_FORMAT_R32G32_FLOAT, false) && MakeRT(g_snSw[1], kSnSw, kSnSw, DXGI_FORMAT_R32G32_FLOAT, false);
    if (!ok || !g_psSnSweep || !g_snSwCb) { Log("season: no swept map (its parts not made)"); return false; }
    g_snSwFailed = false;
    Log("season: the swept map ready (%u^2, %.2f m)", kSnSw, kSnSwExt / kSnSw);
    return true;
}

// the fallen leaves' cover for the wet passes (grass.inc's GrassSoftBind: t127): this frame's only
static ID3D11ShaderResourceView* SeasonCoverSrv()
{
    return SeasonOn() && g_snCover.srv && g_snCoverFrame == g_frame + 1 ? g_snCover.srv : 0;
}

// dev.22: leaves by their diffuse texture (the pixel stage's t0; the user's Shift+X): the ivy on the walls ("these
// 'alive' walls, change them too"; the props' shader, no leaves' name)
static const unsigned long long kSnLeafTex[] = { 0x03ab5e4e27857f01ull };
static bool SeasonTexLeaves(ID3D11DeviceContext* ctx, VsInfo* e)
{
    if (!e || e->car) return false;
    ID3D11ShaderResourceView* v = 0;
    ctx->PSGetShaderResources(0, 1, &v);
    if (!v) return false;
    ID3D11Resource* r = 0;
    v->GetResource(&r);
    v->Release();
    if (!r) return false;
    TxInfo* t = TxFind((ID3D11Texture2D*)r, false);
    r->Release();
    if (!t || !t->hash) return false;
    for (unsigned k = 0; k < sizeof(kSnLeafTex) / sizeof(kSnLeafTex[0]); ++k) if (kSnLeafTex[k] == t->hash) return true;
    return false;
}

// dev.23e: the paving by its tiling textures (any of the first 8 slots: the terrain's 3-layer shader; the user's
// Shift+X): dark bricks are not a road (the snow's less on roads)
static const unsigned long long kSnPaveTex[] = { 0x36bf258e016c1209ull, 0x4c79e30366d529d9ull };
static bool SeasonTexPave(ID3D11DeviceContext* ctx, VsInfo* e)
{
    if (!e || e->car) return false;
    ID3D11ShaderResourceView* v[8] = {};
    ctx->PSGetShaderResources(0, 8, v);
    bool hit = false;
    for (int i = 0; i < 8; ++i) {
        if (!v[i]) continue;
        if (!hit) {
            ID3D11Resource* r = 0;
            v[i]->GetResource(&r);
            D3D11_RESOURCE_DIMENSION dim = D3D11_RESOURCE_DIMENSION_UNKNOWN;
            if (r) r->GetType(&dim);
            TxInfo* t = r && dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D ? TxFind((ID3D11Texture2D*)r, false) : 0;
            if (r) r->Release();
            if (t && t->hash) for (unsigned k = 0; k < sizeof(kSnPaveTex) / sizeof(kSnPaveTex[0]); ++k) if (kSnPaveTex[k] == t->hash) hit = true;
        }
        v[i]->Release();
    }
    return hit;
}

// after a game draw (AfterDraw, before the wind's GS goes off): a leaves' draw in the main view -> its pixels' depth
// into the mask
static void SeasonLeafAfterDraw(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    // (2.2.0-dev.153: the view first: the texture was asked and looked up for every draw of every view, 0.5 - 0.9 ms)
    if (!SeasonOn() || !MainTarget(ctx)) return;
    VsInfo* e = DrawVs(ctx);
    bool leaves = g_p[P_AUT_LEAVES].v > 0 && (WindIsLeaves(g_lastPS, e) || SeasonTexLeaves(ctx, e));
    bool pave = !leaves && SeasonWinter() && SeasonTexPave(ctx, e);
    if (!(leaves || pave) || !MainTarget(ctx) || !SeasonInit() || (pave && !g_psSnPave)) return;
    ID3D11RenderTargetView* rtv[4] = {};
    ID3D11DepthStencilView* dsv = 0;
    ctx->OMGetRenderTargets(4, rtv, &dsv);
    if (rtv[0] && dsv) {
        ID3D11Resource* r = 0;
        rtv[0]->GetResource(&r);
        D3D11_TEXTURE2D_DESC td = {};
        if (r) { ((ID3D11Texture2D*)r)->GetDesc(&td); r->Release(); }
        if (td.Width && (td.Width != g_snLeafW || td.Height != g_snLeafH || !g_snLeaf.t)) {
            FreeRT(g_snLeaf);
            if (MakeRT(g_snLeaf, td.Width, td.Height, DXGI_FORMAT_R32_FLOAT, false)) { g_snLeafW = td.Width; g_snLeafH = td.Height; Log("season: the leaves' mask %ux%u (their depth)", td.Width, td.Height); }
            else { g_snLeafW = g_snLeafH = 0; Log("season: no leaves' mask"); }
        }
        if (g_snLeaf.t) {
            if (g_snLeafFrame != g_frame + 1) {
                float z[4] = {};
                ctx->ClearRenderTargetView(g_snLeaf.rtv, z);
                g_snLeafFrame = g_frame + 1;
            }
            ID3D11PixelShader* sPs = 0; ctx->PSGetShader(&sPs, 0, 0);
            ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
            ID3D11BlendState* sBl = 0; FLOAT bf[4]; UINT bm; ctx->OMGetBlendState(&sBl, bf, &bm);
            OmSet(ctx, 1, &g_snLeaf.rtv, dsv);
            ctx->OMSetDepthStencilState(g_snDsEq, 0);
            ctx->OMSetBlendState(0, 0, 0xffffffff);
            oPSSetShader(ctx, pave ? g_psSnPave : g_psSnLeaf, 0, 0);
            Replay(ctx, d);
            ++g_snLeafDraws;
            oPSSetShader(ctx, sPs, 0, 0);
            ctx->OMSetDepthStencilState(sDs, sRef);
            ctx->OMSetBlendState(sBl, bf, bm);
            OmSet(ctx, 4, rtv, dsv);
            IUnknown* rel[] = { sPs, sDs, sBl };
            for (int k = 0; k < 3; ++k) if (rel[k]) rel[k]->Release();
        }
    }
    for (int k = 0; k < 4; ++k) if (rtv[k]) rtv[k]->Release();
    if (dsv) dsv->Release();
}

// dev.20: the trees' map, once a frame; dev.21: in the air pass (this frame's camera record, cur), with the ground's
// fallen leaves (this frame's cover) into z, w; its own state saved and put back
static void SeasonCanopy(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth)
{
    if (!SeasonCanInit() || !depth || g_camFrame[cur] != g_frame + 1 || !g_camKnown) return;
    bool splat = g_snLeaf.srv && g_snLeafFrame == g_frame + 1 && g_snLeafW;
    bool ground = g_snCover.srv && g_snCoverFrame == g_frame + 1 && g_snCoverW;
    UINT W = splat ? g_snLeafW : g_snCoverW, H = splat ? g_snLeafH : g_snCoverH;
    const float tex = kSnCanExt / kSnCan;
    float cx = floorf((g_cam[3][0] - kSnCanExt * 0.5f) / (tex * 16)) * tex * 16, cz = floorf((g_cam[3][2] - kSnCanExt * 0.5f) / (tex * 16)) * tex * 16;
    bool had = g_snCanCur >= 0;
    float sx = had ? floorf((cx - g_snCanCorner[0]) / tex + 0.5f) : 1e5f, sz = had ? floorf((cz - g_snCanCorner[1]) / tex + 0.5f) : 1e5f;
    if (fabsf(sx) >= (float)kSnCan || fabsf(sz) >= (float)kSnCan) sx = sz = 1e5f;
    bool moved = !had || sx != 0 || sz != 0;
    if (!moved && !splat && !ground) return;
    static const float ph[4][2] = { { 0, 0 }, { 2, 2 }, { 2, 0 }, { 0, 2 } };
    float cb[12] = { (float)W, (float)H, W ? 1.0f / W : 0, H ? 1.0f / H : 0, cx, cz, 1 / kSnCanExt, (float)kSnCan, sx, sz, ph[g_frame & 3][0], ph[g_frame & 3][1] };
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_snCanCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, cb, sizeof(cb));
    ctx->Unmap(g_snCanCb, 0);
    int nx = !had ? 0 : moved ? 1 - g_snCanCur : g_snCanCur;
    SnSave sv;
    sv.Save(ctx);
    OmSet(ctx, 1, &g_snCan[nx].rtv, 0);
    D3D11_VIEWPORT v = { 0, 0, (float)kSnCan, (float)kSnCan, 0, 1 };
    ctx->RSSetViewports(1, &v);
    ctx->RSSetState(g_snRs);
    ctx->OMSetDepthStencilState(g_snDsOff, 0);
    ctx->GSSetShader(0, 0, 0);
    ctx->IASetInputLayout(0);
    ctx->VSSetConstantBuffers(0, 1, &g_snCanCb);
    ctx->PSSetConstantBuffers(0, 1, &g_snCanCb);
    if (!had) { float z[4] = {}; ctx->ClearRenderTargetView(g_snCan[nx].rtv, z); }
    else if (moved) {   // the last map moved with the corner (outside it: none)
        ctx->OMSetBlendState(0, 0, 0xffffffff);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(g_vsSnFull, 0, 0);
        oPSSetShader(ctx, g_psSnKeep, 0, 0);
        ID3D11ShaderResourceView* pv[3] = { 0, 0, g_snCan[g_snCanCur].srv };
        ctx->PSSetShaderResources(0, 3, pv);
        oDraw(ctx, 3, 0);
        ID3D11ShaderResourceView* no[3] = {};
        ctx->PSSetShaderResources(0, 3, no);
    }
    if (splat || ground) {
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
        oPSSetShader(ctx, g_psSnSplat, 0, 0);
        ID3D11ShaderResourceView* si[5] = { splat ? g_snLeaf.srv : 0, depth, 0, g_camRec[cur].srv, ground ? g_snCover.srv : 0 };
        ctx->VSSetShaderResources(0, 5, si);
        UINT n = ((W + 3) / 4) * ((H + 3) / 4);
        if (splat) {   // this frame's leaves, from above (the highest there kept)
            ctx->OMSetBlendState(g_snMaxBlend, 0, 0xffffffff);
            ctx->VSSetShader(g_vsSnSplat, 0, 0);
            oDraw(ctx, n, 0);
        }
        if (ground) {   // the ground's fallen leaves seen (the latest)
            ctx->OMSetBlendState(g_snGroundBlend, 0, 0xffffffff);
            ctx->VSSetShader(g_vsSnGround, 0, 0);
            oDraw(ctx, n, 0);
        }
        ID3D11ShaderResourceView* no[5] = {};
        ctx->VSSetShaderResources(0, 5, no);
    }
    OmSet(ctx, 0, 0, 0);
    ctx->GenerateMips(g_snCan[nx].srv);
    g_snCanCur = nx; g_snCanCorner[0] = cx; g_snCanCorner[1] = cz;
    sv.Restore(ctx);
}

// dev.21: the swept map, once a frame before PS_Season (it reads it): the last one moved round the camera, the player's
// car stamped in while it goes faster than 4 m/s (its latest record's speed)
static void SeasonSweep(ID3D11DeviceContext* ctx, float now)
{
    if (!g_camKnown || !SeasonCanInit() || !SeasonSwInit()) return;
    const float tex = kSnSwExt / kSnSw;
    float cx = floorf((g_cam[3][0] - kSnSwExt * 0.5f) / 8) * 8, cz = floorf((g_cam[3][2] - kSnSwExt * 0.5f) / 8) * 8;
    bool had = g_snSwCur >= 0;
    float cb[16] = {};
    cb[0] = cx; cb[1] = cz; cb[2] = tex; cb[3] = (float)kSnSw;
    cb[7] = now;
    cb[12] = had ? floorf((cx - g_snSwCorner[0]) / tex + 0.5f) : 0; cb[13] = had ? floorf((cz - g_snSwCorner[1]) / tex + 0.5f) : 0;
    if (g_playerSeen && g_frame + 1 - g_playerSeen <= 3 && g_snRecN) {
        const SnRec& r = g_snRec[(g_snRecHead + kSnRecN - 1) % kSnRecN];
        const float* p = g_playerMat;
        float la = sqrtf(p[0] * p[0] + p[2] * p[2]), lz = sqrtf(p[8] * p[8] + p[10] * p[10]);
        if (r.speed > 2.5f && la > 1e-3f && lz > 1e-3f) {   // (dev.22c: was 4)
            cb[4] = p[12]; cb[5] = p[14];
            cb[8] = p[0] / la; cb[9] = p[2] / la; cb[10] = p[8] / lz; cb[11] = p[10] / lz;
            cb[14] = 1; cb[15] = 0.15f + r.speed * 0.012f;
            cb[6] = SeasonWinter() ? 1.0f : 0.0f;   // (CAR.z: dev.23b, the ruts)
        }
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_snSwCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, cb, sizeof(cb));
    ctx->Unmap(g_snSwCb, 0);
    int nx = had ? 1 - g_snSwCur : 0;
    SnSave sv;
    sv.Save(ctx);
    OmSet(ctx, 1, &g_snSw[nx].rtv, 0);
    D3D11_VIEWPORT v = { 0, 0, (float)kSnSw, (float)kSnSw, 0, 1 };
    ctx->RSSetViewports(1, &v);
    ctx->RSSetState(g_snRs);
    ctx->OMSetDepthStencilState(g_snDsOff, 0);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    ctx->GSSetShader(0, 0, 0);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(g_vsSnFull, 0, 0);
    oPSSetShader(ctx, g_psSnSweep, 0, 0);
    ctx->PSSetConstantBuffers(0, 1, &g_snSwCb);
    ID3D11ShaderResourceView* pv[3] = { had ? g_snSw[g_snSwCur].srv : 0, 0, 0 };
    ctx->PSSetShaderResources(0, 3, pv);
    oDraw(ctx, 3, 0);
    ID3D11ShaderResourceView* no[3] = {};
    ctx->PSSetShaderResources(0, 3, no);
    g_snSwCur = nx; g_snSwCorner[0] = cx; g_snSwCorner[1] = cz;
    sv.Restore(ctx);
}

// dev.20: the player's car's records (its place at the floor, its velocity from the last record) into SK, newest first;
// a jump (a reset, a teleport): no speed. dev.21: one each 0.1 s, 40 (4 s)
static void SeasonRecords(float* k, double now)
{
    if (g_playerSeen && g_frame + 1 - g_playerSeen <= 3) {
        const float* m = g_playerMat;
        SnRec* last = g_snRecN ? &g_snRec[(g_snRecHead + kSnRecN - 1) % kSnRecN] : 0;
        if (!last || now - last->t >= 0.1) {
            SnRec r = {};
            r.p[0] = m[12]; r.p[1] = m[13]; r.p[2] = m[14]; r.t = now;
            if (last && now - last->t < 0.5) {
                float dt = (float)(now - last->t);
                r.v[0] = (r.p[0] - last->p[0]) / dt; r.v[1] = (r.p[2] - last->p[2]) / dt;
                float vy = (r.p[1] - last->p[1]) / dt;
                r.speed = sqrtf(r.v[0] * r.v[0] + r.v[1] * r.v[1]);
                if (r.speed > 90 || fabsf(vy) > 30) r.speed = 0;
            }
            g_snRecSerial = (g_snRecSerial + 1) & 0x3FFFFF;
            if (!g_snRecSerial) g_snRecSerial = 1;
            r.serial = g_snRecSerial;
            g_snRec[g_snRecHead] = r;
            g_snRecHead = (g_snRecHead + 1) % kSnRecN;
            if (g_snRecN < kSnRecN) ++g_snRecN;
        }
    }
    for (int i = 0; i < kSnRecN; ++i) {
        float* a = k + i * 8;
        if (i >= g_snRecN) { memset(a, 0, 32); continue; }
        const SnRec& r = g_snRec[(g_snRecHead + kSnRecN - 1 - i) % kSnRecN];
        float age = (float)(now - r.t);
        a[0] = r.p[0]; a[1] = r.p[1]; a[2] = r.p[2]; a[3] = r.speed;
        a[4] = r.v[0]; a[5] = r.v[1]; a[6] = age; a[7] = age < 4.0f ? (float)r.serial : 0.0f;
    }
}

// dev.22: the leaves' drift (the user: "the leaves rush about": each leaf's way summed again every frame by steps that
// moved with its age): one way for them all, summed here once, a step each 0.5 s: the game's wind's way (none: a fixed
// one), turning slowly to and fro (~50 s and ~23 s), at the wind's speed (0.8 m/s at least, a little more and less over
// ~31 s). Its last 24 s into SD: the place at each step relative to the newest (2 a row), the velocity now, the newest
// step's time
static const int kSnDriftN = 48;
static double g_snDrift[kSnDriftN][2];
static int g_snDriftK = -1;   // (the newest step: the clock / 0.5)
static float g_snDriftV[2];
static void SnDriftVel(double t, float* v)
{
    float wx = g_wind[0], wz = g_wind[2], ws = sqrtf(wx * wx + wz * wz);
    float a = ws > 0.3f ? atan2f(wz, wx) : 0.6f;
    a += 0.6f * sinf(6.2832f * (float)(t / 50)) + 0.3f * sinf(6.2832f * (float)(t / 23) + 1.3f);
    float sp = (ws * 0.8f > 0.8f ? ws * 0.8f : 0.8f) * (0.8f + 0.2f * sinf(6.2832f * (float)(t / 31)));
    v[0] = cosf(a) * sp; v[1] = sinf(a) * sp;
}
static void SeasonDrift(float* sd, float clock)
{
    int k = (int)floorf(clock / 0.5f);
    if (g_snDriftK < 0 || k < g_snDriftK || k - g_snDriftK > kSnDriftN) {   // (first, or after a long pause: anew)
        memset(g_snDrift, 0, sizeof(g_snDrift));
        g_snDriftK = k;
        SnDriftVel(k * 0.5, g_snDriftV);
    }
    while (g_snDriftK < k) {
        const double* a = g_snDrift[g_snDriftK % kSnDriftN];
        double* b = g_snDrift[(g_snDriftK + 1) % kSnDriftN];
        b[0] = a[0] + g_snDriftV[0] * 0.5; b[1] = a[1] + g_snDriftV[1] * 0.5;
        ++g_snDriftK;
        SnDriftVel(g_snDriftK * 0.5, g_snDriftV);
    }
    const double* nw = g_snDrift[g_snDriftK % kSnDriftN];
    for (int j = 0; j < kSnDriftN; ++j) {
        const double* a = g_snDrift[((g_snDriftK - (kSnDriftN - 1) + j) % kSnDriftN + kSnDriftN) % kSnDriftN];
        sd[j * 2] = (float)(a[0] - nw[0]); sd[j * 2 + 1] = (float)(a[1] - nw[1]);
    }
    sd[96] = g_snDriftV[0]; sd[97] = g_snDriftV[1]; sd[98] = g_snDriftK * 0.5f; sd[99] = g_p[P_AUT_UNDER].v;   // (w: dev.22b)
}

// before the game's main sun draw (the G-buffer done): the albedo changed by the season
static void SeasonPass(ID3D11DeviceContext* ctx, const DrawCall& d, SunInfo* s)
{
    if (g_snFrame == g_frame + 1) return;
    g_snFrame = g_frame + 1;
    ++g_snLeafFrames;
    if (g_frame - g_snLog >= 1200) {
        g_snLog = g_frame;
        Log("season: autumn on, the leaves: %.1f draws a frame marked; the trees' map %s, the swept map %s", g_snLeafFrames ? (float)g_snLeafDraws / g_snLeafFrames : 0.0f,
            g_snCanCur >= 0 ? "made" : "not made", g_snSwCur >= 0 ? "made" : "not made");
        g_snLeafDraws = g_snLeafFrames = 0;
    }
    if (!g_psSeason || !SeasonInit() || !g_air.diffuse || !g_air.depth || !s) return;
    ID3D11Resource* r = 0;
    g_air.diffuse->GetResource(&r);
    if (!r) return;
    D3D11_SHADER_RESOURCE_VIEW_DESC sd;
    g_air.diffuse->GetDesc(&sd);
    if (r != g_snAlbRes || !g_snAlbRtv || !g_snAlbCopy) {
        if (g_snAlbRtv) g_snAlbRtv->Release();
        if (g_snAlbCopySrv) g_snAlbCopySrv->Release();
        if (g_snAlbCopy) g_snAlbCopy->Release();
        g_snAlbRtv = 0; g_snAlbCopySrv = 0; g_snAlbCopy = 0; g_snAlbRes = r;
        D3D11_RENDER_TARGET_VIEW_DESC rd = {};
        rd.Format = sd.Format; rd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        D3D11_TEXTURE2D_DESC td = {};
        ((ID3D11Texture2D*)r)->GetDesc(&td);
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE; td.Usage = D3D11_USAGE_DEFAULT; td.CPUAccessFlags = 0; td.MiscFlags = 0; td.MipLevels = 1;
        D3D11_SHADER_RESOURCE_VIEW_DESC cd = {};
        cd.Format = sd.Format; cd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; cd.Texture2D.MipLevels = 1;
        if (FAILED(g_dev->CreateRenderTargetView(r, &rd, &g_snAlbRtv)) || FAILED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_snAlbCopy)) ||
            FAILED(g_dev->CreateShaderResourceView(g_snAlbCopy, &cd, &g_snAlbCopySrv))) {
            if (g_snAlbRtv) g_snAlbRtv->Release();
            if (g_snAlbCopySrv) g_snAlbCopySrv->Release();
            if (g_snAlbCopy) g_snAlbCopy->Release();
            g_snAlbRtv = 0; g_snAlbCopySrv = 0; g_snAlbCopy = 0;
            Log("season: no view on the albedo / no copy (format %d, %ux%u)", (int)sd.Format, td.Width, td.Height);
        } else Log("season: on the albedo (format %d, %ux%u)", (int)sd.Format, td.Width, td.Height);
    }
    if (!g_snAlbRtv) { r->Release(); return; }
    ctx->CopyResource(g_snAlbCopy, r);
    r->Release();
    UINT W = g_snLeafW, H = g_snLeafH;
    { D3D11_TEXTURE2D_DESC td = {}; g_snAlbCopy->GetDesc(&td); W = td.Width; H = td.Height; }
    // dev.20: the cover's target (the frame's size), a view on the normal buffer (its alpha 8 bits at least)
    if (W != g_snCoverW || H != g_snCoverH || !g_snCover.t) {
        FreeRT(g_snCover);
        g_snCoverW = g_snCoverH = 0;
        if (MakeRT(g_snCover, W, H, DXGI_FORMAT_R8G8_UNORM, false)) { g_snCoverW = W; g_snCoverH = H; Log("season: the leaves' cover %ux%u", W, H); }
        else Log("season: no leaves' cover");
    }
    if (g_air.normal) {
        ID3D11Resource* nr = 0;
        g_air.normal->GetResource(&nr);
        if (nr && nr != g_snNrmRes) {
            if (g_snNrmRtv) g_snNrmRtv->Release();
            g_snNrmRtv = 0; g_snNrmRes = nr;
            D3D11_SHADER_RESOURCE_VIEW_DESC nd;
            g_air.normal->GetDesc(&nd);
            bool a8 = nd.Format == DXGI_FORMAT_R8G8B8A8_UNORM || nd.Format == DXGI_FORMAT_B8G8R8A8_UNORM || nd.Format == DXGI_FORMAT_R16G16B16A16_FLOAT ||
                      nd.Format == DXGI_FORMAT_R16G16B16A16_UNORM;
            D3D11_RENDER_TARGET_VIEW_DESC rd = {};
            rd.Format = nd.Format; rd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            if (!a8 || FAILED(g_dev->CreateRenderTargetView(nr, &rd, &g_snNrmRtv))) { g_snNrmRtv = 0; Log("season: the leaves' normal and gloss not written (the normal buffer's format %d)", (int)nd.Format); }
            else Log("season: the leaves' normal and gloss into the normal buffer (format %d)", (int)nd.Format);
        }
        if (nr) nr->Release();
    }
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    double now = g_qpf.QuadPart ? (double)q.QuadPart / g_qpf.QuadPart : 0;
    if (g_snT0 == 0) g_snT0 = now;
    float clock = (float)(now - g_snT0) + 200;   // (dev.23d: + 200, was 10: the ruts' older times stay above 0)
    float c[116 * 4] = {};   // (2.2.0-dev.376: + SN9; dev.377: + SN10)
    c[0] = 1.0f; c[1] = g_p[P_AUT_LEAVES].v; c[2] = g_p[P_AUT_LEAVES + 1].v; c[3] = g_p[P_AUT_LEAVES + 2].v;
    c[4] = g_p[P_AUT_LEAVES + 3].v; c[5] = g_p[P_AUT_LEAVES + 4].v; c[6] = g_p[P_AUT_AWAY].v; c[7] = (float)s->oView;
    c[8] = (float)W; c[9] = (float)H; c[10] = g_p[P_AUT_FALL].v; c[11] = g_p[P_AUT_KICK].v;
    c[12] = g_snCanCorner[0]; c[13] = g_snCanCorner[1]; c[14] = 1 / kSnCanExt; c[15] = g_snCanCur >= 0 ? 1.0f : 0.0f;
    c[16] = clock; c[17] = (float)kSnRecN; c[18] = g_p[P_AUT_WHIRL].v; c[19] = (float)kSnFall;
    SeasonRecords(c + 24, now);
    SeasonDrift(c + 86 * 4, clock);
    c[111 * 4] = g_p[P_AUT_DEBUG].v;   // (SN6.x: dev.22c)
    c[111 * 4 + 1] = g_p[P_AUT_RANGE].v;   // (SN6.y: dev.22g)
    c[112 * 4 + 3] = g_p[P_AUT_DETAIL].v;   // (SN7.w: dev.23e, the leaves' detail how far)
    // dev.23: winter (Season 2): the snow (SN6.z, w; SN7); the leaves: few left on the ground, none falling, thrown up or
    // in whirls
    if (SeasonWinter()) {
        c[111 * 4 + 2] = 1; c[111 * 4 + 3] = g_p[P_WIN_SNOW].v;
        c[112 * 4] = g_p[P_WIN_SNOW + 1].v; c[112 * 4 + 1] = g_p[P_WIN_SNOW + 2].v; c[112 * 4 + 2] = g_p[P_WIN_SNOW + 3].v * WxSnowK();   // (2.2.0-dev.375: x the weather's snowfall)
        c[4] = 0; c[10] = 0; c[11] = 0; c[18] = 0;   // (dev.23b: no fallen leaves at all, the user)
    }
    // 2.2.0-dev.200: spring (Season 3): the autumn's machinery with the spring's settings (SN0.yzw, SN1.x, SN2.z), SN8
    if (SeasonSpring()) {
        c[1] = g_p[527].v; c[2] = g_p[528].v; c[3] = 1.0f; c[4] = g_p[530].v; c[10] = g_p[531].v;
        c[113 * 4] = 1; c[113 * 4 + 1] = g_p[532].v; c[113 * 4 + 2] = g_p[529].v;
    }
    SeasonSweep(ctx, clock);   // (before the records' map below: this frame's stamp in)
    SnowMeshSeasonCb(c + 114 * 4);   // 2.2.0-dev.376 (SN9; dev.377: + SN10, the far map): the snow map's place (snowmesh.inc)
    c[20] = g_snSwCorner[0]; c[21] = g_snSwCorner[1]; c[22] = 1 / kSnSwExt; c[23] = g_snSwCur >= 0 ? 1.0f : 0.0f;
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ctx->Map(g_snCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, c, sizeof(c)); ctx->Unmap(g_snCb, 0); g_snCbFrame = g_frame + 1; }
    ID3D11RenderTargetView* rtv[8] = {};
    ID3D11DepthStencilView* dsv = 0;
    ctx->OMGetRenderTargets(8, rtv, &dsv);
    // the game's own textures for its sun draw (the albedo among them: binding it as our target unbinds it there; not
    // put back, the sun draw read nothing every other frame: the screen flickered, dev.18), and our slots
    ID3D11ShaderResourceView* gameSrv[32] = {};
    ctx->PSGetShaderResources(0, 32, gameSrv);
    ID3D11ShaderResourceView* saved[5] = {};
    ctx->PSGetShaderResources(122, 5, saved);
    ID3D11ShaderResourceView* savedCan[2] = {};
    ctx->PSGetShaderResources(118, 2, savedCan);
    ID3D11ShaderResourceView* savedW = 0;
    ctx->PSGetShaderResources(91, 1, &savedW);
    ID3D11Buffer* sCb = 0; ctx->PSGetConstantBuffers(4, 1, &sCb);
    ID3D11PixelShader* sPs = 0; ctx->PSGetShader(&sPs, 0, 0);
    ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
    ID3D11BlendState* sBl = 0; FLOAT bf[4]; UINT bm; ctx->OMGetBlendState(&sBl, bf, &bm);
    RainBind(ctx);   // (the cars' boxes: none on them)
    ID3D11ShaderResourceView* savedPm = 0; ctx->PSGetShaderResources(93, 1, &savedPm);   // dev.58l: the cars' paint (water.inc)
    { ID3D11ShaderResourceView* pm = g_paintSrv && g_paintFrame == g_frame + 1 ? g_paintSrv : 0; ctx->PSSetShaderResources(93, 1, &pm); }
    if (g_snCover.rtv) { float z[4] = {}; ctx->ClearRenderTargetView(g_snCover.rtv, z); }   // (none left from the last frame)
    ID3D11RenderTargetView* out[3] = { g_snAlbRtv, g_snCover.rtv, g_snNrmRtv };
    OmSet(ctx, 3, out, 0);
    bool leafOk = g_snLeaf.srv && g_snLeafFrame == g_frame + 1;
    bool grassOk = g_grassMask.srv && g_grassMaskFrame == g_frame + 1;
    ID3D11ShaderResourceView* in[5] = { g_snAlbCopySrv, g_air.depth, g_air.spec, leafOk ? g_snLeaf.srv : 0, grassOk ? g_grassMask.srv : 0 };
    ctx->PSSetShaderResources(122, 5, in);
    ID3D11ShaderResourceView* maps[2] = { g_snSwCur >= 0 ? g_snSw[g_snSwCur].srv : 0, g_snCanCur >= 0 ? g_snCan[g_snCanCur].srv : 0 };
    ctx->PSSetShaderResources(118, 2, maps);
    ID3D11ShaderResourceView* savedMsh = 0, *savedMshF = 0; ctx->PSGetShaderResources(49, 1, &savedMsh); ctx->PSGetShaderResources(50, 1, &savedMshF);   // 2.2.0-dev.376: the snow map (t49)
    { ID3D11ShaderResourceView* ms[2] = { SnowMeshMapSrv(0), SnowMeshMapSrv(1) }; ctx->PSSetShaderResources(49, 2, ms); }   // (dev.377: + t50 the far one)
    // dev.22: the river as the last frame saw it (water.inc: its target cleared at this frame's first river draw, later)
    bool wOk = g_waterSrv && (g_waterFrame == g_frame || g_waterFrame == g_frame + 1);
    ID3D11ShaderResourceView* wv = wOk ? g_waterSrv : 0;
    ctx->PSSetShaderResources(91, 1, &wv);
    ctx->PSSetConstantBuffers(4, 1, &g_snCb);
    ctx->OMSetDepthStencilState(g_snDsOff, 0);
    static const FLOAT leafGloss[4] = { 0.65f, 0.65f, 0.65f, 0.65f };   // (the normal buffer's alpha under a leaf: its gloss code)
    ctx->OMSetBlendState(g_snBlend, leafGloss, 0xffffffff);
    oPSSetShader(ctx, g_psSeason, 0, 0);
    Replay(ctx, d);
    if (g_snCover.t) g_snCoverFrame = g_frame + 1;
    ID3D11ShaderResourceView* none[5] = {};
    ctx->PSSetShaderResources(122, 5, none);
    ctx->PSSetShaderResources(122, 5, saved);
    for (int k = 0; k < 5; ++k) if (saved[k]) saved[k]->Release();
    ctx->PSSetShaderResources(118, 2, savedCan);
    for (int k = 0; k < 2; ++k) if (savedCan[k]) savedCan[k]->Release();
    ctx->PSSetShaderResources(91, 1, &savedW);
    if (savedW) savedW->Release();
    ctx->PSSetShaderResources(49, 1, &savedMsh); ctx->PSSetShaderResources(50, 1, &savedMshF);
    if (savedMsh) savedMsh->Release();
    if (savedMshF) savedMshF->Release();
    ctx->PSSetShaderResources(93, 1, &savedPm);
    if (savedPm) savedPm->Release();
    ctx->PSSetConstantBuffers(4, 1, &sCb);
    if (sCb) sCb->Release();
    oPSSetShader(ctx, sPs, 0, 0);
    ctx->OMSetDepthStencilState(sDs, sRef);
    ctx->OMSetBlendState(sBl, bf, bm);
    OmSet(ctx, 8, rtv, dsv);
    ctx->PSSetShaderResources(0, 32, gameSrv);
    for (int k = 0; k < 32; ++k) if (gameSrv[k]) gameSrv[k]->Release();
    ID3D11ShaderResourceView* lc = SeasonCoverSrv();   // (for our sun pass; the reflections' bind it themselves: GrassSoftBind)
    ctx->PSSetShaderResources(127, 1, &lc);
    IUnknown* rel[] = { sPs, sDs, sBl };
    for (int k = 0; k < 3; ++k) if (rel[k]) rel[k]->Release();
    for (int k = 0; k < 8; ++k) if (rtv[k]) rtv[k]->Release();
    if (dsv) dsv->Release();
}

// dev.21: the air pass, before the leaves in the air: the trees' map and the ground's leaves on it (this frame's camera)
static void SeasonMaps(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth)
{
    if (!SeasonOn() || g_snCbFrame != g_frame + 1) return;
    SeasonCanopy(ctx, cur, depth);
}

// dev.20: the leaves in the air (the air pass, after the rain; NewLook.hlsl's VS_Leaf, PS_Leaf): falling from the trees,
// thrown up by the player's car; dev.21: whirls. What is set beyond the air pass's own saving is put back
static void SeasonAirDraw(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth)
{
    if (!SeasonOn() || !g_vsLeaf || !g_psLeaf || !g_snCb || !g_snAirBlend || g_snCbFrame != g_frame + 1 || g_camFrame[cur] != g_frame + 1) return;
    bool win = SeasonWinter();
    bool spr = SeasonSpring();   // (2.2.0-dev.200: petals: the spring's amounts)
    float fallen = spr ? g_p[530].v : g_p[P_AUT_LEAVES + 3].v, falling = spr ? g_p[531].v : g_p[P_AUT_FALL].v;
    bool fall = win ? g_p[P_WIN_SNOW + 3].v * WxSnowK() > 0.001f : falling > 0 && g_snCanCur >= 0,
         kick = !win && g_p[P_AUT_KICK].v > 0 && fallen > 0 && g_snRecN > 0 && g_snSwCur >= 0,
         whirl = !win && g_p[P_AUT_WHIRL].v > 0 && fallen > 0 && g_snCanCur >= 0;
    if (!fall && !kick && !whirl) return;
    // save
    ID3D11Buffer* sVcb[2] = {}; ctx->VSGetConstantBuffers(4, 2, sVcb);
    ID3D11Buffer* sPcb = 0; ctx->PSGetConstantBuffers(4, 1, &sPcb);
    ID3D11ShaderResourceView* sVsrv[3] = {}; ctx->VSGetShaderResources(79, 1, &sVsrv[0]); ctx->VSGetShaderResources(118, 2, &sVsrv[1]);
    ID3D11SamplerState* sVsm = 0; ctx->VSGetSamplers(13, 1, &sVsm);
    ID3D11ShaderResourceView* sPsrv[4] = {}; ctx->PSGetShaderResources(67, 2, sPsrv); ctx->PSGetShaderResources(79, 1, &sPsrv[2]); ctx->PSGetShaderResources(17, 1, &sPsrv[3]);
    ID3D11SamplerState* sPsm[3] = {}; ctx->PSGetSamplers(11, 3, sPsm);
    ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
    ID3D11VertexShader* sVs = 0; ctx->VSGetShader(&sVs, 0, 0);
    ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
    // dev.22e: our sun's shadow maps for the leaves' shading (PS b7, s15, t57..t66; as the sun mask binds them)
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
    D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
    // ours
    RainBind(ctx);   // b13, t51 (the pixel stage: the rain map's top: a leaf under a crown or a roof shaded)
    ID3D11Buffer* vcb[2] = { g_snCb, g_cb };
    ctx->VSSetConstantBuffers(4, 2, vcb);
    ctx->PSSetConstantBuffers(4, 1, &g_snCb);
    ctx->VSSetShaderResources(79, 1, &g_camRec[cur].srv);
    ID3D11ShaderResourceView* maps[2] = { g_snSwCur >= 0 ? g_snSw[g_snSwCur].srv : 0, g_snCanCur >= 0 ? g_snCan[g_snCanCur].srv : 0 };
    ctx->VSSetShaderResources(118, 2, maps);
    ctx->VSSetSamplers(13, 1, &g_sText);
    ctx->PSSetShaderResources(79, 1, &g_camRec[cur].srv);
    ctx->PSSetShaderResources(17, 1, &depth);
    // 2.2.0-dev.85: the lamps' light (t35) for the leaves at night (the glow, t41, still bound from the air pass)
    ID3D11ShaderResourceView* s35 = 0; ctx->PSGetShaderResources(35, 1, &s35);
    { ID3D11ShaderResourceView* l = g_lampLFrame == g_frame + 1 ? g_lampLT.srv : 0; ctx->PSSetShaderResources(35, 1, &l); }
    ID3D11ShaderResourceView* sky[2] = { g_panoSrv[g_panoLast], g_probeSrv };
    ctx->PSSetShaderResources(67, 2, sky);
    ID3D11SamplerState* smp[3] = { g_sPoint, g_sWrap, g_sText };
    PsSmp(ctx, 11, 3, smp);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->OMSetBlendState(g_snAirBlend, 0, 0xffffffff);
    ctx->VSSetShader(g_vsLeaf, 0, 0);
    oPSSetShader(ctx, g_psLeaf, 0, 0);
    SplitSave ss;   // (the split view's right half)
    SplitBegin(ctx, ss, false);
    oDrawInstanced(ctx, 4, kSnFall + kSnRecN * kSnKickPer + kSnWhirls * kSnWhirlN, 0, 0);
    SplitEnd(ctx, ss);
    // back
    ctx->VSSetConstantBuffers(4, 2, sVcb); ctx->PSSetConstantBuffers(4, 1, &sPcb);
    ctx->VSSetShaderResources(79, 1, &sVsrv[0]); ctx->VSSetShaderResources(118, 2, &sVsrv[1]); ctx->VSSetSamplers(13, 1, &sVsm);
    ctx->PSSetShaderResources(35, 1, &s35); if (s35) s35->Release();
    ctx->PSSetShaderResources(67, 2, sPsrv); ctx->PSSetShaderResources(79, 1, &sPsrv[2]); ctx->PSSetShaderResources(17, 1, &sPsrv[3]);
    PsSmp(ctx, 11, 3, sPsm);
    ctx->PSSetConstantBuffers(7, 1, &sSsCb); if (sSsCb) sSsCb->Release();
    PsSmp(ctx, 15, 1, &sSsSm); if (sSsSm) sSsSm->Release();
    ctx->PSSetShaderResources(57, 10, sSs); for (int k = 0; k < 10; ++k) if (sSs[k]) sSs[k]->Release();
    ctx->OMSetBlendState(sBl, sBf, sBm);
    ctx->VSSetShader(sVs, 0, 0); ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop);
    IUnknown* rel[] = { sVcb[0], sVcb[1], sPcb, sVsrv[0], sVsrv[1], sVsrv[2], sVsm, sPsrv[0], sPsrv[1], sPsrv[2], sPsrv[3], sPsm[0], sPsm[1], sPsm[2], sBl, sVs, sIl };
    for (int k = 0; k < (int)(sizeof(rel) / sizeof(rel[0])); ++k) if (rel[k]) rel[k]->Release();
}
