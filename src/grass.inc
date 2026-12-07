// ---------------------------------------------------------------- grass on the lawns (1.97)
// The game's lawns are its terrain shaders (f0aaf6ee2b3884dc, d89be45b33ada3f2, ...: up to 3 tiling layers blended by a
// mask at maskTilingRatios; G-buffer o0 normal, o1 sqrt albedo + AO, o2 gloss, o3 sqrt baked light). 1.97c: found at
// creation by reflection (textures MaskTextureSampler, Tiling1..3TextureSampler, gMaterialCB's maskTilingRatios), each
// variant its own mask shader built from its input signature (1.97a knew f0aaf6ee alone; the lawns are d89be45b's).
// Which layers are grass: their textures' fingerprints (texreplace.inc; a2b6bb46a43d55e5 the lawn's). Stage 1: every
// terrain draw with a grass layer drawn once more (depth "equal", nothing of the game's written) into a mask: the grass
// share of the visible surface and its depth (x, y); view 38 shows it green in the G-buffer's albedo.

static const int P_GRASS = 261;
struct TerrPs { ID3D11PixelShader* ps; void* code; SIZE_T size; int tM, sM, t[3], cb, off; ID3D11PixelShader* mask; int state; };
static TerrPs g_terr[128];
static volatile LONG g_terrN;
// grass layers' textures (1.99: + the dense green one, a lawn's main layer: no blades there, the user's Shift+X; the
// patchy one's lawns had them; 2.1.0 dev.22: + a rocky slope's grass layer, Tiling2: "not enough grass there", the user's
// Shift+X)
static unsigned long long g_grassTex[64] = { 0xa2b6bb46a43d55e5ull, 0x881af2945adab64full, 0x998e01022ec46b9bull };
static int g_grassTexN = 3;
static ID3D11PixelShader* g_psGrassView;
static ID3D11Buffer* g_grassCb;
static float g_grassCbData[8];   // (2.1.0: GF, GF2)
static ID3D11DepthStencilState *g_grassDsEq, *g_grassDsOff;
static ID3D11BlendState* g_grassViewBlend;
static ID3D11SamplerState* g_grassMaskSmp;          // 1.98c: the lawn's mask read linear (wrap) for the grass share
static HalfRT g_grassMask;                          // x: the grass share, y: the surface's depth (the frame's size)
                                                    // (1.97k: x >= 0.004 on all of a lawn's draw, 1 on the blades: soft
                                                    // ground for the rain, t85; the blades' depth written into y)
static HalfRT g_grassMaskB;                         // 1.97k: its copy before the blades (their feet's check reads it)
static UINT g_grassMaskW, g_grassMaskH;
static unsigned g_grassMaskFrame, g_grassSunFrame;   // frame + 1: the mask cleared / the pass before the sun done
static int g_grassState;                            // the shared parts: 0 not tried, 1 ready, 2 failed
static unsigned g_grassDrawnFrame, g_grassEarlyN[2];   // frame + 1: drawn; this log period: at the G-buffer's end, at the sun draw
static void GrassDbgSnapScene(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* scene);   // 1.98c: the grass's debug (below)
static unsigned g_grassTerrDraws, g_grassDraws;     // this log period: terrain draws, those with grass

static const char* kGrassViewSrc = R"HLSL(
Texture2D<float2> tMask : register(t0);
Texture2D<float> tDepth : register(t1);
float4 main(float4 pos : SV_Position) : SV_Target
{
    float2 m = tMask.Load(int3(pos.xy, 0));
    // 1.97f: still the lawn at the end of the G-buffer (paving, kerbs, decals drawn over it later: another depth)
    float z = tDepth.Load(int3(pos.xy, 0));
    float w = abs(z - m.y) <= max(1e-6, abs(z) * 2e-5) ? m.x : 0;
    return float4(0.15, 1, 0.1, w * 0.85);
}
)HLSL";

// at pixel shader creation: a terrain shader? (its slots by reflection)
static void GrassNotePs(const void* code, SIZE_T size, ID3D11PixelShader* ps)
{
    if (!g_reflect || !code || !ps) return;
    ID3D11ShaderReflection* r = 0;
    if (FAILED(g_reflect(code, size, __uuidof(ID3D11ShaderReflection), (void**)&r)) || !r) return;
    D3D11_SHADER_DESC sd;
    r->GetDesc(&sd);
    int tM = -1, sM = -1, t[3] = { -1, -1, -1 }, cb = -1, off = -1;
    for (UINT k = 0; k < sd.BoundResources; ++k) {
        D3D11_SHADER_INPUT_BIND_DESC b;
        if (FAILED(r->GetResourceBindingDesc(k, &b)) || !b.Name) continue;
        if (b.Type == D3D_SIT_TEXTURE) {
            if (!strcmp(b.Name, "MaskTextureSampler")) tM = b.BindPoint;
            for (int j = 0; j < 3; ++j) { char n[32]; sprintf(n, "Tiling%dTextureSampler", j + 1); if (!strcmp(b.Name, n)) t[j] = b.BindPoint; }
        } else if (b.Type == D3D_SIT_SAMPLER && !strcmp(b.Name, "MaskTextureSampler")) sM = b.BindPoint;
    }
    for (UINT c = 0; c < sd.ConstantBuffers && off < 0; ++c) {
        ID3D11ShaderReflectionConstantBuffer* cbr = r->GetConstantBufferByIndex(c);
        D3D11_SHADER_BUFFER_DESC bd;
        if (!cbr || FAILED(cbr->GetDesc(&bd))) continue;
        ID3D11ShaderReflectionVariable* v = cbr->GetVariableByName("maskTilingRatios");
        D3D11_SHADER_VARIABLE_DESC vd;
        if (!v || FAILED(v->GetDesc(&vd))) continue;
        D3D11_SHADER_INPUT_BIND_DESC b;
        if (FAILED(r->GetResourceBindingDescByName(bd.Name, &b))) continue;
        cb = b.BindPoint; off = vd.StartOffset;
    }
    r->Release();
    if (tM < 0 || sM < 0 || t[0] < 0 || off < 0 || cb == 10) return;
    LONG k = InterlockedIncrement(&g_terrN) - 1;
    if (k >= 128) { g_terrN = 128; return; }
    TerrPs& e = g_terr[k];
    e.code = malloc(size);
    if (e.code) { memcpy(e.code, code, size); e.size = size; }
    e.tM = tM; e.sM = sM; e.t[0] = t[0]; e.t[1] = t[1]; e.t[2] = t[2]; e.cb = cb; e.off = off; e.mask = 0; e.state = 0;
    MemoryBarrier();
    e.ps = ps;
    Log("grass: a terrain shader %016llx (%p): mask t%d s%d, layers t%d t%d t%d, tiling at b%d +%d", CodeHash(code, size), ps, tM, sM, t[0], t[1], t[2], cb, off);
}

