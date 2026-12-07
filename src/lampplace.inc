// ---------------------------------------------------------------- lamps by sample (2.2.0-dev.409)
// The user: hundreds of lamps in the subway set by hand, each fitted; the same fittings are pieces of one big model,
// turned every way. A sample: the lamps set up by hand on one fitting, and that fitting's piece of the model (its
// vertices) with the pieces touching it. While the placement window is open (Ctrl+M in the lamp editor) every model
// drawn with the sample's look (its first texture's size / format, its vertex stride) has its mesh read (worldedit.inc
// WeMeshOf, the vertices kept: g_bsKeepGeo); a piece with the same triangles and vertices whose vertices fit the
// sample's after a turn (lpmath.inc LpFit, under 1 cm) and with the touching pieces where they should be is the same
// fitting: it gets the sample's lamps, turned with it. A lamp of the sample deleted (Shift+J) leaves that place out.
// Lamps by hand near such a place: fitted onto it (or left alone). The lamps stay tied to the sample (" M<s>:<k>").
// Samples: NewLook_lamp_samples.txt.
#include "lpmath.inc"

static const int kLpMax = 256, kLpExtra = 16, kLpBulbs = 8, kLpExMax = 4096, kLpVMax = 20000;
struct LpBulb { float lp[3], ld[3]; int hasDir; MapLamp proto; int nOld; float old[4][3]; float lu[3]; int hasU; };   // lu: its width axis (2.2.0-dev.416: the turn about the aim)   // old: its earlier places (2.2.0-dev.414: copies there move)   // place / aim less the anchor's centre (the mesh's units)
struct LpSample {
    char name[32];
    UINT tw, th, stride; int tf;          // its look: the first texture's size and format, the vertex stride
    int nv, nt; float* v; float ext;      // the anchor piece: vertices less its centre, triangles; its largest offset
    int ne, ent[kLpExtra], env[kLpExtra]; float ec[kLpExtra][3];   // the pieces touching it: triangles, vertices, centre less the anchor's
    int nb; LpBulb b[kLpBulbs];
    int placed, fitted, moved;            // this session
    float tolCm;                          // 2.2.0-dev.474: the shape tolerance, cm (0: auto, 1 % of its size, at least 1 cm): saved as "D <cm>"
    int follow;                           // 2.2.0-dev.480: its lamps lit as the game lights the fitting: 0 off, 1 lit = this texture, 2 lit = another one (made while dark); saved "F mode"
    int nfd; UINT fd[16][3];              // 2.2.0-dev.480: the game's draws (index count, start, base) it was found in: the ones followed; saved "W a b base"
    int useTex; unsigned thash;           // 2.2.0-dev.478: "compare texture pixels": its texture's content hashed (LpTexHash; red / yellow lights: one size, other colours); saved "H use hash"
    int useSig; unsigned asig, esig[kLpExtra];   // 2.2.0-dev.476: "compare vertex data": the pieces' UV / colour (WeMesh gsig) must match too; saved "G use anchor e..."
    int anyTex;                           // 2.2.0-dev.473: the texture not compared (only the vertex size): saved as "T 1"
    UINT gl[4];                           // 2.2.0-dev.486: follow 4: the game's glare draw (index count, start, base, texture width; 0: not learned yet): saved "Z a b base tw"
};
static LpSample g_bs[kLpMax];
// 2.2.0-dev.473: a draw has the sample's look (its texture size / format unless anyTex, its vertex stride)
static float LpTol(const LpSample& S) { return S.tolCm > 0 ? S.tolCm * 0.01f : fmaxf(0.01f, S.ext * 0.01f); }   // 2.2.0-dev.474 (m)
static bool LpLookOk(const LpSample& S, UINT tw, UINT th, int tf, UINT stride, unsigned hx)
{ return S.stride == stride && (S.anyTex || (S.tw == tw && S.th == th && S.tf == tf && (!S.useTex || !S.thash || hx == S.thash))); }   // (2.2.0-dev.478: + the pixels)
// 2.2.0-dev.478: the texture in the pixel shader's slot 0, its content hashed (a mip of at most 64 x 64), kept by its
// pointer and description; 0: not known yet / none. 2.2.0-dev.479 (the user: FPS fell): never waits: the mip copied out
// now (8 at a time), read 2+ frames later without waiting (LpTexTick), meanwhile 0 (the draw is looked at again later)
struct LpTxC { void* p; UINT w, h, f, m; unsigned hx; };
static LpTxC g_txCache[4096];
struct LpTxJob { ID3D11Texture2D *src, *st; UINT w, h, f, m, cw, ch; unsigned frame; };
static LpTxJob g_txJob[8];
static unsigned g_txJobsDone, g_txJobsMade;
static unsigned LpTxSlot(void* t, const D3D11_TEXTURE2D_DESC& td)
{
    unsigned long long key = (unsigned long long)(size_t)t ^ ((unsigned long long)td.Width << 20) ^ ((unsigned long long)td.Height << 36) ^ ((unsigned long long)td.Format << 52);
    return ((unsigned)(key ^ (key >> 29)) * 2654435761u) >> 20;
}
static void LpTxStore(void* t, UINT w, UINT h, UINT f, UINT m, unsigned hx)
{
    D3D11_TEXTURE2D_DESC td = {}; td.Width = w; td.Height = h; td.Format = (DXGI_FORMAT)f;
    unsigned slot = LpTxSlot(t, td);
    LpTxC* put = &g_txCache[slot];
    for (int q = 0; q < 8; ++q) { LpTxC& c = g_txCache[(slot + q) & 4095]; if (!c.p || c.p == t) { put = &c; break; } }
    put->p = t; put->w = w; put->h = h; put->f = f; put->m = m; put->hx = hx;
}
static void LpTexTick(ID3D11DeviceContext* ctx)
{
    static unsigned last = ~0u;
    if (last == g_frame) return;
    last = g_frame;
    for (int k = 0; k < 8; ++k) {
        LpTxJob& J = g_txJob[k];
        if (!J.st || g_frame - J.frame < 2) continue;
        D3D11_MAPPED_SUBRESOURCE ms;
        HRESULT hr = ctx->Map(J.st, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &ms);
        if (hr == DXGI_ERROR_WAS_STILL_DRAWING && g_frame - J.frame < 60) continue;
        unsigned hx = 1;   // (cannot be read: a value no sample has)
        if (SUCCEEDED(hr)) {
            int f = (int)J.f;
            bool bc = (f >= 70 && f <= 84) || (f >= 94 && f <= 99);
            bool bc8 = (f >= 70 && f <= 72) || (f >= 79 && f <= 81);   // BC1 / BC4: 8 bytes a block
            UINT rowB = bc ? ((J.cw + 3) / 4) * (bc8 ? 8 : 16) : J.cw * (f == 10 || f == 11 ? 8 : f == 2 ? 16 : 4);
            UINT rows = bc ? (J.ch + 3) / 4 : J.ch;
            if (rowB > ms.RowPitch) rowB = ms.RowPitch;
            unsigned hh = 2166136261u;
            for (UINT y = 0; y < rows; ++y) { const unsigned char* p = (const unsigned char*)ms.pData + y * ms.RowPitch; for (UINT x = 0; x < rowB; ++x) { hh ^= p[x]; hh *= 16777619u; } }
            hx = hh > 1 ? hh : 2;
            ctx->Unmap(J.st, 0);
        }
        LpTxStore(J.src, J.w, J.h, J.f, J.m, hx);
        J.st->Release(); J.src->Release();
        memset(&J, 0, sizeof(J));
        ++g_txJobsDone;
    }
}
static unsigned LpTexHash(ID3D11DeviceContext* ctx)
{
    LpTexTick(ctx);
    ID3D11ShaderResourceView* sv = 0;
    ctx->PSGetShaderResources(0, 1, &sv);
    if (!sv) return 0;
    ID3D11Resource* r = 0;
    sv->GetResource(&r);
    sv->Release();
    if (!r) return 0;
    D3D11_RESOURCE_DIMENSION dim;
    r->GetType(&dim);
    if (dim != D3D11_RESOURCE_DIMENSION_TEXTURE2D) { r->Release(); return 0; }
    ID3D11Texture2D* t = (ID3D11Texture2D*)r;
    D3D11_TEXTURE2D_DESC td; t->GetDesc(&td);
    unsigned slot = LpTxSlot(t, td);
    for (int q = 0; q < 8; ++q) {
        LpTxC& c = g_txCache[(slot + q) & 4095];
        if (c.p == t && c.w == td.Width && c.h == td.Height && c.f == (UINT)td.Format && c.m == td.MipLevels) { r->Release(); return c.hx; }
    }
    int fr = -1;
    for (int k = 0; k < 8; ++k) { if (g_txJob[k].src == t) { r->Release(); return 0; } if (!g_txJob[k].st && fr < 0) fr = k; }   // (being read / a free job)
    if (fr < 0 || td.SampleDesc.Count != 1) { r->Release(); return 0; }
    UINT mip = 0;
    while (mip + 1 < td.MipLevels && ((td.Width >> mip) > 64 || (td.Height >> mip) > 64)) ++mip;
    UINT w = td.Width >> mip, h = td.Height >> mip; if (!w) w = 1; if (!h) h = 1;
    D3D11_TEXTURE2D_DESC sd = {};
    sd.Width = w; sd.Height = h; sd.MipLevels = 1; sd.ArraySize = 1; sd.Format = td.Format; sd.SampleDesc.Count = 1;
    sd.Usage = D3D11_USAGE_STAGING; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D* st = 0;
    if (FAILED(g_dev->CreateTexture2D(&sd, 0, &st)) || !st) { LpTxStore(t, td.Width, td.Height, (UINT)td.Format, td.MipLevels, 1); r->Release(); return 1; }
    ctx->CopySubresourceRegion(st, 0, 0, 0, 0, t, D3D11CalcSubresource(mip, 0, td.MipLevels), 0);
    LpTxJob& J = g_txJob[fr];
    J.src = t; J.st = st; J.w = td.Width; J.h = td.Height; J.f = (UINT)td.Format; J.m = td.MipLevels; J.cw = w; J.ch = h; J.frame = g_frame;   // (src: our reference kept)
    ++g_txJobsMade;
    return 0;
}
static int g_bsN, g_bsRow, g_bsNearMode;
static float g_bsCtxR;   // 2.2.0-dev.475: a new sample's neighbours: 0 only the touching pieces, else also the object's pieces within this many m (their places tell like fittings apart: a traffic light's red / yellow head)   // near: 0 fit the hand lamp onto the place, 1 leave it
static unsigned g_prStart, g_prReports;   // 2.2.0-dev.486: (the probe's, below)
static unsigned g_folBuilt; static int g_folLog;   // 2.2.0-dev.480: the followed draws' table made for (0: again); the follow log's lines
// 2.2.0-dev.479: the hash wanted for this draw: only if some sample compares pixels and has this size / format
static bool LpTexWanted(UINT tw, UINT th, int tf, int only)
{
    if (!tw) return false;
    for (int q = 0; q < g_bsN; ++q) {
        if (only >= 0 && q != only) continue;
        const LpSample& S = g_bs[q];
        if (S.useTex && S.thash && !S.anyTex && S.tw == tw && S.th == th && S.tf == tf) return true;
    }
    return false;
}
static float g_bsRadius = 80;
static bool g_bsAuto = true;
static unsigned g_bsVer = 1;
struct LpEx { int s; float p[3]; };
static LpEx g_bsEx[kLpExMax];
static int g_bsExN;
struct LpHit { int s; float R[9], c[3]; };
static char g_bsPath[MAX_PATH];
static unsigned long long g_bsMkKey;
static UINT g_bsMkA, g_bsMkB;
static INT g_bsMkBase;
static float g_bsMkX[3][3], g_bsMkT[3], g_bsMkAim[3];
static unsigned g_bsMkFrame;
static int g_bsAsk = -1;   // an action waiting for a second Enter (its row)
static bool g_bsSaveDirty, g_bsGridOld = true;
static DWORD g_bsSaveAt;
static unsigned g_bsFits, g_bsFitFail;   // pieces tried / not fitting (the log)
// 2.2.0-dev.414: "update the sample from this lamp": the lamp's fitting found among the places drawn (the nearest within 3 m),
// its place / aim there in the piece's units become the sample lamp's; the copies at the old place move
static int g_bsUpdS = -1, g_bsUpdK, g_bsUpdLamp;
static unsigned g_bsUpdAt;
static float g_bsUpdBest, g_bsUpdLp[3], g_bsUpdLd[3], g_bsUpdLu[3];
static bool g_bsUpdGot;
// 2.2.0-dev.448 (the user: the tunnel lamps never got the sample's lamps, no way to see why): "test sample": nothing put,
// the pieces round the camera (the sample's radius) drawn as boxes: green = found (would get the lamps), yellow = the
// same vertex / triangle counts but the shape does not fit (the turn's error over the tolerance), orange = fits, the
// touching pieces missing, grey = about its size with the same look but split differently (other counts), blue = the
// same counts but another look (texture size / format or vertex stride: never looked at by the auto placing)
static bool g_bsTest;
enum { LT_OK, LT_FIT, LT_TOUCH, LT_SPLIT, LT_LOOK, LT_N };
struct LtBox { unsigned long long k; unsigned f; int kind; float err; float c[8][3]; float w[3], size[3]; int nv, nt, stride, tf; unsigned tw, th, hx; };   // (2.2.0-dev.449: + what it is, for the comparison)
static const int kLtMax = 2048;
static LtBox g_lt[kLtMax];
static unsigned long long g_ltSeenK[4096];
static unsigned g_ltSeenF[4096];
static int g_ltLogN, g_ltMeshes, g_ltNoMat;
static float g_ltBestErr;   // the yellow ones' smallest error (m)
static LtBox g_ltAim; static bool g_ltAimOk;   // 2.2.0-dev.449: the box nearest the screen's middle (compared in the window)
static float g_ltSSize[3];   // the sample piece's size (its box, the mesh's units, largest first)
static unsigned g_ltTw, g_ltTh, g_ltHx; static int g_ltTf, g_ltStride;   // (2.2.0-dev.478: + the pixels' hash)   // the draw now (LtAdd)

