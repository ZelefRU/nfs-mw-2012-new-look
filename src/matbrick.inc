// ---------------------------------------------------------------- brick paving: parallax + close-up grain (2.2.0-dev.500)
// The game's 3-layer tiled shader (fingerprint f0aaf6ee2b3884dc: Mask (per brick: which of 3 layers), Tiling1..3
// colour + normal maps, Decal, AO, LightMap, puddle map, planar reflection, Fresnel LUT, Tonemap) draws the red brick
// strips and squares. Ours: the same inputs and outputs (rewritten from its disassembly; off = the game's, bit for bit
// in the harness) + parallax occlusion mapping by the three layers' heights weighted by the mask. The heights come from
// the layers' normal maps (matheight.inc's Frankot-Chellappa maps, height_auto\<hash>.dds, or replace\<hash>_height.dds),
// bound at t14..t16, read with the layers' own normal map samplers (s4..s6: no sampler slot of ours). The joints get a little darker sky light (AO). Close up (a texel over ~2 pixels, within 12 m) a fine
// grain below the texel (periodic value noise, 3 octaves, no texture of its own) bends the normal and the colour a little.
// No depth written (SV_Depth): our sun maps hold the flat surface (the joints would always be in shadow), early-Z kept.

static const char* kBrkSrc = R"HLSL(
cbuffer gGlobalCB : register(b0) { float4 C0[2]; };
cbuffer gMaterialCB : register(b2) { float4 M2[9]; };
cbuffer BrkCB : register(b10) { float4 PM; float4 PM2; };   // PM: depth (m), on, fade (m), steps; PM2: layer 1..3 has a height map, detail strength
Texture2D tMsk : register(t0);
Texture2D tL1 : register(t1);
Texture2D tL2 : register(t2);
Texture2D tL3 : register(t3);
Texture2D tDec : register(t4);
Texture2D tN1 : register(t5);
Texture2D tN2 : register(t6);
Texture2D tN3 : register(t7);
Texture2D tAO : register(t8);
Texture2D tLM : register(t9);
Texture2D tPud : register(t10);
Texture2D tPln : register(t11);
Texture3D tLut : register(t12);
Texture2D tTon : register(t13);
Texture2D tH1 : register(t14);
Texture2D tH2 : register(t15);
Texture2D tH3 : register(t16);
SamplerState s0 : register(s0);
SamplerState s1 : register(s1);
SamplerState s2 : register(s2);
SamplerState s3 : register(s3);
SamplerState s4 : register(s4);
SamplerState s5 : register(s5);
SamplerState s6 : register(s6);
SamplerState s7 : register(s7);
SamplerState s10 : register(s10);
SamplerState s11 : register(s11);
SamplerState s12 : register(s12);
SamplerState s13 : register(s13);
SamplerState s14 : register(s14);
SamplerState s15 : register(s15);
struct In {
    float4 pos : SV_Position;
    float4 v1 : TEXCOORD0;    // xy base uv (mask, decal), zw second uv (AO, light map)
    float4 v2 : TEXCOORD1;    // xy layer 1, zw layer 2
    float2 v3 : TEXCOORD2;    // layer 3
    float3 v4 : TEXCOORD3;    // normal
    float3 v5 : TEXCOORD4;    // vertex light
    float3 v6 : TEXCOORD5;    // bitangent
    float3 v7 : TEXCOORD6;    // tangent
    float4 v8 : TEXCOORD7;    // clip position (planar reflection)
    float3 v9 : TEXCOORD8;    // puddle uv, wetness
    float3 v10 : TEXCOORD9;   // eye - point
};
struct Out { float4 o0 : SV_Target0; float4 o1 : SV_Target1; float4 o2 : SV_Target2; float4 o3 : SV_Target3; };