// the shared parts (states, constants, the view's shader)
static bool GrassEnsure()
{
    if (g_grassState) return g_grassState == 1;
    g_grassState = 2;
    if (!g_compile || !g_reflect) return false;
    ID3DBlob *code = 0, *err = 0;
    if (SUCCEEDED(g_compile(kGrassViewSrc, strlen(kGrassViewSrc), "grassview", 0, 0, "main", "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
        g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_psGrassView);
        code->Release();
    } else if (err) { Log("grass: the view shader did not compile: %s", (const char*)err->GetBufferPointer()); err->Release(); }
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 32; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;   // (2.1.0: + GF2)
    NlBuf(__FILE__, __LINE__, &bd, 0, &g_grassCb);
    D3D11_DEPTH_STENCIL_DESC dd = {};
    dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; dd.DepthFunc = D3D11_COMPARISON_EQUAL;
    g_dev->CreateDepthStencilState(&dd, &g_grassDsEq);
    dd.DepthEnable = FALSE; dd.DepthFunc = D3D11_COMPARISON_ALWAYS;
    g_dev->CreateDepthStencilState(&dd, &g_grassDsOff);
    D3D11_BLEND_DESC bl = {};
    D3D11_RENDER_TARGET_BLEND_DESC& b = bl.RenderTarget[0];
    b.BlendEnable = TRUE; b.SrcBlend = D3D11_BLEND_SRC_ALPHA; b.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; b.BlendOp = D3D11_BLEND_OP_ADD;
    b.SrcBlendAlpha = D3D11_BLEND_ZERO; b.DestBlendAlpha = D3D11_BLEND_ONE; b.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    b.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
    g_dev->CreateBlendState(&bl, &g_grassViewBlend);
    D3D11_SAMPLER_DESC smd = {};
    smd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; smd.AddressU = smd.AddressV = smd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; smd.MaxLOD = D3D11_FLOAT32_MAX;
    g_dev->CreateSamplerState(&smd, &g_grassMaskSmp);
    if (!g_grassCb || !g_grassDsEq || !g_grassDsOff) { Log("grass: no states"); return false; }
    g_grassState = 1;
    return true;
}

// a terrain variant's mask shader: its inputs written out from its signature (register for register), the mask's uv
// from TEXCOORD0.xy (as the known variants), the tiling read from its constant buffer
static bool GrassMaskFor(TerrPs& e)
{
    if (e.state) return e.state == 1;
    e.state = 2;
    if (!e.code) return false;
    ID3D11ShaderReflection* rg = 0;
    if (FAILED(g_reflect(e.code, e.size, __uuidof(ID3D11ShaderReflection), (void**)&rg)) || !rg) return false;
    D3D11_SHADER_DESC gd;
    rg->GetDesc(&gd);
    D3D11_SIGNATURE_PARAMETER_DESC in[32];
    int n = 0;
    for (UINT k = 0; k < gd.InputParameters && n < 32; ++k) rg->GetInputParameterDesc(k, &in[n++]);
    static char src[8192];
    int L = 0;
    int reg = e.off / 16, comp = (e.off % 16) / 4;
    const char* sw = "xyzw";
    L += sprintf(src + L, "cbuffer M : register(b%d) { float4 C[%d]; };\ncbuffer GrassCB : register(b10) { float4 GF, GF2; };\n", e.cb, reg + 2);
    // (1.98c: sampled by ours, linear (s15): the game's gave squares of its mask texels: the grass in steps)
    L += sprintf(src + L, "Texture2D tM : register(t%d);\nSamplerState sM : register(s15);\nstruct In {\n", e.tM);
    const char* uvName = 0;
    const char* posName = "e0";
    char names[32][8];
    for (int k = 0; k < n; ++k) {
        const D3D11_SIGNATURE_PARAMETER_DESC& p = in[k];
        int cnt = 0;
        for (int b = 0; b < 4; ++b) cnt += (p.Mask >> b) & 1;
        const char* ty = p.ComponentType == D3D_REGISTER_COMPONENT_UINT32 ? "uint" : p.ComponentType == D3D_REGISTER_COMPONENT_SINT32 ? "int" : "float";
        sprintf(names[k], "e%d", k);
        if (p.SystemValueType == D3D_NAME_POSITION) { L += sprintf(src + L, "    float4 %s : SV_Position;\n", names[k]); posName = names[k]; }
        else L += sprintf(src + L, "    %s%s %s : %s%u;\n", ty, cnt > 1 ? (cnt == 2 ? "2" : cnt == 3 ? "3" : "4") : "", names[k], p.SemanticName, p.SemanticIndex);
        if (!_stricmp(p.SemanticName, "TEXCOORD") && p.SemanticIndex == 0 && cnt >= 2) uvName = names[k];
    }
    if (!uvName) { rg->Release(); Log("grass: a terrain shader without TEXCOORD0.xy"); return false; }
    char ratio[64];
    if (comp < 3) sprintf(ratio, "float2(C[%d].%c, C[%d].%c)", reg, sw[comp], reg, sw[comp + 1]);
    else sprintf(ratio, "float2(C[%d].w, C[%d].x)", reg, reg + 1);
    L += sprintf(src + L, "};\nfloat4 main(In i) : SV_Target\n{\n    float3 m = tM.Sample(sM, i.%s.xy * %s).xyz;\n"
                          "    m /= max(dot(m, 1), 1e-4);\n    return float4(max(dot(m, GF.xyz), 0.004), i.%s.z, max(dot(m, GF2.xyz), 0.004), 0);\n}\n", uvName, ratio, posName);
    ID3DBlob *code = 0, *err = 0;
    if (FAILED(g_compile(src, strlen(src), "grassmask", 0, 0, "main", "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
        Log("grass: a mask shader did not compile: %s\n%s", err ? (const char*)err->GetBufferPointer() : "?", src);
        if (err) err->Release();
        rg->Release();
        return false;
    }
    bool same = false;
    ID3D11ShaderReflection* ro = 0;
    if (SUCCEEDED(g_reflect(code->GetBufferPointer(), code->GetBufferSize(), __uuidof(ID3D11ShaderReflection), (void**)&ro))) {
        D3D11_SHADER_DESC a;
        ro->GetDesc(&a);
        same = a.InputParameters == gd.InputParameters;
        for (UINT k = 0; k < gd.InputParameters && same; ++k) {
            D3D11_SIGNATURE_PARAMETER_DESC p;
            ro->GetInputParameterDesc(k, &p);
            const D3D11_SIGNATURE_PARAMETER_DESC& q = in[k];
            same = p.Register == q.Register && p.Mask == q.Mask && p.SemanticIndex == q.SemanticIndex && !_stricmp(p.SemanticName, q.SemanticName);
            if (!same) Log("grass: input %u differs: ours %s%u r%u m%x, the game's %s%u r%u m%x", k, p.SemanticName, p.SemanticIndex, p.Register, p.Mask,
                           q.SemanticName, q.SemanticIndex, q.Register, q.Mask);
        }
        ro->Release();
    }
    rg->Release();
    if (same) g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &e.mask);
    code->Release();
    if (!e.mask) { Log("grass: a terrain variant (%p) not used: its inputs %s", e.ps, same ? "same, no shader" : "differ"); return false; }
    Log("grass: the mask shader for %p ready (%d inputs)", e.ps, n);
    e.state = 1;
    return true;
}

// ---------------------------------------------------------------- stage 2 (1.97g): the blades
// Before the game's sun draw (its G-buffer done): 1) every other screen pixel of the lawn (the mask, still the surface at
// the end: the final depth) back into the world by this frame's view (the terrain draw's ViewProjectionModified) and put
// into a top-down map round the camera (A: height, 1, grass share; B, C, D: the ground's o1 albedo, o3 baked light, o2);
// its mip chain fills the holes (a texel's values / A.y at the first level with any); 2) a world grid of clumps round the
// camera (fixed to the world: no swimming), each standing on the map where there is lawn, three blades of a few
// triangles made in the vertex shader, drawn into the game's G-buffer and depth (its depth test; the stencil the lawn's):
// the game's lighting, shadows and ours light them as the ground under them.
static const int P_GRASS_DIST = 262, P_GRASS_DENS = 263, P_GRASS_HEIGHT = 264, P_GRASS_NEAR = 291;
static const UINT kGmSize = 512;
static float g_grassVP[16];
static unsigned g_grassVPFrame;                      // frame + 1: the view of this frame's main G-buffer read
static ID3D11RenderTargetView* g_grassGb[4];         // this frame's G-buffer targets and depth (held to the sun draw)
static ID3D11DepthStencilView* g_grassGbDsv;
static ID3D11DepthStencilView* g_grassGbDsvW;   // 1.98c: a writable view of its depth (the game's is read-only)
static unsigned g_grassGbFrame;
static ID3D11Resource* g_grassGbRes[4];              // views of ours on its targets (to read the ground)
static ID3D11ShaderResourceView* g_grassGbSrv[4];
static ID3D11DepthStencilState* g_grassDsDraw;       // the terrain's depth test, written, no stencil
static ID3D11RasterizerState* g_grassRs;
static ID3D11Buffer* g_grassFcb;
static HalfRT g_gm[4];
static HalfRT g_gmC[4], g_gmP[4];                   // 1.97p: this frame's ground (no mips); the last frame's map (swapped)
static ID3D11VertexShader* g_vsGrassFull;
static ID3D11PixelShader* g_psGrassKeep;
static ID3D11PixelShader* g_psGrassClear;           // 1.98c: the picture under the blades cleared (before the sun)
static ID3D11PixelShader* g_psGrassTrail;           // 2.2.0-dev.132: the tyres' trail map (GrassTrail)
static const UINT kGtSize = 512;
static const float kGtExt = 128.0f;
static HalfRT g_gt[2];
static int g_gtCur = -1, g_gtFailed;
static float g_gtCorner[2];
static ID3D11Texture2D* g_grassDepthC;              // 1.97p: the depth copied for the blades' feet (when the depth read is
static ID3D11ShaderResourceView* g_grassDepthCSrv;  // the one they write: it could not be read while written)
static ID3D11SamplerState* g_grassSmp;
// 1.97o: the map's place for the rain's passes (t87: corner x, z, 1 / extent, on; the map A at t86): the lawns by their
// world place (the depth's match on the screen let puddles through)
static ID3D11Buffer* g_grassSoftBuf;
static ID3D11ShaderResourceView* g_grassSoftSrv;
static unsigned g_grassMapFrame;                    // frame + 1: the map made
static unsigned g_grassSoftN[3];                    // GrassSoftBind's calls, with no mask, with no map (the log)
static ID3D11VertexShader *g_vsGrassScatter, *g_vsGrassBlade;
static ID3D11PixelShader *g_psGrassScatter, *g_psGrassBlade;
static int g_grassDrawState;                         // 0 not tried, 1 ready, 2 failed
// 1.98c: the tiles of clumps seen (8 x 8 cells; per instance, a step of 64), the blades' corners shared (indexed)
static const int kGrassTileMax = 65536;   // (1.98c: the first ring up to 50 m)
static ID3D11Buffer *g_grassTileVb, *g_grassIb;
static ID3D11InputLayout* g_grassIl;
static unsigned g_grassTiles[2];                     // the last frame's tiles drawn, of all (the log)
static unsigned g_grassInst;                         // the last frame's clumps (instances), for the log

static const char* kGrassDrawSrc = R"HLSL(
cbuffer GrassF : register(b0) { float4 R0, R1, R2, ZW, I0, I1, I2, SC, MP, CAM, PRM, WND, LV, LB, CR0, CR1, TR0, TR1, TR2, TR3; };
// 2.2.0-dev.132 (GrassTrail): TR0 the trail map's corner x, z, its texel (m), texels; TR1 the last map's corner from
// this one's (texels) x, z, the press lost this frame, stamp (1); TR2 the car x, y, z, its travel this frame along its
// length; TR3 its motion x, z (unit), the tyres' half track, the blades read it (1)
Texture2D<float4> tTrail : register(t6);
// CR0: the player's car's place, on (w); CR1: its side axis x, z, its forward axis x, z (unit, flat)
// SC: screen w, h, 1/w, 1/h; MP: the map's corner x, z, 1/extent, texels; CAM: eye, radius; PRM: spacing, grid, seconds,
// height; WND: wind x, z (m/s), the scatter's corner; LV: the ring's handover start, its outer radius, its level, the blades' width x
Texture2D<float2> tMask : register(t0);
Texture2D<float> tDepth : register(t1);
Texture2D tG1 : register(t2);
Texture2D tG3 : register(t3);
Texture2D tG2 : register(t4);
Texture2D tG0 : register(t5);
Texture2D tA : register(t0);
Texture2D tB : register(t1);
Texture2D tC : register(t2);
Texture2D tD : register(t3);
Texture2D<float2> tMaskB : register(t4);
Texture2D<float> tDepthB : register(t5);
SamplerState sLinG : register(s0);

struct SO { float4 pos : SV_Position; float4 a : TEXCOORD0; float4 b : TEXCOORD1; float4 c : TEXCOORD2; float4 d : TEXCOORD3; };
struct MO { float4 a : SV_Target0; float4 b : SV_Target1; float4 c : SV_Target2; float4 d : SV_Target3; };
SO vsScatter(uint id : SV_VertexID)
{
    SO o = (SO)0;
    o.pos = float4(-2, -2, 0.5, 1);
    // (1.98c: every 4th pixel each way, from a corner that turns over 4 frames (WND.zw): the even ones as before in 4
    // frames; the map keeps them)
    uint w4 = ((uint)SC.x + 3) >> 2;
    int2 px = int2(id % w4, id / w4) * 4 + int2(WND.zw);
    if (any(px >= (int2)SC.xy)) return o;
    float2 m = tMask.Load(int3(px, 0));
    float z = tDepth.Load(int3(px, 0));
    bool lawn = m.x >= 0.02 && abs(z - m.y) <= max(1e-6, abs(z) * 2e-5);   // (not paving, kerbs drawn over it)
    // 1.97m: other ground seen (facing up: paving, roads, a car's roof) put in as not lawn: the map tells it from ground
    // not seen (behind the car the coarse levels had grown grass on the paving)
    float4 g0 = tG0.Load(int3(px, 0));
    if (!lawn && (z >= 0.99999 || g0.y * 2 - 1 < 0.7)) return o;
    float2 ndc = (px + 0.5) * SC.zw * float2(2, -2) + float2(-1, 1);
    float d = (ZW.y - z * ZW.w) / (z * ZW.z - ZW.x);
    float wc = d * ZW.z + ZW.w;
    float3 b = float3(ndc.x * wc - R0.w, ndc.y * wc - R1.w, d - R2.w);
    float3 p = float3(dot(I0.xyz, b), dot(I1.xyz, b), dot(I2.xyz, b));
    float2 uv = (p.xz - MP.xy) * MP.z;
    if (any(uv <= 0) || any(uv >= 1)) return o;
    o.pos = float4(uv.x * 2 - 1, 1 - uv.y * 2, 0.5, 1);
    // A: height, seen, lawn, gloss code (o0.w); B, C: o1, o3; D: o2's rgb, the grass share (1.97m: the lawn's values
    // divided by A.z, the lawn's weight; the share was A.z)
    if (lawn) {
        o.a = float4(p.y, 1, 1, g0.w);
        o.b = tG1.Load(int3(px, 0));
        o.c = tG3.Load(int3(px, 0));
        o.d = float4(tG2.Load(int3(px, 0)).rgb, m.x);
    } else o.a = float4(0, 1, 0, 0);
    return o;
}
MO psScatter(SO i) { MO o; o.a = i.a; o.b = i.b; o.c = i.c; o.d = i.d; return o; }
// 2.2.0-dev.132 (GrassTrail): the tyres' trail in the grass, 512^2 of 0.25 m round the camera (the last map moved with
// its corner): x the press (1 flat .. 0 risen; it falls by TR1.z a frame), yz the way they were pushed x the press, w
// the ground's height there x the press (filtered: their means stay right). The player's car stamps its tyres' two
// strips (1) and the ground under its body between them (0.35), from where it was a frame ago to where it is
Texture2D<float4> tTrPrev : register(t0);
float4 psTrail(float4 pos : SV_Position) : SV_Target
{
    int2 q = int2(pos.xy) + int2(TR1.xy);
    float4 o = any(q < 0) || any(q >= (int)TR0.w) ? 0 : tTrPrev.Load(int3(q, 0));
    if (o.x > 0) { float np = max(o.x - TR1.z, 0); o *= np / o.x; }
    if (TR1.w > 0.5) {
        float2 w = TR0.xy + pos.xy * TR0.z;
        float2 l = w - TR2.xz;
        float lx = dot(l, CR1.xy), lz = dot(l, CR1.zw);
        float d = TR2.w;
        float lo = -1.45 + min(0, -d), hi = 1.45 + max(0, -d);
        float inLen = saturate(0.5 - (lo - lz) / TR0.z) * saturate(0.5 - (lz - hi) / TR0.z);
        float tyre = saturate(0.5 - (abs(abs(lx) - TR3.z) - 0.14) / TR0.z);
        float body = saturate(0.5 - (abs(lx) - TR3.z) / TR0.z) * 0.35;
        float s = inLen * max(tyre, body);
        if (s > o.x + 0.01) o = float4(s, TR3.xy * s, TR2.y * s);
    }
    return o;
}
// 1.98c: the picture under the blades cleared before the game's sun draw: it had already drawn there (by the depth
// without them) the sky, the roads' and the cars' reflections; the sun's light is added to it: they showed through
// the blades (view 7 too). A blade's pixel: the mask's depth changed by the blades (its copy before them at t4)
float4 psClear(float4 pos : SV_Position) : SV_Target
{
    int3 p = int3(pos.xy, 0);
    float2 a = tMask.Load(p), b = tMaskB.Load(p);
    if (a.x < 0.999 || abs(a.y - b.y) <= max(1e-7, abs(a.y) * 1e-6)) discard;
    return 0;
}
// 1.97p: the map kept over the frames: this frame's ground (t0..t3) + the last map's (t4..t7, moved by LB.zw texels with
// the map's corner) x 0.8. Each frame's map was only what the screen showed that frame: the blades' heights and colours
// changed as the camera moved (blades jumping, their light switching in soft squares)
Texture2D tPA : register(t4);
Texture2D tPB : register(t5);
Texture2D tPC : register(t6);
Texture2D tPD : register(t7);
float4 vsFull(uint id : SV_VertexID) : SV_Position
{
    float2 t = float2((id << 1) & 2, id & 2);
    return float4(t * float2(2, -2) + float2(-1, 1), 0.5, 1);
}
MO psKeep(float4 pos : SV_Position)
{
    int3 p = int3(pos.xy, 0), q = int3(int2(pos.xy) + int2(LB.zw), 0);
    MO o;
    o.a = tA.Load(p) + tPA.Load(q) * 0.8;
    o.b = tB.Load(p) + tPB.Load(q) * 0.8;
    o.c = tC.Load(p) + tPC.Load(q) * 0.8;
    o.d = tD.Load(p) + tPD.Load(q) * 0.8;
    return o;
}

uint H(int2 c, uint k)
{
    uint h = (uint)c.x * 73856093u ^ (uint)c.y * 19349663u ^ (k + 1u) * 83492791u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; h *= 0x27d4eb2du; h ^= h >> 16;
    return h;
}
float Hf(int2 c, uint k) { return (H(c, k) & 0xffffu) / 65535.0; }
// 1.97l: smooth value noise (the lawn's patches of taller and shorter grass)
float VN(float2 p, uint k)
{
    int2 i = int2(floor(p));
    float2 f = p - floor(p);
    f = f * f * (3 - 2 * f);
    return lerp(lerp(Hf(i, k), Hf(i + int2(1, 0), k), f.x), lerp(Hf(i + int2(0, 1), k), Hf(i + int2(1, 1), k), f.x), f.y);
}
float4 WorldToClip(float3 p)
{
    float d = dot(R2.xyz, p) + R2.w;
    return float4(dot(R0.xyz, p) + R0.w, dot(R1.xyz, p) + R1.w, d * ZW.x + ZW.y, d * ZW.z + ZW.w);
}
static const float2 kV[5] = { float2(-1, 0), float2(1, 0), float2(-0.75, 0.45), float2(0.75, 0.45), float2(0, 1) };
struct BO { float4 pos : SV_Position; float4 n : TEXCOORD0; float4 alb : TEXCOORD1; float4 lit : TEXCOORD2; float4 spec : TEXCOORD3; };
struct GO { float4 o0 : SV_Target0; float4 o1 : SV_Target1; float4 o2 : SV_Target2; float4 o3 : SV_Target3; float4 o4 : SV_Target4; };
)HLSL" R"HLSL(   // (1.98c: split: MSVC takes 16 KB a literal)
BO vsBlade(uint vid : SV_VertexID, uint inst : SV_InstanceID, uint2 tile : TILE)
{
    BO o = (BO)0;
    int N = (int)PRM.y;
    float s = PRM.x;
    uint lk = (uint)LV.z * 256u;   // (1.97h: each ring its own clumps)
    // 1.98c: the clumps by tiles of 8 x 8 cells, those GrassDraw found in the ring and the view (64 instances a tile; all
    // N x N were drawn: two thirds of them behind the camera or outside the ring)
    int2 local = int2(tile) * 8 + int2(inst & 7u, (inst >> 3) & 7u);
    if (any(local >= N)) return o;
    int2 cell = int2(floor(CAM.xz / s)) - (N >> 1) + local;
    float2 xz = (cell + float2(Hf(cell, lk), Hf(cell, lk + 1))) * s;
    float dist = length(xz - CAM.xz);
    // 1.97h: rings of coarser clumps further out, handed over dithered across the last fifth of a ring
    float band = LV.y * 0.4;   // (1.98c: 0.2: the hand-over over 2 m at 10 m was seen as "a wave" riding ahead)
    if (dist > LV.y || dist > CAM.w) return o;
    // 1.97p: each clump grows in / shrinks out over a few tens of cm round its own distance in the band (it popped in and
    // out there as the camera moved)
    // 1.98c: swapped, not grown: each clump in the band is there at its full height or not, by its own distance in it
    // (the coarse ones sinking into the ground and the fine ones growing up as the car came on: "a wave", the user)
    float hk = 1;
    if (LV.z > 0) {
        float lb = LV.x * (0.4 / 0.6);   // (1.98c: a ring from 0.6 of the inner's radius, as wide as its band)
        if (dist < LV.x + (0.05 + 0.9 * Hf(cell, lk + 40)) * lb) return o;
    }
    if (LV.y < CAM.w && dist > LV.y - band + (0.05 + 0.9 * Hf(cell, lk + 41)) * band) return o;
    // 2.2.0-dev.131: the whole clump dropped where the map has no lawn round it: its level 4 (16 texels a side, 6 m at
    // 100 m) filtered at the clump's place (its 4 nearest: a clump, under a metre across, lies within them). The levels
    // are means: none there, none finer. Each blade's vertex (a far clump: 32 x 3) did up to ~6 map loads to find that
    // (the far rings were 0.8 of the grass's 1.2 ms, dev.130's bench); WND.w 1: not (PerfTest 21)
    if (WND.w < 0.5) {
        float2 uvC = (xz - MP.xy) * MP.z;
        if (all(uvC > 0) && all(uvC < 1) && tA.SampleLevel(sLinG, uvC, 4).z <= 1e-6) return o;
    }
    // (1.97i: the far rings' blades one triangle; 1.98c: indexed: a near blade's 3 triangles share its 5 corners)
    uint vpb = (uint)LB.y, k = vid / vpb, v = vid % vpb;
    uint q0 = lk + 3 + k * 7;
    float2 bp = xz + (float2(Hf(cell, q0 + 1), Hf(cell, q0 + 2)) - 0.5) * s * 0.9;
    float2 uv = (bp - MP.xy) * MP.z;
    if (any(uv <= 0) || any(uv >= 1)) return o;
    int2 t = int2(uv * MP.w);
    float4 a = 0;
    int L = 0;
    [loop] for (; L < 5; ++L) { a = tA.Load(int3(t >> L, L)); if (a.y > 1e-4) break; }
    if (a.y <= 1e-4) return o;   // nothing seen round here
    // 1.98c: the lawn's height, share and colours from the first level with lawn: at a kerb the finest texel with ground
    // seen may hold none (0.4 m): the blades there were dropped by it before their feet's screen test, squares cut into
    // the lawn's edge ("squares", the user). Where the foot is seen the screen's mask alone decides now
    int Lh = L;
    float4 h = a;
    [loop] while (h.z <= 1e-4 && Lh < 4) { ++Lh; h = tA.Load(int3(t >> Lh, Lh)); }
    if (h.z <= 1e-4) return o;   // no lawn round here
    float lawnK = a.z / a.y;     // the lawn's part of the ground seen round here
    float share = tD.Load(int3(t >> Lh, Lh)).w / h.z;   // the grass share of the lawn there (the map's texel)
    // (1.98c: filtered between the texels: on a slope the blades stood in steps of the map's texel, 0.4 m at 100 m)
    float4 ah = tA.SampleLevel(sLinG, uv, Lh);
    float gy = ah.z > 1e-5 ? ah.x / ah.z : h.x / h.z;
    // 1.97h: the blade's foot on the screen: where it is seen it must be lawn there (the coarse levels of the map spread
    // the lawn a metre past its kerbs); where it is hidden or off the screen the map is trusted near its own texels only
    float3 foot = float3(bp.x, gy, bp.y);
    float4 fc = WorldToClip(foot);
    bool seen = false, behind = false;
    // 1.98c: GrassDebug 16: the blades not dropped but coloured by why they would be (wc), kept ones green (seen: the
    // screen's mask) or yellow (the map's)
    bool why = ((uint)(WND.z + 0.5) & 128u) != 0;
    float3 wc = 0;
    if (fc.w > 0.05 && all(abs(fc.xy) < fc.w)) {
        int2 px = int2((fc.xy / fc.w * float2(0.5, -0.5) + 0.5) * SC.xy);
        float zp = tDepthB.Load(int3(px, 0));
        float dp = (ZW.y - zp * ZW.w) / (zp * ZW.z - ZW.x);   // the surface seen there, along the view
        float db = dot(R2.xyz, foot) + R2.w;
        float tol = 0.2 + db * 0.015;
        if (dp > db - tol) {
            float2 m = tMaskB.Load(int3(px, 0));
            if (m.x < 0.02) wc = float3(1, 0, 0);                                         // not lawn on the screen
            else if (abs(zp - m.y) > max(1e-6, abs(zp) * 2e-5)) wc = float3(0, 0, 1);     // the lawn's depth not this
            else if (dp > db + tol * 3) wc = float3(0, 1, 1);                             // the ground seen far behind it
            if (any(wc > 0) && !why) return o;
            seen = all(wc == 0);
            if (seen) share = m.x;   // (1.98c: the screen's, at its foot: the map's texel (0.4-1.6 m) made squares, "a staircase")
        } else behind = dp < db - 0.5;   // (1.97l: behind a car, a post: no ground seen there; the map's holes filled)
    }
    // 1.98c: an unseen foot (GrassDebug 16 showed them, yellow: round the car's outline on the road, on the kerb at the
    // screen's bottom: "sticking"; magenta: real lawn cut along the screen's bottom). Just off the screen's edge: the
    // screen's mask at the nearest edge pixel says. Else the map: its finest level only (behind a car or a post one
    // coarser), and the lawn's part of the ground there, filtered between its texels, must be most of it (any lawn in a
    // 0.4-1.6 m texel let the blades spread past the kerbs)
    bool edgeLawn = false;
    if (!seen && all(wc == 0) && fc.w > 0.05 && !all(abs(fc.xy) < fc.w) && all(abs(fc.xy) < fc.w * 1.3)) {
        float2 ndc = clamp(fc.xy / fc.w, -0.998, 0.998);
        int2 px = int2((ndc * float2(0.5, -0.5) + 0.5) * SC.xy);
        float zp = tDepthB.Load(int3(px, 0));
        float2 m = tMaskB.Load(int3(px, 0));
        edgeLawn = m.x >= 0.02 && abs(zp - m.y) <= max(1e-6, abs(zp) * 2e-5);
        if (edgeLawn) share = m.x;
    }
    float4 af = tA.SampleLevel(sLinG, uv, L);
    float fr = af.y > 1e-5 ? af.z / af.y : 0;
    bool mapOk = a.z > 1e-4 && L <= (behind ? 1 : 0) && fr >= (L == 0 ? 0.5 : 0.8);
    if (!seen && all(wc == 0) && !edgeLawn && !mapOk) { if (!why) return o; wc = float3(1, 0, 1); }
    float shK = saturate((share - Hf(cell, lk + 2)) * 8);
    if (shK <= 0 && all(wc == 0)) { if (!why) return o; wc = float3(1, 0.5, 0); }   // (1.97p: shorter near its edge, not on / off)
    if (why) { if (all(wc == 0)) wc = seen ? float3(0, 0.6, 0) : edgeLawn ? float3(1, 1, 1) : float3(1, 1, 0); shK = 1; }
    // 1.97j: the ground's colours from half a metre round (mip 2 or coarser): one texel's was the last screen pixel put
    // there, another each frame as the camera moved: the blades flickered ("a disco")
    // (1.97k: filtered: a texel's square showed, switching as the camera moved; the map's corner moves by 16 texels)
    float Lc = clamp(max(L, Lh), 2, 4);
    float4 ac = tA.SampleLevel(sLinG, uv, Lc);
    ac.z = max(ac.z, 1e-5);
    float4 gb = tB.SampleLevel(sLinG, uv, Lc) / ac.z, gc = tC.SampleLevel(sLinG, uv, Lc) / ac.z, gd = tD.SampleLevel(sLinG, uv, Lc) / ac.z;
    float ang = Hf(cell, q0) * 6.2832;
    float2 dir = float2(cos(ang), sin(ang));
    float fade = saturate((CAM.w - dist) / (CAM.w * 0.25));
    // (1.98c: the far edge thins out clump by clump (each grows in over a short span) instead of all of them shrinking with
    // the distance: a slope of height that rode ahead with the car, "a wave")
    if (fade < Hf(cell, lk + 42)) return o;   // (1.98c: no shrinking there either)
    float fk = 1;
    float ht = (0.14 + 0.24 * Hf(cell, q0 + 3)) * PRM.w * fk * hk * shK;
    // 1.97l: patches: taller and shorter grass a few metres across, now and then a tall tuft
    float patch = VN(bp / 4.5, 900) * 0.65 + VN(bp / 1.4, 901) * 0.35;
    ht *= lerp(0.45, 1.65, smoothstep(0.15, 0.85, patch));
    if (Hf(cell, lk + 50) < 0.04) ht *= 1.7;
    float wd = (0.012 + 0.012 * Hf(cell, q0 + 4)) * LV.w;
    // 1.98c: no thinner than about a pixel there (thinner, the blades crawled between the pixels as the camera moved:
    // "a pixel ripple" in the sun, where their light differs blade to blade)
    wd = max(wd, 1.2 * max(fc.w, 0.1) / (length(R0.xyz) * SC.x));
    float2 kv = kV[vpb < 5 ? (v == 2 ? 4 : v) : v];
    float tt = kv.y;
    float ph = dot(bp, float2(0.37, 0.23));
    float2 lean = float2(-dir.y, dir.x) * (Hf(cell, q0 + 5) - 0.5) * 0.5;
    lean += WND.xy * (0.035 * (0.65 + 0.35 * sin(PRM.z * 1.7 + ph * 2.0)));
    lean += float2(sin(PRM.z * 2.9 + ph * 5.1), cos(PRM.z * 2.3 + ph * 4.3)) * 0.05;
    float ll = length(lean);
    if (ll > 0.8) lean *= 0.8 / ll;
    // 2.2.0-dev.132 (GrassTrail): where the tyres went: flat along their way, rising back as the press fades (flat
    // while it is over 0.6, then up); not where the trail's ground lies 2 m off this blade's (a bridge, a jump)
    if (TR3.w > 0.5) {
        float2 tuv = (bp - TR0.xy) / (TR0.z * TR0.w);
        if (all(tuv > 0) && all(tuv < 1)) {
            float4 tr = tTrail.SampleLevel(sLinG, tuv, 0);
            if (tr.x > 0.02 && abs(foot.y - tr.w / tr.x) < 2.0) {
                float pk = smoothstep(0, 0.6, tr.x);
                float2 dw = tr.yz / max(length(tr.yz), 1e-4);
                lean = lerp(lean, dw * 1.25, pk);
                ht *= lerp(1, 0.3, pk);
            }
        }
    }
    // 1.97l: the player's car: the grass under it pressed flat, round it pushed aside (a box 2.1 x 4.6 m)
    if (CR0.w > 0.5 && abs(foot.y - CR0.y) < 2.5) {
        float2 rel = bp - CR0.xz;
        float2 l = float2(dot(rel, CR1.xy), dot(rel, CR1.zw));
        float2 q = abs(l) - float2(1.05, 2.3);
        float sd = length(max(q, 0)) + min(max(q.x, q.y), 0);
        float k = saturate(1 - sd / 0.7);
        float2 gl = q.x > q.y ? float2(sign(l.x), 0) : float2(0, sign(l.y));
        if (sd > 0) gl = max(q, 0) * sign(l) / max(length(max(q, 0)), 1e-4);
        float2 away = gl.x * CR1.xy + gl.y * CR1.zw;
        lean = lerp(lean, away * 1.3, k * k);
        ht *= lerp(1, 0.25, saturate(-sd / 0.25 + 0.2));
    }
    float3 p = foot + float3(dir.x, 0, dir.y) * (kv.x * wd);
    p.y += tt * ht * (1 - 0.35 * dot(lean, lean));
    p.xz += lean * ht * tt * tt;
    float3 T = normalize(float3(lean.x * 2 * tt * ht, ht + 1e-4, lean.y * 2 * tt * ht));
    float3 n = normalize(cross(float3(dir.x, 0, dir.y), T));
    // 1.97j: its side fixed in the world (it was turned to the camera: flipped as the camera moved), mostly up (the
    // lawn's light, the blade's shape a little)
    if (Hf(cell, q0 + 6) < 0.5) n = -n;
    // (1.98c: and the more so further out: blade to blade the sun's light differed, a ripple of light and dark there)
    n = normalize(n * lerp(0.4, 0.12, saturate(dist / 25)) + float3(0, 1, 0));
    o.pos = WorldToClip(p);
    o.n = float4(n, max(ac.w / ac.z, 0.75));   // (1.98c: a broad highlight at most: a wet road's sharp one glinted blade to blade)
    float var = 1 + (Hf(cell, q0 + 4) - 0.5) * 0.3 * saturate(1.2 - dist / 30);   // (1.98c: the blade's own shade, less further out)
    o.alb = float4(gb.rgb * lerp(0.88, 1.08, tt) * var, gb.a * lerp(0.75, 1, tt));   // (1.97i: the roots less dark)
    o.lit = float4(gc.rgb * lerp(0.85, 1, tt), gc.a);
    o.spec = float4(gd.rgb * 0.08, 1);   // (1.97h: matte: the ground's specular made the blades shine with the sky)
    // (1.98c: the debug, GrassDebug: one value at a time: 1 the albedo magenta, 2 the additive (G3) magenta, 4 the normal
    // up, 8 the albedo's alpha (the game's AO / sun term) 1, 16 the additive's alpha (the material's flag) 1, 32 matte
    // (gloss 1 = power 1, no specular), 64 no additive)
    uint dbg = (uint)(WND.z + 0.5);
    if (dbg & 1u) o.alb.rgb = float3(1, 0, 1);
    if (dbg & 2u) o.lit.rgb = float3(1, 0, 1);
    if (dbg & 64u) o.lit.rgb = 0;
    if (dbg & 4u) o.n.xyz = float3(0, 1, 0);
    if (dbg & 8u) o.alb.a = 1;
    if (dbg & 16u) o.lit.a = 1;
    if (dbg & 32u) { o.n.w = 1; o.spec = float4(0, 0, 0, 1); }
    if (why) { o.alb.rgb = wc; o.lit.rgb = wc * 0.5; }
    return o;
}
GO psBlade(BO i)
{
    GO o;
    o.o0 = float4(normalize(i.n.xyz) * 0.5 + 0.5, i.n.w);   // (1.97i: w the ground's: 0 made them mirrors, 2^11)
    o.o1 = i.alb; o.o2 = i.spec; o.o3 = i.lit;
    o.o4 = float4(1, i.pos.z, 0, 0);   // (1.97k: the mask: soft ground here, its depth the blade's)
    return o;
}
)HLSL";

// ---------------------------------------------------------------- 2.2.0-dev.384: grass clumps (GRASS_PLAN.md)
// The first ring (to GrassNear) as clumps instead of blades: small patches of Poly Haven (CC0) grass scans baked into 3
// crossed cards each (tools/grass_bake.py, grass_export.py), from scripts\NewLook_grass\ (grass.bin, grass_c.dds albedo +
// alpha, grass_n.dds card normal + AO). Placed on the same lawn map and screen test as the blades, a clump a cell of
// 0.35 m / sqrt(GrassClumpDensity); kinds: grass (short / mid / tall by the patch noise), weedy (in patches), bushes
// (GrassBushes, only where the lawn is wide). Written into the G-buffer as the blades (the game's and our light).
static const int P_GRASS_CLUMPS = 695, P_GRASS_CLDENS = 696, P_GRASS_BUSH = 697, P_GRASS_CLLIGHT = 698;
// (2.2.0-dev.385: GrassClumps 0 blades, 1 mixed (clumps to GrassNear, blades past), 2 clumps everywhere: ring l a cell
// of sC x 1.41^l, the grass cards x 1.41^l wide; GrassClumpLight 698: their normals drawn to up, the shade side lit)
// (dev.386: placed by the lawn's map only; rings nested (sC x 2^l, a subset of the nearer's), cards wider by the
// distance; bushes a layer of their own on a 3 m world grid; card pixels over no lawn cut; bushes x 0.7)
static const int kClV = 12, kClMax = 8;   // a clump's corners (3 cards), types at most
static int g_clState;                       // 0 not tried, 1 ready, 2 failed (the blades as before)
static ID3D11VertexShader* g_vsClump;
static ID3D11PixelShader* g_psClump;
static ID3D11Buffer *g_clMeshCb, *g_clIb;
static ID3D11InputLayout* g_clIl;
static ID3D11ShaderResourceView *g_clTexC, *g_clTexN;
static ID3D11SamplerState* g_clSmp;

static const char* kGrassClumpSrc = R"HLSL(
// CM: a type's 12 corners, 2 rows each: (x, y up, z, bend 0 root .. 1 top), (u, v, the card's right x, z)
// CT[0..2]: the types of the grass, weedy, bush kinds (up to 4 each); CT[3]: their counts
cbuffer GrassMesh : register(b1) { float4 CM[192]; float4 CT[4]; };
Texture2D tClC : register(t7);
Texture2D tClN : register(t8);
SamplerState sCl : register(s1);
struct CO { float4 pos : SV_Position; float4 uv : TEXCOORD0; float4 r : TEXCOORD1; float4 alb : TEXCOORD2; float4 lit : TEXCOORD3; float4 spec : TEXCOORD4; float4 w : TEXCOORD5; };
float Pick4(float4 v, int i) { return i <= 0 ? v.x : i == 1 ? v.y : i == 2 ? v.z : v.w; }
CO vsClump(uint vid : SV_VertexID, uint inst : SV_InstanceID, uint2 tile : TILE)
{
    CO o = (CO)0;
    int N = (int)PRM.y;
    float s = PRM.x;
    // dev.386: LB.z the bushes' own layer (a 3 m world grid: a bush's place and look fixed). The grass rings share one
    // hash: ring l's cell (2^l of the first's) is the first ring's cell at its corner, so its clumps are a subset of the
    // nearer ring's, as they were, and the handover (both sides the same key) passes them over unchanged
    bool bushL = LB.z > 0.5;
    uint lk = (bushL ? 9u : 8u) * 256u;
    int2 local = int2(tile) * 8 + int2(inst & 7u, (inst >> 3) & 7u);
    if (any(local >= N)) return o;
    int2 cell = int2(floor(CAM.xz / s)) - (N >> 1) + local;
    float s0 = s;
    if (!bushL && LV.z > 0) { int sh = 1 << (int)LV.z; cell *= sh; s0 = s / sh; }
    float2 bp = (cell + (bushL ? 0.15 : 0.1) + (bushL ? 0.7 : 0.8) * float2(Hf(cell, lk), Hf(cell, lk + 1))) * s0;
    float dist = length(bp - CAM.xz);
    float band = LV.y * 0.4;
    if (dist > LV.y || dist > CAM.w) return o;
    if (LV.z > 0) {   // (dev.385: GrassClumps 2: the ring's inner handover, as the blades'; dev.386: the outer's key)
        float lb = LV.x * (0.4 / 0.6);
        if (dist < LV.x + (0.05 + 0.9 * Hf(cell, lk + 41)) * lb) return o;
    }
    if (LV.y < CAM.w && dist > LV.y - band + (0.05 + 0.9 * Hf(cell, lk + 41)) * band) return o;
    float2 uv = (bp - MP.xy) * MP.z;
    if (any(uv <= 0) || any(uv >= 1)) return o;
    if (WND.w < 0.5 && tA.SampleLevel(sLinG, uv, 4).z <= 1e-6) return o;
    int2 t = int2(uv * MP.w);
    float4 a = 0;
    int L = 0;
    [loop] for (; L < 5; ++L) { a = tA.Load(int3(t >> L, L)); if (a.y > 1e-4) break; }
    if (a.y <= 1e-4) return o;
    int Lh = L;
    float4 h = a;
    [loop] while (h.z <= 1e-4 && Lh < 4) { ++Lh; h = tA.Load(int3(t >> Lh, Lh)); }
    if (h.z <= 1e-4) return o;
    float share = tD.Load(int3(t >> Lh, Lh)).w / h.z;
    float4 ah = tA.SampleLevel(sLinG, uv, Lh);
    float gy = ah.z > 1e-5 ? ah.x / ah.z : h.x / h.z;
    float3 foot = float3(bp.x, gy, bp.y);
    // dev.386: where they stand from the lawn's map only (kept over the frames, the world's): the blades' screen test
    // changed frame to frame at the lawn's edges and the screen's (the clumps there "come and go", the user)
    float4 af = tA.SampleLevel(sLinG, uv, L);
    float fr = af.y > 1e-5 ? af.z / af.y : 0;
    // (dev.387: looser: psClump cuts the edge. dev.389: looser still, and the share from the map's level 2 (4 x 4
    // texels): the map's scatter moves on a 4-frame cycle, values at a threshold flipped: clumps in small beds came and
    // went ~4 times a second, the user)
    if (!(a.z > 1e-4 && L <= 1 && fr >= 0.1)) return o;
    float4 a2 = tA.SampleLevel(sLinG, uv, max(Lh, 2));
    if (a2.z > 1e-4) share = tD.SampleLevel(sLinG, uv, max(Lh, 2)).w / a2.z;
    float shK = saturate((share - 0.6 * Hf(cell, lk + 2)) * 8);
    if (shK <= 0) return o;
    float fade = saturate((CAM.w - dist) / (CAM.w * 0.25));
    if (fade < Hf(cell, lk + 42)) return o;
    // the type: bushes where the lawn is wide (its level 2, ~1.6 m, all lawn), weedy in patches, else grass short / mid /
    // tall by the patch noise (the types of a kind in the file's order)
    float patch = VN(bp / 4.5, 900) * 0.65 + VN(bp / 1.4, 901) * 0.35;
    float4 l2 = tA.SampleLevel(sLinG, uv, 2);
    bool roomy = l2.y > 1e-4 && l2.z / l2.y > 0.9 && shK >= 1;
    int ty = -1;
    float kind = 0;
    if (bushL) {   // (dev.386: bushes only in their layer, LV.w of its 3 m cells where the lawn is wide)
        if (CT[3].z <= 0 || !roomy || Hf(cell, lk + 60) >= LV.w) return o;
        ty = (int)Pick4(CT[2], min((int)(Hf(cell, lk + 61) * CT[3].z), 3)); kind = 2;
    } else if (CT[3].y > 0 && Hf(cell, lk + 62) < 0.3 * smoothstep(0.5, 0.75, VN(bp / 3.0, 902))) {
        ty = (int)Pick4(CT[1], min((int)(Hf(cell, lk + 63) * CT[3].y), 3)); kind = 1;
    } else if (CT[3].x > 0) {
        ty = (int)Pick4(CT[0], min((int)(saturate(patch + (Hf(cell, lk + 64) - 0.5) * 0.4) * 0.999 * CT[3].x), 3));
    }
    if (ty < 0) return o;
    // the ground's colours from half a metre round (as the blades)
    float Lc = clamp(max(L, Lh), 2, 4);
    float4 ac = tA.SampleLevel(sLinG, uv, Lc);
    ac.z = max(ac.z, 1e-5);
    float4 gb = tB.SampleLevel(sLinG, uv, Lc) / ac.z, gc = tC.SampleLevel(sLinG, uv, Lc) / ac.z, gd = tD.SampleLevel(sLinG, uv, Lc) / ac.z;
    float sc = kind > 1.5 ? 0.85 + 0.45 * Hf(cell, lk + 5)
                          : PRM.w * 1.1 * (0.85 + 0.3 * Hf(cell, lk + 5)) * lerp(0.75, 1.25, smoothstep(0.15, 0.85, patch));
    // (dev.387: no size from the share: it moves with the map, the clumps twitched)
    float ph = dot(bp, float2(0.37, 0.23));
    float2 lean = WND.xy * (0.035 * (0.65 + 0.35 * sin(PRM.z * 1.7 + ph * 2.0)));
    lean += float2(sin(PRM.z * 2.9 + ph * 5.1), cos(PRM.z * 2.3 + ph * 4.3)) * 0.04;
    float ll = length(lean);
    if (ll > 0.8) lean *= 0.8 / ll;
    float hk = 1;
    if (TR3.w > 0.5) {   // the tyres' trail (as the blades)
        float2 tuv = (bp - TR0.xy) / (TR0.z * TR0.w);
        if (all(tuv > 0) && all(tuv < 1)) {
            float4 tr = tTrail.SampleLevel(sLinG, tuv, 0);
            if (tr.x > 0.02 && abs(foot.y - tr.w / tr.x) < 2.0) {
                float pk = smoothstep(0, 0.6, tr.x);
                float2 dw = tr.yz / max(length(tr.yz), 1e-4);
                lean = lerp(lean, dw * 1.25, pk);
                hk *= lerp(1, 0.3, pk);
            }
        }
    }
    if (CR0.w > 0.5 && abs(foot.y - CR0.y) < 2.5) {   // the player's car (as the blades)
        float2 rel = bp - CR0.xz;
        float2 l = float2(dot(rel, CR1.xy), dot(rel, CR1.zw));
        float2 q = abs(l) - float2(1.05, 2.3);
        float sd = length(max(q, 0)) + min(max(q.x, q.y), 0);
        float k = saturate(1 - sd / 0.7);
        float2 gl = q.x > q.y ? float2(sign(l.x), 0) : float2(0, sign(l.y));
        if (sd > 0) gl = max(q, 0) * sign(l) / max(length(max(q, 0)), 1e-4);
        float2 away = gl.x * CR1.xy + gl.y * CR1.zw;
        lean = lerp(lean, away * 1.3, k * k);
        hk *= lerp(1, 0.25, saturate(-sd / 0.25 + 0.2));
    }
    if (kind > 1.5) { lean *= 0.3; hk = max(hk, 0.7); }   // (bushes: stiff)
    int ci = ty * 12 + (int)vid;
    float4 v0 = CM[ci * 2], v1 = CM[ci * 2 + 1];
    float ang = Hf(cell, lk + 3) * 6.2832, ca = cos(ang), sa = sin(ang);
    float3 lp = v0.xyz * sc;
    lp.y *= hk;
    // (dev.385: the far rings' sparser clumps wider; dev.386: by the distance, LB.x = 0.5 x the first ring's reach (0
    // none): a clump passed to the next ring keeps its size)
    if (kind < 1.5 && LB.x > 0) lp.xz *= clamp(dist / LB.x, 1, 6);
    float2 xz = float2(lp.x * ca - lp.z * sa, lp.x * sa + lp.z * ca);
    float2 r = float2(v1.z * ca - v1.w * sa, v1.z * sa + v1.w * ca);
    float bend = v0.w;
    float3 p = foot + float3(xz.x, lp.y * (1 - 0.35 * dot(lean, lean) * bend), xz.y);
    p.xz += lean * lp.y * bend;
    o.pos = WorldToClip(p);
    float3 Vw = normalize(CAM.xyz - p);
    o.uv = float4(v1.xy, dot(float3(r.y, 0, -r.x), Vw), kind);   // z: the card facing the eye, signed
    o.r = float4(r.x, LB.y, r.y, max(ac.w / ac.z, 0.75));   // (y: GrassClumpLight)
    float var = 1 + (Hf(cell, lk + 4) - 0.5) * 0.2;
    o.alb = float4(gb.rgb * var, gb.a);
    o.lit = gc;
    o.spec = float4(gd.rgb * 0.08, dist);
    // dev.387: the ground point a pixel is tested at: under it, its top's drawn half to the foot (may hang over a bit)
    o.w = float4(lerp(p.xz, foot.xz, 0.2 * bend), bend, foot.y);   // (dev.389: 0.2, was 0.5: tops over the kerbs)
    return o;
}
GO psClump(CO i)
{
    float4 c = tClC.Sample(sCl, i.uv.xy);
    // the cards seen edge-on faded out (their low mips smear into slabs): |N.V| under ~0.35
    clip(c.a * (1 - smoothstep(0.55, 0.75, 1 - abs(i.uv.z))) - 0.5);
    // dev.386: a card's pixels over ground without lawn (paving, kerbs) cut. dev.387: by the screen's lawn mask where the
    // ground point is seen (exact, the pixel's own; the map's ~0.4 m texels cut in steps, the user), else by the map
    float3 gp = float3(i.w.x, i.w.w, i.w.y);
    float4 gq = WorldToClip(gp);
    float lawn = -1;
    // dev.390: the lawn seen at a slant under ~9 deg (or from below: its top not seen at all) is a sliver of a few
    // pixels: which one the point landed on flipped with the least move (waves of "grass, no grass", the user): the map
    float3 gv = CAM.xyz - gp;
    if (gv.y > 0.15 * length(gv) && gq.w > 0.05 && all(abs(gq.xy) < gq.w * 0.999)) {
        int2 px = int2((gq.xy / gq.w * float2(0.5, -0.5) + 0.5) * SC.xy);
        float zp = tDepthB.Load(int3(px, 0));
        float dp = (ZW.y - zp * ZW.w) / (zp * ZW.z - ZW.x);
        float db = dot(R2.xyz, gp) + R2.w;
        float tol = 0.25 + db * 0.01;
        // dev.388: what is seen past the point lies lower than it by dh: the point hangs in the air (over a raised
        // lawn's wall, the paving below: "looking straight down", the user) -> no lawn. Nearer: hidden, the map
        float dh = (CAM.y - gp.y) * (dp / max(db, 0.01) - 1);
        // (dev.389: a surface seen nearer but at most 0.5 m over the point (a kerb, a step): its mask too, not the map)
        if (dp > db - tol || (-dh > -0.1 && -dh < 0.5)) {
            float2 m = tMaskB.Load(int3(px, 0));
            lawn = dp > db && dh > 0.2 ? 0 : m.x >= 0.02 && abs(zp - m.y) <= max(1e-6, abs(zp) * 2e-5) ? 1 : 0;
        }
    }
    if (lawn < 0) {
        float4 m0 = tA.SampleLevel(sLinG, (i.w.xy - MP.xy) * MP.z, 0);
        lawn = m0.y > 1e-4 ? m0.z / m0.y : 1;
    }
    clip(lawn - 0.5);
    float4 nn = tClN.Sample(sCl, i.uv.xy);
    float3 tn = nn.xyz * 2 - 1;
    float3 R = normalize(float3(i.r.x, 0, i.r.z));
    float3 O = float3(R.z, 0, -R.x) * (i.uv.z < 0 ? -1 : 1);
    float3 n = normalize(tn.x * R + tn.y * float3(0, 1, 0) + tn.z * O);
    n = normalize(n + float3(0, i.uv.w > 1.5 ? 0.3 : 0.6, 0));   // (towards up: the lawn's light, less ripple)
    // dev.385 (GrassClumpLight): further to up: the side away from the sun lit as the ground (the user: light ground,
    // dark grass on it against the sun); 1 = the ground's normal
    n = normalize(lerp(n, float3(0, 1, 0), saturate(i.r.y)));
    // the atlas is sRGB-coded; the G-buffer's albedo sqrt-coded: s^1.1. Its hue drawn to the ground's under it (as the
    // blades are the ground's colour), its brightness kept
    float3 cs = pow(max(c.rgb, 1e-4), 1.1);
    float3 g = i.alb.rgb;
    float lw = dot(cs, float3(0.3, 0.59, 0.11)), lg = dot(g, float3(0.3, 0.59, 0.11));
    float k = i.uv.w > 0.5 && i.uv.w < 1.5 ? 0.2 : 0.45;
    float3 alb = lerp(cs, g * (lw / max(lg, 0.02)), k);
    if (i.uv.w > 1.5) alb *= 0.7;   // (dev.386: the bushes were too bright, the user)
    float ao = lerp(0.55, 1, nn.a);
    GO o;
    o.o0 = float4(n * 0.5 + 0.5, i.r.w);
    o.o1 = float4(alb, i.alb.a * ao);
    o.o2 = float4(i.spec.rgb, 1);
    o.o3 = float4(i.lit.rgb * ao, i.lit.a);
    o.o4 = float4(1, i.pos.z, 0, 0);
    return o;
}
)HLSL";

