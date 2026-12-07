// ---------------------------------------------------------------- 2.2.0-dev.376: real snow on the ground (winter)
// The snow's mesh: a height field round the camera (SnowMeshDist), drawn into the game's G-buffer and depth before its
// sun draw, from GrassDraw (grass.inc) like the blades: the game's lighting, our sun, shadows, lamps light it, the
// blades' depth pass puts its depth in what the lighting reads, the picture under it is cleared. Its height = the
// ground's (ground.inc's kept map, 512^2 of 0.25 m; also made in winter now) + 1 cm + the snow's depth (NewLook.hlsl
// VS_MshMesh: PS_Season's snow amount x SnowMeshDepth, the drifts, carved by the player's car's ruts). The snow map (same
// place and texels as the ground map): what the world does not know, from the screen before the mesh is drawn (every
// 4th pixel of the ground facing up: road by albedo, lawn, the G-buffer's albedo alpha and target 3), kept over the
// frames. PS_Season knows the mesh's pixels (the grass mask's x = 2) and keeps their normal (SeasonCB SN9: the map's place).
// dev.377 (the user: flicker, sharp corners, noise; up to 200 m): two levels: near (the ground map's place, 0.25 m) to
// min(R, 56 m), far (its own 512^2 of 1 m round the camera, its own heights) from there to R (SnowMeshDist, up to 200);
// each kept slower and smoothed (MshSmooth); the mesh's edge cut per pixel (PS_MshMesh); the drift fixed per level.
static const int P_SNOW_MESH = 692;   // SnowMesh (on), 693 SnowMeshDepth (m), 694 SnowMeshDist (m)
static const float kMshFarExt = 512, kMshNearR = 56;   // (dev.377: the far level's extent (1 m texels); the near ring's outer radius at most)
// a level: this frame's sums (a, b; the far: + its heights), the kept maps (two of them, swapped), the smoothed a
struct MshLevel { HalfRT cur[3], kept[2][3], sm; int k; float corner[2]; unsigned frame; };
static MshLevel g_msl[2];                     // 0 near, 1 far
static int g_mshState;                        // 0 not tried, 1 ready, 2 failed
static bool g_mshFarOk;                       // (the far level made: RG32F blendable)
static bool g_mshDrawn;                       // drawn this frame (GrassDraw: the depth pass and the clearing)
static unsigned g_mshTiles[2];
static ID3D11Buffer *g_mshCb, *g_mshIb;
static ID3D11BlendState* g_mshAdd;
static float g_mshCbData[52];

static bool SnowMeshOn()
{
    return g_enabled && g_p[P_SEASON].v >= 0.5f && SnowWinter() && g_p[P_SNOW_MESH].v > 0.5f && g_vsMshMesh && g_psMshMesh &&
           g_vsMshScatter && g_psMshScatter && g_vsMshFull && g_psMshKeep && g_psMshKeepF && g_psMshSmooth;
}
static float MshTex(int L) { return L ? kMshFarExt / kGhSize : kGhExt / kGhSize; }
static float MshExt(int L) { return L ? kMshFarExt : kGhExt; }
static bool MshFarWanted() { return g_mshFarOk && g_p[P_SNOW_MESH + 2].v > kMshNearR + 1; }

