// ---------------------------------------------------------------- 1.98c: our own eye adaptation (AeMode 1)
// The game's meters its whole frame and pulls it to one mid grey: a storm brought back to a clear day's brightness, the
// sky in view darkening everything, dark ground brightening it. Ours, all on the GPU (no read-back into it, no feedback):
// - the frame metered from our HDR scene (g_sceneSrv): 32 x 18 points, centre-weighted, the top of the screen (the sky)
//   at 0.4, then again with each point held within 1.5 EV of that mean (no lamp or sky extremes);
// - the key: log2(exposure) + metered level = -2.95, the game's own (its log, a clear day 2.0 at -3.9 EV, a storm 11.5
//   at -6.5 EV): at Strength 1 ours meters as it does. (First the key was learned from its value as read: that jumps
//   2 <-> 11.5 within a frame's draws: ours blinked and wandered, the user);
// - the clear day's level (anc): learned only in a clear full day (~60 s), kept in the ini (AeAnchor): with Strength < 1
//   a storm or the night stays darker than a clear day by (1 - Strength) of the difference;
// - its brightness by day / night (EV), under a thick deck (EV); speeds: to brighter slower than to darker (eyes);
// - written into the game's 1x1 exposure before every draw that reads it (257 of its shaders do; 1.98aa put its own back
//   after the first: the rest of the frame read its jumping value: blinks); ours never reads it back: no feedback.
static const char* kAeSrc = R"HLSL(
cbuffer AE : register(b0) { float4 A0; float4 A1; float4 A2; };   // (2.2.0-dev.213: A2.x = AeMaxUp, more at night / under a deck)   // A0: dt, strength, tau brighter, tau darker | A1: EV, learn, anchor (the ini's), highlights kept (dev.58w)
Texture2D<float4> tScene : register(t0);
Texture2D<float4> tGame : register(t1);
Texture2D<float4> tPrev : register(t2);
struct O { float4 st : SV_Target0; float4 ex : SV_Target1; };
float4 vs(uint id : SV_VertexID) : SV_Position { float2 uv = float2((id << 1) & 2, id & 2); return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1); }
float W(float2 uv) { float2 d = uv - float2(0.5, 0.6); return exp(-(d.x * d.x / 0.18 + d.y * d.y / 0.16)) * (uv.y < 0.35 ? 0.4 : 1); }
O ps(float4 pos : SV_Position)
{
    // 2.2.0-dev.390: one pass, a weighted histogram of log2 luminance (48 bins of 0.5 EV, -14 .. +10). The level is the
    // mean of the middle (weighted 30 .. 90 %): the darkest shade and the sky both left out, no threshold to cross. The
    // highlight guard reads the 97th percentile (the bright part of the frame, the sky, whatever its share) and may pull
    // the exposure down by at most 1.5 EV (dev.58w's had no limit: a bright sky made dark ground darker still)
    uint w, h; tScene.GetDimensions(w, h);
    float hw[48], hl[48];
    [unroll] for (int i = 0; i < 48; ++i) { hw[i] = 0; hl[i] = 0; }
    float sw = 0;
    [loop] for (int y = 0; y < 18; ++y) [loop] for (int x = 0; x < 32; ++x) {
        float2 uv = (float2(x, y) + 0.5) / float2(32, 18);
        float l = dot(tScene.Load(int3(uv * float2(w, h), 0)).rgb, float3(0.2126, 0.7152, 0.0722));
        if (!(l >= 0 && l < 1e6)) continue;
        float lg = clamp(log2(max(l, 1e-4)), -14, 9.99);
        int bi = (int)((lg + 14) * 2);
        float q = W(uv);
        hw[bi] += q; hl[bi] += q * lg; sw += q;
    }
    float lo = 0.3 * sw, hi = 0.9 * sw, ph = 0.97 * sw, cum = 0, mw = 0, ml = 0, p97 = 0;
    [loop] for (int k = 0; k < 48; ++k) {
        float c0 = cum, c1 = cum + hw[k];
        float part = max(0, min(c1, hi) - max(c0, lo));   // (the share of this bin inside 30 .. 90 %)
        if (hw[k] > 0) { mw += part; ml += part * hl[k] / hw[k]; }
        if (c0 < ph && c1 >= ph) p97 = -14 + (k + (ph - c0) / max(hw[k], 1e-6)) * 0.5;
        cum = c1;
    }
    float m = mw > 0 ? ml / mw : -6;
    float4 p = tPrev.Load(int3(0, 0, 0));
    bool first = !(p.w > 0.5) || !(abs(p.x) < 50 && abs(p.y) < 50 && abs(p.z) < 50);
    float4 gv = tGame.Load(int3(0, 0, 0));
    float dt = A0.x;
    // the clear day's level: learned slowly (5 min) from scenes near it, 30 min from the rest (a tunnel or an alley no longer
    // drags it within a minute: dev.58w's 60 s made a long shade its new normal)
    float anc = first ? A1.z : (A1.y > 0.5 ? lerp(p.x, m, 1 - exp(-dt / (abs(m - p.x) < 1 ? 300 : 1800))) : p.x);
    float tgt = -2.95 - (A0.y * m + (1 - A0.y) * anc) + A1.x;
    float hg = min(tgt, 0.5 - p97 + A1.x);
    tgt = lerp(tgt, max(hg, tgt - 1.5), A1.w);   // (dev.390: the bright part at ~2^0.5 at most, by AeHighlights; 1.5 EV down at most)
    // 2.2.0-dev.213 (AeMaxUp): by day at most this many EV over a clear day's exposure
    tgt = min(tgt, -2.95 - anc + A1.x + A2.x);
    float cur = first ? tgt : p.z;
    cur = lerp(cur, tgt, 1 - exp(-dt / max(tgt > cur ? A0.z : A0.w, 0.01)));
    float gl = gv.w > 1e-6 && gv.w < 1e6 ? log2(gv.w) : 0;
    O o;
    o.st = pos.x < 1 ? float4(anc, p97, cur, 1) : float4(m, gl, tgt, 1);
    // (its channels as they are, scaled: its unused ones stay 0)
    o.ex = (gv.w > 1e-6 && gv.w < 1e6 ? gv / gv.w : float4(0, 0, 0, 1)) * exp2(cur);
    return o;
}
)HLSL";
static ID3D11VertexShader* g_aeVs;
static ID3D11PixelShader* g_aePs;
static ID3D11Buffer* g_aeCb;
static ID3D11Texture2D* g_aeSt[2];
static ID3D11RenderTargetView* g_aeStRtv[2];
static ID3D11ShaderResourceView* g_aeStSrv[2];
static ID3D11Texture2D* g_aeOut;
static ID3D11RenderTargetView* g_aeOutRtv;
static DXGI_FORMAT g_aeOutFmt;
static ID3D11Texture2D* g_aeStage;
static unsigned g_aeStageFrame;
static int g_aeCur;
static bool g_aeFailed;
static float g_aeDiag[8];   // read back: anchor, key, ours (log2) | metered, the game's (log2), the target
static bool g_aeDiagOk;
static LARGE_INTEGER g_aeLastQ;
static ID3D11Texture2D* g_eaSave;      // (ExpoAdapt's, newlook.cpp: the game's value kept, put back after its tone mapping)
static ID3D11Texture2D* g_eaRestore;