// a BC3 DDS (tools/grass_export.py writes them: DXT5, full mip chain) from the NewLook_grass folder
static ID3D11ShaderResourceView* ClDds(const char* name)
{
    char p[MAX_PATH];
    sprintf(p, "%sNewLook_grass\\%s", g_dir, name);
    FILE* f = fopen(p, "rb");
    if (!f) { Log("grass clumps: %s not found", p); return 0; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char* b = n > 128 ? (unsigned char*)malloc(n) : 0;
    bool ok = b && fread(b, 1, n, f) == (size_t)n;
    fclose(f);
    UINT h = 0, w = 0, mips = 0;
    if (ok) {
        memcpy(&h, b + 12, 4); memcpy(&w, b + 16, 4); memcpy(&mips, b + 28, 4);
        ok = !memcmp(b, "DDS ", 4) && !memcmp(b + 84, "DXT5", 4) && w && h && w <= 4096 && h <= 4096 && mips >= 1 && mips <= 13;
    }
    D3D11_SUBRESOURCE_DATA sd[13] = {};
    size_t off = 128;
    for (UINT m = 0; ok && m < mips; ++m) {
        UINT mw = w >> m ? w >> m : 1, mh = h >> m ? h >> m : 1;
        UINT bw = (mw + 3) / 4, bh = (mh + 3) / 4;
        sd[m].pSysMem = b + off; sd[m].SysMemPitch = bw * 16;
        off += (size_t)bw * 16 * bh;
        if (off > (size_t)n) ok = false;
    }
    ID3D11ShaderResourceView* v = 0;
    if (ok) {
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = w; d.Height = h; d.MipLevels = mips; d.ArraySize = 1; d.Format = DXGI_FORMAT_BC3_UNORM;
        d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_IMMUTABLE; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        ID3D11Texture2D* t = 0;
        if (SUCCEEDED(NlTex2D(__FILE__, __LINE__, &d, sd, &t)) && t) { g_dev->CreateShaderResourceView(t, 0, &v); t->Release(); }
    }
    if (b) free(b);
    if (!v) Log("grass clumps: %s failed (%s)", name, ok ? "the texture" : "not a BC3 DDS");
    return v;
}

// the clumps' parts, once (after the world has loaded: from GrassDraw)
static bool ClEnsure()
{
    if (g_clState) return g_clState == 1;
    g_clState = 2;
    char p[MAX_PATH];
    sprintf(p, "%sNewLook_grass\\grass.bin", g_dir);
    FILE* f = fopen(p, "rb");
    if (!f) { Log("grass clumps: %s not found: the blades as before", p); return false; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char* b = n > 20 ? (unsigned char*)malloc(n) : 0;
    bool ok = b && fread(b, 1, n, f) == (size_t)n;
    fclose(f);
    struct Hd { char m[4]; unsigned ver, np, nv, ni; };
    struct Pt { unsigned v0, nv, i0, ni; float w, h; unsigned kind, pad; };
    struct Vx { float p[3], uv[2], r[2], bend; };
    static float cm[(kClMax * kClV * 2 + 4) * 4];
    memset(cm, 0, sizeof(cm));
    int cnt[3] = {};
    unsigned np = 0;
    if (ok) {
        Hd* hd = (Hd*)b;
        np = hd->np;
        ok = !memcmp(hd->m, "NLGR", 4) && hd->ver == 1 && np >= 1 && np <= (unsigned)kClMax
             && (size_t)n >= sizeof(Hd) + np * sizeof(Pt) + (size_t)hd->nv * sizeof(Vx);
        Pt* pt = (Pt*)(b + sizeof(Hd));
        Vx* vx = (Vx*)(pt + np);
        float* ct = cm + kClMax * kClV * 8;
        for (unsigned t = 0; ok && t < np; ++t) {
            if (pt[t].nv > (unsigned)kClV || pt[t].nv % 4 || pt[t].v0 + pt[t].nv > hd->nv || pt[t].kind > 2) { ok = false; break; }
            for (unsigned j = 0; j < pt[t].nv; ++j) {   // (cards as quads: corners 0 1 2 3, triangles 0 1 2, 0 2 3)
                const Vx& v = vx[pt[t].v0 + j];
                float* d = cm + (t * kClV + j) * 8;
                d[0] = v.p[0]; d[1] = v.p[1]; d[2] = v.p[2]; d[3] = v.bend;
                d[4] = v.uv[0]; d[5] = v.uv[1]; d[6] = v.r[0]; d[7] = v.r[1];
            }
            int k = (int)pt[t].kind;
            if (cnt[k] < 4) ct[k * 4 + cnt[k]++] = (float)t;
        }
        ct[12] = (float)cnt[0]; ct[13] = (float)cnt[1]; ct[14] = (float)cnt[2];
    }
    if (b) free(b);
    if (!ok) { Log("grass clumps: grass.bin not read (its format)"); return false; }
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = sizeof(cm); bd.Usage = D3D11_USAGE_IMMUTABLE; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA sd = { cm, 0, 0 };
    NlBuf(__FILE__, __LINE__, &bd, &sd, &g_clMeshCb);
    unsigned short ix[18];
    for (int q = 0; q < 3; ++q) {
        static const unsigned short tri[6] = { 0, 1, 2, 0, 2, 3 };
        for (int j = 0; j < 6; ++j) ix[q * 6 + j] = (unsigned short)(q * 4 + tri[j]);
    }
    D3D11_BUFFER_DESC ib = {};
    ib.ByteWidth = sizeof(ix); ib.Usage = D3D11_USAGE_IMMUTABLE; ib.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA id = { ix, 0, 0 };
    NlBuf(__FILE__, __LINE__, &ib, &id, &g_clIb);
    g_clTexC = ClDds("grass_c.dds");
    g_clTexN = ClDds("grass_n.dds");
    D3D11_SAMPLER_DESC smp = {};
    smp.Filter = D3D11_FILTER_ANISOTROPIC; smp.MaxAnisotropy = 8;
    smp.AddressU = smp.AddressV = smp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; smp.MaxLOD = D3D11_FLOAT32_MAX;
    g_dev->CreateSamplerState(&smp, &g_clSmp);
    // the shaders: the blades' source (its cbuffer, maps, helpers) + the clumps'
    size_t la = strlen(kGrassDrawSrc), lb = strlen(kGrassClumpSrc);
    char* src = (char*)malloc(la + lb + 1);
    if (!src) return false;
    memcpy(src, kGrassDrawSrc, la); memcpy(src + la, kGrassClumpSrc, lb + 1);
    for (int k = 0; k < 2; ++k) {
        ID3DBlob *code = 0, *err = 0;
        if (FAILED(g_compile(src, la + lb, "grassclump", 0, 0, k ? "psClump" : "vsClump", k ? "ps_4_0" : "vs_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
            Log("grass clumps: %s did not compile: %s", k ? "psClump" : "vsClump", err ? (const char*)err->GetBufferPointer() : "?");
            if (err) err->Release();
            free(src);
            return false;
        }
        if (k == 0) {
            g_dev->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_vsClump);
            D3D11_INPUT_ELEMENT_DESC ie = { "TILE", 0, DXGI_FORMAT_R16G16_UINT, 0, 0, D3D11_INPUT_PER_INSTANCE_DATA, 64 };
            g_dev->CreateInputLayout(&ie, 1, code->GetBufferPointer(), code->GetBufferSize(), &g_clIl);
        } else g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_psClump);
        code->Release();
        if (err) err->Release();
    }
    free(src);
    if (!g_clMeshCb || !g_clIb || !g_clTexC || !g_clTexN || !g_clSmp || !g_vsClump || !g_psClump || !g_clIl) {
        Log("grass clumps: parts not made: the blades as before");
        return false;
    }
    Log("grass clumps: ready, %u types (grass %d, weedy %d, bushes %d)", np, cnt[0], cnt[1], cnt[2]);
    g_clState = 1;
    return true;
}

static void GrassGbFree()
{
    for (int k = 0; k < 4; ++k) if (g_grassGb[k]) { g_grassGb[k]->Release(); g_grassGb[k] = 0; }
    if (g_grassGbDsv) { g_grassGbDsv->Release(); g_grassGbDsv = 0; }
}

// at the main G-buffer's terrain draw (GrassAfterDraw): its view, targets and depth test, once a frame
static UINT g_grassStRef;   // 1.97m: the terrain draw's stencil value (written by the blades too)
static void GrassNoteGb(ID3D11DeviceContext* ctx, ID3D11RenderTargetView** rtv, ID3D11DepthStencilView* dsv, ID3D11DepthStencilState* ds, UINT ref)
{
    if (g_grassGbFrame == g_frame + 1) return;
    GrassGbFree();
    for (int k = 0; k < 4; ++k) { g_grassGb[k] = rtv[k]; if (rtv[k]) rtv[k]->AddRef(); }
    g_grassGbDsv = dsv; if (dsv) dsv->AddRef();
    // 1.98c: the G-buffer's depth view is read-only (its depth from a pass before it): the blades passed its test but
    // wrote no depth (silently): the lighting, the shadows, our reflections and puddles saw the ground behind them (the
    // grass "transparent"; GrassDebug 15 green at their feet, red up them, by height). A view of it that writes
    if (dsv) {
        D3D11_DEPTH_STENCIL_VIEW_DESC vd;
        dsv->GetDesc(&vd);
        static int logged;
        if (logged < 2) { ++logged; Log("grass: the G-buffer's depth view: format %d, flags %u (%s)", (int)vd.Format, vd.Flags, vd.Flags ? "read-only: a writable one made for the blades" : "writable"); }
        ID3D11Resource* r = 0;
        dsv->GetResource(&r);
        static ID3D11Resource* wRes;   // (its texture: compared only; the view kept while it is the same)
        if (g_grassGbDsvW && (!vd.Flags || r != wRes)) { g_grassGbDsvW->Release(); g_grassGbDsvW = 0; }
        if (vd.Flags && !g_grassGbDsvW && r) {
            vd.Flags = 0;
            if (FAILED(g_dev->CreateDepthStencilView(r, &vd, &g_grassGbDsvW))) { g_grassGbDsvW = 0; if (logged < 3) { ++logged; Log("grass: the writable depth view not made"); } }
            wRes = r;
        }
        if (r) r->Release();
    }
    g_grassGbFrame = g_frame + 1;
    g_grassStRef = ref;
    if (!g_grassDsDraw && ds) {
        D3D11_DEPTH_STENCIL_DESC dd;
        ds->GetDesc(&dd);
        Log("grass: the terrain's stencil: on %d, read %02x write %02x, func %d pass %d, ref %u", (int)dd.StencilEnable, dd.StencilReadMask,
            dd.StencilWriteMask, (int)dd.FrontFace.StencilFunc, (int)dd.FrontFace.StencilPassOp, ref);
        // 1.97m: the blades write the lawn's stencil (they kept the car's where they covered it: the game's car pass,
        // by the stencil, drew the car over them: it showed through the grass)
        dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        if (!dd.StencilEnable) { dd.StencilEnable = TRUE; dd.StencilReadMask = 0xff; dd.StencilWriteMask = 0xff; }
        D3D11_DEPTH_STENCILOP_DESC so = { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_REPLACE, D3D11_COMPARISON_ALWAYS };
        dd.FrontFace = dd.BackFace = so;
        if (dd.DepthFunc == D3D11_COMPARISON_EQUAL) dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        if (FAILED(g_dev->CreateDepthStencilState(&dd, &g_grassDsDraw))) g_grassDsDraw = 0;
        Log("grass: the terrain's depth test %d", (int)dd.DepthFunc);
    }
    VsInfo* e = DrawVs(ctx);
    if (e && e->vpSlot >= 0 && e->vpSlot < 14) {
        ID3D11Buffer* vcb = 0;
        ctx->VSGetConstantBuffers(e->vpSlot, 1, &vcb);
        const unsigned char* vd = 0;
        UINT vs = 0;
        if (vcb && WeCbNow(vcb, &vd, &vs) == 1 && (UINT)e->vpOff + 64 <= vs) { memcpy(g_grassVP, vd + e->vpOff, 64); g_grassVPFrame = g_frame + 1; }
        if (vcb) vcb->Release();
    }
}

static bool GrassDrawEnsure()
{
    if (g_grassDrawState) return g_grassDrawState == 1;
    g_grassDrawState = 2;
    struct { const char* entry; const char* prof; } sh[8] = { { "vsScatter", "vs_4_0" }, { "psScatter", "ps_4_0" }, { "vsBlade", "vs_4_0" }, { "psBlade", "ps_4_0" },
                                                              { "vsFull", "vs_4_0" }, { "psKeep", "ps_4_0" }, { "psClear", "ps_4_0" }, { "psTrail", "ps_4_0" } };
    for (int k = 0; k < 8; ++k) {
        ID3DBlob *code = 0, *err = 0;
        if (FAILED(g_compile(kGrassDrawSrc, strlen(kGrassDrawSrc), "grassdraw", 0, 0, sh[k].entry, sh[k].prof, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
            Log("grass: %s did not compile: %s", sh[k].entry, err ? (const char*)err->GetBufferPointer() : "?");
            if (err) err->Release();
            return false;
        }
        const void* c = code->GetBufferPointer();
        SIZE_T n = code->GetBufferSize();
        if (k == 0) g_dev->CreateVertexShader(c, n, 0, &g_vsGrassScatter);
        if (k == 1) g_dev->CreatePixelShader(c, n, 0, &g_psGrassScatter);
        if (k == 2) {
            g_dev->CreateVertexShader(c, n, 0, &g_vsGrassBlade);
            D3D11_INPUT_ELEMENT_DESC ie = { "TILE", 0, DXGI_FORMAT_R16G16_UINT, 0, 0, D3D11_INPUT_PER_INSTANCE_DATA, 64 };
            g_dev->CreateInputLayout(&ie, 1, c, n, &g_grassIl);
        }
        if (k == 3) g_dev->CreatePixelShader(c, n, 0, &g_psGrassBlade);
        if (k == 4) g_dev->CreateVertexShader(c, n, 0, &g_vsGrassFull);
        if (k == 5) g_dev->CreatePixelShader(c, n, 0, &g_psGrassKeep);
        if (k == 6) g_dev->CreatePixelShader(c, n, 0, &g_psGrassClear);
        if (k == 7) g_dev->CreatePixelShader(c, n, 0, &g_psGrassTrail);
        code->Release();
    }
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 20 * 16; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;   // (2.2.0-dev.132: + TR0..3)
    NlBuf(__FILE__, __LINE__, &bd, 0, &g_grassFcb);
    bd.ByteWidth = kGrassTileMax * 4; bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    NlBuf(__FILE__, __LINE__, &bd, 0, &g_grassTileVb);
    {   // a near blade: 5 corners, 3 triangles (0 1 2, 1 3 2, 2 3 4); far: 3 corners, 1 (from index 63)
        unsigned short ix[90 + 96];   // (1.98c: 10 near blades: the second ring's too; 32 far ones)
        static const unsigned short tri[9] = { 0, 1, 2, 1, 3, 2, 2, 3, 4 };
        for (int b = 0; b < 10; ++b) for (int j = 0; j < 9; ++j) ix[b * 9 + j] = (unsigned short)(b * 5 + tri[j]);
        for (int j = 0; j < 96; ++j) ix[90 + j] = (unsigned short)j;
        D3D11_BUFFER_DESC ib = {};
        ib.ByteWidth = sizeof(ix); ib.Usage = D3D11_USAGE_IMMUTABLE; ib.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA id = { ix, 0, 0 };
        NlBuf(__FILE__, __LINE__, &ib, &id, &g_grassIb);
    }
    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE;
    g_dev->CreateRasterizerState(&rd, &g_grassRs);
    bool ok = MakeRT(g_gm[0], kGmSize, kGmSize, DXGI_FORMAT_R32G32B32A32_FLOAT, true);
    for (int k = 1; k < 4 && ok; ++k) ok = MakeRT(g_gm[k], kGmSize, kGmSize, DXGI_FORMAT_R16G16B16A16_FLOAT, true);
    for (int k = 0; k < 4 && ok; ++k) ok = MakeRT(g_gmC[k], kGmSize, kGmSize, k ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R32G32B32A32_FLOAT, false)
                                          && MakeRT(g_gmP[k], kGmSize, kGmSize, k ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R32G32B32A32_FLOAT, true);
    ok = ok && g_vsGrassFull && g_psGrassKeep;
    D3D11_SAMPLER_DESC sd = {};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sd.MaxLOD = D3D11_FLOAT32_MAX;
    g_dev->CreateSamplerState(&sd, &g_grassSmp);
    {
        D3D11_BUFFER_DESC sb = {};
        sb.ByteWidth = 16; sb.Usage = D3D11_USAGE_DEFAULT; sb.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        float zero[4] = {};
        D3D11_SUBRESOURCE_DATA si = { zero, 0, 0 };
        if (SUCCEEDED(NlBuf(__FILE__, __LINE__, &sb, &si, &g_grassSoftBuf))) {
            D3D11_SHADER_RESOURCE_VIEW_DESC vd = {};
            vd.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; vd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; vd.Buffer.NumElements = 1;
            g_dev->CreateShaderResourceView(g_grassSoftBuf, &vd, &g_grassSoftSrv);
        }
        if (!g_grassSoftSrv) Log("grass: no map place for the rain");
    }
    if (!ok || !g_grassSmp || !g_vsGrassScatter || !g_psGrassScatter || !g_vsGrassBlade || !g_psGrassBlade || !g_grassFcb || !g_grassRs ||
        !g_grassIl || !g_grassTileVb || !g_grassIb) { Log("grass: the blades' parts not made"); return false; }
    Log("grass: the blades ready");
    g_grassDrawState = 1;
    return true;
}

// our view of a G-buffer target's texture
static ID3D11ShaderResourceView* GrassGbSrv(int k)
{
    if (!g_grassGb[k]) return 0;
    ID3D11Resource* r = 0;
    g_grassGb[k]->GetResource(&r);
    if (!r) return 0;
    r->Release();   // (held by the game's view)
    if (r != g_grassGbRes[k]) {
        if (g_grassGbSrv[k]) g_grassGbSrv[k]->Release();
        g_grassGbSrv[k] = 0; g_grassGbRes[k] = r;
        D3D11_RENDER_TARGET_VIEW_DESC vd;
        g_grassGb[k]->GetDesc(&vd);
        D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
        sd.Format = vd.Format; sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sd.Texture2D.MipLevels = 1;
        if (FAILED(g_dev->CreateShaderResourceView(r, &sd, &g_grassGbSrv[k]))) { g_grassGbSrv[k] = 0; Log("grass: no view on G-buffer target %d (format %d)", k, (int)vd.Format); }
    }
    return g_grassGbSrv[k];
}

// 1.97l: the player's car (rain.inc's: its world matrix, rows the axes, the 4th its place): which axis is its length
// learnt from its motion (the one it moves along), until then the 3rd
static void GrassCar(float* c)
{
    static int fwAxis = 2;
    static float last[3];
    static unsigned lastSeen;
    if (!g_playerSeen || g_frame + 1 - g_playerSeen > 3) return;
    const float* m = g_playerMat;
    if (g_playerSeen != lastSeen) {
        float d[3] = { m[12] - last[0], m[13] - last[1], m[14] - last[2] };
        float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (lastSeen && dl > 0.05f && dl < 3) {
            float a0 = fabsf(d[0] * m[0] + d[1] * m[1] + d[2] * m[2]), a2 = fabsf(d[0] * m[8] + d[1] * m[9] + d[2] * m[10]);
            float l0 = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]), l2 = sqrtf(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]);
            if (l0 > 1e-4f && l2 > 1e-4f) {
                int now = a0 / l0 > 1.5f * a2 / l2 ? 0 : a2 / l2 > 1.5f * a0 / l0 ? 2 : fwAxis;
                if (now != fwAxis) { fwAxis = now; Log("grass: the car's length along its axis %d", fwAxis); }
            }
        }
        last[0] = m[12]; last[1] = m[13]; last[2] = m[14]; lastSeen = g_playerSeen;
    }
    const float* f = m + fwAxis * 4;
    const float* s = m + (2 - fwAxis) * 4;
    float fl = sqrtf(f[0] * f[0] + f[2] * f[2]), sl = sqrtf(s[0] * s[0] + s[2] * s[2]);
    if (fl < 1e-4f || sl < 1e-4f) return;
    c[0] = m[12]; c[1] = m[13]; c[2] = m[14]; c[3] = 1;
    c[4] = s[0] / sl; c[5] = s[2] / sl; c[6] = f[0] / fl; c[7] = f[2] / fl;
}

// the frame's view (rows x, y, depth; z, w scale and bias), the 3x3 inverse of its rows, the eye
static bool GrassView(float* cb)
{
    const float* r = g_grassVP;
    if (fabsf(r[14]) < 1e-6f) return false;
    float M[3][3] = { { r[0], r[1], r[2] }, { r[4], r[5], r[6] }, { r[8], r[9], r[10] } };
    float det = M[0][0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1]) - M[0][1] * (M[1][0] * M[2][2] - M[1][2] * M[2][0]) +
                M[0][2] * (M[1][0] * M[2][1] - M[1][1] * M[2][0]);
    if (fabsf(det) < 1e-12f) return false;
    float I[3][3];
    I[0][0] = (M[1][1] * M[2][2] - M[1][2] * M[2][1]) / det; I[0][1] = (M[0][2] * M[2][1] - M[0][1] * M[2][2]) / det; I[0][2] = (M[0][1] * M[1][2] - M[0][2] * M[1][1]) / det;
    I[1][0] = (M[1][2] * M[2][0] - M[1][0] * M[2][2]) / det; I[1][1] = (M[0][0] * M[2][2] - M[0][2] * M[2][0]) / det; I[1][2] = (M[0][2] * M[1][0] - M[0][0] * M[1][2]) / det;
    I[2][0] = (M[1][0] * M[2][1] - M[1][1] * M[2][0]) / det; I[2][1] = (M[0][1] * M[2][0] - M[0][0] * M[2][1]) / det; I[2][2] = (M[0][0] * M[1][1] - M[0][1] * M[1][0]) / det;
    memcpy(cb, r, 64);
    for (int i = 0; i < 3; ++i) { cb[16 + i * 4] = I[i][0]; cb[17 + i * 4] = I[i][1]; cb[18 + i * 4] = I[i][2]; cb[19 + i * 4] = 0; }
    float b[3] = { -r[3], -r[7], -r[15] / r[14] - r[11] };   // the eye: x = y = 0, w = 0
    for (int i = 0; i < 3; ++i) cb[36 + i] = I[i][0] * b[0] + I[i][1] * b[1] + I[i][2] * b[2];
    return true;
}

