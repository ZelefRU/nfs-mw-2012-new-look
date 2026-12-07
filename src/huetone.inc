// ---------------------------------------------------------------- 2.2.0-dev.391: the tone map keeps the colour (HueTone 699, HueToneWhite 700)
// The game's tone mapping (its HDRToneMapping pass: SamplerSource + the 1x1 exposure, w) is 1 - exp(-c w) per channel:
// a bright coloured light's channels all run up towards 1 one by one, so its hue slides (a sunset's orange to yellow,
// sodium lamps to yellow, tail lights to pink, neon to white). Right before that draw its source is drawn by PS_HueTone
// into our copy, set so that after the game's own curve the brightest channel is as the game's and the others keep
// their share of it (sky.inc SkyKeepHue, for the whole frame); near white they go towards white (HueToneWhite), as film
// does. Our copy is bound in the source's place for that one draw (HtAfter puts the game's back). Strength 0 = the
// game's picture exactly (d = 1 - exp(-e) inverted gives c back). Only the tone-mapping draw itself: its target the
// source's size (the HDR downsample, also reading HDRToneMapping, is left alone), the source a float format.
static ID3D11Texture2D* g_htTex;
static ID3D11RenderTargetView* g_htRtv;
static ID3D11ShaderResourceView* g_htSrv;
static ID3D11Buffer* g_htCb;
static UINT g_htW, g_htH;
static DXGI_FORMAT g_htFmt;
static int g_htSlot = -1;                      // the game's source slot we swapped (HtAfter)
static ID3D11ShaderResourceView* g_htOrig;     // its own view (held)
static unsigned g_htLast;                      // g_frame when it last ran (sky.inc: SkyKeepColour left to it)
static bool g_htEver;

static bool HtRanLately() { return g_htEver && g_frame - g_htLast <= 2; }

static bool HtFloatFmt(DXGI_FORMAT f)
{
    return f == DXGI_FORMAT_R16G16B16A16_FLOAT || f == DXGI_FORMAT_R11G11B10_FLOAT || f == DXGI_FORMAT_R32G32B32A32_FLOAT ||
           f == DXGI_FORMAT_R32G32B32_FLOAT;
}

static bool HtEnsure(UINT w, UINT h, DXGI_FORMAT texFmt, DXGI_FORMAT viewFmt)
{
    if (g_htSrv && g_htW == w && g_htH == h && g_htFmt == viewFmt) return true;
    if (g_htSrv) { g_htSrv->Release(); g_htSrv = 0; }
    if (g_htRtv) { g_htRtv->Release(); g_htRtv = 0; }
    if (g_htTex) { g_htTex->Release(); g_htTex = 0; }
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.SampleDesc.Count = 1;
    d.Format = texFmt;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_htTex))) { Log("tone map colour: texture failed (%ux%u format %d)", w, h, texFmt); return false; }
    D3D11_RENDER_TARGET_VIEW_DESC rd = {};
    rd.Format = viewFmt; rd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = viewFmt; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1;
    if (FAILED(g_dev->CreateRenderTargetView(g_htTex, &rd, &g_htRtv)) || FAILED(g_dev->CreateShaderResourceView(g_htTex, &sv, &g_htSrv))) {
        Log("tone map colour: views failed (format %d)", viewFmt);
        if (g_htRtv) { g_htRtv->Release(); g_htRtv = 0; }
        g_htTex->Release(); g_htTex = 0;
        return false;
    }
    if (!g_htCb) {
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = 16; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_htCb))) { Log("tone map colour: constant buffer failed"); return false; }
    }
    g_htW = w; g_htH = h; g_htFmt = viewFmt;
    Log("tone map colour: %ux%u, format %d", w, h, viewFmt);
    return true;
}

