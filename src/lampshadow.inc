// ---------------------------------------------------------------- lamp shadow maps (the game's own shadow casters)
// The game draws its sun shadow map every frame: three cascades in one atlas, the last (widest) one with every
// building, post and rail around the camera (no cars). Its vertex shaders take the view from ViewProjectionModified
// (x, y and depth rows; the 4th row packs depth: z = d * m.x + m.y, w = d * m.z + m.w). While the game draws that
// cascade, every draw is drawn once more with a lamp's view in our constants, into one face of that lamp's map.
// Maps: 32 lamps x 5 faces (no "up"), 256 x 256 depth each, one face refreshed a frame (the city stands still).
// The shader (LampMapVis) finds the face, searches blockers and filters by the lamp's size (soft further away).

static const int kLsSlots = 64,   // (2.2.0-dev.71: 32 bits again: 16-bit depth made the shadows noisy (acne); 64 x 6 x 2 = 201 MB)
   /* dev.70: */ kLsFaces = 6, kLsRes = 256;   // (2.2.0-dev.70: 16-bit depth: 72 lamps x 6 x 2 = 113 MB; was 40 at 32 bits: far lamps in view got none, their light and glow went through decks)   // (2.2.0-dev.59: + the up face (a lamp below lit what is above it through the ground); 40 lamps x 6 = 120 MB)   // (2.2.0-dev.53: 48 lamps, 120 MB; was 32; dev.52's 64 = 160 MB: over the 128 MB limit, no maps at all)
static const float kLsTan = 1.08f;                    // faces a bit wider than 90 degrees: filtering across seams
// the maps' near plane: nothing nearer the lamp casts (its glass globe, its head). 2.2.0-dev.64: LampShadowFitting (464; was
// 0.1 fixed); dev.65: every slot its own (its lamp's own fitting, else 464), in LampCB.lsNear for the shader
static float LsNearFor(int lamp) { float v = lamp >= 0 && lamp < g_mapCount && g_map[lamp].fit > 0 ? g_map[lamp].fit : g_p[464].v; return v < 0.05f ? 0.05f : v > 3 ? 3 : v; }
static ID3D11Texture2D* g_lsTex;
// 2.2.0-dev.75: the two layers of each face in two textures (layer k: texture k & 1, slice k >> 1): one of 768 layers
// (201 MB) failed (D3D11's limit for one resource, ~128 MB: dev.71-74 had no lamp shadow maps at all)
static ID3D11Texture2D* g_lsTex2;
static ID3D11ShaderResourceView* g_lsSrv2;
static ID3D11DepthStencilView* g_lsDsv[kLsSlots * kLsFaces * 2];   // (2.2.0-dev.20: two of each face)
static ID3D11RasterizerState* g_lsRs;
// done: 0 = to draw, 1 = being drawn, else the frame it was finished (+1). A finished face stays (the city stands still)
// unless the lamp moves, or the camera has come much closer than when it was drawn (the cascade's casters are the
// ones around the camera: near a lamp it has all of the lamp's surroundings).
// 2.2.0-dev.19/20: valid = the face holds this lamp's finished map. Every face has two layers: the shader reads the
// front one (front[f]), a face is drawn over several frames into the other, which becomes the front when finished:
// the shader never sees one half drawn, nor another lamp's left in a slot just taken over (before: pieces of a lamp's
// light went dark and came back one by one, several times a minute). (dev.19 drew aside and copied in: the copy did
// nothing, no lamp light at all with the maps on)
struct LsSlot { bool cached[kLsFaces]; int lamp; float pos[3], far_, near_; unsigned done[kLsFaces]; float drawnDist[kLsFaces]; DWORD used; bool valid[kLsFaces]; unsigned char front[kLsFaces]; };
static int g_lsDrawLayer = -1;                        // the layer the face drawn now goes into
static LsSlot g_ls[kLsSlots];
static bool g_lscTry[kLsSlots];   // (2.2.0-dev.67: its faces to be looked for on the disk: LscTick)
static bool g_lscCheck[kLsSlots][kLsFaces];   // 2.2.0-dev.68: loaded from the disk: drawn again once (quietly) when the camera is within 40 m
static int g_lsFace = -1, g_lsFaceSlot = -1;         // the face drawn this frame
static unsigned g_lsRunFrame, g_lsDraws, g_lsLastDraws, g_lsFacesMade;
// A face is drawn over several frames: this frame the casters numbered [cursor, cursor + budget) of the cascade
// (the city stands still, so the list is about the same every frame); done when the cursor passes the end.
static unsigned g_lsCursor, g_lsIdx, g_lsLastIdx;
struct LsCb { ID3D11Buffer* b; int off; unsigned frame; };   // our view constants, by the offset of the view in them
static LsCb g_lsCb[16];
static int g_lsCbN;
static float g_lsM[16];                               // this frame's face view