// 1.97p: the depth for the blades' feet: the frame's depth, or its copy when it is the depth the blades write (a view
// read while its texture is bound for writing is dropped by D3D: the feet's check had read nothing)
static ID3D11ShaderResourceView* GrassFeetDepth(ID3D11DeviceContext* ctx)
{
    ID3D11Resource *a = 0, *b = 0;
    g_air.depth->GetResource(&a);
    g_grassGbDsv->GetResource(&b);
    bool same = a && a == b;
    if (b) b->Release();
    static int logged;
    if (!logged) { logged = 1; Log("grass: the depth read %s the depth the blades write", same ? "is" : "is not"); }
    ID3D11ShaderResourceView* v = g_air.depth;
    if (same) {
        D3D11_TEXTURE2D_DESC d;
        ((ID3D11Texture2D*)a)->GetDesc(&d);
        if (g_grassDepthC) {
            D3D11_TEXTURE2D_DESC c;
            g_grassDepthC->GetDesc(&c);
            if (c.Width != d.Width || c.Height != d.Height || c.Format != d.Format) {
                if (g_grassDepthCSrv) g_grassDepthCSrv->Release();
                g_grassDepthC->Release();
                g_grassDepthC = 0; g_grassDepthCSrv = 0;
            }
        }
        static int failed;
        if (!g_grassDepthC && !failed) {
            d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.MiscFlags = 0; d.CPUAccessFlags = 0; d.Usage = D3D11_USAGE_DEFAULT;
            D3D11_SHADER_RESOURCE_VIEW_DESC sd;
            g_air.depth->GetDesc(&sd);
            if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_grassDepthC)) || FAILED(g_dev->CreateShaderResourceView(g_grassDepthC, &sd, &g_grassDepthCSrv))) {
                if (g_grassDepthC) g_grassDepthC->Release();
                g_grassDepthC = 0; g_grassDepthCSrv = 0; failed = 1;
                Log("grass: no copy of the depth (format %d)", (int)d.Format);
            } else Log("grass: the depth copied for the feet (%ux%u, format %d)", d.Width, d.Height, (int)d.Format);
        }
        if (g_grassDepthC) { ctx->CopyResource(g_grassDepthC, a); v = g_grassDepthCSrv; }
        else v = 0;
    }
    if (a) a->Release();
    return v;
}

// 1.98c: a ring's tiles of 8 x 8 cells that can hold a clump seen: within the ring (its handover in, its outer edge)
// and not wholly outside the view (their height unknown: a range round the eye's). m: the clumps' reach past
// their cell (their place in it, the blades' spread, lean). Written as (tx, tz) from t; their count
static int GrassTiles(const float* cb, float s, int N, float rIn, float rOut, float m, unsigned short* t, int room)
{
    const float* cam = cb + 36;
    float bx = floorf(cam[0] / s) - (float)(N >> 1), bz = floorf(cam[2] / s) - (float)(N >> 1);
    int T = (N + 7) / 8, n = 0;
    for (int tz = 0; tz < T; ++tz) for (int tx = 0; tx < T; ++tx) {
        float x0 = (bx + tx * 8) * s - m, x1 = (bx + tx * 8 + 8) * s + m, z0 = (bz + tz * 8) * s - m, z1 = (bz + tz * 8 + 8) * s + m;
        float dx = cam[0] < x0 ? x0 - cam[0] : cam[0] > x1 ? cam[0] - x1 : 0, dz = cam[2] < z0 ? z0 - cam[2] : cam[2] > z1 ? cam[2] - z1 : 0;
        if (dx * dx + dz * dz > rOut * rOut) continue;
        float fx = fmaxf(fabsf(x0 - cam[0]), fabsf(x1 - cam[0])), fz = fmaxf(fabsf(z0 - cam[2]), fabsf(z1 - cam[2]));
        if (fx * fx + fz * fz < rIn * rIn) continue;
        // (the lawn's height: within 6 m + 30 % of the distance under the eye, 3 m + 20 % over it)
        float fd = sqrtf(fx * fx + fz * fz);
        int out[5] = { 0, 0, 0, 0, 0 };
        for (int c = 0; c < 8; ++c) {
            float p[3] = { c & 1 ? x1 : x0, cam[1] + (c & 2 ? 3.0f + 0.2f * fd : -6.0f - 0.3f * fd), c & 4 ? z1 : z0 };
            float X = cb[0] * p[0] + cb[1] * p[1] + cb[2] * p[2] + cb[3], Y = cb[4] * p[0] + cb[5] * p[1] + cb[6] * p[2] + cb[7];
            float d = cb[8] * p[0] + cb[9] * p[1] + cb[10] * p[2] + cb[11], W = d * cb[14] + cb[15];
            out[0] += X > W; out[1] += X < -W; out[2] += Y > W; out[3] += Y < -W; out[4] += W < 0.05f;
        }
        if (out[0] == 8 || out[1] == 8 || out[2] == 8 || out[3] == 8 || out[4] == 8) continue;
        if (n >= room) return n;
        t[n * 2] = (unsigned short)tx; t[n * 2 + 1] = (unsigned short)tz; ++n;
    }
    return n;
}

