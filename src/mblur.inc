// ---------------------------------------------------------------- 2.2.0-dev.529: our motion blur (NewLook.hlsl PS_Mb*)
// 2.2.0-dev.533: the photo mode's only (the author: "not in the game, only for photos, not replacing the game's"): MbPhoto,
// on the finished picture in PhotoPass (linear for the mix: ToLin / ToDisp), in PS_PhotoBlur's place. The game's MB pass is
// left alone (MbBefore / MbAfter no longer called; kept below with the notes on how it went: HD Effects swaps the game's MB
// shader after the first frame, dev.532's counts)
// The game's MotionBlurPixel pass is its tone mapping with 2 taps of a camera streak; HD Effects' MotionBlurStrength (5
// here) stretches them: the hatched, stepped streaks, ragged trees (the hub, its frame 69). Its streak is x the HDR
// scene's alpha (its code: NewLook_mb.txt). So right before its draw ours goes into that scene: McGuire 2012's
// reconstruction (each pixel's streak from the depth and the camera records, the player's car by its own motion, the
// traffic by theirs; the longest per tile, per 3 x 3 tiles; jittered taps with a soft depth test; the player's wheels
// spun), alpha 0: the game's draw then tones ours without its own streak; the alpha put back after it (PS_MbAlpha).
// A game MB shader whose code is not the known one: left alone (the log says so).
static const int P_MB = 789;   // 789 on, 790 shutter (deg), 791 longest streak (% of the height), 792 taps, 793 wheels, 794 other cars, 795 soft depth (%), 796 wheel spin (x), 797 the streaks shown
static ID3D11PixelShader* g_mbGamePS[16];
static bool g_mbGameOk[16];
static ID3D11RenderTargetView* g_mbOut[4];   // 2.2.0-dev.531: the MB passes' targets this frame (their alpha due back)
static int g_mbOutN, g_mbDraws;
static unsigned g_mbN[11];   // 2.2.0-dev.532: the log's counts (MbBefore)
static int g_mbGameSlot[16];       // 2.2.0-dev.530: its source's texture slot (the streak x that alpha)
static ID3D11Texture2D* g_mbRtvTex; // (our view to write its source)
static ID3D11RenderTargetView* g_mbRtv;
static HalfRT g_mbVel, g_mbTile, g_mbNbr, g_mbWA, g_mbWB, g_mbWB2;   // (dev.536: WB / WB2 swapped each frame)
static ID3D11Texture2D* g_mbSrcT;
static ID3D11ShaderResourceView* g_mbSrc;
static UINT g_mbW, g_mbH, g_mbK;
static DXGI_FORMAT g_mbFmt;
static ID3D11Buffer* g_cbMb;
static ID3D11BlendState* g_bsMbA;   // the alpha only
static double g_mbLastT;
static float g_mbDt = 1.0f / 60;
static const int kMbTW = 8, kMbTH = 8, kMbCars = 12, kMbCb = 800;

