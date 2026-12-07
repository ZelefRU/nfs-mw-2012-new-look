// ---- 1.94: the game's own reflections under our sky. Its materials (76 PSs of SHADERS1: windows (LitWindowColour),
// walls, decals, glass) bake a cube map's reflection into the G-buffer's 4th target (and the forward glass into the
// frame), tinted by gGlobalCB's SkyReflectionAverageColour (x the cube's a) and SkyReflectionAverageLight (x its rgb):
// the game's time of day, no weather: a storm over windows reflecting a sunset. For their draws the buffer is swapped
// for a copy with both turned to our sky's colour (the sky probe's mean, read back a few frames late, never waiting)
// at their own brightness, darker under a thick deck. Found by reflection at creation (both in one buffer).
struct SrSh { void* sh; short slot, offC, offL, offLm[4], texLm, offGli; };
// 2.2.0-dev.26: offGli = gGlobalCB's DynamicLighting_GlobalLightMapIntensities (float4, 153 PSs of SHADERS1 read it:
// the lightmaps' channel intensities of the frame, found offline in the shaders' RDEF): x BakedLamps; its values logged   // (dev.25: texLm the lamp lightmap texture's slot, -1 none)   // (-1: not in it; 2.2.0-dev.24: offLm the baked lamps' channels)
// 2.2.0-dev.24: the game's baked street lamps: its materials' LightmappedLights{Red,Green,Blue,Alpha}ChannelColour
// colour the channels of a lamp lightmap; at their draws x BakedLamps (444) in the same swapped copy (0: only ours)
static const char* const kLmVar[4] = { "LightmappedLightsRedChannelColour", "LightmappedLightsGreenChannelColour",
                                       "LightmappedLightsBlueChannelColour", "LightmappedLightsAlphaChannelColour" };
static float g_lmK = 1;
static unsigned g_lmVer = 1, g_lmDraws;
static volatile LONG g_lmN, g_lmSplit;
// 2.2.0-dev.25: the channels' colours alone changed nothing seen (dev.24: 17612 draws swapped, the light stayed): the
// lamp lightmap texture (a resource named LightmapLights*) bound black instead while BakedLamps < 0.5; the shaders'
// texture names with "ightmap" logged once each (what else bakes light)
static float g_gliMin[4] = { 1e9f, 1e9f, 1e9f, 1e9f }, g_gliMax[4] = { -1e9f, -1e9f, -1e9f, -1e9f };
static volatile LONG g_gliN;
static ID3D11ShaderResourceView* g_lmBlack;
static unsigned g_lmGroundDraws;   // (2.2.0-dev.58)
static ID3D11ShaderResourceView* g_lmSavedSrv;
static int g_lmSavedSlot = -1;
static int LmTexSlot(ID3D11ShaderReflection* r)
{
    D3D11_SHADER_DESC sd;
    r->GetDesc(&sd);
    int slot = -1;
    for (UINT i = 0; i < sd.BoundResources; ++i) {
        D3D11_SHADER_INPUT_BIND_DESC b;
        if (FAILED(r->GetResourceBindingDesc(i, &b)) || b.Type != D3D_SIT_TEXTURE || !b.Name) continue;
        if (strstr(b.Name, "ightmap") || strstr(b.Name, "ightMap")) {
            static char seen[2048];
            if (!strstr(seen, b.Name) && strlen(seen) + strlen(b.Name) + 2 < sizeof(seen)) { strcat(seen, b.Name); strcat(seen, ";"); Log("baked lamps: a shader texture '%s' (t%u)", b.Name, b.BindPoint); }
            if (strstr(b.Name, "LightmapLights") && slot < 0) slot = (int)b.BindPoint;
        }
    }
    return slot;
}
// 1.98m: the game's forward glass (the cars' windows: KeyLightColour + cubeReflectionSampler): its sun glint under our
// clouds as the deferred sun's: KeyLightColour x our clouds' transmittance at the camera x the deck's (it glinted in a storm)
struct KlSh { void* sh; short slot, off; bool sun, bd; };   // (bd: 1.98c the far backdrop: see KlNote)   // (sun: 1.98o: the game's deferred sun, in its reflections' views only)
static KlSh g_kl[128];
static void* g_bdPS[4];   // 1.98c: the far backdrop's PSs (drawn with ours: water.inc)
static volatile LONG g_bdN;
static volatile LONG g_klN;
// 1.98n: and their cube map (the cars' paint and glass, cubeReflectionSampler): the game's own, a clear day's sky and
// sun in it whatever the weather; while our sky is on, our sky probe instead (a static cube only: not the game's views)
struct CrSh { void* sh; short slot; };
static CrSh g_cr[128];
static volatile LONG g_crN;
// 1.98t: the game's fog (GradientTextureA + LayerFogCoeffs / ScattCoeffs: its distance and height fog, coloured by the
// time of day's gradient: a sunset's pink whatever the weather): under a thick deck of ours a copy of that gradient
// instead, grey at its mean's brightness, dimmer in rain (read back a few frames late, never waiting)
struct GfSh { void* sh; short slot; };
static GfSh g_gf[64];
static volatile LONG g_gfN;
static void KlNote(ID3D11ShaderReflection* r, void* sh)
{
    D3D11_SHADER_INPUT_BIND_DESC bind;
    D3D11_SHADER_DESC sd;
    r->GetDesc(&sd);
    // 1.98c: the far backdrop (the mountains: diffuse x (KeyLightColour + its ambient) + a cube's reflection, the fog's
    // gradient; no shadow map): the game's full sun and its time of day's fog whatever our sky (lit and hazy in a storm,
    // the user): its sun as the glass's, its fog as the others'
    bool back = false;
    {
        D3D11_SHADER_INPUT_BIND_DESC a, b, c;
        back = SUCCEEDED(r->GetResourceBindingDescByName("GradientTextureA", &a)) && a.Dimension == D3D_SRV_DIMENSION_TEXTURE1D
          && SUCCEEDED(r->GetResourceBindingDescByName("ReflectionTextureSampler", &b)) && b.Type == D3D_SIT_TEXTURE && b.Dimension == D3D_SRV_DIMENSION_TEXTURECUBE
          && FAILED(r->GetResourceBindingDescByName("shadowMap0", &c)) && FAILED(r->GetResourceBindingDescByName("deferred_normalBufferSampler", &c));
        bool corona = false, kl = false;
        for (UINT q = 0; q < sd.ConstantBuffers && back; ++q) {
            ID3D11ShaderReflectionConstantBuffer* cb = r->GetConstantBufferByIndex(q);
            D3D11_SHADER_VARIABLE_DESC vd;
            ID3D11ShaderReflectionVariable* v1 = cb ? cb->GetVariableByName("SunCoronaDirection") : 0;
            ID3D11ShaderReflectionVariable* v2 = cb ? cb->GetVariableByName("KeyLightColour") : 0;
            if (v1 && SUCCEEDED(v1->GetDesc(&vd))) corona = true;
            if (v2 && SUCCEEDED(v2->GetDesc(&vd))) kl = true;
        }
        back = back && corona && kl;
        if (back) {
            Log("game's far backdrop shader %p: its sun and fog as our sky's", sh);
            LONG k = InterlockedIncrement(&g_bdN) - 1;
            if (k < 4) g_bdPS[k] = sh; else g_bdN = 4;
        }
    }
    if (SUCCEEDED(r->GetResourceBindingDescByName("GradientTextureA", &bind)) && bind.Type == D3D_SIT_TEXTURE && bind.Dimension == D3D_SRV_DIMENSION_TEXTURE1D) {
        bool fog = back;
        for (UINT c = 0; c < sd.ConstantBuffers && !fog; ++c) {
            ID3D11ShaderReflectionConstantBuffer* cb = r->GetConstantBufferByIndex(c);
            D3D11_SHADER_VARIABLE_DESC vd;
            ID3D11ShaderReflectionVariable* a = cb ? cb->GetVariableByName("LayerFogCoeffs") : 0;
            ID3D11ShaderReflectionVariable* b = cb ? cb->GetVariableByName("ScattCoeffs") : 0;
            fog = (a && SUCCEEDED(a->GetDesc(&vd))) || (b && SUCCEEDED(b->GetDesc(&vd)));
        }
        LONG k = fog ? InterlockedIncrement(&g_gfN) - 1 : -1;
        if (k >= 64) g_gfN = 64;
        else if (k >= 0) {
            g_gf[k].slot = (short)bind.BindPoint;
            MemoryBarrier();
            g_gf[k].sh = sh;
        }
    }
    bool cube = false;
    for (UINT i = 0; i < sd.BoundResources && !cube; ++i)
        if (SUCCEEDED(r->GetResourceBindingDesc(i, &bind)) && bind.Type == D3D_SIT_TEXTURE && bind.Dimension == D3D_SRV_DIMENSION_TEXTURECUBE
            && bind.Name && !strcmp(bind.Name, "cubeReflectionSampler")) {
            cube = true;
            LONG k = InterlockedIncrement(&g_crN) - 1;
            if (k >= 128) { g_crN = 128; break; }
            g_cr[k].slot = (short)bind.BindPoint;
            MemoryBarrier();
            g_cr[k].sh = sh;
        }
    // 1.98o: and the game's deferred sun (G-buffer normals + cubeIrradianceSampler): the cars' cube map is the game's
    // own 512^2 view around the car, its city lit by that sun at full strength whatever the weather (ours lights the
    // main view only)
    D3D11_SHADER_INPUT_BIND_DESC b2;
    bool sun = SUCCEEDED(r->GetResourceBindingDescByName("deferred_normalBufferSampler", &b2)) && SUCCEEDED(r->GetResourceBindingDescByName("cubeIrradianceSampler", &b2));
    if (!cube && !sun && !back) return;
    for (UINT c = 0; c < sd.ConstantBuffers; ++c) {
        ID3D11ShaderReflectionConstantBuffer* cb = r->GetConstantBufferByIndex(c);
        D3D11_SHADER_BUFFER_DESC bd;
        D3D11_SHADER_VARIABLE_DESC vd;
        if (!cb || FAILED(cb->GetDesc(&bd))) continue;
        ID3D11ShaderReflectionVariable* v = cb->GetVariableByName("KeyLightColour");
        if (!v || FAILED(v->GetDesc(&vd)) || FAILED(r->GetResourceBindingDescByName(bd.Name, &bind))) continue;
        LONG k = InterlockedIncrement(&g_klN) - 1;
        if (k >= 128) { g_klN = 128; break; }
        g_kl[k].slot = (short)bind.BindPoint; g_kl[k].off = (short)vd.StartOffset; g_kl[k].sun = !cube && !back; g_kl[k].bd = back;
        MemoryBarrier();
        g_kl[k].sh = sh;
        break;
    }
}
static void PaintNote(ID3D11ShaderReflection* r, void* sh);   // water.inc
static SrSh g_sr[512];   // (dev.26: 512, the lightmaps' ones too)
static volatile LONG g_srN;
static void AiNote(ID3D11ShaderReflection* r, void* sh);
static volatile LONG g_vgN;   // (2.2.0-dev.39: VgBefore, below)
static unsigned g_vgDraws, g_aiKeyed, g_aiObj, g_aiCand, g_vgMiss[6];   // (2.2.0-dev.28: below)
static volatile LONG g_aiN;
static unsigned g_aiDraws;
static void SkyReflNote(const void* code, SIZE_T size, void* sh)
{
    if (!g_reflect || !code) return;
    ID3D11ShaderReflection* r = 0;
    if (FAILED(g_reflect(code, size, __uuidof(ID3D11ShaderReflection), (void**)&r)) || !r) return;
    D3D11_SHADER_DESC sd;
    r->GetDesc(&sd);
    for (UINT c = 0; c < sd.ConstantBuffers; ++c) {
        ID3D11ShaderReflectionConstantBuffer* cb = r->GetConstantBufferByIndex(c);
        D3D11_SHADER_BUFFER_DESC bd;
        if (!cb || FAILED(cb->GetDesc(&bd))) continue;
        D3D11_SHADER_VARIABLE_DESC vc, vl;
        ID3D11ShaderReflectionVariable* a = cb->GetVariableByName("SkyReflectionAverageColour");
        ID3D11ShaderReflectionVariable* b = cb->GetVariableByName("SkyReflectionAverageLight");
        bool sky = a && b && SUCCEEDED(a->GetDesc(&vc)) && SUCCEEDED(b->GetDesc(&vl));
        short lm[4] = { -1, -1, -1, -1 };
        bool anyLm = false;
        for (int j = 0; j < 4; ++j) {
            ID3D11ShaderReflectionVariable* v = cb->GetVariableByName(kLmVar[j]);
            D3D11_SHADER_VARIABLE_DESC vd;
            if (v && SUCCEEDED(v->GetDesc(&vd)) && vd.Size >= 12) { lm[j] = (short)vd.StartOffset; anyLm = true; }
        }
        short gli = -1;
        {
            ID3D11ShaderReflectionVariable* v = cb->GetVariableByName("DynamicLighting_GlobalLightMapIntensities");
            D3D11_SHADER_VARIABLE_DESC vd;
            if (v && SUCCEEDED(v->GetDesc(&vd)) && vd.Size >= 16) gli = (short)vd.StartOffset;
        }
        if (gli >= 0) anyLm = true;
        if (!sky && !anyLm) continue;
        D3D11_SHADER_INPUT_BIND_DESC bind;
        if (FAILED(r->GetResourceBindingDescByName(bd.Name, &bind))) continue;
        LONG k = InterlockedIncrement(&g_srN) - 1;
        if (k >= 512) { g_srN = 512; break; }
        g_sr[k].slot = (short)bind.BindPoint; g_sr[k].offC = sky ? (short)vc.StartOffset : -1; g_sr[k].offL = sky ? (short)vl.StartOffset : -1;
        g_sr[k].texLm = anyLm ? (short)LmTexSlot(r) : (short)-1;
        for (int j = 0; j < 4; ++j) g_sr[k].offLm[j] = lm[j];
        g_sr[k].offGli = gli;
        if (gli >= 0) InterlockedIncrement(&g_gliN);
        if (anyLm) InterlockedIncrement(&g_lmN);
        MemoryBarrier();
        g_sr[k].sh = sh;
        for (UINT c2 = c + 1; c2 < sd.ConstantBuffers && !anyLm; ++c2) {   // (the lamps' colours in another buffer: counted, not done)
            ID3D11ShaderReflectionConstantBuffer* cb2 = r->GetConstantBufferByIndex(c2);
            ID3D11ShaderReflectionVariable* v = cb2 ? cb2->GetVariableByName(kLmVar[0]) : 0;
            D3D11_SHADER_VARIABLE_DESC vd;
            if (v && SUCCEEDED(v->GetDesc(&vd))) InterlockedIncrement(&g_lmSplit);
        }
        break;
    }
    KlNote(r, sh);
    AiNote(r, sh);   // 2.2.0-dev.28
    PaintNote(r, sh);   // 1.98c: the cars' paint (water.inc)
    r->Release();
}