// ---- saving
static void LpSave()
{
    FILE* f = fopen(g_bsPath, "w");
    if (!f) return;
    fprintf(f, "# NewLook lamp samples (2.2.0-dev.409, Ctrl+M in the lamp editor). S name tw th format stride vertices triangles;\n"
               "# V the anchor piece's vertices (less its centre); E touching piece: triangles vertices centre; L lamp: place aim hasAim\n"
               "# r g b group channel cone yaw pitch width height glowSet glow glowR beam halo breakable always fit prio stat [spill %%]; X left-out place\n");
    for (int s = 0; s < g_bsN; ++s) {
        const LpSample& S = g_bs[s];
        fprintf(f, "S %s %u %u %d %u %d %d\n", S.name, S.tw, S.th, S.tf, S.stride, S.nv, S.nt);
        if (S.anyTex) fprintf(f, "T 1\n");   // (2.2.0-dev.473)
        if (S.tolCm > 0) fprintf(f, "D %g\n", S.tolCm);   // (2.2.0-dev.474)
        if (S.thash) fprintf(f, "H %d %u\n", S.useTex, S.thash);   // (2.2.0-dev.478)
        if (S.follow) fprintf(f, "F %d\n", S.follow);   // (2.2.0-dev.480)
        if (S.gl[0]) fprintf(f, "Z %u %u %d %u\n", S.gl[0], S.gl[1], (int)S.gl[2], S.gl[3]);   // (2.2.0-dev.486)
        for (int q = 0; q < S.nfd; ++q) fprintf(f, "W %u %u %d\n", S.fd[q][0], S.fd[q][1], (int)S.fd[q][2]);
        fprintf(f, "V");
        for (int k = 0; k < S.nv * 3; ++k) fprintf(f, " %.5f", S.v[k]);
        fprintf(f, "\n");
        for (int e = 0; e < S.ne; ++e) fprintf(f, "E %d %d %.5f %.5f %.5f\n", S.ent[e], S.env[e], S.ec[e][0], S.ec[e][1], S.ec[e][2]);
        if (S.asig) { fprintf(f, "G %d %u", S.useSig, S.asig); for (int e = 0; e < S.ne; ++e) fprintf(f, " %u", S.esig[e]); fprintf(f, "\n"); }   // (2.2.0-dev.476)
        for (int k = 0; k < S.nb; ++k) {
            const LpBulb& b = S.b[k];
            const MapLamp& P = b.proto;
            fprintf(f, "L %.4f %.4f %.4f %.5f %.5f %.5f %d %.4f %.4f %.4f %d %d %.1f %.1f %.1f %.2f %.2f %d %.2f %.2f %.1f %.1f %d %d %.2f %d %d %g\n",
                    b.lp[0], b.lp[1], b.lp[2], b.ld[0], b.ld[1], b.ld[2], b.hasDir, P.c[0], P.c[1], P.c[2], P.group, P.channel, P.cone, P.aimYaw,
                    P.aimPitch, P.width, P.height, P.glowSet, P.glow, P.glowR, P.beam, P.halo, (int)P.breakable, (int)P.always, P.fit, (int)P.prio, (int)P.stat, P.spill);   // (2.2.0-dev.413: + spill)
        }
        for (int x = 0; x < g_bsExN; ++x) if (g_bsEx[x].s == s) fprintf(f, "X %.3f %.3f %.3f\n", g_bsEx[x].p[0], g_bsEx[x].p[1], g_bsEx[x].p[2]);
        for (int k = 0; k < S.nb; ++k)   // 2.2.0-dev.414: the lamps' earlier places
            for (int q = 0; q < S.b[k].nOld; ++q) fprintf(f, "O %d %.4f %.4f %.4f\n", k, S.b[k].old[q][0], S.b[k].old[q][1], S.b[k].old[q][2]);
        for (int k = 0; k < S.nb; ++k)   // 2.2.0-dev.416: the lamps' width axes
            if (S.b[k].hasU) fprintf(f, "U %d %.5f %.5f %.5f\n", k, S.b[k].lu[0], S.b[k].lu[1], S.b[k].lu[2]);
    }
    fclose(f);
}
static void LpLoad()
{
    for (int s = 0; s < g_bsN; ++s) free(g_bs[s].v);
    g_bsN = 0; g_bsExN = 0;
    FILE* f = fopen(g_bsPath, "r");
    if (!f) return;
    char tag[8];
    LpSample* S = 0;
    while (fscanf(f, " %7s", tag) == 1) {
        if (tag[0] == '#') { int c; while ((c = fgetc(f)) != EOF && c != '\n') {} continue; }
        if (!strcmp(tag, "S")) {
            S = 0;
            if (g_bsN >= kLpMax) continue;
            LpSample& N = g_bs[g_bsN];
            memset(&N, 0, sizeof(N));
            if (fscanf(f, " %31s %u %u %d %u %d %d", N.name, &N.tw, &N.th, &N.tf, &N.stride, &N.nv, &N.nt) != 7 || N.nv < 3 || N.nv > kLpVMax) continue;
            N.v = (float*)malloc(N.nv * 12);
            if (!N.v) continue;
            S = &N; ++g_bsN;
        } else if (!strcmp(tag, "V") && S) {
            for (int k = 0; k < S->nv * 3; ++k) if (fscanf(f, "%f", &S->v[k]) != 1) S->v[k] = 0;
            S->ext = 0;
            for (int k = 0; k < S->nv * 3; ++k) S->ext = fmaxf(S->ext, fabsf(S->v[k]));
        } else if (!strcmp(tag, "E") && S && S->ne < kLpExtra) {
            int e = S->ne;
            if (fscanf(f, "%d %d %f %f %f", &S->ent[e], &S->env[e], &S->ec[e][0], &S->ec[e][1], &S->ec[e][2]) == 5) ++S->ne;
        } else if (!strcmp(tag, "L") && S && S->nb < kLpBulbs) {
            LpBulb& b = S->b[S->nb];
            MapLamp& P = b.proto;
            MapLampClear(P);
            int brk = 0, alw = 0, pr = -1, st = -1;
            if (fscanf(f, "%f %f %f %f %f %f %d %f %f %f %d %d %f %f %f %f %f %d %f %f %f %f %d %d %f %d %d", &b.lp[0], &b.lp[1], &b.lp[2], &b.ld[0], &b.ld[1],
                       &b.ld[2], &b.hasDir, &P.c[0], &P.c[1], &P.c[2], &P.group, &P.channel, &P.cone, &P.aimYaw, &P.aimPitch, &P.width, &P.height, &P.glowSet,
                       &P.glow, &P.glowR, &P.beam, &P.halo, &brk, &alw, &P.fit, &pr, &st) == 27) {
                P.breakable = (unsigned char)brk; P.always = (unsigned char)alw; P.prio = (signed char)pr; P.stat = (signed char)st;
                b.nOld = 0; b.hasU = 0;
                char rest[64]; float sp = 0;   // 2.2.0-dev.413: the light outside the cone (absent before: 0)
                if (fgets(rest, sizeof(rest), f) && sscanf(rest, "%f", &sp) == 1) P.spill = sp < 0 ? 0 : sp > 100 ? 100 : sp;   // (2.2.0-dev.447: fractions)
                ++S->nb;
            }
        } else if (!strcmp(tag, "X") && S && g_bsExN < kLpExMax) {
            LpEx& x = g_bsEx[g_bsExN];
            if (fscanf(f, "%f %f %f", &x.p[0], &x.p[1], &x.p[2]) == 3) { x.s = (int)(S - g_bs); ++g_bsExN; }
        } else if (!strcmp(tag, "U") && S) {   // 2.2.0-dev.416
            int k; float u[3];
            if (fscanf(f, "%d %f %f %f", &k, &u[0], &u[1], &u[2]) == 4 && k >= 0 && k < S->nb) { memcpy(S->b[k].lu, u, 12); S->b[k].hasU = 1; }
        } else if (!strcmp(tag, "G") && S) {   // 2.2.0-dev.476: vertex data (after the E lines)
            if (fscanf(f, "%d %u", &S->useSig, &S->asig) == 2) for (int e = 0; e < S->ne; ++e) if (fscanf(f, "%u", &S->esig[e]) != 1) break;
        } else if (!strcmp(tag, "F") && S) {   // 2.2.0-dev.480
            if (fscanf(f, "%d", &S->follow) != 1 || S->follow < 0 || S->follow > 4) S->follow = 0;   // (dev.484: + 3; dev.486: + 4)
        } else if (!strcmp(tag, "Z") && S) {   // 2.2.0-dev.486: the game's glare draw
            UINT a, b, tw; int bs;
            if (fscanf(f, "%u %u %d %u", &a, &b, &bs, &tw) == 4) { S->gl[0] = a; S->gl[1] = b; S->gl[2] = (UINT)bs; S->gl[3] = tw; }
        } else if (!strcmp(tag, "W") && S) {
            UINT a, b; int bs;
            if (fscanf(f, "%u %u %d", &a, &b, &bs) == 3 && S->nfd < 16) { S->fd[S->nfd][0] = a; S->fd[S->nfd][1] = b; S->fd[S->nfd][2] = (UINT)bs; ++S->nfd; }
        } else if (!strcmp(tag, "H") && S) {   // 2.2.0-dev.478: the texture's pixels
            if (fscanf(f, "%d %u", &S->useTex, &S->thash) != 2) S->thash = 0;
        } else if (!strcmp(tag, "D") && S) {   // 2.2.0-dev.474: the shape tolerance, cm
            float t; if (fscanf(f, "%f", &t) == 1) S->tolCm = t < 0 ? 0 : t > 100 ? 100 : t;
        } else if (!strcmp(tag, "T") && S) {   // 2.2.0-dev.473: the texture ignored
            int t; if (fscanf(f, "%d", &t) == 1) S->anyTex = t != 0;
        } else if (!strcmp(tag, "O") && S) {   // 2.2.0-dev.414
            int k; float o[3];
            if (fscanf(f, "%d %f %f %f", &k, &o[0], &o[1], &o[2]) == 4 && k >= 0 && k < S->nb && S->b[k].nOld < 4) memcpy(S->b[k].old[S->b[k].nOld++], o, 12);
        } else { int c; while ((c = fgetc(f)) != EOF && c != '\n') {} }   // (unknown: the line skipped)
    }
    fclose(f);
    ++g_bsVer;
    Log("lamp samples: %d loaded (%d places left out)", g_bsN, g_bsExN);
}

static void LpExclude(int s, const float* p)
{
    if (s < 0 || s >= g_bsN || g_bsExN >= kLpExMax) return;
    g_bsEx[g_bsExN].s = s; memcpy(g_bsEx[g_bsExN].p, p, 12); ++g_bsExN;
    LpSave();
}
static bool LpExcluded(int s, const float* p)
{
    for (int x = 0; x < g_bsExN; ++x) if (g_bsEx[x].s == s && Dist2(g_bsEx[x].p, p) < 0.3f * 0.3f) return true;
    return false;
}

// 2.2.0-dev.416: an aim (world) and, for a lamp with width / height, its width axis: the lamp's turn has no roll (its
// width axis stays level: LampAimAxes), so a lamp aiming down takes its turn from the width axis (before: from the aim
// alone, nearly straight down: the rectangle kept one way while its fittings turned)
static void LpAim(MapLamp& L, const float* dw, const float* uw)
{
    float yd = atan2f(dw[0], dw[2]);
    float y = yd, pt = asinf(dw[1] < -1 ? -1 : dw[1] > 1 ? 1 : dw[1]);
    if (uw && fabsf(uw[1]) < 0.7f && uw[0] * uw[0] + uw[2] * uw[2] > 1e-6f) {
        y = atan2f(-uw[2], uw[0]);   // U = (cos y, 0, -sin y)
        float h = dw[0] * sinf(y) + dw[2] * cosf(y);   // the aim along that turn's forward
        pt = atan2f(dw[1], h);
        if (pt > 1.5707964f) { pt = 3.1415927f - pt; y += 3.1415927f; }   // (behind: the other way round, U flipped: a rectangle the same)
        else if (pt < -1.5707964f) { pt = -3.1415927f - pt; y += 3.1415927f; }
    }
    L.aimYaw = fmodf(y * 57.29578f + 720, 360);
    L.aimPitch = pt * 57.29578f;
}
// a lamp takes a sample lamp's settings (place / aim given, or kept)
static void LpApply(MapLamp& L, const LpBulb& b, const float* p, const float* dw, const float* uw = 0)
{
    const MapLamp& P = b.proto;
    memcpy(L.c, P.c, 12); L.group = P.group < g_presetCount ? P.group : -1; L.channel = P.channel;
    L.cone = P.cone; L.width = P.width; L.height = P.height;
    L.glowSet = P.glowSet; L.glow = P.glow; L.glowR = P.glowR; L.beam = P.beam; L.halo = P.halo;
    L.breakable = P.breakable; L.always = P.always; L.fit = P.fit; L.prio = P.prio; L.stat = P.stat; L.spill = P.spill;
    if (p) memcpy(L.p, p, 12);
    if (dw) LpAim(L, dw, uw);
    else if (p) { L.aimYaw = P.aimYaw; L.aimPitch = P.aimPitch; }
}

// ---- a mesh's pieces against the samples (once per mesh and list of samples)
static void LpMatchMesh(WeMesh& m)
{
    free(m.lpHit); m.lpHit = 0; m.lpN = 0; m.lpVer = g_bsVer;
    if (!m.gv || !g_bsN) return;
    static float buf[kLpVMax * 3];
    LpHit* h = 0;
    int n = 0, cap = 0;
    for (int s = 0; s < g_bsN; ++s) {
        const LpSample& S = g_bs[s];
        if (!S.v || !S.nb || S.stride != m.stride) continue;
        float tol = LpTol(S);
        for (int i = 0; i < m.nIsl; ++i) {
            int nvI = m.gvo[i + 1] - m.gvo[i];
            if (m.gnt[i] != S.nt || nvI != S.nv) continue;
            if (S.useSig && S.asig && m.gsig && m.gsig[i] != S.asig) continue;   // (2.2.0-dev.476)
            const float* c = m.gc + i * 3;
            for (int k = 0; k < S.nv; ++k) for (int j = 0; j < 3; ++j) buf[k * 3 + j] = m.gv[(m.gvo[i] + k) * 3 + j] - c[j];
            float R[9];
            ++g_bsFits;
            if (LpFitAny(S.v, buf, S.nv, R, tol) > tol) { ++g_bsFitFail; continue; }   // (2.2.0-dev.449: any vertex order)
            bool ok = true;
            for (int e = 0; e < S.ne && ok; ++e) {   // the touching pieces where they should be
                float q[3];
                LpRot(R, S.ec[e], q);
                for (int j = 0; j < 3; ++j) q[j] += c[j];
                float r = 0.03f + tol;
                ok = false;
                for (int i2 = 0; i2 < m.nIsl && !ok; ++i2)
                    ok = m.gnt[i2] == S.ent[e] && m.gvo[i2 + 1] - m.gvo[i2] == S.env[e] && Dist2(m.gc + i2 * 3, q) < r * r &&
                         (!S.useSig || !S.asig || !m.gsig || m.gsig[i2] == S.esig[e]);   // (2.2.0-dev.476)
            }
            if (!ok) continue;
            if (n == cap) { cap = cap ? cap * 2 : 16; LpHit* nh = (LpHit*)realloc(h, cap * sizeof(LpHit)); if (!nh) break; h = nh; }
            h[n].s = s; memcpy(h[n].R, R, 36); memcpy(h[n].c, c, 12); ++n;
        }
    }
    m.lpHit = h; m.lpN = n;
}

// the nearest lamp of sample s's lamp k within r (the grid)
static int LpNearestOf(const float* p, float r, int s, int k)
{
    if (g_mapGridN < 0) return -1;
    int best = -1;
    float bd = r * r;
    int cx = (int)floorf(p[0] * 0.25f), cy = (int)floorf(p[1] * 0.25f), cz = (int)floorf(p[2] * 0.25f), w = (int)ceilf(r * 0.25f);
    for (int dx = -w; dx <= w; ++dx) for (int dy = -w; dy <= w; ++dy) for (int dz = -w; dz <= w; ++dz)
        for (int i = g_mapGridHead[MapCell(cx + dx, cy + dy, cz + dz)], guard = 0; i >= 0 && i < g_mapGridN && guard < 4096; i = g_mapGridNext[i], ++guard) {
            if (g_map[i].smp != s || g_map[i].smpK != k) continue;
            float d = Dist2(g_map[i].p, p);
            if (d < bd) { bd = d; best = i; }
        }
    return best;
}
static void LpRotT(const float R[9], const float* v, float* o)   // the turn back
{
    float t[3] = { R[0] * v[0] + R[3] * v[1] + R[6] * v[2], R[1] * v[0] + R[4] * v[1] + R[7] * v[2], R[2] * v[0] + R[5] * v[1] + R[8] * v[2] };
    o[0] = t[0]; o[1] = t[1]; o[2] = t[2];
}