static bool LsEnsure()
{
    if (g_lsSrv) return true;
    static bool failed;
    if (failed || !g_dev) return false;
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = d.Height = kLsRes; d.MipLevels = 1; d.ArraySize = kLsSlots * kLsFaces; d.Format = DXGI_FORMAT_R32_TYPELESS;
    d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_lsTex)) || FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_lsTex2))) { failed = true; Log("lamp shadow maps: texture failed (2 x %u layers)", d.ArraySize); return false; }
    for (int k = 0; k < kLsSlots * kLsFaces * 2; ++k) {
        D3D11_DEPTH_STENCIL_VIEW_DESC dv = {};
        dv.Format = DXGI_FORMAT_D32_FLOAT; dv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
        dv.Texture2DArray.FirstArraySlice = k >> 1; dv.Texture2DArray.ArraySize = 1;
        if (FAILED(g_dev->CreateDepthStencilView((k & 1) ? g_lsTex2 : g_lsTex, &dv, &g_lsDsv[k]))) { failed = true; Log("lamp shadow maps: views failed"); return false; }
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC sv = {};
    sv.Format = DXGI_FORMAT_R32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
    sv.Texture2DArray.MipLevels = 1; sv.Texture2DArray.ArraySize = kLsSlots * kLsFaces;
    if (FAILED(g_dev->CreateShaderResourceView(g_lsTex2, &sv, &g_lsSrv2))) { failed = true; Log("lamp shadow maps: SRV failed"); return false; }
    if (FAILED(g_dev->CreateShaderResourceView(g_lsTex, &sv, &g_lsSrv))) { failed = true; Log("lamp shadow maps: SRV failed"); return false; }
    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE;
    rd.DepthBias = 0; rd.SlopeScaledDepthBias = 0;
    g_dev->CreateRasterizerState(&rd, &g_lsRs);
    for (int s = 0; s < kLsSlots; ++s) g_ls[s].lamp = -1;
    Log("lamp shadow maps: %d lamps x %d faces x 2 layers, %d x %d", kLsSlots, kLsFaces, kLsRes, kLsRes);
    return true;
}

// a face's axes: forward, right, up (the shader has the same table)
static void LsAxes(int face, float* f, float* r, float* u)
{
    static const float t[6][9] = {
        { 1, 0, 0,   0, 0, -1,  0, 1, 0 },
        { -1, 0, 0,  0, 0, 1,   0, 1, 0 },
        { 0, 0, 1,   1, 0, 0,   0, 1, 0 },
        { 0, 0, -1,  -1, 0, 0,  0, 1, 0 },
        { 0, -1, 0,  1, 0, 0,   0, 0, 1 },
        { 0, 1, 0,   1, 0, 0,   0, 0, -1 } };   // (2.2.0-dev.59: up)
    memcpy(f, t[face], 12); memcpy(r, t[face] + 3, 12); memcpy(u, t[face] + 6, 12);
}

// the game's packed view for a lamp face: rows x, y, depth (world), then (z scale, z bias, w scale, w bias)
static void LsMatrix(const float* p, float farM, float nearM, int face, float* m)
{
    float f[3], r[3], u[3];
    LsAxes(face, f, r, u);
    float s = 1.0f / kLsTan;
    for (int j = 0; j < 3; ++j) { m[j] = r[j] * s; m[4 + j] = u[j] * s; m[8 + j] = f[j]; }
    m[3] = -(m[0] * p[0] + m[1] * p[1] + m[2] * p[2]);
    m[7] = -(m[4] * p[0] + m[5] * p[1] + m[6] * p[2]);
    m[11] = -(m[8] * p[0] + m[9] * p[1] + m[10] * p[2]);
    float a = farM / (farM - nearM);
    m[12] = a; m[13] = -nearM * a; m[14] = 1; m[15] = 0;
}