static float g_srCol[3] = { 1, 1, 1 };   // our sky's colour (luminance 1)
static float g_srK = 1, g_srW;           // its brightness against the game's; how much (0: the game's)
static bool g_srColKnown, g_srOn;
static unsigned g_srVer = 1, g_srFrame, g_srDraws;
static ID3D11Texture2D* g_srStage[2];
static unsigned g_srStageFrame[2];
static int g_srStageNext;
struct SrCache { ID3D11Buffer* src; ID3D11Buffer* ours; UINT size, alloc, hash, ver; };
static SrCache g_srCache[64];
static ID3D11Buffer* g_srSaved;
static int g_srSlot = -1;

// once a frame: the probe's mean read back, the values to put in
static void SkyReflFrame(ID3D11DeviceContext* ctx)
{
    g_srFrame = g_frame + 1;
    bool skyOn = g_enabled && g_p[P_SKY].v >= 0.5f;
    float want = skyOn && g_sunActive ? g_p[239].v * (1 - g_sunG) : 0.0f;
    g_srW += (want - g_srW) * 0.05f;
    bool changed = false;
    if (g_probeTex && g_probeFrame) {
        D3D11_TEXTURE2D_DESC pd;
        g_probeTex->GetDesc(&pd);
        for (int k = 0; k < 2; ++k) {
            if (!g_srStageFrame[k] || g_frame + 1 - g_srStageFrame[k] < 3 || !g_srStage[k]) continue;
            D3D11_MAPPED_SUBRESOURCE m;
            float sum[3] = {}, up = 0;
            int got = 0;
            for (int f = 0; f < 6; ++f) {
                if (ctx->Map(g_srStage[k], f, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) != S_OK) break;
                const unsigned short* h = (const unsigned short*)m.pData;
                float fv[3];
                for (int j = 0; j < 3; ++j) { float v = HalfToFloat(h[j]); fv[j] = v == v && v > 0 ? v : 0; sum[j] += fv[j]; }
                if (f != 3) up += 0.2126f * fv[0] + 0.7152f * fv[1] + 0.0722f * fv[2];   // (2.2.0-dev.108: but the lower face)
                ctx->Unmap(g_srStage[k], f);
                ++got;
            }
            if (got < 6) continue;
            g_srStageFrame[k] = 0;
            {   // 2.2.0-dev.108 (ReflSkyLift): the probe's own brightness (as drawn over the gain it had), the gain to the seen sky
                g_probeRawL = up / 5 / (g_probeGain > 0.01f ? g_probeGain : 1.0f);
                float lift = g_p[486].v < 0 ? 0.0f : g_p[486].v > 1 ? 1.0f : g_p[486].v;
                float want = g_seenSkyL > 1e-5f && g_probeRawL > 1e-5f ? g_seenSkyL / g_probeRawL : 1.0f;
                want = want < 1 ? 1.0f : want > 4 ? 4.0f : want;
                want = 1 + (want - 1) * lift;
                g_probeGain += (want - g_probeGain) * 0.3f;
            }
            float L = sum[0] * 0.2126f + sum[1] * 0.7152f + sum[2] * 0.0722f;
            if (L > 1e-5f) {
                for (int j = 0; j < 3; ++j) {
                    float c = sum[j] / L;
                    c = c > 3 ? 3 : c;
                    g_srCol[j] = g_srColKnown ? g_srCol[j] + (c - g_srCol[j]) * 0.3f : c;
                }
                g_srColKnown = true;
                changed = true;
            }
        }
        int k = g_srStageNext;
        if ((g_frame % 15) == 0 && !g_srStageFrame[k]) {
            if (!g_srStage[k]) {
                D3D11_TEXTURE2D_DESC td = {};
                td.Width = td.Height = 1; td.MipLevels = 1; td.ArraySize = 6; td.Format = pd.Format; td.SampleDesc.Count = 1;
                td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                if (FAILED(NlTex2D(__FILE__, __LINE__, &td, 0, &g_srStage[k]))) g_srStage[k] = 0;
            }
            if (g_srStage[k] && pd.MipLevels > 1 && pd.Format == DXGI_FORMAT_R16G16B16A16_FLOAT) {
                UINT last = pd.MipLevels - 1;
                D3D11_BOX b = { 0, 0, 0, 1, 1, 1 };
                for (UINT f = 0; f < 6; ++f) ctx->CopySubresourceRegion(g_srStage[k], f, 0, 0, 0, g_probeTex, D3D11CalcSubresource(last, f, pd.MipLevels), &b);
                g_srStageFrame[k] = g_frame + 1;
                g_srStageNext = k ^ 1;
            }
        }
    }
    // a thick deck: darker than the game's clear sky (as the sky's CloudDeck, from overcast on)
    float cover = skyOn ? g_p[P_SKY + 2].v : 0.0f, oc = (cover - 0.4f) / 0.55f;
    oc = (oc < 0 ? 0 : oc > 1 ? 1 : oc) * (0.6f + 0.4f * g_p[P_SKY + 11].v);
    float k = 1 - (1 - (g_p[484].v < 0.2f ? 0.2f : g_p[484].v > 1 ? 1.0f : g_p[484].v)) * oc;   // (2.2.0-dev.106: GameReflDeck, was 1 - 0.55 oc)
    if (fabsf(k - g_srK) > 0.002f) { g_srK = k; changed = true; }
    static float wDone;
    if (fabsf(g_srW - wDone) > 0.005f) { wDone = g_srW; changed = true; }
    if (changed) ++g_srVer;
    g_srOn = g_srColKnown && g_srW > 0.01f && (int)(g_p[260].v + 0.5f) != 4;   // (1.96n: SkyTest 4)
    if (g_frame % 900 == 0)
        Log("game's reflections (skyrefl.inc): %ld shaders, %u draws tinted (last 900 frames); our sky %.2f %.2f %.2f x %.2f, by %.2f; "
            "baked lamps: %ld shaders (%ld with them in another buffer: not done), %u draws x %.2f; GlobalLightMapIntensities in %ld: "
            "min %.3f %.3f %.3f %.3f max %.3f %.3f %.3f %.3f",
            (long)g_srN, g_srDraws, g_srCol[0], g_srCol[1], g_srCol[2], g_srK, g_srW, (long)g_lmN, (long)g_lmSplit, g_lmDraws, g_lmK, (long)g_gliN,
            g_gliMin[0], g_gliMin[1], g_gliMin[2], g_gliMin[3], g_gliMax[0], g_gliMax[1], g_gliMax[2], g_gliMax[3]), g_srDraws = 0, g_lmDraws = 0;
    if (g_frame % 900 == 0) Log("road's baked light: draws with no copy (so as the game has it) %u: not known yet %u, table full %u, being written %u, not copied %u, not filled %u; buffers %d, read back %u",
                                g_vgMiss[0] + g_vgMiss[1] + g_vgMiss[2] + g_vgMiss[3] + g_vgMiss[4] + g_vgMiss[5], g_vgMiss[1], g_vgMiss[2], g_vgMiss[3], g_vgMiss[4], g_vgMiss[5], CbsCount(), g_cbsRbDone),
                                memset(g_vgMiss, 0, sizeof(g_vgMiss));   // 2.2.0-dev.53
    if (g_frame % 900 == 0) Log("lamp light maps: black on the ground at %u draws (BakedLampMaps %.0f)", g_lmGroundDraws, g_p[460].v), g_lmGroundDraws = 0;   // 2.2.0-dev.58
    if (g_frame % 900 == 0) Log("baked light: AdditiveIntensities in %ld shaders, %u draws x %.2f; the game's lamps skipped %u (its lamp shaders %ld), halos/beams skipped %u; reflections black %u; road VSs %ld, %u draws; draws keyed %u, with an object's own factor %u, of them baked-light shaders %u", (long)g_aiN, g_aiDraws, g_p[444].v, g_glSkipped, (long)g_gameLampN, g_haloSkipped, g_aiPrDraws, (long)g_vgN, g_vgDraws, g_aiKeyed, g_aiObj, g_aiCand), g_aiDraws = 0, g_glSkipped = 0, g_haloSkipped = 0, g_aiPrDraws = 0, g_vgDraws = 0, g_aiKeyed = 0, g_aiObj = 0, g_aiCand = 0;
    if (g_frame % 900 == 0) for (int j = 0; j < 4; ++j) { g_gliMin[j] = 1e9f; g_gliMax[j] = -1e9f; }
}
static float g_klK = 1;
static unsigned g_klVer = 1;
static void KlScale(float* kl)   // (KlBefore's: the sun's part x g_klK, the rest the deck's grey light at 0.3 of its brightness)
{
    float L = 0.2126f * kl[0] + 0.7152f * kl[1] + 0.0722f * kl[2];
    const float grey[3] = { 0.95f, 0.99f, 1.04f };
    for (int j = 0; j < 3; ++j) kl[j] = kl[j] * g_klK + (1 - g_klK) * L * 0.3f * grey[j];
}
static void SrTint(float* v)
{
    float L = v[0] * 0.2126f + v[1] * 0.7152f + v[2] * 0.0722f;
    for (int j = 0; j < 3; ++j) v[j] += (L * g_srCol[j] * g_srK - v[j]) * g_srW;
}
// 2.2.0-dev.58: the lamp lightmap texture (LightmapLights*) bound black at a draw (put back in SkyReflAfter)
static void LmBlackBind(ID3D11DeviceContext* ctx, int slot)
{
    if (!g_lmBlack) {
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = td.Height = 1; td.MipLevels = td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        UINT zero = 0;
        D3D11_SUBRESOURCE_DATA sdat = { &zero, 4, 4 };
        ID3D11Texture2D* t = 0;
        if (SUCCEEDED(NlTex2D(__FILE__, __LINE__, &td, &sdat, &t)) && t) { g_dev->CreateShaderResourceView(t, 0, &g_lmBlack); t->Release(); }
    }
    if (!g_lmBlack || g_lmSavedSlot >= 0) return;
    ctx->PSGetShaderResources(slot, 1, &g_lmSavedSrv);
    ctx->PSSetShaderResources(slot, 1, &g_lmBlack);
    g_lmSavedSlot = slot;
}
static bool LmGroundDraw(ID3D11DeviceContext* ctx, void* ps);   // (below: a road VS, or a PS with lightMapIntensity)
static void SkyReflBefore(ID3D11DeviceContext* ctx)
{
    if ((int)(g_p[270].v + 0.5f) == 3) return;   // (1.98c: CarTest)
    if (g_srFrame != g_frame + 1) SkyReflFrame(ctx);
    {   // (2.2.0-dev.24: the baked lamps' factor)
        float k = g_p[444].v < 0 ? 0.0f : g_p[444].v > 1 ? 1.0f : g_p[444].v;
        static int maskDone = -1;
        int mask = (int)(g_p[445].v + 0.5f);
        if (k != g_lmK || mask != maskDone) { g_lmK = k; maskDone = mask; ++g_lmVer; }
    }
    bool lmOn = g_enabled && g_lmK < 0.999f && g_lmN > 0;   // (dev.37: Y off: the game as it is)
    int lmMode = 1;   // (2.2.0-dev.70: BakedLampMaps hidden: as the game; was g_enabled ? 460 : 1)   // (2.2.0-dev.58: BakedLampMaps)
    if (!g_srOn && !lmOn && lmMode == 1) return;
    void* ps = g_lastPS;
    LONG n = g_srN;
    static void* lastPs;   // (1.96: the last shader's entry kept: its draws come in runs)
    static LONG lastN = -1, lastI = -1;
    if (ps != lastPs || n != lastN) {
        lastPs = ps; lastN = n; lastI = -1;
        for (LONG i = 0; i < n && i < 512; ++i) if (g_sr[i].sh == ps) { lastI = i; break; }
    }
    if (lastI < 0) return;
    const SrSh* p = &g_sr[lastI];
    bool tint = g_srOn && p->offC >= 0;
    bool lm = lmOn && (p->offLm[0] >= 0 || p->offLm[1] >= 0 || p->offLm[2] >= 0 || p->offLm[3] >= 0 || p->offGli >= 0);
    if (p->offGli >= 0) {   // (its values seen: logged)
        ID3D11Buffer* gb = 0;
        ctx->PSGetConstantBuffers(p->slot, 1, &gb);
        if (gb) {
            const unsigned char* gd = 0; UINT gs = 0, gh = 0;
            if (WeCbNow(gb, &gd, &gs, &gh) == 1 && (UINT)p->offGli + 16 <= gs) {
                const float* v = (const float*)(gd + p->offGli);
                for (int j = 0; j < 4; ++j) { if (v[j] < g_gliMin[j]) g_gliMin[j] = v[j]; if (v[j] > g_gliMax[j]) g_gliMax[j] = v[j]; }
            }
            gb->Release();
        }
    }
    // 2.2.0-dev.58: the lamp lightmap black: BakedLamps < 0.5 (as before), BakedLampMaps 0, or 2 on the ground only
    // (BakedLamps < 0.5 also dimmed the whole world's lightmaps; the pools on the ground flashed in near the camera at 1)
    if (p->texLm >= 0) {
        bool ground = lmMode == 2 && LmGroundDraw(ctx, ps);
        if ((lm && g_lmK < 0.5f) || lmMode == 0 || ground) { LmBlackBind(ctx, p->texLm); if (ground) ++g_lmGroundDraws; }
    }
    if (!tint && !lm) return;
    // 1.98c: the far backdrop's sun is in this buffer too (KlBefore skips a slot swapped here): scaled here
    static void* klPs;
    static int klOff = -1;
    if (klPs != ps) {
        klPs = ps; klOff = -1;
        LONG kn = g_klN;
        for (LONG i = 0; i < kn && i < 128; ++i) if (g_kl[i].sh == ps && g_kl[i].bd && g_kl[i].slot == p->slot) { klOff = g_kl[i].off; break; }
    }
    int kOff = tint && klOff >= 0 && g_klK <= 0.997f ? klOff : -1;
    unsigned verBase = (tint ? g_srVer + 1u : 0) + (lm ? g_lmVer * 104729u + 2u : 0);
    unsigned ver = verBase + (kOff >= 0 ? g_klVer * 7919u : 0);
    ID3D11Buffer* b = 0;
    ctx->PSGetConstantBuffers(p->slot, 1, &b);
    if (!b) return;
    const unsigned char* data = 0;
    UINT size = 0;
    UINT h = 0;   // (1.96: the copy's fill number, not a hash of its bytes)
    if (WeCbNow(b, &data, &size, &h) != 1 || (tint && ((UINT)p->offC + 12 > size || (UINT)p->offL + 12 > size))) { b->Release(); return; }
    if (kOff >= 0 && (UINT)kOff + 12 > size) kOff = -1, ver = verBase;
    SrCache& c = g_srCache[((size_t)b >> 4) & 63];
    if (c.src != b || c.hash != h || c.ver != ver || c.size != size || !c.ours) {
        UINT need = (size + 15) & ~15u;
        if (!c.ours || c.alloc < need) {
            if (c.ours) c.ours->Release();
            c.ours = 0;
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = need; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &c.ours))) { c.ours = 0; c.src = 0; b->Release(); return; }
            c.alloc = need;
        }
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(ctx->Map(c.ours, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { c.src = 0; b->Release(); return; }
        memcpy(m.pData, data, size);
        if (tint) {
            SrTint((float*)((unsigned char*)m.pData + p->offC));
            SrTint((float*)((unsigned char*)m.pData + p->offL));
        }
        if (lm && p->offGli >= 0 && (UINT)p->offGli + 16 <= size) {
            float* v = (float*)((unsigned char*)m.pData + p->offGli);
            int mask = (int)(g_p[445].v + 0.5f);   // (dev.27: which channels: 1 x, 2 y, 4 z, 8 w; at night 1 1 1 0)
            for (int j = 0; j < 4; ++j) if (mask & (1 << j)) v[j] *= g_lmK;
        }
        if (lm)
            for (int j = 0; j < 4; ++j)
                if (p->offLm[j] >= 0 && (UINT)p->offLm[j] + 12 <= size) {
                    float* v = (float*)((unsigned char*)m.pData + p->offLm[j]);
                    v[0] *= g_lmK; v[1] *= g_lmK; v[2] *= g_lmK;
                }
        if (kOff >= 0) KlScale((float*)((unsigned char*)m.pData + kOff));
        ctx->Unmap(c.ours, 0);
        c.src = b; c.hash = h; c.ver = ver; c.size = size;
    }
    ctx->PSSetConstantBuffers(p->slot, 1, &c.ours);
    g_srSaved = b; g_srSlot = p->slot;
    if (tint) ++g_srDraws;
    if (lm) ++g_lmDraws;
}
static void SkyReflAfter(ID3D11DeviceContext* ctx)
{
    if (g_lmSavedSlot >= 0) {
        ctx->PSSetShaderResources(g_lmSavedSlot, 1, &g_lmSavedSrv);
        if (g_lmSavedSrv) g_lmSavedSrv->Release();
        g_lmSavedSrv = 0; g_lmSavedSlot = -1;
    }
    if (g_srSlot < 0) return;
    ctx->PSSetConstantBuffers(g_srSlot, 1, &g_srSaved);
    g_srSaved->Release();
    g_srSlot = -1;
}