// 1.98c: the depth the game's lighting and our passes read is not the one the blades write (the log: "the depth read
// is not the depth the blades write"): a copy the game made before them. They were lit, shadowed, reflected as what
// stood behind them (the road's puddles, the car, the ground's shadows: the grass "transparent", the user). After the
// blades the depth they wrote is copied over it (the same size and format family), else logged
static int DepthGroup(DXGI_FORMAT f)
{
    switch (f) {
    case DXGI_FORMAT_R24G8_TYPELESS: case DXGI_FORMAT_D24_UNORM_S8_UINT: case DXGI_FORMAT_R24_UNORM_X8_TYPELESS: case DXGI_FORMAT_X24_TYPELESS_G8_UINT: return 1;
    case DXGI_FORMAT_R32_TYPELESS: case DXGI_FORMAT_D32_FLOAT: case DXGI_FORMAT_R32_FLOAT: return 2;
    case DXGI_FORMAT_R32G8X24_TYPELESS: case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: case DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS: return 3;
    case DXGI_FORMAT_R16_TYPELESS: case DXGI_FORMAT_D16_UNORM: case DXGI_FORMAT_R16_UNORM: return 4;
    default: return 100 + (int)f;
    }
}
static ID3D11Resource* g_grassDepthOutRes;   // (1.98c: what it was copied into last: compared only, at the sun draw)
// 1.98c: the read back (GrassDepthProbe): the blades in the G-buffer's depth (all of their pixels), not in the depth read
// (10 of 101 247): CopyResource into it changed nothing. When it can be a depth target, the blades' depth (the mask's y
// where they drew: it changed from the copy before them) is written into it by a pass (SV_Depth, always, written)
static ID3D11DepthStencilView* g_grassReadDsv;
static ID3D11Resource* g_grassReadDsvRes;      // (its texture: compared only)
static ID3D11DepthStencilState* g_grassDsAlways;
static ID3D11PixelShader* g_psGrassDepthW;
static const char* kGrassDepthWSrc = R"HLSL(
Texture2D<float2> tM : register(t0);
Texture2D<float2> tB : register(t1);
float main(float4 pos : SV_Position) : SV_Depth
{
    int3 p = int3(pos.xy, 0);
    float2 a = tM.Load(p), b = tB.Load(p);
    if (a.x < 0.999 || a.y == b.y) discard;
    return a.y;
}
// 2.2.0-dev.129: with the clearing of the picture under the blades (psClear) in one pass: the two masks read once (two
// full-size RG32F reads were 2 x 59 MB a frame at 5120 x 1440)
struct CD { float4 c : SV_Target0; float d : SV_Depth; };
CD both(float4 pos : SV_Position)
{
    int3 p = int3(pos.xy, 0);
    float2 a = tM.Load(p), b = tB.Load(p);
    if (a.x < 0.999 || abs(a.y - b.y) <= max(1e-7, abs(a.y) * 1e-6)) discard;
    CD o; o.c = 0; o.d = a.y;
    return o;
}
)HLSL";
static ID3D11PixelShader* g_psGrassDepthC;   // (2.2.0-dev.129: "both")
// (2.2.0-dev.129: scene: the picture to clear under the blades in the same pass, when the same size; 0 depth only.
// Returns 0 not done, 1 the depth, 2 the depth and the clearing)
static int GrassDepthPass(ID3D11DeviceContext* ctx, ID3D11Resource* dst, const D3D11_TEXTURE2D_DESC& a, ID3D11RenderTargetView* scene)
{
    if (!(a.BindFlags & D3D11_BIND_DEPTH_STENCIL) || a.Format != DXGI_FORMAT_R24G8_TYPELESS || !g_vsGrassFull || !g_grassMask.srv || !g_grassMaskB.srv) return false;
    if (g_grassReadDsv && g_grassReadDsvRes != dst) { g_grassReadDsv->Release(); g_grassReadDsv = 0; }
    if (!g_grassReadDsv) {
        D3D11_DEPTH_STENCIL_VIEW_DESC vd = {};
        vd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; vd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        if (FAILED(g_dev->CreateDepthStencilView(dst, &vd, &g_grassReadDsv))) { g_grassReadDsv = 0; return false; }
        g_grassReadDsvRes = dst;
    }
    if (!g_grassDsAlways) {
        D3D11_DEPTH_STENCIL_DESC dd = {};
        dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; dd.DepthFunc = D3D11_COMPARISON_ALWAYS;
        if (FAILED(g_dev->CreateDepthStencilState(&dd, &g_grassDsAlways))) { g_grassDsAlways = 0; return false; }
    }
    if (!g_psGrassDepthW && g_compile) {
        ID3DBlob *code = 0, *err = 0;
        if (SUCCEEDED(g_compile(kGrassDepthWSrc, strlen(kGrassDepthWSrc), "grassdepthw", 0, 0, "main", "ps_4_0", 0, 0, &code, &err))) {
            g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_psGrassDepthW);
            code->Release();
        } else if (err) { Log("grass: the depth pass: %s", (const char*)err->GetBufferPointer()); err->Release(); }
    }
    if (!g_psGrassDepthW) return false;
    if (scene && !g_psGrassDepthC && g_compile) {
        static int tried;
        ID3DBlob *code = 0, *err = 0;
        if (!tried++ && SUCCEEDED(g_compile(kGrassDepthWSrc, strlen(kGrassDepthWSrc), "grassdepthw", 0, 0, "both", "ps_4_0", 0, 0, &code, &err))) {
            g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_psGrassDepthC);
            code->Release();
        } else if (err) { Log("grass: the depth + clearing pass: %s", (const char*)err->GetBufferPointer()); err->Release(); }
    }
    bool both = scene && g_psGrassDepthC && a.Width == g_grassMaskW && a.Height == g_grassMaskH;
    if (both) OmSet(ctx, 1, &scene, g_grassReadDsv);
    else OmSet(ctx, 0, 0, g_grassReadDsv);
    D3D11_VIEWPORT v = { 0, 0, (float)a.Width, (float)a.Height, 0, 1 };
    ctx->RSSetViewports(1, &v);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    ctx->OMSetDepthStencilState(g_grassDsAlways, 0);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(g_vsGrassFull, 0, 0);
    oPSSetShader(ctx, both ? g_psGrassDepthC : g_psGrassDepthW, 0, 0);
    ID3D11ShaderResourceView* in[2] = { g_grassMask.srv, g_grassMaskB.srv };
    ctx->PSSetShaderResources(0, 2, in);
    oDraw(ctx, 3, 0);
    ID3D11ShaderResourceView* no[2] = {};
    ctx->PSSetShaderResources(0, 2, no);
    OmSet(ctx, 0, 0, 0);
    return both ? 2 : 1;
}
static unsigned g_grassDepthOutN[2];         // (copied, not)
static bool GrassDepthOut(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* scene)   // (2.2.0-dev.129: true: cleared too)
{
    bool cleared = false;
    ID3D11Resource *dst = 0, *src = 0;
    g_air.depth->GetResource(&dst);
    g_grassGbDsv->GetResource(&src);
    // (1.98c: checked each time: once "not copied" it stayed off, unlogged: at the sun draw its depth lacked the blades,
    // the check (GrassDebug 15) red; a frame of another size, a menu, a load, was enough)
    static int state;   // 0 not known, 1 copied, 2 not
    if (dst && src && dst != src) {
        D3D11_TEXTURE2D_DESC a = {}, b = {};
        ((ID3D11Texture2D*)dst)->GetDesc(&a);
        ((ID3D11Texture2D*)src)->GetDesc(&b);
        bool ok = a.Width == b.Width && a.Height == b.Height && a.MipLevels == b.MipLevels && a.ArraySize == b.ArraySize &&
                  a.SampleDesc.Count == b.SampleDesc.Count && DepthGroup(a.Format) == DepthGroup(b.Format) && a.Format == b.Format;
        ++g_grassDepthOutN[ok ? 0 : 1];
        if (state != (ok ? 1 : 2)) Log("grass: the depth read %ux%u format %d x%u, the blades' %ux%u format %d x%u: %s", a.Width, a.Height, (int)a.Format, a.SampleDesc.Count,
                        b.Width, b.Height, (int)b.Format, b.SampleDesc.Count, ok ? "the blades' copied over it" : "not copied (they differ)");
        state = ok ? 1 : 2;
        if (ok) {
            static int how;   // (logged when it changes: 1 the pass, 2 the copy)
            int dp = GrassDepthPass(ctx, dst, a, scene);
            cleared = dp == 2;
            int h = dp ? 1 : 2;
            if (h == 2) ctx->CopyResource(dst, src);
            if (h != how) { how = h; Log("grass: the blades' depth into the depth read by %s (its bind flags %x)", h == 1 ? "a pass (SV_Depth from the mask)" : "CopyResource", a.BindFlags); }
            g_grassDepthOutRes = dst;
        }
    }
    if (dst) dst->Release();
    if (src) src->Release();
    return cleared;
}

