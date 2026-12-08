// 2.2.0-dev.212: matte foliage. The modern lighting (GGX, PBR) made the trees' leaves and the flat tree sprites shine like
// glass (the user): the game's G-buffer gives them a high gloss (the normal buffer's alpha: power = 2^(11 (1 - a))) and
// a specular colour. Each foliage draw in the main view is drawn again (its own VS and GS, depth equal: only the pixels
// it wrote) into the normal buffer's alpha (toward FoliageMatte's rough code) and the specular buffer's colour (toward
// 0); every pass that reads them (our sun, the lamps, the sky's reflections, the SSR) sees matte leaves.
// Foliage: the leaves' shaders (wind.inc WindIsLeaves), the ivy's textures (season.inc), and the textures listed in
// NewLook_foliage.txt (one hash a line, hex: the picked textures' names, Shift+X). The cut-out shaders drawn into the
// main view that are none of these are logged once each (their name, their texture's hash) to find the sprites.
static ID3D11PixelShader* g_folPs;
static ID3D11DepthStencilState* g_folDs;
static ID3D11BlendState* g_folBl[4][4];   // (ours: [0][1]: our PS's targets 0 the normal buffer, 1 the specular)
static bool g_folFailed;
static unsigned g_folDraws, g_folSkips;
static unsigned long long g_folTex[256];
static int g_folTexN;
static const char* kFolSrc = R"HLSL(
struct O { float4 n : SV_Target0; float4 s : SV_Target1; float4 m : SV_Target2; };
cbuffer FolCB : register(b0) { float4 F0; };
O main(float4 pos : SV_Position) { O o; o.n = float4(0, 0, 0, F0.x); o.s = 0; o.m = float4(pos.z, F0.y, 0, 0); return o; }   // (dev.498: + the leaf mask; dev.528: x the leaf's depth)
)HLSL";
static ID3D11Buffer* g_folCb;

static void FolLoadList()
{
    g_folTexN = 0;
    char p[MAX_PATH]; sprintf(p, "%sNewLook_foliage.txt", g_dir);
    FILE* f = fopen(p, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f) && g_folTexN < 256) {
        char* s = line; while (*s == ' ' || *s == '\t') ++s;
        if (*s == '#' || *s == ';' || *s < '0') continue;
        unsigned long long h = _strtoui64(s, 0, 16);
        if (h) g_folTex[g_folTexN++] = h;
    }
    fclose(f);
    Log("foliage: %d textures listed in %s", g_folTexN, p);
}