// 2.2.0-dev.28: the lightmap's light alone. A window facade's PS (disassembled): lightmap light = LightMap.rgb x
// GLI.x x gMaterialCB.AdditiveIntensities.x; the windows = mask x LitWindowColour x GLI.x x AdditiveIntensities.y. So
// GLI scaled both (dev.26/27: the windows went too); AdditiveIntensities.x x BakedLamps at their draws (130 PSs)
struct AiSh { void* sh; short slot, off, texPr; bool ai, inst; };   // (2.2.0-dev.421: inst: InstanceAdditiveAndAO (.xyz), props' baked light: only an object's own factor)   // (dev.32: texPr the planarReflection texture slot, -1 none)   // (ai: AdditiveIntensities (.x lightmap, .y windows); else dev.30: lightMapIntensity, the roads' and terrain's)
static AiSh g_ai[512];
static SrCache g_aiCache[64];
static ID3D11Buffer* g_aiSaved;
static int g_aiSlot = -1;
static ID3D11ShaderResourceView* g_aiSavedSrv;
static int g_aiSrvSlot = -1;
static void AiNote(ID3D11ShaderReflection* r, void* sh)
{
    D3D11_SHADER_DESC sd;
    r->GetDesc(&sd);
    for (UINT c = 0; c < sd.ConstantBuffers; ++c) {
        ID3D11ShaderReflectionConstantBuffer* cb = r->GetConstantBufferByIndex(c);
        D3D11_SHADER_BUFFER_DESC bd;
        if (!cb || FAILED(cb->GetDesc(&bd))) continue;
        ID3D11ShaderReflectionVariable* v = cb->GetVariableByName("AdditiveIntensities");
        D3D11_SHADER_VARIABLE_DESC vd;
        bool ai = v && SUCCEEDED(v->GetDesc(&vd));
        bool inst = false;
        if (!ai) {   // 2.2.0-dev.30: the roads (RoadDepth / Line_*) and the terrain (Tiling*): LightMap x lightMapIntensity
            v = cb->GetVariableByName("lightMapIntensity");
            if (!v || FAILED(v->GetDesc(&vd))) {
                // 2.2.0-dev.421: props (fans, doors, the subway's lamp fittings): their baked light is the instance's own
                // colour, o3 = albedo x InstanceAdditiveAndAO.xyz (gObjectCB), not AdditiveIntensities: Ctrl+J , . did nothing
                v = cb->GetVariableByName("InstanceAdditiveAndAO");
                if (!v || FAILED(v->GetDesc(&vd))) continue;
                inst = true;
            }
        }
        D3D11_SHADER_INPUT_BIND_DESC bind;
        if (FAILED(r->GetResourceBindingDescByName(bd.Name, &bind))) continue;
        LONG k = InterlockedIncrement(&g_aiN) - 1;
        if (k >= 512) { g_aiN = 512; break; }
        g_ai[k].slot = (short)bind.BindPoint; g_ai[k].off = (short)vd.StartOffset; g_ai[k].ai = ai; g_ai[k].inst = inst;
        g_ai[k].texPr = -1;
        for (UINT i = 0; i < sd.BoundResources; ++i) {   // (dev.32: the wet road's reflection, a test: BakedLampsCh 32)
            D3D11_SHADER_INPUT_BIND_DESC rb;
            if (SUCCEEDED(r->GetResourceBindingDesc(i, &rb)) && rb.Type == D3D_SIT_TEXTURE && rb.Name && strstr(rb.Name, "planarReflection")) { g_ai[k].texPr = (short)rb.BindPoint; break; }
        }
        MemoryBarrier();
        g_ai[k].sh = sh;
        break;
    }
}
static void AiBefore(ID3D11DeviceContext* ctx)
{
    float k = g_p[444].v < 0 ? 0.0f : g_p[444].v > 1 ? 1.0f : g_p[444].v;
    float ko = WeBakedK();   // 2.2.0-dev.41: the object's own (world editor: , .)
    k *= ko;
    if (WeKeyed()) ++g_aiKeyed;   // (dev.42: the log: draws with an object key / with its own factor)
    if (ko < 0.999f) ++g_aiObj;
    // 2.2.0-dev.56: the roads' and the ground's own lightmap (lightMapIntensity, not AdditiveIntensities) x RoadBaked too:
    // near the camera the game streams in their lamp lightmaps (the pools came back flying past lamps, RoadBaked 0)
    float kr = g_p[450].v < 0 ? 0.0f : g_p[450].v > 1 ? 1.0f : g_p[450].v;
    if (!g_enabled) {   // (dev.37: Y off: the game as it is)
        if (!g_weOn || !g_userOn || ko >= 0.999f) return;
        k = ko; kr = 1;   // 2.2.0-dev.419: Ctrl+J open (the effects off): an object's own factor still seen (before: never, while editing)
    }
    if (k >= 0.999f && kr >= 0.999f) return;
    void* ps = g_lastPS;
    LONG n = g_aiN;
    static void* lastPs;
    static LONG lastN = -1, lastI = -1;
    if (ps != lastPs || n != lastN) {
        lastPs = ps; lastN = n; lastI = -1;
        for (LONG i = 0; i < n && i < 512; ++i) if (g_ai[i].sh == ps) { lastI = i; break; }
    }
    if (lastI < 0) return;
    ++g_aiCand;
    const AiSh* p = &g_ai[lastI];
    (void)kr;   // (2.2.0-dev.56 scaled the ground's lightmap by RoadBaked here: a wrong guess, dev.57: off again)
    if (p->inst) k = ko;   // (2.2.0-dev.421: the props' instance light: only by its object's own factor, not BakedLight)
    if (k >= 0.999f) return;
    if (g_srSlot == p->slot) return;   // (that buffer swapped already)
    ID3D11Buffer* b = 0;
    ctx->PSGetConstantBuffers(p->slot, 1, &b);
    if (!b) return;
    const unsigned char* data = 0;
    UINT size = 0, h = 0;
    if (WeCbNow(b, &data, &size, &h) != 1) {   // 2.2.0-dev.419: an object's own factor on an immutable material: read back
        if (ko < 0.999f) WeCbImm(b);           // (a copy made, filled by the read-back at Present, never waiting: next frames)
        b->Release(); return;
    }
    if ((UINT)p->off + (p->ai ? 8u : p->inst ? 12u : 4u) > size) { b->Release(); return; }
    int dbg = (int)(g_p[445].v + 0.5f) & 16;   // (dev.29: a test: 16 = the windows' .y too, to see the swap work at all)
    unsigned ver = (unsigned)(k * 1000.0f) + 1 + (dbg ? 5000u : 0u) + (p->inst ? 20000u : 0u);
    SrCache& c = g_aiCache[((size_t)b >> 4) & 63];
    if (c.src != b || c.hash != h || c.ver != ver || c.size != size || !c.ours) {
        UINT need = (size + 15) & ~15u;
        if (!c.ours || c.alloc < need) {
            if (c.ours) c.ours->Release();
            c.ours = 0;
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = need; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &c.ours))) { c.ours = 0; c.src = 0; b->Release(); return; }
            c.alloc = need;
        }
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(ctx->Map(c.ours, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { c.src = 0; b->Release(); return; }
        memcpy(m.pData, data, size);
        ((float*)((unsigned char*)m.pData + p->off))[0] *= k;   // .x: the lightmap's light (.y the windows: kept)
        if (p->inst) { ((float*)((unsigned char*)m.pData + p->off))[1] *= k; ((float*)((unsigned char*)m.pData + p->off))[2] *= k; }   // (2.2.0-dev.421: its colour .xyz; .w the AO kept)
        if (dbg && p->ai) ((float*)((unsigned char*)m.pData + p->off))[1] *= k;
        ctx->Unmap(c.ours, 0);
        c.src = b; c.hash = h; c.ver = ver; c.size = size;
    }
    ctx->PSSetConstantBuffers(p->slot, 1, &c.ours);
    g_aiSaved = b; g_aiSlot = p->slot;
    ++g_aiDraws;
    if (((int)(g_p[445].v + 0.5f) & 32) && p->texPr >= 0) {   // 2.2.0-dev.32 test: the reflection black
        if (!g_lmBlack) {
            D3D11_TEXTURE2D_DESC td = {};
            td.Width = td.Height = 1; td.MipLevels = td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            UINT zero = 0;
            D3D11_SUBRESOURCE_DATA sdat = { &zero, 4, 4 };
            ID3D11Texture2D* t = 0;
            if (SUCCEEDED(NlTex2D(__FILE__, __LINE__, &td, &sdat, &t)) && t) { g_dev->CreateShaderResourceView(t, 0, &g_lmBlack); t->Release(); }
        }
        if (g_lmBlack) {
            ctx->PSGetShaderResources(p->texPr, 1, &g_aiSavedSrv);
            ctx->PSSetShaderResources(p->texPr, 1, &g_lmBlack);
            g_aiSrvSlot = p->texPr;
            ++g_aiPrDraws;
        }
    }
}
// 2.2.0-dev.39: the light baked in the roads, their markings and kerbs: their VSs (offline: SHADERS1) give the PS
// COLOR^2 x GLI.x x 0.318 (TEXCOORD5); GLI.x in the VS's copy of gGlobalCB x RoadBaked (450) (the PSs' GLI kept: windows)
struct VgSh { void* sh; short slot, off; };
static VgSh g_vg[256];
static SrCache g_vgCache[16];
static ID3D11Buffer* g_vgSaved;
static int g_vgSlot = -1;
static void VsGliNote(const void* code, SIZE_T size, void* sh)
{
    if (!g_reflect) return;
    ID3D11ShaderReflection* r = 0;
    if (FAILED(g_reflect(code, size, __uuidof(ID3D11ShaderReflection), (void**)&r)) || !r) return;
    D3D11_SHADER_DESC sd;
    r->GetDesc(&sd);
    for (UINT c = 0; c < sd.ConstantBuffers; ++c) {
        ID3D11ShaderReflectionConstantBuffer* cb = r->GetConstantBufferByIndex(c);
        D3D11_SHADER_BUFFER_DESC bd;
        if (!cb || FAILED(cb->GetDesc(&bd))) continue;
        ID3D11ShaderReflectionVariable* v = cb->GetVariableByName("DynamicLighting_GlobalLightMapIntensities");
        D3D11_SHADER_VARIABLE_DESC vd;
        if (!v || FAILED(v->GetDesc(&vd))) continue;
        D3D11_SHADER_INPUT_BIND_DESC bind;
        if (FAILED(r->GetResourceBindingDescByName(bd.Name, &bind))) continue;
        LONG k = InterlockedIncrement(&g_vgN) - 1;
        if (k >= 256) { g_vgN = 256; break; }
        g_vg[k].slot = (short)bind.BindPoint; g_vg[k].off = (short)vd.StartOffset;
        MemoryBarrier();
        g_vg[k].sh = sh;
        break;
    }
    r->Release();
}
static void VgBefore(ID3D11DeviceContext* ctx)
{
    float k = g_p[450].v < 0 ? 0.0f : g_p[450].v > 1 ? 1.0f : g_p[450].v;
    if (k >= 0.999f || !g_enabled) return;
    ID3D11VertexShader* vs = DrawVsPtr(ctx);   // (2.2.0-dev.153: asked once a draw)
    if (!vs) return;
    LONG n = g_vgN;
    static void* lastVs;
    static LONG lastN = -1, lastI = -1;
    if (vs != lastVs || n != lastN) {
        lastVs = vs; lastN = n; lastI = -1;
        for (LONG i = 0; i < n && i < 256; ++i) if (g_vg[i].sh == vs) { lastI = i; break; }
    }
    if (lastI < 0) return;
    const VgSh* p = &g_vg[lastI];
    ID3D11Buffer* b = 0;
    ctx->VSGetConstantBuffers(p->slot, 1, &b);
    if (!b) return;
    const unsigned char* data = 0;
    UINT size = 0, h = 0;
    if (WeCbNow(b, &data, &size, &h) != 1 || (UINT)p->off + 4 > size) { ++g_vgMiss[g_cbWhy < 6 ? g_cbWhy : 0]; b->Release(); return; }   // (2.2.0-dev.53: counted)
    unsigned ver = (unsigned)(k * 1000.0f) + 1;
    SrCache& c = g_vgCache[((size_t)b >> 4) & 15];
    if (c.src != b || c.hash != h || c.ver != ver || c.size != size || !c.ours) {
        UINT need = (size + 15) & ~15u;
        if (!c.ours || c.alloc < need) {
            if (c.ours) c.ours->Release();
            c.ours = 0;
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = need; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &c.ours))) { c.ours = 0; c.src = 0; b->Release(); return; }
            c.alloc = need;
        }
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(ctx->Map(c.ours, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { c.src = 0; b->Release(); return; }
        memcpy(m.pData, data, size);
        ((float*)((unsigned char*)m.pData + p->off))[0] *= k;
        ctx->Unmap(c.ours, 0);
        c.src = b; c.hash = h; c.ver = ver; c.size = size;
    }
    ctx->VSSetConstantBuffers(p->slot, 1, &c.ours);
    g_vgSaved = b; g_vgSlot = p->slot;
    ++g_vgDraws;
}
static bool LmGroundDraw(ID3D11DeviceContext* ctx, void* ps)
{
    static void* lastPs; static void* lastVs; static bool lastG; static LONG lastN = -1;
    ID3D11VertexShader* vs = 0;
    ctx->VSGetShader(&vs, 0, 0);
    if (vs) vs->Release();
    LONG n = g_vgN + g_aiN;
    if (ps == lastPs && vs == lastVs && n == lastN) return lastG;
    lastPs = ps; lastVs = vs; lastN = n;
    bool g = false;
    for (LONG i = 0; i < g_vgN && i < 256 && !g; ++i) g = vs && g_vg[i].sh == vs;
    for (LONG i = 0; i < g_aiN && i < 512 && !g; ++i) g = g_ai[i].sh == ps && !g_ai[i].ai && !g_ai[i].inst;
    lastG = g;
    return g;
}
static void VgAfter(ID3D11DeviceContext* ctx)
{
    if (g_vgSlot < 0) return;
    ctx->VSSetConstantBuffers(g_vgSlot, 1, &g_vgSaved);
    g_vgSaved->Release();
    g_vgSlot = -1;
}
static void AiAfter(ID3D11DeviceContext* ctx)
{
    if (g_aiSrvSlot >= 0) {
        ctx->PSSetShaderResources(g_aiSrvSlot, 1, &g_aiSavedSrv);
        if (g_aiSavedSrv) g_aiSavedSrv->Release();
        g_aiSavedSrv = 0; g_aiSrvSlot = -1;
    }
    if (g_aiSlot < 0) return;
    ctx->PSSetConstantBuffers(g_aiSlot, 1, &g_aiSaved);
    g_aiSaved->Release();
    g_aiSlot = -1;
}