static bool MshEnsure()
{
    if (g_mshState) return g_mshState == 1;
    g_mshState = 2;
    const DXGI_FORMAT F4 = DXGI_FORMAT_R16G16B16A16_FLOAT, F2 = DXGI_FORMAT_R32G32_FLOAT;
    bool ok = true;
    for (int L = 0; L < 2 && ok; ++L) {
        MshLevel& v = g_msl[L];
        v.k = -1;
        ok = MakeRT(v.cur[0], kGhSize, kGhSize, F4, false) && MakeRT(v.cur[1], kGhSize, kGhSize, F4, false) && MakeRT(v.sm, kGhSize, kGhSize, F4, false);
        for (int k = 0; k < 2 && ok; ++k) ok = MakeRT(v.kept[k][0], kGhSize, kGhSize, F4, false) && MakeRT(v.kept[k][1], kGhSize, kGhSize, F4, false);
        if (L == 1 && ok) {
            UINT fs = 0;
            g_mshFarOk = SUCCEEDED(g_dev->CheckFormatSupport(F2, &fs)) && (fs & D3D11_FORMAT_SUPPORT_BLENDABLE) &&
                         MakeRT(v.cur[2], kGhSize, kGhSize, F2, false) && MakeRT(v.kept[0][2], kGhSize, kGhSize, F2, false) && MakeRT(v.kept[1][2], kGhSize, kGhSize, F2, false);
        }
    }
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = sizeof(g_mshCbData); bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (ok && FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &g_mshCb))) ok = false;
    if (ok) {   // a tile's indices: 32 x 32 quads of a 33 x 33 grid
        static unsigned short ix[32 * 32 * 6];
        int n = 0;
        for (int z = 0; z < 32; ++z)
            for (int x = 0; x < 32; ++x) {
                unsigned short a = (unsigned short)(z * 33 + x), b = (unsigned short)(a + 1), c = (unsigned short)(a + 33), d = (unsigned short)(a + 34);
                bool alt = ((x + z) & 1) != 0;   // (the diagonals alternate: no bias along one way)
                if (!alt) { ix[n++] = a; ix[n++] = c; ix[n++] = b; ix[n++] = b; ix[n++] = c; ix[n++] = d; }
                else { ix[n++] = a; ix[n++] = c; ix[n++] = d; ix[n++] = a; ix[n++] = d; ix[n++] = b; }
            }
        D3D11_BUFFER_DESC ib = {};
        ib.ByteWidth = sizeof(ix); ib.Usage = D3D11_USAGE_IMMUTABLE; ib.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA sd = { ix, 0, 0 };
        if (FAILED(NlBuf(__FILE__, __LINE__, &ib, &sd, &g_mshIb))) ok = false;
    }
    if (ok) {
        D3D11_BLEND_DESC b = {};
        b.IndependentBlendEnable = FALSE;
        b.RenderTarget[0].BlendEnable = TRUE;
        b.RenderTarget[0].SrcBlend = b.RenderTarget[0].DestBlend = D3D11_BLEND_ONE; b.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        b.RenderTarget[0].SrcBlendAlpha = b.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE; b.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        b.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(g_dev->CreateBlendState(&b, &g_mshAdd))) ok = false;
    }
    if (!ok) { Log("snow mesh: not made"); return false; }
    Log("snow mesh: ready (near %u^2 of %.2f m, far %s)", kGhSize, MshTex(0), g_mshFarOk ? "512^2 of 1 m" : "not made");
    g_mshState = 1;
    return true;
}

