// ---- 1.98c: the river (our reflections on it) and the far backdrop (the mountains: lit by our sun)
// The river PS (SHADERS1: RiverFloor / Surf textures; forward, after our sun pass) reflects the car's cube x the sky cube
// only: no screen-space reflections, and it twitched with the car's cube (the user). After each of its draws in the main
// view the same draw again into our water target with our PS: the water's normal (its two normal-map layers, as the
// game's) and its distance (the VS's TEXCOORD5 = camera - point). PS_SSR / PS_SSRApply (NewLook.hlsl) read it (t91,
// P35): there it is standing water at that distance, a mirror with the game's ripples x WaterRipple.
// The backdrop PS (KlNote's "back": diffuse x (KeyLightColour x v3.w + ambient) + a cube's reflection, the fog's
// gradient): v3.w is the VS's N.L by the game's sun; drawn with our copy that takes it from our sun (its normal: v4).
static const char* kWaterSrc = R"HLSL(
struct WIn {
    float4 pos : SV_Position;
    float4 t0 : TEXCOORD0; float4 t1 : TEXCOORD1; float4 t2 : TEXCOORD2; float2 t3 : TEXCOORD3; float t6 : TEXCOORD6;
    float3 v : TEXCOORD5; float3 tx : TEXCOORD7; float3 ty : TEXCOORD8; float3 tz : TEXCOORD9;
};
Texture2D tWN : register(t5);
SamplerState sWN : register(s0);
float4 PS_WaterMask(WIn i) : SV_Target
{
    float3 a = tWN.Sample(sWN, i.t1.zw).xyz, b = tWN.Sample(sWN, i.t1.xy).xyz;
    float3 t = (lerp(b, a, 0.5) - 0.5) * 2;
    float3 n = normalize(t.x * i.tx + t.y * i.ty + t.z * i.tz);
    return float4(n * 0.5 + 0.5, length(i.v));
}
// 1.98c: the cars' paint (their PbrPaint PSs' draws into the G-buffer, drawn again here): where it is, for PS_SSR; its
// depth (PS_SSR takes it only where the frame's depth is the same: a car behind a wall drawn later stayed in it)
float4 PS_PaintMask(float4 pos : SV_Position) : SV_Target { return pos.z; }
float4 PS_PaintMaskP(float4 pos : SV_Position) : SV_Target { return -pos.z; }   // (the player's car's)
// the matte finishes: the player's paint in the G-buffer x the blend factor: its gloss (target 0's a) and the reflection
// the game put in (target 3, sqrt-coded)
struct GOut { float4 a : SV_Target0; float4 b : SV_Target1; float4 c : SV_Target2; float4 d : SV_Target3; };
GOut PS_PaintMatte(float4 pos : SV_Position) { GOut o; o.a = 0; o.b = 0; o.c = 0; o.d = 0; return o; }
// the finish's colour: the G-buffer's albedo (target 1, sqrt-coded) blended to it by a; where the paint PS's diffuse
// texture covers it (its a: the game lerps the paint colour to it) left alone
// PCc: rgb the colour (linear albedo), a how much; PCk: the finish (kind, strength, hue, saturation); PCb.x: brightness
cbuffer PC : register(b13) { float4 PCc, PCk, PCb; };
// (the paint PSs' inputs: TEXCOORD0 the view vector, TEXCOORD1 the surface's normal, TEXCOORD2.xy the diffuse texture's place)
struct PIn { float4 pos : SV_Position; float3 t0 : TEXCOORD0; float3 t1 : TEXCOORD1; float4 t2 : TEXCOORD2; };
Texture2D tPD : register(t0);
SamplerState sPD : register(s0);
float3 PHue(float h) { return saturate(abs(frac(h + float3(0, 2.0 / 3, 1.0 / 3)) * 6 - 3) - 1); }
float3 PTint(float3 c) { return lerp(dot(c, float3(0.2126, 0.7152, 0.0722)).xxx, c, PCk.w) * PCb.x; }
float3 PFinish(PIn i)
{
    float3 A = PCc.rgb;
    int kind = (int)(PCk.x + 0.5);
    float s = PCk.y, h = PCk.z;
    float a = 1 - saturate(abs(dot(normalize(i.t1), normalize(i.t0))));   // (0 face on, 1 at a glancing angle)
    if (kind == 2) {          // pearl: a pastel tint that turns with the angle, strongest half way
        float3 pc = lerp(1, PTint(PHue((h > 0.001 ? h : 0.92) + a * 0.45)), 0.45);
        A *= lerp(1, pc, s * (sin(a * 3.14159) * 0.6 + a * 0.2));
    } else if (kind == 3) {   // colour shift: round the colour wheel with the angle
        A = lerp(A, PTint(PHue((h > 0.001 ? h : 0.55) + a * 0.4)) * 0.8, s);
    } else if (kind == 4) {   // candy: deeper colour, darker at the edges
        float mx = max(A.r, max(A.g, A.b));
        A = lerp(A, A * (A / max(mx, 1e-3)) * lerp(1.0, 0.35, a), s);
    } else if (kind == 5) {   // chrome: a dark base (the mirror is the reflections)
        A = lerp(A, 0.02, s);
    } else if (kind == 8) {   // matte metallic: a soft bright edge
        A *= 1 + 0.25 * s * a * a;
    }
    return sqrt(saturate(A) * 0.96);   // (sqrt-coded as the game's, its Fresnel's 4 % off)
}
GOut PS_PaintColour(PIn i) { GOut o; o.a = 0; o.c = 0; o.d = 0; o.b = float4(PFinish(i), PCc.a * (1 - tPD.Sample(sPD, i.t2.xy).a));
    // 2.2.0-dev.296: the specular target too (the game's metallic paint: its own colour there: a black finish kept a red
    // highlight and sheen, the user's capture): the new colour's (linear x 0.35, at least the coat's 4 %), by the same a
    float3 A = o.b.rgb * o.b.rgb / 0.96;
    o.a = o.c = o.d = float4(max(A * 0.35, 0.04), o.b.a);
    return o; }