// Which lamps have maps: the strongest map lamps sent this frame (lampIdx: map index or -1, in score order).
// Slots stay with their lamp while it is among them; a moved lamp gets its faces drawn again.
static void LsAssign(const int* lampIdx, const float (*pos)[4], int n, float farM)
{
    if (!LsEnsure()) return;
    DWORD now = GetTickCount();
    int want = 0;
    for (int k = 0; k < n && want < kLsSlots; ++k) {
        int li = lampIdx[k];
        if (li < 0) continue;
        ++want;
        int s = -1;
        for (int q = 0; q < kLsSlots; ++q) if (g_ls[q].lamp == li) { s = q; break; }
        if (s < 0) {   // a free slot, or the one unused the longest
            // 2.2.0-dev.52: the one furthest from the camera among those not wanted for 0.2 s (long unwanted first): a
            // map stays with its lamp while it can (before: the one unused the longest, a near lamp's map lost and drawn
            // again over and over while driving: "forgotten")
            // 2.2.0-dev.65: and only for a lamp clearly nearer (or one not wanted for 15 s): the lamps behind the camera are
            // not sent (out of view), so turning round gave their slots to the far lamps in view, and turning back drew
            // them all again ("the light goes and is worked out again when I turn away"; was: any one unwanted 3 s)
            float best = -1, dn = g_camKnown ? Dist2(pos[k], g_cam[3]) : 0;
            bool old = false;
            for (int q = 0; q < kLsSlots; ++q) {
                if (g_ls[q].lamp < 0) { s = q; old = true; break; }
                DWORD age = now - g_ls[q].used;
                if (age <= 200) continue;
                float sc = (g_camKnown ? Dist2(g_ls[q].pos, g_cam[3]) : 0) + (age > 15000 ? 1e9f : 0);
                if (sc > best) { best = sc; s = q; old = age > 15000; }
            }
            if (s < 0) continue;
            if (!old && best < dn * 1.5f + 25) continue;   // (the one it would take is about as near: kept)
            g_ls[s].lamp = li;
            memset(g_ls[s].done, 0, sizeof(g_ls[s].done));
            memset(g_ls[s].valid, 0, sizeof(g_ls[s].valid));
            memcpy(g_ls[s].pos, pos[k], 12);
            g_ls[s].near_ = LsNearFor(li);
            g_lscTry[s] = true;   // (2.2.0-dev.67: its faces from the disk)
            memset(g_lscCheck[s], 0, sizeof(g_lscCheck[s]));
        }
        LsSlot& S = g_ls[s];
        {   // 2.2.0-dev.65: its near plane changed (its fitting edited): its faces again (old depths read with the new near are wrong)
            float nw = LsNearFor(li);
            if (nw != S.near_) { S.near_ = nw; memset(S.valid, 0, sizeof(S.valid)); memset(S.done, 0, sizeof(S.done)); g_lscTry[s] = true; }
        }
        float dx = S.pos[0] - pos[k][0], dy = S.pos[1] - pos[k][1], dz = S.pos[2] - pos[k][2];
        if (dx * dx + dy * dy + dz * dz > 1e-4f || S.far_ != farM) {
            // (2.2.0-dev.19: moved a little (a tied lamp settling, < 25 cm) at the same reach: the old maps shown until
            // the new ones are in; further, or another reach: wrong, none)
            if (dx * dx + dy * dy + dz * dz > 0.0625f || S.far_ != farM) { memset(S.valid, 0, sizeof(S.valid)); g_lscTry[s] = true; }
            memcpy(S.pos, pos[k], 12); S.far_ = farM; memset(S.done, 0, sizeof(S.done));
        }
        S.used = now;
        if (g_camKnown) {
            float cd = sqrtf(Dist2(S.pos, g_cam[3]));
            for (int f = 0; f < kLsFaces; ++f)
                if (S.done[f] > 1 && S.drawnDist[f] > 40 && cd < S.drawnDist[f] * 0.6f) S.done[f] = 0;   // (dev.52: 40 m, 0.6; was 60, 0.5)
                else if (g_lscCheck[s][f] && S.done[f] > 1 && cd < 40) { g_lscCheck[s][f] = false; S.done[f] = 0; }   // (2.2.0-dev.68: a loaded face drawn again (shown till then): a stale or partial file no longer stays)
        }
    }
}

// the slot + (its finished faces' mask | their front layers' mask << 5) / 1024 (2.2.0-dev.19/20: NewLook.hlsl's
// LampMapVis: a face not finished casts nothing; the front layer is the one read)
static float LsSlotOf(int lamp)
{
    if (lamp < 0 || !g_lsSrv) return -1;
    for (int q = 0; q < kLsSlots; ++q)
        if (g_ls[q].lamp == lamp) {
            int m = 0;
            // 2.2.0-dev.70: 2 bits a face: 0 none, 1 layer 0, 2 layer 1, 3 from the disk (tLampSMC); / 4096 (72 slots: 7 bits + 12 in a float)
            for (int f = 0; f < kLsFaces; ++f) if (g_ls[q].valid[f]) m |= (g_ls[q].cached[f] ? 3 : g_ls[q].front[f] ? 2 : 1) << (2 * f);
            // (2.2.0-dev.425: LampMapWait 711: a lamp with its slot but no face drawn yet: the slot alone, every face dark,
            // not "no map" (all of its light, through everything))
            return m || g_p[711].v > 0.5f ? (float)q + m / 4096.0f : -1.0f;
        }
    return -1;
}

// 2.2.0-dev.65: every slot's near plane (LampCB.lsNear: NewLook.hlsl LsNearQ)
static void LsNears(float* out) { for (int q = 0; q < kLsSlots; ++q) out[q] = g_ls[q].lamp >= 0 && g_ls[q].near_ > 0 ? g_ls[q].near_ : 0.1f; }

// ---- 2.2.0-dev.67: the maps kept on disk (LampShadowCache, 466): a finished face drawn within 40 m of the camera (all
// its casters in the game's cascade: never drawn again) is read back and saved (NewLook_lampshadows\, by the lamp's place
// and face; its distances as 16 bits, runs packed); a lamp that gets a slot loads them at once (no light leaking while
// its faces are drawn again: the user flew far away and back, every lamp was worked out again)
static char g_lscDir[MAX_PATH];
static const int kLscRb = 6;
static ID3D11Texture2D* g_lscRb[kLscRb];
struct LscRbInfo { int busy; unsigned frame; int face; float pos[3], far_, near_, dist; };
static LscRbInfo g_lscRbI[kLscRb];
static ID3D11Texture2D* g_lscTex;           // 2.2.0-dev.69: the faces from the disk (R16 distance / far), slot * 6 + face; dev.67 copied them
static ID3D11ShaderResourceView* g_lscSrv;   // into the depth atlas (R32_FLOAT -> its R32_TYPELESS depth layers): that did not take, the layer kept
                                             // another lamp's map ("not loaded" patches, wrong shadows that never went)