static bool FolInit()
{
    if (g_folPs && g_folDs && g_folCb) return true;
    if (g_folFailed || !g_compile || !g_dev) return false;
    g_folFailed = true;
    ID3DBlob *code = 0, *err = 0;
    if (FAILED(g_compile(kFolSrc, strlen(kFolSrc), "foliage", 0, 0, "main", "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
        Log("foliage: the shader did not compile: %s", err ? (const char*)err->GetBufferPointer() : "?");
        if (err) err->Release();
        return false;
    }
    g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_folPs);
    code->Release();
    D3D11_DEPTH_STENCIL_DESC dd = {};
    dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; dd.DepthFunc = D3D11_COMPARISON_EQUAL;
    g_dev->CreateDepthStencilState(&dd, &g_folDs);
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 16; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    g_dev->CreateBuffer(&bd, 0, &g_folCb);
    if (!g_folPs || !g_folDs || !g_folCb) return false;
    FolLoadList();
    g_folFailed = false;
    return true;
}

// the blend: the normal buffer's alpha -> lerp(its own, the matte code, amount); the specular buffer's colour x (1 - amount)
// (the blend factor: the amount; the two in our PS's targets 0 and 1, put at the game's slots of the two buffers)
static ID3D11BlendState* FolBlend(int ni, int si)
{
    ID3D11BlendState*& b = g_folBl[ni][si];
    if (b) return b;
    D3D11_BLEND_DESC d = {};
    d.IndependentBlendEnable = TRUE;
    for (int k = 0; k < 8; ++k) d.RenderTarget[k].RenderTargetWriteMask = 0;
    D3D11_RENDER_TARGET_BLEND_DESC& n = d.RenderTarget[ni];
    n.BlendEnable = TRUE;
    n.SrcBlend = D3D11_BLEND_ZERO; n.DestBlend = D3D11_BLEND_ONE; n.BlendOp = D3D11_BLEND_OP_ADD;
    n.SrcBlendAlpha = D3D11_BLEND_BLEND_FACTOR; n.DestBlendAlpha = D3D11_BLEND_INV_BLEND_FACTOR; n.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    n.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALPHA;
    D3D11_RENDER_TARGET_BLEND_DESC& s = d.RenderTarget[si];
    s.BlendEnable = TRUE;
    s.SrcBlend = D3D11_BLEND_ZERO; s.DestBlend = D3D11_BLEND_INV_BLEND_FACTOR; s.BlendOp = D3D11_BLEND_OP_ADD;
    s.SrcBlendAlpha = D3D11_BLEND_ZERO; s.DestBlendAlpha = D3D11_BLEND_ONE; s.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    s.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
    if (FAILED(g_dev->CreateBlendState(&d, &b))) b = 0;
    return b;
}

static unsigned long long FolTexHash(ID3D11DeviceContext* ctx)
{
    ID3D11ShaderResourceView* v = 0;
    ctx->PSGetShaderResources(0, 1, &v);
    if (!v) return 0;
    ID3D11Resource* r = 0;
    v->GetResource(&r);
    v->Release();
    if (!r) return 0;
    D3D11_RESOURCE_DIMENSION dim = D3D11_RESOURCE_DIMENSION_UNKNOWN;
    r->GetType(&dim);
    TxInfo* t = dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D ? TxFind((ID3D11Texture2D*)r, false) : 0;
    r->Release();
    return t ? t->hash : 0;
}

// the game's slot of a resource among the bound targets (-1: not bound)
static int FolSlot(ID3D11RenderTargetView** rtv, int n, ID3D11ShaderResourceView* srv)
{
    if (!srv) return -1;
    ID3D11Resource* want = 0;
    srv->GetResource(&want);
    int at = -1;
    for (int k = 0; k < n && at < 0; ++k) {
        if (!rtv[k]) continue;
        ID3D11Resource* r = 0;
        rtv[k]->GetResource(&r);
        if (r == want) at = k;
        if (r) r->Release();
    }
    if (want) want->Release();
    return at;
}

// ---------------------------------------------------------------- 2.2.0-dev.499: leaves smoothed, sunlight through them
// The user: the trees' leaves shimmer and grain at their edges (the game's alpha test, no MSAA in its G-buffer: no
// alpha-to-coverage possible), no light through them. FoliageAfterDraw's replay also writes our leaf mask (G-buffer
// size, R8G8: x a leaf, y FoliageTranslucency; 2.2.0-dev.528: R32G32F, x the leaf's depth). Then:
// - FolTransPass (SunPass, right after our sun draw, its target): a lit leaf (our sun maps' visibility, g_ssUp) seen
//   against the sun, or from its shade side, gets the sun through it, its colour deepened; added.
// - FolTaaPass (before the photo / look passes, the final picture): on the mask (grown a pixel) each pixel is blended
//   with last frame's result at its place (reprojected by the depth and the camera records, kept within this frame's
//   3 x 3 colours: a moving leaf leaves no trail); no history: a light 3 x 3 blur. Two copies of the picture a frame.
static const int P_FOL_TAA = 725, P_FOL_TRANS = 726;
static HalfRT g_folMask;
static UINT g_folMaskW, g_folMaskH;
static unsigned g_folMaskFrame;          // frame + 1: the mask cleared (and written) this frame
static ID3D11Texture2D* g_folCurT, *g_folHistT;
static ID3D11ShaderResourceView* g_folCurV, *g_folHistV;
static UINT g_folPicW, g_folPicH;
static DXGI_FORMAT g_folPicF, g_folPicV;
static unsigned g_folHistFrame;
static ID3D11VertexShader* g_folVsFull;
static ID3D11PixelShader* g_folPsTaa, *g_folPsTrans;
static ID3D11SamplerState* g_folSmp[2];
static ID3D11BlendState* g_folBlAdd, *g_folBl3;
static ID3D11DepthStencilState* g_folDsOff;
static ID3D11Buffer* g_folCb2;
static bool g_folPostFailed;
static const char* kFolPostSrc = R"HLSL(
cbuffer FP : register(b0) { float4 Q0, Q1, Q2, Q3; };
// Q0: the picture's texel (xy), history weight, history there; Q1: sun direction (light -> scene); Q2: the sun's light
// through a leaf (rgb); Q3: the mask's texel (xy), the fade distance
Texture2D<float2> tMask : register(t0);
Texture2D tCur : register(t1);
Texture2D tHist : register(t2);
Texture2D<float> tDep : register(t3);
Texture2D<float4> tCam : register(t4);
Texture2D<float4> tCamP : register(t5);
Texture2D tNrm : register(t6);
Texture2D tDif : register(t7);
Texture2D<float2> tVis : register(t8);
SamplerState sP : register(s0);
SamplerState sL : register(s1);
float4 VsFull(uint id : SV_VertexID, out float2 uv : TEXCOORD0) : SV_Position
{
    uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
}
// the view ray record (NewLook.hlsl PS_Cam): t = A + B u + C v; world = t.xyz / (depth - t.w) + camera
float3 RelAt(float2 uv, float d, out float dd)
{
    float4 t = tCam.Load(int3(0, 0, 0)) + tCam.Load(int3(1, 0, 0)) * uv.x + tCam.Load(int3(2, 0, 0)) * uv.y;
    dd = d - t.w;
    return abs(dd) > 1e-9 ? t.xyz / dd : 0;
}
bool Reproject(float3 world, float sgn, out float2 uv)
{
    float4 A = tCamP.Load(int3(0, 0, 0)), B = tCamP.Load(int3(1, 0, 0)), C = tCamP.Load(int3(2, 0, 0));
    float3 rel = world - tCamP.Load(int3(3, 0, 0)).xyz;
    uv = -1;
    float3 c0 = B.xyz, c1 = C.xyz, c2 = -rel, b = -A.xyz;
    float3 c12 = cross(c1, c2);
    float det = dot(c0, c12);
    if (abs(det) < 1e-12) return false;
    uv = float2(dot(b, c12), dot(c0, cross(b, c2))) / det;
    float s = dot(c0, cross(c1, b)) / det;
    return s * sgn > 0 && all(uv > 0) && all(uv < 1);
}
// 2.2.0-dev.528 (the user's shot: tree crowns through a wall, grainy edges): the mask is written by the leaves' redraw
// (depth equal), and a wall drawn later over the tree left it there. A leaf only where the mask's depth is this pixel's
// surface (1 % + 3 cm, as the cars' masks)
float LeafAt(float2 uv)
{
    float mz = tMask.SampleLevel(sP, uv, 0).x;
    if (mz <= 0) return 0;
    float ds, dm;
    float3 rs = RelAt(uv, tDep.SampleLevel(sP, uv, 0), ds), rm = RelAt(uv, mz, dm);
    if (abs(ds) < 1e-9 || abs(dm) < 1e-9) return 0;
    float a = length(rs);
    return abs(length(rm) - a) < a * 0.01 + 0.03 ? 1 : 0;
}
float4 PsTaa(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    float m = 0;
    [unroll] for (int y = -1; y <= 1; ++y) [unroll] for (int x = -1; x <= 1; ++x)
        m = max(m, LeafAt(uv + float2(x, y) * Q3.xy));
    if (m < 0.5) discard;
    int2 p = int2(pos.xy);
    float4 c0 = tCur.Load(int3(p, 0));
    float3 c = c0.rgb, mn = c, mx = c, sum = c;
    [unroll] for (int j = -1; j <= 1; ++j) [unroll] for (int i = -1; i <= 1; ++i) {
        if (i == 0 && j == 0) continue;
        float3 s = tCur.Load(int3(p + int2(i, j), 0)).rgb;
        mn = min(mn, s); mx = max(mx, s); sum += s;
    }
    if (Q0.w > 0.5) {
        float dd;
        float3 rel = RelAt(uv, tDep.SampleLevel(sP, uv, 0), dd);
        float2 puv;
        if (abs(dd) > 1e-9 && Reproject(rel + tCam.Load(int3(3, 0, 0)).xyz, dd, puv)) {
            float3 h = tHist.SampleLevel(sL, puv, 0).rgb;
            float3 e = (mx - mn) * 0.1;
            h = clamp(h, mn - e, mx + e);
            return float4(lerp(c, h, Q0.z), c0.a);
        }
    }
    return float4(lerp(c, sum / 9, 0.25), c0.a);
}
float4 PsTrans(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target
{
    float2 mk = tMask.SampleLevel(sP, uv, 0);
    if (mk.y <= 0 || LeafAt(uv) < 0.5) discard;   // (2.2.0-dev.528: by depth)
    float vis = tVis.SampleLevel(sP, uv, 0).x;
    if (vis <= 0.01) discard;
    float dd;
    float3 rel = RelAt(uv, tDep.SampleLevel(sP, uv, 0), dd);
    float dist = length(rel);
    if (abs(dd) < 1e-9 || dist < 1e-3) discard;
    float3 L = -Q1.xyz;
    float3 n = normalize(tNrm.SampleLevel(sP, uv, 0).xyz * 2 - 1);
    float back = pow(saturate(dot(rel / dist, L)), 4);   // looking towards the sun through the leaf
    float shade = saturate(-dot(n, L));                    // its side away from the sun
    float3 a = tDif.SampleLevel(sP, uv, 0).rgb;
    a *= a;                                                // (the G-buffer's albedo sqrt-coded)
    float3 tint = a * saturate(a * 2.5 + 0.1);             // through a leaf: its colour, deeper
    float k = (0.15 + 0.85 * back) * (0.35 + 0.65 * shade) * mk.y * min(vis, 1) * saturate((Q3.z - dist) / (Q3.z * 0.3));
    return float4(Q2.rgb * tint * k, 0);
}
)HLSL";

static bool FolPostInit()
{
    if (g_folVsFull && g_folPsTaa && g_folPsTrans) return true;
    if (g_folPostFailed || !g_compile || !g_dev) return false;
    g_folPostFailed = true;
    const char* ent[3] = { "VsFull", "PsTaa", "PsTrans" };
    for (int k = 0; k < 3; ++k) {
        ID3DBlob *code = 0, *err = 0;
        if (FAILED(g_compile(kFolPostSrc, strlen(kFolPostSrc), "foliagepost", 0, 0, ent[k], k ? "ps_4_0" : "vs_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
            Log("foliage: %s did not compile: %s", ent[k], err ? (const char*)err->GetBufferPointer() : "?");
            if (err) err->Release();
            return false;
        }
        if (k == 0) g_dev->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_folVsFull);
        else g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, k == 1 ? &g_folPsTaa : &g_folPsTrans);
        code->Release();
    }
    D3D11_SAMPLER_DESC sd = {};
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sd.MaxLOD = D3D11_FLOAT32_MAX;
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT; g_dev->CreateSamplerState(&sd, &g_folSmp[0]);
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; g_dev->CreateSamplerState(&sd, &g_folSmp[1]);
    D3D11_BLEND_DESC bd = {};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO; bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
    g_dev->CreateBlendState(&bd, &g_folBlAdd);
    D3D11_DEPTH_STENCIL_DESC dd = {};
    g_dev->CreateDepthStencilState(&dd, &g_folDsOff);
    D3D11_BUFFER_DESC cbd = {};
    cbd.ByteWidth = 64; cbd.Usage = D3D11_USAGE_DYNAMIC; cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    g_dev->CreateBuffer(&cbd, 0, &g_folCb2);
    if (!g_folVsFull || !g_folPsTaa || !g_folPsTrans || !g_folSmp[0] || !g_folSmp[1] || !g_folBlAdd || !g_folDsOff || !g_folCb2) return false;
    g_folPostFailed = false;
    Log("foliage: leaf smoothing and sunlight through leaves ready");
    return true;
}

// the matte blend (FolBlend 0, 1) + the leaf mask at target 2 (written as is)
static ID3D11BlendState* FolBlend3()
{
    if (g_folBl3) return g_folBl3;
    D3D11_BLEND_DESC d = {};
    if (ID3D11BlendState* b = FolBlend(0, 1)) b->GetDesc(&d); else return 0;
    d.IndependentBlendEnable = TRUE;
    d.RenderTarget[2].BlendEnable = FALSE;
    d.RenderTarget[2].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN;
    if (FAILED(g_dev->CreateBlendState(&d, &g_folBl3))) g_folBl3 = 0;
    return g_folBl3;
}

// the mask's target, cleared once a frame (the G-buffer's size); 0: none
static ID3D11RenderTargetView* FolMaskTarget(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* like)
{
    if (!like) return 0;
    ID3D11Resource* r = 0; like->GetResource(&r);
    D3D11_TEXTURE2D_DESC td = {};
    if (r) { ((ID3D11Texture2D*)r)->GetDesc(&td); r->Release(); }
    if (!td.Width || td.SampleDesc.Count != 1) return 0;
    if (!g_folMask.rtv || g_folMaskW != td.Width || g_folMaskH != td.Height) {
        static int fails;
        if (fails > 3) return 0;
        FreeRT(g_folMask);
        if (!MakeRT(g_folMask, td.Width, td.Height, DXGI_FORMAT_R32G32_FLOAT, false)) { ++fails; Log("foliage: no leaf mask (%ux%u)", td.Width, td.Height); return 0; }
        g_folMaskW = td.Width; g_folMaskH = td.Height; g_folMaskFrame = 0;
        Log("foliage: the leaf mask %ux%u", td.Width, td.Height);
    }
    if (g_folMaskFrame != g_frame + 1) {
        const FLOAT z[4] = { 0, 0, 0, 0 };
        ctx->ClearRenderTargetView(g_folMask.rtv, z);
        g_folMaskFrame = g_frame + 1;
    }
    return g_folMask.rtv;
}

// the state a full-screen pass of ours changes, kept and put back
struct FolSaved {
    D3D11_VIEWPORT vp[16]; UINT nVp;
    ID3D11VertexShader* vs; ID3D11PixelShader* ps; ID3D11GeometryShader* gs; ID3D11InputLayout* il; D3D11_PRIMITIVE_TOPOLOGY top;
    ID3D11BlendState* bl; FLOAT bf[4]; UINT bm; ID3D11DepthStencilState* ds; UINT ref; ID3D11RasterizerState* rs;
    ID3D11ShaderResourceView* srv[9]; ID3D11SamplerState* smp[2]; ID3D11Buffer* cb;
    ID3D11RenderTargetView* rtv[8]; ID3D11DepthStencilView* dsv;
    void Save(ID3D11DeviceContext* c)
    {
        nVp = 16; c->RSGetViewports(&nVp, vp);
        c->VSGetShader(&vs, 0, 0); c->PSGetShader(&ps, 0, 0); c->GSGetShader(&gs, 0, 0); c->IAGetInputLayout(&il); c->IAGetPrimitiveTopology(&top);
        c->OMGetBlendState(&bl, bf, &bm); c->OMGetDepthStencilState(&ds, &ref); c->RSGetState(&rs);
        c->PSGetShaderResources(0, 9, srv); c->PSGetSamplers(0, 2, smp); c->PSGetConstantBuffers(0, 1, &cb);
        c->OMGetRenderTargets(8, rtv, &dsv);
    }
    void Restore(ID3D11DeviceContext* c)
    {
        OmSet(c, 8, rtv, dsv);
        c->RSSetViewports(nVp, vp);
        c->VSSetShader(vs, 0, 0); oPSSetShader(c, ps, 0, 0); c->GSSetShader(gs, 0, 0); c->IASetInputLayout(il); c->IASetPrimitiveTopology(top);
        c->OMSetBlendState(bl, bf, bm); c->OMSetDepthStencilState(ds, ref); c->RSSetState(rs);
        c->PSSetShaderResources(0, 9, srv); PsSmp(c, 0, 2, smp); c->PSSetConstantBuffers(0, 1, &cb);
        IUnknown* r[] = { vs, ps, gs, il, bl, ds, rs, cb, dsv };
        for (int k = 0; k < 9; ++k) if (r[k]) r[k]->Release();
        for (int k = 0; k < 9; ++k) if (srv[k]) srv[k]->Release();
        for (int k = 0; k < 2; ++k) if (smp[k]) smp[k]->Release();
        for (int k = 0; k < 8; ++k) if (rtv[k]) rtv[k]->Release();
    }
};

static void FolFull(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rt, UINT w, UINT h, ID3D11PixelShader* ps, ID3D11BlendState* bl, const float* q)
{
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_folCb2, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, q, 64); ctx->Unmap(g_folCb2, 0);
    OmSet(ctx, 1, &rt, 0);
    D3D11_VIEWPORT vp = { 0, 0, (float)w, (float)h, 0, 1 };
    ctx->RSSetViewports(1, &vp);
    ctx->VSSetShader(g_folVsFull, 0, 0); ctx->GSSetShader(0, 0, 0); oPSSetShader(ctx, ps, 0, 0);
    ctx->IASetInputLayout(0); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->OMSetBlendState(bl, 0, 0xffffffff); ctx->OMSetDepthStencilState(g_folDsOff, 0); ctx->RSSetState(g_rsNoCull);
    PsSmp(ctx, 0, 2, g_folSmp); ctx->PSSetConstantBuffers(0, 1, &g_folCb2);
    oDraw(ctx, 3, 0);
}

