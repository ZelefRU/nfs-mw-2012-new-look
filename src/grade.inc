// ---------------------------------------------------------------- the look: colour grading of the finished picture
// The game's post chain ends in one pass that adds the screen dirt (SamplerSplatter) and its colour cube; the HUD comes
// after it. Right after that pass the picture it wrote is copied (with mips: their small levels are the local and the
// whole picture's average) and PS_Grade draws over it: exposure, a film-like contrast curve, shadows / highlights,
// local contrast, haze removal, saturation / vibrance, white balance, split toning, sharpening, vignette.

static ID3D11PixelShader* g_finalPS[16];   // the game's final post passes
static ID3D11Texture2D* g_gradeTex;
static ID3D11ShaderResourceView* g_gradeSrv;
static ID3D11Buffer* g_cbGrade;
static UINT g_gradeW, g_gradeH;
static DXGI_FORMAT g_gradeFmt;
static unsigned g_gradeFrame;
static ID3D11Resource* g_gradeLastTarget;

static float WxCloudNow();   // 2.2.0-dev.391 (weather.inc)
static float g_flatF;   // 2.2.0-dev.506: how flat the light is (0 .. 1, from our metering's range: autoexpo.inc)

static void NoteFinalPS(ID3D11PixelShader* ps, const char* names)
{
    if (!strstr(names, "SamplerSplatter")) return;
    for (int k = 0; k < 16; ++k) if (!g_finalPS[k]) { g_finalPS[k] = ps; Log("look: final post pass %p (%s)", ps, names); break; }
}

static bool IsFinalPS(ID3D11PixelShader* ps)
{
    if (!ps) return false;
    for (int k = 0; k < 16 && g_finalPS[k]; ++k) if (g_finalPS[k] == ps) return true;
    return false;
}

static DXGI_FORMAT Typeless(DXGI_FORMAT f)
{
    switch (f) {
    case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_TYPELESS;
    case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_TYPELESS;
    case DXGI_FORMAT_R10G10B10A2_UNORM: return DXGI_FORMAT_R10G10B10A2_TYPELESS;
    case DXGI_FORMAT_R16G16B16A16_FLOAT: return DXGI_FORMAT_R16G16B16A16_TYPELESS;
    default: return f;
    }
}

static bool GradeEnsure(UINT w, UINT h, DXGI_FORMAT texFmt, DXGI_FORMAT viewFmt)
{
    if (g_gradeSrv && g_gradeW == w && g_gradeH == h && g_gradeFmt == viewFmt) return true;
    { static int said; if (said++ < 5) Log("look: making the copy %ux%u, texture format %d, view format %d", w, h, texFmt, viewFmt); }
    if (g_gradeSrv) { g_gradeSrv->Release(); g_gradeSrv = 0; }
    if (g_gradeTex) { g_gradeTex->Release(); g_gradeTex = 0; }
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = w; d.Height = h; d.MipLevels = 0; d.ArraySize = 1; d.SampleDesc.Count = 1;
    d.Format = texFmt;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    d.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_gradeTex))) { Log("look: copy texture failed (format %d)", texFmt); return false; }
    D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = viewFmt; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = (UINT)-1;
    if (FAILED(g_dev->CreateShaderResourceView(g_gradeTex, &sv, &g_gradeSrv))) { Log("look: copy view failed"); g_gradeTex->Release(); g_gradeTex = 0; return false; }
    if (!g_cbGrade) {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = 176; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;   // (2.2.0-dev.234: 160: + Gr8, Gr9; dev.237: dev.234 put the flags into this comment: the buffer failed (E_INVALIDARG), the look never ran)
        HRESULT hb = NlBuf(__FILE__, __LINE__, &bd, 0, &g_cbGrade);
        if (FAILED(hb)) { static int said; if (said++ < 3) Log("look: its constant buffer failed (%08lx)", (unsigned long)hb); return false; }
    }
    g_gradeW = w; g_gradeH = h; g_gradeFmt = viewFmt;
    Log("look: %ux%u, format %d", w, h, viewFmt);
    return true;
}

