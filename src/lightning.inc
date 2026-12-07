// ---------------------------------------------------------------- 2.2.0-dev.346: lightning (FX_PLAN.md item 1)
// Strikes come by chance while it rains hard (the weather's state: rain now x how stormy the kind is, its gusts), at
// LightningRate a minute in a full storm; LightningTest (a menu switch, back to off at once) makes one now. A strike is
// 2-5 strokes over 0.2-0.7 s (a sharp rise, a fast fall and a dimmer tail each), 0.4-15 km off: near ones bright on the
// ground, far ones lighting mostly the clouds.
// Out: g_lnScene (the flash's light on the scene now: LightCB P49.x, PS_Sun FlashLight), g_lnSky (the clouds' glow: SkyCB
// SK18.x, sky.inc; LightCB P47.z: PanoSky adds it to the reflected sky), g_lnDir (towards the bolt's top in the clouds,
// world, unit: P49.yzw / SK18.yzw), g_lnQuiet (seconds since the last flash: our eye adaptation holds still for a moment
// after it, autoexpo.inc; the sky panorama is not written meanwhile, newlook.cpp: the drops and puddles took the flash
// from it and let it fade over seconds, the user, dev.346).
// dev.347 (v2): the bolt (BoltDraw: a branching channel from the cloud base to the ground, drawn in the air pass as
// ribbons facing the eye, a few pixels wide, hidden behind the scene; the game's bloom makes it glow), LightningBolt (628).
// dev.348: two kinds: in the cloud (45 %: no bolt, 3-7 softer pulses over up to 1.2 s, each from another spot of the
// deck, the light mostly from above: g_lnDl 0.3) and to the ground (a bolt, its top in the cloud base (SkyCloudBase),
// crawlers along the base now and then, the light from the bolt: g_lnDl 0.9, shadows: PS_Sun FlashShadow); each strike
// its own strength (g_lnPow). g_lnDl (newlook.cpp): how much of the light comes from one spot (P49.yzw / SK18.yzw's length).
static const int P_LN = 625;   // 625 Lightning (strength, 0 off), 626 LightningRate (a minute in a storm), 627 LightningTest,
                               // 628 LightningBolt (dev.347: the bolt's brightness, 0 none)
struct LnStroke { float t0, peak, fall, dir[3]; };   // (dev.348: its fall (s), where it lights from)
static LnStroke g_lnStk[8];
static int g_lnKind = 1;        // dev.348: 0 in the cloud, 1 to the ground
static float g_lnPow = 1;       // dev.348: this strike's strength
static int g_lnStkN;
static float g_lnT = 1e9f;      // seconds since the strike began
static float g_lnNear;          // 0 far (15 km) .. 1 overhead
static float g_lnKm;
static float g_lnEnv;           // the strokes' envelope now (0 .. 1.5)
static unsigned g_lnRnd = 0x9e3779b9u;
static float LnRand() { g_lnRnd = g_lnRnd * 1664525u + 1013904223u; return (g_lnRnd >> 8) * (1.0f / 16777216.0f); }

// ---- the bolt (dev.347): points in the world (w: brightness; 0 = a break between strands)
static const int kBoMax = 384;   // (dev.348: 256 left out branches; NewLook.hlsl BoltCB BoP[384])
static float g_boP[kBoMax][4];
static int g_boN;
static float g_boEnd;           // when its last stroke began (s after the strike)
// a strand from a to b, 2^lev segments by midpoint displacement (rough: 0.2 x a segment's length, mostly sideways)
// (dev.351: into any list: the thunder's channel too)
static void BoStrandTo(float (*out)[4], int& cnt, int max, const float* a, const float* b, int lev, float w)
{
    int segs = 1 << lev;
    if (cnt + segs + 2 > max) return;
    static float p[129][3];
    for (int j = 0; j < 3; ++j) { p[0][j] = a[j]; p[segs][j] = b[j]; }
    for (int step = segs; step > 1; step >>= 1) {
        for (int s = 0; s < segs; s += step) {
            int m = s + step / 2;
            float d[3], l = 0;
            for (int j = 0; j < 3; ++j) { d[j] = p[s + step][j] - p[s][j]; l += d[j] * d[j]; }
            l = sqrtf(l);
            float r = 0.22f * l;
            for (int j = 0; j < 3; ++j) p[m][j] = (p[s][j] + p[s + step][j]) * 0.5f + (LnRand() - 0.5f) * 2 * r * (j == 1 ? 0.35f : 1.0f);
        }
    }
    if (cnt > 0) { float* q = out[cnt++]; q[0] = a[0]; q[1] = a[1]; q[2] = a[2]; q[3] = 0; }   // (the break)
    for (int s = 0; s <= segs; ++s) {
        float* q = out[cnt++];
        q[0] = p[s][0]; q[1] = p[s][1]; q[2] = p[s][2];
        q[3] = w * (1 - 0.6f * (float)s / segs * (w < 1 ? 1.0f : 0.0f));   // (a branch fades towards its end)
    }
}
static void BoStrand(const float* a, const float* b, int lev, float w) { BoStrandTo(g_boP, g_boN, kBoMax, a, b, lev, w); }