// SunPass, right after our sun draw: the sun through the lit leaves, added to its target
static void FolTransPass(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rt)
{
    float tr = g_p[P_FOL_TRANS].v;
    int cur = g_frame & 1;
    if (tr <= 0 || !rt || !g_sunActive || g_folMaskFrame != g_frame + 1 || !g_ssUp.srv || g_ssMaskFrame[cur] != g_frame + 1 ||
        g_camFrame[cur] != g_frame + 1 || !g_air.depth || !g_air.normal || !g_air.diffuse || !Immediate(ctx) || !FolPostInit()) return;
    ID3D11Resource* r = 0; rt->GetResource(&r);
    D3D11_TEXTURE2D_DESC td = {};
    if (r) { ((ID3D11Texture2D*)r)->GetDesc(&td); r->Release(); }
    if (td.Width != g_folMaskW || td.Height != g_folMaskH) return;
    float s = g_p[9].v * 0.318310f * 2.0f;   // (PS_Sun's sun: colour x SunStrength / pi; through a leaf's two faces)
    float q[16] = { 1.0f / td.Width, 1.0f / td.Height, 0, 0, g_sunOurs[0], g_sunOurs[1], g_sunOurs[2], 0,
                    g_sunCol[0] * s, g_sunCol[1] * s, g_sunCol[2] * s, 0, 1.0f / g_folMaskW, 1.0f / g_folMaskH, 250.0f, 0 };
    FolSaved sv; sv.Save(ctx);
    ID3D11ShaderResourceView* nul[9] = {};
    ctx->PSSetShaderResources(0, 9, nul);
    ID3D11ShaderResourceView* in[9] = { g_folMask.srv, 0, 0, g_air.depth, g_camRec[cur].srv, 0, g_air.normal, g_air.diffuse, g_ssUp.srv };
    OmSet(ctx, 1, &rt, 0);
    ctx->PSSetShaderResources(0, 9, in);
    FolFull(ctx, rt, td.Width, td.Height, g_folPsTrans, g_folBlAdd, q);
    ctx->PSSetShaderResources(0, 9, nul);
    sv.Restore(ctx);
}