// 2.2.0-dev.242: the star filter as light streaks (Kawase's, as games with HDR do): the bright light at a quarter size
// (0), smeared along each ray's line both ways in 4 passes of 7 taps, each pass's taps 4x further apart (1, 2 ping-pong),
// each line added up (3); then added over the picture. The rays come out of the light itself: its shape, its brightness
static ID3D11Texture2D* g_starTex[4];
static ID3D11RenderTargetView* g_starRtv[4];
static ID3D11ShaderResourceView* g_starSrv[4];
static ID3D11BlendState* g_starBlend;
static ID3D11Buffer* g_starCb;
static float g_starCbData[16 + 32 * 4];          // (dev.249: StarCB: St0..St3, then the headlights' discs)
static UINT g_starW, g_starH;
static UINT g_starDiv = 2;
static bool StarEnsure(UINT w, UINT h, UINT div)
{
    UINT cw = (w + div - 1) / div, ch = (h + div - 1) / div;   // (2.2.0-dev.243: half size, was a quarter; dev.246: or full, StarFullRes)
    g_starDiv = div;
    if (g_starSrv[3] && g_starW == cw && g_starH == ch) return true;
    for (int k = 0; k < 4; ++k) {
        if (g_starSrv[k]) g_starSrv[k]->Release();
        if (g_starRtv[k]) g_starRtv[k]->Release();
        if (g_starTex[k]) g_starTex[k]->Release();
        g_starSrv[k] = 0; g_starRtv[k] = 0; g_starTex[k] = 0;
    }
    g_starW = g_starH = 0;
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = cw; d.Height = ch; d.MipLevels = 1; d.ArraySize = 1; d.SampleDesc.Count = 1;
    d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    for (int k = 0; k < 4; ++k) {
        d.MipLevels = k == 0 ? 0 : 1;   // (2.2.0-dev.244: the bright light's smaller levels: the glow, StarGlow; dev.263: all of them: PS_StarStreak's "nothing bright near" test)
        d.MiscFlags = k == 0 ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0;
        D3D11_RENDER_TARGET_VIEW_DESC rv = {}; rv.Format = d.Format; rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_starTex[k])) || FAILED(g_dev->CreateRenderTargetView(g_starTex[k], &rv, &g_starRtv[k])) ||
            FAILED(g_dev->CreateShaderResourceView(g_starTex[k], 0, &g_starSrv[k]))) { Log("look: the star textures failed"); g_starSrv[3] = 0; return false; }
    }
    if (!g_starBlend) {
        D3D11_BLEND_DESC bl = {};
        bl.RenderTarget[0].BlendEnable = TRUE;
        bl.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bl.RenderTarget[0].DestBlend = D3D11_BLEND_ONE; bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO; bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
        if (FAILED(g_dev->CreateBlendState(&bl, &g_starBlend))) { g_starBlend = 0; Log("look: the star blend failed"); return false; }
    }
    if (!g_starCb) {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = sizeof(g_starCbData); bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_starCb))) { g_starCb = 0; Log("look: the star constants failed"); return false; }
    }
    g_starW = cw; g_starH = ch;
    Log("look: star filter %ux%u", cw, ch);
    return true;
}

// 2.2.0-dev.245: one run of streaks added into the sum (3): the bright light (0) by its threshold and the cars' factor,
// smeared along each line (4 passes, 5 for long ones), the last pass coloured, widened across, scaled; the star filter
// and the smeared lens (LensStreaks) each one
// 2.2.0-dev.247 (StarWhere 2: not the lamps; the user: the street lamps without stars, only the smeared lens): the map
// lamps on screen (up to 512 nearest) cut out of the bright light as discs (~1.2 m round each lamp's place: its head)
static ID3D11Buffer* g_starMaskCb;
static int StarHeadlights(float* out, int max);   // 2.2.0-dev.249 (rain.inc): the headlights on screen: u, v, radius, facing
static void StarMaskLamps(ID3D11DeviceContext* ctx)
{
    if (!g_vsStarMask || !g_psStarMask) return;
    if (!g_starMaskCb) {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = 512 * 16; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_starMaskCb))) { g_starMaskCb = 0; return; }
    }
    static float q[512 * 4];
    static float qd[512];
    int n = 0;
    float aspect = g_starH > 0 ? (float)g_starW / g_starH : 1.78f;
    for (int i = 0; i < g_mapCount; ++i) {
        const MapLamp& M = g_map[i];
        const Preset* G = M.group >= 0 && M.group < g_presetCount ? &g_presets[M.group] : 0;
        if (G && G->on < 0.5f) continue;
        float dx = M.p[0] - g_cam[3][0], dy = M.p[1] - g_cam[3][1], dz = M.p[2] - g_cam[3][2];
        float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 > 600.0f * 600.0f) continue;
        float u, v, u2, v2;
        if (!ProjectUV(M.p, &u, &v) || u < -0.05f || u > 1.05f || v < -0.05f || v > 1.05f) continue;
        float up[3] = { M.p[0], M.p[1] + 1.2f, M.p[2] };
        if (!ProjectUV(up, &u2, &v2)) continue;
        float r = sqrtf((u2 - u) * (u2 - u) * aspect * aspect + (v2 - v) * (v2 - v)) * 2;   // (screen heights, NDC)
        float rmin = 6.0f * g_starDiv / (g_starH * g_starDiv) * 2;   // (at least ~6 pixels)
        if (r < rmin) r = rmin;
        int k = n;
        if (n == 512) {   // (full: replace the farthest if this one is nearer)
            int far_ = 0; for (int j = 1; j < 512; ++j) if (qd[j] > qd[far_]) far_ = j;
            if (qd[far_] <= d2) continue;
            k = far_;
        } else ++n;
        q[k * 4] = u * 2 - 1; q[k * 4 + 1] = 1 - v * 2; q[k * 4 + 2] = r / aspect; q[k * 4 + 3] = r; qd[k] = d2;
    }
    if (!n) return;
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_starMaskCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, q, n * 16);
    ctx->Unmap(g_starMaskCb, 0);
    ID3D11Buffer* sV = 0; ctx->VSGetConstantBuffers(2, 1, &sV);
    ctx->VSSetConstantBuffers(2, 1, &g_starMaskCb);
    ctx->VSSetShader(g_vsStarMask, 0, 0);
    oPSSetShader(ctx, g_psStarMask, 0, 0);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    oDrawInstanced(ctx, 4, n, 0, 0);
    ctx->VSSetShader(g_vsText, 0, 0);
    ctx->VSSetConstantBuffers(2, 1, &sV);
    if (sV) sV->Release();
}

