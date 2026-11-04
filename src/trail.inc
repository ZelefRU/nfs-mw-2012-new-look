// ---------------------------------------------------------------- dev.37: tail-light trails (NewLook.hlsl: VS_Trail, PS_Trail)
// DroneCam 0.46 keeps where the player's two tail lights were (world, a point a frame) and how strongly they drew (the
// car's acceleration, nitro), and fades them by their age: DroneCam_GetTrail. Drawn in the air pass (after the game's
// transparents, before its post-processing: its bloom makes them glow) as two ribbons facing the eye, added to the
// scene; hidden behind what stands in front (the depth). Constants b9: (points, width, brightness, -), then the left
// light's points, then the right's.
typedef int(__cdecl* DcTrailFn)(float* out, int maxPts);
static ID3D11Buffer* g_trCb;
static ID3D11BlendState* g_trBlend;
static ID3D11RasterizerState* g_trRs;     // (dev.44: our own: no culling; the game's left in place culled the ribbons at times)
static ID3D11DepthStencilState* g_trDss;
static ID3D11Query* g_trQ[2];   // (dev.45, diagnostic: pipeline statistics and pixels written, around one draw)
static bool g_trQBusy;
static DWORD g_trQSaid;  // (dev.44: no depth test: the scene's depth is read in the shader)
static const int kTrMax = 256;
static float g_trData[4 + 16 * kTrMax];   // (dev.39: per point the two lights and the light's shape)
// dev.51: the car now (DroneCam's id; its own trail settings or the general ones): shown at the menu's trail heading; a
// change pulls DroneCam's settings again (the car's own)
static unsigned g_trCarId;
static char g_trCarName[48];
static bool g_trCarOwn, g_trCarChanged;
// dev.50: while the menu is on a trail setting, DroneCam shows a still streak behind the car (to fit the lights)
static void TrailPreviewTick(int idx, bool menu)
{
    typedef void(__cdecl* PvFn)(int);
    static PvFn fn;
    static bool tried;
    if (!tried) { tried = true; HMODULE m = GetModuleHandleA("version.dll"); if (m) fn = (PvFn)GetProcAddress(m, "DroneCam_TrailPreview"); }
    if (fn && menu && ((idx >= 397 && idx <= 410) || idx == H_DCTRAIL)) fn(1);
    typedef int(__cdecl* CarFn)(unsigned*, char*, int);
    static CarFn car;
    static bool triedC;
    static DWORD lastC;
    if (!triedC) { triedC = true; HMODULE m = GetModuleHandleA("version.dll"); if (m) car = (CarFn)GetProcAddress(m, "DroneCam_GetCar"); }
    if (car && GetTickCount() - lastC > 250) {
        lastC = GetTickCount();
        unsigned id = 0; char nm[48];
        bool own = car(&id, nm, sizeof(nm)) != 0;
        if (id != g_trCarId || own != g_trCarOwn || strcmp(nm, g_trCarName)) {
            bool newCar = id != g_trCarId;
            g_trCarId = id; g_trCarOwn = own; strcpy(g_trCarName, nm);
            if (newCar) { DcPull(); Log("trails: the car %08X%s%s (%s settings)", id, nm[0] ? " " : "", nm, own ? "its own" : "the general"); }
            g_trCarChanged = true;
        }
    }
}