// dev.351: the thunder's channel: the bolt (its part in the cloud at full strength) and channels through the cloud
// (never drawn: a real flash runs kilometres along the cloud; the long rumble is theirs): 2-3 strands, 2-6 km
static const int kThPts = 1024;
static void ThunderFromStrike(float az, float km)
{
    if (!g_camKnown || g_p[629].v <= 0) return;
    static float sp[kThPts][4];
    int sn = 0;
    for (int i = 0; i < g_boN && sn < kThPts; ++i, ++sn) {
        for (int j = 0; j < 3; ++j) sp[sn][j] = g_boP[i][j];
        sp[sn][3] = g_boP[i][3] > 0 ? (g_boP[i][3] > 0.35f ? g_boP[i][3] : 0.35f) : 0;
    }
    const float* C = g_cam[3];
    float baseY = g_p[496].v > C[1] + 500 ? g_p[496].v : C[1] + 500;
    float org[3];
    if (g_lnKind && g_boN > 0) { for (int j = 0; j < 3; ++j) org[j] = g_boP[0][j]; }
    else { float dist = km * 1000; org[0] = C[0] + sinf(az) * dist; org[1] = baseY + 150 + 250 * LnRand(); org[2] = C[2] + cosf(az) * dist; }
    int ns = g_lnKind ? 2 + (LnRand() < 0.5f ? 1 : 0) : 3;
    for (int s = 0; s < ns; ++s) {
        float ang = LnRand() * 6.2831853f, len = 2000 + 4000 * LnRand();
        float e[3] = { org[0] + sinf(ang) * len, org[1] + (LnRand() - 0.5f) * 300, org[2] + cosf(ang) * len };
        if (e[1] < baseY + 50) e[1] = baseY + 50;
        BoStrandTo(sp, sn, kThPts, org, e, g_lnKind ? 6 : 7, 0.5f + 0.4f * LnRand());
    }
    ThunderQueue((const ThPt*)sp, sn, g_lnPow * (g_lnKind ? 1.0f : 0.75f), !g_lnKind);
}
static void BoMake(float az, float km)
{
    g_boN = 0;
    if (!g_camKnown) return;
    const float* C = g_cam[3];
    // (dev.348: the top 150-400 m into the cloud base (SkyCloudBase, world metres; at least 500 m over the camera), the
    // part in the cloud faded below; was 900-1500 m over the camera, under the clouds: the user, the sky not lit)
    float baseY = g_p[496].v > C[1] + 500 ? g_p[496].v : C[1] + 500;
    float dist = km * 1000, base = baseY + 150 + 250 * LnRand() - C[1];
    float top[3] = { C[0] + sinf(az) * dist, C[1] + base, C[2] + cosf(az) * dist };
    float sh = (LnRand() - 0.5f) * 0.25f * base;   // (the strike point off to a side of the top)
    float bot[3] = { top[0] + cosf(az) * sh, C[1] - 60, top[2] - sinf(az) * sh };
    BoStrand(top, bot, 7, 1.0f);
    int main = g_boN, nb = 2 + (int)(LnRand() * 2.99f);
    for (int b = 0; b < nb && main > 20; ++b) {
        const float* s = g_boP[4 + (int)(LnRand() * (main * 0.55f))];
        float len = base * (0.25f + 0.3f * LnRand()), ang = LnRand() * 6.2831853f;
        float e[3] = { s[0] + sinf(ang) * len * 0.7f, s[1] - len * (0.5f + 0.4f * LnRand()), s[2] + cosf(ang) * len * 0.7f };
        BoStrand(s, e, 5, 0.35f + 0.2f * LnRand());
    }
    // (dev.348) now and then 1-2 crawlers: long faint channels along the cloud base from near the top
    if (LnRand() < 0.5f) {
        int nc = 1 + (LnRand() < 0.4f ? 1 : 0);
        for (int c = 0; c < nc && main > 20; ++c) {
            const float* s = g_boP[1 + (int)(LnRand() * (main * 0.12f))];
            float len = 1500 + 2500 * LnRand(), ang = LnRand() * 6.2831853f;
            float e[3] = { s[0] + sinf(ang) * len, baseY - 40 - 80 * LnRand(), s[2] + cosf(ang) * len };
            BoStrand(s, e, 5, 0.3f + 0.15f * LnRand());
        }
    }
    // (dev.348) inside the cloud: dimmer the higher (its glow through the cloud: a few %)
    for (int i = 0; i < g_boN; ++i) {
        float* q = g_boP[i];
        if (q[3] > 0 && q[1] > baseY) { float f = 1 - (q[1] - baseY) / 250; q[3] *= f > 0.03f ? f : 0.03f; }
    }
    // the light's way: towards the bolt's top (at least 7 deg up)
    float v[3] = { top[0] - C[0], top[1] - C[1], top[2] - C[2] };
    float h = sqrtf(v[0] * v[0] + v[2] * v[2]);
    if (v[1] < h * 0.12f) v[1] = h * 0.12f;
    float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (int j = 0; j < 3; ++j) g_lnDir[j] = v[j] / l;
}