// 2.2.0-dev.86: s9 the maps' comparison sampler (bilinear, the texel's depth >= the reference passes): LsCmpAt reads
// 2 x 2 texels' tests filtered in one fetch (the callers save and put back s9 with s10..s13)
static ID3D11SamplerState* g_lsCmp;
static void LsBindCache(ID3D11DeviceContext* ctx)
{
    ctx->PSSetShaderResources(99, 1, &g_lscSrv); ctx->PSSetShaderResources(100, 1, &g_lsSrv2);
    if (!g_lsCmp) {
        D3D11_SAMPLER_DESC sd = {};
        sd.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT; sd.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sd.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(g_dev->CreateSamplerState(&sd, &g_lsCmp))) g_lsCmp = 0;
    }
    PsSmp(ctx, 9, 1, &g_lsCmp);
    BakeBind(ctx);   // 2.2.0-dev.267: t116, the baked light's table (bake.inc)
}   // (2.2.0-dev.75: t100 the faces' second layers)
static unsigned g_lscSaved, g_lscLoaded, g_lscMiss;
struct LscHead { char magic[4]; int ver, res, face; float tan_, pos[3], far_, near_, dist, flags; };
static bool LscOn() { return g_p[466].v > 0.5f && g_dir[0]; }
static float LscFlags() { return (g_p[461].v > 0.5f ? 1.0f : 0.0f) + (g_p[P_LAMP_SHADOW_CUT].v > 0.5f ? 2.0f : 0.0f) + (g_p[461].v > 1.5f ? 4.0f : 0.0f) + 16.0f; }   // (dev.494: + 16, dev.491: + 8: faces made before the phantom rule are old)   // (2.2.0-dev.383: + 4 the test without the widest)
static void LscName(char* out, const float* p, int face)
{
    if (!g_lscDir[0]) { sprintf(g_lscDir, "%sNewLook_lampshadows\\", g_dir); CreateDirectoryA(g_lscDir, 0); }
    unsigned h = 2166136261u;
    for (int j = 0; j < 3; ++j) { int v = (int)floorf(p[j] * 20 + 0.5f); for (int b = 0; b < 4; ++b) { h ^= (v >> (b * 8)) & 255; h *= 16777619u; } }
    sprintf(out, "%s%08x_%d.lsm", g_lscDir, h, face);
}
// a finished face to the disk: copied out now, written a few frames later (LscTick)
static void LscQueue(ID3D11DeviceContext* ctx, int slot, int face, int layer)
{
    for (int k = 0; k < kLscRb; ++k) {
        if (g_lscRbI[k].busy) continue;
        if (!g_lscRb[k]) {
            D3D11_TEXTURE2D_DESC d = {};
            d.Width = d.Height = kLsRes; d.MipLevels = 1; d.ArraySize = 1; d.Format = DXGI_FORMAT_R32_TYPELESS;   // (2.2.0-dev.71: 32 bits again)
            d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_lscRb[k]))) { g_lscRb[k] = 0; return; }
        }
        ctx->CopySubresourceRegion(g_lscRb[k], 0, 0, 0, 0, (layer & 1) ? g_lsTex2 : g_lsTex, layer >> 1, 0);   // (2.2.0-dev.75: two textures)
        LscRbInfo& I = g_lscRbI[k];
        const LsSlot& S = g_ls[slot];
        I.busy = 1; I.frame = g_frame; I.face = face; memcpy(I.pos, S.pos, 12); I.far_ = S.far_; I.near_ = S.near_; I.dist = S.drawnDist[face];
        return;
    }
}
static unsigned short g_lscBuf[kLsRes * kLsRes * 3 / 2 + 16];
static unsigned short g_lscQ[kLsRes * kLsRes];
static void LscWrite(const LscRbInfo& I, const float* z, UINT pitch)
{
    float a = I.far_ / (I.far_ - I.near_);
    int n = 0, cap = sizeof(g_lscBuf) / 2 - 4;
    unsigned short prev = 0; int run = 0;
    auto flush = [&]() {
        if (run >= 3) { g_lscBuf[n++] = 0xFFFF; g_lscBuf[n++] = (unsigned short)run; g_lscBuf[n++] = prev; }
        else for (int r = 0; r < run; ++r) g_lscBuf[n++] = prev;
        run = 0;
    };
    for (int y = 0; y < kLsRes; ++y) {
        const float* row = (const float*)((const char*)z + y * pitch);
        for (int x = 0; x < kLsRes; ++x) {
            float zz = row[x];
            float d = zz >= 1 ? I.far_ : a * I.near_ / (a - zz);
            float q = d / I.far_ * 65534.0f;
            unsigned short v = (unsigned short)(q < 0 ? 0 : q > 65534 ? 65534 : q + 0.5f);
            if (run && (v != prev || run == 65535)) flush();
            prev = v; ++run;
            if (n > cap) return;   // (cannot be: runs only shrink it)
        }
    }
    flush();
    char path[MAX_PATH];
    LscName(path, I.pos, I.face);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    LscHead h = { { 'N', 'L', 'S', 'M' }, 2, kLsRes,   // (2.2.0-dev.72: ver 2: dev.70's files are 16-bit coarse (acne): not read)
                   I.face, kLsTan, { I.pos[0], I.pos[1], I.pos[2] }, I.far_, I.near_, I.dist, LscFlags() };
    fwrite(&h, sizeof(h), 1, f);
    fwrite(g_lscBuf, 2, n, f);
    fclose(f);
    ++g_lscSaved;
}
// a face from the disk into its slot's layer 0; false: none (or made for another place, reach, fitting, casters)
static bool LscLoad(ID3D11DeviceContext* ctx, int q, int face)
{
    LsSlot& S = g_ls[q];
    char path[MAX_PATH];
    LscName(path, S.pos, face);
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    LscHead h;
    bool ok = fread(&h, sizeof(h), 1, f) == 1 && !memcmp(h.magic, "NLSM", 4) && h.ver == 2 && h.res == kLsRes && h.face == face && h.tan_ == kLsTan &&
              fabsf(h.pos[0] - S.pos[0]) < 0.02f && fabsf(h.pos[1] - S.pos[1]) < 0.02f && fabsf(h.pos[2] - S.pos[2]) < 0.02f &&
              fabsf(h.far_ - S.far_) < 1e-3f && fabsf(h.near_ - S.near_) < 1e-3f && h.flags == LscFlags();
    int n = ok ? (int)fread(g_lscBuf, 2, sizeof(g_lscBuf) / 2, f) : 0;
    fclose(f);
    if (!ok) {
        if (++g_lscMiss <= 12) Log("lamp shadow cache: %s not usable: pos %.2f %.2f %.2f / %.2f %.2f %.2f, far %.2f / %.2f, near %.2f / %.2f, flags %.0f / %.0f", path,
                                   h.pos[0], h.pos[1], h.pos[2], S.pos[0], S.pos[1], S.pos[2], h.far_, S.far_, h.near_, S.near_, h.flags, LscFlags());
        return false;
    }
    int o = 0, total = kLsRes * kLsRes;
    auto put = [&](unsigned short v, int cnt) {
        unsigned short u = v >= 65534 ? 65535 : v;   // (R16_UNORM: / 65535; the file's / 65534: 0.6 mm at 40 m)
        for (int r = 0; r < cnt && o < total; ++r) g_lscQ[o++] = u;
    };
    for (int i = 0; i < n && o < total; ) {
        if (g_lscBuf[i] == 0xFFFF) { if (i + 2 >= n) break; put(g_lscBuf[i + 2], g_lscBuf[i + 1]); i += 3; }
        else { put(g_lscBuf[i], 1); ++i; }
    }
    if (o < total) { ++g_lscMiss; return false; }
    if (!g_lscTex) {
        static bool failed;
        if (failed) return false;
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = d.Height = kLsRes; d.MipLevels = 1; d.ArraySize = kLsSlots * kLsFaces; d.Format = DXGI_FORMAT_R16_UNORM;
        d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_lscTex)) || FAILED(g_dev->CreateShaderResourceView(g_lscTex, 0, &g_lscSrv))) {
            if (g_lscTex) g_lscTex->Release();
            g_lscTex = 0; g_lscSrv = 0; failed = true;
            Log("lamp shadow cache: no texture for the loaded faces");
            return false;
        }
        Log("lamp shadow cache: %d faces' texture (%d MB)", kLsSlots * kLsFaces, kLsSlots * kLsFaces * kLsRes * kLsRes * 2 >> 20);
    }
    ctx->UpdateSubresource(g_lscTex, q * kLsFaces + face, 0, g_lscQ, kLsRes * 2, 0);
    S.cached[face] = true; S.valid[face] = true; S.done[face] = g_frame + 2; S.drawnDist[face] = h.dist;
    g_lscCheck[q][face] = true;
    ++g_lscLoaded;
    return true;
}
// 2.2.0-dev.381: what the selected lamp's map has between the lamp and the point in the cross (the user: lamp shadows
// "out of thin air" from LampShadowMaps, on a spillway). Read from its face on the disk (as last saved); the lamp window
// shows it, the log has it when it changes: the blocker's world point, to find the caster that the view does not show.
static char g_lsProbeTxt[200], g_lsProbeLog[200];
static void LsProbe()
{
    g_lsProbeTxt[0] = 0;
    if (g_lampSel < 0 || g_lampSel >= g_mapCount || g_aim[3] < 0.5f || g_p[P_LAMP_SHADOW_MAPS].v < 0.5f) return;
    int s = -1;
    for (int q = 0; q < kLsSlots; ++q) if (g_ls[q].lamp == g_lampSel) { s = q; break; }
    if (s < 0) { strcpy(g_lsProbeTxt, "map toward the cross: the lamp has no map now"); return; }
    const LsSlot& S = g_ls[s];
    float v[3] = { g_aim[0] - S.pos[0], g_aim[1] - S.pos[1], g_aim[2] - S.pos[2] };
    int bf = -1; float bx = 0, by = 0, bd = 0, bm = 9;
    for (int f = 0; f < kLsFaces; ++f) {
        float fw[3], r[3], u[3];
        LsAxes(f, fw, r, u);
        float d = v[0] * fw[0] + v[1] * fw[1] + v[2] * fw[2];
        if (d <= 0.01f) continue;
        float x = (v[0] * r[0] + v[1] * r[1] + v[2] * r[2]) / d / kLsTan, y = (v[0] * u[0] + v[1] * u[1] + v[2] * u[2]) / d / kLsTan;
        float m = fabsf(x) > fabsf(y) ? fabsf(x) : fabsf(y);
        if (m <= 1 && m < bm) { bm = m; bf = f; bx = x; by = y; bd = d; }
    }
    if (bf < 0) return;
    static unsigned short dep[kLsRes * kLsRes];
    static char lastPath[MAX_PATH];
    static DWORD lastRead;
    char path[MAX_PATH];
    LscName(path, S.pos, bf);
    DWORD now = GetTickCount();
    if (strcmp(path, lastPath) || now - lastRead > 2000) {   // (read again every 2 s: a face drawn again)
        lastRead = now; strcpy(lastPath, path);
        memset(dep, 0xFF, sizeof(dep));
        FILE* f = fopen(path, "rb");
        LscHead h;
        if (!f || fread(&h, sizeof(h), 1, f) != 1) { if (f) fclose(f); lastPath[0] = 0; sprintf(g_lsProbeTxt, "map toward the cross: face %d not on the disk yet", bf); return; }
        if (h.flags != LscFlags() || fabsf(h.near_ - S.near_) > 1e-3f || fabsf(h.far_ - S.far_) > 1e-3f) {   // 2.2.0-dev.382: made with other settings: not what is shown
            fclose(f); lastPath[0] = 0;
            sprintf(g_lsProbeTxt, "map toward the cross: face %d on the disk is old (other settings): wait till it is drawn again", bf);
            return;
        }
        int n = (int)fread(g_lscBuf, 2, sizeof(g_lscBuf) / 2, f);
        fclose(f);
        int o = 0;
        for (int i = 0; i < n && o < kLsRes * kLsRes; ) {
            if (g_lscBuf[i] == 0xFFFF) { if (i + 2 >= n) break; for (int r = 0; r < g_lscBuf[i + 1] && o < kLsRes * kLsRes; ++r) dep[o++] = g_lscBuf[i + 2]; i += 3; }
            else { dep[o++] = g_lscBuf[i]; ++i; }
        }
    }
    int px = (int)((bx + 1) * 0.5f * kLsRes), py = (int)((1 - by) * 0.5f * kLsRes);
    px = px < 0 ? 0 : px >= kLsRes ? kLsRes - 1 : px; py = py < 0 ? 0 : py >= kLsRes ? kLsRes - 1 : py;
    // the nearest depth in 3 x 3 texels (the filter's reach)
    float dm = 1e9f;
    for (int yy = py - 1; yy <= py + 1; ++yy) for (int xx = px - 1; xx <= px + 1; ++xx) {
        if (xx < 0 || yy < 0 || xx >= kLsRes || yy >= kLsRes) continue;
        unsigned short q = dep[yy * kLsRes + xx];
        float d = q >= 65534 ? 1e9f : q / 65534.0f * S.far_;
        if (d < dm) dm = d;
    }
    float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (dm < bd - 0.3f) {
        float k = dm / bd;
        float o[3] = { S.pos[0] + v[0] * k, S.pos[1] + v[1] * k, S.pos[2] + v[2] * k };
        sprintf(g_lsProbeTxt, "map toward the cross: BLOCKED %.1f m from the lamp at %.1f %.1f %.1f (cross %.1f m away; face %d texel %d %d)", len * k, o[0], o[1], o[2], len, bf, px, py);
    } else sprintf(g_lsProbeTxt, "map toward the cross: open (cross %.1f m away, face %d texel %d %d)", len, bf, px, py);
    static DWORD lastLog;
    if (now - lastLog > 1000 && strcmp(g_lsProbeTxt, g_lsProbeLog)) {
        lastLog = now; strcpy(g_lsProbeLog, g_lsProbeTxt);
        Log("lamp %d %s; lamp at %.2f %.2f %.2f, cross at %.2f %.2f %.2f", g_lampSel + 1, g_lsProbeTxt, S.pos[0], S.pos[1], S.pos[2], g_aim[0], g_aim[1], g_aim[2]);
    }
}
// at the cascade's start: the copies out written; the new lamps' faces loaded (2 lamps a frame)
static void LscTick(ID3D11DeviceContext* ctx)
{
    if (ctx->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE) return;   // (read back / uploaded on the immediate context only)
    {   // 2.2.0-dev.382: LampShadowSmall / LampShadowCutouts changed: every lamp's faces drawn again (were kept with the
        // old casters till the lamp moved: the user's test of LampShadowSmall "changed nothing")
        static float s_flags = -1;
        float fl = LscFlags();
        if (s_flags >= 0 && fl != s_flags) {
            for (int q = 0; q < kLsSlots; ++q) { memset(g_ls[q].valid, 0, sizeof(g_ls[q].valid)); memset(g_ls[q].done, 0, sizeof(g_ls[q].done)); g_lscTry[q] = g_ls[q].lamp >= 0; }
            for (int k = 0; k < kLscRb; ++k) g_lscRbI[k].busy = 0;   // (the copies out made with the old casters)
            Log("lamp shadow maps: casters changed (flags %.0f -> %.0f): all faces drawn again", s_flags, fl);
        }
        s_flags = fl;
    }
    for (int k = 0; k < kLscRb; ++k) {
        LscRbInfo& I = g_lscRbI[k];
        if (!I.busy || g_frame - I.frame < 3) continue;
        D3D11_MAPPED_SUBRESOURCE m;
        HRESULT hr = ctx->Map(g_lscRb[k], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m);
        if (hr == DXGI_ERROR_WAS_STILL_DRAWING) continue;
        if (SUCCEEDED(hr)) { LscWrite(I, (const float*)m.pData, m.RowPitch); ctx->Unmap(g_lscRb[k], 0); }
        I.busy = 0;
    }
    int loads = 0;
    for (int q = 0; q < kLsSlots && loads < 2; ++q) {
        if (!g_lscTry[q]) continue;
        g_lscTry[q] = false;
        LsSlot& S = g_ls[q];
        if (S.lamp < 0 || !LscOn()) continue;
        ++loads;
        for (int f = 0; f < kLsFaces; ++f) if (!S.valid[f]) LscLoad(ctx, q, f);   // (dev.69: a face being drawn goes on: its drawing replaces it when done)
    }
    static DWORD said;
    if ((g_lscSaved || g_lscLoaded) && GetTickCount() - said > 15000) {
        said = GetTickCount();
        Log("lamp shadow cache: %u faces saved, %u loaded, %u not usable (%s)", g_lscSaved, g_lscLoaded, g_lscMiss, g_lscDir);
    }
}

