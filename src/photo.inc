// ---------------------------------------------------------------- 2.2.0: the photo mode
// DroneCam's free camera (the ' key, DroneCam 1.1.0) is the photo camera: it zooms (Z / X), rolls (Q / T), follows the
// car (C), freezes or slows time (G, the , and . keys). DroneCam_GetPhoto says what it does. Here, while it is on:
// - a panel at the bottom middle of the screen with the values (zoom, FOV, the lens, roll, time, focus, aperture,
//   shutter) and the keys; V hides it for the shot;
// - the game's HUD hidden (every draw after the game's last post pass);
// - the motion blur of a camera following the car (the car sharp, the world streaked by its speed over the shutter:
//   9 / 0 slower / faster) and depth of field (focus [ / ] nearer / farther, \ on the car again; aperture - / =);
//   N, M switch them. Both on the finished picture before our grading (NewLook.hlsl: PS_PhotoBlur, PS_PhotoDof).
static bool Ru();
static bool Pressed(int vk, bool repeat);
struct DcPhoto { unsigned long tick; int active, frozen, follow; float fov, fovGame, roll, timeScale;
                 float carVel[3], carPos[3], camPos[3]; float smooth, camSpeed; };
static ID3D11Buffer* g_cbPhoto;
static DcPhoto g_ph;                 // a copy of DroneCam's this frame
static bool g_phOn;                  // the photo mode now
// (g_timeMul: newlook.cpp)   // 2.2.0-dev.537: the game's time against real time (DroneCam's camera: 0 stopped, its slow motion; 1 else): our smoke, spray, lens drops and shader clock
static bool g_cpHud;                 // 2.2.0-dev.516: DroneCam's crash replay (CrashMode 2) on: the game's crash frame and "CRASH" text left out
static unsigned g_phFinal;           // frame + 1 when the game's last post pass drew (what comes after: the HUD)
static bool MbPhoto(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11Resource* res, UINT mip, UINT W, UINT H);   // 2.2.0-dev.533 (mblur.inc)
static unsigned g_mbDone;            // 2.2.0-dev.529: frame + 1 of our motion blur (mblur.inc: the photo mode's too, in HDR)
static unsigned g_phDone;            // frame + 1 of our passes
static float g_phFocusNow;           // the focus used (m)
static bool g_phPanelHide;           // V
static ID3D11Texture2D* g_phTex;
static ID3D11ShaderResourceView* g_phSrv;
static const int kPhW = 1700, kPhH = 64;
static int g_phUsedW;

static const int P_PHOTO = 429;   // 429 depth of field, 430 aperture, 431 focus, 432 blur, 433 shutter, 434 streak, 435 HUD, 436 panel, 437 dof max