static void LnStrike(bool test)
{
    // (dev.348: the kind, the strength; the user, dev.347: every strike the same white wash)
    g_lnKind = LnRand() < 0.45f ? 0 : 1;
    g_lnPow = test ? 0.75f + 0.5f * LnRand() : 0.45f + 0.8f * LnRand();
    float km = test ? 0.8f + (g_lnKind ? 2.5f : 4.0f) * LnRand() : 0.4f + 14.6f * LnRand() * LnRand();   // (more far ones than near)
    g_lnKm = km;
    g_lnNear = km < 1 ? 1.0f : 1.0f / (1 + (km - 1) * 0.45f);
    float az = LnRand() * 6.2831853f;
    float el = (10 + 60 * g_lnNear) * 0.0174533f;   // (no camera yet: degrees over the horizon, near ones overhead)
    if (!g_lnKind) el = (20 + 55 * g_lnNear) * 0.0174533f;   // (in the cloud: from higher)
    g_lnDir[0] = sinf(az) * cosf(el); g_lnDir[1] = sinf(el); g_lnDir[2] = cosf(az) * cosf(el);
    if (g_lnKind) BoMake(az, km); else g_boN = 0;
    float t = 0;
    if (g_lnKind) {
        g_lnStkN = 2 + (int)(LnRand() * 3.99f);
        for (int k = 0; k < g_lnStkN; ++k) {
            LnStroke& s = g_lnStk[k];
            s.t0 = t; s.peak = (k == 0 ? 1.0f : 0.45f + 0.5f * LnRand()); s.fall = 0.05f;
            for (int j = 0; j < 3; ++j) s.dir[j] = g_lnDir[j];
            g_boEnd = t;
            t += 0.04f + 0.12f * LnRand();
        }
    } else {
        // in the cloud: softer pulses wandering over the deck (each from another spot, up to ~25 deg off)
        g_lnStkN = 3 + (int)(LnRand() * 4.99f);
        for (int k = 0; k < g_lnStkN; ++k) {
            LnStroke& s = g_lnStk[k];
            s.t0 = t; s.peak = k == 0 ? 0.6f + 0.4f * LnRand() : 0.35f + 0.5f * LnRand(); s.fall = 0.08f + 0.1f * LnRand();
            float a = az + (LnRand() - 0.5f) * 0.9f, e = el + (LnRand() - 0.5f) * 0.3f;
            e = e < 0.17f ? 0.17f : e;
            s.dir[0] = sinf(a) * cosf(e); s.dir[1] = sinf(e); s.dir[2] = cosf(a) * cosf(e);
            t += 0.06f + 0.2f * LnRand();
        }
    }
    g_lnT = 0;
    ThunderFromStrike(az, km);   // (dev.351)
    Log("lightning: %s %s strike %.1f km off, %.0f deg up, x%.2f, %d strokes, bolt %d points", test ? "test" : "a",
        g_lnKind ? "ground" : "cloud", km, asinf(g_lnDir[1]) * 57.29578f, g_lnPow, g_lnStkN, g_boN);
}