// a place found: its lamps (each: left out / there already / a hand lamp fitted / a new one)
static void LpPlace(const LpHit& H, const float X[3][3], const float* T)
{
    LpSample& S = g_bs[H.s];
    float wc[3];
    WeLocalToWorld(X, T, H.c, wc);
    if (Dist2(wc, g_cam[3]) > g_bsRadius * g_bsRadius) return;
    for (int k = 0; k < S.nb; ++k) {
        const LpBulb& b = S.b[k];
        float lo[3], p[3], dw[3];
        LpRot(H.R, b.lp, lo);
        for (int j = 0; j < 3; ++j) lo[j] += H.c[j];
        WeLocalToWorld(X, T, lo, p);
        float uwB[3], *uw = 0;
        if (b.hasDir) {
            float dl[3], l = 0;
            LpRot(H.R, b.ld, dl);
            for (int j = 0; j < 3; ++j) { dw[j] = dl[0] * X[0][j] + dl[1] * X[1][j] + dl[2] * X[2][j]; l += dw[j] * dw[j]; }
            l = sqrtf(l);
            for (int j = 0; j < 3; ++j) dw[j] = l > 1e-6f ? dw[j] / l : 0;
            if (b.hasU) {   // 2.2.0-dev.416
                float ul[3], lu2 = 0;
                LpRot(H.R, b.lu, ul);
                for (int j = 0; j < 3; ++j) { uwB[j] = ul[0] * X[0][j] + ul[1] * X[1][j] + ul[2] * X[2][j]; lu2 += uwB[j] * uwB[j]; }
                lu2 = sqrtf(lu2);
                if (lu2 > 1e-6f) { for (int j = 0; j < 3; ++j) uwB[j] /= lu2; uw = uwB; }
            }
        }
        if (g_bsUpdS == H.s && g_bsUpdK == k && g_bsUpdLamp >= 0 && g_bsUpdLamp < g_mapCount) {   // 2.2.0-dev.414: the lamp being taken in
            const MapLamp& U = g_map[g_bsUpdLamp];
            float d2 = Dist2(U.p, p), I[3][3];
            if (d2 < g_bsUpdBest && LpInv3(X, I)) {
                float d[3] = { U.p[0] - T[0], U.p[1] - T[1], U.p[2] - T[2] }, lu[3];
                for (int j = 0; j < 3; ++j) lu[j] = d[0] * I[0][j] + d[1] * I[1][j] + d[2] * I[2][j] - H.c[j];
                LpRotT(H.R, lu, g_bsUpdLp);
                memset(g_bsUpdLd, 0, 12); memset(g_bsUpdLu, 0, 12);
                if (LampShaped(U)) {
                    float aw[3], u[3], v[3], dl[3], l = 0;
                    LampAimAxes(U, aw, u, v);
                    for (int j = 0; j < 3; ++j) dl[j] = aw[0] * I[0][j] + aw[1] * I[1][j] + aw[2] * I[2][j];
                    LpRotT(H.R, dl, g_bsUpdLd);
                    for (int j = 0; j < 3; ++j) l += g_bsUpdLd[j] * g_bsUpdLd[j];
                    l = sqrtf(l);
                    for (int j = 0; j < 3; ++j) g_bsUpdLd[j] = l > 1e-6f ? g_bsUpdLd[j] / l : 0;
                    float ul[3];   // 2.2.0-dev.416: its width axis too
                    l = 0;
                    for (int j = 0; j < 3; ++j) ul[j] = u[0] * I[0][j] + u[1] * I[1][j] + u[2] * I[2][j];
                    LpRotT(H.R, ul, g_bsUpdLu);
                    for (int j = 0; j < 3; ++j) l += g_bsUpdLu[j] * g_bsUpdLu[j];
                    l = sqrtf(l);
                    for (int j = 0; j < 3; ++j) g_bsUpdLu[j] = l > 1e-6f ? g_bsUpdLu[j] / l : 0;
                }
                g_bsUpdBest = d2; g_bsUpdGot = true;
            }
            continue;   // (nothing placed for it meanwhile)
        }
        if (LpExcluded(H.s, p)) continue;
        if (g_bsGridOld) { MapGridBuild(); g_bsGridOld = false; }
        {   // 2.2.0-dev.416: its copy here follows the fitting (place, aim, turn), as template lamps do; not the lamp being edited
            int ci = LpNearestOf(p, 0.15f, H.s, k);
            if (ci >= 0) {
                MapLamp& M = g_map[ci];
                if (ci != g_lampSel && !M.multi) {
                    float y0 = M.aimYaw, p0 = M.aimPitch, q0[3] = { M.p[0], M.p[1], M.p[2] };
                    memcpy(M.p, p, 12);
                    if (b.hasDir && uw) LpAim(M, dw, uw);   // (a sample made before dev.416 has no width axis: its aim left as set)
                    float dy = fabsf(fmodf(M.aimYaw - y0 + 540, 360) - 180);
                    // 2.2.0-dev.489: moved = 1 cm / 0.5 deg (was 1 mm / 0.2: the passes' matrices differ by that: the map saved every 3 s for nothing)
                    if (Dist2(q0, p) > 1e-4f || dy > 0.5f || fabsf(M.aimPitch - p0) > 0.5f) { ++S.moved; g_mapDirty = true; g_bsGridOld = true; g_autoGridOld = true; g_bsSaveDirty = true; }
                }
                continue;
            }
        }
        int nearI = MapNearestGrid(p, 0.15f);
        if (nearI >= 0 && g_map[nearI].smp >= 0) continue;   // there already (this sample's, or another's)
        bool mv = false;   // 2.2.0-dev.414: the sample lamp moved: its copy at an earlier place follows
        for (int q = 0; q < b.nOld && !mv; ++q) {
            float lo2[3], po[3];
            LpRot(H.R, b.old[q], lo2);
            for (int j = 0; j < 3; ++j) lo2[j] += H.c[j];
            WeLocalToWorld(X, T, lo2, po);
            int oi = LpNearestOf(po, 0.15f, H.s, k);
            if (oi < 0) continue;
            MapLamp& M = g_map[oi];
            memcpy(M.p, p, 12);
            if (b.hasDir) LpAim(M, dw, uw);
            ++S.moved; mv = true;
        }
        if (mv) { g_mapDirty = true; g_bsGridOld = true; g_autoGridOld = true; g_bsSaveDirty = true; continue; }
        if (LpNearestOf(p, 1.0f, H.s, k) >= 0) continue;   // (its copy moved by hand near: left)
        if (!g_bsAuto) continue;
        int hand = MapNearestGrid(p, 1.0f);
        if (hand >= 0 && (g_map[hand].smp >= 0 || g_map[hand].hasObj)) hand = -1;
        if (hand >= 0) {
            if (g_bsNearMode == 1) continue;
            MapLamp& M = g_map[hand];
            LpApply(M, b, p, b.hasDir ? dw : 0, uw);
            M.smp = (short)H.s; M.smpK = (signed char)k;
            ++S.fitted;
        } else {
            if (g_mapCount >= kMaxMap) return;
            MapLamp& M = g_map[g_mapCount++];
            MapLampClear(M);
            LpApply(M, b, p, b.hasDir ? dw : 0, uw);
            M.smp = (short)H.s; M.smpK = (signed char)k;
            ++S.placed;
        }
        g_mapDirty = true; g_bsGridOld = true; g_autoGridOld = true; g_bsSaveDirty = true;
    }
}

// ---- making a sample: the selected lamps and the piece under the cross
static void LpMakeStart()
{
    if (g_lampSel < 0 || g_lampSel >= g_mapCount) { strcpy(g_lampMsg, "sample: select the lamp(s) set up on the fitting first (Ctrl+click: more)"); return; }
    if (g_weOn) { strcpy(g_lampMsg, "sample: close Ctrl+J first"); return; }
    if (g_wePickReq) return;
    if (!g_camKnown || g_aim[3] < 0.5f) { strcpy(g_lampMsg, "sample: put the cross on the fitting"); return; }
    memcpy(g_bsMkAim, g_aim, 12);
    g_bsPick = true;
    g_wePickReq = 1;
    g_wePickAdd = false; g_wePickPart = false; g_wePartWant = false; g_wePendModel = 0; g_weRepickAt = 0;
    strcpy(g_lampMsg, "sample: reading the object under the cross...");
}
static void LpPicked(const WePickEnt* pe)
{
    if (!pe) { strcpy(g_lampMsg, "sample: nothing of its own under the cross (the baked city cannot be used)"); return; }
    if (!pe->lay || pe->dKind != DK_INDEXED) { strcpy(g_lampMsg, "sample: the object under the cross is drawn in a way samples do not handle"); return; }
    g_bsMkKey = pe->key; g_bsMkA = pe->dA; g_bsMkB = pe->dB; g_bsMkBase = pe->dBase;
    memcpy(g_bsMkX, pe->X, 36); memcpy(g_bsMkT, pe->T, 12);
    g_bsMkStage = 1; g_bsMkFrame = g_frame;
    strcpy(g_lampMsg, "sample: reading the object's pieces...");
}
static void LpMakeFinish(WeMesh& m, const TplLook& look, UINT stride, unsigned thash)
{
    g_bsMkStage = 0;
    float I[3][3];
    if (!LpInv3(g_bsMkX, I)) { strcpy(g_lampMsg, "sample: the object's matrix is flat"); return; }
    auto toLocal = [&](const float* w, float* l) {
        float d[3] = { w[0] - g_bsMkT[0], w[1] - g_bsMkT[1], w[2] - g_bsMkT[2] };
        for (int j = 0; j < 3; ++j) l[j] = d[0] * I[0][j] + d[1] * I[1][j] + d[2] * I[2][j];
    };
    auto boxD2 = [&](int i, const float* a) { const float* b = m.box + i * 6; float d2 = 0; for (int j = 0; j < 3; ++j) { float e = a[j] < b[j] ? b[j] - a[j] : a[j] > b[3 + j] ? a[j] - b[3 + j] : 0; d2 += e * e; } return d2; };
    auto diag = [&](int i) { const float* b = m.box + i * 6; float d2 = 0; for (int j = 0; j < 3; ++j) d2 += (b[3 + j] - b[j]) * (b[3 + j] - b[j]); return sqrtf(d2); };
    float a[3];
    toLocal(g_bsMkAim, a);
    // 2.2.0-dev.410 (the user: "too small or too big" on a lamp panel): the smallest piece whose box (+5 cm) holds the
    // aim point (a big piece's box, the ceiling's, holds it too), else the nearest box
    int pick = -1; float bd = 1e30f;
    for (int i = 0; i < m.nIsl; ++i) if (boxD2(i, a) < 0.05f * 0.05f && (pick < 0 || diag(i) < diag(pick))) pick = i;
    if (pick >= 0) bd = boxD2(pick, a);
    else for (int i = 0; i < m.nIsl; ++i) { float d2 = boxD2(i, a); if (d2 < bd) { bd = d2; pick = i; } }
    Log("lamp samples: the object at %.2f %.2f %.2f: %d pieces; the aim (its units) %.3f %.3f %.3f; piece %d: %d vertices, %d triangles, box %.2f m, %.2f m off",
        g_bsMkT[0], g_bsMkT[1], g_bsMkT[2], m.nIsl, a[0], a[1], a[2], pick, pick >= 0 ? m.gvo[pick + 1] - m.gvo[pick] : 0, pick >= 0 ? m.gnt[pick] : 0,
        pick >= 0 ? diag(pick) : 0.0f, sqrtf(bd));
    if (pick < 0 || bd > 0.5f * 0.5f) { sprintf(g_lampMsg, "sample: no piece of the object at the cross (%d pieces, nearest %.2f m off)", m.nIsl, sqrtf(bd)); return; }
    // the pieces touching it (boxes within 5 cm), not ones much bigger than it (the wall it hangs on)
    int cl[33], nc = 0;
    cl[nc++] = pick;
    float dp = diag(pick), lim = fmaxf(dp * 2, 0.3f);
    const float* pb = m.box + pick * 6;
    for (int i = 0; i < m.nIsl && nc < 33; ++i) {
        if (i == pick || diag(i) > lim) continue;
        const float* b = m.box + i * 6;
        float g2 = 0;
        for (int j = 0; j < 3; ++j) { float e = b[3 + j] < pb[j] ? pb[j] - b[3 + j] : b[j] > pb[3 + j] ? b[j] - pb[3 + j] : 0; g2 += e * e; }
        if (g2 < 0.05f * 0.05f) cl[nc++] = i;
    }
    auto nvOf = [&](int i) { return m.gvo[i + 1] - m.gvo[i]; };
    std::sort(cl, cl + nc, [&](int x, int y) { return nvOf(x) > nvOf(y); });   // the anchor: the piece with the most vertices
    int an = -1;
    for (int q = 0; q < nc; ++q) if (nvOf(cl[q]) >= 3 && nvOf(cl[q]) <= kLpVMax) { an = cl[q]; break; }
    {
        char b[256]; int n = 0;
        for (int q = 0; q < nc && n < 220; ++q) n += sprintf(b + n, " %d(%dv %dt %.2fm)", cl[q], nvOf(cl[q]), m.gnt[cl[q]], diag(cl[q]));
        if (!nc) b[0] = 0;
        Log("lamp samples: pieces there:%s; anchor %d", b, an);
    }
    if (an < 0) { sprintf(g_lampMsg, "sample: the piece there has %d vertices (3..%d taken) - see the log", nvOf(pick), kLpVMax); return; }
    if (g_bsN >= kLpMax) { sprintf(g_lampMsg, "sample: %d samples already (the most)", kLpMax); return; }
    LpSample& S = g_bs[g_bsN];
    memset(&S, 0, sizeof(S));
    for (int k = 1; ; ++k) {
        sprintf(S.name, "sample_%d", k);
        bool used = false;
        for (int q = 0; q < g_bsN; ++q) used |= !strcmp(g_bs[q].name, S.name);
        if (!used) break;
    }
    S.tw = look.tw; S.th = look.th; S.tf = (int)look.tf; S.stride = stride;
    S.thash = look.tw ? thash : 0; S.useTex = S.thash ? 1 : 0;   // (2.2.0-dev.478: on for a new one)
    S.nfd = 1; S.fd[0][0] = g_bsMkA; S.fd[0][1] = g_bsMkB; S.fd[0][2] = (UINT)g_bsMkBase;   // (2.2.0-dev.480)
    S.nv = nvOf(an); S.nt = m.gnt[an];
    S.v = (float*)malloc(S.nv * 12);
    if (!S.v) return;
    const float* ac = m.gc + an * 3;
    for (int k = 0; k < S.nv; ++k) for (int j = 0; j < 3; ++j) { S.v[k * 3 + j] = m.gv[(m.gvo[an] + k) * 3 + j] - ac[j]; S.ext = fmaxf(S.ext, fabsf(S.v[k * 3 + j])); }
    for (int q = 0; q < nc && S.ne < kLpExtra; ++q) {
        int i = cl[q];
        if (i == an || nvOf(i) < 3) continue;
        S.ent[S.ne] = m.gnt[i]; S.env[S.ne] = nvOf(i);
        for (int j = 0; j < 3; ++j) S.ec[S.ne][j] = m.gc[i * 3 + j] - ac[j];
        S.esig[S.ne] = m.gsig ? m.gsig[i] : 0;   // (2.2.0-dev.476)
        ++S.ne;
    }
    S.asig = m.gsig ? m.gsig[an] : 0;
    int nTouch = S.ne;
    if (g_bsCtxR > 0) {   // 2.2.0-dev.475: the object's other pieces near it (nearest first), not the big ones (a wall, a deck)
        int cand[256]; float cd[256]; int nk = 0;
        float bigLim = fmaxf(g_bsCtxR * 2, lim);
        for (int i = 0; i < m.nIsl && nk < 256; ++i) {
            if (i == an || nvOf(i) < 3 || diag(i) > bigLim) continue;
            bool had = false;
            for (int q = 0; q < nc; ++q) had |= cl[q] == i;
            if (had) continue;
            float d2 = Dist2(m.gc + i * 3, ac);
            if (d2 > g_bsCtxR * g_bsCtxR) continue;
            cand[nk] = i; cd[nk] = d2; ++nk;
        }
        for (int a1 = 0; a1 < nk; ++a1) for (int b1 = a1 + 1; b1 < nk; ++b1) if (cd[b1] < cd[a1]) { float t = cd[a1]; cd[a1] = cd[b1]; cd[b1] = t; int u = cand[a1]; cand[a1] = cand[b1]; cand[b1] = u; }
        for (int q = 0; q < nk && S.ne < kLpExtra; ++q) {
            int i = cand[q];
            S.ent[S.ne] = m.gnt[i]; S.env[S.ne] = nvOf(i);
            for (int j = 0; j < 3; ++j) S.ec[S.ne][j] = m.gc[i * 3 + j] - ac[j];
            S.esig[S.ne] = m.gsig ? m.gsig[i] : 0;   // (2.2.0-dev.476)
            ++S.ne;
        }
        Log("lamp samples: + %d neighbour pieces within %.1f m (%d there)", S.ne - nTouch, g_bsCtxR, nk);
    }
    {   // (2.2.0-dev.475: the object's pieces, for telling why two fittings get mixed up)
        char b[1024]; int n = 0;
        for (int i = 0; i < m.nIsl && n < 960; ++i)
            n += sprintf(b + n, " %d(%dv %dt %.2fm @%.2f #%08x)", i, nvOf(i), m.gnt[i], diag(i), sqrtf(Dist2(m.gc + i * 3, ac)), m.gsig ? m.gsig[i] : 0);
        if (!m.nIsl) b[0] = 0;
        Log("lamp samples: the object's pieces (vertices, triangles, size, distance from the anchor):%s", b);
    }
    // the lamps: the selected one and the others in the selection
    int sel[kLpBulbs], ns = 0;
    sel[ns++] = g_lampSel;
    for (int i = 0; i < g_mapCount && ns < kLpBulbs; ++i) if (g_map[i].multi && i != g_lampSel) sel[ns++] = i;
    float far2 = 0;
    for (int q = 0; q < ns; ++q) {
        MapLamp& L = g_map[sel[q]];
        LpBulb& b = S.b[S.nb];
        float l[3];
        toLocal(L.p, l);
        for (int j = 0; j < 3; ++j) b.lp[j] = l[j] - ac[j];
        far2 = fmaxf(far2, b.lp[0] * b.lp[0] + b.lp[1] * b.lp[1] + b.lp[2] * b.lp[2]);
        b.hasDir = LampShaped(L) ? 1 : 0;
        if (b.hasDir) {
            float dw[3], U[3], V[3], n = 0;
            LampAimAxes(L, dw, U, V);
            for (int j = 0; j < 3; ++j) { b.ld[j] = dw[0] * I[0][j] + dw[1] * I[1][j] + dw[2] * I[2][j]; n += b.ld[j] * b.ld[j]; }
            n = sqrtf(n);
            for (int j = 0; j < 3; ++j) b.ld[j] = n > 1e-6f ? b.ld[j] / n : 0;
            n = 0;   // 2.2.0-dev.416: its width axis
            for (int j = 0; j < 3; ++j) { b.lu[j] = U[0] * I[0][j] + U[1] * I[1][j] + U[2] * I[2][j]; n += b.lu[j] * b.lu[j]; }
            n = sqrtf(n);
            for (int j = 0; j < 3; ++j) b.lu[j] = n > 1e-6f ? b.lu[j] / n : 0;
            b.hasU = n > 1e-6f;
        }
        b.proto = L;
        b.proto.multi = 0; b.proto.propAddr = 0; b.proto.hasObj = 0;
        L.smp = (short)g_bsN; L.smpK = (signed char)S.nb;
        ++S.nb;
    }
    g_bsCur = g_bsN++;
    ++g_bsVer;
    g_mapDirty = true; g_bsSaveDirty = true;
    LpSave();
    sprintf(g_lampMsg, "%s made: %d lamp(s), its piece %d vertices / %d triangles + %d touching pieces%s", S.name, S.nb, S.nv, S.nt, S.ne,
            far2 > 25 ? " - a lamp is over 5 m from the piece: wrong piece?" : "");
    Log("lamp samples: %s from the object at %.2f %.2f %.2f: piece %d of %d (%d vertices, %d triangles, %.2f m), %d touching, %d lamps, look %ux%u format %d stride %u",
        S.name, g_bsMkT[0], g_bsMkT[1], g_bsMkT[2], an, m.nIsl, S.nv, S.nt, S.ext, S.ne, S.nb, S.tw, S.th, S.tf, S.stride);
}