// (dev.246: + carOnly: the cars' pixels only (CarBurst); burst: each line its own length, a sunburst; dev.247: + lampCut)
static void StarRun(ID3D11DeviceContext* ctx, float thr, float car, int lines, float angle, float lenPx, float rainbow, float scale, float width, bool glowMips,
                    bool carOnly = false, bool burst = false, bool lampCut = false)
{
    ID3D11ShaderResourceView* nul = 0;
    auto put = [&](const float* v) {
        D3D11_MAPPED_SUBRESOURCE sm;
        memcpy(g_starCbData, v, 64);
        if (SUCCEEDED(ctx->Map(g_starCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &sm))) { memcpy(sm.pData, g_starCbData, sizeof(g_starCbData)); ctx->Unmap(g_starCb, 0); }
    };
    // (dev.249: the burst (burst): only inside the headlights' discs, St3.z of them; carOnly alone: the cars' pixels)
    int nh = burst ? StarHeadlights(g_starCbData + 16, 32) : 0;
    if (burst && !nh) return;
    float st3[4] = { (float)g_starDiv, burst ? 2.0f : carOnly ? 1.0f : 0.0f, (float)nh, g_p[585].v };
    float b[16] = { 0, 0, 0, 0, 0, 0, 0, 0, thr, car, 0, 0, st3[0], st3[1], 0, 0 };
    put(b);
    ctx->PSSetShaderResources(1, 1, &nul);
    OmSet(ctx, 1, &g_starRtv[0], 0);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    oPSSetShader(ctx, g_psStarBright, 0, 0);
    oDraw(ctx, 4, 0);
    if (lampCut) StarMaskLamps(ctx);   // (dev.247)
    // 2.2.0-dev.263: the smeared lens's width across its streaks: once here, the bright light blurred (x, then y: 5 taps
    // each), not in each streak's last pass (7 taps x 5: the heaviest part of the filter, the user: too costly)
    if (width > 0 && g_psStarWiden) {
        float wx[16] = { width / g_starW, 0, 0, 0, 0, 0, 0, 0, thr, car, 0, 0, st3[0], st3[1], 0, 0 };
        put(wx);
        OmSet(ctx, 1, &g_starRtv[1], 0);
        ctx->PSSetShaderResources(1, 1, &g_starSrv[0]);
        oPSSetShader(ctx, g_psStarWiden, 0, 0);
        oDraw(ctx, 4, 0);
        float wy[16] = { 0, width / g_starH, 0, 0, 0, 0, 0, 0, thr, car, 0, 0, st3[0], st3[1], 0, 0 };
        put(wy);
        ctx->PSSetShaderResources(1, 1, &nul);
        OmSet(ctx, 1, &g_starRtv[0], 0);
        ctx->PSSetShaderResources(1, 1, &g_starSrv[1]);
        oDraw(ctx, 4, 0);
        ctx->PSSetShaderResources(1, 1, &nul);
    }
    (void)glowMips;
    OmSet(ctx, 1, &g_starRtv[3], 0); ctx->GenerateMips(g_starSrv[0]);   // (dev.244: the glow; dev.263: always: the streaks' test; unbound from the output first)
    ctx->PSSetShaderResources(2, 1, &g_starSrv[0]);   // (dev.263: tStarBright for PS_StarStreak's test; never a target below)
    float lenQ0 = lenPx / g_starDiv > 4 ? lenPx / g_starDiv : 4;   // (in the texture's texels)
    oPSSetShader(ctx, g_psStarStreak, 0, 0);
    for (int l = 0; l < lines; ++l) {
        float lenQ = lenQ0;
        if (burst) { float h = sinf(l * 12.9898f + 3.7f) * 43758.547f; h -= floorf(h); lenQ *= 0.4f + 0.6f * h; if (lenQ < 4) lenQ = 4; }
        float att = powf(0.03f, 1.0f / lenQ);             // per texel (down to ~3% at the ray's length)
        int np = lenQ > 800 ? 6 : lenQ > 200 ? 5 : 4;
        float a = angle + l * 3.14159265f / lines;
        float dx = cosf(a) / g_starW, dy = sinf(a) / g_starH;
        int src = 0;
        for (int ps = 0; ps < np; ++ps) {
            float step = powf(4.0f, (float)ps);           // (texels between taps)
            bool last = ps == np - 1;
            float sc[16] = { dx * step, dy * step, powf(att, step), last ? scale : 1.0f,
                             rainbow, last ? 1.0f : 0.0f, step, 1.0f / lenQ,
                             thr, car, 0.0f, 0.0f,   // (dev.263: the width done before, PS_StarWiden)
                             st3[0], st3[1], 0, 0 };
            put(sc);
            int dst = last ? 3 : (src == 1 ? 2 : 1);
            ctx->PSSetShaderResources(1, 1, &nul);
            OmSet(ctx, 1, &g_starRtv[dst], 0);
            ctx->OMSetBlendState(dst == 3 ? g_starBlend : 0, 0, 0xffffffff);
            ctx->PSSetShaderResources(1, 1, &g_starSrv[src]);
            oDraw(ctx, 4, 0);
            src = dst;
        }
    }
}