static bool MshCbPut(ID3D11DeviceContext* ctx)
{
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ctx->Map(g_mshCb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
    memcpy(m.pData, g_mshCbData, sizeof(g_mshCbData));
    ctx->Unmap(g_mshCb, 0);
    return true;
}

// one level's snow map: the scatter (the VS's inputs bound by the caller), kept, smoothed
static void MshLevelMap(ID3D11DeviceContext* ctx, int L, const float corner[2], UINT nPts)
{
    MshLevel& v = g_msl[L];
    const float tex = MshTex(L);
    float* c = g_mshCbData;
    c[32] = corner[0]; c[33] = corner[1]; c[34] = 1 / MshExt(L); c[35] = (float)kGhSize;
    c[38] = c[39] = 1e5f;
    if (v.k >= 0) {
        float ox = floorf((corner[0] - v.corner[0]) / tex + 0.5f), oz = floorf((corner[1] - v.corner[1]) / tex + 0.5f);
        if (fabsf(ox) < kGhSize && fabsf(oz) < kGhSize) { c[38] = ox; c[39] = oz; }
    }
    if (!MshCbPut(ctx)) return;
    static ID3D11ShaderResourceView* const nul[8] = {};
    const UINT nT = L ? 3u : 2u;
    // 1) this frame's ground seen (the sums: ADD)
    float z4[4] = {};
    for (UINT k = 0; k < nT; ++k) ctx->ClearRenderTargetView(v.cur[k].rtv, z4);
    ID3D11RenderTargetView* cr[3] = { v.cur[0].rtv, v.cur[1].rtv, v.cur[2].rtv };
    OmSet(ctx, nT, cr, 0);
    D3D11_VIEWPORT mv = { 0, 0, (float)kGhSize, (float)kGhSize, 0, 1 };
    ctx->RSSetViewports(1, &mv);
    ctx->OMSetBlendState(g_mshAdd, 0, 0xffffffff);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    ctx->VSSetShader(g_vsMshScatter, 0, 0);
    oPSSetShader(ctx, g_psMshScatter, 0, 0);
    {   // (dev.379: VS t4 the level's ground: a sample above it is not the ground)
        ID3D11ShaderResourceView* g4 = L ? (v.k >= 0 ? v.kept[v.k][2].srv : 0) : (g_ghKept >= 0 ? g_gh[g_ghKept].srv : 0);
        ctx->VSSetShaderResources(4, 1, &g4);
    }
    oDraw(ctx, nPts, 0);
    ctx->VSSetShaderResources(4, 1, nul);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    // 2) kept (the far: its heights too)
    int nx = v.k == 0 ? 1 : 0;
    ID3D11RenderTargetView* kr[3] = { v.kept[nx][0].rtv, v.kept[nx][1].rtv, v.kept[nx][2].rtv };
    OmSet(ctx, nT, kr, 0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(g_vsMshFull, 0, 0);
    oPSSetShader(ctx, L ? g_psMshKeepF : g_psMshKeep, 0, 0);
    ID3D11ShaderResourceView* ki[4] = { v.cur[0].srv, v.cur[1].srv, v.k >= 0 ? v.kept[v.k][0].srv : 0, v.k >= 0 ? v.kept[v.k][1].srv : 0 };
    ctx->PSSetShaderResources(6, 4, ki);
    if (L) {
        ID3D11ShaderResourceView* h4 = v.k >= 0 ? v.kept[v.k][2].srv : 0;
        ctx->PSSetShaderResources(4, 1, &h4); ctx->PSSetShaderResources(12, 1, &v.cur[2].srv);
    }
    oDraw(ctx, 3, 0);
    ctx->PSSetShaderResources(4, 1, nul); ctx->PSSetShaderResources(6, 4, nul); ctx->PSSetShaderResources(12, 1, nul);
    // 3) smoothed
    OmSet(ctx, 1, &v.sm.rtv, 0);
    oPSSetShader(ctx, g_psMshSmooth, 0, 0);
    ctx->PSSetShaderResources(6, 1, &v.kept[nx][0].srv);
    oDraw(ctx, 3, 0);
    ctx->PSSetShaderResources(6, 1, nul);
    OmSet(ctx, 0, 0, 0);
    v.k = nx; v.corner[0] = corner[0]; v.corner[1] = corner[1];
    v.frame = g_frame + 1;
}

// from GrassDraw after the ground map (its state is put back there, except what is saved here): this frame's ground
// seen into the snow maps, then kept, smoothed. gcb: GrassView's constants (R0..SC at 0..31, the camera at 36)
static void SnowMapDraw(ID3D11DeviceContext* ctx, const float* gcb, ID3D11ShaderResourceView* depth, ID3D11ShaderResourceView* g0, ID3D11ShaderResourceView* g1,
                        ID3D11ShaderResourceView* g3)
{
    g_mshDrawn = false;
    if (!SnowMeshOn() || !depth || !g0 || !g1 || !MshEnsure()) return;
    bool nearOk = g_gbFrame && g_gbFrame == g_frame + 1 && g_ghKept >= 0, farOk = MshFarWanted();
    if (!nearOk && !farOk) return;
    float* c = g_mshCbData;
    memset(c, 0, sizeof(g_mshCbData));
    memcpy(c, gcb, 32 * sizeof(float));
    static const float ph[4][2] = { { 1, 3 }, { 3, 1 }, { 3, 3 }, { 1, 1 } };   // (other pixels than the ground map's)
    c[36] = ph[g_frame & 3][0]; c[37] = ph[(g_frame >> 2) & 3][1];
    // save (beyond GrassDraw's own saving: the vertex stage's t6..t12, t120, t125; b9 of both stages; the pixel stage's t4, t12)
    ID3D11ShaderResourceView* sV[7] = {}; ctx->VSGetShaderResources(6, 7, sV);
    ID3D11ShaderResourceView* sV4 = 0; ctx->VSGetShaderResources(4, 1, &sV4);   // (dev.379)
    ID3D11ShaderResourceView* sV2[2] = {}; ctx->VSGetShaderResources(120, 1, &sV2[0]); ctx->VSGetShaderResources(125, 1, &sV2[1]);
    ID3D11ShaderResourceView* sP[2] = {}; ctx->PSGetShaderResources(4, 1, &sP[0]); ctx->PSGetShaderResources(12, 1, &sP[1]);
    ID3D11Buffer *sVcb = 0, *sPcb = 0; ctx->VSGetConstantBuffers(9, 1, &sVcb); ctx->PSGetConstantBuffers(9, 1, &sPcb);
    static ID3D11ShaderResourceView* const nul[8] = {};
    ctx->OMSetDepthStencilState(g_grassDsOff, 0);
    ctx->IASetInputLayout(0);
    ctx->GSSetShader(0, 0, 0);
    ctx->VSSetConstantBuffers(9, 1, &g_mshCb); ctx->PSSetConstantBuffers(9, 1, &g_mshCb);
    bool grassOk = g_grassMask.srv && g_grassMaskFrame == g_frame + 1;
    ID3D11ShaderResourceView* si[7] = { depth, g0, g1, g3, 0, 0, grassOk ? g_grassMask.srv : 0 };
    ctx->VSSetShaderResources(6, 7, si);
    ID3D11ShaderResourceView* carM = g_carMaskSrv && g_carMaskFrame == g_frame + 1 ? g_carMaskSrv : 0;
    ID3D11ShaderResourceView* leafM = g_snLeaf.srv && g_snLeafFrame == g_frame + 1 ? g_snLeaf.srv : 0;
    ctx->VSSetShaderResources(120, 1, &carM); ctx->VSSetShaderResources(125, 1, &leafM);
    UINT W = (UINT)gcb[28], H = (UINT)gcb[29], nPts = ((W + 3) / 4) * ((H + 3) / 4);
    if (nearOk) MshLevelMap(ctx, 0, g_ghCorner, nPts);
    if (farOk) {   // (its corner: 16 m steps round the camera)
        float fc[2] = { floorf((gcb[36] - kMshFarExt * 0.5f) / 16) * 16, floorf((gcb[38] - kMshFarExt * 0.5f) / 16) * 16 };
        MshLevelMap(ctx, 1, fc, nPts);
    }
    ctx->VSSetShaderResources(6, 7, nul);
    // put back
    ctx->VSSetShaderResources(6, 7, sV); ctx->VSSetShaderResources(120, 1, &sV2[0]); ctx->VSSetShaderResources(125, 1, &sV2[1]);
    ctx->PSSetShaderResources(4, 1, &sP[0]); ctx->PSSetShaderResources(12, 1, &sP[1]);
    ctx->VSSetShaderResources(4, 1, &sV4); if (sV4) sV4->Release();
    ctx->VSSetConstantBuffers(9, 1, &sVcb); ctx->PSSetConstantBuffers(9, 1, &sPcb);
    for (int k = 0; k < 7; ++k) if (sV[k]) sV[k]->Release();
    for (int k = 0; k < 2; ++k) { if (sV2[k]) sV2[k]->Release(); if (sP[k]) sP[k]->Release(); }
    if (sVcb) sVcb->Release();
    if (sPcb) sPcb->Release();
}

static bool MshLevelLive(int L) { const MshLevel& v = g_msl[L]; return g_mshState == 1 && v.k >= 0 && v.frame == g_frame + 1; }

// one level's ring: inner..outer (m), fade at fadeR over fadeW; fp the drift's finest octave (its pixel size)
static unsigned MshRingDraw(ID3D11DeviceContext* ctx, int L, const float* cam, float inner, float outer, float fadeR, float fadeW, float fp)
{
    const MshLevel& v = g_msl[L];
    const float tile = MshTex(L) * 32;
    int tx0 = (int)floorf((cam[0] - outer - v.corner[0]) / tile), tx1 = (int)floorf((cam[0] + outer - v.corner[0]) / tile);
    int tz0 = (int)floorf((cam[2] - outer - v.corner[1]) / tile), tz1 = (int)floorf((cam[2] + outer - v.corner[1]) / tile);
    const int nT = (int)(kGhSize / 32);
    tx0 = tx0 < 0 ? 0 : tx0; tz0 = tz0 < 0 ? 0 : tz0; tx1 = tx1 >= nT ? nT - 1 : tx1; tz1 = tz1 >= nT ? nT - 1 : tz1;
    if (tx1 < tx0 || tz1 < tz0) return 0;
    int nx = tx1 - tx0 + 1, nz = tz1 - tz0 + 1;
    float* c = g_mshCbData;
    c[32] = v.corner[0]; c[33] = v.corner[1]; c[34] = 1 / MshExt(L); c[35] = (float)kGhSize;
    c[40] = g_p[P_SNOW_MESH + 1].v; c[41] = outer; c[42] = cam[0]; c[43] = cam[2];
    c[44] = cam[1]; c[45] = (float)tx0; c[46] = (float)tz0; c[47] = (float)nx;
    c[48] = inner; c[49] = fp; c[50] = fadeR; c[51] = fadeW;
    if (!MshCbPut(ctx)) return 0;
    ID3D11ShaderResourceView* v45[2] = { L ? v.kept[v.k][2].srv : g_gh[g_ghKept].srv, v.kept[v.k][1].srv };
    ctx->VSSetShaderResources(4, 2, v45);
    ctx->VSSetShaderResources(49, 1, &v.sm.srv);
    oDrawIndexedInstanced(ctx, 32 * 32 * 6, (UINT)(nx * nz), 0, 0, 0);
    return (unsigned)(nx * nz);
}

// from GrassDraw after the blades: the G-buffer's targets + the grass mask and the writable depth bound, its viewport,
// the terrain's depth test (g_grassDsDraw: it writes the terrain's stencil), no culling (g_grassRs). cam: the camera
static void SnowMeshDraw(ID3D11DeviceContext* ctx, const float* cam)
{
    g_mshDrawn = false;
    if (!SnowMeshOn() || !g_snCb) return;
    bool nearOk = MshLevelLive(0) && g_ghKept >= 0, farOk = MshFarWanted() && MshLevelLive(1);
    if (!nearOk && !farOk) return;
    float R = g_p[P_SNOW_MESH + 2].v;
    if (R < 5) R = 5;
    float Rn = R < kMshNearR ? R : kMshNearR;
    // save the slots we set (GrassDraw puts back t0..t5, the shaders, the input, b0, s0)
    ID3D11Buffer* sVcb[3] = {}; ctx->VSGetConstantBuffers(4, 1, &sVcb[0]); ctx->VSGetConstantBuffers(9, 1, &sVcb[1]); ctx->VSGetConstantBuffers(13, 1, &sVcb[2]);
    ID3D11Buffer* sPcb = 0; ctx->PSGetConstantBuffers(9, 1, &sPcb);
    ID3D11ShaderResourceView* sV[6] = {};
    ctx->VSGetShaderResources(4, 2, &sV[0]); ctx->VSGetShaderResources(49, 1, &sV[2]); ctx->VSGetShaderResources(51, 1, &sV[3]); ctx->VSGetShaderResources(118, 2, &sV[4]);
    ID3D11SamplerState* sSm = 0; ctx->VSGetSamplers(13, 1, &sSm);
    ctx->VSSetShader(g_vsMshMesh, 0, 0);
    oPSSetShader(ctx, g_psMshMesh, 0, 0);
    ID3D11Buffer* rcb = g_rainCb;
    ctx->VSSetConstantBuffers(4, 1, &g_snCb); ctx->VSSetConstantBuffers(9, 1, &g_mshCb); ctx->VSSetConstantBuffers(13, 1, &rcb);
    ctx->PSSetConstantBuffers(9, 1, &g_mshCb);
    ID3D11ShaderResourceView* rm = g_rainCur >= 0 && g_rainSrv[g_rainCur] ? g_rainSrv[g_rainCur] : 0;
    ctx->VSSetShaderResources(51, 1, &rm);
    ID3D11ShaderResourceView* sm[2] = { g_snSwCur >= 0 ? g_snSw[g_snSwCur].srv : 0, g_snCanCur >= 0 ? g_snCan[g_snCanCur].srv : 0 };
    ctx->VSSetShaderResources(118, 2, sm);
    ctx->VSSetSamplers(13, 1, &g_sText);
    ctx->IASetInputLayout(0);
    ctx->IASetIndexBuffer(g_mshIb, DXGI_FORMAT_R16_UINT, 0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->OMSetBlendState(0, 0, 0xffffffff);
    g_mshTiles[0] = g_mshTiles[1] = 0;
    float fadeW = R * 0.1f < 6 ? 6 : R * 0.1f;
    if (nearOk) g_mshTiles[0] = MshRingDraw(ctx, 0, cam, 0, Rn, R > Rn ? 1e5f : R, fadeW, 0.04f);
    if (farOk && R > Rn) g_mshTiles[1] = MshRingDraw(ctx, 1, cam, nearOk ? Rn : 0, R, R, fadeW, 0.12f);
    g_mshDrawn = g_mshTiles[0] + g_mshTiles[1] > 0;
    // put back
    ctx->VSSetConstantBuffers(4, 1, &sVcb[0]); ctx->VSSetConstantBuffers(9, 1, &sVcb[1]); ctx->VSSetConstantBuffers(13, 1, &sVcb[2]);
    ctx->PSSetConstantBuffers(9, 1, &sPcb);
    ctx->VSSetShaderResources(4, 2, &sV[0]); ctx->VSSetShaderResources(49, 1, &sV[2]); ctx->VSSetShaderResources(51, 1, &sV[3]); ctx->VSSetShaderResources(118, 2, &sV[4]);
    ctx->VSSetSamplers(13, 1, &sSm);
    for (int k = 0; k < 3; ++k) if (sVcb[k]) sVcb[k]->Release();
    if (sPcb) sPcb->Release();
    for (int k = 0; k < 6; ++k) if (sV[k]) sV[k]->Release();
    if (sSm) sSm->Release();
    static DWORD said;
    if (GetTickCount() - said > 20000) {
        said = GetTickCount();
        Log("snow mesh: %u + %u tiles (near to %.0f m, far to %.0f m), depth %.2f m", g_mshTiles[0], g_mshTiles[1], Rn, R > Rn ? R : 0.0f, g_p[P_SNOW_MESH + 1].v);
    }
}

static bool SnowMeshDrawn() { return g_mshDrawn; }
// PS_Season (SeasonCB SN9, SN10): the snow maps' places (near, far), and the smoothed maps at PS t49, t50
static bool MshSeasonLive(int L) { return SnowMeshOn() && g_msl[L].k >= 0 && g_msl[L].frame && g_frame + 1 - g_msl[L].frame <= 1 && (L == 0 || MshFarWanted()); }
static void SnowMeshSeasonCb(float* sn9)
{
    for (int L = 0; L < 2; ++L) {
        float* r = sn9 + L * 4;
        r[0] = g_msl[L].corner[0]; r[1] = g_msl[L].corner[1]; r[2] = 1 / MshExt(L); r[3] = MshSeasonLive(L) ? 1.0f : 0.0f;
    }
}
static ID3D11ShaderResourceView* SnowMeshMapSrv(int L) { return MshSeasonLive(L) ? g_msl[L].sm.srv : 0; }