GOut PS_PaintColourN(PIn i) { GOut o; o.a = 0; o.c = 0; o.d = 0; o.b = float4(PFinish(i), PCc.a);
    float3 A = o.b.rgb * o.b.rgb / 0.96;
    o.a = o.c = o.d = float4(max(A * 0.35, 0.04), o.b.a);   // (2.2.0-dev.296: as above)
    return o; }

cbuffer BG : register(b0) { float3 KeyLightColour; float4 ScatteringColor, ScatteringSettings, SkyReflectionAverageColour, SkyReflectionAverageLight; };
cbuffer BO : register(b1) { float3 SunCoronaDirection; };
cbuffer BM : register(b2) { float reflection_amount; };
cbuffer BS : register(b12) { float4 BD0, BD1; };   // our sun: direction (light -> scene), on; 2.2.0-dev.195: BD1 x the deck (0..1),
                                                   // y the sun through it (SkyOvercastSun), z the sky light under it, w the extra fog under it
struct BIn { float4 pos : SV_Position; float4 t0 : TEXCOORD0; float3 t1 : TEXCOORD1; float4 t2 : TEXCOORD2; float3 t3 : TEXCOORD3; };
Texture2D tBD : register(t0);
TextureCube tBR : register(t1);
Texture1D tBG : register(t2);
SamplerState sBD : register(s0);
SamplerState sBR : register(s1);
SamplerState sBG : register(s2);
float4 PS_Backdrop(BIn i) : SV_Target
{
    float4 c = tBD.Sample(sBD, i.t0.xy);
    if (c.a - 0.003922 < 0) discard;
    float3 v = normalize(i.t1);
    float3 r = i.t3 * (2 * dot(v, i.t3)) - v;
    float k = ScatteringSettings.x * dot(-v, SunCoronaDirection) + 1;
    k = saturate(ScatteringSettings.y / (k * k));
    float4 rc = tBR.Sample(sBR, r);
    float3 refl = (rc.w * SkyReflectionAverageColour.xyz + rc.xyz * SkyReflectionAverageLight.xyz) * reflection_amount;
    float nl = BD0.w > 0.5 ? saturate(dot(normalize(i.t3), -BD0.xyz)) : saturate(i.t2.w);
    // 2.2.0-dev.195: under a thick cloud deck as the city (NewLook.hlsl): the sun through it only SkyOvercastSun's share, the
    // sky's light the deck's (FarDeckSky), its reflection greyer, and more of the fog's colour (FarDeckFog): the mountain
    // stayed lit as on a clear day against a storm (the user). The game's own fog as before on top
    float dk = BD1.x;
    float3 col = c.rgb * (KeyLightColour * nl * lerp(1, BD1.y, dk) + i.t2.xyz * lerp(1, BD1.z, dk)) + refl * (1 - 0.5 * dk);
    float fg = saturate(i.t0.z + (1 - saturate(i.t0.z)) * BD1.w * dk);
    col = lerp(col, tBG.Sample(sBG, i.t0.w).rgb, fg);
    return float4(col * c.a + k * saturate(i.t0.z) * (1 - dk) * ScatteringColor.rgb, c.a);
}
)HLSL";

static ID3D11PixelShader *g_waterMaskPS, *g_bdOursPS, *g_paintMaskPS, *g_paintMaskPPS, *g_paintMattePS, *g_paintColPS, *g_paintColNPS;
static ID3D11PixelShader* g_waterPS[8];
static volatile LONG g_waterPSN;
static ID3D11Texture2D* g_waterTex;
static ID3D11RenderTargetView* g_waterRtv;
static ID3D11DepthStencilState* g_waterDs;
static ID3D11Buffer* g_bdCb;
static unsigned g_waterDraws, g_bdDraws;
static bool g_waterTried;

// at creation (NameShader): the river's PSs
static void WaterNote(ID3D11PixelShader* ps, const char* name)
{
    if (!strstr(name, "RiverFloorTextureSampler")) return;
    LONG k = InterlockedIncrement(&g_waterPSN) - 1;
    if (k < 8) { g_waterPS[k] = ps; Log("water: the river's shader %p (our reflections on it)", ps); } else g_waterPSN = 8;
}

static void WaterCompile()
{
    if (g_waterTried || !g_compile || !g_dev) return;
    g_waterTried = true;
    const char* entry[7] = { "PS_WaterMask", "PS_Backdrop", "PS_PaintMask", "PS_PaintMaskP", "PS_PaintMatte", "PS_PaintColour", "PS_PaintColourN" };
    ID3D11PixelShader** out[7] = { &g_waterMaskPS, &g_bdOursPS, &g_paintMaskPS, &g_paintMaskPPS, &g_paintMattePS, &g_paintColPS, &g_paintColNPS };
    for (int e = 0; e < 7; ++e) {
        ID3DBlob *code = 0, *err = 0;
        if (SUCCEEDED(g_compile(kWaterSrc, strlen(kWaterSrc), "water", 0, 0, entry[e], "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err)))
            g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, out[e]);
        else Log("water shader %s: %s", entry[e], err ? (const char*)err->GetBufferPointer() : "failed");
        if (code) code->Release();
        if (err) err->Release();
    }
    D3D11_DEPTH_STENCIL_DESC dd = {};
    dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    g_dev->CreateDepthStencilState(&dd, &g_waterDs);
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 32; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;   // (dev.195: + BD1)
    NlBuf(__FILE__, __LINE__, &bd, 0, &g_bdCb);
}

// (2.2.0-dev.251: out of WaterAfterDraw: the late cut-outs use it too) our water target at the frame's size, cleared once a frame
static void WaterEnsure(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rt0)
{
    ID3D11RenderTargetView* rt[1] = { rt0 };
    UINT W = 0, H = 0;
    if (rt[0]) {
        ID3D11Resource* r = 0; rt[0]->GetResource(&r);
        ID3D11Texture2D* t = 0; if (r) { r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t); r->Release(); }
        if (t) { D3D11_TEXTURE2D_DESC td; t->GetDesc(&td); W = td.Width; H = td.Height; t->Release(); }
    }
    D3D11_TEXTURE2D_DESC wd = {};
    if (g_waterTex) g_waterTex->GetDesc(&wd);
    if (W && (wd.Width != W || wd.Height != H)) {
        if (g_waterSrv) g_waterSrv->Release();
        if (g_waterRtv) g_waterRtv->Release();
        if (g_waterTex) g_waterTex->Release();
        g_waterSrv = 0; g_waterRtv = 0; g_waterTex = 0;
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; td.SampleDesc.Count = 1;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_waterTex)) || FAILED(g_dev->CreateRenderTargetView(g_waterTex, 0, &g_waterRtv)) ||
            FAILED(g_dev->CreateShaderResourceView(g_waterTex, 0, &g_waterSrv))) {
            if (g_waterSrv) g_waterSrv->Release();
            if (g_waterRtv) g_waterRtv->Release();
            if (g_waterTex) g_waterTex->Release();
            g_waterSrv = 0; g_waterRtv = 0; g_waterTex = 0;
            Log("water: no %ux%u target", W, H);
        } else Log("water: a %ux%u target for the river's reflections", W, H);
    }
    if (g_waterRtv && g_waterFrame != g_frame + 1) {
        float zero[4] = { 0, 0, 0, 0 };
        ctx->ClearRenderTargetView(g_waterRtv, zero);
        g_waterFrame = g_frame + 1;
        if (g_frame % 900 == 0) Log("water (water.inc): %u river draws into our target (last 900 frames)", g_waterDraws), g_waterDraws = 0;
    }
}