static SrCache g_klCache[16];
static ID3D11Buffer* g_klSaved;
static int g_klSlot = -1;
static unsigned g_klFrame, g_klDraws;
static void KlBefore(ID3D11DeviceContext* ctx)
{
    if ((int)(g_p[270].v + 0.5f) == 1) return;   // (1.98c: CarTest)
    if (g_klFrame != g_frame + 1) {   // (once a frame: the factor; the copies made anew when it moves)
        g_klFrame = g_frame + 1;
        bool on = g_enabled && g_p[P_SKY].v >= 0.5f;
        float k = on ? g_csSunHere * SkyDeckSunK() : 1.0f;
        k = k < 0 ? 0 : k > 1 ? 1 : k;
        if (fabsf(k - g_klK) > 0.003f) { g_klK = k; ++g_klVer; }
        if (g_frame % 900 == 0) Log("game's glass (skyrefl.inc): %ld shaders, %u draws, its sun x %.2f (last 900 frames)", (long)g_klN, g_klDraws, g_klK), g_klDraws = 0;
    }
    if (g_klK > 0.997f) return;
    void* ps = g_lastPS;
    LONG n = g_klN, i = 0;
    while (i < n && g_kl[i].sh != ps) ++i;
    if (i >= n || g_kl[i].slot == g_srSlot) return;
    const KlSh* p = &g_kl[i];
    // (the main view: our sun pass. 1.98c: and nothing there before it this frame: the cars' own sun drawn under it was
    // weakened here and then taken out again in full by our sun pass (sunOrig): below 0 under a deck, a red car teal,
    // a white one black, the user; our sun pass dims the sun on them itself)
    if (MainTarget(ctx) && (p->sun || g_frameSun == 0)) return;
    ID3D11Buffer* b = 0;
    ctx->PSGetConstantBuffers(p->slot, 1, &b);
    if (!b) return;
    const unsigned char* data = 0;
    UINT size = 0, h = 0;
    if (WeCbNow(b, &data, &size, &h) != 1 || (UINT)p->off + 12 > size) { b->Release(); return; }
    SrCache& c = g_klCache[((size_t)b >> 4) & 15];
    if (c.src != b || c.hash != h || c.ver != g_klVer || c.size != size || !c.ours) {
        UINT need = (size + 15) & ~15u;
        if (!c.ours || c.alloc < need) {
            if (c.ours) c.ours->Release();
            c.ours = 0;
            D3D11_BUFFER_DESC bd = {};
            bd.ByteWidth = need; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &c.ours))) { c.ours = 0; c.src = 0; b->Release(); return; }
            c.alloc = need;
        }
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(ctx->Map(c.ours, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { c.src = 0; b->Release(); return; }
        memcpy(m.pData, data, size);
        float* kl = (float*)((unsigned char*)m.pData + p->off);
        // 1.98c: not to 0 under a deck: the car's paint lights its sky reflection with it too (the paint black under a
        // deck, the user; the game's warm one put back: a peach sheen). Its sun's part x k, the rest the deck's grey
        // light at 0.3 of its brightness
        KlScale(kl);
        ctx->Unmap(c.ours, 0);
        c.src = b; c.hash = h; c.ver = g_klVer; c.size = size;
    }
    ctx->PSSetConstantBuffers(p->slot, 1, &c.ours);
    g_klSaved = b; g_klSlot = p->slot;
    ++g_klDraws;
}
// 1.98o: the game's effects (gVfxConstants with TonemapSampler: its sun sprite among them) not drawn in its reflections'
// views while our clouds hide the sun: the sun glinted in the car's glass in a storm from that view
static bool KlVfxSkip(ID3D11DeviceContext* ctx)
{
    // (1.98c: and while our sun was on: all of them, the city's lights too: the cars flat at night, the user. The sun
    // and moon sprites alone: SunSpriteSkip)
    if (g_klK >= 0.3f || !Immediate(ctx)) return false;
    void* ps = g_lastPS;
    static void* lastPs;
    static bool lastVfx;
    if (ps != lastPs) {
        lastPs = ps;
        const char* nm = PsNameOf((ID3D11PixelShader*)ps);
        lastVfx = strstr(nm, "gVfxConstants") && strstr(nm, "TonemapSampler");
    }
    return lastVfx && !MainTarget(ctx);
}
// 1.98t: the fog's gradient (see GfSh): a copy of ours. 1.98u: one for all: the game writes it to a new texture of a
// ring each frame (1.98t kept a copy per texture, 4 of them: the fog flickered between ours and the game's)
struct GfTex { ID3D11Texture1D* ours; ID3D11ShaderResourceView* srv; ID3D11Texture1D* stage[3]; unsigned stageFrame[3], frame; UINT w; DXGI_FORMAT fmt; int kind; bool ok; };
static GfTex g_gfT;
static ID3D11Resource* g_gfSeen[16];   // the game's gradients looked at: the same size and format as ours or not
static bool g_gfSeenOk[16];
static ID3D11ShaderResourceView* g_gfSaved;
static int g_gfSlot = -1;
static unsigned g_gfDraws;
static float SkyDeck()   // (the sky's SunDeck(), on the CPU)
{
    bool on = g_enabled && g_p[P_SKY].v >= 0.5f;
    float deck = on ? (g_p[P_SKY + 2].v - 0.6f) / 0.35f : 0.0f;
    return deck < 0 ? 0 : deck > 1 ? 1 : deck;   // (1.98x: as SunDeck: the cover alone; 1.98aa: from 0.6)
}
static unsigned short GfHalf(float x)   // (float -> half: normal range, else 0 / the largest)
{
    unsigned u; memcpy(&u, &x, 4);
    int e = (int)((u >> 23) & 255) - 127 + 15;
    return e <= 0 ? 0 : e >= 31 ? (unsigned short)(((u >> 16) & 0x8000) | 0x7BFF) : (unsigned short)(((u >> 16) & 0x8000) | (e << 10) | ((u >> 13) & 1023));
}
static void GfFill(ID3D11DeviceContext* ctx, GfTex& t, ID3D11Resource* src, float deck)
{
    // this frame's gradient copied; the one 2 frames old read (if ready), turned and put in ours
    int k = g_frame % 3;
    if (t.stage[k] && t.stageFrame[k] && g_frame + 1 - t.stageFrame[k] >= 2) {
        D3D11_MAPPED_SUBRESOURCE m;
        if (ctx->Map(t.stage[k], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) == S_OK) {
            static float px[1024 * 4];
            UINT w = t.w;
            for (UINT x = 0; x < w; ++x)
                for (int c = 0; c < 4; ++c) {
                    int cc = t.kind == 2 && c < 3 ? 2 - c : c;   // (BGRA)
                    px[x * 4 + c] = t.kind == 3 ? ((const float*)m.pData)[x * 4 + cc] : t.kind == 4 ? HalfToFloat(((const unsigned short*)m.pData)[x * 4 + cc])
                                  : ((const unsigned char*)m.pData)[x * 4 + cc] / 255.0f;
                }
            ctx->Unmap(t.stage[k], 0);
            t.stageFrame[k] = 0;
            double Y = 0;
            for (UINT x = 0; x < w; ++x) Y += px[x * 4] * 0.2126 + px[x * 4 + 1] * 0.7152 + px[x * 4 + 2] * 0.0722;
            float g = (float)(Y / w) * (0.8f - 0.25f * g_p[P_SKY + 11].v), a = deck * 0.9f;
            const float grey[3] = { 0.92f, 0.95f, 1.0f };
            static unsigned char out8[1024 * 4];
            static unsigned short out16[1024 * 4];
            for (UINT x = 0; x < w; ++x)
                for (int c = 0; c < 4; ++c) {
                    float v = c < 3 ? px[x * 4 + c] + (g * grey[c] - px[x * 4 + c]) * a : px[x * 4 + c];   // (its alpha (the fog's amount) kept)
                    int cc = t.kind == 2 && c < 3 ? 2 - c : c;
                    if (t.kind == 3) px[x * 4 + c] = v;   // (in place: read before written)
                    else if (t.kind == 4) out16[x * 4 + cc] = GfHalf(v);
                    else { v = v < 0 ? 0 : v > 1 ? 1 : v; out8[x * 4 + cc] = (unsigned char)(v * 255 + 0.5f); }
                }
            const void* data = t.kind == 3 ? (const void*)px : t.kind == 4 ? (const void*)out16 : (const void*)out8;
            UINT pitch = w * (t.kind == 3 ? 16 : t.kind == 4 ? 8 : 4);
            ctx->UpdateSubresource(t.ours, 0, 0, data, pitch, pitch);   // (our own texture: the hook passes it on)
            t.ok = true;
        }
    }
    if (t.stage[k] && !t.stageFrame[k]) {
        ctx->CopySubresourceRegion(t.stage[k], 0, 0, 0, 0, src, 0, 0);
        t.stageFrame[k] = g_frame + 1;
    }
}
static void GfBefore(ID3D11DeviceContext* ctx)
{
    if ((int)(g_p[270].v + 0.5f) == 4) return;   // (1.98c: CarTest)
    float deck = SkyDeck();
    if (deck < 0.02f) return;
    void* ps = g_lastPS;
    static void* lastPs;
    static LONG lastN = -1, lastI = -1;
    LONG n = g_gfN;
    if (ps != lastPs || n != lastN) {
        lastPs = ps; lastN = n; lastI = -1;
        for (LONG i = 0; i < n; ++i) if (g_gf[i].sh == ps) { lastI = i; break; }
    }
    if (lastI < 0) return;
    int slot = g_gf[lastI].slot;
    ID3D11ShaderResourceView* v = 0;
    ctx->PSGetShaderResources(slot, 1, &v);
    if (!v) return;
    ID3D11Resource* r = 0;
    v->GetResource(&r);
    GfTex& t = g_gfT;
    int j = 0;
    while (j < 16 && g_gfSeen[j] && g_gfSeen[j] != r) ++j;
    if (j == 16) { memset(g_gfSeen, 0, sizeof(g_gfSeen)); j = 0; }   // (more of them: looked at again)
    if (!g_gfSeen[j]) {   // (a texture not seen yet: its size and format; the first one makes ours and the read-backs)
        g_gfSeen[j] = r;
        ID3D11Texture1D* s = 0;
        D3D11_TEXTURE1D_DESC td = {};
        if (r && SUCCEEDED(r->QueryInterface(__uuidof(ID3D11Texture1D), (void**)&s)) && s) { s->GetDesc(&td); s->Release(); }
        int f = (int)td.Format;
        int kind = !s || td.Width > 1024 || td.ArraySize != 1 ? 0 : f >= 27 && f <= 29 ? 1 : f == 87 || (f >= 90 && f <= 91) ? 2 : f >= 1 && f <= 2 ? 3 : f >= 9 && f <= 10 ? 4 : 0;
        D3D11_SHADER_RESOURCE_VIEW_DESC vd;
        v->GetDesc(&vd);
        if (!t.ours && kind) {
            t.kind = kind; t.w = td.Width; t.fmt = td.Format;
            D3D11_TEXTURE1D_DESC od = td;
            od.MipLevels = 1; od.Usage = D3D11_USAGE_DEFAULT; od.BindFlags = D3D11_BIND_SHADER_RESOURCE; od.CPUAccessFlags = 0; od.MiscFlags = 0;
            D3D11_SHADER_RESOURCE_VIEW_DESC nd = {};
            nd.Format = vd.Format; nd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE1D; nd.Texture1D.MipLevels = 1;
            if (FAILED(NlTex1D(__FILE__, __LINE__, &od, 0, &t.ours)) || FAILED(g_dev->CreateShaderResourceView(t.ours, &nd, &t.srv))) t.kind = 0;
            D3D11_TEXTURE1D_DESC sd = od;
            sd.Usage = D3D11_USAGE_STAGING; sd.BindFlags = 0; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            for (int q = 0; q < 3 && t.kind; ++q) if (FAILED(NlTex1D(__FILE__, __LINE__, &sd, 0, &t.stage[q]))) t.kind = 0;
        }
        bool ok = t.kind && kind == t.kind && td.Width == t.w && td.Format == t.fmt;
        static int logged;
        if (logged < 3 && (!ok || !logged)) { ++logged; Log("game's fog: its gradient %u wide, %u mips, format %d (view %d) (shader %p): %s", td.Width, td.MipLevels, f, (int)vd.Format, ps,
                                                           ok ? "grey under a thick deck (one copy for all: a new texture each frame)" : "unlike ours / unknown: left alone"); }
        g_gfSeenOk[j] = ok;
    }
    if (!g_gfSeenOk[j]) { if (r) r->Release(); v->Release(); return; }
    if (t.frame != g_frame + 1) {
        t.frame = g_frame + 1;
        GfFill(ctx, t, r, deck);
        if (g_frame % 900 == 0) Log("game's fog (skyrefl.inc): %ld shaders, %u draws with our grey gradient (last 900 frames), the deck %.2f", (long)g_gfN, g_gfDraws, deck), g_gfDraws = 0;
    }
    if (r) r->Release();
    if (!t.ok) { v->Release(); return; }
    ctx->PSSetShaderResources(slot, 1, &t.srv);
    g_gfSaved = v; g_gfSlot = slot;
    ++g_gfDraws;
}
static void GfAfter(ID3D11DeviceContext* ctx)
{
    ctx->PSSetShaderResources(g_gfSlot, 1, &g_gfSaved);
    g_gfSaved->Release();
    g_gfSlot = -1;
}
static ID3D11ShaderResourceView* g_crSaved;
static int g_crSlot = -1;
// 1.98p: Shift+U also saves the cars' cube map (the game's 512^2 view around the car): its 6 faces at mip 0 as PNGs
// (NewLook_capture\carcube_N.png): what the cars reflect
static volatile LONG g_crDumpReq;
static void CrDump(ID3D11DeviceContext* ctx, ID3D11Resource* r)
{
    ID3D11Texture2D* t = 0;
    if (!r || FAILED(r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t)) || !t) return;
    D3D11_TEXTURE2D_DESC td;
    t->GetDesc(&td);
    bool half = td.Format >= DXGI_FORMAT_R16G16B16A16_TYPELESS && td.Format <= DXGI_FORMAT_R16G16B16A16_FLOAT;
    if (!half || td.ArraySize < 6) { Log("car cube: format %d, %u faces: not saved", (int)td.Format, td.ArraySize); t->Release(); return; }
    D3D11_TEXTURE2D_DESC sd = td;
    sd.MipLevels = 1; sd.ArraySize = 1; sd.Usage = D3D11_USAGE_STAGING; sd.BindFlags = 0; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ; sd.MiscFlags = 0;
    ID3D11Texture2D* st = 0;
    if (FAILED(NlTex2D(__FILE__, __LINE__, &sd, 0, &st))) { t->Release(); return; }
    char dir[MAX_PATH];
    sprintf(dir, "%sNewLook_capture", g_dir);
    CreateDirectoryA(dir, 0);
    int W = td.Width, H = td.Height;
    unsigned char* rgb = (unsigned char*)malloc(W * H * 3);
    for (int f = 0; f < 6; ++f) {
        ctx->CopySubresourceRegion(st, 0, 0, 0, 0, t, D3D11CalcSubresource(0, f, td.MipLevels), 0);
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(ctx->Map(st, 0, D3D11_MAP_READ, 0, &m))) continue;
        double mean = 0;
        for (int y = 0; y < H; ++y) {
            const unsigned short* px = (const unsigned short*)((char*)m.pData + y * m.RowPitch);
            for (int x = 0; x < W; ++x)
                for (int c = 0; c < 3; ++c) {
                    float v = HalfToFloat(px[x * 4 + c]);
                    v = v == v && v > 0 ? v : 0;
                    mean += v;
                    float o = v / (1 + v);   // (as stored: the game's tone curve not applied)
                    rgb[(y * W + x) * 3 + c] = (unsigned char)(powf(o, 1 / 2.2f) * 255 + 0.5f);
                }
        }
        ctx->Unmap(st, 0);
        char path[MAX_PATH];
        sprintf(path, "%s\\carcube_%d.png", dir, f);
        WritePng(path, rgb, W, H);
        Log("car cube: face %d saved (mean %.3f)", f, mean / (W * H * 3));
    }
    free(rgb);
    st->Release();
    t->Release();
}
// 2.2.0-dev.290 (CarCubeGroundDeck; the user: under an overcast sky the car's sides lit from below, the bricks in its
// doors; Shift+U: the car's cube's ground ~1.8x its grey sky): the game draws the cube round the car with its own light
// (its clear day's), not our deck's: the ground in it bright. Ours a copy, each frame the deck is on: below its horizon
// x this (at the deck's full cover; the world under it ~0.4 of the game's), each mip from the game's own mip
// (2.2.0-dev.291: all but its sky: what differs from our sky probe there)
// (2.2.0-dev.498: the factor no lower than 0.3: at 0.1 the paint mirrored only sky and black, no city, the user)
static const char* kCcSrc = R"HLSL(
TextureCube tC : register(t0);
TextureCube tP : register(t1);   // (2.2.0-dev.291: our sky probe: what in the cube is our sky)
SamplerState sL : register(s0);
cbuffer C : register(b0) { float4 P, Q; };   // x face, y the factor, z the mip's size, w the mip; Q.x the probe's mip, y probe on
float4 vs_cc(uint id : SV_VertexID) : SV_Position { float2 t = float2((id << 1) & 2, id & 2); return float4(t * float2(2, -2) + float2(-1, 1), 0, 1); }
float4 ps_cc(float4 pos : SV_Position) : SV_Target0
{
    float2 uv = pos.xy / P.z * 2 - 1;
    int f = (int)(P.x + 0.5);
    float3 d = f == 0 ? float3(1, -uv.y, -uv.x) : f == 1 ? float3(-1, -uv.y, uv.x) : f == 2 ? float3(uv.x, 1, uv.y) :
               f == 3 ? float3(uv.x, -1, -uv.y) : f == 4 ? float3(uv.x, -uv.y, 1) : float3(-uv.x, -uv.y, -1);
    float4 c = tC.SampleLevel(sL, d, P.w);
    // 2.2.0-dev.291 (the user: the sides still lit at 0.1): not the ground alone: the game lights all of it as on a clear
    // day (the buildings the sides mirror too); only its sky is ours. What matches our sky probe there is sky: kept;
    // the rest (and all below the horizon) x the factor
    float geo = 1 - smoothstep(-0.1, 0.03, normalize(d).y);
    if (Q.y > 0.5) {
        float3 p = tP.SampleLevel(sL, d, Q.x).rgb;
        float lp = max(dot(p, float3(0.2126, 0.7152, 0.0722)), 1e-4);
        geo = max(geo, smoothstep(0.15, 0.4, length(c.rgb - p) / lp));
    } else geo = max(geo, 1 - smoothstep(-0.05, 0.25, normalize(d).y));   // (no probe: up to a little above the horizon)
    return float4(c.rgb * lerp(1, P.y, geo), c.a);
}
)HLSL";
static ID3D11Texture2D* g_ccTex;
static ID3D11ShaderResourceView* g_ccSrv;
static ID3D11RenderTargetView* g_ccRtv[6 * 12];
static ID3D11VertexShader* g_ccVs;
static ID3D11PixelShader* g_ccPs;
static ID3D11Buffer* g_ccCb;
static ID3D11SamplerState* g_ccSmp;
static ID3D11RasterizerState* g_ccRs;
static UINT g_ccW, g_ccMips;
static unsigned g_ccFrame;
static bool g_ccFail;
static bool CcMake(ID3D11DeviceContext* ctx, ID3D11ShaderResourceView* v)
{
    float deck = SkyDeck(), gk = g_p[604].v;
    if (g_ccFail || !g_compile || deck <= 0.01f || gk >= 0.999f) return false;
    if (g_ccFrame == g_frame + 1) return true;
    D3D11_SHADER_RESOURCE_VIEW_DESC vd;
    v->GetDesc(&vd);
    if (vd.ViewDimension != D3D11_SRV_DIMENSION_TEXTURECUBE) return false;
    ID3D11Resource* r = 0;
    v->GetResource(&r);
    ID3D11Texture2D* t = 0;
    if (r) { r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t); r->Release(); }
    if (!t) return false;
    D3D11_TEXTURE2D_DESC td;
    t->GetDesc(&td);
    t->Release();
    bool half = td.Format >= DXGI_FORMAT_R16G16B16A16_TYPELESS && td.Format <= DXGI_FORMAT_R16G16B16A16_FLOAT;
    if (!half || td.ArraySize < 6 || td.Width != td.Height || td.Width < 8) return false;
    UINT mips = td.MipLevels ? td.MipLevels : 1;
    if (mips > 12) mips = 12;
    if (!g_ccPs) {
        ID3DBlob *a = 0, *b = 0, *e = 0;
        bool ok = SUCCEEDED(g_compile(kCcSrc, strlen(kCcSrc), "carcube", 0, 0, "vs_cc", "vs_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &a, &e)) &&
                  SUCCEEDED(g_compile(kCcSrc, strlen(kCcSrc), "carcube", 0, 0, "ps_cc", "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &e));
        if (ok) { g_dev->CreateVertexShader(a->GetBufferPointer(), a->GetBufferSize(), 0, &g_ccVs); g_dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), 0, &g_ccPs); }
        else Log("car cube under the deck: shader: %s", e ? (const char*)e->GetBufferPointer() : "?");
        if (a) a->Release();
        if (b) b->Release();
        if (e) e->Release();
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = 32; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        NlBuf(__FILE__, __LINE__, &bd, 0, &g_ccCb);
        D3D11_SAMPLER_DESC sd = {};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.MaxLOD = D3D11_FLOAT32_MAX;
        g_dev->CreateSamplerState(&sd, &g_ccSmp);
        D3D11_RASTERIZER_DESC rd = {};
        rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE;
        g_dev->CreateRasterizerState(&rd, &g_ccRs);
        if (!g_ccVs || !g_ccPs || !g_ccCb || !g_ccSmp || !g_ccRs) { g_ccFail = true; Log("car cube under the deck: setup failed: off"); return false; }
    }
    if (!g_ccTex || g_ccW != td.Width || g_ccMips != mips) {
        if (g_ccSrv) { g_ccSrv->Release(); g_ccSrv = 0; }
        for (auto& rv : g_ccRtv) if (rv) { rv->Release(); rv = 0; }
        if (g_ccTex) { g_ccTex->Release(); g_ccTex = 0; }
        D3D11_TEXTURE2D_DESC od = {};
        od.Width = od.Height = td.Width; od.MipLevels = mips; od.ArraySize = 6; od.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        od.SampleDesc.Count = 1; od.Usage = D3D11_USAGE_DEFAULT; od.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        od.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
        bool ok = SUCCEEDED(NlTex2D(__FILE__, __LINE__, &od, 0, &g_ccTex));
        D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
        sv.Format = od.Format; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE; sv.TextureCube.MipLevels = mips;
        ok = ok && SUCCEEDED(g_dev->CreateShaderResourceView(g_ccTex, &sv, &g_ccSrv));
        for (UINT m = 0; m < mips && ok; ++m)
            for (UINT f = 0; f < 6 && ok; ++f) {
                D3D11_RENDER_TARGET_VIEW_DESC rv = {};
                rv.Format = od.Format; rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
                rv.Texture2DArray.MipSlice = m; rv.Texture2DArray.FirstArraySlice = f; rv.Texture2DArray.ArraySize = 1;
                ok = SUCCEEDED(g_dev->CreateRenderTargetView(g_ccTex, &rv, &g_ccRtv[m * 6 + f]));
            }
        g_ccW = td.Width; g_ccMips = mips;
        Log("car cube under the deck: ours %ux%u, %u mips: %s", td.Width, td.Width, mips, ok ? "made" : "failed: off");
        if (!ok) { g_ccFail = true; return false; }
    }
    // save
    ID3D11RenderTargetView* sRtv[8] = {}; ID3D11DepthStencilView* sDsv = 0; ctx->OMGetRenderTargets(8, sRtv, &sDsv);
    D3D11_VIEWPORT sVp[16]; UINT nVp = 16; ctx->RSGetViewports(&nVp, sVp);
    ID3D11VertexShader* sVs = 0; ID3D11PixelShader* sPs = 0; ID3D11GeometryShader* sGs = 0;
    ctx->VSGetShader(&sVs, 0, 0); ctx->PSGetShader(&sPs, 0, 0); ctx->GSGetShader(&sGs, 0, 0);
    ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
    D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
    ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
    ID3D11DepthStencilState* sDs = 0; UINT sRef; ctx->OMGetDepthStencilState(&sDs, &sRef);
    ID3D11RasterizerState* sRs = 0; ctx->RSGetState(&sRs);
    ID3D11ShaderResourceView* sSrv[2] = {}; ctx->PSGetShaderResources(0, 2, sSrv);
    ID3D11SamplerState* sSmp = 0; ctx->PSGetSamplers(0, 1, &sSmp);
    ID3D11Buffer* sCb = 0; ctx->PSGetConstantBuffers(0, 1, &sCb);
    // draw: each mip of each face from the game's own
    ID3D11ShaderResourceView* none = 0;
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(g_ccVs, 0, 0);
    ctx->GSSetShader(0, 0, 0);
    oPSSetShader(ctx, g_ccPs, 0, 0);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    ctx->OMSetDepthStencilState(0, 0);
    ctx->RSSetState(g_ccRs);
    bool probe = g_probeSrv && g_probeFrame && g_frame + 1 - g_probeFrame < 30;   // (2.2.0-dev.291)
    ID3D11ShaderResourceView* in2[2] = { v, probe ? g_probeSrv : 0 };
    ctx->PSSetShaderResources(0, 2, in2);
    PsSmp(ctx, 0, 1, &g_ccSmp);
    float lp0 = logf((float)kProbe / (float)g_ccW) / logf(2.0f);   // (the probe's mip as big as the cube's)
    ctx->PSSetConstantBuffers(0, 1, &g_ccCb);
    float k = 1 + (max(gk, 0.3f) - 1) * deck * g_lampDayF;   // (2.2.0-dev.295: by day only: at night the lit city in the paint is lit by its lamps, not the sky: under a storm the reflections were gone, the user)
    for (UINT m = 0; m < g_ccMips; ++m) {
        UINT w = g_ccW >> m; if (!w) w = 1;
        D3D11_VIEWPORT vp = { 0, 0, (float)w, (float)w, 0, 1 };
        ctx->RSSetViewports(1, &vp);
        for (UINT f = 0; f < 6; ++f) {
            D3D11_MAPPED_SUBRESOURCE mp;
            if (SUCCEEDED(ctx->Map(g_ccCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mp))) { float c[8] = { (float)f, k, (float)w, (float)m, (float)m + lp0 > 0 ? (float)m + lp0 : 0.0f, probe ? 1.0f : 0.0f, 0, 0 }; memcpy(mp.pData, c, 32); ctx->Unmap(g_ccCb, 0); }
            OmSet(ctx, 1, &g_ccRtv[m * 6 + f], 0);
            oDraw(ctx, 3, 0);
        }
    }
    // restore
    OmSet(ctx, 8, sRtv, sDsv);
    for (auto x : sRtv) if (x) x->Release();
    if (sDsv) sDsv->Release();
    ctx->RSSetViewports(nVp, sVp);
    ctx->VSSetShader(sVs, 0, 0); oPSSetShader(ctx, sPs, 0, 0); ctx->GSSetShader(sGs, 0, 0);
    if (sVs) sVs->Release();
    if (sPs) sPs->Release();
    if (sGs) sGs->Release();
    ctx->IASetInputLayout(sIl); if (sIl) sIl->Release();
    ctx->IASetPrimitiveTopology(sTop);
    ctx->OMSetBlendState(sBl, sBf, sBm); if (sBl) sBl->Release();
    ctx->OMSetDepthStencilState(sDs, sRef); if (sDs) sDs->Release();
    ctx->RSSetState(sRs); if (sRs) sRs->Release();
    ctx->PSSetShaderResources(0, 2, sSrv); for (auto x : sSrv) if (x) x->Release();
    PsSmp(ctx, 0, 1, &sSmp); if (sSmp) sSmp->Release();
    ctx->PSSetConstantBuffers(0, 1, &sCb); if (sCb) sCb->Release();
    g_ccFrame = g_frame + 1;
    return true;
}
static void CrBefore(ID3D11DeviceContext* ctx)
{
    if ((int)(g_p[270].v + 0.5f) == 2) return;   // (1.98c: CarTest)
    if (!g_enabled || g_p[P_SKY].v < 0.5f || !g_probeSrv || !g_probeFrame || g_frame + 1 - g_probeFrame > 30) return;
    void* ps = g_lastPS;
    static void* lastPs;
    static LONG lastN = -1, lastI = -1;
    LONG n = g_crN;
    if (ps != lastPs || n != lastN) {
        lastPs = ps; lastN = n; lastI = -1;
        for (LONG i = 0; i < n; ++i) if (g_cr[i].sh == ps) { lastI = i; break; }
    }
    if (lastI < 0) return;
    int slot = g_cr[lastI].slot;
    ID3D11ShaderResourceView* v = 0;
    ctx->PSGetShaderResources(slot, 1, &v);
    if (!v) return;
    ID3D11Resource* r = 0;
    v->GetResource(&r);
    if (g_crDumpReq && InterlockedExchange(&g_crDumpReq, 0)) CrDump(ctx, r);
    static ID3D11Resource* seen[32];
    static bool ours[32];
    int j = 0;
    while (j < 32 && seen[j] && seen[j] != r) ++j;
    bool swap = false;
    if (j < 32 && seen[j] == r) swap = ours[j];
    else {
        ID3D11Texture2D* t = 0;
        if (r) r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t);
        D3D11_TEXTURE2D_DESC td = {};
        if (t) { t->GetDesc(&td); t->Release(); }
        swap = t && !(td.BindFlags & D3D11_BIND_RENDER_TARGET);
        if (j < 32) { seen[j] = r; ours[j] = swap; }
        Log("game's car reflections: cube %p %ux%u, %u mips, format %d, bind %x, usage %d (shader %p): %s", r, td.Width, td.Height, td.MipLevels,
            (int)td.Format, td.BindFlags, (int)td.Usage, ps, swap ? "our sky probe instead" : "kept (the game draws it)");
    }
    if (r) r->Release();
    if (!swap) {   // (1.98c: kept for our reflections: a ray off the screen from paint meets the city in it)
        ID3D11ShaderResourceView* use = CcMake(ctx, v) ? g_ccSrv : v;   // (2.2.0-dev.290: under the deck ours, its ground darker)
        if (g_carCubeSrv != use) { if (g_carCubeSrv) g_carCubeSrv->Release(); g_carCubeSrv = use; use->AddRef(); }
        g_carCubeFrame = g_frame + 1;
        if (use != v) { ctx->PSSetShaderResources(slot, 1, &g_ccSrv); g_crSaved = v; g_crSlot = slot; return; }
        v->Release();
        return;
    }
    if (g_p[485].v < 0.5f) { v->Release(); return; }   // (2.2.0-dev.107: CarSkyProbe off: the game's own static cube left)
    ctx->PSSetShaderResources(slot, 1, &g_probeSrv);
    g_crSaved = v; g_crSlot = slot;
}
static void CrAfter(ID3D11DeviceContext* ctx)
{
    ctx->PSSetShaderResources(g_crSlot, 1, &g_crSaved);
    g_crSaved->Release();
    g_crSlot = -1;
}
static void KlAfter(ID3D11DeviceContext* ctx)
{
    ctx->PSSetConstantBuffers(g_klSlot, 1, &g_klSaved);
    g_klSaved->Release();
    g_klSlot = -1;
}