// at the game's shader creation (NameShader): its MB shaders, their code checked (and kept in NewLook_mb.txt)
static void MbNote(const void* code, SIZE_T size, ID3D11PixelShader* ps, const char* name)
{
    if (!strstr(name, "MotionBlurPixe")) return;
    typedef HRESULT(WINAPI* DisFn)(LPCVOID, SIZE_T, UINT, LPCSTR, ID3DBlob**);
    static DisFn dis;
    static int dumped;
    if (!dis) { HMODULE m = GetModuleHandleA("d3dcompiler_47.dll"); if (!m) m = LoadLibraryA("d3dcompiler_47.dll"); if (m) dis = (DisFn)GetProcAddress(m, "D3DDisassemble"); }
    bool ok = false;
    int slot = -1;
    ID3DBlob* b = 0;
    if (dis && SUCCEEDED(dis(code, size, 0, 0, &b)) && b) {
        const char* s = (const char*)b->GetBufferPointer();
        // its streak x the source's alpha, that alpha its output's. Two kinds seen: (a) DbgSkipPS dumps: the light
        // accumulation at t1, 2 taps, tone mapping in it; (b) the live game's (2.2.0-dev.530: dev.529 knew only (a)):
        // GenericSamplerB (t0 in both of its variants) the scene, 6 taps each x its alpha, GenericSamplerA over it
        if (strstr(s, "lightAccumulationBufferSampler") && strstr(s, "sample r1.xyzw, v1.xyxx, t1.xyzw") &&
            strstr(s, "mul r0.yz, r0.yyzy, r1.wwww") && strstr(s, "mov o0.w, r1.w")) slot = 1;
        else {
            const char* g = strstr(s, "// GenericSamplerB ");   // (its texture's line: the sampler's comes first)
            const char* nl = 0;
            const char* tx = 0;
            while (g) {
                nl = strchr(g, '\n');
                tx = strstr(g, " texture ");
                if (tx && nl && tx < nl) break;
                g = strstr(g + 1, "// GenericSamplerB ");
            }
            if (g && tx && nl && tx < nl) {
                const char* tp = tx;
                while (tp < nl && !(tp[0] == ' ' && tp[1] == 't' && tp[2] >= '0' && tp[2] <= '9')) ++tp;
                int n = tp < nl ? atoi(tp + 2) : -1;
                char a[64], b[64];
                sprintf(a, "sample r0.xyzw, v1.xyxx, t%d.xyzw", n);
                sprintf(b, "r0.wwww, r1.xyzw");
                if (n >= 0 && n < 8 && strstr(s, a) && strstr(s, b) && strstr(s, "mov o0.w, r0.w")) slot = n;
            }
        }
        ok = slot >= 0;
        if (dumped < 8) {
            char p[MAX_PATH];
            sprintf(p, "%sNewLook_mb.txt", g_dir);
            FILE* f = fopen(p, dumped ? "a" : "w");
            if (f) { fprintf(f, "==== the game's motion blur shader %p (%s): %s (source t%d)\n", ps, name, ok ? "known: ours goes in" : "unknown: the game's own kept", slot);
                     fwrite(s, 1, b->GetBufferSize() - 1, f); fclose(f); }
            ++dumped;
        }
        b->Release();
    }
    LONG k = InterlockedIncrement(&g_mbGameN) - 1;
    if (k < 16) { g_mbGameOk[k] = ok; g_mbGameSlot[k] = slot; g_mbGamePS[k] = ps; } else g_mbGameN = 16;
    Log("motion blur: the game's shader %p %s, source t%d", ps, ok ? "known (ours in its place)" : "of unknown code (left as the game's)", slot);
}
static int MbGameSlot(ID3D11PixelShader* ps)   // its source's slot; -1 not a known MB shader
{
    LONG n = g_mbGameN;
    for (LONG k = 0; k < n && k < 16; ++k) if (g_mbGamePS[k] == ps) return g_mbGameOk[k] ? g_mbGameSlot[k] : -1;
    return -1;
}
static void MbFree()
{
    FreeRT(g_mbVel); FreeRT(g_mbTile); FreeRT(g_mbNbr); FreeRT(g_mbWA); FreeRT(g_mbWB); FreeRT(g_mbWB2);
    if (g_mbSrc) g_mbSrc->Release();
    if (g_mbSrcT) g_mbSrcT->Release();
    g_mbSrc = 0; g_mbSrcT = 0;
    g_mbW = g_mbH = g_mbK = 0;
}
static bool MbEnsure(UINT W, UINT H, UINT K, const D3D11_TEXTURE2D_DESC& sd, DXGI_FORMAT vf)
{
    if (!g_cbMb) {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = kMbCb; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_cbMb))) { g_cbMb = 0; return false; }
    }
    if (!g_bsMbA) {
        D3D11_BLEND_DESC bd = {};
        bd.RenderTarget[0].BlendEnable = FALSE;
        bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALPHA;
        if (FAILED(g_dev->CreateBlendState(&bd, &g_bsMbA))) { g_bsMbA = 0; return false; }
    }
    if (g_mbW == W && g_mbH == H && g_mbK == K && g_mbFmt == vf && (g_mbSrc || vf == DXGI_FORMAT_UNKNOWN)) return true;   // (dev.533: UNKNOWN: no source copy, the photo mode's)
    MbFree();
    UINT tx = (W + K - 1) / K, ty = (H + K - 1) / K;
    D3D11_TEXTURE2D_DESC d = sd;
    d.MipLevels = 1; d.ArraySize = 1; d.SampleDesc.Count = 1; d.SampleDesc.Quality = 0;
    d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags = 0; d.MiscFlags = 0;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = vf; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1;
    bool ok = MakeRT(g_mbVel, W, H, DXGI_FORMAT_R16G16B16A16_FLOAT, false) && MakeRT(g_mbTile, tx, ty, DXGI_FORMAT_R16G16B16A16_FLOAT, false) &&
              MakeRT(g_mbNbr, tx, ty, DXGI_FORMAT_R16G16B16A16_FLOAT, false) && MakeRT(g_mbWA, 4 * kMbTW, kMbTH, DXGI_FORMAT_R32G32B32A32_FLOAT, false) &&
              MakeRT(g_mbWB, 4, 1, DXGI_FORMAT_R32G32B32A32_FLOAT, false) && MakeRT(g_mbWB2, 4, 1, DXGI_FORMAT_R32G32B32A32_FLOAT, false) &&
              (vf == DXGI_FORMAT_UNKNOWN || (SUCCEEDED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_mbSrcT)) && SUCCEEDED(g_dev->CreateShaderResourceView(g_mbSrcT, &sv, &g_mbSrc))));
    if (!ok) { MbFree(); Log("motion blur: its targets failed (%ux%u)", W, H); return false; }
    g_mbW = W; g_mbH = H; g_mbK = K; g_mbFmt = vf;
    Log("motion blur: targets %ux%u, tiles %ux%u of %u px (scene format %d)", W, H, tx, ty, K, (int)sd.Format);
    return true;
}