// once a frame (WeatherTick): wxOn the weather on, rain its rain now, gust its kind's gusts (storm 2)
static float g_wxLnK = 1;   // dev.371: the weather kind's lightning (x; weather.inc)
static void LightningTick(float dt, bool wxOn, float rain, float gust)
{
    float str = g_p[P_LN].v;
    ThunderTick(str > 0 && g_enabled);   // (dev.351: thunder.inc)
    if (g_p[P_LN + 2].v > 0.5f) { g_p[P_LN + 2].v = 0; if (str > 0 && g_enabled) LnStrike(true); }
    if (str <= 0 || !g_enabled) { g_lnScene = g_lnSky = g_lnEnv = 0; g_lnT = 1e9f; g_lnQuiet = 1e9f; return; }
    // by chance (a Poisson process): a full storm LightningRate a minute; a downpour a third of it; plain rain barely
    if (wxOn && rain > 0.5f && dt > 0 && g_lnT > 1.5f) {
        float storm = (rain - 0.5f) / 0.5f;
        storm = storm > 1 ? 1 : storm;
        float g = gust - 1; g = g < 0 ? 0 : g > 1 ? 1 : g;
        float perS = g_p[P_LN + 1].v / 60 * storm * storm * (0.3f + 0.7f * g) * g_wxLnK;   // (dev.371: x the kind's lightning)
        if (LnRand() < perS * dt) LnStrike(false);
    }
    // the light now: each stroke a sharp rise (1 frame), a fast fall (50 ms) and a dimmer tail (150 ms); a little
    // flicker on top
    float e = 0;
    if (g_lnT < 3) {
        g_lnT += dt;
        float best = 0;
        for (int k = 0; k < g_lnStkN; ++k) {
            const LnStroke& st = g_lnStk[k];
            float s = g_lnT - st.t0;
            if (s < 0) continue;
            float f = st.fall;
            float c = st.peak * (0.75f * expf(-s / f) + 0.25f * expf(-s / (3 * f)));
            if (!g_lnKind) c *= 1 - expf(-s / 0.02f);   // (dev.348: in the cloud: a softer rise)
            e += c;
            if (c > best) { best = c; for (int j = 0; j < 3; ++j) g_lnDir[j] = st.dir[j]; }   // (dev.348: lit from the strongest now)
        }
        e *= 0.85f + 0.3f * LnRand();
        e = e > 1.5f ? 1.5f : e;
        if (e < 0.002f) e = 0;
    }
    g_lnEnv = e;
    g_lnScene = e * str * 0.6f * g_lnNear * g_lnPow * (g_lnKind ? 1.0f : 0.4f);
    g_lnSky = e * str * 0.3f * (0.4f + 0.6f * g_lnNear) * g_lnPow * (g_lnKind ? 1.0f : 1.3f);
    g_lnDl = g_lnKind ? 0.9f : 0.3f;   // (dev.348)
    g_lnQuiet = e > 0 ? 0 : g_lnQuiet + dt;
}