static void PhotoRead()
{
    typedef const DcPhoto* (__stdcall* GetFn)();
    static GetFn get; static bool tried;
    if (!tried) {
        tried = true;
        HMODULE m = GetModuleHandleA("version.dll");
        if (m) get = (GetFn)GetProcAddress(m, "DroneCam_GetPhoto");
        Log("photo mode: DroneCam_GetPhoto %s", get ? "found" : "not found (DroneCam 1.1.0 needed)");
    }
    static unsigned long lastTick; static DWORD lastChange;
    bool on = false;
    if (get) {
        __try {
            const DcPhoto* p = get();
            if (p) {
                g_ph = *p;
                DWORD now = GetTickCount();
                if (g_ph.tick != lastTick) { lastTick = g_ph.tick; lastChange = now; }
                on = g_ph.active && now - lastChange < 300 && g_p[P_PHOTO_ON].v > 0.5f;   // (the camera not updated: a menu over it: not the photo mode)
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { get = 0; }
    }
    // (2.2.0-dev.345: DroneCam's car for the player car's pick, rain.inc; with the photo mode's own setting off too)
    if (get && g_ph.active && GetTickCount() - lastChange < 300 && g_ph.carPos[0] == g_ph.carPos[0]) {
        for (int j = 0; j < 3; ++j) { g_dcCarP[j] = g_ph.carPos[j]; g_dcCarV[j] = g_ph.frozen || !(g_ph.carVel[j] == g_ph.carVel[j]) ? 0.0f : g_ph.carVel[j]; }
        g_dcCarAt = GetTickCount() | 1;
    }
    {   // (2.2.0-dev.516: DroneCam 1.1.1-dev.3, its own setting CrashPhotoHideHud)
        typedef int (__stdcall* CpFn)();
        static CpFn cp; static bool cpTried;
        if (!cpTried) { cpTried = true; HMODULE m = GetModuleHandleA("version.dll"); if (m) cp = (CpFn)GetProcAddress(m, "DroneCam_GetCrashPhoto"); }
        bool c = false;
        if (cp) { __try { c = cp() != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { cp = 0; } }
        if (c != g_cpHud) Log("crash replay: the game's crash frame %s", c ? "left out" : "back");
        g_cpHud = c;
    }
    if (on != g_phOn) { Log("photo mode %s", on ? "on" : "off"); if (on) g_phPanelHide = false; }
    g_phOn = on;
    {   // (2.2.0-dev.537: the game's time while DroneCam's camera holds it, its photo setting on or not)
        float m = 1.0f;
        if (get && g_ph.active && GetTickCount() - lastChange < 300) {
            m = g_ph.frozen ? 0.0f : g_ph.timeScale;
            if (!(m == m) || m < 0.0f) m = 0.0f;
            if (m < 0.001f) m = 0.0f;   // (DroneCam's "stopped" may run the game at 1e-4)
            if (m > 1.0f) m = 1.0f;
        }
        g_timeMul = m;
    }
}

// the vertical FOV (deg) from our camera record (the CPU's copy); 0: not known
static float PhotoVFov()
{
    if (!g_camKnown) return 0;
    float a[3], b[3];
    for (int k = 0; k < 3; ++k) { a[k] = g_cam[0][k] + g_cam[1][k] * 0.5f; b[k] = a[k] + g_cam[2][k]; }
    float la = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), lb = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    if (la < 1e-9f || lb < 1e-9f) return 0;
    float c = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb);
    c = c < -1 ? -1 : c > 1 ? 1 : c;
    return acosf(c) * 57.29578f;
}
static bool PhotoCarKnown() { return g_playerSeen && g_frame + 1 - g_playerSeen < 30; }
// the focus: set by hand, or the car's middle (its place + 0.6 m up; DroneCam's look-at point without it)
static float PhotoAutoFocus()
{
    const float* c = g_ph.camPos;
    float p[3];
    if (PhotoCarKnown()) { p[0] = g_playerMat[12]; p[1] = g_playerMat[13] + 0.6f; p[2] = g_playerMat[14]; }
    else { p[0] = g_ph.carPos[0]; p[1] = g_ph.carPos[1]; p[2] = g_ph.carPos[2]; }
    float d = sqrtf((p[0] - c[0]) * (p[0] - c[0]) + (p[1] - c[1]) * (p[1] - c[1]) + (p[2] - c[2]) * (p[2] - c[2]));
    return d > 0.3f && d < 5000 ? d : 10.0f;
}

// after a draw: the HUD's draws (after the game's last post pass) left out in the photo mode
// (dev.4: only the blended ones: the HUD is drawn blended; the frame's own copy to the screen after the last post pass
// is not, and leaving it out froze the screen: the old picture kept, the menu leaving trails)
static bool PhotoHudSkip(ID3D11DeviceContext* ctx)
{
    if (!(((g_phOn && g_p[P_PHOTO + 6].v > 0.5f) || g_cpHud) && g_userOn && g_phFinal == g_frame + 1 && Immediate(ctx))) return false;
    ID3D11BlendState* bs = 0; FLOAT bf[4]; UINT bm;
    ctx->OMGetBlendState(&bs, bf, &bm);
    if (!bs) return false;
    D3D11_BLEND_DESC d;
    bs->GetDesc(&d);
    bs->Release();
    return d.RenderTarget[0].BlendEnable != 0;
}

static float StepList(const float* v, int n, float cur, int dir)   // the next value of a list up or down
{
    int i = 0;
    for (int k = 0; k < n; ++k) if (fabsf(v[k] - cur) < fabsf(v[i] - cur)) i = k;
    i += dir;
    return v[i < 0 ? 0 : i >= n ? n - 1 : i];
}
// the keys (only in the photo mode)
static bool PhotoKeys()
{
    if (!g_phOn) return false;
    bool changed = false;
    static const float kStops[] = { 0.7f, 1.0f, 1.4f, 2.0f, 2.8f, 4.0f, 5.6f, 8.0f, 11.0f, 16.0f, 22.0f };
    static const float kShut[] = { 2, 4, 8, 15, 30, 60, 125, 250, 500, 1000, 2000 };
    Param& ap = g_p[P_PHOTO + 1]; Param& fo = g_p[P_PHOTO + 2]; Param& sh = g_p[P_PHOTO + 4];
    if (Pressed(VK_OEM_MINUS, true)) { ap.v = StepList(kStops, 11, ap.v, -1); changed = true; }
    if (Pressed(VK_OEM_PLUS, true)) { ap.v = StepList(kStops, 11, ap.v, 1); changed = true; }
    bool nearer = Pressed(VK_OEM_4, true), farther = Pressed(VK_OEM_6, true);
    if (nearer || farther) {
        float f = fo.v > 0.01f ? fo.v : g_phFocusNow > 0.1f ? g_phFocusNow : PhotoAutoFocus();
        f *= nearer ? 0.92f : 1.087f;
        fo.v = f < 0.3f ? 0.3f : f > fo.mx ? fo.mx : f;
        changed = true;
    }
    if (Pressed(VK_OEM_5, false)) { fo.v = 0; changed = true; }   // \ : on the car again
    if (Pressed('9', true)) { sh.v = StepList(kShut, 11, sh.v, -1); changed = true; }
    if (Pressed('0', true)) { sh.v = StepList(kShut, 11, sh.v, 1); changed = true; }
    if (Pressed('N', false)) { g_p[P_PHOTO].v = g_p[P_PHOTO].v > 0.5f ? 0.0f : 1.0f; changed = true; }
    if (Pressed('M', false)) { g_p[P_PHOTO + 3].v = g_p[P_PHOTO + 3].v > 0.5f ? 0.0f : 1.0f; changed = true; }
    if (Pressed('V', false)) { g_phPanelHide = !g_phPanelHide; changed = true; }
    return changed;
}

// draw one full-screen pass of ours over the target (the copy at t0), the game's state kept
static void PhotoDraw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11Resource* res, UINT mip, ID3D11PixelShader* ps,
                      UINT w, UINT h, ID3D11ShaderResourceView* depth, ID3D11ShaderResourceView* cam, ID3D11ShaderResourceView* pm)
{
    ctx->CopySubresourceRegion(g_gradeTex, 0, 0, 0, 0, res, mip, 0);
    ctx->GenerateMips(g_gradeSrv);
    float rect[4] = { -1, 1, 2, 2 };
    D3D11_VIEWPORT sVp[16]; UINT nVp = 16; ctx->RSGetViewports(&nVp, sVp);
    ID3D11VertexShader* sVs = 0; ID3D11PixelShader* sPs = 0; ctx->VSGetShader(&sVs, 0, 0); ctx->PSGetShader(&sPs, 0, 0);
    ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
    D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
    ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
    ID3D11DepthStencilState* sDs = 0; UINT sRef; ctx->OMGetDepthStencilState(&sDs, &sRef);
    ID3D11RasterizerState* sRs = 0; ctx->RSGetState(&sRs);
    ID3D11ShaderResourceView* sSrv = 0; ctx->PSGetShaderResources(0, 1, &sSrv);
    ID3D11ShaderResourceView* sT17 = 0; ctx->PSGetShaderResources(17, 1, &sT17);
    ID3D11ShaderResourceView* sT77 = 0; ctx->PSGetShaderResources(77, 1, &sT77);
    ID3D11ShaderResourceView* sT79 = 0; ctx->PSGetShaderResources(79, 1, &sT79);
    ID3D11SamplerState* sSmp = 0; ctx->PSGetSamplers(0, 1, &sSmp);
    ID3D11Buffer* sCb = 0; ctx->VSGetConstantBuffers(13, 1, &sCb);
    ID3D11Buffer* sPcb = 0; ctx->PSGetConstantBuffers(3, 1, &sPcb);
    ID3D11RenderTargetView* sRtv[8] = {}; ID3D11DepthStencilView* sDsv = 0; ctx->OMGetRenderTargets(8, sRtv, &sDsv);
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ctx->Map(g_cbText, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, rect, 16); ctx->Unmap(g_cbText, 0); }
    D3D11_VIEWPORT vp = { 0, 0, (float)w, (float)h, 0, 1 };
    OmSet(ctx, 1, &rtv, 0);
    ctx->RSSetViewports(1, &vp);
    ctx->VSSetShader(g_vsText, 0, 0);
    oPSSetShader(ctx, ps, 0, 0);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    ctx->OMSetDepthStencilState(0, 0);
    ctx->RSSetState(g_rsNoCull);
    ctx->PSSetShaderResources(0, 1, &g_gradeSrv);
    ctx->PSSetShaderResources(17, 1, &depth);
    ctx->PSSetShaderResources(77, 1, &pm);
    ctx->PSSetShaderResources(79, 1, &cam);
    PsSmp(ctx, 0, 1, &g_sText);
    ctx->VSSetConstantBuffers(13, 1, &g_cbText);
    ctx->PSSetConstantBuffers(3, 1, &g_cbPhoto);
    oDraw(ctx, 4, 0);
    ID3D11ShaderResourceView* none = 0;
    ctx->PSSetShaderResources(0, 1, &none);
    OmSet(ctx, 8, sRtv, sDsv);
    ctx->RSSetViewports(nVp, sVp);
    ctx->VSSetShader(sVs, 0, 0); oPSSetShader(ctx, sPs, 0, 0);
    ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop);
    ctx->OMSetBlendState(sBl, sBf, sBm); ctx->OMSetDepthStencilState(sDs, sRef); ctx->RSSetState(sRs);
    ctx->PSSetShaderResources(0, 1, &sSrv); ctx->PSSetShaderResources(17, 1, &sT17);
    ctx->PSSetShaderResources(77, 1, &sT77); ctx->PSSetShaderResources(79, 1, &sT79);
    PsSmp(ctx, 0, 1, &sSmp);
    ctx->VSSetConstantBuffers(13, 1, &sCb); ctx->PSSetConstantBuffers(3, 1, &sPcb);
    IUnknown* rel[] = { sVs, sPs, sIl, sBl, sDs, sRs, sSrv, sT17, sT77, sT79, sSmp, sCb, sPcb, sDsv };
    for (int i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); ++i) if (rel[i]) rel[i]->Release();
    for (int i = 0; i < 8; ++i) if (sRtv[i]) sRtv[i]->Release();
}