// before a draw (BeforeDraw, after ExpoGrab: the exposure is the one this draw reads, ours with AeMode 1)
static void HtBefore(ID3D11DeviceContext* ctx)
{
    if (!g_enabled || g_p[699].v <= 0 || g_p[P_LOOK].v < 0.5f || !g_psHueTone || !g_vsText || !g_cbText || !g_lastPS) return;
    if (g_viewR != 0 && g_viewR != 1 && g_viewR != 24) return;
    bool tone = false;
    for (int k = 0; k < 8 && g_tonePS[k]; ++k) if (g_tonePS[k] == g_lastPS) { tone = true; break; }
    if (!tone) return;
    ID3D11ShaderResourceView* v[4] = {};
    ctx->PSGetShaderResources(0, 4, v);
    int src = -1, ex = -1;
    D3D11_TEXTURE2D_DESC sd = {};
    D3D11_SHADER_RESOURCE_VIEW_DESC svd = {};
    for (int k = 0; k < 4; ++k) {
        if (!v[k]) continue;
        ID3D11Resource* r = 0; v[k]->GetResource(&r);
        ID3D11Texture2D* t = 0;
        if (r && SUCCEEDED(r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t))) {
            D3D11_TEXTURE2D_DESC td; t->GetDesc(&td);
            D3D11_SHADER_RESOURCE_VIEW_DESC vd; v[k]->GetDesc(&vd);
            if (td.Width == 1 && td.Height == 1) { if (ex < 0) ex = k; }
            else if (src < 0 && td.SampleDesc.Count == 1 && vd.ViewDimension == D3D11_SRV_DIMENSION_TEXTURE2D && HtFloatFmt(vd.Format)) { src = k; sd = td; svd = vd; }
            t->Release();
        }
        if (r) r->Release();
    }
    bool ok = src >= 0 && ex >= 0;
    ID3D11RenderTargetView* rt = 0;
    ctx->OMGetRenderTargets(1, &rt, 0);
    if (ok) {   // the tone mapping itself: drawn at the source's size (not the HDR downsample)
        ok = false;
        if (rt) {
            ID3D11Resource* r = 0; rt->GetResource(&r);
            ID3D11Texture2D* t = 0;
            if (r && SUCCEEDED(r->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&t))) {
                D3D11_TEXTURE2D_DESC td; t->GetDesc(&td);
                ok = td.Width == sd.Width && td.Height == sd.Height;
                t->Release();
            }
            if (r) r->Release();
        }
    }
    { static int said; if (said < 4 && (ok || src >= 0)) { ++said; Log("tone map colour: the game's tone draw ps %p: source slot %d (format %d, %ux%u), exposure slot %d, used %d", g_lastPS, src, (int)svd.Format, sd.Width, sd.Height, ex, ok ? 1 : 0); } }
    if (ok) ok = HtEnsure(sd.Width, sd.Height, sd.Format, svd.Format);
    if (ok) {
        D3D11_MAPPED_SUBRESOURCE m;
        float hc[4] = { fminf(g_p[699].v, 1.0f), g_p[700].v, g_viewR == 1 ? 1.0f : 0.0f, 0.0f };
        if (SUCCEEDED(ctx->Map(g_htCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, hc, sizeof(hc)); ctx->Unmap(g_htCb, 0); }
        float rect[4] = { -1, 1, 2, 2 };
        if (SUCCEEDED(ctx->Map(g_cbText, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, rect, 16); ctx->Unmap(g_cbText, 0); }
        // save
        D3D11_VIEWPORT sVp[16]; UINT nVp = 16; ctx->RSGetViewports(&nVp, sVp);
        ID3D11VertexShader* sVs = 0; ID3D11PixelShader* sPs = 0; ctx->VSGetShader(&sVs, 0, 0); ctx->PSGetShader(&sPs, 0, 0);
        ID3D11InputLayout* sIl = 0; ctx->IAGetInputLayout(&sIl);
        D3D11_PRIMITIVE_TOPOLOGY sTop; ctx->IAGetPrimitiveTopology(&sTop);
        ID3D11BlendState* sBl = 0; FLOAT sBf[4]; UINT sBm; ctx->OMGetBlendState(&sBl, sBf, &sBm);
        ID3D11DepthStencilState* sDs = 0; UINT sRef; ctx->OMGetDepthStencilState(&sDs, &sRef);
        ID3D11RasterizerState* sRs = 0; ctx->RSGetState(&sRs);
        ID3D11Buffer* sCb = 0; ctx->VSGetConstantBuffers(13, 1, &sCb);
        ID3D11Buffer* sPcb = 0; ctx->PSGetConstantBuffers(12, 1, &sPcb);
        ID3D11RenderTargetView* sRtv[8] = {}; ID3D11DepthStencilView* sDsv = 0; ctx->OMGetRenderTargets(8, sRtv, &sDsv);
        // draw: the source (t0) and the exposure (t1) into our copy
        D3D11_VIEWPORT vp = { 0, 0, (float)sd.Width, (float)sd.Height, 0, 1 };
        ID3D11ShaderResourceView* in2[2] = { v[src], v[ex] };
        ID3D11ShaderResourceView* nul2[2] = {};
        ctx->PSSetShaderResources(0, 2, nul2);
        OmSet(ctx, 1, &g_htRtv, 0);
        ctx->RSSetViewports(1, &vp);
        ctx->VSSetShader(g_vsText, 0, 0);
        oPSSetShader(ctx, g_psHueTone, 0, 0);
        ctx->IASetInputLayout(0);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ctx->OMSetBlendState(0, 0, 0xffffffff);
        ctx->OMSetDepthStencilState(0, 0);
        ctx->RSSetState(g_rsNoCull);
        ctx->PSSetShaderResources(0, 2, in2);
        ctx->VSSetConstantBuffers(13, 1, &g_cbText);
        ctx->PSSetConstantBuffers(12, 1, &g_htCb);
        oDraw(ctx, 4, 0);
        // restore (the game's views back, then ours in the source's slot)
        ctx->PSSetShaderResources(0, 2, nul2);
        OmSet(ctx, 8, sRtv, sDsv);
        ctx->RSSetViewports(nVp, sVp);
        ctx->VSSetShader(sVs, 0, 0); oPSSetShader(ctx, sPs, 0, 0);
        ctx->IASetInputLayout(sIl); ctx->IASetPrimitiveTopology(sTop);
        ctx->OMSetBlendState(sBl, sBf, sBm); ctx->OMSetDepthStencilState(sDs, sRef); ctx->RSSetState(sRs);
        ctx->VSSetConstantBuffers(13, 1, &sCb); ctx->PSSetConstantBuffers(12, 1, &sPcb);
        ctx->PSSetShaderResources(0, 4, v);
        IUnknown* rel[] = { sVs, sPs, sIl, sBl, sDs, sRs, sCb, sPcb, sDsv };
        for (int i = 0; i < (int)(sizeof(rel) / sizeof(rel[0])); ++i) if (rel[i]) rel[i]->Release();
        for (int i = 0; i < 8; ++i) if (sRtv[i]) sRtv[i]->Release();
        ctx->PSSetShaderResources(src, 1, &g_htSrv);
        g_htSlot = src;
        g_htOrig = v[src]; v[src] = 0;   // (held until HtAfter)
        g_htLast = g_frame; g_htEver = true;
    }
    if (rt) rt->Release();
    for (int k = 0; k < 4; ++k) if (v[k]) v[k]->Release();
}

// after that draw: the game's source view back in its slot
static void HtAfter(ID3D11DeviceContext* ctx)
{
    if (g_htSlot < 0) return;
    ctx->PSSetShaderResources(g_htSlot, 1, &g_htOrig);
    if (g_htOrig) g_htOrig->Release();
    g_htOrig = 0; g_htSlot = -1;
}
