// ---------------------------------------------------------------- dev.54: tyre smoke (NewLook.hlsl: VS_Smoke, PS_Smoke)
// DroneCam 0.61 says where the rear wheels touch the road and how much they smoke (a burnout, a drift: DroneCam_GetSmoke).
// Here: puffs born there, carried a little with the car, slowed by the air, rising, growing and thinning over SmokeLife
// seconds (simulated on the CPU, a frame at a time), sorted far to near, drawn in the air pass (after the trails) as
// round soft puffs facing the eye: their density by a noise (a puff's own), lit by our sun (a ball's light: brighter on
// the sun's side, darker inside), the sky and the scene round them; soft against what stands behind (the depth) and near
// the eye. Blended dest x (1 - a) + c. Constants b10: (puffs, -, -, -), then 2 a puff: (place, radius), (alpha, seed, age / life, -).
typedef int(__cdecl* DcSmokeFn)(float* out12);
struct Puff { float p[3], v[3], age, life, s0, seed, a0, ground; };
static const int kSmMax = 1000;   // (dev.55: more, thinner puffs: a cloud, not balls)
static Puff g_sm[kSmMax];
static int g_smN;
static float g_smAcc[2];
static unsigned g_smRnd = 12345;
static ID3D11Buffer* g_smCb;
static ID3D11BlendState* g_smBlend;
static ID3D11BlendState* g_smBlendHalf;   // (dev.57b: into the half-size target: its alpha too (the cover), or nothing was laid over)
static HalfRT g_smRT; static UINT g_smRtW, g_smRtH;   // (dev.57: the smoke drawn at half size, then laid over the scene)
static float g_smData[4 + 8 * kSmMax];
static LARGE_INTEGER g_smLast;
static float SmRand() { g_smRnd = g_smRnd * 1664525u + 1013904223u; return (g_smRnd >> 8) * (1.0f / 16777216.0f); }

static void SmokeSim(float dt)
{
    static DcSmokeFn get;
    static bool tried;
    if (!tried) { tried = true; HMODULE m = GetModuleHandleA("version.dll"); if (m) get = (DcSmokeFn)GetProcAddress(m, "DroneCam_GetSmoke"); }
    float amount = g_p[412].v, size = g_p[413].v, life = g_p[414].v;
    float w[12];
    if (get && get(w)) {
        for (int k = 0; k < 2; ++k) {
            float e = w[4 * k + 3];
            if (e <= 0.01f) { g_smAcc[k] = 0; continue; }
            g_smAcc[k] += e * 65.0f * amount * dt;   // (dev.57: 90: too thick, the user)
            while (g_smAcc[k] >= 1.0f) {
                g_smAcc[k] -= 1.0f;
                int i = g_smN < kSmMax ? g_smN++ : -1;
                if (i < 0) {   // (full: the oldest by its share of its life goes)
                    float most = -1;
                    for (int j = 0; j < kSmMax; ++j) { float f = g_sm[j].age / g_sm[j].life; if (f > most) { most = f; i = j; } }
                }
                Puff& q = g_sm[i];
                // (dev.55: low and spreading along the ground: thrown out to the sides and back, hardly up)
                q.p[0] = w[4 * k] + (SmRand() - 0.5f) * 0.3f; q.p[1] = w[4 * k + 1] + 0.1f + SmRand() * 0.15f; q.p[2] = w[4 * k + 2] + (SmRand() - 0.5f) * 0.3f;
                q.ground = w[4 * k + 1];
                float an = SmRand() * 6.2832f, sp = 1.0f + 2.2f * SmRand();
                q.v[0] = w[8] * 0.2f + cosf(an) * sp;
                q.v[1] = 0.05f + SmRand() * 0.25f;
                q.v[2] = w[10] * 0.2f + sinf(an) * sp;
                q.age = SmRand() * dt; q.life = life * (0.7f + 0.6f * SmRand());
                q.s0 = (0.55f + 0.3f * SmRand()) * size; q.seed = SmRand();   // (dev.56: born bigger: no small balls flying out)
                q.a0 = 0.07f + 0.13f * (e > 1.0f ? 1.0f : e);
            }
        }
    }
    // (dev.55: the air's own motion is the wind (weather.inc, the same the trees, grass, leaves, snow and rain take): a
    // puff slows to it, not to rest; a little rise, a little stir; it stays over the ground it was born on)
    float drag = expf(-dt * 1.0f);
    float wv[3] = { g_wind[0], 0.0f, g_wind[2] };
    for (int i = 0; i < g_smN; ) {
        Puff& q = g_sm[i];
        q.age += dt;
        if (q.age >= q.life) { g_sm[i] = g_sm[--g_smN]; continue; }
        float f = q.age / q.life;
        for (int j = 0; j < 3; ++j) q.v[j] = wv[j] + (q.v[j] - wv[j]) * drag + (SmRand() - 0.5f) * dt * 1.5f;
        q.v[1] += dt * 0.12f * (1.0f - f);
        for (int j = 0; j < 3; ++j) q.p[j] += q.v[j] * dt;
        float r = q.s0 + g_p[413].v * (0.4f + 1.3f * sqrtf(q.age));
        float low = q.ground + r * 0.3f;
        if (q.p[1] < low) { q.p[1] = low; if (q.v[1] < 0) q.v[1] = 0; }
        ++i;
    }
}