// after a draw: a river's in the main view -> the same draw into our water target
static void WaterAfterDraw(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    if (!g_enabled || g_p[280].v <= 0 || g_p[P_SSR].v <= 0) return;
    void* ps = g_lastPS;
    LONG n = g_waterPSN;
    int i = 0;
    while (i < n && g_waterPS[i] != ps) ++i;
    if (i >= n || !MainTarget(ctx)) return;
    WaterCompile();
    if (!g_waterMaskPS || !g_waterDs) return;
    ID3D11RenderTargetView* rt[8] = {};
    ID3D11DepthStencilView* ds = 0;
    ctx->OMGetRenderTargets(8, rt, &ds);
    WaterEnsure(ctx, rt[0]);
    if (g_waterRtv && ds) {
        ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
        ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm = 0; ctx->OMGetBlendState(&sBl, sBf, &sBm);
        OmSet(ctx, 1, &g_waterRtv, ds);
        ctx->OMSetDepthStencilState(g_waterDs, 0);
        ctx->OMSetBlendState(0, 0, 0xffffffff);
        oPSSetShader(ctx, g_waterMaskPS, 0, 0);
        Replay(ctx, d);
        oPSSetShader(ctx, (ID3D11PixelShader*)ps, 0, 0);
        ctx->OMSetBlendState(sBl, sBf, sBm);
        ctx->OMSetDepthStencilState(sDs, sRef);
        if (sBl) sBl->Release();
        if (sDs) sDs->Release();
        OmSet(ctx, 8, rt, ds);
        ++g_waterDraws;
    }
    for (int k = 0; k < 8; ++k) if (rt[k]) rt[k]->Release();
    if (ds) ds->Release();
}