// 2.2.0-dev.473 (the user): "ignore texture": the same fitting drawn with another texture (a sign with other text) found too
static void LpTestSet(bool on);
static void LpAnyTexToggle()
{
    LpSample& S = g_bs[g_bsCur];
    S.anyTex = !S.anyTex;
    ++g_bsVer; g_bsGridOld = true;
    LpSave();
    sprintf(g_lampMsg, S.anyTex ? "sample %s: the texture ignored - only the vertex size compared" : "sample %s: the texture compared again", S.name);
    if (g_bsTest) LpTestSet(true);
}

// 2.2.0-dev.474 (the user: a sign 4 cm smaller than the sample did not fit): the shape tolerance by hand, K/L in steps
static void LpTolStep(int dir)
{
    static const float st[] = { 0, 1, 2, 3, 5, 7, 10, 15, 20, 30, 50, 75, 100 };
    const int n = sizeof(st) / sizeof(st[0]);
    LpSample& S = g_bs[g_bsCur];
    int i = 0;
    for (int k = 0; k < n; ++k) if (st[k] <= S.tolCm + 0.01f) i = k;
    i += dir; i = i < 0 ? 0 : i >= n ? n - 1 : i;
    S.tolCm = st[i];
    ++g_bsVer; g_bsGridOld = true;
    LpSave();
    if (S.tolCm > 0) sprintf(g_lampMsg, "sample %s: shape tolerance %g cm", S.name, S.tolCm);
    else sprintf(g_lampMsg, "sample %s: shape tolerance auto (%.1f cm)", S.name, LpTol(S) * 100);
    if (g_bsTest) LpTestSet(true);
}

// 2.2.0-dev.476 (the user: a red traffic light head fitted the yellow one's sample): the pieces' other vertex data
// (UV, colour, normal) compared too: like heads in one mesh differ only there
static void LpSigToggle()
{
    LpSample& S = g_bs[g_bsCur];
    if (!S.asig) { sprintf(g_lampMsg, "sample %s: made before dev.476 - delete it and make it again to compare vertex data", S.name); return; }
    S.useSig = !S.useSig;
    ++g_bsVer; g_bsGridOld = true;
    LpSave();
    sprintf(g_lampMsg, S.useSig ? "sample %s: vertex data (UV / colour) compared too" : "sample %s: vertex data not compared", S.name);
    if (g_bsTest) LpTestSet(true);
}

// 2.2.0-dev.480: off -> lit = this texture -> lit = another texture (the sample made while the fitting was dark)
static void LpFollowStep(int dir)
{
    LpSample& S = g_bs[g_bsCur];
    S.follow = (S.follow + (dir > 0 ? 1 : 4)) % 5;   // (2.2.0-dev.484: + 3 the game's light; dev.486: + 4 the game's glare)
    if (S.follow == 4) { g_prReports = 0; g_prStart = 0; }   // (2.2.0-dev.486: learnt by the probe; dev.488: kept, learnt again only where it is not drawn)
    if (S.follow == 1 && !S.tw) S.follow = dir > 0 ? 2 : 0;   // (no texture of its own: only "another")
    g_folBuilt = 0; g_folLog = 0;
    LpSave();
    sprintf(g_lampMsg, !S.follow ? "sample %s: its lamps blink as their group" : S.follow == 1 ? "sample %s: its lamps lit when the game draws the fitting with this texture (else the group's blinking)"
                                                                     : S.follow == 2 ? "sample %s: its lamps lit when the game draws the fitting with another texture (else the group's blinking)"
                                                                     : S.follow == 3 ? "sample %s: its lamps lit when the game draws its own light there (else the group's blinking)"
                                                                     : "sample %s: its lamps lit when the game draws its glare there - select one of its lamps and stand by it 5 s to learn the glare (else the group's blinking)", S.name);
}

// 2.2.0-dev.478 (the user: red lights put on yellow ones: one texture size / format, other colours)
static void LpTexToggle()
{
    LpSample& S = g_bs[g_bsCur];
    if (!S.thash) { sprintf(g_lampMsg, S.tw ? "sample %s: made before dev.478 - delete it and make it again to compare the texture's pixels" : "sample %s: made with no texture", S.name); return; }
    S.useTex = !S.useTex;
    ++g_bsVer; g_bsGridOld = true;
    LpSave();
    sprintf(g_lampMsg, S.useTex ? "sample %s: the texture's pixels compared too" : "sample %s: only the texture's size / format compared", S.name);
    if (g_bsTest) LpTestSet(true);
}