static void TrailDraw(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth)
{
    static DcTrailFn get;
    static bool tried;
    if (!tried) { tried = true; HMODULE m = GetModuleHandleA("version.dll"); if (m) get = (DcTrailFn)GetProcAddress(m, "DroneCam_GetTrail"); }
    if (!get || !g_vsTrail || !g_psTrail || g_camFrame[cur] != g_frame + 1) return;
    if (g_trQBusy) {   // (dev.45: the last diagnostic draw's counts, when the GPU has them)
        D3D11_QUERY_DATA_PIPELINE_STATISTICS ps; UINT64 px = 0;
        if (ctx->GetData(g_trQ[0], &ps, sizeof(ps), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK && ctx->GetData(g_trQ[1], &px, sizeof(px), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK) {
            g_trQBusy = false;
            Log("trails: the GPU: vertices %llu, triangles in %llu, after clipping %llu, pixel shader runs %llu, pixels written %llu",
                ps.VSInvocations, ps.CInvocations, ps.CPrimitives, ps.PSInvocations, px);
        }
    }
    int n = get(g_trData, kTrMax);
    static bool dbg;
    {   // (dev.48: the debug look, from scripts\NewLook_debug.ini [Debug] Trail=1, read every 2 s)
        static DWORD read;
        if (!read || GetTickCount() - read > 2000) {
            read = GetTickCount();
            char p[MAX_PATH];
            sprintf(p, "%sNewLook_debug.ini", g_dir);
            bool was = dbg;
            dbg = GetPrivateProfileIntA("Debug", "Trail", 0, p) != 0;
            if (dbg != was) Log("trails: the debug look %s", dbg ? "on (magenta streaks, a green square at the top)" : "off");
        }
    }
    float most = 0;
    for (int i = 0; i < n; ++i) if (g_trData[4 + 16 * i + 3] > most) most = g_trData[4 + 16 * i + 3];
    {   // (dev.42: what it draws, while there is something: for "no streaks" reports)
        static DWORD said;
        if (most > 0.002f && GetTickCount() - said > 2000) {
            said = GetTickCount();
            Log("trails: %d points, strongest %.2f, brightness %.1f, lights a side %.0f, first at %.1f %.1f %.1f", n, most, g_trData[2], g_trData[1],
                g_trData[4], g_trData[5], g_trData[6]);
            if (g_camKnown) {   // (dev.43: where the first point falls on the screen, as RfClip does it)
                const float* A = g_cam[0]; const float* B = g_cam[1]; const float* C = g_cam[2]; const float* P = g_cam[3];
                float rel[3] = { g_trData[4] - P[0], g_trData[5] - P[1], g_trData[6] - P[2] }, nr[3] = { -rel[0], -rel[1], -rel[2] };
                auto cr = [](const float* x, const float* y, float* o) { o[0] = x[1] * y[2] - x[2] * y[1]; o[1] = x[2] * y[0] - x[0] * y[2]; o[2] = x[0] * y[1] - x[1] * y[0]; };
                auto dt = [](const float* x, const float* y) { return x[0] * y[0] + x[1] * y[1] + x[2] * y[2]; };
                float c12[3], bb[3] = { -A[0], -A[1], -A[2] }, c2[3];
                cr(C, nr, c12); cr(bb, nr, c2);
                float det = dt(B, c12);
                float u = fabsf(det) > 1e-12f ? dt(bb, c12) / det : -9, v = fabsf(det) > 1e-12f ? dt(B, c2) / det : -9;
                float t1[4] = { A[0] + 0.5f * B[0] + 0.5f * C[0], A[1] + 0.5f * B[1] + 0.5f * C[1], A[2] + 0.5f * B[2] + 0.5f * C[2], A[3] + 0.5f * B[3] + 0.5f * C[3] };
                float tl = sqrtf(dt(t1, t1)), sg = t1[3] > 0.5f ? -1.0f : 1.0f;
                float w = tl > 0 ? sg * dt(rel, t1) / tl : 0;
                Log("trails: the camera at %.1f %.1f %.1f, the first point %.1f m away: screen %.2f %.2f, in front %.2f m", P[0], P[1], P[2],
                    sqrtf(dt(rel, rel)), u, v, w);
            }
        }
    }
    if (!dbg && (n < 2 || g_trData[2] <= 0.0f || most <= 0.002f)) return;
    {   // (dev.51: the streaks' start on the car as drawn this frame (its world matrix from its draw): DroneCam's is the
        // game's own state, ahead of the drawn car at speed: the start went into the car, seen through its glass)
        typedef void(__cdecl* LayFn)(float*);
        static LayFn lay;
        static bool triedL;
        if (!triedL) { triedL = true; HMODULE m = GetModuleHandleA("version.dll"); if (m) lay = (LayFn)GetProcAddress(m, "DroneCam_GetTrailLayout"); }
        unsigned age = g_playerSeen ? g_frame + 1 - g_playerSeen : 99;
        if (lay && n >= 2 && age <= 3) {
            float L3[3]; lay(L3);
            float ax[3][3];
            for (int r = 0; r < 3; ++r) {
                float l = sqrtf(g_playerMat[r * 4] * g_playerMat[r * 4] + g_playerMat[r * 4 + 1] * g_playerMat[r * 4 + 1] + g_playerMat[r * 4 + 2] * g_playerMat[r * 4 + 2]);
                for (int j = 0; j < 3; ++j) ax[r][j] = l > 1e-5f ? g_playerMat[r * 4 + j] / l : 0.0f;
            }
            float* p0 = g_trData + 4; float* p1 = g_trData + 4 + 16;
            float mv[3] = { p0[0] - p1[0], p0[1] - p1[1], p0[2] - p1[2] };
            float sg = ax[2][0] * mv[0] + ax[2][1] * mv[1] + ax[2][2] * mv[2] < 0 ? -1.0f : 1.0f;   // (moving back: as DroneCam: its nose the motion)
            float mid[3], l0[3], r0[3], d2 = 0, pos[3];
            for (int j = 0; j < 3; ++j) {   // (dev.52: the drawn car a frame or more ago: moved on by its own speed to now)
                pos[j] = g_playerMat[12 + j];
                if (age > 0 && g_playerSeenOld && g_playerSeen > g_playerSeenOld)
                    pos[j] += (g_playerMat[12 + j] - g_playerMatOld[12 + j]) / (float)(g_playerSeen - g_playerSeenOld) * (float)age;
            }
            for (int j = 0; j < 3; ++j) {
                mid[j] = pos[j] - sg * ax[2][j] * L3[0] + ax[1][j] * L3[2];
                l0[j] = mid[j] - sg * ax[0][j] * L3[1]; r0[j] = mid[j] + sg * ax[0][j] * L3[1];
                d2 += (l0[j] - p0[j]) * (l0[j] - p0[j]);
            }
            // (dev.52: up to 10 m apart (the game's state runs ~4 m ahead at 250 km/h); 3 m let it drop back to DroneCam's,
            // in the car, now and then: jerks)
            int dropped = 0;
            if (d2 < 100.0f) {
                for (int j = 0; j < 3; ++j) { p0[j] = l0[j]; p0[4 + j] = r0[j]; }
                // (dev.52: the points ahead of the drawn lights (recorded from the game's state, which runs ahead of the
                // drawing): in the car: left out)
                float fw[3] = { sg * ax[2][0], sg * ax[2][1], sg * ax[2][2] };
                int k = 1;
                while (k < n - 1) {
                    const float* pk = g_trData + 4 + 16 * k;
                    if ((pk[0] - l0[0]) * fw[0] + (pk[1] - l0[1]) * fw[1] + (pk[2] - l0[2]) * fw[2] < -0.05f) break;
                    ++k;
                }
                if (k > 1) {
                    dropped = k - 1;
                    memmove(g_trData + 4 + 16, g_trData + 4 + 16 * k, sizeof(float) * 16 * (n - k));
                    n -= dropped;
                    g_trData[0] = (float)n;
                }
            }
            { static DWORD said; if (GetTickCount() - said > 5000) { said = GetTickCount(); Log("trails: the start on the drawn car: %.2f m from DroneCam's (%s), %d points ahead of it left out, the drawn car %u frames old", sqrtf(d2), d2 < 100.0f ? "used" : "too far: not used", dropped, age); } }
        }
    }
    if (dbg) { g_trData[0] = (float)(n < 2 ? 0 : n); g_trData[1] += 10.0f; }
    if (!g_trCb) {
        D3D11_BUFFER_DESC d = {};
        d.ByteWidth = sizeof(g_trData); d.Usage = D3D11_USAGE_DYNAMIC; d.BindFlags = D3D11_BIND_CONSTANT_BUFFER; d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(g_dev->CreateBuffer(&d, 0, &g_trCb))) { g_trCb = 0; return; }
    }
    if (!g_trBlend) {
        D3D11_BLEND_DESC bd = {};
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO; bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = 7;
        if (FAILED(g_dev->CreateBlendState(&bd, &g_trBlend))) { g_trBlend = 0; return; }
    }
    if (!g_trRs) {
        D3D11_RASTERIZER_DESC rd = {};
        rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = FALSE;
        if (FAILED(g_dev->CreateRasterizerState(&rd, &g_trRs))) { g_trRs = 0; return; }
    }
    if (!g_trDss) {
        D3D11_DEPTH_STENCIL_DESC dd = {};
        dd.DepthEnable = FALSE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; dd.DepthFunc = D3D11_COMPARISON_ALWAYS;
        if (FAILED(g_dev->CreateDepthStencilState(&dd, &g_trDss))) { g_trDss = 0; return; }
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_trCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, g_trData, sizeof(g_trData));
    ctx->Unmap(g_trCb, 0);
    // save, ours, draw, back
    ID3D11Buffer* sVcb[2] = {}; ctx->VSGetConstantBuffers(5, 1, &sVcb[0]); ctx->VSGetConstantBuffers(9, 1, &sVcb[1]);
    // (dev.49: the pixel shader's too: it reads the brightness (b9) and the target's size (b5); only the vertex shader's
    // were set: the pixel shader read whatever the game had there, mostly nothing: a brightness of 0, no streaks)
    ID3D11Buffer* sPcb[2] = {}; ctx->PSGetConstantBuffers(5, 1, &sPcb[0]); ctx->PSGetConstantBuffers(9, 1, &sPcb[1]);
    ID3D11ShaderResourceView* sVsrv[2] = {}; ctx->VSGetShaderResources(79, 1, &sVsrv[0]); ctx->VSGetShaderResources(17, 1, &sVsrv[1]);
    ID3D11ShaderResourceView* sPsrv[2] = {}; ctx->PSGetShaderResources(79, 1, &sPsrv[0]); ctx->PSGetShaderResources(17, 1, &sPsrv[1]);
    ID3D11SamplerState* sSm = 0; ctx->PSGetSamplers(11, 1, &sSm);
    ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
    ID3D11VertexShader* sVs = 0; ctx->VSGetShader(&sVs, 0, 0);
    ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
    D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
    ID3D11RasterizerState* sRs = 0; ctx->RSGetState(&sRs);
    ID3D11DepthStencilState* sDs = 0; UINT sRef = 0; ctx->OMGetDepthStencilState(&sDs, &sRef);
    ctx->RSSetState(g_trRs);
    ctx->OMSetDepthStencilState(g_trDss, 0);
    ctx->VSSetConstantBuffers(5, 1, &g_cb);
    ctx->VSSetConstantBuffers(9, 1, &g_trCb);
    ctx->PSSetConstantBuffers(5, 1, &g_cb);
    ctx->PSSetConstantBuffers(9, 1, &g_trCb);
    ctx->VSSetShaderResources(79, 1, &g_camRec[cur].srv);
    ctx->VSSetShaderResources(17, 1, &depth);
    ctx->PSSetShaderResources(79, 1, &g_camRec[cur].srv);
    ctx->PSSetShaderResources(17, 1, &depth);
    ctx->PSSetSamplers(11, 1, &g_sPoint);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->OMSetBlendState(g_trBlend, 0, 0xffffffff);
    SplitSave ss;
    SplitBegin(ctx, ss, false);
    ctx->VSSetShader(g_vsTrail, 0, 0);
    oPSSetShader(ctx, g_psTrail, 0, 0);
    bool qNow = false;
    if (most > 0.3f && !g_trQBusy && GetTickCount() - g_trQSaid > 2000) {
        if (!g_trQ[0]) {
            D3D11_QUERY_DESC qd = {}; qd.Query = D3D11_QUERY_PIPELINE_STATISTICS; g_dev->CreateQuery(&qd, &g_trQ[0]);
            qd.Query = D3D11_QUERY_OCCLUSION; g_dev->CreateQuery(&qd, &g_trQ[1]);
        }
        if (g_trQ[0] && g_trQ[1]) {
            qNow = true;
            ctx->Begin(g_trQ[0]); ctx->Begin(g_trQ[1]);
            ID3D11RenderTargetView* rtv = 0; ID3D11DepthStencilView* dsv = 0; ctx->OMGetRenderTargets(1, &rtv, &dsv);
            D3D11_VIEWPORT vp = {}; UINT nv = 1; ctx->RSGetViewports(&nv, &vp);
            UINT rw = 0, rh = 0, rf = 0, vf = 0;
            if (rtv) { D3D11_RENDER_TARGET_VIEW_DESC vd; rtv->GetDesc(&vd); vf = vd.Format; }
            if (rtv) {
                ID3D11Resource* r = 0; rtv->GetResource(&r);
                ID3D11Texture2D* t = 0;
                if (r && SUCCEEDED(r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t))) { D3D11_TEXTURE2D_DESC td; t->GetDesc(&td); rw = td.Width; rh = td.Height; rf = td.Format; t->Release(); }
                if (r) r->Release();
            }
            Log("trails: drawing into %ux%u fmt %u view fmt %u (target %p, depth view %p), viewport %.0f x %.0f, split %d, view %d", rw, rh, rf, vf, rtv, dsv, vp.Width, vp.Height, ss.on ? 1 : 0, g_view);
            if (rtv) rtv->Release();
            if (dsv) dsv->Release();
        }
    }
    oDrawInstanced(ctx, 4, 8 * (kTrMax - 1) + (dbg ? 1 : 0), 0, 0);
    if (qNow) { ctx->End(g_trQ[0]); ctx->End(g_trQ[1]); g_trQBusy = true; g_trQSaid = GetTickCount(); }   // (dev.39: each light flat across and upright; dev.41: up to 2 lights a side)
    SplitEnd(ctx, ss);
    ctx->RSSetState(sRs); ctx->OMSetDepthStencilState(sDs, sRef);
    ctx->VSSetConstantBuffers(5, 1, &sVcb[0]); ctx->VSSetConstantBuffers(9, 1, &sVcb[1]);
    ctx->PSSetConstantBuffers(5, 1, &sPcb[0]); ctx->PSSetConstantBuffers(9, 1, &sPcb[1]);
    ctx->VSSetShaderResources(79, 1, &sVsrv[0]); ctx->VSSetShaderResources(17, 1, &sVsrv[1]);
    ctx->PSSetShaderResources(79, 1, &sPsrv[0]); ctx->PSSetShaderResources(17, 1, &sPsrv[1]);
    ctx->PSSetSamplers(11, 1, &sSm);
    ctx->OMSetBlendState(sBl, sBf, sBm);
    ctx->VSSetShader(sVs, 0, 0); ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop);
    IUnknown* rel[] = { sVcb[0], sVcb[1], sPcb[0], sPcb[1], sVsrv[0], sVsrv[1], sPsrv[0], sPsrv[1], sSm, sBl, sVs, sIl, sRs, sDs };
    for (int i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); ++i) if (rel[i]) rel[i]->Release();
}