// the cotangent frame: texture units per metre along u and v of one uv set
void Cot(float3 p1, float3 p2, float det, float2 dx, float2 dy, out float3 gu, out float3 gv)
{
    gu = (p2 * dx.x + p1 * dy.x) / det;
    gv = (p2 * dx.y + p1 * dy.y) / det;
}
float Hgt(Texture2D t, SamplerState s, float2 uv, float2 gx, float2 gy, bool up)
{
    float2 h = t.SampleGrad(s, uv, gx, gy).xy;
    return up ? h.x : h.y;
}
// value noise with its gradient, periodic (period p cells), for the detail
float Hash(float2 c)
{
    float3 p3 = frac(c.xyx * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}
float3 Noise(float2 q, float p)
{
    float2 c = floor(q), f = q - c;
    float2 u = f * f * (3 - 2 * f), du = 6 * f * (1 - f);
    float a = Hash(fmod(c, p)), b = Hash(fmod(c + float2(1, 0), p)), d = Hash(fmod(c + float2(0, 1), p)), e = Hash(fmod(c + float2(1, 1), p));
    float v = lerp(lerp(a, b, u.x), lerp(d, e, u.x), u.y);
    float2 g = du * float2(lerp(b - a, e - d, u.y), lerp(d - a, e - b, u.x));
    return float3(v, g);
}

Out main(In i)
{
    float4 v1 = i.v1, v2 = i.v2;
    float2 v3 = i.v3;
    float2 dAx = ddx(v1.xy), dAy = ddy(v1.xy), d1x = ddx(v2.xy), d1y = ddy(v2.xy), d2x = ddx(v2.zw), d2y = ddy(v2.zw), d3x = ddx(v3), d3y = ddy(v3);
    float2 mUv = v1.xy * M2[5].yz;
    float4 msk = tMsk.Sample(s0, mUv);
    float3 w = msk.xyz / dot(msk.xyz, 1);
    float aoK = 1, dist = length(i.v10);
    // parallax: the ray into the bricks by the layers' heights (made from their normal maps), weighted by the mask
    if (PM.y > 0.5) {
        float3 dPx = -ddx(i.v10), dPy = -ddy(i.v10);
        float3 Ng = normalize(i.v4), V = i.v10 / dist;
        float3 p2 = cross(dPy, Ng), p1 = cross(Ng, dPx);
        float det = dot(dPx, p2);
        float amp = PM.x * saturate(1.5 - dist / PM.z);
        if (abs(det) > 1e-12 && amp > 1e-5) {
            float vn = max(dot(V, Ng), 0.12);
            float3 dirW = -V / vn;
            float3 gu, gv;
            Cot(p1, p2, det, dAx, dAy, gu, gv); float2 sA = float2(dot(gu, dirW), dot(gv, dirW));
            Cot(p1, p2, det, d1x, d1y, gu, gv); float2 s1 = float2(dot(gu, dirW), dot(gv, dirW)); bool u1 = dot(i.v6, gv) > 0;
            Cot(p1, p2, det, d2x, d2y, gu, gv); float2 s2 = float2(dot(gu, dirW), dot(gv, dirW)); bool u2 = dot(i.v6, gv) > 0;
            Cot(p1, p2, det, d3x, d3y, gu, gv); float2 s3 = float2(dot(gu, dirW), dot(gv, dirW)); bool u3 = dot(i.v6, gv) > 0;
            float3 wh = w * (PM2.xyz > 0.5);         // a layer without its height map counts as the surface
            int steps = (int)lerp(PM.w, 6, vn);
            float stepD = amp / steps, d = 0, prevD = 0, prevGap = -1, hitD = 0, h = 1;
            [loop] for (int k = 0; k <= steps; ++k) {
                h = 1 - wh.x - wh.y - wh.z;
                [branch] if (wh.x > 0.01) h += wh.x * Hgt(tH1, s4, v2.xy + s1 * d, d1x, d1y, u1);
                [branch] if (wh.y > 0.01) h += wh.y * Hgt(tH2, s5, v2.zw + s2 * d, d2x, d2y, u2);
                [branch] if (wh.z > 0.01) h += wh.z * Hgt(tH3, s6, v3 + s3 * d, d3x, d3y, u3);
                float gap = (1 - h) * amp - d;
                if (gap <= 0) { hitD = k ? lerp(prevD, d, prevGap / max(prevGap - gap, 1e-6)) : 0; break; }
                prevD = d; prevGap = gap; hitD = d;
                d += stepD;
            }
            v1.xy += sA * hitD;
            v2.xy += s1 * hitD; v2.zw += s2 * hitD; v3 += s3 * hitD;
            aoK = 1 - 0.35 * saturate(hitD / amp) * saturate(amp / max(PM.x, 1e-5));   // the joints a little darker in the sky light
        }
    }
    // the game's shader (f0aaf6ee2b3884dc, rewritten from its disassembly)
    float4 n3 = tN3.SampleGrad(s6, v3, d3x, d3y);
    float4 n1 = tN1.SampleGrad(s4, v2.xy, d1x, d1y);
    float4 n2 = tN2.SampleGrad(s5, v2.zw, d2x, d2y);
    float4 nb = n3 * w.z + (n1 * w.x + n2 * w.y);
    float2 rs = M2[0].xy * w.x + w.y * M2[1].xy;
    rs = M2[2].xy * w.z + rs;
    float rN = nb.w * rs.x;
    float3 n = (nb.xyz - 0.5) * 2;
    // the detail: a fine grain below a texel when the texture is magnified (close up), with no texture of its own
    float grain = 0;
    [branch] if (PM2.w > 0) {
        float tex, th;
        tL1.GetDimensions(tex, th);
        float fp = max(length(d1x), length(d1y));
        float fade = saturate(1.5 - dist / 12) * PM2.w;
        float3 nz = 0;
        [unroll] for (int o = 0; o < 3; ++o) {
            float P = tex * (2 << o);                   // cells per uv unit: 2048, 4096, 8192
            float ow = saturate(1.2 - fp * P * 0.6) * fade;
            if (ow > 0.001) {
                float3 g = Noise(frac(v2.xy) * P, P);
                nz += float3(g.yz * (0.12 / (1 << o)), g.x - 0.5) * ow;
            }
        }
        n.xy -= nz.xy;
        grain = nz.z / 3;
        aoK *= 1 + grain * 0.15;
    }
    float g0 = 1 - rs.x * nb.w;
    float spm = rs.y - 0.02;
    float4 dec = tDec.Sample(s7, v1.xy * M2[3].xy);
    float gloss = dec.z * g0 + rN;
    float4 pd = tPud.Sample(s11, i.v9.xy);
    float wet = pd.w * i.v9.z;
    float3 f = wet * (pd.xyz - 1) + 1;
    float g2 = gloss * f.y;
    Out o;
    o.o0.w = g2;
    float3 Nm = n.x * i.v7 + (n.z * i.v4 + n.y * i.v6);
    float3 N = f.x * (normalize(Nm) - i.v4) + i.v4;
    o.o0.xyz = N * 0.5 + 0.5;
    float3 c2 = tL2.SampleGrad(s2, v2.zw, d2x, d2y).rgb * M2[7].xyz * w.y;
    float3 c1 = tL1.SampleGrad(s1, v2.xy, d1x, d1y).rgb * M2[6].xyz;
    float3 col = c1 * w.x + c2;
    float3 c3 = tL3.SampleGrad(s3, v3, d3x, d3y).rgb * M2[8].xyz;
    col = c3 * w.z + col;
    col = (dec.y * M2[4].w) * (dec.x * M2[4].xyz - col) + col;
    col *= 1 + grain * 0.12;
    float sp = f.x * spm + 0.02;
    o.o1.xyz = sqrt(f.z * col);
    float4 ao = tAO.Sample(s10, v1.zw);
    o.o1.w = ao.y * aoK;
    o.o2 = float4(sp.xxx, 1);
    float ndv = dot(N, normalize(i.v10));
    float4 lut = tLut.Sample(s14, float3(ndv, g2, sp) * 0.9375 + 0.03125);
    float kk = ((1 - sp) * lut.y + sp) * lut.x * i.v9.z * pd.w;
    float3 lm = tLM.Sample(s13, v1.zw).rgb * M2[5].x;
    float3 lit = col * lm + col * i.v5;
    float2 ruv = N.xz * C0[1].y + i.v8.xy / i.v8.w;
    float3 refl = tPln.SampleLevel(s12, ruv * 0.5 + 0.5, g2 * C0[1].z).rgb;
    float3 r = refl * kk + lit;
    float e = tTon.Sample(s15, float2(0.5, 0.5)).w * C0[0].x;
    o.o3 = float4(sqrt(r * e), 0);
    return o;
}
)HLSL";