// a lamp's light radius changed etc.: every map again
static void LsInvalidate() { for (int q = 0; q < kLsSlots; ++q) { memset(g_ls[q].done, 0, sizeof(g_ls[q].done)); memset(g_ls[q].valid, 0, sizeof(g_ls[q].valid)); } }

// the face to draw this frame: one never drawn first, then the oldest
// the face to draw next: a face not drawn yet, of the lamp nearest to the camera; none: nothing to draw
static bool LsPickFace()
{
    g_lsFace = g_lsFaceSlot = -1;
    DWORD now = GetTickCount();
    float best = 1e30f;
    for (int q = 0; q < kLsSlots; ++q) {
        if (g_ls[q].lamp < 0 || now - g_ls[q].used > 500) continue;
        float d = g_camKnown ? Dist2(g_ls[q].pos, g_cam[3]) : 0;
        for (int f = 0; f < kLsFaces; ++f) {
            float df = g_ls[q].valid[f] ? d * 4 + 400 : d;   // 2.2.0-dev.52: a face with no map yet first (its light leaks), a redraw later
            if (g_ls[q].done[f] < 2 && df < best) { best = df; g_lsFace = f; g_lsFaceSlot = q; }
        }
    }
    return g_lsFace >= 0;
}

static ID3D11Buffer* LsCbFor(ID3D11DeviceContext* ctx, int off)
{
    for (int k = 0; k < g_lsCbN; ++k)
        if (g_lsCb[k].off == off) {
            if (g_lsCb[k].frame != g_frame + 1) {   // this frame's face view in it
                static char buf[1024];
                memset(buf, 0, sizeof(buf));
                memcpy(buf + off, g_lsM, 64);
                ctx->UpdateSubresource(g_lsCb[k].b, 0, 0, buf, 0, 0);
                g_lsCb[k].frame = g_frame + 1;
            }
            return g_lsCb[k].b;
        }
    if (g_lsCbN >= 16) return 0;
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 1024; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    ID3D11Buffer* b = 0;
    if (FAILED(NlBuf(__FILE__, __LINE__, &bd, 0, &b))) return 0;
    g_lsCb[g_lsCbN].b = b; g_lsCb[g_lsCbN].off = off; g_lsCb[g_lsCbN].frame = 0;
    ++g_lsCbN;
    return LsCbFor(ctx, off);
}