static void PhotoIdleFinal() { if (g_phOn || g_cpHud) g_phFinal = g_frame + 1; }   // dev.333: every section off (g_enabled 0): the HUD still left out
static bool PhotoStill() { return g_phOn && g_ph.active && g_ph.timeScale <= 0.0f; }

// right after the game's last post pass drew (before our grading)
static void PhotoPass(ID3D11DeviceContext* ctx)
{
    g_phFinal = g_frame + 1;
    if (!g_phOn || g_phDone == g_frame + 1) return;
    g_phDone = g_frame + 1;
    bool dof = g_p[P_PHOTO].v > 0.5f, blur = g_p[P_PHOTO + 3].v > 0.5f;
    g_phFocusNow = g_p[P_PHOTO + 2].v > 0.01f ? g_p[P_PHOTO + 2].v : PhotoAutoFocus();
    if (!dof && !blur) return;
    int cur = g_frame & 1;
    if (!g_psPhotoBlur || !g_psPhotoDof || !g_vsText || !g_cbText || g_air.frame != g_frame || !g_air.depth || g_camFrame[cur] != g_frame + 1) {
        static DWORD said; if (GetTickCount() - said > 10000) { said = GetTickCount();
            Log("photo: effects not drawn (shaders %d %d, depth %d, camera record %d)", g_psPhotoBlur != 0, g_psPhotoDof != 0,
                g_air.frame == g_frame && g_air.depth, g_camFrame[cur] == g_frame + 1); }
        return;
    }
    if (!g_cbPhoto) {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = 800; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_cbPhoto))) return;
    }
    ID3D11RenderTargetView* rtv = 0;
    ctx->OMGetRenderTargets(1, &rtv, 0);
    if (!rtv) return;
    ID3D11Resource* res = 0;
    rtv->GetResource(&res);
    ID3D11Texture2D* tex = 0;
    if (res) res->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&tex);
    D3D11_RENDER_TARGET_VIEW_DESC rd;
    rtv->GetDesc(&rd);
    D3D11_TEXTURE2D_DESC td = {};
    if (tex) tex->GetDesc(&td);
    if (tex && td.SampleDesc.Count == 1 && rd.ViewDimension == D3D11_RTV_DIMENSION_TEXTURE2D &&
        GradeEnsure(td.Width, td.Height, Typeless(td.Format), rd.Format)) {
        float shutter = g_p[P_PHOTO + 4].v > 0.5f ? g_p[P_PHOTO + 4].v : 60.0f;
        bool car = PhotoCarKnown();
        float c[24] = {
            g_ph.carVel[0] / shutter, g_ph.carVel[1] / shutter, g_ph.carVel[2] / shutter, g_p[P_PHOTO + 5].v * 0.01f,
            g_phFocusNow, g_p[P_PHOTO + 1].v, g_p[P_PHOTO + 8].v * td.Height / 1440.0f, 0,
            1.0f / td.Width, 1.0f / td.Height, g_playerGpuFrame == g_frame + 1 ? 1.0f : 0.0f, car ? 1.0f : 0.0f,
            g_playerMat[0], g_playerMat[1], g_playerMat[2], 0, g_playerMat[8], g_playerMat[9], g_playerMat[10], 0,
            g_playerMat[12], g_playerMat[13], g_playerMat[14], 0 };
        D3D11_MAPPED_SUBRESOURCE m;
        if (SUCCEEDED(ctx->Map(g_cbPhoto, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, c, sizeof(c)); ctx->Unmap(g_cbPhoto, 0); }
        ID3D11ShaderResourceView* pm = g_playerGpuFrame == g_frame + 1 ? g_playerGpuSrv : 0;
        float sp2 = c[0] * c[0] + c[1] * c[1] + c[2] * c[2];
        bool mbDone = blur && sp2 > 1e-6f && g_p[789].v > 0.5f && MbPhoto(ctx, rtv, res, rd.Texture2D.MipSlice, td.Width, td.Height);   // (2.2.0-dev.533: ours, else the old one)
        if (blur && sp2 > 1e-6f && !mbDone) PhotoDraw(ctx, rtv, res, rd.Texture2D.MipSlice, g_psPhotoBlur, td.Width, td.Height, g_air.depth, g_camRec[cur].srv, pm);
        if (dof) PhotoDraw(ctx, rtv, res, rd.Texture2D.MipSlice, g_psPhotoDof, td.Width, td.Height, g_air.depth, g_camRec[cur].srv, pm);
    }
    if (tex) tex->Release();
    if (res) res->Release();
    rtv->Release();
}

