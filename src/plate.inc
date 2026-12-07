// ---------------------------------------------------------------- dev.58: the nitro plate (NewLook.hlsl: VS_Plate, PS_Plate)
// DroneCam 0.62 reads the game's nitro (DroneCam_GetNitro: what is left 0..100, burning or not, the key) and the car's
// frame and velocity. Here: a plate hung off the car's rear corner while the nitro is pressed (and NitroPlateHold s
// after), on a spring: it lags as the car speeds up, brakes or bumps (the car's acceleration on it), and swings back.
// Drawn in the air pass after the smoke, over everything, facing the eye. Constants b11 (PlateCB).
typedef int(__cdecl* DcNitroFn)(float* out18);
static ID3D11Buffer* g_plCb;
static ID3D11BlendState* g_plBlend;
static ID3D11RasterizerState* g_plRs;
static ID3D11DepthStencilState* g_plDss;
static LARGE_INTEGER g_plLast;
static float g_plTrail;   // (dev.58e: the level a moment ago: falls at most 12 % a second)
static float g_plVis, g_plHold, g_plAmt, g_plOff[3], g_plVel[3], g_plAcc[3], g_plCarV[3], g_plT;
static bool g_plCarVOk;

static void PlateDraw(ID3D11DeviceContext* ctx, int cur)
{
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    float dt = g_plLast.QuadPart && g_qpf.QuadPart ? (float)((now.QuadPart - g_plLast.QuadPart) / (double)g_qpf.QuadPart) : 0.0f;
    g_plLast = now;
    if (dt > 0.1f) dt = 0.1f;
    if (g_p[416].v < 0.5f || !g_vsPlate || !g_psPlate) { g_plVis = 0; return; }
    static DcNitroFn get;
    static bool tried;
    if (!tried) { tried = true; HMODULE m = GetModuleHandleA("version.dll"); if (m) get = (DcNitroFn)GetProcAddress(m, "DroneCam_GetNitro"); Log("nitro plate: DroneCam_GetNitro %s", get ? "found" : "not found (DroneCam 0.62 needed)"); }
    float o[18];
    bool car = get && get(o);
    // shown while pressed or burning, then NitroPlateHold s; in and out over 0.25 s
    bool want = car && o[0] >= 0.0f && (o[1] > 0.5f || o[2] > 0.5f);
    if (want) g_plHold = g_p[419].v; else g_plHold -= dt;
    bool on = car && o[0] >= 0.0f && (want || g_plHold > 0.0f);
    g_plVis = on ? (g_plVis + dt / 0.25f > 1 ? 1 : g_plVis + dt / 0.25f) : (g_plVis - dt / 0.25f < 0 ? 0 : g_plVis - dt / 0.25f);
    g_plT += dt; if (g_plT > 1000.0f) g_plT -= 1000.0f;
    if (!car) { g_plCarVOk = false; return; }
    float amt = o[0] / 100.0f;
    g_plAmt = g_plVis <= 0.0f ? amt : g_plAmt + (amt - g_plAmt) * (1.0f - expf(-dt * 12.0f));
    g_plTrail = g_plVis <= 0.0f || g_plAmt > g_plTrail ? g_plAmt : g_plTrail - dt * 0.12f;
    if (g_plTrail < g_plAmt) g_plTrail = g_plAmt;
    if (g_plTrail > g_plAmt + 0.15f) g_plTrail = g_plAmt + 0.15f;
    // the car's acceleration (its velocity's change, smoothed 0.08 s)
    float* v = o + 15;
    if (g_plCarVOk && dt > 0.0f) {
        float k = 1.0f - expf(-dt / 0.08f);
        for (int j = 0; j < 3; ++j) { float a = (v[j] - g_plCarV[j]) / dt; if (a > 60) a = 60; if (a < -60) a = -60; g_plAcc[j] += (a - g_plAcc[j]) * k; }
    }
    for (int j = 0; j < 3; ++j) g_plCarV[j] = v[j];
    g_plCarVOk = true;
    if (g_plVis <= 0.0f) { for (int j = 0; j < 3; ++j) g_plOff[j] = g_plVel[j] = 0; return; }
    // the spring: its swing from where it hangs, pushed by the car's acceleration (backward as it speeds up)
    if (dt > 0.0f) {
        float sw = g_p[420].v, K = 40.0f, D = 2.0f * 0.35f * sqrtf(K);
        for (int j = 0; j < 3; ++j) {
            g_plVel[j] += (-K * g_plOff[j] - D * g_plVel[j] - g_plAcc[j] * sw) * dt;
            g_plOff[j] += g_plVel[j] * dt;
        }
        float l = sqrtf(g_plOff[0] * g_plOff[0] + g_plOff[1] * g_plOff[1] + g_plOff[2] * g_plOff[2]), mx = 0.6f * g_p[417].v;
        if (l > mx) for (int j = 0; j < 3; ++j) { g_plOff[j] *= mx / l; g_plVel[j] *= 0.5f; }
    }
    if (g_camFrame[cur] != g_frame + 1 || !g_camKnown) return;
    // the car as drawn (its state runs ahead at speed: as the trails' start, trail.inc), its axes DroneCam's
    float pos[3] = { o[3], o[4], o[5] };
    unsigned age = g_playerSeen ? g_frame + 1 - g_playerSeen : 99;
    if (age <= 3) {
        float dp[3], d2 = 0;
        for (int j = 0; j < 3; ++j) {
            dp[j] = g_playerMat[12 + j];
            if (age > 0 && g_playerSeenOld && g_playerSeen > g_playerSeenOld)
                dp[j] += (g_playerMat[12 + j] - g_playerMatOld[12 + j]) / (float)(g_playerSeen - g_playerSeenOld) * (float)age;
            d2 += (dp[j] - pos[j]) * (dp[j] - pos[j]);
        }
        if (d2 < 100.0f) for (int j = 0; j < 3; ++j) pos[j] = dp[j];
    }
    const float *R = o + 6, *U = o + 9, *F = o + 12;
    // (dev.58c: a strip by the car's left side at its rear: (DroneCam's right points to the car's left here: the first plate hung left) its foot near the bumper's height, its height 1 m, 7 cm wide)
    float s = g_p[417].v, foot[3];
    // (dev.58d: further out (it stuck to the car in turns, the user): 1.45 m off the middle, and its swing toward the car
    // held to 10 cm)
    float off[3] = { g_plOff[0], g_plOff[1], g_plOff[2] };
    float inw = off[0] * R[0] + off[1] * R[1] + off[2] * R[2];
    if (inw < -0.1f) for (int j = 0; j < 3; ++j) off[j] -= R[j] * (inw + 0.1f);
    for (int j = 0; j < 3; ++j) foot[j] = pos[j] + R[j] * 1.45f - F[j] * 1.55f + U[j] * 0.5f + off[j];
    float data[20] = { g_plVis, g_plAmt, o[1], g_plT,
                       foot[0], foot[1], foot[2], 0.5f * s,   // (dev.58e: 35 % shorter, half as thin; dev.58f: 0.5 m, 3 cm)
                       R[0], R[1], R[2], 0.018f * s,   // (dev.58g: thinner: 1.8 cm)
                       U[0], U[1], U[2], g_p[418].v,
                       g_plTrail, g_p[421].v, g_p[422].v, 0 };   // (dev.58h: the colours' hue turn, saturation)
    if (!g_plCb) {
        D3D11_BUFFER_DESC d = {};
        d.ByteWidth = sizeof(data); d.Usage = D3D11_USAGE_DYNAMIC; d.BindFlags = D3D11_BIND_CONSTANT_BUFFER; d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(NlBuf(__FILE__, __LINE__, &d, 0, &g_plCb))) { g_plCb = 0; return; }
    }
    if (!g_plBlend) {
        D3D11_BLEND_DESC bd = {};
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA; bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO; bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = 7;
        if (FAILED(g_dev->CreateBlendState(&bd, &g_plBlend))) { g_plBlend = 0; return; }
    }
    if (!g_plRs) {
        D3D11_RASTERIZER_DESC rd = { D3D11_FILL_SOLID, D3D11_CULL_NONE, FALSE, 0, 0.0f, 0.0f, TRUE, FALSE, FALSE, FALSE };
        if (FAILED(g_dev->CreateRasterizerState(&rd, &g_plRs))) { g_plRs = 0; return; }
    }
    if (!g_plDss) {
        D3D11_DEPTH_STENCIL_DESC dd = {};
        dd.DepthEnable = FALSE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; dd.DepthFunc = D3D11_COMPARISON_ALWAYS;
        if (FAILED(g_dev->CreateDepthStencilState(&dd, &g_plDss))) { g_plDss = 0; return; }
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_plCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, data, sizeof(data));
    ctx->Unmap(g_plCb, 0);
    { static DWORD said; if (GetTickCount() - said > 5000) { said = GetTickCount(); Log("nitro plate: shown %.2f, nitro %.0f, state %.0f, swing %.2f m", g_plVis, o[0], o[1], sqrtf(g_plOff[0] * g_plOff[0] + g_plOff[1] * g_plOff[1] + g_plOff[2] * g_plOff[2])); } }
    // save, ours, draw, back
    ID3D11Buffer* sVcb = 0; ctx->VSGetConstantBuffers(11, 1, &sVcb);
    ID3D11Buffer* sPcb = 0; ctx->PSGetConstantBuffers(11, 1, &sPcb);
    ID3D11ShaderResourceView* sVsrv = 0; ctx->VSGetShaderResources(79, 1, &sVsrv);
    ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
    ID3D11VertexShader* sVs = 0; ctx->VSGetShader(&sVs, 0, 0);
    ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
    D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
    ID3D11RasterizerState* sRs = 0; ctx->RSGetState(&sRs);
    ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
    ctx->VSSetConstantBuffers(11, 1, &g_plCb); ctx->PSSetConstantBuffers(11, 1, &g_plCb);
    ctx->VSSetShaderResources(79, 1, &g_camRec[cur].srv);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->OMSetBlendState(g_plBlend, 0, 0xffffffff);
    ctx->RSSetState(g_plRs);
    ctx->OMSetDepthStencilState(g_plDss, 0);
    SplitSave ss;
    SplitBegin(ctx, ss, false);
    ctx->VSSetShader(g_vsPlate, 0, 0);
    oPSSetShader(ctx, g_psPlate, 0, 0);
    oDrawInstanced(ctx, 4, 49, 0, 0);   // (dev.58h: + the burst round the bead)   // (dev.58c: the strip in 48 pieces)
    SplitEnd(ctx, ss);
    ctx->RSSetState(sRs); ctx->OMSetDepthStencilState(sDs, sRef);
    ctx->VSSetConstantBuffers(11, 1, &sVcb); ctx->PSSetConstantBuffers(11, 1, &sPcb);
    ctx->VSSetShaderResources(79, 1, &sVsrv);
    ctx->OMSetBlendState(sBl, sBf, sBm);
    ctx->VSSetShader(sVs, 0, 0); ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop);
    IUnknown* rel[] = { sVcb, sPcb, sVsrv, sBl, sVs, sIl, sRs, sDs };
    for (int i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); ++i) if (rel[i]) rel[i]->Release();
}