// one full-screen pass of ours (the state set by MbBefore / MbAfter)
static void MbDraw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, UINT w, UINT h, ID3D11PixelShader* ps)
{
    D3D11_VIEWPORT vp = { 0, 0, (float)w, (float)h, 0, 1 };
    OmSet(ctx, 1, &rtv, 0);
    ctx->RSSetViewports(1, &vp);
    oPSSetShader(ctx, ps, 0, 0);
    oDraw(ctx, 4, 0);
    // 2.2.0-dev.534: its target unbound at once: dev.529-533 bound it as the next pass's input while still bound as this
    // one's output: D3D11 nulls such an input: every pass after read zeros (no streak, no wheel, no blur: the debug black)
    OmSet(ctx, 0, 0, 0);
}
// the game's state round our passes
struct MbSaved {
    ID3D11VertexShader* vs; ID3D11PixelShader* ps; ID3D11InputLayout* il; D3D11_PRIMITIVE_TOPOLOGY top;
    ID3D11BlendState* bl; FLOAT bf[4]; UINT bm; ID3D11DepthStencilState* ds; UINT ref; ID3D11RasterizerState* rs;
    ID3D11ShaderResourceView* srv[128]; ID3D11SamplerState* smp; ID3D11Buffer *vcb, *pcb3, *pcb13;
    ID3D11RenderTargetView* rtv[8]; ID3D11DepthStencilView* dsv; D3D11_VIEWPORT vp[16]; UINT nVp;
};
static void MbSave(ID3D11DeviceContext* ctx, MbSaved& s)
{
    memset(&s, 0, sizeof(s));
    ctx->VSGetShader(&s.vs, 0, 0); ctx->PSGetShader(&s.ps, 0, 0);
    ctx->IAGetInputLayout(&s.il); ctx->IAGetPrimitiveTopology(&s.top);
    ctx->OMGetBlendState(&s.bl, s.bf, &s.bm); ctx->OMGetDepthStencilState(&s.ds, &s.ref); ctx->RSGetState(&s.rs);
    ctx->PSGetShaderResources(0, 128, s.srv); ctx->PSGetSamplers(0, 1, &s.smp);
    ctx->VSGetConstantBuffers(13, 1, &s.vcb); ctx->PSGetConstantBuffers(3, 1, &s.pcb3); ctx->PSGetConstantBuffers(13, 1, &s.pcb13);
    ctx->OMGetRenderTargets(8, s.rtv, &s.dsv);
    s.nVp = 16; ctx->RSGetViewports(&s.nVp, s.vp);
}
static void MbRestore(ID3D11DeviceContext* ctx, MbSaved& s)
{
    ID3D11ShaderResourceView* none[128] = {};
    ctx->PSSetShaderResources(0, 128, none);
    OmSet(ctx, 8, s.rtv, s.dsv);
    ctx->RSSetViewports(s.nVp, s.vp);
    ctx->VSSetShader(s.vs, 0, 0); oPSSetShader(ctx, s.ps, 0, 0);
    ctx->IASetInputLayout(s.il); ctx->IASetPrimitiveTopology(s.top);
    ctx->OMSetBlendState(s.bl, s.bf, s.bm); ctx->OMSetDepthStencilState(s.ds, s.ref); ctx->RSSetState(s.rs);
    ctx->PSSetShaderResources(0, 128, s.srv); PsSmp(ctx, 0, 1, &s.smp);
    ctx->VSSetConstantBuffers(13, 1, &s.vcb); ctx->PSSetConstantBuffers(3, 1, &s.pcb3); ctx->PSSetConstantBuffers(13, 1, &s.pcb13);
    IUnknown* rel[] = { s.vs, s.ps, s.il, s.bl, s.ds, s.rs, s.smp, s.vcb, s.pcb3, s.pcb13, s.dsv };
    for (int i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); ++i) if (rel[i]) rel[i]->Release();
    for (int i = 0; i < 8; ++i) if (s.rtv[i]) s.rtv[i]->Release();
    for (int i = 0; i < 128; ++i) if (s.srv[i]) s.srv[i]->Release();
}
static void MbCommon(ID3D11DeviceContext* ctx)
{
    float rect[4] = { -1, 1, 2, 2 };
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ctx->Map(g_cbText, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, rect, 16); ctx->Unmap(g_cbText, 0); }
    ctx->VSSetShader(g_vsText, 0, 0);
    ctx->VSSetConstantBuffers(13, 1, &g_cbText);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    ctx->OMSetDepthStencilState(0, 0);
    ctx->RSSetState(g_rsNoCull);
    PsSmp(ctx, 0, 1, &g_sText);
    ID3D11ShaderResourceView* none[128] = {};
    ctx->PSSetShaderResources(0, 128, none);
}