// before the sun draw: the map, then the blades into the G-buffer
static bool SecOn(int s);
static bool SnowMeshOn();   // 2.2.0-dev.376 (snowmesh.inc)
static void SnowMapDraw(ID3D11DeviceContext* ctx, const float* gcb, ID3D11ShaderResourceView* depth, ID3D11ShaderResourceView* g0, ID3D11ShaderResourceView* g1, ID3D11ShaderResourceView* g3);
static void SnowMeshDraw(ID3D11DeviceContext* ctx, const float* cam);
static bool SnowMeshDrawn();
static void GroundMapDraw(ID3D11DeviceContext* ctx, const float* gcb, ID3D11ShaderResourceView* depth, ID3D11ShaderResourceView* g0);   // (ground.inc)
static void GrassDraw(ID3D11DeviceContext* ctx)
{
    // 2.2.0-dev.116: no blades and nothing that reads the lawns' map (the reflections, wet ground, rain, the season): none
    // (it was drawn with every section off, ~0.3 ms)
    bool blades = g_p[P_GRASS].v > 0.5f && (g_p[P_SEASON].v < 1.5f || g_p[P_SEASON].v >= 2.5f);   // (2.2.0-dev.200: spring 3: blades)
    if (!blades && !SecOn(S_REFL) && !SecOn(S_WET) && !SecOn(S_RAIN) && !SecOn(S_WIND) && g_p[P_SEASON].v < 0.5f && g_viewR == 0) return;
    if (g_grassVPFrame != g_frame + 1 || g_grassGbFrame != g_frame + 1 || !g_grassGbDsv || !g_grassDsDraw || !g_air.depth || !g_grassMask.srv) return;
    for (int k = 0; k < 4; ++k) if (!g_grassGb[k]) return;
    if (!GrassDrawEnsure()) return;
    ID3D11ShaderResourceView *g0 = GrassGbSrv(0), *g1 = GrassGbSrv(1), *g2 = GrassGbSrv(2), *g3 = GrassGbSrv(3);
    if (!g0 || !g1 || !g2 || !g3) return;
    float cb[80] = {};   // (2.2.0-dev.132: + TR0..3)
    if (!GrassView(cb)) return;
    // 1.97h: rings: the first to 10 m at the full density, each next twice as far with clumps twice as far apart (as many
    // instances each)
    float R = g_p[P_GRASS_DIST].v, dens = g_p[P_GRASS_DENS].v;
    if (R < 2) R = 2;
    float s = 0.16f / sqrtf(dens > 0.1f ? dens : 0.1f);
    // (1.98c: the first ring's radius a setting, 10-50 m: "the grass coarser only past 50 m", the user)
    float Rn = g_p[P_GRASS_NEAR].v < 10 ? 10.0f : g_p[P_GRASS_NEAR].v;
    float R0 = R < Rn ? R : Rn;
    int N = (int)(2 * R0 / s) + 2;
    // 2.2.0-dev.384 (GrassClumps 695): the first ring clumps (GRASS_PLAN.md), a clump a cell of 0.35 m / sqrt(density)
    bool clOn = g_p[P_GRASS_CLUMPS].v > 0.5f && g_p[P_GRASS].v > 0.5f && ClEnsure();
    bool clAll = clOn && g_p[P_GRASS_CLUMPS].v > 1.5f;   // (2.2.0-dev.385: every ring)
    float sC = 0.35f / sqrtf(g_p[P_GRASS_CLDENS].v > 0.1f ? g_p[P_GRASS_CLDENS].v : 0.1f);
    float clSl[7], clWk[7];
    int clN[7];
    for (int l = 0; l < 7; ++l) {   // (dev.386: ring l's cell 2^l of the first's: nested, vsClump; clWk its widest card)
        clSl[l] = sC * (float)(1 << l); clWk[l] = (float)(2 << l) < 6 ? (float)(2 << l) : 6.0f;
        int n = (int)(2 * R0 * (float)(1 << l) / clSl[l]) + 2;
        clN[l] = n > 1600 ? 1600 : n;
    }
    if (N > 1600) { N = 1600; R0 = (N - 2) * s * 0.5f; }
    float ext = 2 * (R + 1);
    const float* cam = cb + 36;
    float W = (float)g_grassMaskW, Hh = (float)g_grassMaskH;
    float sc[4] = { W, Hh, 1 / W, 1 / Hh };
    memcpy(cb + 28, sc, 16);
    float tex = ext / kGmSize;
    cb[32] = floorf((cam[0] - ext * 0.5f) / (tex * 16)) * tex * 16; cb[33] = floorf((cam[2] - ext * 0.5f) / (tex * 16)) * tex * 16; cb[34] = 1 / ext; cb[35] = (float)kGmSize;
    cb[39] = R;
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    cb[40] = s; cb[41] = (float)N; cb[42] = g_qpf.QuadPart ? (float)fmod((double)q.QuadPart / g_qpf.QuadPart, 3600.0) : 0.0f; cb[43] = g_p[P_GRASS_HEIGHT].v;
    cb[44] = g_wind[0]; cb[45] = g_wind[2];
    {   // 1.98c: the scatter's corner this frame
        static const float ph[4][2] = { { 0, 0 }, { 2, 2 }, { 2, 0 }, { 0, 2 } };
        cb[46] = ph[g_frame & 3][0]; cb[47] = ph[g_frame & 3][1];
    }
    GrassCar(cb + 56);
    // 2.2.0-dev.132 (GrassTrail, 493): the trail map's place, the press lost this frame, the car's stamp
    float trT = g_p[493].v;
    bool trOn = trT > 0.5f && g_p[P_GRASS].v > 0.5f && g_psGrassTrail;
    if (trOn && !g_gt[0].t && !g_gtFailed) {
        if (!MakeRT(g_gt[0], kGtSize, kGtSize, DXGI_FORMAT_R32G32B32A32_FLOAT, false) || !MakeRT(g_gt[1], kGtSize, kGtSize, DXGI_FORMAT_R32G32B32A32_FLOAT, false)) {
            g_gtFailed = 1; FreeRT(g_gt[0]); FreeRT(g_gt[1]); Log("grass: no trail map");
        } else Log("grass: the trail map ready (%u^2, %.2f m)", kGtSize, kGtExt / kGtSize);
    }
    trOn = trOn && g_gt[0].t;
    if (!trOn) g_gtCur = -1;
    {
        static LARGE_INTEGER tPrev;
        static float carPrev[3];
        static bool carHad;
        LARGE_INTEGER tn; QueryPerformanceCounter(&tn);
        float dt = tPrev.QuadPart && g_qpf.QuadPart ? (float)((double)(tn.QuadPart - tPrev.QuadPart) / g_qpf.QuadPart) : 0.0f;
        tPrev = tn;
        if (dt > 0.25f || PhotoStill()) dt = 0;
        const float tex = kGtExt / kGtSize;
        float cx = floorf((cam[0] - kGtExt * 0.5f) / 8) * 8, cz = floorf((cam[2] - kGtExt * 0.5f) / 8) * 8;
        bool had = g_gtCur >= 0;
        cb[64] = cx; cb[65] = cz; cb[66] = tex; cb[67] = (float)kGtSize;
        cb[68] = had ? floorf((cx - g_gtCorner[0]) / tex + 0.5f) : 0; cb[69] = had ? floorf((cz - g_gtCorner[1]) / tex + 0.5f) : 0;
        cb[70] = trT > 0.5f ? dt / trT : 1.0f;
        bool car = cb[59] > 0.5f;
        cb[71] = trOn && car ? 1.0f : 0.0f;
        cb[72] = cb[56]; cb[73] = cb[57]; cb[74] = cb[58];
        float mx = 0, mz = 0, d = 0;
        if (car && carHad) {
            mx = cb[56] - carPrev[0]; mz = cb[58] - carPrev[2];
            float ml = sqrtf(mx * mx + mz * mz);
            if (ml > 3) { mx = mz = 0; ml = 0; }   // (a reset, a teleport: no streak)
            d = mx * cb[62] + mz * cb[63];
            if (ml > 1e-3f) { mx /= ml; mz /= ml; } else { mx = cb[62]; mz = cb[63]; }
        } else { mx = cb[62]; mz = cb[63]; }
        cb[75] = d;
        cb[76] = mx; cb[77] = mz; cb[78] = 0.8f; cb[79] = trOn && (had || car) ? 1.0f : 0.0f;
        if (car) { carPrev[0] = cb[56]; carPrev[1] = cb[57]; carPrev[2] = cb[58]; carHad = true; } else carHad = false;
    }
    // 1.97p: the last frame's map: by how many texels its corner lies from this one's (none: far outside, read as 0)
    static float gmPrev[3];
    static unsigned gmPrevFrame;
    cb[54] = cb[55] = 1e5f;
    if (gmPrevFrame && g_frame + 1 - gmPrevFrame <= 2 && gmPrev[2] == ext) {
        float ox = floorf((cb[32] - gmPrev[0]) / tex + 0.5f), oz = floorf((cb[33] - gmPrev[1]) / tex + 0.5f);
        if (fabsf(ox) < kGmSize && fabsf(oz) < kGmSize) { cb[54] = ox; cb[55] = oz; }
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_grassFcb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, cb, sizeof(cb));
    ctx->Unmap(g_grassFcb, 0);
    ProfMark(ctx, PR_GRASS, 0);
    // save
    ID3D11RenderTargetView* sRtv[8] = {}; ID3D11DepthStencilView* sDsv = 0; ctx->OMGetRenderTargets(8, sRtv, &sDsv);
    D3D11_VIEWPORT sVp[16]; UINT nVp = 16; ctx->RSGetViewports(&nVp, sVp);
    ID3D11VertexShader* sVs = 0; ID3D11PixelShader* sPs = 0; ID3D11GeometryShader* sGs = 0;
    ctx->VSGetShader(&sVs, 0, 0); ctx->PSGetShader(&sPs, 0, 0); ctx->GSGetShader(&sGs, 0, 0);
    ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
    ID3D11Buffer* sVb = 0; UINT sVbS = 0, sVbO = 0; ctx->IAGetVertexBuffers(0, 1, &sVb, &sVbS, &sVbO);
    ID3D11Buffer* sIb = 0; DXGI_FORMAT sIbF = DXGI_FORMAT_UNKNOWN; UINT sIbO = 0; ctx->IAGetIndexBuffer(&sIb, &sIbF, &sIbO);
    D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
    ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
    ID3D11DepthStencilState* sDs = 0; UINT sRef; ctx->OMGetDepthStencilState(&sDs, &sRef);
    ID3D11RasterizerState* sRs = 0; ctx->RSGetState(&sRs);
    ID3D11ShaderResourceView* sVsrv[6] = {}; ctx->VSGetShaderResources(0, 6, sVsrv);
    static ID3D11ShaderResourceView* sPsrv[128];
    ctx->PSGetShaderResources(0, 128, sPsrv);
    ID3D11Buffer* sVcb = 0; ctx->VSGetConstantBuffers(0, 1, &sVcb);
    ID3D11Buffer* sPcb = 0; ctx->PSGetConstantBuffers(0, 1, &sPcb);
    ID3D11SamplerState* sVsm = 0; ctx->VSGetSamplers(0, 1, &sVsm);
    ID3D11Buffer* sVcb1 = 0; ctx->VSGetConstantBuffers(1, 1, &sVcb1);   // (2.2.0-dev.384: the clumps' mesh, their sampler)
    ID3D11SamplerState* sPsm1 = 0; ctx->PSGetSamplers(1, 1, &sPsm1);
    ID3D11SamplerState* sPsm0 = 0; ctx->PSGetSamplers(0, 1, &sPsm0);   // (2.2.0-dev.386: the clumps' map cut)
    ID3D11ShaderResourceView* none[6] = {};
    static ID3D11ShaderResourceView* const nul[128] = {};
    // (the G-buffer and depth are bound for the sun draw's reading: off while we write them)
    ctx->PSSetShaderResources(0, 128, nul);
    // 1) the map
    ProfMark(ctx, PR_GRASSMAP, 0);
    float z[4] = {};
    for (int k = 0; k < 4; ++k) ctx->ClearRenderTargetView(g_gmC[k].rtv, z);
    ID3D11RenderTargetView* mr[4] = { g_gmC[0].rtv, g_gmC[1].rtv, g_gmC[2].rtv, g_gmC[3].rtv };
    OmSet(ctx, 4, mr, 0);
    D3D11_VIEWPORT mv = { 0, 0, (float)kGmSize, (float)kGmSize, 0, 1 };
    ctx->RSSetViewports(1, &mv);
    ctx->RSSetState(g_grassRs);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    ctx->OMSetDepthStencilState(g_grassDsOff, 0);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    ctx->GSSetShader(0, 0, 0);
    ctx->VSSetShader(g_vsGrassScatter, 0, 0);
    oPSSetShader(ctx, g_psGrassScatter, 0, 0);
    ctx->VSSetConstantBuffers(0, 1, &g_grassFcb);
    ID3D11ShaderResourceView* si[6] = { g_grassMask.srv, g_air.depth, g1, g3, g2, g0 };
    ctx->VSSetShaderResources(0, 6, si);
    oDraw(ctx, ((g_grassMaskW + 3) / 4) * ((g_grassMaskH + 3) / 4), 0);
    ctx->VSSetShaderResources(0, 6, none);
    // 1.97p: + the last frame's map (moved with the corner) x 0.8: the map kept over the frames
    for (int k = 0; k < 4; ++k) { HalfRT t = g_gm[k]; g_gm[k] = g_gmP[k]; g_gmP[k] = t; }
    ID3D11RenderTargetView* kr[4] = { g_gm[0].rtv, g_gm[1].rtv, g_gm[2].rtv, g_gm[3].rtv };
    OmSet(ctx, 4, kr, 0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(g_vsGrassFull, 0, 0);
    oPSSetShader(ctx, g_psGrassKeep, 0, 0);
    ctx->PSSetConstantBuffers(0, 1, &g_grassFcb);
    ID3D11ShaderResourceView* ki[8] = { g_gmC[0].srv, g_gmC[1].srv, g_gmC[2].srv, g_gmC[3].srv, g_gmP[0].srv, g_gmP[1].srv, g_gmP[2].srv, g_gmP[3].srv };
    ctx->PSSetShaderResources(0, 8, ki);
    oDraw(ctx, 3, 0);
    ctx->PSSetShaderResources(0, 8, nul);
    OmSet(ctx, 0, 0, 0);
    gmPrev[0] = cb[32]; gmPrev[1] = cb[33]; gmPrev[2] = ext; gmPrevFrame = g_frame + 1;
    for (int k = 0; k < 4; ++k) ctx->GenerateMips(g_gm[k].srv);
    ProfMark(ctx, PR_GRASSMAP, 1);
    if (g_grassSoftBuf) {   // 1.97o: its place for the rain's passes
        float gs[4] = { cb[32], cb[33], cb[34], 1 };
        ctx->UpdateSubresource(g_grassSoftBuf, 0, 0, gs, 0, 0);
        g_grassMapFrame = g_frame + 1;
    }
    GroundMapDraw(ctx, cb, g_air.depth, g0);   // 2.2.0-dev.279 (ground.inc): the ground's heights, the low ground
    SnowMapDraw(ctx, cb, g_air.depth, g0, g1, g3);   // 2.2.0-dev.376 (snowmesh.inc): the snow map
    // 2.2.0-dev.132 (GrassTrail): the tyres' trail map: the last moved, faded, the car stamped
    if (cb[79] > 0.5f || cb[71] > 0.5f) {
        int nx = g_gtCur >= 0 ? 1 - g_gtCur : 0;
        OmSet(ctx, 1, &g_gt[nx].rtv, 0);
        D3D11_VIEWPORT tv = { 0, 0, (float)kGtSize, (float)kGtSize, 0, 1 };
        ctx->RSSetViewports(1, &tv);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->IASetInputLayout(0);
        ctx->VSSetShader(g_vsGrassFull, 0, 0);
        oPSSetShader(ctx, g_psGrassTrail, 0, 0);
        ctx->PSSetConstantBuffers(0, 1, &g_grassFcb);
        ID3D11ShaderResourceView* tp = g_gtCur >= 0 ? g_gt[g_gtCur].srv : 0;
        ctx->PSSetShaderResources(0, 1, &tp);
        oDraw(ctx, 3, 0);
        ctx->PSSetShaderResources(0, 1, nul);
        OmSet(ctx, 0, 0, 0);
        g_gtCur = nx; g_gtCorner[0] = cb[64]; g_gtCorner[1] = cb[65];
        cb[79] = 1;
    }
    // 2) the blades (1.97k: the mask a fifth target: soft ground under the blades, their depth; its copy for the feet)
    ProfMark(ctx, PR_GCOPY, 0);   // (2.2.0-dev.129: the grass's parts timed)
    ID3D11ShaderResourceView* feetD = GrassFeetDepth(ctx);   // (1.97p: before the depth is bound for writing)
    ctx->CopyResource(g_grassMaskB.t, g_grassMask.t);
    ProfMark(ctx, PR_GCOPY, 1);
    ProfMark(ctx, PR_GBLADE, 0);
    int ptG = (int)(g_p[266].v + 0.5f);   // (2.2.0-dev.129: 16 the depth and the clearing apart, 17 the first ring only)
    ID3D11RenderTargetView* br[5] = { g_grassGb[0], g_grassGb[1], g_grassGb[2], g_grassGb[3], g_grassMask.rtv };
    OmSet(ctx, 5, br, g_grassGbDsvW ? g_grassGbDsvW : g_grassGbDsv);   // (1.98c: one that writes)
    ctx->VSSetSamplers(0, 1, &g_grassSmp);
    D3D11_VIEWPORT gv = { 0, 0, W, Hh, 0, 1 };
    ctx->RSSetViewports(1, &gv);
    ctx->OMSetDepthStencilState(g_grassDsDraw, g_grassStRef);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(g_vsGrassBlade, 0, 0);
    oPSSetShader(ctx, ptG == 20 ? 0 : g_psGrassBlade, 0, 0);   // (2.2.0-dev.131: 20 no pixels written: the vertices' cost)
    ID3D11ShaderResourceView* bi[7] = { g_gm[0].srv, g_gm[1].srv, g_gm[2].srv, g_gm[3].srv, g_grassMaskB.srv, feetD, cb[79] > 0.5f && g_gtCur >= 0 ? g_gt[g_gtCur].srv : 0 };
    ctx->VSSetShaderResources(0, 7, bi);   // (2.2.0-dev.132: + the trail, t6)
    g_grassInst = 0;
    // 1.98c: each ring's tiles seen (GrassTiles), all in one buffer, a ring's from its offset
    static unsigned short tiles[kGrassTileMax * 2];
    int tOff[7] = {}, nRing = 0;
    for (int l = 0; l < (ptG == 17 ? 1 : 6) && g_p[P_GRASS].v > 0.5f && (g_p[P_SEASON].v < 1.5f || g_p[P_SEASON].v >= 2.5f); ++l) {   // (2.1.0 dev.23b: none in winter: under the snow)
        if (l && R0 * (float)(1 << (l - 1)) >= R) break;
        bool cl = clOn && (l == 0 || clAll);
        float sl = cl ? clSl[l] : s * (float)(1 << l), Rl = R0 * (float)(1 << l);
        float rIn = l ? 0.6f * R0 * (float)(1 << (l - 1)) : 0.0f, mg = sl * 1.5f + 0.5f + 1.2f * g_p[P_GRASS_HEIGHT].v;
        if (cl) mg += 0.5f * clWk[l];   // (2.2.0-dev.384: a card's reach)
        tOff[l + 1] = tOff[l] + GrassTiles(cb, sl, cl ? clN[l] : N, rIn - mg, (Rl < R ? Rl : R) + mg, mg, tiles + tOff[l] * 2, kGrassTileMax - tOff[l]);
        nRing = l + 1;
    }
    // 2.2.0-dev.386: the bushes' own layer: a 3 m world grid to Rb, its tiles after the rings'
    float Rb = R < 120.0f ? R : 120.0f;
    int Nb = (int)(2 * Rb / 3.0f) + 2, nBt = 0;
    if (Nb > 400) Nb = 400;
    if (clOn && nRing > 0 && g_p[P_GRASS_BUSH].v > 0.01f) {
        float mgB = 3.0f;
        nBt = GrassTiles(cb, 3.0f, Nb, -mgB, Rb + mgB, mgB, tiles + tOff[nRing] * 2, kGrassTileMax - tOff[nRing]);
    }
    g_grassTiles[0] = tOff[nRing] + nBt; g_grassTiles[1] = (unsigned)(nRing * ((N + 7) / 8) * ((N + 7) / 8));
    if (tOff[nRing] && SUCCEEDED(ctx->Map(g_grassTileVb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        memcpy(m.pData, tiles, (tOff[nRing] + nBt) * 4);
        ctx->Unmap(g_grassTileVb, 0);
    } else nRing = 0;
    ctx->IASetInputLayout(g_grassIl);
    ctx->IASetIndexBuffer(g_grassIb, DXGI_FORMAT_R16_UINT, 0);
    for (int l = 0; l < nRing; ++l) {
        int nt = tOff[l + 1] - tOff[l];
        if (nt <= 0) continue;
        float Rl = R0 * (float)(1 << l);
        bool cl = clOn && (l == 0 || clAll);
        cb[40] = cl ? clSl[l] : s * (float)(1 << l);
        cb[41] = (float)(cl ? clN[l] : N);   // (2.2.0-dev.384)
        cb[48] = l ? 0.6f * R0 * (float)(1 << (l - 1)) : 0.0f; cb[49] = Rl; cb[50] = (float)l;
        // 1.97i: blades a clump: 5 near (3 triangles each), then 8, 12, 16 of one triangle (the far rings were thin)
        // (1.98c: indexed: 5 corners a near blade, 3 a far one)
        // 1.98c: the second ring (6-20 m) the near blades' shape, 10 a clump, x2.4 wide (86 % of the first's cover); the
        // farther ones single triangles, 24, x4.5 / x8 (seen at a slant they overlap). The x1.6^l rings covered 70, 40,
        // 20 %, matching all (x3.3, x8.7, x10 single triangles) made a coarse step at each ring: both seen as "a wave"
        // (1.98c: the far ones 32, x2.6 / x3.6: x4.5 / x8 single triangles were seen as "huge triangles", the user; a
        // pixel's width at the least, vsBlade)
        int nb = l == 0 ? 7 : l == 1 ? 10 : 32, vpb = l <= 1 ? 5 : 3;
        cb[51] = l == 0 ? 1.0f : l == 1 ? 2.4f : l == 2 ? 2.6f : 3.6f;
        cb[52] = (float)nb; cb[53] = (float)vpb;
        {   // (1.98c: the debug's bits for vsBlade, modes 1-9; WND.zw the scatter's before)
            static const int bits[10] = { 0, 1 | 2 | 4 | 8 | 16, 1, 2, 64, 4, 8 | 16, 8, 16, 32 };
            int md = (int)(g_p[290].v + 0.5f);
            cb[46] = md > 0 && md < 10 ? (float)bits[md] : md == 16 ? 128.0f : 0.0f; cb[47] = 0;   // (16: why they drop)
        }
        // 2.2.0-dev.131 (tests): 21 no whole-clump check (WND.w), 22 the far clumps 16 blades (as wide x 1.4)
        cb[47] = ptG == 21 ? 1.0f : 0.0f;
        if (cl) {   // (2.2.0-dev.384: LV.w the clumps' bushes; dev.385: LB.x the cards' stretch, LB.y the shade side's light;
            // dev.386: LB.x 0.5 x R0 (GrassClumps 2: wider by the distance; 0 none), LB.z 0 (the grass, not the bushes))
            cb[51] = g_p[P_GRASS_BUSH].v; cb[52] = clAll ? 0.5f * R0 : 0.0f; cb[53] = g_p[P_GRASS_CLLIGHT].v; cb[54] = 0;
        }
        if (ptG == 22 && l >= 2) { nb = 16; cb[52] = 16; cb[51] *= 1.4f; }
        if (FAILED(ctx->Map(g_grassFcb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) break;
        memcpy(m.pData, cb, sizeof(cb));
        ctx->Unmap(g_grassFcb, 0);
        UINT stride = 4, off = (UINT)tOff[l] * 4;
        ctx->IASetVertexBuffers(0, 1, &g_grassTileVb, &stride, &off);
        SplitSave ss;   // (1.99: the split view: the blades on its right half only)
        SplitBegin(ctx, ss, false);
        if (cl) {   // 2.2.0-dev.384: the clumps (3 cards each: 18 indices)
            ctx->IASetInputLayout(g_clIl);
            ctx->IASetIndexBuffer(g_clIb, DXGI_FORMAT_R16_UINT, 0);
            ctx->VSSetShader(g_vsClump, 0, 0);
            oPSSetShader(ctx, ptG == 20 ? 0 : g_psClump, 0, 0);
            ctx->VSSetConstantBuffers(1, 1, &g_clMeshCb);
            ID3D11ShaderResourceView* ct[2] = { g_clTexC, g_clTexN };
            ctx->PSSetShaderResources(7, 2, ct);
            ctx->PSSetSamplers(1, 1, &g_clSmp);
            { ID3D11ShaderResourceView* pm[6] = { g_gm[0].srv, 0, 0, 0, g_grassMaskB.srv, feetD }; ctx->PSSetShaderResources(0, 6, pm); } ctx->PSSetSamplers(0, 1, &g_grassSmp);   // (dev.386: the lawn's map, its cut)
            oDrawIndexedInstanced(ctx, 18, (UINT)(nt * 64), 0, 0, 0);
            ID3D11ShaderResourceView* n2[2] = {};
            ctx->PSSetShaderResources(7, 2, n2);
            { ID3D11ShaderResourceView* z6[6] = {}; ctx->PSSetShaderResources(0, 6, z6); }   // (dev.387)
            ctx->IASetInputLayout(g_grassIl);
            ctx->IASetIndexBuffer(g_grassIb, DXGI_FORMAT_R16_UINT, 0);
            ctx->VSSetShader(g_vsGrassBlade, 0, 0);
            oPSSetShader(ctx, ptG == 20 ? 0 : g_psGrassBlade, 0, 0);
        } else oDrawIndexedInstanced(ctx, (UINT)(nb * (vpb == 5 ? 9 : 3)), (UINT)(nt * 64), vpb == 5 ? 0u : 90u, 0, 0);
        SplitEnd(ctx, ss);
        g_grassInst += (UINT)(nt * 64);
    }
    if (nBt > 0 && nRing > 0) {   // 2.2.0-dev.386: the bushes' layer (vsClump LB.z 1)
        float k54 = cb[54];
        cb[40] = 3.0f; cb[41] = (float)Nb; cb[46] = 0; cb[47] = 0;
        cb[48] = 0; cb[49] = Rb; cb[50] = 0; cb[51] = g_p[P_GRASS_BUSH].v;
        cb[52] = 0; cb[53] = g_p[P_GRASS_CLLIGHT].v; cb[54] = 1;
        if (SUCCEEDED(ctx->Map(g_grassFcb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
            memcpy(m.pData, cb, sizeof(cb));
            ctx->Unmap(g_grassFcb, 0);
            UINT stride = 4, off = (UINT)tOff[nRing] * 4;
            ctx->IASetVertexBuffers(0, 1, &g_grassTileVb, &stride, &off);
            SplitSave ss;
            SplitBegin(ctx, ss, false);
            ctx->IASetInputLayout(g_clIl);
            ctx->IASetIndexBuffer(g_clIb, DXGI_FORMAT_R16_UINT, 0);
            ctx->VSSetShader(g_vsClump, 0, 0);
            oPSSetShader(ctx, ptG == 20 ? 0 : g_psClump, 0, 0);
            ctx->VSSetConstantBuffers(1, 1, &g_clMeshCb);
            ID3D11ShaderResourceView* ct[2] = { g_clTexC, g_clTexN };
            ctx->PSSetShaderResources(7, 2, ct);
            ctx->PSSetSamplers(1, 1, &g_clSmp);
            { ID3D11ShaderResourceView* pm[6] = { g_gm[0].srv, 0, 0, 0, g_grassMaskB.srv, feetD }; ctx->PSSetShaderResources(0, 6, pm); } ctx->PSSetSamplers(0, 1, &g_grassSmp);
            oDrawIndexedInstanced(ctx, 18, (UINT)(nBt * 64), 0, 0, 0);
            ID3D11ShaderResourceView* n3[2] = {};
            ctx->PSSetShaderResources(7, 2, n3);
            { ID3D11ShaderResourceView* z6[6] = {}; ctx->PSSetShaderResources(0, 6, z6); }   // (dev.387)
            ctx->IASetInputLayout(g_grassIl);
            ctx->IASetIndexBuffer(g_grassIb, DXGI_FORMAT_R16_UINT, 0);
            ctx->VSSetShader(g_vsGrassBlade, 0, 0);
            oPSSetShader(ctx, ptG == 20 ? 0 : g_psGrassBlade, 0, 0);
            SplitEnd(ctx, ss);
            g_grassInst += (UINT)(nBt * 64);
        }
        cb[54] = k54;
    }
    { ID3D11ShaderResourceView* n0[6] = {}; ctx->PSSetShaderResources(0, 6, n0); }   // (dev.386: the map off the pixel stage; dev.387 + t4, t5)
    SnowMeshDraw(ctx, cam);   // 2.2.0-dev.376 (snowmesh.inc): the snow's mesh, into the same targets
    if (SnowMeshDrawn() && !nRing) nRing = -1;   // (its depth into the depth read, the picture under it cleared: as the blades)
    ctx->VSSetShaderResources(0, 6, none);
    { ID3D11ShaderResourceView* n1 = 0; ctx->VSSetShaderResources(6, 1, &n1); }
    ProfMark(ctx, PR_GBLADE, 1);
    ProfMark(ctx, PR_GOUT, 0);
    // 1.98c: the picture (the sun draw's target) under the blades cleared, when it is the frame's size (2.2.0-dev.129: in
    // the depth's pass when it can, PerfTest 16 apart)
    bool clearOk = false;
    static int clearLog;
    if (nRing && g_psGrassClear && sRtv[0]) {
        ID3D11Resource* r = 0;
        sRtv[0]->GetResource(&r);
        D3D11_TEXTURE2D_DESC td = {};
        if (r) { ((ID3D11Texture2D*)r)->GetDesc(&td); r->Release(); }
        clearOk = td.Width == g_grassMaskW && td.Height == g_grassMaskH;
        if (clearLog < 2) { ++clearLog; Log("grass: the picture under the blades %s (its target %ux%u format %d)", clearOk ? "cleared" : "not cleared", td.Width, td.Height, (int)td.Format); }
    }
    bool merged = false;
    if (nRing) { OmSet(ctx, 0, 0, 0); merged = GrassDepthOut(ctx, clearOk && ptG != 16 ? sRtv[0] : 0); }
    {
        static int mergedLog = -1;
        if (nRing && clearOk && mergedLog != (int)merged) { mergedLog = (int)merged; Log("grass: the clearing %s", merged ? "in the depth's pass" : "a pass of its own"); }
    }
    bool dbgSnap = nRing > 0;
    if (clearOk && !merged) {
        {
            OmSet(ctx, 1, &sRtv[0], 0);
            ctx->OMSetBlendState(0, 0, 0xffffffff);
            ctx->OMSetDepthStencilState(g_grassDsOff, 0);
            ctx->IASetInputLayout(0);
            ctx->VSSetShader(g_vsGrassFull, 0, 0);
            oPSSetShader(ctx, g_psGrassClear, 0, 0);
            ID3D11ShaderResourceView* ci[5] = { g_grassMask.srv, 0, 0, 0, g_grassMaskB.srv };
            ctx->PSSetShaderResources(0, 5, ci);
            oDraw(ctx, 3, 0);
            ctx->PSSetShaderResources(0, 5, nul);
            OmSet(ctx, 0, 0, 0);
        }
    }
    ProfMark(ctx, PR_GOUT, 1);
    if (dbgSnap) GrassDbgSnapScene(ctx, sRtv[0]);   // 1.98c: the debug's picture (and its stages 2, 6)
    // restore
    OmSet(ctx, 8, sRtv, sDsv);
    ctx->VSSetShaderResources(0, 6, sVsrv);
    ctx->PSSetShaderResources(0, 128, sPsrv);
    ctx->RSSetViewports(nVp, sVp);
    ctx->VSSetShader(sVs, 0, 0); oPSSetShader(ctx, sPs, 0, 0); ctx->GSSetShader(sGs, 0, 0);
    ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop);
    ctx->IASetVertexBuffers(0, 1, &sVb, &sVbS, &sVbO); ctx->IASetIndexBuffer(sIb, sIbF, sIbO);
    ctx->OMSetBlendState(sBl, sBf, sBm); ctx->OMSetDepthStencilState(sDs, sRef); ctx->RSSetState(sRs);
    ctx->VSSetConstantBuffers(0, 1, &sVcb);
    ctx->PSSetConstantBuffers(0, 1, &sPcb);
    ctx->VSSetSamplers(0, 1, &sVsm);
    ctx->VSSetConstantBuffers(1, 1, &sVcb1); ctx->PSSetSamplers(1, 1, &sPsm1); ctx->PSSetSamplers(0, 1, &sPsm0);
    IUnknown* rel[] = { sDsv, sVs, sPs, sGs, sIl, sBl, sDs, sRs, sVcb, sVsm, sPcb, sVb, sIb, sVcb1, sPsm1, sPsm0 };
    for (int i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); ++i) if (rel[i]) rel[i]->Release();
    for (int i = 0; i < 6; ++i) if (sVsrv[i]) sVsrv[i]->Release();
    for (int i = 0; i < 128; ++i) if (sPsrv[i]) { sPsrv[i]->Release(); sPsrv[i] = 0; }
    for (int i = 0; i < 8; ++i) if (sRtv[i]) sRtv[i]->Release();
    ProfMark(ctx, PR_GRASS, 1);
}

static TerrPs* GrassTerrOf(ID3D11PixelShader* ps)
{
    LONG n = g_terrN;
    // (2.2.0-dev.153: the answer for the shader of the draw before kept: runs of draws share it)
    static ID3D11PixelShader* lastPs; static LONG lastN = -1; static TerrPs* last;
    if (ps == lastPs && n == lastN) return last;
    TerrPs* r = 0;
    for (LONG k = 0; k < n && k < 128 && !r; ++k) if (g_terr[k].ps == ps) r = &g_terr[k];
    lastPs = ps; lastN = n; last = r;
    return r;
}

static bool GrassIsTex(ID3D11ShaderResourceView* v)
{
    if (!v) return false;
    ID3D11Resource* r = 0;
    v->GetResource(&r);
    if (!r) return false;
    TxInfo* e = TxFind((ID3D11Texture2D*)r, false);
    r->Release();
    if (!e || !e->hash) return false;
    for (int k = 0; k < g_grassTexN; ++k) if (g_grassTex[k] == e->hash) return true;
    return false;
}

// 1.97n: before a draw (gamewet.inc): a lawn's? (a terrain shader, a grass layer bound; the grass on)
// 1.98: the lawns are found with the grass off too (no puddles on them); "Grass" draws the blades only
static bool GrassDryDraw(ID3D11DeviceContext* ctx)
{
    if (!g_terrN) return false;
    TerrPs* te = GrassTerrOf(g_lastPS);
    if (!te) return false;
    bool g = false;
    for (int k = 0; k < 3 && !g; ++k) {
        if (te->t[k] < 0) continue;
        ID3D11ShaderResourceView* v = 0;
        ctx->PSGetShaderResources(te->t[k], 1, &v);
        g = GrassIsTex(v);
        if (v) v->Release();
    }
    return g;
}

static void GrassDiagSrvs(const char* where, ID3D11DeviceContext* ctx);   // (1.98c diagnostics, below)
static void GrassDbgSnapScene(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* scene);

// 2.1.0: the puddles' character by the ground's texture (scripts\NewLook_puddles.txt: "hash value" lines; read again
// when it changes). 1: as before (flat: mirror puddles); lower: the water between the stones, duller; 0: none. For the
// 3-layer ground shaders: each layer's value, blended by the draw's mask as the grass share (the same mask shader),
// into g_wetMat (x: the value, 0: none written: as 1) where the draw is the visible surface. Read by Wetness (t121).
struct PudTex { unsigned long long h; float v, g; };   // (2.1.0 dev.14: g: the dry gloss kept)
static PudTex g_pud[256];
static int g_pudN;
static HalfRT g_wetMat;
static UINT g_wetMatW, g_wetMatH, g_wetMatFrame, g_pudDraws, g_pudSeen;   // (draws into the mask, terrain draws with a listed layer)
static void PudLoad()
{
    static FILETIME seen;
    static UINT nextCheck;
    if (g_frame < nextCheck) return;
    nextCheck = g_frame + 90;
    char p[MAX_PATH];
    sprintf(p, "%sNewLook_puddles.txt", g_dir);
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExA(p, GetFileExInfoStandard, &fa)) { g_pudN = 0; return; }
    if (!CompareFileTime(&fa.ftLastWriteTime, &seen)) return;
    seen = fa.ftLastWriteTime;
    FILE* f = fopen(p, "r");
    if (!f) return;
    char line[512];
    int n = 0;
    while (n < 256 && fgets(line, sizeof(line), f)) {
        unsigned long long h = 0;
        float v = 1, gl = 1;
        if (line[0] == '#' || sscanf(line, "%llx %f %f", &h, &v, &gl) < 2 || !h) continue;
        g_pud[n].h = h; g_pud[n].v = v < 0 ? 0 : v > 1 ? 1 : v; g_pud[n].g = gl < 0 ? 0 : gl > 1 ? 1 : gl; ++n;
    }
    fclose(f);
    g_pudN = n;
    Log("puddles: %d textures in NewLook_puddles.txt", n);
}
static void PudOf(ID3D11ShaderResourceView* v, float* pv, float* pg)
{
    *pv = *pg = 1;
    if (!v || !g_pudN) return;
    ID3D11Resource* r = 0;
    v->GetResource(&r);
    if (!r) return;
    TxInfo* e = TxFind((ID3D11Texture2D*)r, false);
    r->Release();
    if (!e || !e->hash) return;
    for (int k = 0; k < g_pudN; ++k) if (g_pud[k].h == e->hash) { *pv = g_pud[k].v; *pg = g_pud[k].g; return; }
}
static void PudAfterDraw(ID3D11DeviceContext* ctx, const DrawCall& d, TerrPs* te, ID3D11ShaderResourceView* const* sv)
{
    PudLoad();
    if (!g_pudN || g_p[P_PUD_TEX].v < 0.5f) return;
    float pf[8] = { 1, 1, 1, 0, 1, 1, 1, 0 };   // GF: the puddles, GF2: the dry gloss, per layer
    for (int k = 0; k < 3; ++k) PudOf(sv[k], &pf[k], &pf[4 + k]);
    if (pf[0] > 0.999f && pf[1] > 0.999f && pf[2] > 0.999f && pf[4] > 0.999f && pf[5] > 0.999f && pf[6] > 0.999f) return;
    ++g_pudSeen;
    ID3D11RenderTargetView* rtv[4] = {};
    ID3D11DepthStencilView* dsv = 0;
    ctx->OMGetRenderTargets(4, rtv, &dsv);
    ID3D11Resource* nres = 0;
    g_air.normal->GetResource(&nres);
    if (nres) nres->Release();
    bool gb = false;
    for (int k = 0; k < 4; ++k) if (rtv[k]) { ID3D11Resource* q = 0; rtv[k]->GetResource(&q); if (q == nres) gb = true; if (q) q->Release(); }
    if (rtv[0] && dsv && gb) {
        ID3D11Resource* r = 0;
        rtv[0]->GetResource(&r);
        D3D11_TEXTURE2D_DESC td = {};
        if (r) { ((ID3D11Texture2D*)r)->GetDesc(&td); r->Release(); }
        if (td.Width && (td.Width != g_wetMatW || td.Height != g_wetMatH || !g_wetMat.t)) {
            FreeRT(g_wetMat);
            if (MakeRT(g_wetMat, td.Width, td.Height, DXGI_FORMAT_R16G16B16A16_FLOAT, false)) { g_wetMatW = td.Width; g_wetMatH = td.Height; Log("puddles: material mask %ux%u", td.Width, td.Height); }
            else { g_wetMatW = g_wetMatH = 0; Log("puddles: no material mask"); }
        }
        if (g_wetMat.t) {
            if (g_wetMatFrame != g_frame + 1) {
                float z[4] = {};
                ctx->ClearRenderTargetView(g_wetMat.rtv, z);
                g_wetMatFrame = g_frame + 1;
            }
            if (memcmp(pf, g_grassCbData, 32)) { memcpy(g_grassCbData, pf, 32); ctx->UpdateSubresource(g_grassCb, 0, 0, pf, 0, 0); }
            ID3D11PixelShader* sPs = 0; ctx->PSGetShader(&sPs, 0, 0);
            ID3D11Buffer* sCb = 0; ctx->PSGetConstantBuffers(10, 1, &sCb);
            ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
            ID3D11BlendState* sBl = 0; FLOAT bf[4]; UINT bm; ctx->OMGetBlendState(&sBl, bf, &bm);
            OmSet(ctx, 1, &g_wetMat.rtv, dsv);
            ctx->OMSetDepthStencilState(g_grassDsEq, 0);
            ctx->OMSetBlendState(0, 0, 0xffffffff);
            oPSSetShader(ctx, te->mask, 0, 0);
            ctx->PSSetConstantBuffers(10, 1, &g_grassCb);
            ID3D11SamplerState* sSm = 0; ctx->PSGetSamplers(15, 1, &sSm);
            PsSmp(ctx, 15, 1, &g_grassMaskSmp);
            Replay(ctx, d);
            ++g_pudDraws;
            PsSmp(ctx, 15, 1, &sSm);
            if (sSm) sSm->Release();
            oPSSetShader(ctx, sPs, 0, 0);
            ctx->PSSetConstantBuffers(10, 1, &sCb);
            ctx->OMSetDepthStencilState(sDs, sRef);
            ctx->OMSetBlendState(sBl, bf, bm);
            OmSet(ctx, 4, rtv, dsv);
            IUnknown* rel[] = { sPs, sCb, sDs, sBl };
            for (int k = 0; k < 4; ++k) if (rel[k]) rel[k]->Release();
        }
    }
    for (int k = 0; k < 4; ++k) if (rtv[k]) rtv[k]->Release();
    if (dsv) dsv->Release();
}

// after a terrain draw: its grass share into the mask where it is the visible surface
static void GrassAfterDraw(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    TerrPs* te = GrassTerrOf(g_lastPS);
    if (!te || !g_enabled || !g_air.normal || !GrassEnsure() || !GrassMaskFor(*te)) return;
    ++g_grassTerrDraws;
    ID3D11ShaderResourceView* sv[3] = {};
    for (int k = 0; k < 3; ++k) if (te->t[k] >= 0) ctx->PSGetShaderResources(te->t[k], 1, &sv[k]);
    PudAfterDraw(ctx, d, te, sv);   // 2.1.0: the puddles' character by texture
    float f[4] = { GrassIsTex(sv[0]) ? 1.0f : 0.0f, GrassIsTex(sv[1]) ? 1.0f : 0.0f, GrassIsTex(sv[2]) ? 1.0f : 0.0f, 0 };
    for (int k = 0; k < 3; ++k) if (sv[k]) sv[k]->Release();
    bool lawnTex = f[0] + f[1] + f[2] > 0;   // 2.2.0-dev.376: in winter with the snow's mesh any terrain draw notes the G-buffer
    if (!lawnTex && !SnowMeshOn()) return;
    if (lawnTex) ++g_grassDraws;
    ID3D11RenderTargetView* rtv[4] = {};
    ID3D11DepthStencilView* dsv = 0;
    ctx->OMGetRenderTargets(4, rtv, &dsv);
    // 1.97d: the main G-buffer only (its normal target the one the game's lighting reads): the terrain is drawn into
    // reflections and maps too (512^2, 1024^2: the mask was made again at each size, several times a frame)
    ID3D11Resource* nres = 0;
    g_air.normal->GetResource(&nres);
    if (nres) nres->Release();
    bool gb = false;
    for (int k = 0; k < 4; ++k) if (rtv[k]) { ID3D11Resource* q = 0; rtv[k]->GetResource(&q); if (q == nres) gb = true; if (q) q->Release(); }
    if (rtv[0] && dsv && gb) {
        ID3D11Resource* r = 0;
        rtv[0]->GetResource(&r);
        D3D11_TEXTURE2D_DESC td = {};
        if (r) { ((ID3D11Texture2D*)r)->GetDesc(&td); r->Release(); }
        if (td.Width && (td.Width != g_grassMaskW || td.Height != g_grassMaskH || !g_grassMask.t)) {
            FreeRT(g_grassMask);
            FreeRT(g_grassMaskB);
            if (MakeRT(g_grassMask, td.Width, td.Height, DXGI_FORMAT_R32G32_FLOAT, false) && MakeRT(g_grassMaskB, td.Width, td.Height, DXGI_FORMAT_R32G32_FLOAT, false)) { g_grassMaskW = td.Width; g_grassMaskH = td.Height; Log("grass: mask %ux%u", td.Width, td.Height); }
            else { g_grassMaskW = g_grassMaskH = 0; Log("grass: no mask target"); }
        }
        if (g_grassMask.t) {
            if (g_grassMaskFrame != g_frame + 1) {
                float z[4] = {};
                ctx->ClearRenderTargetView(g_grassMask.rtv, z);
                g_grassMaskFrame = g_frame + 1;
            }
            if (!lawnTex) {   // (dev.376: no lawn: only the view, targets and depth test noted, nothing drawn)
                ID3D11DepthStencilState* cDs = 0; UINT cRef = 0; ctx->OMGetDepthStencilState(&cDs, &cRef);
                GrassNoteGb(ctx, rtv, dsv, cDs, cRef);
                if (cDs) cDs->Release();
                for (int k = 0; k < 4; ++k) if (rtv[k]) rtv[k]->Release();
                if (dsv) dsv->Release();
                return;
            }
            float f8[8] = { f[0], f[1], f[2], f[3], 0, 0, 0, 0 };
            if (memcmp(f8, g_grassCbData, 32)) { memcpy(g_grassCbData, f8, 32); ctx->UpdateSubresource(g_grassCb, 0, 0, f8, 0, 0); }
            ID3D11PixelShader* sPs = 0; ctx->PSGetShader(&sPs, 0, 0);
            ID3D11Buffer* sCb = 0; ctx->PSGetConstantBuffers(10, 1, &sCb);
            ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
            ID3D11BlendState* sBl = 0; FLOAT bf[4]; UINT bm; ctx->OMGetBlendState(&sBl, bf, &bm);
            OmSet(ctx, 1, &g_grassMask.rtv, dsv);
            ctx->OMSetDepthStencilState(g_grassDsEq, 0);
            ctx->OMSetBlendState(0, 0, 0xffffffff);
            oPSSetShader(ctx, te->mask, 0, 0);
            ctx->PSSetConstantBuffers(10, 1, &g_grassCb);
            ID3D11SamplerState* sSm = 0; ctx->PSGetSamplers(15, 1, &sSm);
            PsSmp(ctx, 15, 1, &g_grassMaskSmp);
            Replay(ctx, d);
            PsSmp(ctx, 15, 1, &sSm);
            if (sSm) sSm->Release();
            oPSSetShader(ctx, sPs, 0, 0);
            ctx->PSSetConstantBuffers(10, 1, &sCb);
            ctx->OMSetDepthStencilState(sDs, sRef);
            ctx->OMSetBlendState(sBl, bf, bm);
            OmSet(ctx, 4, rtv, dsv);
            GrassNoteGb(ctx, rtv, dsv, sDs, sRef);   // 1.97g: the view, targets and depth test for the blades
            IUnknown* rel[] = { sPs, sCb, sDs, sBl };
            for (int k = 0; k < 4; ++k) if (rel[k]) rel[k]->Release();
        }
    }
    for (int k = 0; k < 4; ++k) if (rtv[k]) rtv[k]->Release();
    if (dsv) dsv->Release();
}

// 1.97k: the mask for the rain's passes (t85): soft ground, no puddles, no wet sheen (none when not made this frame)
// 1.97o: + the map (t86) and its place (t87); this frame's or the last's (the wet gloss pass comes before the map's
// making), not only this frame's
static ID3D11ShaderResourceView* SeasonCoverSrv();   // (season.inc)
static ID3D11ShaderResourceView* GroundMapSrv();     // (ground.inc)
static void GrassSoftBind(ID3D11DeviceContext* ctx)
{
    bool on = g_enabled;   // (1.98: the lawns with the grass off too)
    bool mask = on && g_grassMask.srv && g_grassMaskFrame && g_frame + 1 - g_grassMaskFrame <= 1;
    bool map = on && g_grassSoftSrv && g_gm[0].srv && g_grassMapFrame && g_frame + 1 - g_grassMapFrame <= 1;
    ++g_grassSoftN[0];
    if (!mask) ++g_grassSoftN[1];
    if (!map) ++g_grassSoftN[2];
    ID3D11ShaderResourceView* v[3] = { mask ? g_grassMask.srv : 0, map ? g_gm[0].srv : 0, map ? g_grassSoftSrv : 0 };
    ctx->PSSetShaderResources(85, 3, v);
    ID3D11ShaderResourceView* pm = g_wetMat.srv && g_wetMatFrame == g_frame + 1 ? g_wetMat.srv : 0;   // 2.1.0: the puddles' character
    ctx->PSSetShaderResources(121, 1, &pm);
    ID3D11ShaderResourceView* lc = SeasonCoverSrv();   // 2.1.0 dev.20: the fallen leaves' cover (t127: no puddle under them)
    ctx->PSSetShaderResources(127, 1, &lc);
    ID3D11ShaderResourceView* gm = GroundMapSrv();   // 2.2.0-dev.279: the low ground's map (t44; none: the screen's way)
    ctx->PSSetShaderResources(44, 1, &gm);
}

// 1.98c (diagnostics, the grass still see-through): which of the G-buffer's targets, its depth, the depth read a
// resource is (-1 none of them), its size and format
static int GrassWhich(ID3D11Resource* r)
{
    if (!r) return -1;
    int w = -1;
    for (int k = 0; k < 4 && w < 0; ++k) if (g_grassGb[k]) { ID3D11Resource* q = 0; g_grassGb[k]->GetResource(&q); if (q == r) w = k; if (q) q->Release(); }
    if (w < 0 && g_grassGbDsv) { ID3D11Resource* q = 0; g_grassGbDsv->GetResource(&q); if (q == r) w = 4; if (q) q->Release(); }
    if (w < 0 && g_air.depth) { ID3D11Resource* q = 0; g_air.depth->GetResource(&q); if (q == r) w = 5; if (q) q->Release(); }
    return w;
}
static void GrassDescribe(char* out, ID3D11Resource* r)
{
    D3D11_RESOURCE_DIMENSION dim;
    r->GetType(&dim);
    if (dim != D3D11_RESOURCE_DIMENSION_TEXTURE2D) { sprintf(out, "dim %d", (int)dim); return; }
    D3D11_TEXTURE2D_DESC d;
    ((ID3D11Texture2D*)r)->GetDesc(&d);
    static const char* nm[7] = { "-", "G0", "G1", "G2", "G3", "DSV", "depth read" };
    sprintf(out, "%ux%u f%d x%u [%s]", d.Width, d.Height, (int)d.Format, d.SampleDesc.Count, nm[GrassWhich(r) + 1]);
}
static void GrassDiagSrvs(const char* where, ID3D11DeviceContext* ctx)
{
    ID3D11ShaderResourceView* v[16] = {};
    ctx->PSGetShaderResources(0, 16, v);
    char line[2048];
    int L = sprintf(line, "grass diag: %s, ps %p %s, its textures:", where, g_lastPS, PsNameOf(g_lastPS));
    for (int k = 0; k < 16; ++k) {
        if (!v[k]) continue;
        ID3D11Resource* r = 0;
        v[k]->GetResource(&r);
        char d[128] = "?";
        if (r) { GrassDescribe(d, r); r->Release(); }
        if (L < 1900) L += sprintf(line + L, " t%d %s;", k, d);
        v[k]->Release();
    }
    ID3D11RenderTargetView* rt[8] = {};
    ID3D11DepthStencilView* ds = 0;
    ctx->OMGetRenderTargets(8, rt, &ds);
    if (L < 1900) L += sprintf(line + L, " | targets:");
    for (int k = 0; k < 8; ++k) {
        if (!rt[k]) continue;
        ID3D11Resource* r = 0;
        rt[k]->GetResource(&r);
        char d[128] = "?";
        if (r) { GrassDescribe(d, r); r->Release(); }
        if (L < 1900) L += sprintf(line + L, " o%d %s;", k, d);
        rt[k]->Release();
    }
    if (ds) {
        ID3D11Resource* r = 0;
        ds->GetResource(&r);
        char d[128] = "?";
        if (r) { GrassDescribe(d, r); r->Release(); }
        if (L < 1900) L += sprintf(line + L, " depth %s", d);
        ds->Release();
    }
    Log("%s", line);
}

// ---- 1.98c: the grass's debug (GrassDebug, 290): 1-9 the blades' G-buffer values replaced one at a time (vsBlade);
// the picture (the game's sun draw's target) copied at a stage and put back at the end of our air pass (the game's
// final draw reads its own copy of it, made before: put back there it showed nothing): 10 before the game's sun draw
// (after its draws before it), 11 after it, 12 after our sun pass; 13 / 14 the albedo target right after the blades /
// at the game's sun draw, drawn into the picture there. And counted: the game's draws into the G-buffer after the
// blades, its sun draws a frame, the blades' frames
static const int P_GRASS_DBG = 290;
static ID3D11Resource* g_grassDbgScene;               // the picture (its texture)
static ID3D11Texture2D* g_grassDbgSnap;               // its copy at the stage
static ID3D11Texture2D* g_grassDbgAlb;                // the albedo's copy (6, 7)
static ID3D11ShaderResourceView* g_grassDbgAlbSrv;
static ID3D11RenderTargetView* g_grassDbgSceneRtv;
static ID3D11PixelShader* g_psGrassShow;
static ID3D11Texture2D* g_grassDbgDepth;              // the depth the game's sun draw reads, copied before ours goes in (15)
static ID3D11ShaderResourceView* g_grassDbgDepthSrv;
static ID3D11PixelShader* g_psGrassDepthChk;
static unsigned g_grassSunDepthN[3];                  // the sun draw's depth: the one ours went into, another, not like ours
static const char* kGrassDepthChkSrc = R"HLSL(
Texture2D<float> tD : register(t0);
Texture2D<float2> tM : register(t1);
float4 main(float4 pos : SV_Position) : SV_Target
{
    int3 p = int3(pos.xy, 0);
    float2 m = tM.Load(p);
    if (m.x < 0.999) discard;
    float d = tD.Load(p);
    return abs(d - m.y) <= max(1e-6, abs(d) * 2e-5) ? float4(0, 0.6, 0, 1) : float4(0.8, 0, 0, 1);
}
)HLSL";
static unsigned g_grassDbgFrame, g_grassDbgGb, g_grassDbgAfterN, g_grassSunDraws;
static const void* g_grassDbgFirstPs;
static const char* kGrassShowSrc = R"HLSL(
Texture2D tA : register(t0);
float4 main(float4 pos : SV_Position) : SV_Target { float3 c = tA.Load(int3(pos.xy, 0)).rgb; return float4(c * c * 2, 1); }
)HLSL";
static int GrassDbgMode() { return (int)(g_p[P_GRASS_DBG].v + 0.5f); }
static bool GrassDbgCopy(ID3D11DeviceContext* ctx, ID3D11Texture2D** dst, ID3D11Resource* src)
{
    if (!src) return false;
    D3D11_TEXTURE2D_DESC d;
    ((ID3D11Texture2D*)src)->GetDesc(&d);
    if (*dst) {
        D3D11_TEXTURE2D_DESC c;
        (*dst)->GetDesc(&c);
        if (c.Width != d.Width || c.Height != d.Height || c.Format != d.Format) {
            (*dst)->Release(); *dst = 0;
            if (dst == &g_grassDbgAlb && g_grassDbgAlbSrv) { g_grassDbgAlbSrv->Release(); g_grassDbgAlbSrv = 0; }
            if (dst == &g_grassDbgDepth && g_grassDbgDepthSrv) { g_grassDbgDepthSrv->Release(); g_grassDbgDepthSrv = 0; }
        }
    }
    if (!*dst) {
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.MiscFlags = 0; d.CPUAccessFlags = 0; d.Usage = D3D11_USAGE_DEFAULT; d.MipLevels = 1;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, dst))) { *dst = 0; Log("grass debug: no copy (format %d)", (int)d.Format); return false; }
    }
    ctx->CopyResource(*dst, src);
    return true;
}
// at the blades' end: the picture's texture (the sun draw's target), and the albedo (13)
static void GrassDbgSnapScene(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* scene)
{
    int mode = GrassDbgMode();
    if (!mode || !scene) return;
    ID3D11Resource* r = 0;
    scene->GetResource(&r);
    if (r != g_grassDbgScene) {
        if (g_grassDbgScene) g_grassDbgScene->Release();
        if (g_grassDbgSceneRtv) g_grassDbgSceneRtv->Release();
        g_grassDbgScene = r; if (r) r->AddRef();
        g_grassDbgSceneRtv = scene; scene->AddRef();
    }
    if (r) r->Release();
    if (mode == 13 && g_grassGb[1]) {
        ID3D11Resource* a = 0;
        g_grassGb[1]->GetResource(&a);
        if (GrassDbgCopy(ctx, &g_grassDbgAlb, a)) g_grassDbgFrame = g_frame + 1;
        if (a) a->Release();
    }
}
// at a stage (2 before the game's sun draw, 3 after it, 4 after our sun pass, 7 the albedo at the game's sun draw): once a
// frame; 5 (our air pass's end): shown
static void GrassDbgShow(ID3D11DeviceContext* ctx);
static void GrassDbgStage(ID3D11DeviceContext* ctx, int stage)
{
    int mode = GrassDbgMode();
    if (stage == 5) { GrassDbgShow(ctx); return; }
    int want = mode == 10 ? 2 : mode == 11 ? 3 : mode == 12 ? 4 : mode == 14 ? 7 : 0;
    if (want != stage || g_grassDbgFrame == g_frame + 1 || g_grassDrawnFrame != g_frame + 1) return;
    if (stage == 7) {
        if (!g_grassGb[1]) return;
        ID3D11Resource* a = 0;
        g_grassGb[1]->GetResource(&a);
        if (GrassDbgCopy(ctx, &g_grassDbgAlb, a)) g_grassDbgFrame = g_frame + 1;
        if (a) a->Release();
        return;
    }
    if (GrassDbgCopy(ctx, &g_grassDbgSnap, g_grassDbgScene)) g_grassDbgFrame = g_frame + 1;
}
// at our air pass's end: the stage's picture put back (10-12), the albedo drawn into it (13, 14), the depth check (15:
// on the blades green where the depth the game's sun draw read was theirs, red where it was what stood behind them)
static ID3D11PixelShader* GrassDbgPs(ID3D11PixelShader** ps, const char* src, const char* name)
{
    if (!*ps && g_compile) {
        ID3DBlob *code = 0, *err = 0;
        if (SUCCEEDED(g_compile(src, strlen(src), name, 0, 0, "main", "ps_4_0", 0, 0, &code, &err))) {
            g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, ps);
            code->Release();
        } else if (err) { Log("grass debug: %s: %s", name, (const char*)err->GetBufferPointer()); err->Release(); }
    }
    return *ps;
}
static void GrassDbgShow(ID3D11DeviceContext* ctx)
{
    int mode = GrassDbgMode();
    if (mode < 10 || g_grassDbgFrame != g_frame + 1 || !g_grassDbgScene || !g_grassDbgSceneRtv) return;
    if (mode <= 12) { if (g_grassDbgSnap) ctx->CopyResource(g_grassDbgScene, g_grassDbgSnap); return; }
    ID3D11ShaderResourceView* in[2] = {};
    ID3D11PixelShader* ps = 0;
    if (mode == 15) {
        if (!g_grassDbgDepth || !g_grassMask.srv) return;
        if (!g_grassDbgDepthSrv) {
            D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
            sd.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
            sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sd.Texture2D.MipLevels = 1;
            if (FAILED(g_dev->CreateShaderResourceView(g_grassDbgDepth, &sd, &g_grassDbgDepthSrv))) { g_grassDbgDepthSrv = 0; return; }
        }
        in[0] = g_grassDbgDepthSrv; in[1] = g_grassMask.srv;
        ps = GrassDbgPs(&g_psGrassDepthChk, kGrassDepthChkSrc, "grassdepthchk");
    } else {
        if (!g_grassDbgAlb) return;
        if (!g_grassDbgAlbSrv) {
            D3D11_TEXTURE2D_DESC d;
            g_grassDbgAlb->GetDesc(&d);
            D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
            sd.Format = d.Format == DXGI_FORMAT_R8G8B8A8_TYPELESS ? DXGI_FORMAT_R8G8B8A8_UNORM : d.Format;
            sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sd.Texture2D.MipLevels = 1;
            if (FAILED(g_dev->CreateShaderResourceView(g_grassDbgAlb, &sd, &g_grassDbgAlbSrv))) { g_grassDbgAlbSrv = 0; return; }
        }
        in[0] = g_grassDbgAlbSrv;
        ps = GrassDbgPs(&g_psGrassShow, kGrassShowSrc, "grassshow");
    }
    if (!ps || !g_vsGrassFull) return;
    ID3D11RenderTargetView* sRtv[8] = {}; ID3D11DepthStencilView* sDsv = 0; ctx->OMGetRenderTargets(8, sRtv, &sDsv);
    ID3D11VertexShader* sVs = 0; ctx->VSGetShader(&sVs, 0, 0);
    ID3D11PixelShader* sPs = 0; ctx->PSGetShader(&sPs, 0, 0);
    ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
    D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
    ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
    ID3D11DepthStencilState* sDs = 0; UINT sRef; ctx->OMGetDepthStencilState(&sDs, &sRef);
    ID3D11ShaderResourceView* sSrv[2] = {}; ctx->PSGetShaderResources(0, 2, sSrv);
    D3D11_VIEWPORT sVp[16]; UINT nVp = 16; ctx->RSGetViewports(&nVp, sVp);
    D3D11_TEXTURE2D_DESC d;
    ((ID3D11Texture2D*)g_grassDbgScene)->GetDesc(&d);
    D3D11_VIEWPORT v = { 0, 0, (float)d.Width, (float)d.Height, 0, 1 };
    OmSet(ctx, 1, &g_grassDbgSceneRtv, 0);
    ctx->RSSetViewports(1, &v);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    ctx->OMSetDepthStencilState(g_grassDsOff, 0);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(g_vsGrassFull, 0, 0);
    oPSSetShader(ctx, ps, 0, 0);
    ctx->PSSetShaderResources(0, 2, in);
    oDraw(ctx, 3, 0);
    OmSet(ctx, 8, sRtv, sDsv);
    ctx->RSSetViewports(nVp, sVp);
    ctx->VSSetShader(sVs, 0, 0); oPSSetShader(ctx, sPs, 0, 0);
    ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop);
    ctx->OMSetBlendState(sBl, sBf, sBm); ctx->OMSetDepthStencilState(sDs, sRef);
    ctx->PSSetShaderResources(0, 2, sSrv);
    IUnknown* rel[] = { sDsv, sVs, sPs, sIl, sBl, sDs, sSrv[0], sSrv[1] };
    for (int i = 0; i < 8; ++i) if (rel[i]) rel[i]->Release();
    for (int i = 0; i < 8; ++i) if (sRtv[i]) sRtv[i]->Release();
}
// 1.98c: the depth read written again by the game after the blades, before its sun draw (the check, GrassDebug 15: at
// the sun draw it no longer held them, the same texture they went into; what the game drew before its sun draw by it,
// its reflections of the cars on the wet ground, showed through them in a box). Its writes noted (a copy into it, a draw
// with it a target); before the next draw that reads it the blades' depth (the G-buffer's) is copied in again. Logged
static unsigned g_grassDepthDirty, g_grassDepthW[3], g_grassDepthRecopy;
static char g_grassDepthWho[256];
static bool GrassDepthWindow()
{
    return g_grassDrawnFrame == g_frame + 1 && g_grassSunFrame != g_frame + 1 && g_grassDepthOutRes && g_grassGbDsv;
}
static void GrassNoteWrite(int kind, const char* who)
{
    g_grassDepthDirty = g_frame + 1;
    ++g_grassDepthW[kind];
    if (!g_grassDepthWho[0]) { strncpy(g_grassDepthWho, who, 255); g_grassDepthWho[255] = 0; }
}
static void GrassNoteCopy(ID3D11DeviceContext* ctx, ID3D11Resource* dst, ID3D11Resource* src)
{
    if (!dst || dst != g_grassDepthOutRes || !GrassDepthWindow() || !Immediate(ctx)) return;
    ID3D11Resource* gs = 0;
    g_grassGbDsv->GetResource(&gs);
    if (gs) gs->Release();
    if (src == gs) return;   // (ours)
    char d[128] = "?", w[256];
    if (src) GrassDescribe(d, src);
    sprintf(w, "a copy from %s", d);
    GrassNoteWrite(0, w);
}
static void GrassDepthWatch(ID3D11DeviceContext* ctx)
{
    ID3D11Resource* dr = g_grassDepthOutRes;
    // a read: the blades' depth put back first
    if (g_grassDepthDirty == g_frame + 1) {
        ID3D11ShaderResourceView* v[16] = {};
        ctx->PSGetShaderResources(0, 16, v);
        bool reads = false;
        for (int k = 0; k < 16; ++k) {
            if (!v[k]) continue;
            ID3D11Resource* r = 0;
            v[k]->GetResource(&r);
            if (r == dr) reads = true;
            if (r) r->Release();
            v[k]->Release();
        }
        if (reads) {
            ID3D11Resource* gs = 0;
            g_grassGbDsv->GetResource(&gs);
            if (gs) { ctx->CopyResource(dr, gs); gs->Release(); }
            g_grassDepthDirty = 0;
            ++g_grassDepthRecopy;
        }
    }
    // a write by this draw
    ID3D11RenderTargetView* rt[8] = {};
    ID3D11DepthStencilView* ds = 0;
    ctx->OMGetRenderTargets(8, rt, &ds);
    int kind = -1;
    if (ds) {
        ID3D11Resource* r = 0;
        ds->GetResource(&r);
        if (r == dr) {
            ID3D11DepthStencilState* st = 0; UINT ref;
            ctx->OMGetDepthStencilState(&st, &ref);
            D3D11_DEPTH_STENCIL_DESC dd = {};
            if (st) { st->GetDesc(&dd); st->Release(); } else { dd.DepthEnable = TRUE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; }
            D3D11_DEPTH_STENCIL_VIEW_DESC vd;
            ds->GetDesc(&vd);
            bool ro = (vd.Flags & D3D11_DSV_READ_ONLY_DEPTH) != 0;
            if ((dd.DepthEnable && dd.DepthWriteMask && !ro) || (dd.StencilEnable && dd.StencilWriteMask)) kind = 1;
        }
        if (r) r->Release();
        ds->Release();
    }
    for (int k = 0; k < 8; ++k) {
        if (!rt[k]) continue;
        if (kind < 0) {
            ID3D11Resource* r = 0;
            rt[k]->GetResource(&r);
            if (r == dr) kind = 2;
            if (r) r->Release();
        }
        rt[k]->Release();
    }
    if (kind >= 0) {
        char w[256];
        sprintf(w, "a draw with it the %s target, ps %p %s", kind == 1 ? "depth" : "colour", g_lastPS, PsNameOf(g_lastPS));
        GrassNoteWrite(kind, w);
    }
}

