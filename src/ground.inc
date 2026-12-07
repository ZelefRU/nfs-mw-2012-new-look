// 2.2.0-dev.279 (PuddleLowGround): the ground's heights from above, kept over the frames, and the low ground from them.
// dev.14-278 found the low ground on the screen, from this frame's depth alone: what a passing car hid (the ground
// round a puddle) was not known that frame and the puddle went (the user, dev.278: "why not as the ordinary ones?").
// Now:
//  1) the scatter: every 4th pixel each way (the corner turning over 16 frames) of the ground seen facing up (the
//     G-buffer's normal y > 0.8; not a car: the car mask, t120) puts its height into this frame's map (512^2 of 0.25 m
//     round the camera, 128 m; dev.282: the mean of the points a texel got: ADD blend of sum, count);
//  2) the keep: the last kept map (moved with the corner) and this frame's: a texel seen now lower by 12 cm+ takes it
//     (a thing had stood there), higher by 15 cm+ keeps the old (a thing on it now), else the mean of all its points
//     so far (up to 64: it settles; dev.279: a quarter of the way to each frame's lowest point: it breathed);
//     not seen now: kept as it was. The ground does not move: what a car hides now was seen before;
//  3) the basin map (256^2 of 0.5 m + a column: its place): a texel's ground (its 2 x 2 fine texels) and the mean of
//     the ground round it within 2.5 m (48 samples on a golden-angle spiral, even over the disc; a sample 8-25 cm off
//     fading out: a kerb ~0.7, a wall, a bin's lid none), and how much of it was seen. The shaders (LowGroundMap,
//     NewLook.hlsl) take that mean bilinearly against their pixel's own height: below it = the low ground.
// A disc's mean of a plane is its centre's: slopes give nothing; no fixed directions: no bands at a kerb.
static const UINT kGhSize = 512, kGbSize = 256;
static const float kGhExt = 128.0f;
static HalfRT g_ghCur, g_gh[2], g_gbMap;
static int g_ghState;            // 0 not tried, 1 ready, 2 failed
static int g_ghKept = -1;        // which of g_gh holds the kept map (-1 none)
static float g_ghCorner[2];      // its corner
static unsigned g_gbFrame;       // frame + 1 the basin map was made
static bool g_ghMinBlend;
static ID3D11VertexShader *g_vsGhScatter, *g_vsGhFull;
static ID3D11PixelShader *g_psGhScatter, *g_psGhKeep, *g_psGhBasin;
static ID3D11Buffer* g_ghCb;
static ID3D11BlendState* g_ghMinBl;