// ---- 2.2.0-dev.448: the sample test
static bool LpTestOn() { return g_bsTest && g_bsOpen; }
static void LtAdd(unsigned long long k, int kind, float err, const WeMesh& m, int i, const float X[3][3], const float T[3])
{
    unsigned h = ((unsigned)(k ^ (k >> 31)) * 2654435761u) >> 21;
    LtBox* b = 0;
    for (int q = 0; q < 16 && !b; ++q) {
        LtBox& c = g_lt[(h + q) & (kLtMax - 1)];
        if (c.k == k || !c.k || g_frame - c.f > 120) b = &c;
    }
    if (!b) return;
    bool fresh = b->k != k;
    b->k = k; b->f = g_frame; b->kind = kind; b->err = err;
    const float* bx = m.box + i * 6;
    b->nv = m.gvo[i + 1] - m.gvo[i]; b->nt = m.gnt[i]; b->tw = g_ltTw; b->th = g_ltTh; b->tf = g_ltTf; b->stride = g_ltStride; b->hx = g_ltHx;
    { float sz[3] = { bx[3] - bx[0], bx[4] - bx[1], bx[5] - bx[2] }; std::sort(sz, sz + 3, [](float x, float y) { return x > y; }); memcpy(b->size, sz, 12); }
    { float cc[3] = { (bx[0] + bx[3]) * 0.5f, (bx[1] + bx[4]) * 0.5f, (bx[2] + bx[5]) * 0.5f }; WeLocalToWorld(X, T, cc, b->w); }
    float pad[3];
    for (int j = 0; j < 3; ++j) pad[j] = (bx[3 + j] - bx[j]) * 0.03f + 0.005f;
    for (int c = 0; c < 8; ++c) {
        float l[3] = { (c & 1 ? bx[3] + pad[0] : bx[0] - pad[0]), (c & 2 ? bx[4] + pad[1] : bx[1] - pad[1]), (c & 4 ? bx[5] + pad[2] : bx[2] - pad[2]) };
        WeLocalToWorld(X, T, l, b->c[c]);
    }
    if (fresh && g_ltLogN < 80) {
        ++g_ltLogN;
        static const char* nm[LT_N] = { "FOUND", "shape does not fit", "touching pieces missing", "split differently", "other look" };
        float w[3], cc[3] = { (bx[0] + bx[3]) * 0.5f, (bx[1] + bx[4]) * 0.5f, (bx[2] + bx[5]) * 0.5f };
        WeLocalToWorld(X, T, cc, w);
        Log("lamp samples test: %s at %.2f %.2f %.2f: piece %d of %d, %d vertices, %d triangles, size %.2f x %.2f x %.2f, look %ux%u format %d stride %d, vertex data #%08x (sample #%08x)", nm[kind], w[0], w[1], w[2], i, m.nIsl,
            b->nv, b->nt, b->size[0], b->size[1], b->size[2], b->tw, b->th, b->tf, b->stride, m.gsig ? m.gsig[i] : 0, g_bs[g_bsCur].asig);
        if (kind == LT_FIT) Log("lamp samples test:   its shape's error %.2f cm (tolerance %.2f cm)", err * 100, LpTol(g_bs[g_bsCur]) * 100);
    }
}
static void LpTestOnDraw(ID3D11DeviceContext* ctx, const DrawCall& d, CbShadow* s, VsInfo* e)
{
    const LpSample& S = g_bs[g_bsCur];
    if (!S.v || S.nv < 3) return;
    TplLook L = TplLookNow(ctx);
    if (!L.tw && S.tw && !S.anyTex) return;   // 2.2.0-dev.477: an untextured pass (shadow / depth) of a textured thing: its main pass tells
    unsigned long long kk = s->key ^ ((unsigned long long)d.b << 32) ^ d.a ^ ((unsigned long long)(unsigned)d.base << 16) ^ (L.tw ? 0x8000000000000000ull : 0);
    unsigned h = ((unsigned)(kk ^ (kk >> 29) ^ (kk >> 47)) * 2654435761u) >> 20;
    if (g_ltSeenK[h] == kk && g_frame - g_ltSeenF[h] < 20) return;
    g_ltSeenK[h] = kk; g_ltSeenF[h] = g_frame;
    float X[3][3], T[3];
    unsigned char lay;
    if (!WeRead((const float*)(s->cpu + e->wOff), &lay, X, T)) { ++g_ltNoMat; return; }
    ID3D11Buffer* vb = 0; UINT stride = 0, off = 0;
    ctx->IAGetVertexBuffers(0, 1, &vb, &stride, &off);
    if (vb) vb->Release();
    unsigned hx = LpTexWanted(L.tw, L.th, (int)L.tf, g_bsCur) ? LpTexHash(ctx) : 0;   // (2.2.0-dev.478; dev.479 only its size / format)
    if (!hx && LpTexWanted(L.tw, L.th, (int)L.tf, g_bsCur)) { g_ltSeenF[h] = g_frame - 15; return; }   // (2.2.0-dev.479: being read: again in 5 frames)
    bool lookOk = LpLookOk(S, L.tw, L.th, (int)L.tf, stride, hx);   // (2.2.0-dev.473: anyTex)
    g_ltHx = hx;
    g_ltTw = L.tw; g_ltTh = L.th; g_ltTf = (int)L.tf; g_ltStride = (int)stride;
    // the sample's own size (its vertices' box, the mesh's units)
    static int dS = -1; static unsigned dV; static float sDiag;
    if (dS != g_bsCur || dV != g_bsVer) {
        float mn[3] = { 1e30f, 1e30f, 1e30f }, mx[3] = { -1e30f, -1e30f, -1e30f };
        for (int k = 0; k < S.nv; ++k) for (int j = 0; j < 3; ++j) { mn[j] = fminf(mn[j], S.v[k * 3 + j]); mx[j] = fmaxf(mx[j], S.v[k * 3 + j]); }
        sDiag = sqrtf((mx[0] - mn[0]) * (mx[0] - mn[0]) + (mx[1] - mn[1]) * (mx[1] - mn[1]) + (mx[2] - mn[2]) * (mx[2] - mn[2]));
        float sz[3] = { mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2] }; std::sort(sz, sz + 3, [](float x, float y) { return x > y; }); memcpy(g_ltSSize, sz, 12);
        dS = g_bsCur; dV = g_bsVer;
    }
    WeMesh* ms = WeMeshOf(ctx, d, true);
    if (!ms || ms->state != 3) { g_ltSeenF[h] = g_frame - 15; return; }
    if (!ms->gv) { if ((void*)ms != g_tplRep.mesh) WeMeshDrop(*ms); g_ltSeenF[h] = g_frame - 15; return; }
    WeMesh& m = *ms;
    ++g_ltMeshes;
    static float buf[kLpVMax * 3];
    float tol = LpTol(S), r2 = g_bsRadius * g_bsRadius;
    for (int i = 0; i < m.nIsl; ++i) {
        int nvI = m.gvo[i + 1] - m.gvo[i];
        const float* bx = m.box + i * 6;
        float cc[3] = { (bx[0] + bx[3]) * 0.5f, (bx[1] + bx[4]) * 0.5f, (bx[2] + bx[5]) * 0.5f }, w[3];
        WeLocalToWorld(X, T, cc, w);
        if (Dist2(w, g_cam[3]) > r2) continue;
        unsigned long long k = kk * 1099511628211ull ^ (unsigned)(i + 1);
        bool same = m.gnt[i] == S.nt && nvI == S.nv;
        if (!same) {
            if (!lookOk || nvI < 3) continue;
            float dg = sqrtf((bx[3] - bx[0]) * (bx[3] - bx[0]) + (bx[4] - bx[1]) * (bx[4] - bx[1]) + (bx[5] - bx[2]) * (bx[5] - bx[2]));
            if (dg > sDiag * 0.8f && dg < sDiag * 1.25f) LtAdd(k, LT_SPLIT, 0, m, i, X, T);
            continue;
        }
        if (!lookOk || (S.useSig && S.asig && m.gsig && m.gsig[i] != S.asig)) { LtAdd(k, LT_LOOK, 0, m, i, X, T); continue; }   // (2.2.0-dev.476: + vertex data)
        const float* c = m.gc + i * 3;
        for (int q = 0; q < S.nv; ++q) for (int j = 0; j < 3; ++j) buf[q * 3 + j] = m.gv[(m.gvo[i] + q) * 3 + j] - c[j];
        float R[9];
        float err = LpFitAny(S.v, buf, S.nv, R, tol);   // (2.2.0-dev.449: any vertex order)
        if (err > tol) { LtAdd(k, LT_FIT, err, m, i, X, T); continue; }
        bool ok = true;
        for (int e2 = 0; e2 < S.ne && ok; ++e2) {
            float q[3];
            LpRot(R, S.ec[e2], q);
            for (int j = 0; j < 3; ++j) q[j] += c[j];
            float r = 0.03f + tol;
            ok = false;
            for (int i2 = 0; i2 < m.nIsl && !ok; ++i2)
                ok = m.gnt[i2] == S.ent[e2] && m.gvo[i2 + 1] - m.gvo[i2] == S.env[e2] && Dist2(m.gc + i2 * 3, q) < r * r &&
                     (!S.useSig || !S.asig || !m.gsig || m.gsig[i2] == S.esig[e2]);   // (2.2.0-dev.476)
        }
        LtAdd(k, ok ? LT_OK : LT_TOUCH, err, m, i, X, T);
    }
}
static int g_ltCnt[LT_N];
static void LpTestFill()
{
    static const float col[LT_N][3] = { { 0.2f, 1.0f, 0.3f }, { 1.0f, 0.9f, 0.1f }, { 1.0f, 0.5f, 0.05f }, { 0.6f, 0.6f, 0.6f }, { 0.25f, 0.5f, 1.0f } };
    static const int ed[12][2] = { { 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 }, { 0, 2 }, { 1, 3 }, { 4, 6 }, { 5, 7 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
    int cnt[LT_N] = {};
    float best = 1e9f;
    int aim = -1; float ad = 0.08f * 0.08f;   // (2.2.0-dev.449: the box nearest the screen's middle)
    for (int i = 0; i < kLtMax; ++i) {
        const LtBox& b = g_lt[i];
        if (!b.k || g_frame - b.f > 45) continue;
        ++cnt[b.kind];
        if (b.kind == LT_FIT && b.err < best) best = b.err;
        float u, v;
        if (ProjectUV(b.w, &u, &v)) { float d = (u - 0.5f) * (u - 0.5f) + (v - 0.5f) * (v - 0.5f); if (d < ad) { ad = d; aim = i; } }
        float wd = b.kind == LT_OK ? 3.5f : b.kind == LT_SPLIT ? 1.5f : 2.5f;
        for (int q = 0; q < 12; ++q) TvSeg(b.c[ed[q][0]], b.c[ed[q][1]], col[b.kind], 1.0f, 1.0f, wd);
    }
    g_ltAimOk = aim >= 0;
    if (aim >= 0) {   // the compared one: white, thick, over its colour
        g_ltAim = g_lt[aim];
        static const float wh[3] = { 1, 1, 1 };
        for (int q = 0; q < 12; ++q) TvSeg(g_ltAim.c[ed[q][0]], g_ltAim.c[ed[q][1]], wh, 1.0f, 1.0f, 5.0f);
    }
    memcpy(g_ltCnt, cnt, sizeof(cnt));
    g_ltBestErr = best;
}
static void LpTestSet(bool on)
{
    g_bsTest = on;
    memset(g_lt, 0, sizeof(g_lt)); memset(g_ltSeenK, 0, sizeof(g_ltSeenK)); memset(g_ltCnt, 0, sizeof(g_ltCnt));
    g_ltLogN = 0; g_ltMeshes = 0; g_ltNoMat = 0; g_ltBestErr = 1e9f;
    if (on && g_bsCur >= 0 && g_bsCur < g_bsN) {
        const LpSample& S = g_bs[g_bsCur];
        Log("lamp samples test: %s: piece %d vertices / %d triangles, %d touching, look %ux%u format %d stride %u, radius %.0f m",
            S.name, S.nv, S.nt, S.ne, S.tw, S.th, S.tf, S.stride, g_bsRadius);
    }
}

// ---- 2.2.0-dev.480 (the user): the game's light of a sample's fittings followed: its lamps lit when the game draws the
// fitting lit (the sample's look: 1 its texture; 2 another / any texture when made dark), its group's blinking when the
// game has not drawn it for 0.5 s (out of view / far). The draws: index count, start and base of the sample's own and
// of those it was found in (kept, "W"); with the editor closed too (worldedit.inc WeBefore). Each frame such draws give
// the object's place and lit / dark (any of its passes lit = lit); a lamp takes the nearest one of its sample (15 m).
static void LpNoteDraw(int s, const DrawCall& d)
{
    if (s < 0 || s >= g_bsN) return;
    LpSample& S = g_bs[s];
    for (int q = 0; q < S.nfd; ++q) if (S.fd[q][0] == d.a && S.fd[q][1] == d.b && S.fd[q][2] == (UINT)d.base) return;
    if (S.nfd >= 16) return;
    S.fd[S.nfd][0] = d.a; S.fd[S.nfd][1] = d.b; S.fd[S.nfd][2] = (UINT)d.base; ++S.nfd;
    g_folBuilt = 0; LpSave();   // (the table made again)
}
struct LpFolKey { UINT a, b, base; int s; int glare; };   // (2.2.0-dev.486: + glare: the sample's glare draw)
static LpFolKey g_folTab[1024];
struct LpFolSeen { int s; float p[3]; unsigned char lit; };
static LpFolSeen g_folSeen[2][256];
static int g_folSeenN[2];
static unsigned g_folSeenFrame[2];
struct LpFolGl { int s; float p[3]; int ok; UINT tw; };   // (2.2.0-dev.487: + ok: its texture width the learnt one; all kept for the trace)   // 2.2.0-dev.486: the glare draws of a frame (double-buffered as the seen list)
static LpFolGl g_folGl[2][256];
static int g_folGlN[2];
static unsigned g_folGlFrame[2];
static unsigned LpFolHash(UINT a, UINT b, UINT base) { return ((a * 2654435761u) ^ (b * 40503u) ^ (base * 2246822519u)) >> 22; }
static void LpFollowBuild()
{
    g_folBuilt = g_bsVer;
    memset(g_folTab, 0, sizeof(g_folTab));
    int n = 0;
    for (int s = 0; s < g_bsN; ++s) {
        const LpSample& S = g_bs[s];
        if (!S.follow) continue;
        for (int q = 0; q <= S.nfd; ++q) {
            const UINT* ky = q < S.nfd ? S.fd[q] : S.gl;
            if (q == S.nfd && (S.follow != 4 || !S.gl[0])) break;   // (2.2.0-dev.486: + its glare draw)
            unsigned h = LpFolHash(ky[0], ky[1], ky[2]);
            for (int k = 0; k < 1024; ++k) {
                LpFolKey& K = g_folTab[(h + k) & 1023];
                if (K.s) continue;
                K.a = ky[0]; K.b = ky[1]; K.base = ky[2]; K.s = s + 1; K.glare = q == S.nfd; ++n;
                break;
            }
        }
    }
    g_folN = n;
}
// 2.2.0-dev.485 (the user: still no blinking, the game draws no light there): a probe of what the game draws within 4 m of
// the selected lamp (a followed sample's, the window open): every draw with its own matrix there (its key, pixel shader,
// texture) and how often it is drawn, and the floats that change in its vertex world constants and pixel shader
// constants 0..3; logged every 5 s (4 times): the blinking is a draw coming and going or a value going up and down
static float g_folProbeP[3];
struct LpPrD { UINT a, b; INT base; void* ps; UINT tw; unsigned frames, lastF; };
static LpPrD g_prD[32]; static int g_prDN;
struct LpPrF { void* ps; int slot; int n; unsigned lastF; float prev[128], mn[128], mx[128]; unsigned ch[128]; };
static LpPrF g_prF[16]; static int g_prFN;
static int g_folProbeS = -1;   // 2.2.0-dev.486: the probed lamp's sample
static void LpProbeFloats(void* ps, int slot, const unsigned char* data, UINT size)
{
    LpPrF* F = 0;
    for (int q = 0; q < g_prFN && !F; ++q) if (g_prF[q].ps == ps && g_prF[q].slot == slot) F = &g_prF[q];
    if (!F) {
        if (g_prFN >= 16) return;
        F = &g_prF[g_prFN++]; memset(F, 0, sizeof(*F)); F->ps = ps; F->slot = slot;
        F->n = (int)(size / 4) < 128 ? (int)(size / 4) : 128;
        for (int k = 0; k < F->n; ++k) { float v; memcpy(&v, data + k * 4, 4); F->prev[k] = F->mn[k] = F->mx[k] = v; }
        F->lastF = g_frame;
        return;
    }
    if (F->lastF == g_frame) return;
    F->lastF = g_frame;
    int n = (int)(size / 4) < F->n ? (int)(size / 4) : F->n;
    for (int k = 0; k < n; ++k) {
        float v; memcpy(&v, data + k * 4, 4);
        if (v != F->prev[k]) { ++F->ch[k]; F->prev[k] = v; }
        if (v < F->mn[k]) F->mn[k] = v;
        if (v > F->mx[k]) F->mx[k] = v;
    }
}
static void LpProbeDraw(ID3D11DeviceContext* ctx, const DrawCall& d, CbShadow* sh, int wOff, const float* T)
{
    if (g_prReports >= 4) return;
    if (!g_prStart) { g_prStart = g_frame; g_prDN = g_prFN = 0; }
    TplLook L = TplLookNow(ctx);
    LpPrD* D = 0;
    for (int q = 0; q < g_prDN && !D; ++q) { LpPrD& c = g_prD[q]; if (c.a == d.a && c.b == d.b && c.base == d.base && c.ps == (void*)L.ps && c.tw == L.tw) D = &c; }
    if (!D && g_prDN < 32) { D = &g_prD[g_prDN++]; memset(D, 0, sizeof(*D)); D->a = d.a; D->b = d.b; D->base = d.base; D->ps = (void*)L.ps; D->tw = L.tw; }
    if (D && D->lastF != g_frame) { D->lastF = g_frame; ++D->frames; }
    if (wOff >= 0 && (UINT)wOff < sh->size) LpProbeFloats((void*)L.ps, -1, sh->cpu + wOff, sh->size - wOff < 512 ? sh->size - wOff : 512);   // (its vertex world constants, from its own place in the buffer)
    for (int sl = 0; sl < 4; ++sl) {
        ID3D11Buffer* b = 0;
        ctx->PSGetConstantBuffers(sl, 1, &b);
        if (!b) continue;
        const unsigned char* data = 0; UINT size = 0;
        int got = WeCbNow(b, &data, &size, 0);
        b->Release();
        if (got == 1 && data && size) LpProbeFloats((void*)L.ps, sl, data, size);
    }
    unsigned span = g_frame - g_prStart;
    if (span < 300) return;
    ++g_prReports;
    Log("lamp probe %u: within 4 m of %.2f %.2f %.2f over %u frames: %d draws", g_prReports, g_folProbeP[0], g_folProbeP[1], g_folProbeP[2], span, g_prDN);
    for (int q = 0; q < g_prDN; ++q) { const LpPrD& c = g_prD[q]; Log("lamp probe:   draw %u %u %d ps %p texture %u wide: in %u of %u frames (%.0f %%)", c.a, c.b, c.base, c.ps, c.tw, c.frames, span, 100.0f * c.frames / span); }
    for (int q = 0; q < g_prFN; ++q) {
        const LpPrF& F = g_prF[q];
        char b[900]; int n = 0, cnt = 0;
        for (int k = 0; k < F.n && n < 860; ++k) if (F.ch[k]) { n += sprintf(b + n, " [%d] %.3g..%.3g x%u", k, F.mn[k], F.mx[k], F.ch[k]); ++cnt; }
        if (!n) b[0] = 0;
        Log("lamp probe:   ps %p %s%d (%d floats): %d change%s", F.ps, F.slot < 0 ? "vertex world" : "pixel cb", F.slot < 0 ? 0 : F.slot, F.n, cnt, b);
    }
    // 2.2.0-dev.486: follow 4: the glare learnt: a textured draw here coming and going (15..85 % of the frames), not the
    // fitting's own; of several the widest texture
    bool relearn = false;
    if (g_folProbeS >= 0 && g_folProbeS < g_bsN && g_bs[g_folProbeS].follow == 4 && g_bs[g_folProbeS].gl[0]) {   // 2.2.0-dev.488: the learnt one not drawn here (under 5 %): learnt again
        const LpSample& S = g_bs[g_folProbeS];
        relearn = true;
        for (int q = 0; q < g_prDN; ++q) { const LpPrD& c = g_prD[q]; if (c.a == S.gl[0] && c.b == S.gl[1] && c.base == (INT)S.gl[2] && c.tw == S.gl[3] && c.frames >= span / 20) relearn = false; }
    }
    if (g_folProbeS >= 0 && g_folProbeS < g_bsN && g_bs[g_folProbeS].follow == 4 && (!g_bs[g_folProbeS].gl[0] || relearn)) {
        LpSample& S = g_bs[g_folProbeS];
        int best = -1;
        for (int q = 0; q < g_prDN; ++q) {
            const LpPrD& c = g_prD[q];
            float fr = (float)c.frames / span;
            if (!c.tw || fr < 0.15f || fr > 0.85f) continue;
            bool own = false; for (int k = 0; k < S.nfd; ++k) own |= S.fd[k][0] == c.a && S.fd[k][1] == c.b && S.fd[k][2] == (UINT)c.base;
            if (own) continue;
            if (best < 0 || c.tw > g_prD[best].tw) best = q;
        }
        if (best >= 0) {
            const LpPrD& c = g_prD[best];
            S.gl[0] = c.a; S.gl[1] = c.b; S.gl[2] = (UINT)c.base; S.gl[3] = c.tw;
            g_folBuilt = 0; LpSave();
            Log("lamp follow: %s: the game's glare learnt: draw %u %u %d texture %u wide (in %.0f %% of the frames)", S.name, c.a, c.b, c.base, c.tw, 100.0f * c.frames / span);
            sprintf(g_lampMsg, "sample %s: the game's glare learnt (draw %u, texture %u wide): its lamps lit while the game draws it", S.name, c.a, c.tw);
        } else Log("lamp follow: %s: no glare here (no textured draw coming and going within 4 m): stand by a blinking one", S.name);
    }
    g_prStart = 0;
}
static void LpFollowOne(ID3D11DeviceContext* ctx, int s, const float* T, const TplLook& L, unsigned& hx)
{
    const LpSample& S = g_bs[s];
    bool same = L.tw == S.tw && L.th == S.th && L.tf == (DXGI_FORMAT)S.tf;
    // 2.2.0-dev.481: the draw key (index count, start, base) is shared by other models (log: 256x256, 1024x256 ones at
    // the same key): a textured draw of another size / format is not this fitting (its dark passes have none)
    if (S.tw && L.tw && !same) return;
    if (same && L.tw && S.thash) { if (!hx) hx = LpTexHash(ctx); if (!hx) return; same = hx == S.thash; }   // (being read: the next frame)
    int mode = S.tw ? S.follow : 2;   // (made with no texture: lit = a texture)
    bool lit = mode == 1 ? same : (L.tw != 0 && !same);
    if (g_folLog < 150 && (g_frame % 60) == 0 && Dist2(T, g_cam[3]) < 40 * 40) {   // (2.2.0-dev.482: every draw near the camera, its passes too)
        ++g_folLog;
        Log("lamp follow: %s draw at %.2f %.2f %.2f (%.0f m away): look %ux%u format %d pixels #%08x (sample %ux%u %d #%08x, mode %d) -> %s",
            S.name, T[0], T[1], T[2], sqrtf(Dist2(T, g_cam[3])), L.tw, L.th, (int)L.tf, hx, S.tw, S.th, S.tf, S.thash, mode, lit ? "lit" : "dark");
    }
    int b = g_frame & 1;
    if (g_folSeenFrame[b] != g_frame) { g_folSeenFrame[b] = g_frame; g_folSeenN[b] = 0; }
    for (int q = 0; q < g_folSeenN[b]; ++q) {
        LpFolSeen& O = g_folSeen[b][q];
        if (O.s == s && fabsf(O.p[0] - T[0]) < 0.3f && fabsf(O.p[1] - T[1]) < 0.3f && fabsf(O.p[2] - T[2]) < 0.3f) { O.lit |= lit ? 1 : 0; return; }   // (dev.481: 0.3 m, was 5 cm)
    }
    if (g_folSeenN[b] >= 256) return;
    LpFolSeen& O = g_folSeen[b][g_folSeenN[b]++];
    O.s = s; memcpy(O.p, T, 12); O.lit = lit ? 1 : 0;
}
static void LpFollowDraw(ID3D11DeviceContext* ctx, const DrawCall& d, CbShadow* sh, VsInfo* e)
{
    unsigned h = LpFolHash(d.a, d.b, (UINT)d.base);
    int ss[16], ns = 0;   // 2.2.0-dev.483: every sample at this key (the red and the yellow light: one model, one key; dev.480-482 took the first only)
    int gs[16], ng = 0;   // 2.2.0-dev.486: the samples whose glare draw this is
    for (int k = 0; k < 1024 && ns < 16 && ng < 16; ++k) {
        const LpFolKey& K = g_folTab[(h + k) & 1023];
        if (!K.s) break;
        if (K.a == d.a && K.b == d.b && K.base == (UINT)d.base && K.s - 1 < g_bsN) { if (K.glare) gs[ng++] = K.s - 1; else ss[ns++] = K.s - 1; }
    }
    bool probe = g_frame - g_folProbeF <= 2;   // (2.2.0-dev.485)
    if (!ns && !ng && !probe) return;
    const float* f = (const float*)(sh->cpu + e->wOff);
    float T[3];   // (its place as WeBefore takes it)
    if (fabsf(f[15] - 1) < 1e-3f && fabsf(f[12]) < 1e-4f && fabsf(f[13]) < 1e-4f && fabsf(f[14]) < 1e-4f) { T[0] = f[3]; T[1] = f[7]; T[2] = f[11]; }
    else { T[0] = f[12]; T[1] = f[13]; T[2] = f[14]; }
    if (!(fabsf(T[0]) < 1e6f && fabsf(T[1]) < 1e6f && fabsf(T[2]) < 1e6f)) return;
    if (probe && Dist2(T, g_folProbeP) < 4 * 4) LpProbeDraw(ctx, d, sh, e->wOff, T);
    if (!ns && !ng) return;
    TplLook L = TplLookNow(ctx);
    if (ng) {   // 2.2.0-dev.486: the glare (its texture width too: the key may be another model's)
        int b = g_frame & 1;
        if (g_folGlFrame[b] != g_frame) { g_folGlFrame[b] = g_frame; g_folGlN[b] = 0; }
        for (int q = 0; q < ng && g_folGlN[b] < 256; ++q) {
            LpFolGl& G = g_folGl[b][g_folGlN[b]++]; G.s = gs[q]; memcpy(G.p, T, 12); G.tw = L.tw;
            G.ok = !g_bs[gs[q]].gl[3] || L.tw == g_bs[gs[q]].gl[3];
        }
    }
    if (!ns) return;
    unsigned hx = 0;
    for (int q = 0; q < ns; ++q) LpFollowOne(ctx, ss[q], T, L, hx);
}
struct LpGlTime { double rise, fall; float on, off; };   // 2.2.0-dev.488: a sample's game blinking timed
static LpGlTime g_glTime[kLpMax];
static char g_folDbg[200];   // 2.2.0-dev.482: the selected lamp's game light (the window)
static float LpGameBlink(const MapLamp& M, float own)
{
    if (g_folBuilt != g_bsVer) LpFollowBuild();
    if (M.smp < 0 || M.smp >= g_bsN || !g_bs[M.smp].follow) return own;
    int i = (int)(&M - g_map);
    if (i < 0 || i >= g_mapCount) return own;
    static float val[kMaxMap], tgt[kMaxMap];
    static unsigned valF[kMaxMap];
    static double seenT[kMaxMap], lastT[kMaxMap];
    static unsigned glF[kMaxMap];   // 2.2.0-dev.486: the frame its glare was last seen
    static unsigned char glPrev[kMaxMap];   // 2.2.0-dev.488: its glare state last frame (0 none, 1 dark, 2 lit)
    if (valF[i] == g_frame) return val[i];
    if (i == g_lampSel && g_bsOpen) { if (Dist2(M.p, g_folProbeP) > 1) { g_prReports = 0; g_prStart = 0; } g_folProbeF = g_frame; memcpy(g_folProbeP, M.p, 12); g_folProbeS = M.smp; }   // (2.2.0-dev.485: the probe round it)
    double now = (double)GetTickCount64() * 0.001;
    int b = (g_frame - 1) & 1;
    if (g_folSeenFrame[b] == g_frame - 1) {
        float bd = 15 * 15; int bq = -1;
        for (int q = 0; q < g_folSeenN[b]; ++q) {
            const LpFolSeen& O = g_folSeen[b][q];
            if (O.s != M.smp) continue;
            float d2 = Dist2(O.p, M.p);
            if (d2 < bd) { bd = d2; bq = q; }
        }
        if (bq >= 0) {   // (2.2.0-dev.481: lit if any of it within 0.5 m of the nearest is: its passes' places may differ a little)
            float lim = fmaxf(sqrtf(bd) + 0.5f, 1.5f); lim *= lim;   // (at least 1.5 m: another model's dark pass may be nearer)
            bool lit = false;
            for (int q = 0; q < g_folSeenN[b] && !lit; ++q) { const LpFolSeen& O = g_folSeen[b][q]; lit = O.s == M.smp && O.lit && Dist2(O.p, M.p) <= lim; }
            if (g_bs[M.smp].follow == 3) lit = g_frame - M.glSeen <= 3;   // 2.2.0-dev.484: the game's own light drawn at it (GlNote, within 3 m) in the last 3 frames
            float gd = -1;
            if (g_bs[M.smp].follow == 4) {   // 2.2.0-dev.486: its glare drawn within 2.5 m (the last 2 frames)
                if (g_folGlFrame[b] == g_frame - 1)
                    for (int q = 0; q < g_folGlN[b]; ++q) { const LpFolGl& G = g_folGl[b][q]; float d2 = Dist2(G.p, M.p); if (G.s == M.smp && G.ok && d2 < 2.5f * 2.5f) { glF[i] = g_frame; gd = sqrtf(d2); } }
                lit = glF[i] && g_frame - glF[i] <= 2;
                // 2.2.0-dev.488: the game's blinking of the sample timed (on / off lengths, the last rise) for its lamps not
                // drawn now (the trace: the glare 0.73 s on, 0.73 s off): they blink in step instead of their group's way
                LpGlTime& W = g_glTime[M.smp];
                if (glPrev[i] != (lit ? 2 : 1)) {
                    if (glPrev[i]) {
                        if (lit) { if (W.fall > W.rise && now - W.fall > 0.1 && now - W.fall < 5) W.off = (float)(now - W.fall); W.rise = now; }
                        else { if (W.rise > W.fall && now - W.rise > 0.1 && now - W.rise < 5) W.on = (float)(now - W.rise); W.fall = now; }
                    }
                    glPrev[i] = lit ? 2 : 1;
                }
            }
            tgt[i] = lit ? 1.0f : 0.0f; seenT[i] = now;
            if (i == g_lampSel) {
                int nl = 0; for (int q = 0; q < g_folSeenN[b]; ++q) nl += g_folSeen[b][q].s == M.smp && g_folSeen[b][q].lit;
                if (g_bs[M.smp].follow == 4) {
                    const LpSample& S = g_bs[M.smp];
                    if (!S.gl[0]) sprintf(g_folDbg, "game glare (selected lamp): not learnt yet - stand by this lamp while it blinks (5 s)");
                    else sprintf(g_folDbg, "game glare (selected lamp): draw %u, texture %u wide: %s %s", S.gl[0], S.gl[3], gd >= 0 ? "seen" : "not seen", lit ? "LIT" : "dark");
                }
                else if (g_bs[M.smp].follow == 3) sprintf(g_folDbg, "game light (selected lamp): its fitting %.2f m away; the game's light here drawn %u frames ago: %s", sqrtf(bd), g_frame - M.glSeen, lit ? "LIT" : "dark");
                else sprintf(g_folDbg, "game light (selected lamp): its fitting %.2f m away %s; seen now: %d of its sample (%d lit)", sqrtf(bd), lit ? "LIT" : "dark", g_folSeenN[b], nl);
            }
        } else if (i == g_lampSel) sprintf(g_folDbg, "game light (selected lamp): no fitting of its sample drawn within 15 m (%d seen) - its group's blinking", g_folSeenN[b]);
    }
    float dt = lastT[i] > 0 ? (float)(now - lastT[i]) : 0;
    lastT[i] = now;
    float v;
    if (now - seenT[i] < 0.5) {   // the game's: a short fade (0.08 s)
        float step = dt / 0.08f;
        v = val[i] + (tgt[i] > val[i] ? fminf(step, tgt[i] - val[i]) : -fminf(step, val[i] - tgt[i]));
    } else if (g_bs[M.smp].follow == 4 && g_glTime[M.smp].on > 0 && g_glTime[M.smp].off > 0 && now - g_glTime[M.smp].rise < 120) {   // 2.2.0-dev.488: the game's timing
        const LpGlTime& W = g_glTime[M.smp];
        double ph = fmod(now - W.rise, (double)(W.on + W.off));
        float t = ph < W.on ? 1.0f : 0.0f, step = dt / 0.08f;
        v = val[i] + (t > val[i] ? fminf(step, t - val[i]) : -fminf(step, val[i] - t));
        glPrev[i] = 0;
    } else { v = own; glPrev[i] = 0; }   // (not drawn now: its group's blinking)
    v = v < 0 ? 0 : v > 1 ? 1 : v;
    // 2.2.0-dev.487 (the user: mode 4 blinks out of step, smooth as the group's): the selected lamp traced frame by frame
    // (300 frames, again for another lamp or mode): the fitting, every draw of the glare key within 6 m, where it comes from
    {
        static unsigned trN; static float trP[3]; static int trMode;
        if (i == g_lampSel && g_bsOpen && g_bs[M.smp].follow == 4) {
            if (Dist2(trP, M.p) > 0.01f || trMode != 4) { trN = 0; memcpy(trP, M.p, 12); }
            trMode = 4;
            if (trN < 300) {
                ++trN;
                int bb = (g_frame - 1) & 1;
                char gtx[400]; int n = 0, cnt = 0; gtx[0] = 0;
                if (g_folGlFrame[bb] == g_frame - 1)
                    for (int q = 0; q < g_folGlN[bb] && n < 360; ++q) {
                        const LpFolGl& G = g_folGl[bb][q];
                        float d2 = Dist2(G.p, M.p);
                        if (d2 > 36) continue;
                        ++cnt;
                        n += sprintf(gtx + n, " [s%d %.2fm dy%+.2f w%u%s]", G.s, sqrtf(d2), G.p[1] - M.p[1], G.tw, G.ok ? "" : " other");
                    }
                bool fit = g_folSeenFrame[bb] == g_frame - 1 && now - seenT[i] < 0.05;
                Log("lamp trace %u: t %.3f fitting %s, glare draws within 6 m: %d%s -> %s %.2f (own %.2f, glare %u frames ago)", trN, now, fit ? "seen" : "NOT seen", cnt, gtx,
                    now - seenT[i] < 0.5 ? "game" : "OWN", v, own, glF[i] ? g_frame - glF[i] : 9999u);
            }
        } else if (i == g_lampSel) trMode = g_bs[M.smp].follow;
    }
    val[i] = v; valF[i] = g_frame;
    return v;
}

// ---- the game's draws while the window is open (worldedit.inc WeBefore, a draw with its own matrix)
static unsigned long long g_bsSeenK[4096];
static unsigned g_bsSeenF[4096];
static void LpOnDraw(ID3D11DeviceContext* ctx, const DrawCall& d, CbShadow* s, VsInfo* e)
{
    if (d.kind != DK_INDEXED) return;
    if (g_bsMkStage == 1 && s->key == g_bsMkKey && d.a == g_bsMkA && d.b == g_bsMkB && d.base == g_bsMkBase) {   // a sample's object
        WeMesh* ms = WeMeshOf(ctx, d, true);
        if (!ms) return;
        if (ms->state == 3 && !ms->gv) { if ((void*)ms != g_tplRep.mesh) WeMeshDrop(*ms); return; }   // (read before without its vertices: again)
        if (ms->state == 4) { g_bsMkStage = 0; strcpy(g_lampMsg, "sample: the object's mesh cannot be read (see the log)"); return; }
        if (ms->state != 3) return;
        ID3D11Buffer* vb = 0; UINT stride = 0, off = 0;
        ctx->IAGetVertexBuffers(0, 1, &vb, &stride, &off);
        if (vb) vb->Release();
        TplLook L = TplLookNow(ctx);
        // 2.2.0-dev.477 (the user: samples made with no texture, 0x0): the object is drawn in several passes (its shadow /
        // depth ones without a texture): the look taken from a draw with one; none within 30 frames: untextured
        static unsigned readyFor, readyAt;   // (the 30 frames from the mesh's being read)
        if (readyFor != g_bsMkFrame) { readyFor = g_bsMkFrame; readyAt = g_frame; }
        if (!L.tw && g_frame - readyAt < 30) return;
        unsigned hx = L.tw ? LpTexHash(ctx) : 0;   // (2.2.0-dev.479: read over a few frames)
        if (L.tw && !hx && g_frame - readyAt < 90) return;
        LpMakeFinish(*ms, L, stride, hx > 2 ? hx : 0);
        return;
    }
    if (g_bsTest && g_bsCur >= 0 && g_bsCur < g_bsN) { LpTestOnDraw(ctx, d, s, e); return; }   // (2.2.0-dev.448: nothing put)
    if (!g_bsOn || (!g_bsAuto && g_bsUpdS < 0) || !g_bsN) return;
    TplLook L = TplLookNow(ctx);
    unsigned long long kk = s->key ^ ((unsigned long long)d.b << 32) ^ d.a ^ ((unsigned long long)(unsigned)d.base << 16) ^ (L.tw ? 0x8000000000000000ull : 0);   // (2.2.0-dev.477: its textured / untextured passes apart: the first one seen held the other off 20 frames)
    unsigned h = ((unsigned)(kk ^ (kk >> 29) ^ (kk >> 47)) * 2654435761u) >> 20;
    if (g_bsSeenK[h] == kk && g_frame - g_bsSeenF[h] < 60) return;   // (each object every 60th frame: 2.2.0-dev.479, was 20)
    g_bsSeenK[h] = kk; g_bsSeenF[h] = g_frame;
    ID3D11Buffer* vb = 0; UINT stride = 0, off = 0;
    ctx->IAGetVertexBuffers(0, 1, &vb, &stride, &off);
    if (vb) vb->Release();
    bool any = false;
    bool needHx = LpTexWanted(L.tw, L.th, (int)L.tf, -1);   // (2.2.0-dev.478: the pixels hashed only if a sample asks; dev.479: of this size / format)
    unsigned hx = needHx ? LpTexHash(ctx) : 0;
    if (needHx && !hx) { g_bsSeenF[h] = g_frame - 55; return; }   // (2.2.0-dev.479: being read: again in 5 frames)
    for (int q = 0; q < g_bsN && !any; ++q) any = LpLookOk(g_bs[q], L.tw, L.th, (int)L.tf, stride, hx);   // (2.2.0-dev.473: anyTex)
    if (!any) return;
    WeMesh* ms = WeMeshOf(ctx, d, true);
    if (!ms || ms->state != 3) { g_bsSeenF[h] = g_frame - 15; return; }   // (being read: again in 5 frames)
    if (!ms->gv) { if ((void*)ms != g_tplRep.mesh) WeMeshDrop(*ms); g_bsSeenF[h] = g_frame - 15; return; }
    if (ms->lpVer != g_bsVer) LpMatchMesh(*ms);
    if (!ms->lpN) return;
    float X[3][3], T[3];
    unsigned char lay;
    if (!WeRead((const float*)(s->cpu + e->wOff), &lay, X, T)) return;
    const LpHit* hits = (const LpHit*)ms->lpHit;
    for (int i = 0; i < ms->lpN; ++i)   // (2.2.0-dev.477: each sample's own look: before, any sample's look let all fitting ones in)
        if (LpLookOk(g_bs[hits[i].s], L.tw, L.th, (int)L.tf, stride, hx)) { LpPlace(hits[i], X, T); LpNoteDraw(hits[i].s, d); }   // (2.2.0-dev.480: + its draw)
}

// ---- the window
static void LpOpen(bool on)
{
    if (on == g_bsOpen) return;
    g_bsOpen = on; g_bsOn = on; g_bsKeepGeo = on; g_bsAsk = -1;
    LpTestSet(false);   // (2.2.0-dev.448)
    if (on) {
        if (g_tlOpen) TlOpen(false);
        if (g_gpOpen) GpOpen(false);
        if (g_lampSel >= 0 && g_lampSel < g_mapCount && g_map[g_lampSel].smp >= 0 && g_map[g_lampSel].smp < g_bsN) g_bsCur = g_map[g_lampSel].smp;
        if (g_bsCur < 0 || g_bsCur >= g_bsN) g_bsCur = 0;
        g_bsFits = g_bsFitFail = 0;
        strcpy(g_lampMsg, "lamps by sample: open (Ctrl+M closes)");
    } else {
        for (int i = 0; i < kWeMeshes; ++i) {   // the vertices let go (the pieces stay)
            WeMesh& m = g_weMesh[i];
            free(m.gv); free(m.gc); free(m.gvo); free(m.gnt); free(m.gsig); free(m.lpHit);
            m.gv = m.gc = 0; m.gvo = m.gnt = 0; m.gsig = 0; m.lpHit = 0; m.lpN = 0; m.lpVer = 0;
        }
        g_bsMkStage = 0; g_bsPick = false;
        if (g_bsSaveDirty || g_mapDirty) { MapSave(); g_bsSaveDirty = false; }
        Log("lamp samples: window closed (pieces tried %u, not fitting %u)", g_bsFits, g_bsFitFail);
        strcpy(g_lampMsg, "lamps by sample: closed");
    }
}
static int LpLampCount(int s) { int n = 0; for (int i = 0; i < g_mapCount; ++i) n += g_map[i].smp == s; return n; }
static const int kLpRows = 17;
static const int kLpOrd[kLpRows] = { 0, 1, 11, 15, 14, 16, 12, 2, 3, 4, 13, 10, 9, 5, 6, 7, 8 };   // (2.2.0-dev.473: + 11 ignore texture)   // (2.2.0-dev.448: + 10 the test)   // the rows as shown (2.2.0-dev.414: "update" after "new sample")
static void SmpNameStart(int s);
static bool LpTick()
{
    if (!g_bsOpen) return false;
    if (g_viewR != 24) { LpOpen(false); return false; }
    DWORD now = GetTickCount();
    if (g_bsMkStage && g_frame - g_bsMkFrame > 600) { g_bsMkStage = 0; strcpy(g_lampMsg, "sample: the object was not drawn again (look at it)"); }
    if (g_bsSaveDirty && now - g_bsSaveAt > 3000) { g_bsSaveAt = now; g_bsSaveDirty = false; MapSaveAsync(); }   // (2.2.0-dev.489: in the background)
    if (g_bsUpdS >= 0 && g_frame - g_bsUpdAt > 45) {   // 2.2.0-dev.414: the update's look round done
        int s = g_bsUpdS, k = g_bsUpdK;
        g_bsUpdS = -1;
        if (s < g_bsN && k < g_bs[s].nb && g_bsUpdLamp < g_mapCount && g_bsUpdGot) {
            LpBulb& b = g_bs[s].b[k];
            const MapLamp& U = g_map[g_bsUpdLamp];
            float mv2 = Dist2(b.lp, g_bsUpdLp);
            if (mv2 > 0.01f * 0.01f) {
                for (int q = (b.nOld < 4 ? b.nOld : 3); q > 0; --q) memcpy(b.old[q], b.old[q - 1], 12);
                memcpy(b.old[0], b.lp, 12);
                if (b.nOld < 4) ++b.nOld;
            }
            memcpy(b.lp, g_bsUpdLp, 12); memcpy(b.ld, g_bsUpdLd, 12); memcpy(b.lu, g_bsUpdLu, 12);
            b.hasDir = LampShaped(U) ? 1 : 0;
            b.hasU = b.hasDir && (g_bsUpdLu[0] != 0 || g_bsUpdLu[1] != 0 || g_bsUpdLu[2] != 0);
            b.proto = U; b.proto.multi = 0; b.proto.propAddr = 0; b.proto.hasObj = 0;
            int n = 0;
            for (int q = 0; q < g_mapCount; ++q) {   // the settings onto its copies now (the places: as they are drawn)
                MapLamp& M = g_map[q];
                if (M.smp != s || M.smpK != k || q == g_bsUpdLamp) continue;
                float p[3], y2 = M.aimYaw, p2 = M.aimPitch;
                memcpy(p, M.p, 12);
                LpApply(M, b, p, 0);
                M.aimYaw = y2; M.aimPitch = p2;
                ++n;
            }
            g_bs[s].moved = 0;
            memset(g_bsSeenK, 0, sizeof(g_bsSeenK));
            g_mapDirty = true; g_bsSaveDirty = true; g_bsGridOld = true;
            LpSave();
            sprintf(g_lampMsg, "%s: updated from the lamp (moved %.2f m in the fitting), settings onto %d copies; their places follow as they are drawn",
                    g_bs[s].name, sqrtf(mv2), n);
            Log("lamp samples: %s lamp %d updated from lamp %d: moved %.3f m, %d copies", g_bs[s].name, k, g_bsUpdLamp, sqrtf(mv2), n);
        } else strcpy(g_lampMsg, "update: no fitting of the sample found within 3 m of the lamp - look at it with the window open, Enter again");
    }
    bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0, ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    if (shift || ctrl) return false;
    bool i = Pressed('I', true), o = Pressed('O', true), k = Pressed('K', true), l = Pressed('L', true), ent = Pressed(VK_RETURN, false);
    if (i) { g_bsRow = (g_bsRow + kLpRows - 1) % kLpRows; g_bsAsk = -1; }
    if (o) { g_bsRow = (g_bsRow + 1) % kLpRows; g_bsAsk = -1; }
    bool has = g_bsCur >= 0 && g_bsCur < g_bsN;
    int Rw = kLpOrd[g_bsRow];
    if (k || l) {
        int dir = l ? 1 : -1;
        if (Rw == 0) g_bsAuto = !g_bsAuto;
        else if (Rw == 1 && g_bsN) { g_bsCur = (g_bsCur + dir + g_bsN) % g_bsN; if (g_bsTest) LpTestSet(true); }
        else if (Rw == 10) LpTestSet(!g_bsTest);
        else if (Rw == 2) { g_bsRadius += dir * 10; g_bsRadius = g_bsRadius < 20 ? 20 : g_bsRadius > 300 ? 300 : g_bsRadius; }
        else if (Rw == 3) g_bsNearMode ^= 1;
        else if (Rw == 11 && has) LpAnyTexToggle();   // 2.2.0-dev.473
        else if (Rw == 12 && has) LpTolStep(dir);   // 2.2.0-dev.474
        else if (Rw == 14 && has) LpSigToggle();   // 2.2.0-dev.476
        else if (Rw == 15 && has) LpTexToggle();   // 2.2.0-dev.478
        else if (Rw == 16 && has) LpFollowStep(dir);   // 2.2.0-dev.480
        else if (Rw == 13) {   // 2.2.0-dev.475
            static const float st[] = { 0, 0.5f, 1, 1.5f, 2, 3, 5 };
            int i = 0; for (int q = 0; q < 7; ++q) if (st[q] <= g_bsCtxR + 0.01f) i = q;
            i += dir; i = i < 0 ? 0 : i > 6 ? 6 : i; g_bsCtxR = st[i];
        }
    }
    if (ent) {
        bool sure = g_bsAsk == Rw;
        g_bsAsk = -1;
        MapLamp* S = g_lampSel >= 0 && g_lampSel < g_mapCount ? &g_map[g_lampSel] : 0;
        if (Rw == 1 && has) SmpNameStart(g_bsCur);   // 2.2.0-dev.414: its name typed
        else if (Rw == 4) LpMakeStart();
        else if (Rw == 11 && has) LpAnyTexToggle();   // 2.2.0-dev.473
        else if (Rw == 14 && has) LpSigToggle();   // 2.2.0-dev.476
        else if (Rw == 15 && has) LpTexToggle();   // 2.2.0-dev.478
        else if (Rw == 16 && has) LpFollowStep(1);   // 2.2.0-dev.480
        else if (Rw == 10) {   // 2.2.0-dev.448
            if (!has) strcpy(g_lampMsg, "test: no sample yet");
            else { LpTestSet(!g_bsTest); strcpy(g_lampMsg, g_bsTest ? "test: on - nothing is put; boxes round the pieces in the radius (the log lists them)" : "test: off"); }
        }
        else if (Rw == 9) {   // 2.2.0-dev.414: the sample lamp from the selected lamp (place, aim, settings)
            if (!S || S->smp < 0 || S->smp >= g_bsN || S->smpK < 0 || S->smpK >= g_bs[S->smp].nb) strcpy(g_lampMsg, "update: select the sample's lamp you set up (the original or a copy)");
            else if (g_bsUpdS >= 0) strcpy(g_lampMsg, "update: already looking...");
            else {
                g_bsUpdS = S->smp; g_bsUpdK = S->smpK; g_bsUpdLamp = g_lampSel; g_bsUpdAt = g_frame; g_bsUpdBest = 9; g_bsUpdGot = false;
                if (g_bsGridOld) { MapGridBuild(); g_bsGridOld = false; }
                memset(g_bsSeenK, 0, sizeof(g_bsSeenK));
                strcpy(g_lampMsg, "update: looking for the lamp's fitting (keep it in view)...");
            }
        }
        else if (Rw == 5) {   // the selected lamp's settings into its sample lamp, and onto all of them
            if (!S || S->smp < 0 || S->smp >= g_bsN || S->smpK < 0 || S->smpK >= g_bs[S->smp].nb) strcpy(g_lampMsg, "sample: select one of a sample's lamps");
            else {
                LpBulb& b = g_bs[S->smp].b[S->smpK];
                float yw = b.proto.aimYaw, pt = b.proto.aimPitch;
                b.proto = *S; b.proto.multi = 0; b.proto.propAddr = 0; b.proto.hasObj = 0; b.proto.aimYaw = yw; b.proto.aimPitch = pt;
                int n = 0;
                for (int q = 0; q < g_mapCount; ++q) {
                    MapLamp& M = g_map[q];
                    if (M.smp != S->smp || M.smpK != S->smpK || &M == S) continue;
                    float p[3], y2 = M.aimYaw, p2 = M.aimPitch;
                    memcpy(p, M.p, 12);
                    LpApply(M, b, p, 0);
                    M.aimYaw = y2; M.aimPitch = p2;
                    ++n;
                }
                g_mapDirty = true; g_bsSaveDirty = true;
                LpSave();
                sprintf(g_lampMsg, "%s: the lamp's settings taken, %d more of its lamps changed", g_bs[S->smp].name, n);
            }
        } else if (Rw == 6) {   // untie the selected lamp (its place left out: not fitted again)
            if (!S || S->smp < 0) strcpy(g_lampMsg, "sample: the selected lamp is not a sample's");
            else { LpExclude(S->smp, S->p); S->smp = -1; S->smpK = -1; g_mapDirty = true; g_bsSaveDirty = true; strcpy(g_lampMsg, "sample: lamp untied (its place left out)"); }
        } else if (Rw == 7 && has) {   // its lamps within the radius away (auto off: else they come back)
            if (!sure) { g_bsAsk = Rw; strcpy(g_lampMsg, "Enter again: the sample's lamps in the radius away (auto placing off)"); }
            else {
                UndoPush("sample lamps away");
                int n = 0;
                for (int q = 0; q < g_mapCount; ++q)
                    if (g_map[q].smp == g_bsCur && Dist2(g_map[q].p, g_cam[3]) < g_bsRadius * g_bsRadius) { g_map[q] = g_map[--g_mapCount]; --q; ++n; }
                g_bsAuto = false; g_lampSel = -1; MultiClear();
                g_mapDirty = true; g_bsGridOld = true; g_autoGridOld = true; MapSave();
                sprintf(g_lampMsg, "%s: %d lamps taken away, auto placing off", g_bs[g_bsCur].name, n);
            }
        } else if (Rw == 8 && has) {   // the sample away (its lamps stay, untied)
            if (!sure) { g_bsAsk = Rw; strcpy(g_lampMsg, "Enter again: the sample deleted (its lamps stay, untied)"); }
            else {
                int s = g_bsCur;
                char nm[32]; strcpy(nm, g_bs[s].name);
                free(g_bs[s].v);
                for (int q = s; q + 1 < g_bsN; ++q) g_bs[q] = g_bs[q + 1];
                --g_bsN;
                for (int q = 0; q < g_mapCount; ++q) { if (g_map[q].smp == s) { g_map[q].smp = -1; g_map[q].smpK = -1; } else if (g_map[q].smp > s) --g_map[q].smp; }
                for (int x = 0; x < g_bsExN; ++x) { if (g_bsEx[x].s == s) { g_bsEx[x--] = g_bsEx[--g_bsExN]; } else if (g_bsEx[x].s > s) --g_bsEx[x].s; }
                if (g_bsCur >= g_bsN) g_bsCur = g_bsN - 1;
                if (g_bsCur < 0) g_bsCur = 0;
                ++g_bsVer;
                g_mapDirty = true; MapSave(); LpSave();
                sprintf(g_lampMsg, "%s deleted", nm);
            }
        }
    }
    if (i || o || k || l || ent) g_textDirty = true;
    return false;   // (the rest of the editor's keys go on: the mouse, Shift+J, Ctrl+Z)
}
static void LpWindowDraw(int W, int& y)
{
    char v[160];
    bool has = g_bsCur >= 0 && g_bsCur < g_bsN;
    for (int rr = 0; rr < kLpRows; ++rr) {
        const char* nm = "";
        v[0] = 0;
        int r = kLpOrd[rr];
        switch (r) {
        case 0: nm = TR("auto placing", "авто-расстановка"); strcpy(v, g_bsAuto ? TR("ON", "ВКЛ") : TR("off", "выкл")); break;
        case 1: nm = TR("sample", "образец");
            if (has) sprintf(v, TR("%s (%d/%d)   Enter: name", "%s (%d/%d)   Enter: имя"), g_bs[g_bsCur].name, g_bsCur + 1, g_bsN); else strcpy(v, TR("none yet", "пока нет")); break;
        case 11: nm = TR("ignore texture", "игнорировать текстуру");   // 2.2.0-dev.473
            if (has) strcpy(v, g_bs[g_bsCur].anyTex ? TR("ON (vertex size only)", "ВКЛ (только размер вершины)") : TR("off", "выкл")); else strcpy(v, "-"); break;
        case 16: nm = TR("follow the game's light", "свет как в игре");   // 2.2.0-dev.480
            if (!has) strcpy(v, "-");
            else {
                const LpSample& S = g_bs[g_bsCur];
                int md = S.follow && !S.tw ? 2 : S.follow;
                strcpy(v, !S.follow ? TR("off (group's blinking)", "выкл (мигание группы)") : S.follow == 4 ? (S.gl[0] ? TR("ON: lit = the game's glare (learnt)", "ВКЛ: горит = блик игры (найден)") : TR("ON: lit = the game's glare (stand by a lamp)", "ВКЛ: горит = блик игры (постойте у лампы)")) : S.follow == 3 ? TR("ON: lit = the game's light here", "ВКЛ: горит = свет игры здесь")
                          : md == 1 ? TR("ON: lit = this texture", "ВКЛ: горит = эта текстура") : TR("ON: lit = another texture", "ВКЛ: горит = другая текстура"));
            } break;
        case 15: nm = TR("compare texture pixels", "сравнивать пиксели текстуры");   // 2.2.0-dev.478
            if (!has) strcpy(v, "-");
            else if (!g_bs[g_bsCur].thash) strcpy(v, g_bs[g_bsCur].tw ? TR("make the sample again", "пересоздайте образец") : TR("no texture", "нет текстуры"));
            else strcpy(v, g_bs[g_bsCur].useTex ? TR("ON (colours too)", "ВКЛ (цвет тоже)") : TR("off (size / format only)", "выкл (только размер / формат)")); break;
        case 14: nm = TR("compare vertex data", "сравнивать данные вершин");   // 2.2.0-dev.476
            if (!has) strcpy(v, "-");
            else if (!g_bs[g_bsCur].asig) strcpy(v, TR("make the sample again", "пересоздайте образец"));
            else strcpy(v, g_bs[g_bsCur].useSig ? TR("ON (UV / colour too)", "ВКЛ (UV / цвет тоже)") : TR("off", "выкл")); break;
        case 12: nm = TR("shape tolerance, cm", "допуск формы, см");   // 2.2.0-dev.474
            if (!has) strcpy(v, "-");
            else if (g_bs[g_bsCur].tolCm > 0) sprintf(v, "%g", g_bs[g_bsCur].tolCm);
            else sprintf(v, TR("auto (%.1f)", "авто (%.1f)"), LpTol(g_bs[g_bsCur]) * 100); break;
        case 13: nm = TR("  its neighbours, m", "  его соседи, м");   // 2.2.0-dev.475: for the next new sample
            if (g_bsCtxR > 0) sprintf(v, TR("touching + within %g", "касающиеся + в %g"), g_bsCtxR); else strcpy(v, TR("touching only", "только касающиеся")); break;
        case 2: nm = TR("radius, m", "радиус, м"); sprintf(v, "%.0f", g_bsRadius); break;
        case 3: nm = TR("hand lamp near", "ручная лампа рядом"); strcpy(v, g_bsNearMode ? TR("leave it", "не трогать") : TR("fit it", "подогнать")); break;
        case 4: nm = TR("new sample", "новый образец"); strcpy(v, TR("Enter: selected lamps + piece at the cross", "Enter: выбранные лампы + плафон под крестом")); break;
        case 5: nm = TR("take lamp's settings", "взять настройки лампы"); strcpy(v, TR("Enter: onto all its lamps", "Enter: на все её копии")); break;
        case 6: nm = TR("untie lamp", "отвязать лампу"); strcpy(v, TR("Enter", "Enter")); break;
        case 7: nm = TR("remove in radius", "убрать в радиусе"); strcpy(v, g_bsAsk == 7 ? TR("Enter again!", "ещё раз Enter!") : TR("Enter x2", "Enter x2")); break;
        case 9: nm = TR("update from lamp", "обновить по лампе");
            strcpy(v, g_bsUpdS >= 0 ? TR("looking...", "ищу...") : TR("Enter: its place, aim, settings -> all copies", "Enter: место, наклон, настройки -> все копии")); break;
        case 10: nm = TR("test sample", "проверить образец");   // 2.2.0-dev.448
            strcpy(v, g_bsTest ? TR("ON (nothing put)  Enter: off", "ВКЛ (ничего не ставит)  Enter: выкл") : TR("Enter: show what it finds", "Enter: показать, что находит")); break;
        case 8: nm = TR("delete sample", "удалить образец"); strcpy(v, g_bsAsk == 8 ? TR("Enter again!", "ещё раз Enter!") : TR("Enter x2", "Enter x2")); break;
        }
        bool sel = rr == g_bsRow;
        if (sel) { UFill(8, y, W - 16, 24, U_SELLN, 5); UFill(9, y + 1, W - 18, 22, U_SELBG, 4); }
        int ty = y + (24 - g_ufH[UF_MONO]) / 2;
        UText(20, ty, UF_MONO, sel ? U_SEL : U_SEC, nm);
        int vx = 200, vr = W - 20;
        UText(vx, ty, r <= 3 ? UF_MONOB : UF_MONO, sel ? U_SEL : r <= 3 ? U_MAIN : U_DIM, UiFit(UF_MONO, v, vr - vx), 2, vr - vx);
        y += 25;
        if (rr == 3 || rr == 7) { UFill(12, y + 2, W - 24, 1, U_LINE); y += 6; }
    }
    y += 4;
    UFill(12, y, W - 24, 1, U_LINE);
    y += 8;
    char b[200];
    if (has) {
        const LpSample& S = g_bs[g_bsCur];
        int ex = 0;
        for (int x = 0; x < g_bsExN; ++x) ex += g_bsEx[x].s == g_bsCur;
        sprintf(b, TR("its lamps on the map %d (put now %d, fitted %d, moved %d), left out %d", "его ламп на карте %d (поставлено %d, подогнано %d, сдвинуто %d), исключено %d"),
                LpLampCount(g_bsCur), S.placed, S.fitted, S.moved, ex);
        UText(14, y, UF_SMALL, U_DIM, UiFit(UF_SMALL, b, W - 28)); y += 20;
        if (S.follow && g_lampSel >= 0 && g_lampSel < g_mapCount && g_map[g_lampSel].smp == g_bsCur && g_folDbg[0]) { UText(14, y, UF_SMALL, U_SEL, UiFit(UF_SMALL, g_folDbg, W - 28)); y += 20; }   // (2.2.0-dev.482)
        else if (S.follow && !(g_lampSel >= 0 && g_lampSel < g_mapCount && g_map[g_lampSel].smp == g_bsCur)) { UText(14, y, UF_SMALL, U_DIM, TR("game light: select one of its lamps to see what the game draws there", "свет игры: выберите одну из его ламп, чтобы увидеть, что там рисует игра")); y += 20; }
        sprintf(b, TR("piece: %d vertices, %d triangles, %d neighbours; %d lamp(s)", "плафон: %d вершин, %d треугольников, соседей %d; ламп %d"), S.nv, S.nt, S.ne, S.nb);
        UText(14, y, UF_SMALL, U_DIM, UiFit(UF_SMALL, b, W - 28)); y += 20;
    }
    if (g_bsMkStage) { UText(14, y, UF_SMALL, U_CHG, TR("reading the object's pieces...", "читаю куски объекта...")); y += 20; }
    if (g_bsTest && has) {   // 2.2.0-dev.448: the test's counts (the boxes in view, last 45 frames)
        static const COLORREF kc[LT_N] = { RGB(60, 230, 90), RGB(240, 220, 40), RGB(250, 140, 30), RGB(160, 160, 160), RGB(80, 140, 255) };
        static const char* en[LT_N] = { "found (would get lamps)", "same counts, shape does not fit", "fits, touching pieces missing", "about its size, split differently", "same counts, other texture / vertex format" };
        static const char* ru[LT_N] = { "найдено (получат лампы)", "те же вершины, форма не совпала", "форма совпала, нет соседних кусков", "похожий размер, разбито иначе", "те же вершины, другая текстура / формат" };
        for (int q = 0; q < LT_N; ++q) {
            UText(16, y + 1, UF_SYMS, kc[q], "\xE2\x96\xA0");
            sprintf(b, "%s: %d", Ru() ? ru[q] : en[q], g_ltCnt[q]);
            if (q == LT_FIT && g_ltCnt[q]) sprintf(b + strlen(b), TR("  (best %.1f cm, needs < %.1f)", "  (лучшая %.1f см, нужно < %.1f)"), g_ltBestErr * 100, LpTol(g_bs[g_bsCur]) * 100);
            UText(34, y, UF_SMALL, g_ltCnt[q] ? U_MAIN : U_DIM, UiFit(UF_SMALL, b, W - 48)); y += 20;
        }
        // 2.2.0-dev.449: the box at the screen's middle (white) against the sample
        const LpSample& S = g_bs[g_bsCur];
        y += 4;
        if (!g_ltAimOk) { y += 20 * UWrap(14, y, W - 28, UF_SMALL, U_DIM, TR("Put a box in the middle of the screen: it is compared with the sample here.", "Наведите рамку в центр экрана: здесь она сравнится с образцом."), 2, 20); }
        else {
            const LtBox& A = g_ltAim;
            static const char* whyE[LT_N] = { "FITS: would get the lamps", "the shape does not fit", "the touching pieces are missing", "other vertex / triangle counts", "other texture or vertex format" };
            static const char* whyR[LT_N] = { "ПОДХОДИТ: получит лампы", "форма не совпала", "нет соседних кусков", "другое число вершин / треугольников", "другая текстура или формат вершин" };
            int cx = 34, c1 = 200, c2 = 340;
            UText(cx, y, UF_SMALL, U_DIM, ""); UText(c1, y, UF_SMALL, U_ACC, TR("sample", "образец")); UText(c2, y, UF_SMALL, U_MAIN, TR("at the middle", "в центре")); y += 20;
            auto row = [&](const char* nm, const char* sv, const char* av, bool same) {
                UText(cx, y, UF_SMALL, U_DIM, nm); UText(c1, y, UF_SMALL, U_SEC, sv); UText(c2, y, UF_SMALL, same ? U_SEC : U_SEL, av); y += 20;
            };
            char s1[64], s2[64];
            sprintf(s1, "%d", S.nv); sprintf(s2, "%d", A.nv); row(TR("vertices", "вершин"), s1, s2, S.nv == A.nv);
            sprintf(s1, "%d", S.nt); sprintf(s2, "%d", A.nt); row(TR("triangles", "треугольников"), s1, s2, S.nt == A.nt);
            sprintf(s1, "%.2f x %.2f x %.2f", g_ltSSize[0], g_ltSSize[1], g_ltSSize[2]); sprintf(s2, "%.2f x %.2f x %.2f", A.size[0], A.size[1], A.size[2]);
            row(TR("size (its units)", "размер"), s1, s2, fabsf(A.size[0] - g_ltSSize[0]) < 0.02f && fabsf(A.size[1] - g_ltSSize[1]) < 0.02f && fabsf(A.size[2] - g_ltSSize[2]) < 0.02f);
            sprintf(s1, "%ux%u", S.tw, S.th); sprintf(s2, "%ux%u", A.tw, A.th); row(TR("texture", "текстура"), s1, s2, S.anyTex || (S.tw == A.tw && S.th == A.th));   // (2.2.0-dev.473: ignored: not marked)
            sprintf(s1, "%d", S.tf); sprintf(s2, "%d", A.tf); row(TR("texture format", "формат текстуры"), s1, s2, S.anyTex || S.tf == A.tf);
            if (S.useTex && S.thash && !S.anyTex) { sprintf(s1, "#%08x", S.thash); sprintf(s2, A.hx ? "#%08x" : "-", A.hx); row(TR("texture pixels", "пиксели текстуры"), s1, s2, A.hx == S.thash); }   // (2.2.0-dev.478)
            sprintf(s1, "%u", S.stride); sprintf(s2, "%d", A.stride); row(TR("vertex size, bytes", "размер вершины, байт"), s1, s2, (int)S.stride == A.stride);
            if (A.kind == LT_FIT || A.kind == LT_TOUCH || A.kind == LT_OK) {
                sprintf(s1, "< %.1f", LpTol(S) * 100); sprintf(s2, "%.1f", A.err * 100);
                row(TR("shape error, cm", "ошибка формы, см"), s1, s2, A.kind != LT_FIT);
            }
            if (S.ne) { sprintf(s1, "%d", S.ne); row(TR("touching pieces", "соседних кусков"), s1, A.kind == LT_TOUCH ? TR("missing", "нет") : A.kind == LT_OK ? TR("all there", "все на месте") : "-", A.kind != LT_TOUCH); }
            UText(cx, y, UF_SMALL, A.kind == LT_OK ? RGB(60, 230, 90) : U_SEL, Ru() ? whyR[A.kind] : whyE[A.kind]); y += 22;
        }
        if (g_ltNoMat) { sprintf(b, TR("draws without their own matrix (baked city: never matched): %d", "без своей матрицы (запечённый город, не ищется): %d"), g_ltNoMat); UText(14, y, UF_SMALL, U_DIM, UiFit(UF_SMALL, b, W - 28)); y += 20; }
    }
    y += 20 * UWrap(14, y, W - 28, UF_SMALL, U_DIM, TR("Magenta ring: this sample's lamps. Shift+J on one: that place left out. I/O row, K/L value.",
                                                        "Розовое кольцо: лампы этого образца. Shift+J на такой лампе: место исключено. I/O строка, K/L значение."), 2, 20);
}