// before a draw: the backdrop's -> ours (lit by our sun)
static ID3D11Buffer* g_bdSavedCb;
static bool g_bdSwapped;
static void BdBefore(ID3D11DeviceContext* ctx)
{
    if (!g_enabled || g_p[282].v < 0.5f) return;   // (2.2.0-dev.195: without our sun too: the deck's part; was off then)
    void* ps = g_lastPS;
    LONG n = g_bdN;
    int i = 0;
    while (i < n && g_bdPS[i] != ps) ++i;
    if (i >= n) return;
    WaterCompile();
    if (!g_bdOursPS || !g_bdCb) return;
    static unsigned filled;
    if (filled != g_frame + 1) {
        filled = g_frame + 1;
        bool skyOn = g_p[P_SKY].v >= 0.5f;
        float deck = skyOn ? (g_p[P_SKY + 2].v - 0.6f) / 0.35f : 0.0f;   // (as SunDeck in the shaders: the cover alone)
        deck = deck < 0 ? 0 : deck > 1 ? 1 : deck;
        float c[8] = { g_sunOurs[0], g_sunOurs[1], g_sunOurs[2], g_sunActive && g_sunOurs[1] < 0.05f ? 1.0f : 0.0f,   // (our sun up: its direction; else the game's light)
                       deck, g_p[236].v, g_p[516].v, g_p[517].v };   // (dev.195: the deck, the sun through it, FarDeckSky, FarDeckFog)
        D3D11_MAPPED_SUBRESOURCE m;
        if (SUCCEEDED(ctx->Map(g_bdCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, c, 32); ctx->Unmap(g_bdCb, 0); }
        if (g_frame % 900 == 0) Log("far backdrop (water.inc): %u draws by our sun (last 900 frames)", g_bdDraws), g_bdDraws = 0;
    }
    ctx->PSGetConstantBuffers(12, 1, &g_bdSavedCb);
    ctx->PSSetConstantBuffers(12, 1, &g_bdCb);
    oPSSetShader(ctx, g_bdOursPS, 0, 0);
    g_bdSwapped = true;
    ++g_bdDraws;
}
static void BdAfter(ID3D11DeviceContext* ctx)
{
    oPSSetShader(ctx, (ID3D11PixelShader*)g_lastPS, 0, 0);
    ctx->PSSetConstantBuffers(12, 1, &g_bdSavedCb);
    if (g_bdSavedCb) g_bdSavedCb->Release();
    g_bdSavedCb = 0;
    g_bdSwapped = false;
}

// ---- 1.98c: the cars' paint mask. Our reflections found paint by a bright specular colour in the G-buffer: a white 918's
// paint has a dark one (no reflections on it), and by place (the car's box) they went onto its rims, tyres, brakes and
// driver too (the user). The game draws paint with its own PSs (PbrPaintClearcoatSettings in their constants; rims,
// tyres, plastics: PbrMaterial*): each of their G-buffer draws in the main view again into our mask (R32F: the paint's
// depth, 0: none)
static ID3D11PixelShader* g_paintPS[64];
static volatile LONG g_paintPSN;
static bool g_paintTexd[64];             // its diffuse texture (the decals) at t0 / s0
static short g_paintCbSlot[64], g_paintCbOff[64];   // its PbrPaintDiffuseColour (-1: not found)
static ID3D11Texture2D* g_paintTex;
static ID3D11RenderTargetView* g_paintRtv;
static unsigned g_paintDraws;
static ID3D11BlendState *g_paintMatteBl, *g_paintColBl;
static ID3D11Buffer* g_paintColCb;
// the finish's colour for this draw (albedo, 0..1): the hue's, or the paint's own (its constants) by brightness and saturation
static bool PaintTarget(ID3D11DeviceContext* ctx, int i, float* T)
{
    float hue = g_p[287].v, br = g_p[288].v * 0.01f, sa = g_p[289].v;
    if (hue > 0.001f) {
        for (int j = 0; j < 3; ++j) { float f = hue + (j == 0 ? 0.0f : j == 1 ? 2.0f / 3 : 1.0f / 3); f -= floorf(f);
            float v = fabsf(f * 6 - 3) - 1; T[j] = (v < 0 ? 0 : v > 1 ? 1 : v) * 0.8f; }
    } else {
        int fk = (int)(g_p[285].v + 0.5f);
        if (sa > 0.999f && fabsf(br - 1) < 0.005f && (fk == 1 || (fk >= 6 && fk <= 7))) return false;   // (the car's own, as it is)
        if (g_paintCbSlot[i] < 0) return false;
        ID3D11Buffer* b = 0;
        ctx->PSGetConstantBuffers(g_paintCbSlot[i], 1, &b);
        if (!b) return false;
        const unsigned char* data = 0;
        UINT size = 0;
        int st = WeCbNow(b, &data, &size);
        b->Release();
        if (st != 1 || (UINT)g_paintCbOff[i] + 12 > size) return false;
        memcpy(T, data + g_paintCbOff[i], 12);
    }
    float l = 0.2126f * T[0] + 0.7152f * T[1] + 0.0722f * T[2];
    for (int j = 0; j < 3; ++j) { float c = (l + (T[j] - l) * sa) * br; T[j] = c < 0 ? 0 : c > 1 ? 1 : c; }
    return true;
}
// is this draw the player's car's? (its world matrix's place near the player's car's: as CarMapRecord)
static bool PaintIsPlayer(ID3D11DeviceContext* ctx)
{
    if (!g_playerSeen || g_frame + 1 - g_playerSeen > 10) return false;
    VsInfo* e = DrawVs(ctx);
    if (!e || e->wSlot < 0) return false;
    ID3D11Buffer* cb = 0;
    ctx->VSGetConstantBuffers(e->wSlot, 1, &cb);
    if (!cb) return false;
    const unsigned char* data = 0;
    UINT size = 0;
    int st = WeCbNow(cb, &data, &size);
    cb->Release();
    if (st != 1 || (UINT)e->wOff + 64 > size) return false;
    const float* W = (const float*)(data + e->wOff);
    float tol = 3.5f + 0.1f * sqrtf(g_crVel[0] * g_crVel[0] + g_crVel[2] * g_crVel[2]);
    float dx = W[12] - g_playerMat[12], dy = W[13] - g_playerMat[13], dz = W[14] - g_playerMat[14];
    return dx * dx + dy * dy + dz * dz < tol * tol;
}
static void PaintNote(ID3D11ShaderReflection* r, void* sh)   // (SkyReflNote: at creation)
{
    D3D11_SHADER_DESC sd;
    r->GetDesc(&sd);
    for (UINT c = 0; c < sd.ConstantBuffers; ++c) {
        ID3D11ShaderReflectionConstantBuffer* cb = r->GetConstantBufferByIndex(c);
        D3D11_SHADER_VARIABLE_DESC vd;
        ID3D11ShaderReflectionVariable* v = cb ? cb->GetVariableByName("PbrPaintClearcoatSettings") : 0;
        if (!v || FAILED(v->GetDesc(&vd))) continue;
        bool tex = false, smp = false;
        D3D11_SHADER_INPUT_BIND_DESC bind;
        for (UINT b = 0; b < sd.BoundResources; ++b)
            if (SUCCEEDED(r->GetResourceBindingDesc(b, &bind)) && bind.Name && !strcmp(bind.Name, "DiffuseTextureSampler") && bind.BindPoint == 0) {
                if (bind.Type == D3D_SIT_TEXTURE) tex = true;
                if (bind.Type == D3D_SIT_SAMPLER) smp = true;
            }
        short cs = -1, co = -1;
        D3D11_SHADER_BUFFER_DESC cbd;
        ID3D11ShaderReflectionVariable* dc = cb->GetVariableByName("PbrPaintDiffuseColour");
        if (dc && SUCCEEDED(dc->GetDesc(&vd)) && SUCCEEDED(cb->GetDesc(&cbd)) && SUCCEEDED(r->GetResourceBindingDescByName(cbd.Name, &bind)))
            cs = (short)bind.BindPoint, co = (short)vd.StartOffset;
        LONG k = InterlockedIncrement(&g_paintPSN) - 1;
        if (k < 64) {
            g_paintTexd[k] = tex && smp; g_paintCbSlot[k] = cs; g_paintCbOff[k] = co;
            MemoryBarrier();
            g_paintPS[k] = (ID3D11PixelShader*)sh;
            Log("cars' paint shader %p (our reflections' paint mask; decals %d, its colour at b%d+%d)", sh, (int)(tex && smp), cs, co);
        } else g_paintPSN = 64;
        return;
    }
}
// 2.2.0-dev.68: the lamps' car mask (t120): every car draw (VsInfo car: the player's, the traffic's, the parked ones) at
// night with LampCarShadows on, whatever else is on (dev.67 used the paint mask: built only with REFLECTIONS on, and the
// user had it off: no car shadows at all). Its depth (pos.z, as the paint mask), 0 = no car
static ID3D11Texture2D* g_carMaskTex;
static ID3D11RenderTargetView* g_carMaskRtv;
static void CarMaskAfterDraw(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    // (2.2.0-dev.76: also for Thermal: the cars' heat)
    // (2.2.0-dev.230: also with modern lighting, by day: the sun pass's PbrMatteK leaves every car pixel glossy (gCarPix):
    // the rims, tyres, seats, the driver were "matte" in view 35 (the user); the mask was made only for the lamps at night)
    if (!g_enabled || ((g_p[465].v < 0.5f || g_p[P_LAMP_SHADOW_MAPS].v < 0.5f || g_lampUse <= 0) && g_p[471].v < 0.5f && g_p[P_PBR].v < 0.5f && g_p[591].v < 0.5f && g_p[592].v < 0.5f && !GroundOn())) return;   // (dev.279: + the ground's map: cars left out of it; dev.264: + BakeScan: the cars left out of the scan; dev.267: + LampBaked: the cars' pixels lit live)
    VsInfo* e = DrawVs(ctx);
    if (!e || !e->car || !MainTarget(ctx)) return;
    if (!PaintIsPlayer(ctx)) {   // 2.2.0-dev.69: a car's big parts only (its body: the shadow's shape; ~40 parts a car, ~400 replays a frame cost the CPU); (dev.230: the player's car: all of them)
        int mi = MeshOf(ctx, d);
        if (mi >= 0 && g_mesh[mi].state == 3) {
            float ext = 0;
            for (int j = 0; j < 3; ++j) ext = fmaxf(ext, g_mesh[mi].bmax[j] - g_mesh[mi].bmin[j]);
            if (ext < 1.2f) return;
        }
    }
    {   // 2.2.0-dev.380 (the user: a rectangle of bare road behind / in front of the car on slopes and near walls: no snow,
        // no wetness there): the car's ground shade (a flat quad under it, drawn with the car) was in the mask: on flat
        // ground under the road, out of it where the road falls away. Left out: a flat mesh (thinner than 6 cm, wider than
        // 1.5 m), or a draw blended by multiplying (a shade) without writing depth
        ID3D11DepthStencilState* cDs = 0; UINT cRef = 0; ctx->OMGetDepthStencilState(&cDs, &cRef);
        ID3D11BlendState* cBl = 0; FLOAT cBf[4]; UINT cBm = 0; ctx->OMGetBlendState(&cBl, cBf, &cBm);
        bool dw = true, mul = false;
        if (cDs) { D3D11_DEPTH_STENCIL_DESC dd; cDs->GetDesc(&dd); dw = dd.DepthEnable && dd.DepthWriteMask != D3D11_DEPTH_WRITE_MASK_ZERO; cDs->Release(); }
        if (cBl) {
            D3D11_BLEND_DESC bd; cBl->GetDesc(&bd); cBl->Release();
            const D3D11_RENDER_TARGET_BLEND_DESC& b0 = bd.RenderTarget[0];
            mul = b0.BlendEnable && (b0.SrcBlend == D3D11_BLEND_ZERO || b0.SrcBlend == D3D11_BLEND_DEST_COLOR || b0.SrcBlend == D3D11_BLEND_DEST_ALPHA);
        }
        bool flat = false;
        int mi = MeshOf(ctx, d);
        if (mi >= 0 && g_mesh[mi].state == 3) {
            float lo = 1e9f, hi = 0;
            for (int j = 0; j < 3; ++j) { float e = g_mesh[mi].bmax[j] - g_mesh[mi].bmin[j]; lo = fminf(lo, e); hi = fmaxf(hi, e); }
            flat = lo < 0.06f && hi > 1.5f;
        }
        if (flat || (mul && !dw)) {
            static ID3D11PixelShader* said[16]; static int nSaid;
            ID3D11PixelShader* ps = (ID3D11PixelShader*)g_lastPS;
            bool known = false; for (int k = 0; k < nSaid; ++k) if (said[k] == ps) known = true;
            if (!known && nSaid < 16) { said[nSaid++] = ps; Log("car mask: left out a car draw (ps %p %s): flat %d, multiplied %d, depth written %d", ps, PsNameOf(ps), (int)flat, (int)mul, (int)dw); }
            return;
        }
    }
    ID3D11RenderTargetView* rt[8] = {};
    ID3D11DepthStencilView* ds = 0;
    ctx->OMGetRenderTargets(8, rt, &ds);
    UINT W = 0, H = 0;
    if (rt[0] && rt[2] && ds) {   // (the G-buffer)
        ID3D11Resource* r = 0; rt[0]->GetResource(&r);
        ID3D11Texture2D* t = 0; if (r) { r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t); r->Release(); }
        if (t) { D3D11_TEXTURE2D_DESC td; t->GetDesc(&td); W = td.Width; H = td.Height; t->Release(); }
    }
    if (W) WaterCompile();
    D3D11_TEXTURE2D_DESC pd = {};
    if (g_carMaskTex) g_carMaskTex->GetDesc(&pd);
    if (W && (pd.Width != W || pd.Height != H)) {
        if (g_carMaskSrv) g_carMaskSrv->Release();
        if (g_carMaskRtv) g_carMaskRtv->Release();
        if (g_carMaskTex) g_carMaskTex->Release();
        g_carMaskSrv = 0; g_carMaskRtv = 0; g_carMaskTex = 0;
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R32_FLOAT; td.SampleDesc.Count = 1;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_carMaskTex)) || FAILED(g_dev->CreateRenderTargetView(g_carMaskTex, 0, &g_carMaskRtv)) ||
            FAILED(g_dev->CreateShaderResourceView(g_carMaskTex, 0, &g_carMaskSrv))) {
            if (g_carMaskSrv) g_carMaskSrv->Release();
            if (g_carMaskRtv) g_carMaskRtv->Release();
            if (g_carMaskTex) g_carMaskTex->Release();
            g_carMaskSrv = 0; g_carMaskRtv = 0; g_carMaskTex = 0;
        } else { Log("lamps' car mask: a %ux%u target", W, H); g_carMaskFrame = 0; }
    }
    if (W && g_carMaskRtv && g_paintMaskPS && g_waterDs) {
        static unsigned draws;
        if (g_carMaskFrame != g_frame + 1) {
            float zero[4] = { 0, 0, 0, 0 };
            ctx->ClearRenderTargetView(g_carMaskRtv, zero);
            g_carMaskFrame = g_frame + 1;
            if (g_frame % 1800 == 0) { Log("lamps' car mask: %u car draws (last 1800 frames)", draws); draws = 0; }
        }
        ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
        ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm = 0; ctx->OMGetBlendState(&sBl, sBf, &sBm);
        ID3D11PixelShader* sPs = 0; ctx->PSGetShader(&sPs, 0, 0);
        ctx->OMSetDepthStencilState(g_waterDs, 0);
        OmSet(ctx, 1, &g_carMaskRtv, ds);
        ctx->OMSetBlendState(0, 0, 0xffffffff);
        oPSSetShader(ctx, (e->carBits & 1) && g_paintMaskPPS ? g_paintMaskPPS : g_paintMaskPS, 0, 0);   // (2.2.0-dev.254: the wheels (their VS has g_wheelConstants: tyres, rims, calipers) negative: the tyres' own look)
        Replay(ctx, d);
        oPSSetShader(ctx, sPs, 0, 0);
        if (sPs) sPs->Release();
        ctx->OMSetBlendState(sBl, sBf, sBm);
        ctx->OMSetDepthStencilState(sDs, sRef);
        if (sBl) sBl->Release();
        if (sDs) sDs->Release();
        OmSet(ctx, 8, rt, ds);
        ++draws;
    }
    for (int k = 0; k < 8; ++k) if (rt[k]) rt[k]->Release();
    if (ds) ds->Release();
}