// (sunshadow.inc) 1.65: a draw recorded for maps tgts, drawn with the others after the game's shadow pass
static bool SsRecord(ID3D11DeviceContext* ctx, VsInfo* e, const DrawCall& d, unsigned tgts, ID3D11PixelShader* ps);
static bool BigPhantomDraw(ID3D11DeviceContext* ctx, VsInfo* e, const DrawCall& d);   // (sunshadow.inc, dev.491)

// After every game draw: inside the sun map's widest cascade, the same draw again into this frame's lamp face.
static void LsAfterDraw(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    if (!g_sunShadowTex || !g_lsSrv || g_p[P_LAMP_SHADOW_MAPS].v < 0.5f) return;
    ID3D11DepthStencilView* dsv = 0;   // (1.65: asked once a draw, not held: bound for the draw)
    ID3D11Resource* res = DrawDsv(ctx, &dsv);
    if (!dsv) return;
    if (res != g_sunShadowTex) { return; }
    D3D11_VIEWPORT vp; UINT nv = 1;
    ctx->RSGetViewports(&nv, &vp);
    if (!nv || (vp.TopLeftY < vp.Height * 1.5f && g_p[461].v < 0.5f)) { return; }
    if (vp.TopLeftY >= vp.Height * 1.5f && g_p[461].v > 1.5f) { return; }   // 2.2.0-dev.383 (LampShadowSmall 2, a test: the spillway's shadows out of thin air from the widest cascade's coarse meshes?)   // not the widest cascade (2.2.0-dev.61: LampShadowSmall: all of them: the game leaves the posts and poles out of the widest)
    static unsigned s_bud = 100;   // 2.2.0-dev.52: this frame's share (the cursor moves by the last one)
    if (g_lsRunFrame != g_frame + 1) {   // the cascade starts
        bool first = !g_lsRunFrame;
        LscTick(ctx);   // 2.2.0-dev.67: the disk (LampShadowCache)
        g_lsRunFrame = g_frame + 1;
        g_lsLastDraws = g_lsDraws; g_lsDraws = 0;
        g_lsLastIdx = g_lsIdx; g_lsIdx = 0;
        g_lsCursor += s_bud;
        bool slotGone = g_lsFace >= 0 && (g_ls[g_lsFaceSlot].lamp < 0 || g_ls[g_lsFaceSlot].done[g_lsFace] == 0);
        if (first || g_lsFace < 0 || g_lsCursor >= g_lsLastIdx || slotGone) {   // the face is finished: the next one
            if (g_lsFace >= 0 && !first && !slotGone) {
                LsSlot& D = g_ls[g_lsFaceSlot];
                D.done[g_lsFace] = g_frame + 2;
                D.drawnDist[g_lsFace] = g_camKnown ? sqrtf(Dist2(D.pos, g_cam[3])) : 0;
                ++g_lsFacesMade;
                // 2.2.0-dev.20: the finished layer becomes the one read
                D.front[g_lsFace] ^= 1;
                D.valid[g_lsFace] = true;
                D.cached[g_lsFace] = false;   // (2.2.0-dev.69: its own drawing, no longer the disk's)
                if (LscOn() && D.drawnDist[g_lsFace] <= 40 && ctx->GetType() == D3D11_DEVICE_CONTEXT_IMMEDIATE) LscQueue(ctx, g_lsFaceSlot, g_lsFace, (g_lsFaceSlot * kLsFaces + g_lsFace) * 2 + D.front[g_lsFace]);   // (2.2.0-dev.67: final: to the disk)
            }
            g_lsCursor = 0;
            if (LsPickFace()) {
                LsSlot& S = g_ls[g_lsFaceSlot];
                LsMatrix(S.pos, S.far_, S.near_ > 0 ? S.near_ : 0.1f, g_lsFace, g_lsM);
                for (int k = 0; k < g_lsCbN; ++k) g_lsCb[k].frame = 0;   // the new view into our constants
                g_lsDrawLayer = (g_lsFaceSlot * kLsFaces + g_lsFace) * 2 + (S.front[g_lsFace] ^ 1);   // (2.2.0-dev.20: the layer not read)
                ctx->ClearDepthStencilView(g_lsDsv[g_lsDrawLayer], D3D11_CLEAR_DEPTH, 1.0f, 0);
                if (!S.done[g_lsFace]) S.done[g_lsFace] = 1;   // being drawn: counts as oldest-but-one
            }
        }
        // LampShadowBudget; twice that for a face with no map yet (its light leaks till it is in)
        s_bud = (unsigned)g_p[P_LAMP_SHADOW_BUDGET].v;
        if (g_lsFace >= 0 && !g_ls[g_lsFaceSlot].valid[g_lsFace]) s_bud *= 2;
    }
    unsigned budget = s_bud;
    if (g_lsFace < 0 || g_lsDrawLayer < 0) { return; }
    VsInfo* e = DrawVs(ctx);   // (1.65: asked once a draw)
    if (!e || e->vpSlot < 0 || e->car || e->vpSlot == e->wSlot || e->vpOff + 64 > 1024) { return; }
    unsigned idx = g_lsIdx++;
    if (idx < g_lsCursor || idx >= g_lsCursor + budget) { return; }   // another frame's share
    if (BigPhantomDraw(ctx, e, d)) { return; }   // dev.491: a far LOD piece the picture dropped (the spillway's phantom)
    ID3D11Buffer* our = LsCbFor(ctx, e->vpOff);
    if (!our) { return; }
    {   // 1.65: recorded, drawn after the game's pass with the shadow replays (target 10): no depth target switch here
        ID3D11PixelShader* ps = 0;
        ctx->PSGetShader(&ps, 0, 0);
        bool rec = SsRecord(ctx, e, d, 1 << 10, ps && PsIsCut(ps) ? ps : 0);   // (SsFlush keeps cut-outs if LampShadowCutouts)
        if (ps) ps->Release();
        if (rec) { ++g_lsDraws; return; }
    }
    // save, draw into the lamp face, restore (its state could not be kept)
    ID3D11RenderTargetView* savedRtv = 0;
    ID3D11DepthStencilView* dummy = 0;
    ctx->OMGetRenderTargets(1, &savedRtv, &dummy);
    if (dummy) dummy->Release();
    ID3D11Buffer* savedCb = 0;
    ctx->VSGetConstantBuffers(e->vpSlot, 1, &savedCb);
    ID3D11RasterizerState* savedRs = 0;
    ctx->RSGetState(&savedRs);
    ctx->VSSetConstantBuffers(e->vpSlot, 1, &our);
    OmSet(ctx, 0, 0, g_lsDsv[g_lsDrawLayer]);
    D3D11_VIEWPORT fv = { 0, 0, (float)kLsRes, (float)kLsRes, 0, 1 };
    ctx->RSSetViewports(1, &fv);
    ctx->RSSetState(g_lsRs);
    ID3D11PixelShader* savedPs = 0;
    bool cut = g_p[P_LAMP_SHADOW_CUT].v > 0.5f;
    if (!cut) { ctx->PSGetShader(&savedPs, 0, 0); oPSSetShader(ctx, 0, 0, 0); }   // depth only: no pixel shader
    Replay(ctx, d);
    if (!cut) { oPSSetShader(ctx, savedPs, 0, 0); if (savedPs) savedPs->Release(); }
    ++g_lsDraws;
    ctx->VSSetConstantBuffers(e->vpSlot, 1, &savedCb);
    OmSet(ctx, savedRtv ? 1 : 0, &savedRtv, dsv);
    if (savedRtv) savedRtv->Release();
    ctx->RSSetViewports(1, &vp);
    ctx->RSSetState(savedRs);
    if (savedCb) savedCb->Release();
    if (savedRs) savedRs->Release();
}