// ---- the bolt's draw (the air pass, after the trails): NewLook.hlsl VS_Bolt / PS_Bolt, BoltCB b9 (as the trails' TrailCB: another pass)
static ID3D11Buffer* g_boCb;
static ID3D11BlendState* g_boBlend;
static ID3D11RasterizerState* g_boRs;
static ID3D11DepthStencilState* g_boDss;
static float g_boData[4 + 4 * kBoMax];
static void BoltDraw(ID3D11DeviceContext* ctx, int cur, ID3D11ShaderResourceView* depth)
{
    float bs = g_p[P_LN + 3].v;
    if (!g_vsBolt || !g_psBolt || g_boN < 2 || bs <= 0 || g_p[P_LN].v <= 0 || !depth || g_camFrame[cur] != g_frame + 1) return;
    // its light: the strokes' envelope; a faint glow left in the channel between strokes, gone 0.15 s after the last
    float k = g_lnEnv;
    if (g_lnT < g_boEnd + 0.15f) k = k > 0.12f ? k : 0.12f;
    if (k < 0.005f) return;
    k *= bs * 3.0f * expf(-g_lnKm / 9.0f);   // (through the rain: far ones dimmer)
    g_boData[0] = k; g_boData[1] = (float)g_boN; g_boData[2] = 1.2f; g_boData[3] = 7.0f;   // (core and glow half-widths, px)
    memcpy(g_boData + 4, g_boP, sizeof(float) * 4 * g_boN);
    if (!g_boCb) {
        D3D11_BUFFER_DESC d = {};
        d.ByteWidth = sizeof(g_boData); d.Usage = D3D11_USAGE_DYNAMIC; d.BindFlags = D3D11_BIND_CONSTANT_BUFFER; d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(NlBuf(__FILE__, __LINE__, &d, 0, &g_boCb))) { g_boCb = 0; return; }
    }
    if (!g_boBlend) {
        D3D11_BLEND_DESC bd = {};
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].DestBlend = D3D11_BLEND_ONE; bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO; bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = 7;
        if (FAILED(g_dev->CreateBlendState(&bd, &g_boBlend))) { g_boBlend = 0; return; }
    }
    if (!g_boRs) {
        D3D11_RASTERIZER_DESC rd = {};
        rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = FALSE;
        if (FAILED(g_dev->CreateRasterizerState(&rd, &g_boRs))) { g_boRs = 0; return; }
    }
    if (!g_boDss) {
        D3D11_DEPTH_STENCIL_DESC dd = {};
        dd.DepthEnable = FALSE; dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; dd.DepthFunc = D3D11_COMPARISON_ALWAYS;
        if (FAILED(g_dev->CreateDepthStencilState(&dd, &g_boDss))) { g_boDss = 0; return; }
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_boCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, g_boData, sizeof(g_boData));
    ctx->Unmap(g_boCb, 0);
    // save, ours, draw, back
    ID3D11Buffer* sVcb[2] = {}; ctx->VSGetConstantBuffers(5, 1, &sVcb[0]); ctx->VSGetConstantBuffers(9, 1, &sVcb[1]);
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
    ctx->RSSetState(g_boRs);
    ctx->OMSetDepthStencilState(g_boDss, 0);
    ctx->VSSetConstantBuffers(5, 1, &g_cb); ctx->VSSetConstantBuffers(9, 1, &g_boCb);
    ctx->PSSetConstantBuffers(5, 1, &g_cb); ctx->PSSetConstantBuffers(9, 1, &g_boCb);
    ctx->VSSetShaderResources(79, 1, &g_camRec[cur].srv); ctx->VSSetShaderResources(17, 1, &depth);
    ctx->PSSetShaderResources(79, 1, &g_camRec[cur].srv); ctx->PSSetShaderResources(17, 1, &depth);
    PsSmp(ctx, 11, 1, &g_sPoint);
    ctx->IASetInputLayout(0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->OMSetBlendState(g_boBlend, 0, 0xffffffff);
    SplitSave ss;
    SplitBegin(ctx, ss, false);
    ctx->VSSetShader(g_vsBolt, 0, 0);
    oPSSetShader(ctx, g_psBolt, 0, 0);
    oDrawInstanced(ctx, 4, g_boN - 1, 0, 0);
    SplitEnd(ctx, ss);
    ctx->RSSetState(sRs); ctx->OMSetDepthStencilState(sDs, sRef);
    ctx->VSSetConstantBuffers(5, 1, &sVcb[0]); ctx->VSSetConstantBuffers(9, 1, &sVcb[1]);
    ctx->PSSetConstantBuffers(5, 1, &sPcb[0]); ctx->PSSetConstantBuffers(9, 1, &sPcb[1]);
    ctx->VSSetShaderResources(79, 1, &sVsrv[0]); ctx->VSSetShaderResources(17, 1, &sVsrv[1]);
    ctx->PSSetShaderResources(79, 1, &sPsrv[0]); ctx->PSSetShaderResources(17, 1, &sPsrv[1]);
    PsSmp(ctx, 11, 1, &sSm);
    ctx->OMSetBlendState(sBl, sBf, sBm);
    ctx->VSSetShader(sVs, 0, 0); ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop);
    IUnknown* rel[] = { sVcb[0], sVcb[1], sPcb[0], sPcb[1], sVsrv[0], sVsrv[1], sPsrv[0], sPsrv[1], sSm, sBl, sVs, sIl, sRs, sDs };
    for (int i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); ++i) if (rel[i]) rel[i]->Release();
}