// after the blades: the game's draws into the G-buffer (would draw over them), and its final draw
static bool IsFinalPS(ID3D11PixelShader* ps);
static void GrassDbgAfter(ID3D11DeviceContext* ctx)
{
    static unsigned gen; static bool gbLast;   // (2.2.0-dev.153: asked once per set of targets)
    bool gb = gbLast;
    if (gen != g_rtGen) {
        gen = g_rtGen;
        ID3D11RenderTargetView* rt[4] = {};
        ctx->OMGetRenderTargets(4, rt, 0);
        gb = false;
        for (int k = 0; k < 4; ++k) {
            for (int j = 0; j < 4; ++j) if (rt[k] && rt[k] == g_grassGb[j]) gb = true;
            if (rt[k]) rt[k]->Release();
        }
        gbLast = gb;
    }
    if (gb) { if (!g_grassDbgAfterN++) g_grassDbgFirstPs = g_lastPS; }
}

// 1.98c: the blades at the G-buffer's end, before the first of the game's draws that reads it (its depth read or a
// G-buffer target bound to its pixel shader, its target not one of the G-buffer's). At the sun draw they came after
// what the game puts in the picture before it (the sky, the baked light and the cars' reflections: lit there as what
// stood behind them; the sun's light added on top: the grass "transparent" with the copied depth too, the user)
static void GrassEarly(ID3D11DeviceContext* ctx)
{
    if (g_grassDrawnFrame == g_frame + 1 || g_grassGbFrame != g_frame + 1 || g_grassMaskFrame != g_frame + 1 || !g_air.depth) return;
    // (2.2.0-dev.153: "still the G-buffer" asked once per set of targets, not for each of its ~2000 draws)
    static unsigned stillGen; static bool still;
    if (stillGen == g_rtGen && still) return;
    stillGen = g_rtGen; still = false;
    ID3D11RenderTargetView* rt = 0;
    ctx->OMGetRenderTargets(1, &rt, 0);
    if (!rt) return;
    rt->Release();
    for (int k = 0; k < 4; ++k) if (rt == g_grassGb[k]) { still = true; return; }   // (still the G-buffer)
    ID3D11Resource* gr[5] = {};
    for (int k = 0; k < 4; ++k) if (g_grassGb[k]) g_grassGb[k]->GetResource(&gr[k]);
    g_air.depth->GetResource(&gr[4]);
    ID3D11ShaderResourceView* v[16] = {};
    ctx->PSGetShaderResources(0, 16, v);
    bool reads = false;
    for (int k = 0; k < 16; ++k) {
        if (!v[k]) continue;
        ID3D11Resource* r = 0;
        v[k]->GetResource(&r);
        for (int j = 0; j < 5; ++j) if (r && r == gr[j]) reads = true;
        if (r) r->Release();
        v[k]->Release();
    }
    for (int j = 0; j < 5; ++j) if (gr[j]) gr[j]->Release();
    if (!reads) return;
    g_grassDrawnFrame = g_frame + 1;
    ++g_grassEarlyN[0];
    GrassDraw(ctx);
}