static const char* kGroundSrc = R"HLSL(
cbuffer GhF : register(b0) { float4 R0, R1, R2, ZW, I0, I1, I2, SC, MP, PH; };
// SC: the screen w, h, 1/w, 1/h; MP: the map's corner x, z, 1 / extent, texels; PH: the scatter's corner x, y (pixels),
// the last kept map's offset from this one's x, z (texels)
Texture2D<float> tDepth : register(t0);
Texture2D tG0 : register(t1);
Texture2D<float> tCarM : register(t2);
struct SO { float4 pos : SV_Position; float h : TEXCOORD0; };
SO vsScatter(uint id : SV_VertexID)
{
    SO o;
    o.pos = float4(-2, -2, 0.5, 1); o.h = 0;
    uint w4 = ((uint)SC.x + 3) >> 2;
    int2 px = int2(id % w4, id / w4) * 4 + int2(PH.xy);
    if (any(px >= (int2)SC.xy)) return o;
    float z = tDepth.Load(int3(px, 0));
    if (z >= 0.99999 || z <= 0) return o;
    if (tG0.Load(int3(px, 0)).y * 2 - 1 < 0.8) return o;   // facing up only (roads, paving; not a wall, a car's side)
    if (tCarM.Load(int3(px, 0)) > 0) return o;              // not a car (their roofs, bonnets)
    float2 ndc = (px + 0.5) * SC.zw * float2(2, -2) + float2(-1, 1);
    float d = (ZW.y - z * ZW.w) / (z * ZW.z - ZW.x);
    float wc = d * ZW.z + ZW.w;
    float3 b = float3(ndc.x * wc - R0.w, ndc.y * wc - R1.w, d - R2.w);
    float3 p = float3(dot(I0.xyz, b), dot(I1.xyz, b), dot(I2.xyz, b));
    float2 uv = (p.xz - MP.xy) * MP.z;
    if (any(uv <= 0) || any(uv >= 1)) return o;
    o.pos = float4(uv.x * 2 - 1, 1 - uv.y * 2, 0.5, 1);
    o.h = p.y;
    return o;
}
// (2.2.0-dev.282: the sum and the count (ADD blend): a texel's mean this frame; dev.279 kept the lowest point: each
// frame another quarter of the pixels (the corner turning) fell in it, its lowest one moved by the depth's noise, the
// kept height followed it a quarter of the way: the low ground breathed, wetter and drier in the same places, the user)
float2 psScatter(SO i) : SV_Target { return float2(i.h, 1); }
float4 vsFull(uint id : SV_VertexID) : SV_Position
{
    float2 t = float2((id << 1) & 2, id & 2);
    return float4(t * float2(2, -2) + float2(-1, 1), 0.5, 1);
}
Texture2D<float2> tCur : register(t0);
Texture2D<float2> tPrev : register(t1);
// x the ground's height, y its weight: the points it is the mean of, up to 64 (0 never seen). (2.2.0-dev.282: a true
// mean over the frames, settling: the noise falls as the points add up, then it holds; dev.279 went a quarter of the
// way to each frame's lowest point: it never settled)
float2 psKeep(float4 pos : SV_Position) : SV_Target
{
    float2 cn = tCur.Load(int3(pos.xy, 0));
    int2 q = int2(pos.xy) + int2(PH.zw);
    float2 pv = any(q < 0) || any(q >= (int)MP.w) ? 0 : tPrev.Load(int3(q, 0));
    if (cn.y < 0.5) return pv;                              // not seen now: as it was
    float c = cn.x / cn.y;
    if (pv.y <= 0) return float2(c, min(cn.y, 4));          // seen for the first time
    if (c < pv.x - 0.12) return float2(c, min(cn.y, 4));    // lower: a thing had stood there
    if (c > pv.x + 0.15) return pv;                         // higher: a thing on it now
    float w = pv.y + cn.y;
    return float2((pv.x * pv.y + c * cn.y) / w, min(w, 64));
}
Texture2D<float2> tH : register(t0);
// x the mean of the ground within 2.5 m, y the share of it known, z the texel's own ground, w 1 (0: nothing known);
// the last column's first texel: the place (the corner x, z, 1 / extent, 1)
float4 psBasin(float4 pos : SV_Position) : SV_Target
{
    int2 t = int2(pos.xy);
    if (t.x >= (int)MP.w / 2) return t.y == 0 ? float4(MP.xy, MP.z, 1) : 0;
    float h0 = 0, n0 = 0;
    [unroll] for (int k = 0; k < 4; ++k) {
        float2 v = tH.Load(int3(t * 2 + int2(k & 1, k >> 1), 0));
        if (v.y > 0) { h0 += v.x; n0 += 1; }
    }
    if (n0 < 1) return 0;
    h0 /= n0;
    float2 c = t * 2 + 1.0;
    float s = 0, ws = 0;
    [loop] for (int j = 0; j < 48; ++j) {
        float r = sqrt((j + 0.5) / 48) * 10.0;   // (fine texels: 2.5 m)
        float sa, ca;
        sincos(j * 2.3999632, sa, ca);
        float2 v = tH.Load(int3(int2(floor(c + r * float2(ca, sa))), 0));   // (outside: 0, not known)
        float dh = v.x - h0;
        float w = v.y > 0 ? 1 - smoothstep(0.08, 0.25, abs(dh)) : 0;
        s += dh * w; ws += w;
    }
    return float4(h0 + (ws > 0 ? s / ws : 0), ws / 48, h0, 1);
}
)HLSL";