// the look presets (LookPreset): the values they set, in the order of the Look settings (exposure ... grain)
struct LookPreset { const char* name; float v[15]; float x[3]; };   // x: film curve, red saturation, highlight desaturation
static const LookPreset kLookPresets[] = {
    { "custom", {}, {} },
    // the reference shots (overcast, photographic): calm colours, neutral-cool white, bright soft highlights
    { "overcast photo", { 0.1f, 1.0f, 0.15f, 0.25f, 0.6f, 0.0f, -0.7f, -0.15f, 0.3f, 0.15f, 0.3f, 0.15f, 0.15f, 0.5f, 0.3f }, { 0, 1, 0 } },
    // the first defaults: punchy, clear
    { "clear and punchy", { 0.0f, 1.1f, 0.05f, -0.15f, 1.0f, 0.25f, 0.05f, 0.0f, 0.35f, 0.4f, 0.3f, 0.2f, 0.25f, 0.1f, 0.0f }, { 0, 1, 0 } },
    // warm evening film
    { "warm film", { 0.0f, 1.05f, 0.1f, -0.1f, 0.85f, 0.1f, 0.3f, 0.05f, 0.25f, 0.2f, 0.2f, 0.25f, 0.4f, 0.3f, 0.25f }, { 0.4f, 0.9f, 0.3f } },
    // like the DLSS5 shot: photographic tone (film curve, soft highlights, lifted shadows), calmer reds, neutral white,
    // crisp detail (CAS), little haze / glow
    // (tuned on the user's shot pair: mean / median / 90th / 99th percentile luminance and the car's colour match within ~5%)
    { "photo (DLSS-like)", { -0.3f, 1.0f, 0.3f, 0.05f, 0.85f, 0.1f, -0.08f, 0.0f, 0.25f, 0.15f, 0.5f, 0.08f, 0.08f, 0.06f, 0.03f }, { 0.4f, 0.85f, 0.15f } },
    // 2.2.0-dev.504: like the user's DLSS 5 (uplift) pairs, by the numbers: neutral shadows (theirs blue / red 1.18, ours
    // 1.39: no split toning, a touch warm), 35 % less colour in the dark parts (saturation 0.8, no vibrance), highlights
    // rolled off (99th percentile 0.99 -> 0.86: film curve, highlights down, towards white), blacks lifted, more mid-scale
    // local contrast (clarity), less fine sharpening, little haze removal / bloom
    { "DLSS 5 (uplift)", { 0.0f, 1.0f, 0.45f, -0.3f, 0.8f, 0.0f, 0.05f, 0.0f, 0.35f, 0.1f, 0.05f, 0.12f, 0.0f, 0.12f, 0.0f }, { 0.5f, 0.85f, 0.35f } },
};
static const int kLookPresetCount = sizeof(kLookPresets) / sizeof(kLookPresets[0]);

static void LookApplyPreset(int k)
{
    if (k <= 0 || k >= kLookPresetCount) return;
    for (int i = 0; i < 15; ++i) g_p[P_LOOK + 1 + i].v = kLookPresets[k].v[i];
    for (int i = 0; i < 3; ++i) g_p[P_LOOK_X + i].v = kLookPresets[k].x[i];
    sprintf(g_lampMsg, "look: preset \"%s\"", kLookPresets[k].name);
}