static bool AeEnsure(DXGI_FORMAT gameFmt)
{
    DXGI_FORMAT of = gameFmt == DXGI_FORMAT_R16G16B16A16_TYPELESS || gameFmt == DXGI_FORMAT_R16G16B16A16_FLOAT ? DXGI_FORMAT_R16G16B16A16_FLOAT :
                     gameFmt == DXGI_FORMAT_R32G32B32A32_TYPELESS || gameFmt == DXGI_FORMAT_R32G32B32A32_FLOAT ? DXGI_FORMAT_R32G32B32A32_FLOAT : DXGI_FORMAT_UNKNOWN;
    if (of == DXGI_FORMAT_UNKNOWN) return false;
    if (g_aeOut && g_aeOutFmt != of) { g_aeOutRtv->Release(); g_aeOut->Release(); g_aeOutRtv = 0; g_aeOut = 0; }
    if (g_aePs && g_aeOut) return true;
    if (g_aeFailed || !g_dev || !g_compile) return false;
    if (!g_aePs) {
        for (int e = 0; e < 2; ++e) {
            ID3DBlob *code = 0, *err = 0;
            if (SUCCEEDED(g_compile(kAeSrc, strlen(kAeSrc), "autoexpo", 0, 0, e ? "ps" : "vs", e ? "ps_4_0" : "vs_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err))) {
                if (e) g_dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_aePs);
                else g_dev->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &g_aeVs);
            } else Log("eye adaptation (ours): %s", err ? (const char*)err->GetBufferPointer() : "failed");
            if (code) code->Release();
            if (err) err->Release();
        }
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = 48; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        NlBuf(__FILE__, __LINE__, &bd, 0, &g_aeCb);
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = 2; d.Height = 1; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_R32G32B32A32_FLOAT; d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        float zero[4] = {};
        for (int k = 0; k < 2; ++k) {
            if (SUCCEEDED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_aeSt[k]))) {
                g_dev->CreateRenderTargetView(g_aeSt[k], 0, &g_aeStRtv[k]);
                g_dev->CreateShaderResourceView(g_aeSt[k], 0, &g_aeStSrv[k]);
            }
        }
        ID3D11DeviceContext* ic = 0;
        g_dev->GetImmediateContext(&ic);
        if (ic) { for (int k = 0; k < 2; ++k) if (g_aeStRtv[k]) ic->ClearRenderTargetView(g_aeStRtv[k], zero); ic->Release(); }   // (AMD: not zeroed)
        d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        NlTex2D(__FILE__, __LINE__, &d, 0, &g_aeStage);
        if (!g_aePs || !g_aeVs || !g_aeCb || !g_aeStRtv[0] || !g_aeStRtv[1] || !g_aeStSrv[0] || !g_aeStSrv[1]) { g_aeFailed = true; Log("eye adaptation (ours): not made"); return false; }
    }
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = 2; d.Height = 1; d.MipLevels = 1; d.ArraySize = 1; d.Format = of; d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_aeOut)) || FAILED(g_dev->CreateRenderTargetView(g_aeOut, 0, &g_aeOutRtv))) {
        if (g_aeOut) g_aeOut->Release();
        g_aeOut = 0; g_aeOutRtv = 0; g_aeFailed = true; Log("eye adaptation (ours): its output not made"); return false;
    }
    g_aeOutFmt = of;
    Log("eye adaptation (ours): made (the game's exposure format %d)", (int)gameFmt);
    return true;
}