// the final picture's copies (its format, its size)
static bool FolPicEnsure(UINT w, UINT h, DXGI_FORMAT tf, DXGI_FORMAT vf)
{
    if (g_folCurT && g_folPicW == w && g_folPicH == h && g_folPicF == tf && g_folPicV == vf) return true;
    static int fails;
    if (fails > 3) return false;
    IUnknown* rel[4] = { g_folCurT, g_folHistT, g_folCurV, g_folHistV };
    for (int k = 0; k < 4; ++k) if (rel[k]) rel[k]->Release();
    g_folCurT = g_folHistT = 0; g_folCurV = g_folHistV = 0; g_folHistFrame = 0;
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.Format = tf; d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SHADER_RESOURCE_VIEW_DESC v = {};
    v.Format = vf; v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; v.Texture2D.MipLevels = 1;
    bool ok = SUCCEEDED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_folCurT)) && SUCCEEDED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_folHistT)) &&
              SUCCEEDED(g_dev->CreateShaderResourceView(g_folCurT, &v, &g_folCurV)) && SUCCEEDED(g_dev->CreateShaderResourceView(g_folHistT, &v, &g_folHistV));
    if (!ok) {
        ++fails;
        Log("foliage: no copies of the picture (%ux%u format %d / %d)", w, h, (int)tf, (int)vf);
        IUnknown* r2[4] = { g_folCurT, g_folHistT, g_folCurV, g_folHistV };
        for (int k = 0; k < 4; ++k) if (r2[k]) r2[k]->Release();
        g_folCurT = g_folHistT = 0; g_folCurV = g_folHistV = 0;
        return false;
    }
    g_folPicW = w; g_folPicH = h; g_folPicF = tf; g_folPicV = vf;
    Log("foliage: leaf smoothing on the picture %ux%u (format %d)", w, h, (int)tf);
    return true;
}