// 2.2.0-dev.251 (the user: the reflections and the leaves drawn over a railing): the cut-outs drawn late (fences,
// railings: not in the depth the reflections read, drawn after it or not writing it) drawn again into the water target
// with the game's own pixel shader (its holes kept) and a constant (the blend factor): w 0.005 (under the river's 0.01:
// "something in front here"); PS_SSR / PS_SSRApply leave those pixels alone. Not the G-buffer's own (several targets
// and writing depth: those are in it)
static ID3D11BlendState* g_lateCutBl;
static unsigned g_lateCutDraws;
static void LateCutAfterDraw(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    if (!g_enabled || g_p[P_SSR].v <= 0) return;
    ID3D11PixelShader* ps = (ID3D11PixelShader*)g_lastPS;
    if (!ps || !PsIsCut(ps) || !MainTarget(ctx)) return;
    VsInfo* e = DrawVs(ctx);
    if (e && e->car) return;
    ID3D11RenderTargetView* rt[8] = {};
    ID3D11DepthStencilView* ds = 0;
    ctx->OMGetRenderTargets(8, rt, &ds);
    ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
    bool dw = true;
    if (sDs) { D3D11_DEPTH_STENCIL_DESC dd; sDs->GetDesc(&dd); dw = dd.DepthEnable && dd.DepthWriteMask != D3D11_DEPTH_WRITE_MASK_ZERO; }
    bool late = rt[0] && ds && !rt[1] && dw;   // (dev.253: one target AND writing depth: dev.251 took the G-buffer's decals (2 targets: the road's marks, skid marks) and the particles (no depth: smoke, rain): the reflections gone under them, the user)
    if (late) {
        WaterCompile();
        if (!g_lateCutBl) {
            D3D11_BLEND_DESC bd = {};
            bd.RenderTarget[0].BlendEnable = TRUE;
            bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ZERO; bd.RenderTarget[0].DestBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
            bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_BLEND_FACTOR; bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO; bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
            bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALPHA;
            if (FAILED(g_dev->CreateBlendState(&bd, &g_lateCutBl))) g_lateCutBl = 0;
        }
        WaterEnsure(ctx, rt[0]);
    }
    if (late && g_waterRtv && g_waterDs && g_lateCutBl) {
        static ID3D11PixelShader* seen[32]; static int nSeen;
        bool known = false; for (int k = 0; k < nSeen; ++k) if (seen[k] == ps) known = true;
        if (!known && nSeen < 32) { seen[nSeen++] = ps; Log("late cut-out (fences: no reflections over them): ps %p %s, targets %d, depth write %d", ps, PsNameOf(ps), rt[1] ? 2 : 1, (int)dw); }
        ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm = 0; ctx->OMGetBlendState(&sBl, sBf, &sBm);
        OmSet(ctx, 1, &g_waterRtv, ds);
        ctx->OMSetDepthStencilState(g_waterDs, 0);
        float f[4] = { 0.005f, 0.005f, 0.005f, 0.005f };
        ctx->OMSetBlendState(g_lateCutBl, f, 0xffffffff);
        Replay(ctx, d);
        ctx->OMSetBlendState(sBl, sBf, sBm);
        ctx->OMSetDepthStencilState(sDs, sRef);
        if (sBl) sBl->Release();
        OmSet(ctx, 8, rt, ds);
        ++g_lateCutDraws;
        if (g_frame % 1800 == 0) { Log("late cut-outs: %u draws (last 1800 frames)", g_lateCutDraws); g_lateCutDraws = 0; }
    }
    if (sDs) sDs->Release();
    for (int k = 0; k < 8; ++k) if (rt[k]) rt[k]->Release();
    if (ds) ds->Release();
}