// before every game draw that reads its 1x1 exposure (ExpoGrab): t = the texture, gameSrv its view there. Ours is
// worked out at the first of the frame, then copied in before each
static unsigned g_aeRanFrame;
static bool AeRun(ID3D11DeviceContext* ctx, ID3D11Texture2D* t, ID3D11ShaderResourceView* gameSrv, const D3D11_TEXTURE2D_DESC& td)
{
    if (!g_sceneSrv || !AeEnsure(td.Format)) return false;
    D3D11_BOX box = { 0, 0, 0, 1, 1, 1 };
    if (g_aeRanFrame == g_frame + 1) { ctx->CopySubresourceRegion(t, 0, 0, 0, 0, g_aeOut, 0, &box); return true; }
    g_aeRanFrame = g_frame + 1;
    // the last read-back (diagnostics, the anchor kept in the ini)
    if (g_aeStageFrame && g_frame + 1 - g_aeStageFrame >= 2) {
        D3D11_MAPPED_SUBRESOURCE m;
        if (ctx->Map(g_aeStage, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) == S_OK) {
            const float* f = (const float*)m.pData;
            bool ok = f[3] > 0.5f && f[0] == f[0] && fabsf(f[0]) < 50;
            if (ok) { memcpy(g_aeDiag, f, 4 * sizeof(float)); memcpy(g_aeDiag + 4, f + 4, 4 * sizeof(float)); g_aeDiagOk = true; g_p[278].v = g_aeDiag[0];
                      float rg = g_aeDiag[1] - g_aeDiag[4], ft = (3.2f - rg) / 1.4f;   // 2.2.0-dev.506: the bright part over the level: ~3.5 EV in sun, ~1.5 under clouds
                      ft = ft < 0 ? 0 : ft > 1 ? 1 : ft; g_flatF += (ft * ft * (3 - 2 * ft) - g_flatF) * 0.15f; }
            ctx->Unmap(g_aeStage, 0);
            g_aeStageFrame = 0;
            if (ok && g_frame % 120 < 30)   // (dev.390: every ~2 s, was 10)
                Log("eye adaptation (ours): metered %+.2f EV (the clear day %+.2f, bright part p97 %+.2f), ours %.3f (target %.3f, the game's %.3f)",
                    g_aeDiag[4], g_aeDiag[0], g_aeDiag[1], exp2f(g_aeDiag[2]), exp2f(g_aeDiag[6]), exp2f(g_aeDiag[5]));
        }
    }
    LARGE_INTEGER q; QueryPerformanceCounter(&q);
    float dt = g_aeLastQ.QuadPart && g_qpf.QuadPart ? (float)(q.QuadPart - g_aeLastQ.QuadPart) / g_qpf.QuadPart : 0.016f;
    g_aeLastQ = q;
    dt = dt < 0 ? 0 : dt > 0.25f ? 0.25f : dt;
    if (g_lnQuiet < 1.5f) dt = 0;   // 2.2.0-dev.346: a lightning flash (and 1.5 s after) does not move our exposure
    float deck = SkyDeck();
    float sp = g_p[274].v > 0.05f ? g_p[274].v : 0.05f;
    // 2.2.0-dev.495: the dusk's share (our sun 20 deg .. 8 deg under the horizon; the game's night share without our sun):
    // the whole world darkens long before g_nightF rises, so AeMaxUp (+1 EV) held the blue hour dark (log: metered 4.5 EV
    // under a clear day, ours capped at +1); with it the cap opens (+4 EV) and the strength goes to 0.8 at least (the night
    // was left 2.6 EV under the day at 0.6)
    float tw = g_sunActive ? (20.0f - g_lampSunEl) / 28.0f : g_nightF;
    tw = tw < 0 ? 0 : tw > 1 ? 1 : tw;
    tw = tw * tw * (3 - 2 * tw);
    float aeS = g_p[273].v + (fmaxf(g_p[273].v, 0.8f) - g_p[273].v) * tw;
    float cbv[12] = { dt, aeS, 3.0f / sp, 1.0f / sp,
                     g_p[275].v + (g_p[276].v - g_p[275].v) * g_nightF + g_p[277].v * deck,
                     g_ssFullDay && deck < 0.2f && g_nightF < 0.05f && tw < 0.05f ? 1.0f : 0.0f, g_p[278].v, g_p[426].v,   // (dev.58w: AeHighlights)
                     g_p[549].v + 1.5f * deck + 10.0f * g_nightF + 4.0f * tw, 0, 0, 0 };   // (2.2.0-dev.213: AeMaxUp)
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_aeCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
    memcpy(m.pData, cbv, sizeof(cbv));
    ctx->Unmap(g_aeCb, 0);
    // the game's state kept
    ID3D11VertexShader* sVs = 0; ctx->VSGetShader(&sVs, 0, 0);
    ID3D11PixelShader* sPs = 0; ctx->PSGetShader(&sPs, 0, 0);
    ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
    D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
    ID3D11Buffer* sCb = 0; ctx->PSGetConstantBuffers(0, 1, &sCb);
    ID3D11ShaderResourceView* sSrv[3] = {}; ctx->PSGetShaderResources(0, 3, sSrv);
    ID3D11BlendState* sBs = 0; float sBf[4]; UINT sMask; ctx->OMGetBlendState(&sBs, sBf, &sMask);
    ID3D11DepthStencilState* sDs = 0; UINT sRef; ctx->OMGetDepthStencilState(&sDs, &sRef);
    ID3D11RasterizerState* sRs = 0; ctx->RSGetState(&sRs);
    ID3D11RenderTargetView* sRtv[8] = {}; ID3D11DepthStencilView* sDsv = 0; ctx->OMGetRenderTargets(8, sRtv, &sDsv);
    D3D11_VIEWPORT sVp[8]; UINT nv = 8; ctx->RSGetViewports(&nv, sVp);
    // ours
    int nx = g_aeCur ^ 1;
    ID3D11RenderTargetView* rt[2] = { g_aeStRtv[nx], g_aeOutRtv };
    OmSet(ctx, 2, rt, 0);
    D3D11_VIEWPORT vp = { 0, 0, 2, 1, 0, 1 };
    ctx->RSSetViewports(1, &vp);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    ctx->OMSetDepthStencilState(0, 0);
    ctx->RSSetState(0);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(g_aeVs, 0, 0);
    oPSSetShader(ctx, g_aePs, 0, 0);
    ctx->PSSetConstantBuffers(0, 1, &g_aeCb);
    ID3D11ShaderResourceView* in[3] = { g_sceneSrv, gameSrv, g_aeStSrv[g_aeCur] };
    ctx->PSSetShaderResources(0, 3, in);
    oDraw(ctx, 3, 0);
    ID3D11ShaderResourceView* none[3] = {};
    ctx->PSSetShaderResources(0, 3, none);
    // the game's put back
    UINT nr = 0; for (int k = 0; k < 8; ++k) if (sRtv[k]) nr = k + 1;
    OmSet(ctx, nr, sRtv, sDsv);
    ctx->RSSetViewports(nv, sVp);
    ctx->OMSetBlendState(sBs, sBf, sMask);
    ctx->OMSetDepthStencilState(sDs, sRef);
    ctx->RSSetState(sRs);
    ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop);
    ctx->VSSetShader(sVs, 0, 0); oPSSetShader(ctx, sPs, 0, 0);
    ctx->PSSetConstantBuffers(0, 1, &sCb);
    ctx->PSSetShaderResources(0, 3, sSrv);
    IUnknown* rel[] = { sVs, sPs, sIl, sCb, sSrv[0], sSrv[1], sSrv[2], sBs, sDs, sRs, sDsv };
    for (int k = 0; k < 11; ++k) if (rel[k]) rel[k]->Release();
    for (int k = 0; k < 8; ++k) if (sRtv[k]) sRtv[k]->Release();
    g_aeCur = nx;
    if (!g_aeStageFrame && g_frame % 30 == 0) { ctx->CopyResource(g_aeStage, g_aeSt[nx]); g_aeStageFrame = g_frame + 1; }
    ctx->CopySubresourceRegion(t, 0, 0, 0, 0, g_aeOut, 0, &box);   // (ours in; the game's not put back: ours never reads it)
    return true;
}