static void MbFlush(ID3D11DeviceContext* ctx);
// right before the game's MB draw (BeforeDraw)
static void MbBefore(ID3D11DeviceContext* ctx)
{
    if (!g_mbGameN || !Immediate(ctx)) return;
    int slot = MbGameSlot(g_lastPS);
    // 2.2.0-dev.532: why it does not run (dev.531 ran one frame, then nothing said): counts, each 10 s
    {
        static DWORD next;
        DWORD now = GetTickCount();
        if (!next) next = now + 10000;
        if ((LONG)(now - next) >= 0) {
            next = now + 10000;
            Log("motion blur: last 10 s: game MB draws %u (+%u of its post shaders), ours %u; skipped: done %u, off %u (enabled %d, setting %.0f), shaders %u, not ready %u, no source %u, no fit %u, other %u",
                g_mbN[0], g_mbN[9], g_mbN[1], g_mbN[2], g_mbN[3], g_enabled ? 1 : 0, g_p[P_MB].v, g_mbN[4], g_mbN[5], g_mbN[6], g_mbN[7], g_mbN[8]);
            memset(g_mbN, 0, sizeof(g_mbN));
        }
        if (slot >= 0) ++g_mbN[0];
        else for (int k = 0; k < 16 && g_postPS[k]; ++k) if (g_postPS[k] == g_lastPS && !g_mbN[10]) { ++g_mbN[9]; break; }
    }
    // 2.2.0-dev.531: the alpha back only at the first draw after the game's MB passes (dev.529/530 put it back right
    // after the first: a second MB pass then drew the game's own streak over ours: the hatching in the photo mode)
    if (g_mbArmed && slot < 0) { MbFlush(ctx); return; }
    if (slot < 0) return;
    if (g_mbDone == g_frame + 1) { ++g_mbN[2]; return; }
    if (!g_enabled || g_p[P_MB].v < 0.5f) { ++g_mbN[3]; return; }
    if (!g_psMbVel || !g_psMbTile || !g_psMbNbr || !g_psMbWheelA || !g_psMbWheelB || !g_psMbGather || !g_psMbAlpha || !g_vsText || !g_cbText) { ++g_mbN[4]; return; }
    int cur = g_frame & 1;
    bool photo = g_phOn && g_ph.active;
    static DWORD said;
    bool camOk = g_camFrame[cur] == g_frame + 1 && (photo || g_camFrame[cur ^ 1] == g_frame);
    if (g_air.frame != g_frame || !g_air.depth || !camOk) {
        if (GetTickCount() - said > 10000) { said = GetTickCount();
            Log("motion blur: not drawn (depth %d, camera records %d)", g_air.frame == g_frame && g_air.depth, camOk); }
        ++g_mbN[5];
        return;
    }
    // its source (2.2.0-dev.530: whatever the game binds there, a float texture the depth's size; dev.529 wanted it to be
    // the air's scene)
    ID3D11ShaderResourceView* ss = 0;
    ctx->PSGetShaderResources(slot, 1, &ss);
    if (!ss) { ++g_mbN[6]; return; }
    D3D11_SHADER_RESOURCE_VIEW_DESC svd;
    ss->GetDesc(&svd);
    ID3D11Resource* rs = 0;
    ss->GetResource(&rs);
    ss->Release();
    ID3D11Texture2D* src = 0;
    if (rs) { rs->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&src); rs->Release(); }
    if (!src) { ++g_mbN[6]; return; }
    D3D11_TEXTURE2D_DESC sd;
    src->GetDesc(&sd);
    D3D11_TEXTURE2D_DESC dd = {};
    {
        ID3D11Resource* dr = 0; g_air.depth->GetResource(&dr);
        ID3D11Texture2D* dt = 0; if (dr) { dr->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&dt); dr->Release(); }
        if (dt) { dt->GetDesc(&dd); dt->Release(); }
    }
    bool fit = sd.SampleDesc.Count == 1 && svd.ViewDimension == D3D11_SRV_DIMENSION_TEXTURE2D && (sd.BindFlags & D3D11_BIND_RENDER_TARGET) &&
               sd.Width == dd.Width && sd.Height == dd.Height;
    if (fit && g_mbRtvTex != src) {
        if (g_mbRtv) g_mbRtv->Release();
        g_mbRtv = 0; g_mbRtvTex = 0;
        D3D11_RENDER_TARGET_VIEW_DESC rd = {};
        rd.Format = svd.Format; rd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D; rd.Texture2D.MipSlice = svd.Texture2D.MostDetailedMip;
        if (SUCCEEDED(g_dev->CreateRenderTargetView(src, &rd, &g_mbRtv))) g_mbRtvTex = src;
        else { g_mbRtv = 0; Log("motion blur: no view to write its source (format %d)", (int)svd.Format); }
        Log("motion blur: its source %ux%u format %d (t%d, the air's scene: %d)", sd.Width, sd.Height, (int)svd.Format, slot, src == g_air.scene);
    }
    if (!fit || g_mbRtvTex != src || !g_mbRtv) {
        if (GetTickCount() - said > 10000) { said = GetTickCount();
            Log("motion blur: its source does not fit (%ux%u, depth %ux%u, samples %u, rt %d): left as the game's", sd.Width, sd.Height, dd.Width, dd.Height,
                sd.SampleDesc.Count, (sd.BindFlags & D3D11_BIND_RENDER_TARGET) != 0); }
        src->Release();
        ++g_mbN[7];
        return;
    }
    src->Release();   // (held by the game; g_mbRtvTex only compared)
    UINT W = sd.Width, H = sd.Height;
    bool photoNow = g_phOn && g_ph.active;
    float maxPx = (photoNow ? (g_p[P_PHOTO + 5].v < 25.0f ? g_p[P_PHOTO + 5].v : 25.0f) : g_p[P_MB + 2].v) * 0.01f * H;   // (dev.531: the photo mode's own longest streak)
    UINT K = (UINT)ceilf(maxPx * 0.5f);
    if (K < 4) K = 4;
    if (!MbEnsure(W, H, K, sd, svd.Format)) { ++g_mbN[8]; return; }
    CpuTimer cpu;
    double now = NowS();
    if (g_mbLastT > 0) { float dt = (float)(now - g_mbLastT); if (dt > 0.002f && dt < 0.2f) g_mbDt += (dt - g_mbDt) * 0.2f; }
    g_mbLastT = now;
    g_mbDone = g_frame + 1;

    // the constants (PhotoCB's layout: Ph0..5, then Mb)
    float c[kMbCb / 4] = {};
    float* mb = c + 24;
    float shut = g_p[P_MB + 1].v / 360.0f;
    bool car = PhotoCarKnown();
    bool gpuMat = g_playerGpuFrame == g_frame + 1;
    c[8] = 1.0f / W; c[9] = 1.0f / H; c[10] = gpuMat ? 1.0f : 0.0f; c[11] = car ? 1.0f : 0.0f;
    c[12] = g_playerMat[0]; c[13] = g_playerMat[1]; c[14] = g_playerMat[2];
    c[16] = g_playerMat[8]; c[17] = g_playerMat[9]; c[18] = g_playerMat[10];
    c[20] = g_playerMat[12]; c[21] = g_playerMat[13]; c[22] = g_playerMat[14];
    int taps = (int)(g_p[P_MB + 3].v + 0.5f);
    if (taps < 4) taps = 4;
    if (taps > 32) taps = 32;
    mb[0] = (float)W; mb[1] = (float)H; mb[2] = (float)K; mb[3] = (float)taps;
    mb[4] = shut; mb[5] = photo ? 1.0f : 0.0f;
    bool wheels = g_p[P_MB + 4].v > 0.5f && car && g_carMaskSrv && g_carMaskFrame == g_frame + 1;
    mb[6] = wheels ? 1.0f : 0.0f;
    float spin = 0;
    if (photo) {   // (the photo mode's own: a camera riding with the car, its shutter)
        if (g_p[P_PHOTO + 3].v > 0.5f) {
            float s = g_p[P_PHOTO + 4].v > 0.5f ? g_p[P_PHOTO + 4].v : 60.0f;
            for (int j = 0; j < 3; ++j) mb[12 + j] = g_ph.carVel[j] / s;
            spin = sqrtf(mb[12] * mb[12] + mb[13] * mb[13] + mb[14] * mb[14]);
        }
    } else {
        unsigned gap = g_playerSeen - g_playerSeenOld;
        if (car && g_playerSeenOld && gap >= 1 && gap <= 4) {
            float v2 = 0;
            for (int j = 0; j < 3; ++j) { float v = (g_playerMat[12 + j] - g_playerMatOld[12 + j]) / gap; v2 += v * v; }
            if (v2 < 9.0f) spin = sqrtf(v2) * shut;   // (over 3 m a frame: a reset)
        }
    }
    spin *= g_p[P_MB + 7].v;   // (796: the discs' radial blur, x)
    mb[8] = spin; mb[9] = g_p[P_MB + 6].v * 0.01f; mb[10] = g_p[P_MB + 8].v;   // (797: the streaks shown)
    mb[16] = (float)((W + K - 1) / K); mb[17] = (float)((H + K - 1) / K); mb[18] = (float)kMbTW; mb[19] = (float)kMbTH;
    int nc = 0;
    if (!photo && g_p[P_MB + 5].v > 0.5f && g_camKnown) {   // the traffic's own motion (cars followed: carlights.inc)
        bool used[kCars] = {};
        while (nc < kMbCars) {
            int best = -1;
            float bd = 150.0f * 150.0f;
            for (int t = 0; t < g_carN; ++t) {
                if (used[t] || g_frame - g_car[t].seen > 10 || now - g_car[t].t > 0.6) continue;
                float d2 = Dist2(g_car[t].p, g_cam[3]);
                if (d2 < bd) { bd = d2; best = t; }
            }
            if (best < 0) break;
            used[best] = true;
            const Car& C = g_car[best];
            float* q = mb + 32 + nc * 12;
            q[0] = C.p[0]; q[1] = C.p[1]; q[2] = C.p[2]; q[3] = 1.0f;
            q[4] = C.z[0]; q[5] = C.z[1]; q[6] = C.z[2]; q[7] = 2.45f;
            for (int j = 0; j < 3; ++j) q[8 + j] = C.v[j] * g_mbDt;
            q[11] = 1.7f;
            ++nc;
        }
    }
    mb[7] = (float)nc;
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_cbMb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { ++g_mbN[8]; return; }
    memcpy(m.pData, c, sizeof(c));
    ctx->Unmap(g_cbMb, 0);

    ProfMark(ctx, PR_MBLUR, 0);
    MbSaved s;
    MbSave(ctx, s);
    ctx->CopySubresourceRegion(g_mbSrcT, 0, 0, 0, 0, g_mbRtvTex, svd.Texture2D.MostDetailedMip, 0);
    MbCommon(ctx);
    ctx->PSSetConstantBuffers(3, 1, &g_cbMb);
    ctx->PSSetConstantBuffers(13, 1, &g_rainCb);
    ID3D11ShaderResourceView* pm = gpuMat ? g_playerGpuSrv : 0;
    ID3D11ShaderResourceView* mask = g_carMaskSrv && g_carMaskFrame == g_frame + 1 ? g_carMaskSrv : 0;
    ID3D11ShaderResourceView* none = 0;
    ctx->PSSetShaderResources(17, 1, &g_air.depth);
    ctx->PSSetShaderResources(28, 1, g_camFrame[cur ^ 1] == g_frame ? &g_camRec[cur ^ 1].srv : &none);
    ctx->PSSetShaderResources(77, 1, &pm);
    ctx->PSSetShaderResources(79, 1, &g_camRec[cur].srv);
    ctx->PSSetShaderResources(120, 1, &mask);
    UINT tx = (W + K - 1) / K, ty = (H + K - 1) / K;
    MbDraw(ctx, g_mbVel.rtv, W, H, g_psMbVel);
    ctx->PSSetShaderResources(3, 1, &g_mbVel.srv);
    MbDraw(ctx, g_mbTile.rtv, tx, ty, g_psMbTile);
    ctx->PSSetShaderResources(10, 1, &g_mbTile.srv);
    MbDraw(ctx, g_mbNbr.rtv, tx, ty, g_psMbNbr);
    ctx->PSSetShaderResources(11, 1, &g_mbNbr.srv);
    if (wheels) {
        MbDraw(ctx, g_mbWA.rtv, 4 * kMbTW, kMbTH, g_psMbWheelA);
        ctx->PSSetShaderResources(13, 1, &g_mbWA.srv);
        MbDraw(ctx, g_mbWB.rtv, 4, 1, g_psMbWheelB);
        ctx->PSSetShaderResources(14, 1, &g_mbWB.srv);
    }
    ctx->PSSetShaderResources(0, 1, &g_mbSrc);
    MbDraw(ctx, g_mbRtv, W, H, g_psMbGather);
    MbRestore(ctx, s);
    ProfMark(ctx, PR_MBLUR, 1);
    g_mbArmed = g_frame + 1;
    ++g_mbN[1];
    static DWORD told;
    if (GetTickCount() - told > 30000) { told = GetTickCount();
        Log("motion blur: ours %ux%u, %s, shutter %.0f deg, streaks up to %u px, %d taps, wheels %d, cars %d, frame %.1f ms, CPU %.3f ms",
            W, H, photo ? "photo" : "driving", g_p[P_MB + 1].v, 2 * K, taps, wheels ? 1 : 0, nc, g_mbDt * 1000, (NowS() - now) * 1000); }
}
// after each game MB draw (AfterDraw): its target noted (2.2.0-dev.531: the alpha goes back later, MbFlush)
static void MbAfter(ID3D11DeviceContext* ctx)
{
    if (g_mbArmed != g_frame + 1 || !Immediate(ctx) || MbGameSlot(g_lastPS) < 0) return;
    ++g_mbDraws;
    ID3D11RenderTargetView* r = 0;
    ctx->OMGetRenderTargets(1, &r, 0);
    if (!r) return;
    for (int i = 0; i < g_mbOutN; ++i) if (g_mbOut[i] == r) { r->Release(); return; }
    if (g_mbOutN < 4) g_mbOut[g_mbOutN++] = r; else r->Release();
}
// the first game draw after them (BeforeDraw): the source's alpha back in it and in the MB passes' targets
static void MbFlush(ID3D11DeviceContext* ctx)
{
    bool now = g_mbArmed == g_frame + 1;
    g_mbArmed = 0;
    if (now && g_mbSrc) {
        MbSaved s;
        MbSave(ctx, s);
        MbCommon(ctx);
        ctx->OMSetBlendState(g_bsMbA, 0, 0xffffffff);
        ctx->PSSetShaderResources(0, 1, &g_mbSrc);
        for (int i = 0; i < g_mbOutN; ++i) {
            ID3D11Resource* r = 0;
            g_mbOut[i]->GetResource(&r);
            ID3D11Texture2D* t = 0;
            if (r) r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t);
            D3D11_TEXTURE2D_DESC td = {};
            if (t) t->GetDesc(&td);
            if (t && t != g_mbRtvTex && td.Width == g_mbW && td.Height == g_mbH && td.SampleDesc.Count == 1) MbDraw(ctx, g_mbOut[i], g_mbW, g_mbH, g_psMbAlpha);
            if (t) t->Release();
            if (r) r->Release();
        }
        if (g_mbRtv) MbDraw(ctx, g_mbRtv, g_mbW, g_mbH, g_psMbAlpha);
        MbRestore(ctx, s);
    }
    static DWORD said;
    static int lastN = -1;
    if (now && (g_mbDraws != lastN || GetTickCount() - said > 30000)) { said = GetTickCount(); lastN = g_mbDraws;
        Log("motion blur: the game's MB draws this frame %d, their targets %d", g_mbDraws, g_mbOutN); }
    for (int i = 0; i < g_mbOutN; ++i) g_mbOut[i]->Release();
    g_mbOutN = 0; g_mbDraws = 0;
}