static const unsigned long long kBrkPsHash = 0xf0aaf6ee2b3884dcull;
static const int P_BRK_CM = 727, P_BRK_DETAIL = 728;
static ID3D11PixelShader* volatile g_brkPs;      // the game's
static void* g_brkCode;
static SIZE_T g_brkSize;
static ID3D11PixelShader* g_brkPom;               // ours
static ID3D11Buffer* g_brkCb;
static float g_brkCbData[8];
static int g_brkState;                            // 0 not tried, 1 ready, 2 failed
static bool g_brkBound;                           // ours bound on the immediate context
static unsigned g_brkDraws;

static void BrkNotePs(const void* code, SIZE_T size, ID3D11PixelShader* ps)
{
    if (CodeHash(code, size) != kBrkPsHash) return;
    g_brkPs = ps;
    free(g_brkCode);
    g_brkCode = malloc(size);
    if (g_brkCode) { memcpy(g_brkCode, code, size); g_brkSize = size; }
    Log("parallax: the brick paving shader found (%p)", ps);
}

static bool BrkEnsure()
{
    if (g_brkState) return g_brkState == 1;
    g_brkState = 2;
    if (!g_compile || !g_reflect || !g_brkCode) return false;
    ID3DBlob *code = 0, *err = 0;
    if (FAILED(g_compile(kBrkSrc, strlen(kBrkSrc), "brickpom", 0, 0, "main", "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
        Log("parallax (bricks): compile failed: %s", err ? (const char*)err->GetBufferPointer() : "?");
        if (err) err->Release();
        return false;
    }
    bool same = false;
    ID3D11ShaderReflection *ro = 0, *rg = 0;
    if (SUCCEEDED(g_reflect(code->GetBufferPointer(), code->GetBufferSize(), __uuidof(ID3D11ShaderReflection), (void**)&ro)) &&
        SUCCEEDED(g_reflect(g_brkCode, g_brkSize, __uuidof(ID3D11ShaderReflection), (void**)&rg))) {
        D3D11_SHADER_DESC a, b;
        ro->GetDesc(&a); rg->GetDesc(&b);
        same = a.InputParameters == b.InputParameters && a.OutputParameters == b.OutputParameters;
        for (UINT k = 0; k < b.InputParameters && same; ++k) {
            D3D11_SIGNATURE_PARAMETER_DESC p, q;
            ro->GetInputParameterDesc(k, &p); rg->GetInputParameterDesc(k, &q);
            same = p.Register == q.Register && p.Mask == q.Mask && p.SemanticIndex == q.SemanticIndex && !_stricmp(p.SemanticName, q.SemanticName);
            if (!same) Log("parallax (bricks): input %u differs: ours %s%u r%u m%x, the game's %s%u r%u m%x", k, p.SemanticName, p.SemanticIndex,
                           p.Register, p.Mask, q.SemanticName, q.SemanticIndex, q.Register, q.Mask);
        }
    }
    if (ro) ro->Release();
    if (rg) rg->Release();
    if (same) g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_brkPom);
    code->Release();
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 32; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    NlBuf(__FILE__, __LINE__, &bd, 0, &g_brkCb);
    char p[MAX_PATH];
    sprintf(p, "%s\\height_auto", g_txDir);
    CreateDirectoryA(p, 0);
    if (!g_brkPom || !g_brkCb) { Log("parallax (bricks): not used (signature %s)", same ? "same" : "differs"); return false; }
    Log("parallax: our brick paving shader ready");
    g_brkState = 1;
    return true;
}

// at PSSetShader: the game's brick shader -> ours (its constants and height maps bound before each draw)
static ID3D11PixelShader* BrkSubstitute(ID3D11DeviceContext* ctx, ID3D11PixelShader* ps)
{
    if (Immediate(ctx)) g_brkBound = false;
    if (!ps || ps != g_brkPs || !g_enabled || g_p[P_POM].v < 0.5f || (g_p[P_BRK_CM].v <= 0 && g_p[P_BRK_DETAIL].v <= 0) || !Immediate(ctx) || !BrkEnsure()) return ps;
    g_brkBound = true;
    return g_brkPom;
}

// a normal map's height map: ready, or asked for (one read at a time, matheight.inc's worker)
static ID3D11ShaderResourceView* BrkHeightOf(ID3D11ShaderResourceView* nv)
{
    if (!nv) return 0;
    ID3D11ShaderResourceView* hv = 0;
    ID3D11Resource* r = 0;
    nv->GetResource(&r);
    TxInfo* e = 0;
    if (r && g_txLockInit && TxIsTex2D(r)) { EnterCriticalSection(&g_txLock); e = TxFind((ID3D11Texture2D*)r, false); LeaveCriticalSection(&g_txLock); }
    if (e && e->hash) {
        HgtEntry* h = HgtFind(e->hash, true);
        if (h && h->state == 2) hv = h->srv;
        else if (h && h->state == 0) {
            char p[MAX_PATH];
            sprintf(p, "%s\\replace\\%016llx_height.dds", g_txDir, e->hash);
            ID3D11ShaderResourceView* v = HgtLoadFile(p);
            if (!v) { sprintf(p, "%s\\height_auto\\%016llx.dds", g_txDir, e->hash); v = HgtLoadFile(p); }
            if (v) { h->srv = v; h->state = 2; hv = v; InterlockedIncrement(&g_hgtLoaded); }
            else if (!g_jobTex) { h->state = 1; g_jobTex = (ID3D11Texture2D*)r; g_jobTex->AddRef(); g_jobHash = e->hash; }
        }
    }
    if (r) r->Release();
    return hv;
}

static void BrkBeforeDraw(ID3D11DeviceContext* ctx)
{
    if (!g_brkBound) return;
    ID3D11ShaderResourceView* nv[3] = {};
    ctx->PSGetShaderResources(5, 3, nv);
    ID3D11ShaderResourceView* hv[3];
    for (int k = 0; k < 3; ++k) { hv[k] = BrkHeightOf(nv[k]); if (nv[k]) nv[k]->Release(); }
    float depth = g_p[P_BRK_CM].v * 0.01f;
    bool any = depth > 0 && (hv[0] || hv[1] || hv[2]);
    float c[8] = { depth, any ? 1.0f : 0.0f, g_p[P_POM + 2].v, 16, hv[0] ? 1.0f : 0.0f, hv[1] ? 1.0f : 0.0f, hv[2] ? 1.0f : 0.0f, g_p[P_BRK_DETAIL].v };
    if (memcmp(c, g_brkCbData, 32)) { memcpy(g_brkCbData, c, 32); ctx->UpdateSubresource(g_brkCb, 0, 0, c, 0, 0); }
    ctx->PSSetShaderResources(14, 3, hv);
    ctx->PSSetConstantBuffers(10, 1, &g_brkCb);
    ++g_brkDraws;
}