static int FolSlot(ID3D11RenderTargetView** rtv, int n, ID3D11ShaderResourceView* srv);   // (foliage.inc)
static unsigned g_paintPlDraws, g_paintFinDraws;   // 2.2.0-dev.299: the player's paint draws, with the finish colour (logged)
static ID3D11BlendState* g_paintSpecBl[4];   // 2.2.0-dev.296: the finish's colour + the specular target (its slot)
static void PaintAfterDraw(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    // 2.2.0-dev.114: the mask also for CarOvercast (with the reflections off it fell back to the cars' boxes, 2.9 x 8.7 m:
    // a sharp lighter rectangle on a wall in front of the car, the user); the finish / matte parts as before
    bool refl = g_p[109].v > 0 && g_p[P_SSR].v > 0;
    // (2.2.0-dev.233: the finish (PaintFinish) its own: it asked refl too: with CarPaintReflections 0 the player's paint
    // kept its colour, the user)
    bool fin = g_p[285].v > 0.5f;
    // (2.2.0-dev.293: PaintModel too: with the reflections, CarOvercast and the finish off the mask was never drawn: the new
    // paint did nothing, the user)
    if (!g_enabled || (!refl && g_p[480].v <= 0 && !fin && g_p[605].v <= 0.5f)) return;
    void* ps = g_lastPS;
    LONG n = g_paintPSN;
    int i = 0;
    while (i < n && g_paintPS[i] != ps) ++i;
    if (i >= n || !MainTarget(ctx)) return;
    ID3D11RenderTargetView* rt[8] = {};
    ID3D11DepthStencilView* ds = 0;
    ctx->OMGetRenderTargets(8, rt, &ds);
    UINT W = 0, H = 0;
    if (rt[0] && rt[2]) {   // (the G-buffer: several targets; not a forward pass)
        ID3D11Resource* r = 0; rt[0]->GetResource(&r);
        ID3D11Texture2D* t = 0; if (r) { r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t); r->Release(); }
        if (t) { D3D11_TEXTURE2D_DESC td; t->GetDesc(&td); W = td.Width; H = td.Height; t->Release(); }
    }
    if (W) WaterCompile();
    D3D11_TEXTURE2D_DESC pd = {};
    if (g_paintTex) g_paintTex->GetDesc(&pd);
    if (W && (pd.Width != W || pd.Height != H)) {
        if (g_paintSrv) g_paintSrv->Release();
        if (g_paintRtv) g_paintRtv->Release();
        if (g_paintTex) g_paintTex->Release();
        g_paintSrv = 0; g_paintRtv = 0; g_paintTex = 0;
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = W; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R32_FLOAT; td.SampleDesc.Count = 1;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_paintTex)) || FAILED(g_dev->CreateRenderTargetView(g_paintTex, 0, &g_paintRtv)) ||
            FAILED(g_dev->CreateShaderResourceView(g_paintTex, 0, &g_paintSrv))) {
            if (g_paintSrv) g_paintSrv->Release();
            if (g_paintRtv) g_paintRtv->Release();
            if (g_paintTex) g_paintTex->Release();
            g_paintSrv = 0; g_paintRtv = 0; g_paintTex = 0;
            Log("paint mask: no %ux%u target", W, H);
        } else { Log("paint mask: a %ux%u target (our reflections on the cars' paint)", W, H); g_paintFrame = 0; }   // (2.2.0-dev.17: a new one cleared first)
    }
    if (W && g_paintRtv && ds && g_paintMaskPS && g_waterDs) {
        if (g_paintFrame != g_frame + 1) {
            float zero[4] = { 0, 0, 0, 0 };
            ctx->ClearRenderTargetView(g_paintRtv, zero);
            g_paintFrame = g_frame + 1;
            if (g_frame % 900 == 0) Log("paint mask (water.inc): %u paint draws (last 900 frames), the player's %u, finish colour %u, PaintModel %.0f, finish %.0f, shaders %ld",
                                        g_paintDraws, g_paintPlDraws, g_paintFinDraws, g_p[605].v, g_p[285].v, (long)g_paintPSN), g_paintDraws = g_paintPlDraws = g_paintFinDraws = 0;   // (2.2.0-dev.299: what the paint got)
        }
        ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
        ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm = 0; ctx->OMGetBlendState(&sBl, sBf, &sBm);
        bool player = PaintIsPlayer(ctx);
        if (player) g_paintPlayerFrame = g_frame + 1, ++g_paintPlDraws;
        ctx->OMSetDepthStencilState(g_waterDs, 0);
        // the finish's colour, in the G-buffer: lit, reflected (puddles) as the car's own; its decals kept
        float T[3];
        int fk = (int)(g_p[285].v + 0.5f);
        if (fin && player && fk >= 1 && rt[1] && PaintTarget(ctx, i, T)) {
            if (!g_paintColBl) {
                D3D11_BLEND_DESC bd = {};
                bd.IndependentBlendEnable = TRUE;
                D3D11_RENDER_TARGET_BLEND_DESC& b = bd.RenderTarget[1];
                b.BlendEnable = TRUE; b.SrcBlend = D3D11_BLEND_SRC_ALPHA; b.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; b.BlendOp = D3D11_BLEND_OP_ADD;
                b.SrcBlendAlpha = D3D11_BLEND_ZERO; b.DestBlendAlpha = D3D11_BLEND_ONE; b.BlendOpAlpha = D3D11_BLEND_OP_ADD;
                b.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
                g_dev->CreateBlendState(&bd, &g_paintColBl);
                D3D11_BUFFER_DESC cd = {};
                cd.ByteWidth = 48; cd.Usage = D3D11_USAGE_DYNAMIC; cd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; cd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
                NlBuf(__FILE__, __LINE__, &cd, 0, &g_paintColCb);
            }
            ID3D11PixelShader* cps = g_paintTexd[i] ? g_paintColPS : g_paintColNPS;
            D3D11_MAPPED_SUBRESOURCE m;
            if (g_paintColBl && g_paintColCb && cps && SUCCEEDED(ctx->Map(g_paintColCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
                // ("colour": by the strength, the others: all of it; their angle's part: PFinish)
                float c[12] = { T[0], T[1], T[2], fk == 1 ? g_p[286].v : 1.0f,
                                (float)fk, g_p[286].v, g_p[287].v, g_p[289].v,   g_p[288].v * 0.01f, 0, 0, 0 };
                memcpy(m.pData, c, 48);
                ctx->Unmap(g_paintColCb, 0);
                ID3D11Buffer* sCb = 0;
                ctx->PSGetConstantBuffers(13, 1, &sCb);
                ctx->PSSetConstantBuffers(13, 1, &g_paintColCb);
                OmSet(ctx, 4, rt, ds);
                // (2.2.0-dev.296: and the specular target, found as the sun pass reads it)
                ID3D11BlendState* cbl = g_paintColBl;
                int si = FolSlot(rt, 4, g_air.spec);
                static int saidSi = -2;
                if (si != saidSi) { saidSi = si; Log("paint finish: the specular target is slot %d (its colour set too)", si); }
                if (si >= 0 && si < 4 && si != 1) {
                    if (!g_paintSpecBl[si]) {
                        D3D11_BLEND_DESC bd = {};
                        bd.IndependentBlendEnable = TRUE;
                        for (int t = 0; t < 4; ++t) if (t == 1 || t == si) {
                            D3D11_RENDER_TARGET_BLEND_DESC& b = bd.RenderTarget[t];
                            b.BlendEnable = TRUE; b.SrcBlend = D3D11_BLEND_SRC_ALPHA; b.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; b.BlendOp = D3D11_BLEND_OP_ADD;
                            b.SrcBlendAlpha = D3D11_BLEND_ZERO; b.DestBlendAlpha = D3D11_BLEND_ONE; b.BlendOpAlpha = D3D11_BLEND_OP_ADD;
                            b.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
                        }
                        g_dev->CreateBlendState(&bd, &g_paintSpecBl[si]);
                    }
                    if (g_paintSpecBl[si]) cbl = g_paintSpecBl[si];
                }
                ctx->OMSetBlendState(cbl, 0, 0xffffffff);
                oPSSetShader(ctx, cps, 0, 0);
                ReplaySplit(ctx, d);   // (1.99: the split view's right half)
                ++g_paintFinDraws;
                ctx->PSSetConstantBuffers(13, 1, &sCb);
                if (sCb) sCb->Release();
            }
        }
        // the matte finishes (6..8): its gloss and the game's reflection in the G-buffer turned down, the player's car only
        int kind = (int)(g_p[285].v + 0.5f);
        if (fin && player && kind >= 6 && g_paintMattePS && rt[3]) {
            if (!g_paintMatteBl) {
                D3D11_BLEND_DESC bd = {};
                bd.IndependentBlendEnable = TRUE;
                for (int t = 0; t < 4; ++t) {
                    D3D11_RENDER_TARGET_BLEND_DESC& b = bd.RenderTarget[t];
                    b.BlendEnable = TRUE; b.SrcBlend = b.SrcBlendAlpha = D3D11_BLEND_ZERO;
                    b.DestBlend = b.DestBlendAlpha = D3D11_BLEND_BLEND_FACTOR; b.BlendOp = b.BlendOpAlpha = D3D11_BLEND_OP_ADD;
                    b.RenderTargetWriteMask = t == 0 ? D3D11_COLOR_WRITE_ENABLE_ALPHA : t == 3 ? (D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE) : 0;
                }
                g_dev->CreateBlendState(&bd, &g_paintMatteBl);
            }
            if (g_paintMatteBl) {
                // (kept reflection, gloss x) satin 0.5, 0.75; matte 0.1, 0.4; matte metallic 0.25, 0.55. Target 3 is sqrt-coded
                float keep = kind == 6 ? 0.5f : kind == 7 ? 0.1f : 0.25f, gl = kind == 6 ? 0.75f : kind == 7 ? 0.4f : 0.55f;
                float s = g_p[286].v;
                float rk = 1 + (sqrtf(keep) - 1) * s, gk = 1 + (gl - 1) * s;
                FLOAT f[4] = { rk, rk, rk, gk };
                OmSet(ctx, 4, rt, ds);
                ctx->OMSetBlendState(g_paintMatteBl, f, 0xffffffff);
                oPSSetShader(ctx, g_paintMattePS, 0, 0);
                ReplaySplit(ctx, d);
            }
        }
        // 2.2.0-dev.292 (PaintModel): the game's reflection out of the player's paint (target 3): ours at the coat's full
        // Fresnel instead (PS_SSRApply; it was in twice: the sides lit under an overcast sky, the user)
        if (player && g_p[605].v > 0.5f && kind < 6 && g_paintMattePS && rt[3]) {
            if (!g_paintMatteBl) {
                D3D11_BLEND_DESC bd = {};
                bd.IndependentBlendEnable = TRUE;
                for (int t = 0; t < 4; ++t) {
                    D3D11_RENDER_TARGET_BLEND_DESC& b = bd.RenderTarget[t];
                    b.BlendEnable = TRUE; b.SrcBlend = b.SrcBlendAlpha = D3D11_BLEND_ZERO;
                    b.DestBlend = b.DestBlendAlpha = D3D11_BLEND_BLEND_FACTOR; b.BlendOp = b.BlendOpAlpha = D3D11_BLEND_OP_ADD;
                    b.RenderTargetWriteMask = t == 0 ? D3D11_COLOR_WRITE_ENABLE_ALPHA : t == 3 ? (D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE) : 0;
                }
                g_dev->CreateBlendState(&bd, &g_paintMatteBl);
            }
            if (g_paintMatteBl) {
                FLOAT f[4] = { 0, 0, 0, 1 };
                OmSet(ctx, 4, rt, ds);
                ctx->OMSetBlendState(g_paintMatteBl, f, 0xffffffff);
                oPSSetShader(ctx, g_paintMattePS, 0, 0);
                ReplaySplit(ctx, d);
            }
        }
        OmSet(ctx, 1, &g_paintRtv, ds);
        ctx->OMSetBlendState(0, 0, 0xffffffff);
        oPSSetShader(ctx, player && g_paintMaskPPS ? g_paintMaskPPS : g_paintMaskPS, 0, 0);
        Replay(ctx, d);
        oPSSetShader(ctx, (ID3D11PixelShader*)ps, 0, 0);
        ctx->OMSetBlendState(sBl, sBf, sBm);
        ctx->OMSetDepthStencilState(sDs, sRef);
        if (sBl) sBl->Release();
        if (sDs) sDs->Release();
        OmSet(ctx, 8, rt, ds);
        ++g_paintDraws;
    }
    for (int k = 0; k < 8; ++k) if (rt[k]) rt[k]->Release();
    if (ds) ds->Release();
}