static void SmokeDraw(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth)
{
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    float dt = g_smLast.QuadPart && g_qpf.QuadPart ? (float)((now.QuadPart - g_smLast.QuadPart) / (double)g_qpf.QuadPart) : 0.0f;
    g_smLast = now;
    if (dt > 0.1f) dt = 0.1f;
    if (g_p[411].v < 0.5f) { g_smN = 0; return; }
    if (dt > 0.0f) SmokeSim(dt);
    {
        static DWORD said; static int most;
        if (g_smN > most) most = g_smN;
        if (most && GetTickCount() - said > 5000) { said = GetTickCount(); Log("smoke: up to %d puffs (of %d) the last 5 s", most, kSmMax); most = 0; }
    }
    if (!g_smN || !g_vsSmoke || !g_psSmoke || g_camFrame[cur] != g_frame + 1 || !g_camKnown) return;
    // far to near
    const float* E = g_cam[3];
    static int ord[kSmMax]; static float dist[kSmMax];
    for (int i = 0; i < g_smN; ++i) {
        float dx = g_sm[i].p[0] - E[0], dy = g_sm[i].p[1] - E[1], dz = g_sm[i].p[2] - E[2];
        dist[i] = dx * dx + dy * dy + dz * dz; ord[i] = i;
    }
    struct SortCtx { static int Cmp(const void* a, const void* b) { float x = dist[*(const int*)a], y = dist[*(const int*)b]; return x < y ? 1 : x > y ? -1 : 0; } };
    qsort(ord, g_smN, sizeof(int), SortCtx::Cmp);
    float size = g_p[413].v;
    for (int k = 0; k < g_smN; ++k) {
        const Puff& q = g_sm[ord[k]];
        float f = q.age / q.life;
        float r = q.s0 + size * (0.4f + 1.3f * sqrtf(q.age));
        float in = q.age < 0.4f ? q.age / 0.4f : 1.0f;
        float a = q.a0 * in * powf(1.0f - f, 1.5f);
        float* o = g_smData + 4 + 8 * k;
        o[0] = q.p[0]; o[1] = q.p[1]; o[2] = q.p[2]; o[3] = r;
        o[4] = a; o[5] = q.seed; o[6] = f; o[7] = 1;   // (o[7]: the target's pixel in full-size pixels: 2 at half size)
    }
    g_smData[0] = (float)g_smN; g_smData[1] = g_p[415].v; g_smData[2] = 0.6f; g_smData[3] = (float)((GetTickCount64() % 1000000) / 1000.0);   // (dev.56: time, s: the noise's drift)   // (dev.55: brightness; flat: its height x 0.6)
    if (!g_smCb) {
        D3D11_BUFFER_DESC d = {};
        d.ByteWidth = sizeof(g_smData); d.Usage = D3D11_USAGE_DYNAMIC; d.BindFlags = D3D11_BIND_CONSTANT_BUFFER; d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(g_dev->CreateBuffer(&d, 0, &g_smCb))) { g_smCb = 0; return; }
    }
    if (!g_smBlend) {
        D3D11_BLEND_DESC bd = {};
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA; bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO; bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = 7;
        if (FAILED(g_dev->CreateBlendState(&bd, &g_smBlend))) { g_smBlend = 0; return; }
    }
    if (!g_smBlendHalf) {
        D3D11_BLEND_DESC bd = {};
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA; bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = 15;
        if (FAILED(g_dev->CreateBlendState(&bd, &g_smBlendHalf))) g_smBlendHalf = 0;
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_smCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, g_smData, 16 + 32 * g_smN);
    ctx->Unmap(g_smCb, 0);
    // save, ours (the trails' states: no culling, no depth test), draw, back
    ID3D11Buffer* sVcb[2] = {}; ctx->VSGetConstantBuffers(5, 1, &sVcb[0]); ctx->VSGetConstantBuffers(10, 1, &sVcb[1]);
    ID3D11Buffer* sPcb = 0; ctx->PSGetConstantBuffers(5, 1, &sPcb);
    ID3D11ShaderResourceView* sVsrv = 0; ctx->VSGetShaderResources(79, 1, &sVsrv);
    // dev.56: our sun's shadow maps (PS b7, s15, t57..t66) as the leaves take them (season.inc), the rain map's tops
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
        ctx->PSSetSamplers(15, 1, &g_ssCmp);
        ctx->PSSetShaderResources(57, 10, v);
    }
    RainBind(ctx);
    ID3D11ShaderResourceView* sPsrv[5] = {}; ctx->PSGetShaderResources(79, 1, &sPsrv[0]); ctx->PSGetShaderResources(17, 1, &sPsrv[1]);
    ctx->PSGetShaderResources(67, 2, &sPsrv[2]); ctx->PSGetShaderResources(80, 1, &sPsrv[4]);
    ID3D11SamplerState* sSm[3] = {}; ctx->PSGetSamplers(11, 3, sSm);
    ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
    ID3D11VertexShader* sVs = 0; ctx->VSGetShader(&sVs, 0, 0);
    ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
    D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
    ID3D11RasterizerState* sRs = 0; ctx->RSGetState(&sRs);
    ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
    ctx->VSSetConstantBuffers(5, 1, &g_cb); ctx->VSSetConstantBuffers(10, 1, &g_smCb);
    ctx->PSSetConstantBuffers(5, 1, &g_cb);
    ctx->VSSetShaderResources(79, 1, &g_camRec[cur].srv);
    ctx->PSSetShaderResources(79, 1, &g_camRec[cur].srv);
    ctx->PSSetShaderResources(17, 1, &depth);
    ID3D11ShaderResourceView* sky[2] = { g_panoSrv[g_panoLast], g_probeSrv };
    ctx->PSSetShaderResources(67, 2, sky);
    ctx->PSSetShaderResources(80, 1, &g_hrt[6].srv);
    ID3D11SamplerState* smp[3] = { g_sPoint, g_sWrap, g_sText };
    ctx->PSSetSamplers(11, 3, smp);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->OMSetBlendState(g_smBlend, 0, 0xffffffff);
    if (g_trRs) ctx->RSSetState(g_trRs);
    if (g_trDss) ctx->OMSetDepthStencilState(g_trDss, 0);
    SplitSave ss;
    SplitBegin(ctx, ss, false);
    // dev.57: at half size (it was ~1 ms at 5120 x 1440, the user: heavy), then over the scene; the split view: as before
    D3D11_VIEWPORT vp; UINT nv = 1; ctx->RSGetViewports(&nv, &vp);
    ID3D11RenderTargetView* oRtv[8] = {}; ID3D11DepthStencilView* oDsv = 0;
    bool half = !ss.on && nv == 1 && g_vsSmokeUp && g_psSmokeUp && vp.Width > 16 && vp.Height > 16;
    UINT hw = (UINT)(vp.Width + 1) / 2, hh = (UINT)(vp.Height + 1) / 2;
    if (half && (!g_smRT.rtv || g_smRtW != hw || g_smRtH != hh)) {
        FreeRT(g_smRT); g_smRtW = g_smRtH = 0;
        if (MakeRT(g_smRT, hw, hh, DXGI_FORMAT_R16G16B16A16_FLOAT, false)) { g_smRtW = hw; g_smRtH = hh; Log("smoke: drawn at %ux%u", hw, hh); }
    }
    half = half && g_smRT.rtv && g_smBlendHalf;
    if (half) {
        for (int k = 0; k < g_smN; ++k) g_smData[4 + 8 * k + 7] = 2.0f;
        if (SUCCEEDED(ctx->Map(g_smCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, g_smData, 16 + 32 * g_smN); ctx->Unmap(g_smCb, 0); }
        ctx->OMGetRenderTargets(8, oRtv, &oDsv);
        float z[4] = {};
        ctx->ClearRenderTargetView(g_smRT.rtv, z);
        ctx->OMSetRenderTargets(1, &g_smRT.rtv, 0);
        D3D11_VIEWPORT hv = { 0, 0, (float)hw, (float)hh, 0, 1 };
        ctx->RSSetViewports(1, &hv);
        ctx->OMSetBlendState(g_smBlendHalf, 0, 0xffffffff);
    }
    ctx->VSSetShader(g_vsSmoke, 0, 0);
    oPSSetShader(ctx, g_psSmoke, 0, 0);
    oDrawInstanced(ctx, 4, g_smN, 0, 0);
    if (half) {
        ctx->OMSetRenderTargets(8, oRtv, oDsv);
        ctx->RSSetViewports(1, &vp);
        ctx->OMSetBlendState(g_smBlend, 0, 0xffffffff);
        ctx->PSSetShaderResources(80, 1, &g_smRT.srv);
        ctx->VSSetShader(g_vsSmokeUp, 0, 0);
        oPSSetShader(ctx, g_psSmokeUp, 0, 0);
        oDrawInstanced(ctx, 3, 1, 0, 0);
        ID3D11ShaderResourceView* no = 0; ctx->PSSetShaderResources(80, 1, &no);
        for (int k = 0; k < 8; ++k) if (oRtv[k]) oRtv[k]->Release();
        if (oDsv) oDsv->Release();
    }
    SplitEnd(ctx, ss);
    ctx->RSSetState(sRs); ctx->OMSetDepthStencilState(sDs, sRef);
    ctx->VSSetConstantBuffers(5, 1, &sVcb[0]); ctx->VSSetConstantBuffers(10, 1, &sVcb[1]);
    ctx->PSSetConstantBuffers(5, 1, &sPcb);
    ctx->VSSetShaderResources(79, 1, &sVsrv);
    ctx->PSSetShaderResources(79, 1, &sPsrv[0]); ctx->PSSetShaderResources(17, 1, &sPsrv[1]);
    ctx->PSSetShaderResources(67, 2, &sPsrv[2]); ctx->PSSetShaderResources(80, 1, &sPsrv[4]);
    ctx->PSSetSamplers(11, 3, sSm);
    ctx->PSSetConstantBuffers(7, 1, &sSsCb); if (sSsCb) sSsCb->Release();
    ctx->PSSetSamplers(15, 1, &sSsSm); if (sSsSm) sSsSm->Release();
    ctx->PSSetShaderResources(57, 10, sSs); for (int k = 0; k < 10; ++k) if (sSs[k]) sSs[k]->Release();
    ctx->OMSetBlendState(sBl, sBf, sBm);
    ctx->VSSetShader(sVs, 0, 0); ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop);
    IUnknown* rel[] = { sVcb[0], sVcb[1], sPcb, sVsrv, sPsrv[0], sPsrv[1], sPsrv[2], sPsrv[3], sPsrv[4], sSm[0], sSm[1], sSm[2], sBl, sVs, sIl, sRs, sDs };
    for (int i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); ++i) if (rel[i]) rel[i]->Release();
}