// ---- the panel: the values in one line, the keys under it; drawn (GDI) when its text changes
static void PhotoPanelText(char* l1, char* l2, int n)
{
    bool ru = Ru();
    float vf = PhotoVFov();
    float mm = vf > 0.5f ? 12.0f / tanf(vf * 0.5f / 57.29578f) : 0;   // (full frame: 24 mm high)
    float zoom = g_ph.fov > 0.5f ? g_ph.fovGame / g_ph.fov : 1;
    char t[64];
    if (g_ph.timeScale <= 0.0f) strcpy(t, ru ? "время: СТОП" : "time: FROZEN");
    else if (g_ph.timeScale >= 0.999f) strcpy(t, ru ? "время: x1" : "time: x1");
    else sprintf(t, ru ? "время: x%g" : "time: x%g", g_ph.timeScale);
    char dof[80], bl[64];
    bool autoF = g_p[P_PHOTO + 2].v < 0.01f;
    if (g_p[P_PHOTO].v > 0.5f) sprintf(dof, ru ? "ГРИП f/%.1f  фокус %.1f м%s" : "DOF f/%.1f  focus %.1f m%s", g_p[P_PHOTO + 1].v, g_phFocusNow, autoF ? (ru ? " (машина)" : " (car)") : "");
    else strcpy(dof, ru ? "ГРИП выкл" : "DOF off");
    float spd = sqrtf(g_ph.carVel[0] * g_ph.carVel[0] + g_ph.carVel[1] * g_ph.carVel[1] + g_ph.carVel[2] * g_ph.carVel[2]) * 3.6f;
    if (g_p[P_PHOTO + 3].v > 0.5f) sprintf(bl, ru ? "размытие 1/%.0f с (%.0f км/ч)" : "blur 1/%.0f s (%.0f km/h)", g_p[P_PHOTO + 4].v, spd);
    else strcpy(bl, ru ? "размытие выкл" : "blur off");
    _snprintf(l1, n, ru ? "ФОТО   зум x%.2f   FOV %.1f°  (%.0f мм)   крен %+.1f°   %s%s   камера %.1f м/с%s   |   %s   |   %s"
                        : "PHOTO   zoom x%.2f   FOV %.1f°  (%.0f mm)   roll %+.1f°   %s%s   camera %.1f m/s%s   |   %s   |   %s",
              zoom, vf > 0.5f ? vf : g_ph.fov, mm, g_ph.roll, t, g_ph.follow ? (ru ? "   за машиной" : "   following the car") : "",
              g_ph.camSpeed, g_ph.smooth > 0 ? (ru ? " плавно" : " smooth") : "", dof, bl);
    l1[n - 1] = 0;
    _snprintf(l2, n, ru ? "ESDF движение   R / Пробел вверх   A вниз   Shift быстрее   колёсико скорость   Ctrl+E / D зум   Ctrl+S / F крен   G время   ' выход   (остальное: меню P, ФОТО)"
                        : "ESDF move   R / Space up   A down   Shift faster   wheel speed   Ctrl+E / D zoom   Ctrl+S / F roll   G time   ' exit   (the rest: menu P, PHOTO)");
    l2[n - 1] = 0;
}
static void PhotoPanelUpdate(ID3D11DeviceContext* ctx)
{
    if (!g_phTex) {
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = kPhW; d.Height = kPhH; d.MipLevels = 1; d.ArraySize = 1;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DYNAMIC; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_phTex))) return;
        g_dev->CreateShaderResourceView(g_phTex, 0, &g_phSrv);
    }
    char l1[400], l2[400];
    PhotoPanelText(l1, l2, sizeof(l1));
    static char last1[400], last2[400];
    if (!strcmp(l1, last1) && !strcmp(l2, last2)) return;
    strcpy(last1, l1); strcpy(last2, l2);
    HDC dc = CreateCompatibleDC(0);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = kPhW; bi.bmiHeader.biHeight = -kPhH; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = 0;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, 0, 0);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    HFONT big = CreateFontW(22, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HFONT fSmall = CreateFontW(16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    memset(bits, 0, kPhW * kPhH * 4);
    SetBkMode(dc, TRANSPARENT);
    wchar_t w1[400], w2[400];
    int n1 = MultiByteToWideChar(CP_UTF8, 0, l1, -1, w1, 400) - 1, n2 = MultiByteToWideChar(CP_UTF8, 0, l2, -1, w2, 400) - 1;
    if (n1 < 0) n1 = 0;
    if (n2 < 0) n2 = 0;
    SIZE s1 = {}, s2 = {};
    HGDIOBJ oldFont = SelectObject(dc, big); GetTextExtentPoint32W(dc, w1, n1, &s1);
    SelectObject(dc, fSmall); GetTextExtentPoint32W(dc, w2, n2, &s2);
    int used = (s1.cx > s2.cx ? s1.cx : s2.cx) + 28;
    if (used > kPhW) used = kPhW;
    g_phUsedW = used;
    SelectObject(dc, big); SetTextColor(dc, RGB(245, 245, 245));
    TextOutW(dc, (used - s1.cx) / 2, 6, w1, n1);
    SelectObject(dc, fSmall); SetTextColor(dc, RGB(170, 200, 230));
    TextOutW(dc, (used - s2.cx) / 2, 38, w2, n2);
    GdiFlush();
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ctx->Map(g_phTex, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        for (int yy = 0; yy < kPhH; ++yy) {
            unsigned* srcp = (unsigned*)bits + yy * kPhW;
            unsigned* dst = (unsigned*)((char*)m.pData + yy * m.RowPitch);
            for (int x = 0; x < kPhW; ++x) {
                if (x >= used) { dst[x] = 0; continue; }
                unsigned c = srcp[x] & 0xffffff;
                unsigned r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
                unsigned mx = r > g ? r : g; if (b > mx) mx = b;
                dst[x] = ((140 + mx * 115 / 255) << 24) | c;   // the text on a dark see-through band
            }
        }
        ctx->Unmap(g_phTex, 0);
    }
    SelectObject(dc, oldFont); SelectObject(dc, oldBmp);
    DeleteObject(big); DeleteObject(fSmall); DeleteObject(bmp); DeleteDC(dc);
}
// in DrawOverlay (the back buffer, its state saved there): the panel at the bottom middle
static void PhotoPanelDraw(ID3D11DeviceContext* ctx, UINT bw, UINT bh)
{
    if (!g_phOn || g_phPanelHide || g_p[P_PHOTO + 7].v < 0.5f || !g_userOn) return;   // (dev.333: g_userOn: also with every section off)
    PhotoPanelUpdate(ctx);
    if (!g_phSrv || g_phUsedW <= 0) return;
    float u = (float)g_phUsedW / kPhW;
    float wpx = (float)g_phUsedW, x0 = (bw - wpx) * 0.5f, y0 = bh - kPhH - 36.0f;
    // (the quad shows the whole texture: its unused right part is see-through)
    float rect[4] = { -1.0f + x0 * 2 / bw, 1.0f - y0 * 2 / bh, kPhW * 2.0f / bw, kPhH * 2.0f / bh };
    (void)u;
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ctx->Map(g_cbText, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, rect, 16); ctx->Unmap(g_cbText, 0); }
    ctx->PSSetShaderResources(0, 1, &g_phSrv);
    oDraw(ctx, 4, 0);
    ctx->PSSetShaderResources(0, 1, &g_textSrv);
}