// before the game's sun draw (the G-buffer done, its lighting not begun): view 38 paints the lawns green in the albedo
static ID3D11RenderTargetView* g_grassAlbRtv;
static ID3D11Resource* g_grassAlbRes;
// 1.98c: the game's sun draw: the depth it reads (t0) checked and the blades' depth (the G-buffer's, they wrote into
// it) put in. The picture after it (GrassDebug 11) showed the blades lit as what stood behind them: a level shadow's edge
// across them, the trees and a lamp post behind seen in their light; mode 1's magenta hid it (its additive bright).
// Counted: t0 the texture GrassDepthOut copied into or another; 15 shows the check (before this copy)
// 1.98c: the depth probe (GrassDebug 15, every 3 s): read back on the CPU, at the game's sun draw, before our copy
// there: the G-buffer's depth (the DSV), the depth the sun draw reads (t0), the mask (x share / blade, y depth) and its
// copy from before the blades. Over the blades' own pixels (the mask's depth changed by them) and the bare lawn's:
// how often each depth equals the mask's. No shader of ours in between (the check's view could itself be wrong)
static bool GrassStage(ID3D11DeviceContext* ctx, ID3D11Resource* src, ID3D11Texture2D** st, D3D11_MAPPED_SUBRESOURCE* m)
{
    D3D11_TEXTURE2D_DESC d;
    ((ID3D11Texture2D*)src)->GetDesc(&d);
    if (*st) {
        D3D11_TEXTURE2D_DESC c;
        (*st)->GetDesc(&c);
        if (c.Width != d.Width || c.Height != d.Height || c.Format != d.Format) { (*st)->Release(); *st = 0; }
    }
    if (!*st) {
        d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0; d.MipLevels = 1;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, st))) { *st = 0; Log("grass probe: no staging copy (format %d)", (int)d.Format); return false; }
    }
    ctx->CopyResource(*st, src);
    return SUCCEEDED(ctx->Map(*st, 0, D3D11_MAP_READ, 0, m));
}
static void GrassDepthProbe(ID3D11DeviceContext* ctx, ID3D11Resource* read, ID3D11Resource* dsv)
{
    static DWORD last;
    if (GetTickCount() - last < 3000) return;
    last = GetTickCount();
    static ID3D11Texture2D *sD, *sR, *sM, *sB;
    D3D11_MAPPED_SUBRESOURCE mD = {}, mR = {}, mM = {}, mB = {};
    bool ok = GrassStage(ctx, dsv, &sD, &mD);
    ok = GrassStage(ctx, read, &sR, &mR) && ok;
    ok = GrassStage(ctx, g_grassMask.t, &sM, &mM) && ok;
    ok = GrassStage(ctx, g_grassMaskB.t, &sB, &mB) && ok;
    if (ok) {
        D3D11_TEXTURE2D_DESC d;
        sD->GetDesc(&d);
        // [0] the blades' pixels, [1] the bare lawn's: n, the DSV = mask, the read = mask, the read = the DSV
        unsigned n[2][4] = {};
        int sx = -1, sy = -1;
        float smy = 0, sdv = 0, srd = 0;
        for (UINT y = 0; y < d.Height; y += 2) {
            const UINT* rd = (const UINT*)((const char*)mD.pData + y * mD.RowPitch);
            const UINT* rr = (const UINT*)((const char*)mR.pData + y * mR.RowPitch);
            const float* rm = (const float*)((const char*)mM.pData + y * mM.RowPitch);
            const float* rb = (const float*)((const char*)mB.pData + y * mB.RowPitch);
            for (UINT x = 0; x < d.Width; x += 2) {
                float mx = rm[x * 2], my = rm[x * 2 + 1], by = rb[x * 2 + 1];
                if (mx < 0.999f) continue;
                int k = my != by ? 0 : 1;
                float dv = (rd[x] & 0xFFFFFF) / 16777215.0f, rv = (rr[x] & 0xFFFFFF) / 16777215.0f;
                float tol = fabsf(my) * 2e-5f > 1e-6f ? fabsf(my) * 2e-5f : 1e-6f;
                ++n[k][0];
                if (fabsf(dv - my) <= tol) ++n[k][1];
                if (fabsf(rv - my) <= tol) ++n[k][2];
                if (fabsf(rv - dv) <= 1e-6f) ++n[k][3];
                if (k == 0 && sx < 0 && fabsf(dv - my) > tol) { sx = (int)x; sy = (int)y; smy = my; sdv = dv; srd = rv; }
            }
        }
        Log("grass probe (the sun draw, before our copy there): the blades' pixels %u: the G-buffer depth = theirs %u, the depth read = theirs %u, the read = the G-buffer depth %u; the bare lawn's %u: %u, %u, %u",
            n[0][0], n[0][1], n[0][2], n[0][3], n[1][0], n[1][1], n[1][2], n[1][3]);
        if (sx >= 0) Log("grass probe: a blade pixel %d,%d: its depth (mask) %.7f, the G-buffer's %.7f, the read %.7f", sx, sy, smy, sdv, srd);
    }
    ID3D11Texture2D* st[4] = { sD, sR, sM, sB };
    for (int k = 0; k < 4; ++k) if (st[k]) ctx->Unmap(st[k], 0);
    // the two textures' kinds, and a copy right here read back (does CopyResource into the read work at all?)
    D3D11_TEXTURE2D_DESC a, b;
    ((ID3D11Texture2D*)read)->GetDesc(&a);
    ((ID3D11Texture2D*)dsv)->GetDesc(&b);
    Log("grass probe: the read: format %d bind %x usage %d misc %x cpu %x mips %u; the G-buffer depth: format %d bind %x usage %d misc %x cpu %x mips %u",
        (int)a.Format, a.BindFlags, (int)a.Usage, a.MiscFlags, a.CPUAccessFlags, a.MipLevels, (int)b.Format, b.BindFlags, (int)b.Usage, b.MiscFlags, b.CPUAccessFlags, b.MipLevels);
    if (ok) {
        ctx->CopyResource(read, dsv);
        D3D11_MAPPED_SUBRESOURCE m1 = {}, m2 = {};
        if (GrassStage(ctx, read, &sR, &m1)) {
            bool ok2 = GrassStage(ctx, dsv, &sD, &m2);
            unsigned same = 0, all = 0;
            if (ok2) for (UINT y = 0; y < a.Height; y += 4) {
                const UINT* r1 = (const UINT*)((const char*)m1.pData + y * m1.RowPitch);
                const UINT* r2 = (const UINT*)((const char*)m2.pData + y * m2.RowPitch);
                for (UINT x = 0; x < a.Width; x += 4) { ++all; if ((r1[x] & 0xFFFFFF) == (r2[x] & 0xFFFFFF)) ++same; }
            }
            if (ok2) ctx->Unmap(sD, 0);
            ctx->Unmap(sR, 0);
            Log("grass probe: CopyResource(the read, the G-buffer depth) right here, read back: equal %u of %u pixels", same, all);
        }
    }
}

static void GrassSunDepth(ID3D11DeviceContext* ctx)
{
    if (g_grassDrawnFrame != g_frame + 1 || !g_grassGbDsv) return;
    ID3D11ShaderResourceView* v = 0;
    ctx->PSGetShaderResources(0, 1, &v);
    if (!v) return;
    ID3D11Resource *dst = 0, *src = 0;
    v->GetResource(&dst);
    v->Release();
    g_grassGbDsv->GetResource(&src);
    bool ok = false;
    if (dst && src && dst != src) {
        D3D11_RESOURCE_DIMENSION dim;
        dst->GetType(&dim);
        if (dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D) {
            D3D11_TEXTURE2D_DESC a, b;
            ((ID3D11Texture2D*)dst)->GetDesc(&a);
            ((ID3D11Texture2D*)src)->GetDesc(&b);
            ok = a.Width == b.Width && a.Height == b.Height && a.Format == b.Format && a.SampleDesc.Count == b.SampleDesc.Count &&
                 a.MipLevels == b.MipLevels && a.ArraySize == b.ArraySize;
        }
    }
    ++g_grassSunDepthN[!ok ? 2 : dst == g_grassDepthOutRes ? 0 : 1];
    if (ok) {
        if (GrassDbgMode() == 15 && GrassDbgCopy(ctx, &g_grassDbgDepth, dst)) g_grassDbgFrame = g_frame + 1;
        if (GrassDbgMode() == 15) GrassDepthProbe(ctx, dst, src);
        // (no copy here: CopyResource into it changes nothing, the probe found; GrassDepthOut's pass writes it)
    }
    if (dst) dst->Release();
    if (src) src->Release();
}

static void GrassBeforeSun(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    g_grassSunFrame = g_frame + 1;
    static unsigned diagFrame;
    static DWORD lastLog;
    if (GetTickCount() - lastLog > 20000) {
        lastLog = GetTickCount();
        Log("grass: %u terrain draws, %u with grass (since the last line), %d grass textures", g_grassTerrDraws, g_grassDraws, g_grassTexN);
        Log("puddles by texture: %u terrain draws with a listed layer, %u drawn into the mask (since the last line; %d listed, %s)", g_pudSeen, g_pudDraws, g_pudN, g_p[P_PUD_TEX].v > 0.5f ? "on" : "off");
        g_pudSeen = g_pudDraws = 0;
        Log("grass: the rain's lawns bound %u times: %u with no mask, %u with no map", g_grassSoftN[0], g_grassSoftN[1], g_grassSoftN[2]);
        g_grassTerrDraws = g_grassDraws = 0;
        g_grassSoftN[0] = g_grassSoftN[1] = g_grassSoftN[2] = 0;
        Log("grass: drawn %u times at the G-buffer's end, %u at the sun draw, of %u frames; the game's sun draws %u; its draws into the G-buffer after the blades %u (the first's ps %p %s)",
            g_grassEarlyN[0], g_grassEarlyN[1], g_frame - diagFrame, g_grassSunDraws, g_grassDbgAfterN, g_grassDbgFirstPs, g_grassDbgFirstPs ? PsNameOf((ID3D11PixelShader*)g_grassDbgFirstPs) : "");
        g_grassSunDraws = 0; g_grassDbgAfterN = 0; g_grassDbgFirstPs = 0;
        g_grassSunDepthN[0] = g_grassSunDepthN[1] = g_grassSunDepthN[2] = 0;
        Log("grass: the blades' depth copied into the depth read at their end %u times, not (it differs) %u", g_grassDepthOutN[0], g_grassDepthOutN[1]);
        g_grassDepthOutN[0] = g_grassDepthOutN[1] = 0;
        g_grassDepthWho[0] = 0;
        diagFrame = g_frame;
        g_grassEarlyN[0] = g_grassEarlyN[1] = 0;
        Log("grass: %u clumps last frame (%u tiles of %u), view %s, G-buffer %s", g_grassInst, g_grassTiles[0], g_grassTiles[1], g_grassVPFrame == g_frame + 1 ? "read" : "not read",
            g_grassGbFrame == g_frame + 1 ? "known" : "not known");
    }
    if (g_grassMaskFrame == g_frame + 1 && g_grassDrawnFrame != g_frame + 1) {   // 1.97g (1.98: the lawns' map always, the blades with "Grass")
        g_grassDrawnFrame = g_frame + 1;   // (1.98c: here only when GrassEarly found no draw reading the G-buffer)
        ++g_grassEarlyN[1];
        GrassDraw(ctx);
    }
    GrassDbgStage(ctx, 2);   // 1.98c: the debug's picture before the game's sun draw
    GrassSunDepth(ctx);      // 1.98c: the blades' depth in what it reads
    GrassSoftBind(ctx);   // 1.97k: no puddles on the lawns (t85: the sun pass, the reflections)
    if (g_viewR != 38 || g_grassMaskFrame != g_frame + 1 || !g_air.depth || !g_psGrassView || !g_grassViewBlend || !g_air.diffuse || !g_grassMask.srv) return;
    ID3D11Resource* r = 0;
    g_air.diffuse->GetResource(&r);
    if (!r) return;
    if (r != g_grassAlbRes) {
        if (g_grassAlbRtv) g_grassAlbRtv->Release();
        g_grassAlbRtv = 0; g_grassAlbRes = r;
        D3D11_SHADER_RESOURCE_VIEW_DESC sd;
        g_air.diffuse->GetDesc(&sd);
        D3D11_RENDER_TARGET_VIEW_DESC rd = {};
        rd.Format = sd.Format; rd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        if (FAILED(g_dev->CreateRenderTargetView(r, &rd, &g_grassAlbRtv))) { g_grassAlbRtv = 0; Log("grass: no target view on the albedo"); }
    }
    r->Release();
    if (!g_grassAlbRtv) return;
    ID3D11RenderTargetView* rtv[8] = {};
    ID3D11DepthStencilView* dsv = 0;
    ctx->OMGetRenderTargets(8, rtv, &dsv);
    ID3D11ShaderResourceView* saved[16] = {};
    ctx->PSGetShaderResources(0, 16, saved);
    ID3D11PixelShader* sPs = 0; ctx->PSGetShader(&sPs, 0, 0);
    ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
    ID3D11BlendState* sBl = 0; FLOAT bf[4]; UINT bm; ctx->OMGetBlendState(&sBl, bf, &bm);
    OmSet(ctx, 1, &g_grassAlbRtv, 0);
    ID3D11ShaderResourceView* vin[2] = { g_grassMask.srv, g_air.depth };
    ctx->PSSetShaderResources(0, 2, vin);
    ctx->OMSetDepthStencilState(g_grassDsOff, 0);
    ctx->OMSetBlendState(g_grassViewBlend, 0, 0xffffffff);
    oPSSetShader(ctx, g_psGrassView, 0, 0);
    Replay(ctx, d);
    ID3D11ShaderResourceView* none[2] = {};
    ctx->PSSetShaderResources(0, 2, none);
    oPSSetShader(ctx, sPs, 0, 0);
    ctx->OMSetDepthStencilState(sDs, sRef);
    ctx->OMSetBlendState(sBl, bf, bm);
    OmSet(ctx, 8, rtv, dsv);
    ctx->PSSetShaderResources(0, 16, saved);
    IUnknown* rel[] = { sPs, sDs, sBl, dsv };
    for (int k = 0; k < 4; ++k) if (rel[k]) rel[k]->Release();
    for (int k = 0; k < 8; ++k) if (rtv[k]) rtv[k]->Release();
    for (int k = 0; k < 16; ++k) if (saved[k]) saved[k]->Release();
}