// 2.2.0-dev.533: the photo mode's motion blur (PhotoPass, the game's last post pass drawn): rtv the picture, res / mip its
// texture; the photo's shutter (433) and longest streak (434, at most 25 %); the car sharp, the world streaked by the car's
// travel over the shutter, the wheels spun. false: not drawn (PS_PhotoBlur then)
static HalfRT g_mbHist; static UINT g_mbHistW, g_mbHistH;   // 2.2.0-dev.538: a still photo's average (dev.539: kept here)
static bool MbPhoto(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, ID3D11Resource* res, UINT mip, UINT W, UINT H)
{
    if (!g_psMbVel || !g_psMbTile || !g_psMbNbr || !g_psMbWheelA || !g_psMbWheelB || !g_psMbGather || !g_vsText || !g_cbText || !g_gradeTex || !g_gradeSrv) return false;
    int cur = g_frame & 1;
    if (g_air.frame != g_frame || !g_air.depth || g_camFrame[cur] != g_frame + 1) return false;
    float lp = g_p[P_PHOTO + 5].v < 25.0f ? g_p[P_PHOTO + 5].v : 25.0f;
    UINT K = (UINT)ceilf(lp * 0.01f * H * 0.5f);
    if (K < 4) K = 4;
    D3D11_TEXTURE2D_DESC sd = {};
    if (!MbEnsure(W, H, K, sd, DXGI_FORMAT_UNKNOWN)) return false;
    float c[kMbCb / 4] = {};
    float* mb = c + 24;
    bool car = PhotoCarKnown();
    bool gpuMat = g_playerGpuFrame == g_frame + 1;
    c[8] = 1.0f / W; c[9] = 1.0f / H; c[10] = gpuMat ? 1.0f : 0.0f; c[11] = car ? 1.0f : 0.0f;
    c[12] = g_playerMat[0]; c[13] = g_playerMat[1]; c[14] = g_playerMat[2];
    c[16] = g_playerMat[8]; c[17] = g_playerMat[9]; c[18] = g_playerMat[10];
    c[20] = g_playerMat[12]; c[21] = g_playerMat[13]; c[22] = g_playerMat[14];
    int taps = (int)(g_p[P_MB + 3].v + 0.5f);
    if (taps < 4) taps = 4;
    if (taps > 32) taps = 32;
    mb[0] = (float)W; mb[1] = (float)H; mb[2] = (float)K; mb[3] = (float)taps;
    mb[4] = 0; mb[5] = 1;
    bool wheels = g_p[P_MB + 4].v > 0.5f && car && g_carMaskSrv && g_carMaskFrame == g_frame + 1;
    mb[6] = wheels ? 1.0f : 0.0f;
    float s = g_p[P_PHOTO + 4].v > 0.5f ? g_p[P_PHOTO + 4].v : 60.0f;
    for (int j = 0; j < 3; ++j) mb[12 + j] = g_ph.carVel[j] / s;
    // 2.2.0-dev.538: a still photo (time stopped, the camera and the settings as last frame) averages its frames, each
    // with another jitter (Mb[3].w): the grain of the taps gone in a second (n up to 31)
    // 2.2.0-dev.540: a frame's creep allowed (DroneCam's "stopped" at 1e-4: the car and a following camera move ~0.1 mm a
    // frame; dev.538/539 took that for a change each frame: no average at 0.0001, the author's choice since 0 jerks the
    // camera): per frame up to 2 mm and a turn of 2e-4; the kept average reused only while the drift since the last pass
    // is under 3 mm
    static float lastCam[16], lastCar[3], drift; static double lastKey; static unsigned lastF; static int accN;
    double key = W * 7.0 + H * 13.0;
    for (int k = 429; k <= 437; ++k) key += g_p[k].v * (k - 400);
    for (int k = 789; k <= 798; ++k) key += g_p[k].v * (k - 700);
    float step = 0.0f;
    for (int k = 0; k < 3; ++k) { float d = g_ph.carPos[k] - lastCar[k]; step += d * d; }
    for (int k = 0; k < 3; ++k) { float d = g_cam[3][k] - lastCam[12 + k]; step += d * d; }
    step = sqrtf(step);
    bool still = g_timeMul <= 0.0f && key == lastKey && g_frame == lastF + 1 && step < 0.002f;
    for (int k = 0; k < 12 && still; ++k) if (fabsf((&g_cam[0][0])[k] - lastCam[k]) > 2e-4f * (1.0f + fabsf(lastCam[k]))) still = false;
    memcpy(lastCam, &g_cam[0][0], sizeof(lastCam)); memcpy(lastCar, g_ph.carPos, sizeof(lastCar)); lastKey = key; lastF = g_frame;
    drift = still ? drift + step : 0.0f;
    int accMax = (int)(g_p[798].v + 0.5f) - 1;   // (2.2.0-dev.539: its setting; dev.538: 31)
    if (accMax < 0) accMax = 0;
    int prevN = accN;
    accN = still ? (accN < accMax ? accN + 1 : accMax) : 0;
    // 2.2.0-dev.539: the average full and nothing changed: the blur not worked out again, the kept one put on (the author:
    // the fps fell in the photo mode: every pass ran each frame of a still photo)
    bool reuse = still && accMax > 0 && prevN == accMax && g_mbHist.rtv && g_mbHistW == W && g_mbHistH == H;
    reuse = reuse && drift < 0.003f;
    if (!reuse) drift = 0.0f;   // (dev.540: a pass now: the drift from here)
    mb[15] = (float)accN;
    float spin = sqrtf(mb[12] * mb[12] + mb[13] * mb[13] + mb[14] * mb[14]) * g_p[P_MB + 7].v;
    mb[8] = spin; mb[9] = g_p[P_MB + 6].v * 0.01f; mb[10] = g_p[P_MB + 8].v; mb[11] = 1;   // (Mb[2].w: the finished picture)
    mb[16] = (float)((W + K - 1) / K); mb[17] = (float)((H + K - 1) / K); mb[18] = (float)kMbTW; mb[19] = (float)kMbTH;
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_cbMb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
    memcpy(m.pData, c, sizeof(c));
    ctx->Unmap(g_cbMb, 0);
    CpuTimer cpu;
    ProfMark(ctx, PR_MBLUR, 0);
    MbSaved sv;
    MbSave(ctx, sv);
    ctx->CopySubresourceRegion(g_gradeTex, 0, 0, 0, 0, res, mip, 0);
    MbCommon(ctx);
    if (reuse && g_psMbAlpha) {
        ctx->PSSetConstantBuffers(3, 1, &g_cbMb);
        ctx->PSSetShaderResources(0, 1, &g_gradeSrv);
        ctx->PSSetShaderResources(3, 1, &g_mbHist.srv);
        MbDraw(ctx, rtv, W, H, g_psMbAlpha);
        MbRestore(ctx, sv);
        ProfMark(ctx, PR_MBLUR, 1);
        return true;
    }
    ctx->PSSetConstantBuffers(3, 1, &g_cbMb);
    ctx->PSSetConstantBuffers(13, 1, &g_rainCb);
    ID3D11ShaderResourceView* pm = gpuMat ? g_playerGpuSrv : 0;
    ID3D11ShaderResourceView* mask = g_carMaskSrv && g_carMaskFrame == g_frame + 1 ? g_carMaskSrv : 0;
    ctx->PSSetShaderResources(17, 1, &g_air.depth);
    ctx->PSSetShaderResources(77, 1, &pm);
    ctx->PSSetShaderResources(79, 1, &g_camRec[cur].srv);
    ctx->PSSetShaderResources(120, 1, &mask);
    UINT tx = (W + K - 1) / K, ty = (H + K - 1) / K;
    MbDraw(ctx, g_mbVel.rtv, W, H, g_psMbVel);
    ctx->PSSetShaderResources(3, 1, &g_mbVel.srv);
    MbDraw(ctx, g_mbTile.rtv, tx, ty, g_psMbTile);
    ctx->PSSetShaderResources(10, 1, &g_mbTile.srv);
    MbDraw(ctx, g_mbNbr.rtv, tx, ty, g_psMbNbr);
    ctx->PSSetShaderResources(11, 1, &g_mbNbr.srv);
    if (wheels) {
        // 2.2.0-dev.536: the last frame's wheels kept (swapped), forgotten after a break (a new photo, another car)
        static unsigned lastF;
        HalfRT tmp = g_mbWB; g_mbWB = g_mbWB2; g_mbWB2 = tmp;
        if (g_frame - lastF > 3) { float z4[4] = {}; ctx->ClearRenderTargetView(g_mbWB2.rtv, z4); }
        lastF = g_frame;
        MbDraw(ctx, g_mbWA.rtv, 4 * kMbTW, kMbTH, g_psMbWheelA);
        ctx->PSSetShaderResources(13, 1, &g_mbWA.srv);
        ctx->PSSetShaderResources(15, 1, &g_mbWB2.srv);
        MbDraw(ctx, g_mbWB.rtv, 4, 1, g_psMbWheelB);
        ctx->PSSetShaderResources(14, 1, &g_mbWB.srv);
    }
    ctx->PSSetShaderResources(0, 1, &g_gradeSrv);
    {   // (2.2.0-dev.538: into the average (a blend by 1 / (n + 1)), then onto the picture)
        static ID3D11BlendState* bsAcc; static bool bsTried;
        HalfRT& hist = g_mbHist;
        if (hist.rtv && (g_mbHistW != W || g_mbHistH != H)) FreeRT(hist);
        if (!hist.rtv && MakeRT(hist, W, H, DXGI_FORMAT_R16G16B16A16_FLOAT, false)) { g_mbHistW = W; g_mbHistH = H; accN = 0; }
        if (!bsTried) {
            bsTried = true;
            D3D11_BLEND_DESC bd = {};
            bd.RenderTarget[0].BlendEnable = TRUE;
            bd.RenderTarget[0].SrcBlend = D3D11_BLEND_BLEND_FACTOR; bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_BLEND_FACTOR; bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
            bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO; bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
            bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
            if (FAILED(g_dev->CreateBlendState(&bd, &bsAcc))) bsAcc = 0;
        }
        if (hist.rtv && bsAcc && g_psMbAlpha) {
            float a = 1.0f / (accN + 1), bf[4] = { a, a, a, a };
            ctx->OMSetBlendState(bsAcc, bf, 0xffffffff);
            MbDraw(ctx, hist.rtv, W, H, g_psMbGather);
            ctx->OMSetBlendState(0, 0, 0xffffffff);
            ctx->PSSetShaderResources(3, 1, &hist.srv);
            MbDraw(ctx, rtv, W, H, g_psMbAlpha);
        } else MbDraw(ctx, rtv, W, H, g_psMbGather);
    }
    MbRestore(ctx, sv);
    ProfMark(ctx, PR_MBLUR, 1);
    static DWORD told;
    if (GetTickCount() - told > 30000) { told = GetTickCount();
        Log("motion blur (photo): %ux%u, car travel over the shutter %.2f m (1/%.0f s), streaks up to %u px, %d taps, wheels %d (x%.2f)",
            W, H, sqrtf(mb[12] * mb[12] + mb[13] * mb[13] + mb[14] * mb[14]), s, 2 * K, taps, wheels ? 1 : 0, g_p[P_MB + 7].v); }
    return true;
}