static bool GroundEnsure()
{
    if (g_ghState) return g_ghState == 1;
    g_ghState = 2;
    struct { const char* entry; const char* prof; } sh[5] = { { "vsScatter", "vs_4_0" }, { "psScatter", "ps_4_0" }, { "vsFull", "vs_4_0" }, { "psKeep", "ps_4_0" }, { "psBasin", "ps_4_0" } };
    for (int k = 0; k < 5; ++k) {
        ID3DBlob *code = 0, *err = 0;
        if (FAILED(g_compile(kGroundSrc, strlen(kGroundSrc), "ground", 0, 0, sh[k].entry, sh[k].prof, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
            Log("ground map: %s did not compile: %s", sh[k].entry, err ? (const char*)err->GetBufferPointer() : "?");
            if (err) err->Release();
            return false;
        }
        const void* c = code->GetBufferPointer();
        SIZE_T n = code->GetBufferSize();
        if (k == 0) g_dev->CreateVertexShader(c, n, 0, &g_vsGhScatter);
        if (k == 1) g_dev->CreatePixelShader(c, n, 0, &g_psGhScatter);
        if (k == 2) g_dev->CreateVertexShader(c, n, 0, &g_vsGhFull);
        if (k == 3) g_dev->CreatePixelShader(c, n, 0, &g_psGhKeep);
        if (k == 4) g_dev->CreatePixelShader(c, n, 0, &g_psGhBasin);
        code->Release();
    }
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 10 * 16; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    NlBuf(__FILE__, __LINE__, &bd, 0, &g_ghCb);
    UINT fs = 0;
    g_ghMinBlend = SUCCEEDED(g_dev->CheckFormatSupport(DXGI_FORMAT_R32G32_FLOAT, &fs)) && (fs & D3D11_FORMAT_SUPPORT_BLENDABLE);
    if (g_ghMinBlend) {   // (2.2.0-dev.282: ADD: the sum and the count; was MIN)
        D3D11_BLEND_DESC b = {};
        b.RenderTarget[0].BlendEnable = TRUE;
        b.RenderTarget[0].SrcBlend = b.RenderTarget[0].DestBlend = D3D11_BLEND_ONE; b.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        b.RenderTarget[0].SrcBlendAlpha = b.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; b.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        b.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        g_dev->CreateBlendState(&b, &g_ghMinBl);
    }
    bool ok = MakeRT(g_ghCur, kGhSize, kGhSize, DXGI_FORMAT_R32G32_FLOAT, false) && MakeRT(g_gh[0], kGhSize, kGhSize, DXGI_FORMAT_R32G32_FLOAT, false) &&
              MakeRT(g_gh[1], kGhSize, kGhSize, DXGI_FORMAT_R32G32_FLOAT, false) && MakeRT(g_gbMap, kGbSize + 1, kGbSize, DXGI_FORMAT_R32G32B32A32_FLOAT, false);
    if (!ok || !g_vsGhScatter || !g_psGhScatter || !g_vsGhFull || !g_psGhKeep || !g_psGhBasin || !g_ghCb) {
        Log("ground map: not made");
        FreeRT(g_ghCur); FreeRT(g_gh[0]); FreeRT(g_gh[1]); FreeRT(g_gbMap);
        return false;
    }
    Log("ground map ready (%u^2 of %.2f m; the low ground %u^2; a frame's points: %s)", kGhSize, kGhExt / kGhSize, kGbSize, g_ghMinBlend ? "the mean (ADD blend)" : "the last point (no float blend)");
    g_ghState = 1;
    return true;
}

static bool GroundOn() { return g_enabled && g_p[P_PUD_LOW].v > 0 && g_p[P_SSR + 1].v > 0 && !(WET_DBG & 64); }   // (2.2.0-dev.404: WetDebug 64)

// from GrassDraw (grass.inc) after the lawns' map: cb its view (GrassView: R0..ZW, I0..I2, SC set; the camera at 36),
// the depth and the G-buffer's normal target; its state is put back by GrassDraw
static void GroundMapDraw(ID3D11DeviceContext* ctx, const float* gcb, ID3D11ShaderResourceView* depth, ID3D11ShaderResourceView* g0)
{
    if (!(GroundOn() || SnowMeshOn()) || !depth || !g0 || !GroundEnsure()) return;   // (2.2.0-dev.376: the snow's mesh needs it too)
    float cb[40] = {};
    memcpy(cb, gcb, 32 * sizeof(float));
    const float* cam = gcb + 36;
    const float tex = kGhExt / kGhSize;
    cb[32] = floorf((cam[0] - kGhExt * 0.5f) / (tex * 16)) * tex * 16; cb[33] = floorf((cam[2] - kGhExt * 0.5f) / (tex * 16)) * tex * 16;
    cb[34] = 1 / kGhExt; cb[35] = (float)kGhSize;
    cb[36] = (float)(g_frame & 3); cb[37] = (float)((g_frame >> 2) & 3);
    cb[38] = cb[39] = 1e5f;
    if (g_ghKept >= 0) {
        float ox = floorf((cb[32] - g_ghCorner[0]) / tex + 0.5f), oz = floorf((cb[33] - g_ghCorner[1]) / tex + 0.5f);
        if (fabsf(ox) < kGhSize && fabsf(oz) < kGhSize) { cb[38] = ox; cb[39] = oz; }
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_ghCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, cb, sizeof(cb));
    ctx->Unmap(g_ghCb, 0);
    static ID3D11ShaderResourceView* const nul[3] = {};
    // (2.2.0-dev.280: the constants at b0 put back after: the blades drawn next read the grass's there; dev.279 left
    // ours: no grass with the map on, the user)
    ID3D11Buffer *sVcb = 0, *sPcb = 0;
    ctx->VSGetConstantBuffers(0, 1, &sVcb); ctx->PSGetConstantBuffers(0, 1, &sPcb);
    // 1) this frame's ground seen
    float zero4[4] = {};
    ctx->ClearRenderTargetView(g_ghCur.rtv, zero4);
    OmSet(ctx, 1, &g_ghCur.rtv, 0);
    D3D11_VIEWPORT mv = { 0, 0, (float)kGhSize, (float)kGhSize, 0, 1 };
    ctx->RSSetViewports(1, &mv);
    ctx->OMSetBlendState(g_ghMinBlend ? g_ghMinBl : 0, 0, 0xffffffff);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    ctx->GSSetShader(0, 0, 0);
    ctx->VSSetShader(g_vsGhScatter, 0, 0);
    oPSSetShader(ctx, g_psGhScatter, 0, 0);
    ctx->VSSetConstantBuffers(0, 1, &g_ghCb);
    ID3D11ShaderResourceView* carM = g_carMaskSrv && g_carMaskFrame == g_frame + 1 ? g_carMaskSrv : 0;
    ID3D11ShaderResourceView* si[3] = { depth, g0, carM };
    ctx->VSSetShaderResources(0, 3, si);
    D3D11_TEXTURE2D_DESC dd = {};
    { ID3D11Resource* r = 0; depth->GetResource(&r); if (r) { ((ID3D11Texture2D*)r)->GetDesc(&dd); r->Release(); } }
    oDraw(ctx, ((dd.Width + 3) / 4) * ((dd.Height + 3) / 4), 0);
    ctx->VSSetShaderResources(0, 3, nul);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    // 2) kept
    int nx = g_ghKept == 0 ? 1 : 0;
    OmSet(ctx, 1, &g_gh[nx].rtv, 0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(g_vsGhFull, 0, 0);
    oPSSetShader(ctx, g_psGhKeep, 0, 0);
    ctx->PSSetConstantBuffers(0, 1, &g_ghCb);
    ID3D11ShaderResourceView* ki[2] = { g_ghCur.srv, g_ghKept >= 0 ? g_gh[g_ghKept].srv : 0 };
    ctx->PSSetShaderResources(0, 2, ki);
    oDraw(ctx, 3, 0);
    ctx->PSSetShaderResources(0, 2, nul);
    g_ghKept = nx; g_ghCorner[0] = cb[32]; g_ghCorner[1] = cb[33];
    // 3) the low ground's map
    OmSet(ctx, 1, &g_gbMap.rtv, 0);
    D3D11_VIEWPORT bv = { 0, 0, (float)(kGbSize + 1), (float)kGbSize, 0, 1 };
    ctx->RSSetViewports(1, &bv);
    oPSSetShader(ctx, g_psGhBasin, 0, 0);
    ctx->PSSetShaderResources(0, 1, &g_gh[g_ghKept].srv);
    oDraw(ctx, 3, 0);
    ctx->PSSetShaderResources(0, 1, nul);
    OmSet(ctx, 0, 0, 0);
    ctx->VSSetConstantBuffers(0, 1, &sVcb); ctx->PSSetConstantBuffers(0, 1, &sPcb);
    if (sVcb) sVcb->Release();
    if (sPcb) sPcb->Release();
    g_gbFrame = g_frame + 1;
}

// for the rain's passes (GrassSoftBind, t44): this frame's or the last's (it carries its own place); none: the screen's
// way (NewLook.hlsl LowGround)
static ID3D11ShaderResourceView* GroundMapSrv()
{
    return GroundOn() && g_ghState == 1 && g_gbFrame && g_frame + 1 - g_gbFrame <= 2 ? g_gbMap.srv : 0;
}