// before the photo / look passes: the leaves' edges blended over frames on the final picture
static void FolTaaPass(ID3D11DeviceContext* ctx)
{
    float k = g_p[P_FOL_TAA].v;
    int cur = g_frame & 1, last = cur ^ 1;
    if (k <= 0 || g_folMaskFrame != g_frame + 1 || g_camFrame[cur] != g_frame + 1 || !g_air.depth || !FolPostInit()) return;
    ID3D11RenderTargetView* rt = 0;
    ctx->OMGetRenderTargets(1, &rt, 0);
    if (!rt) return;
    ID3D11Resource* res = 0; rt->GetResource(&res);
    D3D11_TEXTURE2D_DESC td = {};
    D3D11_RENDER_TARGET_VIEW_DESC rd = {};
    rt->GetDesc(&rd);
    if (res) ((ID3D11Texture2D*)res)->GetDesc(&td);
    bool ok = res && td.SampleDesc.Count == 1 && td.MipLevels == 1 && td.ArraySize == 1 && rd.ViewDimension == D3D11_RTV_DIMENSION_TEXTURE2D &&
              FolPicEnsure(td.Width, td.Height, td.Format, rd.Format);
    if (ok) {
        bool hist = g_folHistFrame == g_frame && g_camFrame[last] == g_frame;
        float q[16] = { 1.0f / td.Width, 1.0f / td.Height, 0.85f * (k > 1 ? 1 : k), hist ? 1.0f : 0.0f, 0, 0, 0, 0, 0, 0, 0, 0,
                        1.0f / g_folMaskW, 1.0f / g_folMaskH, 0, 0 };
        ctx->CopyResource(g_folCurT, res);
        FolSaved sv; sv.Save(ctx);
        ID3D11ShaderResourceView* nul[9] = {};
        ctx->PSSetShaderResources(0, 9, nul);
        ID3D11ShaderResourceView* in[6] = { g_folMask.srv, g_folCurV, hist ? g_folHistV : 0, g_air.depth, g_camRec[cur].srv, hist ? g_camRec[last].srv : 0 };
        OmSet(ctx, 1, &rt, 0);
        ctx->PSSetShaderResources(0, 6, in);
        FolFull(ctx, rt, td.Width, td.Height, g_folPsTaa, 0, q);
        ctx->PSSetShaderResources(0, 9, nul);
        sv.Restore(ctx);
        ctx->CopyResource(g_folHistT, res);
        g_folHistFrame = g_frame + 1;
    }
    if (res) res->Release();
    rt->Release();
}