static bool g_dcFx2;
// dev.27: the nitro look from DroneCam (version.dll, DroneCam_GetState): blue and colour gone, 0..1. Its counter
// stops (no camera updates: a menu, DroneCam off): faded out here
struct DcFxState { float nitro, speed, accel, drift, burn, brake, fxBlue, fxDesat; unsigned long fxTick; float fxContrast, fxVignette, fxFlash; };   // (dev.32: + a hit's flash)   // (dev.28: + contrast, edges)
static bool g_dcFx3;
static void NitroFx(float& blue, float& desat, float& con, float& vig, float& flash)
{
    typedef const DcFxState* (__stdcall* GetFn)();
    static GetFn get; static bool tried;
    static unsigned long lastTick; static DWORD lastChange; static float b, d, k, v, fl;
    if (!tried) {
        tried = true; HMODULE m = GetModuleHandleA("version.dll");
        if (m) get = (GetFn)GetProcAddress(m, "DroneCam_GetState");
        // the newer struct (0.35+): it has the contrast / edges key in its ini
        float t;
        typedef int(__cdecl* GetPFn)(const char*, float*);
        GetPFn gp = m ? (GetPFn)GetProcAddress(m, "DroneCam_GetParam") : 0;
        g_dcFx2 = gp && gp("NitroFxVignette", &t);
        g_dcFx3 = gp && gp("ImpactFlash", &t);   // (0.39+: the flash)
    }
    const DcFxState* st = get ? get() : 0;
    DWORD now = GetTickCount();
    bool live = false;
    __try {
        if (st) {
            if (st->fxTick != lastTick) { lastTick = st->fxTick; lastChange = now; }
            live = now - lastChange < 300 && st->fxBlue == st->fxBlue && st->fxDesat == st->fxDesat;
            if (live) { b = st->fxBlue; d = st->fxDesat; }
            // (DroneCam 0.34 had no contrast / edges: its struct ends at the counter; 0.35 sets the version.dll's fields)
            if (live) { fl = g_dcFx3 ? st->fxFlash : 0; if (!(fl == fl)) fl = 0; }
            if (live) { k = g_dcFx2 ? st->fxContrast : 0; v = g_dcFx2 ? st->fxVignette : 0; if (!(k == k)) k = 0; if (!(v == v)) v = 0; }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { get = 0; }
    if (!live) { b *= 0.9f; d *= 0.9f; k *= 0.9f; v *= 0.9f; fl *= 0.8f; if (fl < 1e-3f) fl = 0; if (b < 1e-3f) b = 0; if (d < 1e-3f) d = 0; if (k < 1e-3f) k = 0; if (v < 1e-3f) v = 0; }
    blue = b < 0 ? 0 : b > 1 ? 1 : b; desat = d < 0 ? 0 : d > 1 ? 1 : d;
    con = k < 0 ? 0 : k > 1 ? 1 : k; vig = v < 0 ? 0 : v > 1 ? 1 : v; flash = fl < 0 ? 0 : fl > 1 ? 1 : fl;
}

// 2.2.0-dev.519: DroneCam 1.1.1-dev.7: a near miss's flash at the frame's edges (0..1)
static float DcEdgeFlash()
{
    typedef float(__stdcall* Fn)();
    static Fn fn; static bool tried;
    if (!tried) { tried = true; HMODULE m = GetModuleHandleA("version.dll"); if (m) fn = (Fn)GetProcAddress(m, "DroneCam_GetEdgeFlash"); }
    float v = 0;
    __try { if (fn) v = fn(); } __except (EXCEPTION_EXECUTE_HANDLER) { fn = 0; }
    return v == v && v > 0 ? (v > 1 ? 1.0f : v) : 0.0f;
}
// right after the game's final post pass drew
static void GradePass(ID3D11DeviceContext* ctx)
{
    float fxB = 0, fxD = 0, fxC = 0, fxV = 0, fxF = 0;
    NitroFx(fxB, fxD, fxC, fxV, fxF);
    float fxE = DcEdgeFlash();
    bool look = g_p[P_LOOK].v > 0.5f, fx = fxB > 0 || fxD > 0 || fxC > 0 || fxV > 0 || fxF > 0 || fxE > 0;   // (dev.27: with the look off, the nitro look alone)
    bool thermal = g_p[471].v > 0.5f;   // 2.2.0-dev.76: Thermal: its palette here, the look or not
    // 2.2.0-dev.235: why it did not run (the user: no stars; "look 0.00" all session), logged every 10 s
    static unsigned whyN[8]; static DWORD whySaid;
    if (GetTickCount() - whySaid > 10000) { whySaid = GetTickCount(); if (!whyN[5] && (whyN[0] + whyN[3] + whyN[4])) Log("look: calls: no shader %u, off %u, done this frame %u, no target %u, not usable %u, drawn %u", whyN[0], whyN[1], whyN[2], whyN[3], whyN[4], whyN[5]); memset(whyN, 0, sizeof(whyN)); }
    if (!g_psGrade || !g_vsText || !g_cbText) { ++whyN[0]; return; }
    if (!(look || fx || thermal)) { ++whyN[1]; return; }
    if (g_gradeFrame == g_frame + 1) { ++whyN[2]; return; }
    ID3D11RenderTargetView* rtv = 0;
    ctx->OMGetRenderTargets(1, &rtv, 0);
    if (!rtv) { ++whyN[3]; return; }
    ID3D11Resource* res = 0;
    rtv->GetResource(&res);
    ID3D11Texture2D* tex = 0;
    if (res) res->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&tex);
    D3D11_RENDER_TARGET_VIEW_DESC rd;
    rtv->GetDesc(&rd);
    D3D11_TEXTURE2D_DESC td = {};
    if (tex) tex->GetDesc(&td);
    bool ok = tex && td.SampleDesc.Count == 1 && rd.ViewDimension == D3D11_RTV_DIMENSION_TEXTURE2D &&
              GradeEnsure(td.Width, td.Height, Typeless(td.Format), rd.Format);
    if (!ok) { ++whyN[4]; static int said; if (said++ < 3) Log("look: the target not usable: tex %p samples %u view dim %d format %d", tex, tex ? td.SampleDesc.Count : 0, rd.ViewDimension, td.Format); }
    if (ok) {
        ++whyN[5];
        CpuTimer cpu;
        ProfMark(ctx, PR_LOOK, 0);
        g_gradeFrame = g_frame + 1;
        g_gradeLastTarget = res;
        ctx->CopySubresourceRegion(g_gradeTex, 0, 0, 0, 0, res, rd.Texture2D.MipSlice, 0);
        ctx->GenerateMips(g_gradeSrv);
        float gc[44] = {
            g_p[P_LOOK + 1].v + g_p[P_NIGHT_EV].v * g_nightF, g_p[P_LOOK + 2].v, g_p[P_LOOK + 5].v, g_p[P_LOOK + 6].v,   // exposure (+ the night's), contrast, saturation, vibrance
            g_p[P_LOOK + 3].v, g_p[P_LOOK + 4].v, g_p[P_LOOK + 7].v, g_p[P_LOOK + 8].v,       // shadows, highlights, temperature, tint
            g_p[P_LOOK + 9].v, g_p[P_LOOK + 10].v, g_p[P_LOOK + 11].v, g_p[P_LOOK + 12].v,   // clarity, dehaze, sharpen, vignette
            g_p[P_LOOK + 13].v, log2f(td.Width / 48.0f), 1.0f / td.Width, 1.0f / td.Height,  // split toning, local average mip, texel
            g_viewR == 1 ? 1.0f : 0.0f, (float)(g_frame & 63), g_p[P_LOOK + 14].v, g_p[P_LOOK + 15].v,   // split screen, frame, bloom, grain
            g_p[P_LOOK_X].v, g_p[P_LOOK_X + 1].v, g_p[P_LOOK_X + 2].v,
            g_p[195].v > 0.5f ? 1 + g_p[196].v : 0.0f,
            fxB, fxD, fxC, fxV,
            fxF, thermal ? (float)(int)(g_p[471].v + 0.5f) : 0.0f, 0.0f, 0.0f,
            // 2.2.0-dev.234: the star filter: strength, length (screen heights), rays, turn (rad); rainbow, threshold
            g_p[562].v, g_p[563].v * 0.01f, (float)(int)(g_p[564].v + 0.5f), g_p[566].v * 0.0174533f,
            g_p[565].v, g_p[567].v, g_p[568].v, g_p[578].v > 0 ? g_p[582].v : g_p[562].v > 0 ? g_p[569].v : 0.0f };   // (2.2.0-dev.76: Gr7.y = Thermal)   // dev.32: a hit's flash (DroneCam 0.39)   // dev.27: the nitro look (dev.28: + contrast, darker edges)
        // 2.2.0-dev.391: TodWhiteBalance (702): the temperature by our sun's height: warmer at the golden hour (the sun 0 ..
        // ~20 deg; less under a cloud deck), cooler in the blue hour (0 .. -8 deg, a touch magenta), a little cool at night.
        // NightPurkinje (701): Gr7.z = it x the night's share (PS_Grade)
        if (g_sunActive && g_p[702].v > 0) {
            auto ss = [](float a, float b, float x) { float t = (x - a) / (b - a); t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); };
            float el = g_lampSunEl, cl = WxCloudNow();
            float warm = (1 - ss(4.0f, 22.0f, el)) * ss(-2.0f, 2.0f, el) * (1 - 0.7f * ss(0.5f, 0.9f, cl));
            float cool = ss(0.0f, -5.0f, el) * (1 - ss(-9.0f, -15.0f, el));   // (dev.495: none at night, was 0.4 of it)
            gc[6] += g_p[702].v * (0.6f * warm - 0.3f * cool);   // (dev.495: the blue hour 0.3, was 0.6: the dusk too cold)
            gc[7] += g_p[702].v * 0.08f * cool;
        }
        gc[30] = g_p[701].v * g_nightF;
        gc[40] = g_p[733].v * g_flatF * (1 - g_nightF);   // 2.2.0-dev.506: OvercastDepth (Gr10.x)
        gc[41] = fxE;   // 2.2.0-dev.519: a near miss's edge flash (Gr10.y)
        gc[31] = g_p[732].v;   // 2.2.0-dev.504: CarSeparation (Gr7.w; t120 bound for the grade draw)
        if (!look) {   // the look off: everything neutral but the nitro look
            static const float kNeutral[24] = { 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0 };
            for (int i = 0; i < 24; ++i) if (i != 13 && i != 14 && i != 15 && i != 17) gc[i] = kNeutral[i];
            gc[32] = 0;   // (dev.234: no star filter with the look off)
            gc[30] = 0;   // (dev.391: no Purkinje shift)
            gc[31] = 0;   // (dev.504: no car separation)
            gc[40] = 0;   // (dev.506: no overcast depth)
        }   // 1.68: our anti-aliasing (FXAA), its softness                              // film curve, reds, highlight desaturation
        D3D11_MAPPED_SUBRESOURCE m;
        if (SUCCEEDED(ctx->Map(g_cbGrade, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, gc, sizeof(gc)); ctx->Unmap(g_cbGrade, 0); }
        float rect[4] = { -1, 1, 2, 2 };
        // save
        D3D11_VIEWPORT sVp[16]; UINT nVp = 16; ctx->RSGetViewports(&nVp, sVp);
        ID3D11VertexShader* sVs = 0; ID3D11PixelShader* sPs = 0; ctx->VSGetShader(&sVs, 0, 0); ctx->PSGetShader(&sPs, 0, 0);
        ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
        D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
        ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
        ID3D11DepthStencilState* sDs = 0; UINT sRef; ctx->OMGetDepthStencilState(&sDs, &sRef);
        ID3D11RasterizerState* sRs = 0; ctx->RSGetState(&sRs);
        ID3D11ShaderResourceView* sSrv = 0; ctx->PSGetShaderResources(0, 1, &sSrv);
        ID3D11SamplerState* sSmp = 0; ctx->PSGetSamplers(0, 1, &sSmp);
        ID3D11Buffer* sCb = 0; ctx->VSGetConstantBuffers(13, 1, &sCb);
        ID3D11Buffer* sPcb = 0; ctx->PSGetConstantBuffers(12, 1, &sPcb);
        ID3D11RenderTargetView* sRtv[8] = {}; ID3D11DepthStencilView* sDsv = 0; ctx->OMGetRenderTargets(8, sRtv, &sDsv);
        // draw
        if (SUCCEEDED(ctx->Map(g_cbText, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, rect, 16); ctx->Unmap(g_cbText, 0); }
        D3D11_VIEWPORT vp = { 0, 0, (float)td.Width, (float)td.Height, 0, 1 };
        OmSet(ctx, 1, &rtv, 0);
        ctx->RSSetViewports(1, &vp);
        ctx->VSSetShader(g_vsText, 0, 0);
        oPSSetShader(ctx, g_psGrade, 0, 0);
        ctx->IASetInputLayout(0);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ctx->OMSetBlendState(0, 0, 0xffffffff);
        ctx->OMSetDepthStencilState(0, 0);
        ctx->RSSetState(g_rsNoCull);
        ctx->PSSetShaderResources(0, 1, &g_gradeSrv);
        PsSmp(ctx, 0, 1, &g_sText);
        ctx->VSSetConstantBuffers(13, 1, &g_cbText);
        ctx->PSSetConstantBuffers(12, 1, &g_cbGrade);
        ID3D11ShaderResourceView* sCm0 = 0; ctx->PSGetShaderResources(120, 1, &sCm0);   // (2.2.0-dev.504: the cars mask for CarSeparation)
        ID3D11ShaderResourceView* sGd = 0; ctx->PSGetShaderResources(17, 1, &sGd);      // (2.2.0-dev.515: + the scene's depth and
        ID3D11ShaderResourceView* sGc = 0; ctx->PSGetShaderResources(79, 1, &sGc);      //  this frame's view ray: the mask by depth)
        {
            ID3D11ShaderResourceView* nul0 = 0;
            int gcur = g_frame & 1;
            bool gOk = g_carMaskSrv && g_carMaskFrame == g_frame + 1 && g_air.frame == g_frame && g_air.depth && g_camFrame[gcur] == g_frame + 1;
            ctx->PSSetShaderResources(120, 1, gOk ? &g_carMaskSrv : &nul0);
            ctx->PSSetShaderResources(17, 1, gOk ? &g_air.depth : &nul0);
            ctx->PSSetShaderResources(79, 1, gOk ? &g_camRec[gcur].srv : &nul0);
        }
        oDraw(ctx, 4, 0);
        ctx->PSSetShaderResources(120, 1, &sCm0);
        ctx->PSSetShaderResources(17, 1, &sGd);
        ctx->PSSetShaderResources(79, 1, &sGc);
        if (sCm0) sCm0->Release();
        if (sGd) sGd->Release();
        if (sGc) sGc->Release();
        // 2.2.0-dev.242: the star filter (StarEnsure): bright light, streaks along each line, added over the picture;
        // 2.2.0-dev.245: and the smeared lens (LensStreaks: long soft streaks from every light), into the same sum
        int nr = (int)(g_p[564].v + 0.5f), nl = (int)(g_p[572].v + 0.5f), nb = (int)(g_p[579].v + 0.5f);
        bool star = g_p[562].v > 0 && nr >= 2, smear = g_p[570].v > 0 && nl >= 2, burst = g_p[578].v > 0 && nb >= 2;   // (dev.246: + the cars' lights' burst)
        if (look && (star || smear || burst) && g_psStarBright && g_psStarStreak && g_psStarAdd && StarEnsure(td.Width, td.Height, g_p[577].v > 0.5f ? 1 : 2)) {
            ID3D11ShaderResourceView* sCm = 0; ctx->PSGetShaderResources(120, 1, &sCm);
            ID3D11ShaderResourceView* sT1 = 0; ctx->PSGetShaderResources(1, 1, &sT1);
            ID3D11ShaderResourceView* sT2 = 0; ctx->PSGetShaderResources(2, 1, &sT2);
            ID3D11SamplerState* sSp = 0; ctx->PSGetSamplers(11, 1, &sSp);
            ID3D11Buffer* sC2 = 0; ctx->PSGetConstantBuffers(2, 1, &sC2);
            ID3D11ShaderResourceView* nul = 0;
            D3D11_VIEWPORT cv = { 0, 0, (float)g_starW, (float)g_starH, 0, 1 };
            ctx->RSSetViewports(1, &cv);
            ctx->PSSetConstantBuffers(2, 1, &g_starCb);
            ctx->PSSetShaderResources(120, 1, g_carMaskSrv && g_carMaskFrame == g_frame + 1 ? &g_carMaskSrv : &nul);
            PsSmp(ctx, 11, 1, &g_sPoint);
            float zero[4] = { 0, 0, 0, 0 };
            ctx->ClearRenderTargetView(g_starRtv[3], zero);
            if (smear)   // (first: the star filter's bright light stays in (0) for its glow)
                StarRun(ctx, g_p[574].v, 1.0f, nl / 2, g_p[573].v * 0.0174533f, g_p[571].v * 0.01f * td.Height, g_p[576].v,
                        g_p[570].v * 2.5f / (nl / 2) * sqrtf(fmaxf(1.0f, g_p[571].v * 0.01f * td.Height / 100.0f)), g_p[575].v, false);   // (long streaks: the light spread thinner, made up)
            if (star)
                StarRun(ctx, g_p[567].v, g_p[568].v, nr / 2, g_p[566].v * 0.0174533f, g_p[563].v * 0.01f * td.Height, g_p[565].v,
                        g_p[562].v * 2.5f / (nr / 2), 0.0f, !burst && g_p[569].v > 0,
                        g_p[584].v > 0.5f && g_p[584].v < 1.5f, false, g_p[584].v > 1.5f);   // (dev.247: StarWhere: 1 the cars only, 2 not the lamps)
            if (burst)   // (dev.246: last: its bright light stays in (0) for the glow)
                StarRun(ctx, g_p[581].v, 1.0f, nb / 2, 0.21f, g_p[580].v * 0.01f * td.Height, g_p[583].v,
                        g_p[578].v * 4.0f / sqrtf((float)(nb / 2)) * sqrtf(fmaxf(1.0f, g_p[580].v * 0.01f * td.Height / 100.0f)), 0.0f, g_p[582].v > 0, true, true);   // (dev.248: long rays made up, as the smear's)
            // over the picture
            ctx->PSSetShaderResources(1, 1, &nul);
            OmSet(ctx, 1, &rtv, 0);
            ctx->RSSetViewports(1, &vp);
            ctx->PSSetShaderResources(1, 1, &g_starSrv[3]);
            ctx->PSSetShaderResources(2, 1, &g_starSrv[0]);   // (dev.244: the glow)
            oPSSetShader(ctx, g_psStarAdd, 0, 0);
            ctx->OMSetBlendState(g_starBlend, 0, 0xffffffff);
            oDraw(ctx, 4, 0);
            ctx->PSSetShaderResources(1, 1, &sT1);
            ctx->PSSetShaderResources(2, 1, &sT2);
            ctx->PSSetShaderResources(120, 1, &sCm);
            PsSmp(ctx, 11, 1, &sSp);
            ctx->PSSetConstantBuffers(2, 1, &sC2);
            IUnknown* r2[] = { sCm, sT1, sT2, sSp, sC2 };
            for (int q = 0; q < 5; ++q) if (r2[q]) r2[q]->Release();
        }
        // restore
        ID3D11ShaderResourceView* none = 0;
        ctx->PSSetShaderResources(0, 1, &none);
        OmSet(ctx, 8, sRtv, sDsv);
        ctx->RSSetViewports(nVp, sVp);
        ctx->VSSetShader(sVs, 0, 0); oPSSetShader(ctx, sPs, 0, 0);
        ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop);
        ctx->OMSetBlendState(sBl, sBf, sBm); ctx->OMSetDepthStencilState(sDs, sRef); ctx->RSSetState(sRs);
        ctx->PSSetShaderResources(0, 1, &sSrv); PsSmp(ctx, 0, 1, &sSmp);
        ctx->VSSetConstantBuffers(13, 1, &sCb); ctx->PSSetConstantBuffers(12, 1, &sPcb);
        IUnknown* rel[] = { sVs, sPs, sIl, sBl, sDs, sRs, sSrv, sSmp, sCb, sPcb, sDsv };
        for (int i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); ++i) if (rel[i]) rel[i]->Release();
        for (int i = 0; i < 8; ++i) if (sRtv[i]) sRtv[i]->Release();
        ProfMark(ctx, PR_LOOK, 1);
    }
    if (tex) tex->Release();
    if (res) res->Release();
    rtv->Release();
}