static void FoliageAfterDraw(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    float amt = SecOn(S_MAT) ? g_p[544].v : 0.0f;
    bool mk = g_p[P_FOL_TAA].v > 0 || g_p[P_FOL_TRANS].v > 0;   // (dev.498: the leaf mask)
    if ((amt <= 0 && !mk) || !g_air.normal || !g_air.spec || !MainTarget(ctx)) return;
    VsInfo* e = DrawVs(ctx);
    if (!e || e->car) return;
    bool fol = WindIsLeaves(g_lastPS, e) || SeasonTexLeaves(ctx, e);
    unsigned long long h = 0;
    if (!fol && PsIsCut(g_lastPS)) {
        h = FolTexHash(ctx);
        for (int k = 0; k < g_folTexN && !fol; ++k) if (g_folTex[k] == h) fol = true;
        if (!fol) {   // (the cut-out shaders seen, logged once each with a texture: to find the tree sprites)
            static ID3D11PixelShader* seen[64]; static int seenN;
            bool known = false;
            for (int k = 0; k < seenN; ++k) if (seen[k] == g_lastPS) known = true;
            if (!known && seenN < 64) { seen[seenN++] = g_lastPS; Log("foliage diag: a cut-out shader %p '%s' (not foliage), a texture of it %016llx", g_lastPS, PsNameOf(g_lastPS), h); }
        }
    }
    if (!fol || !FolInit()) return;
    ID3D11RenderTargetView* rtv[8] = {};
    ID3D11DepthStencilView* dsv = 0;
    ctx->OMGetRenderTargets(8, rtv, &dsv);
    int ni = FolSlot(rtv, 4, g_air.normal), si = FolSlot(rtv, 4, g_air.spec);
    if (ni >= 0 && si >= 0 && ni != si && dsv) {
        D3D11_MAPPED_SUBRESOURCE m;
        if (SUCCEEDED(ctx->Map(g_folCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
            float c[4] = { 1.0f - 0.12f * g_p[545].v, g_p[P_FOL_TRANS].v, 0, 0 };   // (the matte code: 0.88: power ~2.3; FoliageSheen x 0.12 less)
            memcpy(m.pData, c, 16); ctx->Unmap(g_folCb, 0);
        }
        // our PS's target 0 at the normal buffer's slot, 1 at the specular's: the targets put in that order
        ID3D11RenderTargetView* mrt = mk ? FolMaskTarget(ctx, rtv[ni]) : 0;   // (dev.498: + the leaf mask, target 2)
        ID3D11RenderTargetView* out[3] = { rtv[ni], rtv[si], mrt };
        ID3D11PixelShader* sPs = 0; ctx->PSGetShader(&sPs, 0, 0);
        ID3D11Buffer* sCb = 0; ctx->PSGetConstantBuffers(0, 1, &sCb);
        ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
        ID3D11BlendState* sBl = 0; FLOAT bf[4]; UINT bm; ctx->OMGetBlendState(&sBl, bf, &bm);
        ID3D11BlendState* b01 = mrt ? FolBlend3() : FolBlend(0, 1);
        if (b01) {
            OmSet(ctx, mrt ? 3 : 2, out, dsv);
            ctx->OMSetDepthStencilState(g_folDs, 0);
            FLOAT f[4] = { amt, amt, amt, amt };
            ctx->OMSetBlendState(b01, f, 0xffffffff);
            ctx->PSSetConstantBuffers(0, 1, &g_folCb);
            oPSSetShader(ctx, g_folPs, 0, 0);
            Replay(ctx, d);
            ++g_folDraws;
            oPSSetShader(ctx, sPs, 0, 0);
            ctx->PSSetConstantBuffers(0, 1, &sCb);
            ctx->OMSetDepthStencilState(sDs, sRef);
            ctx->OMSetBlendState(sBl, bf, bm);
            OmSet(ctx, 8, rtv, dsv);
        }
        IUnknown* rel[] = { sPs, sCb, sDs, sBl };
        for (int k = 0; k < 4; ++k) if (rel[k]) rel[k]->Release();
    } else ++g_folSkips;
    for (int k = 0; k < 8; ++k) if (rtv[k]) rtv[k]->Release();
    if (dsv) dsv->Release();
    static DWORD said;
    if (GetTickCount() - said > 20000) { said = GetTickCount(); Log("foliage: %u draws made matte, %u not (the buffers not found among the targets: normal slot %d, spec %d) the last 20 s", g_folDraws, g_folSkips, ni, si); g_folDraws = g_folSkips = 0; }
}
