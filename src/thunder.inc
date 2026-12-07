// ---------------------------------------------------------------- 2.2.0-dev.351: thunder (lightning.inc queues it)
// Played through XAudio2 2.9 (xaudio2_9.dll, Windows' own; loaded by hand: nothing to link), placed in 3D by X3DAudio on
// the speakers the system has (stereo .. 7.1), the listener the camera now (it turns with the view while it rumbles).
// LightningThunder (629): the volume (0 off). Silent while the game is not the foreground window.
// dev.352: recordings only (scripts\NewLook_thunder\near_*.wav, mid_*.wav, far_*.wav: 16-bit PCM mono, cut from free
// recordings, CREDITS.txt there; dev.351's synthesis gone in dev.353: the user, too synthetic): a strike picks one by its
// distance (near < ~1.5 km, mid < ~5 km, far; in-cloud ones never near), never the last one of that kind, a pitch 0.86-1.1
// (lower the farther), XAudio2's lowpass by distance, from the channel's nearest point; a near / mid one gets a far
// rumble from the cloud too, later by the extra distance.
// dev.353: the delay LightningThunderDelay (630) seconds a km (1; the real one ~2.9); up to 12 strikes (dev.352: 6, and
// a new one threw out one still waiting: rapid test strikes lost their thunder, the user); louder by distance.
// The shared XAudio2 (ThInit) serves rainsound.inc too.
// dev.359: far ones: the lowpass at least 11 kHz - 0.3 a km (was 15000 / (1 + 0.5 km) + 1000: 3-4 kHz), pitch >= 0.99,
// the sub 0.2 (was 0.45): the user, far thunder all bass, the highs cut.
// dev.358: the user's own chosen recordings (tools/thunder_prep2.py, whole, not cut), a 4th kind rare_ (a very close,
// very strong one: "use very seldom": a near strike under 1.2 km, 1 in 8, at most once in 2 minutes); the cloud's
// rumble only under near ones (the new recordings roll by themselves), a smaller pitch spread.
// dev.354 (the user: thunder not always there, cut badly?): the debug: each part's start (the clip, from where, its own
// level there, the volume, the speakers' share), "left out", "ended", "dropped" (and why) in the log; the menu's
// status line (ThStatus): each strike waiting / playing / done; the foreground mute's changes logged.
#include <xaudio2.h>
#include <x3daudio.h>
// dev.357 (the user: 3-5 times louder, so it really hits): thunder x3.5 inside, a mastering limiter (XAudio2's own
// FXMasteringLimiter from xaudio2_9.dll's CreateFX) on the master voice keeps the peaks from clipping
static const float kThGain = 3.5f;
struct ThLimiterParams { UINT32 Release, Loudness; };   // (= FXMASTERINGLIMITER_PARAMETERS)
static const GUID kClsidLimiter = { 0xC4137916, 0x2BE1, 0x46FD, { 0x85, 0x99, 0x44, 0x15, 0x36, 0xF4, 0x98, 0x56 } };
typedef HRESULT (__cdecl* ThCreateFX)(REFCLSID, IUnknown**, const void*, UINT32);

struct ThPt { float p[3]; float w; };            // the channel: world points, w its strength (0 = a break)
static inline float ThRand(unsigned& s) { s = s * 1664525u + 1013904223u; return (s >> 8) * (1.0f / 16777216.0f); }

static const int kThMax = 12;
struct ThPart { const short* pcm; int len, sr; float pos[3], delay, ratio, cutoff, vol, lfe; };
struct ThSlot { ThPart part[2]; IXAudio2SourceVoice* v[2]; bool started[2], used; double t0; float lead; int id, clip[2]; float km; };
static ThSlot g_th[kThMax];
static IXAudio2* g_xa;
static IXAudio2MasteringVoice* g_xaM;
static bool g_xaTried;
static DWORD g_xaMask;
static UINT32 g_xaCh, g_xaRate;
static int g_xaLfe = -1;
static X3DAUDIO_HANDLE g_x3d;
typedef HRESULT (WINAPI* ThXACreate)(IXAudio2**, UINT32, XAUDIO2_PROCESSOR);
typedef HRESULT (__cdecl* ThX3Init)(UINT32, FLOAT32, X3DAUDIO_HANDLE);
typedef void (__cdecl* ThX3Calc)(const X3DAUDIO_HANDLE, const X3DAUDIO_LISTENER*, const X3DAUDIO_EMITTER*, UINT32, X3DAUDIO_DSP_SETTINGS*);
static ThX3Calc g_x3Calc;

// ---- 16-bit PCM WAV files (mono: thunder; stereo: the rain)
struct ThClip { short* pcm; int len, sr, ch, kind; char name[48]; };   // len: frames
static bool ThLoadWav(const char* path, ThClip& c, int wantCh)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char* d = (unsigned char*)malloc(sz > 0 ? sz : 1);
    bool ok = d && fread(d, 1, sz, f) == (size_t)sz;
    fclose(f);
    if (!ok || sz < 44 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4)) { free(d); return false; }
    int fmtOk = 0, sr = 0, ch = 0; const unsigned char* data = 0; int dlen = 0;
    for (long p = 12; p + 8 <= sz;) {
        unsigned n = *(unsigned*)(d + p + 4);
        if (p + 8 + (long)n > sz) n = (unsigned)(sz - p - 8);
        if (!memcmp(d + p, "fmt ", 4) && n >= 16) {
            unsigned short tag = *(unsigned short*)(d + p + 8), bits = *(unsigned short*)(d + p + 22);
            ch = *(unsigned short*)(d + p + 10);
            sr = *(int*)(d + p + 12);
            fmtOk = tag == 1 && ch == wantCh && bits == 16;
        } else if (!memcmp(d + p, "data", 4)) { data = d + p + 8; dlen = (int)n; }
        p += 8 + n + (n & 1);
    }
    if (!fmtOk || !data || dlen < 2 * ch || sr < 8000) { free(d); return false; }
    int frames = dlen / (2 * ch);
    c.pcm = (short*)malloc(frames * 2 * ch);
    if (!c.pcm) { free(d); return false; }
    memcpy(c.pcm, data, frames * 2 * ch);
    c.len = frames; c.sr = sr; c.ch = ch;
    free(d);
    return true;
}
// the files scripts\dir\<prefix>*.wav of one kind into list (at most max)
static int ThLoadDir(const char* dir, const char* prefix, int kind, int wantCh, ThClip* list, int n, int max)
{
    char pat[MAX_PATH]; _snprintf(pat, MAX_PATH - 1, "%s%s\\%s*.wav", g_dir, dir, prefix); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return n;
    do {
        if (n >= max) break;
        char path[MAX_PATH]; _snprintf(path, MAX_PATH - 1, "%s%s\\%s", g_dir, dir, fd.cFileName); path[MAX_PATH - 1] = 0;
        ThClip& c = list[n];
        if (ThLoadWav(path, c, wantCh)) { c.kind = kind; strncpy(c.name, fd.cFileName, 47); c.name[47] = 0; ++n; }
        else Log("sound: %s\\%s: not 16-bit PCM, %d channel(s): skipped", dir, fd.cFileName, wantCh);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return n;
}

static const int kThClipMax = 48;
static ThClip g_thClip[kThClipMax];
static int g_thClipN, g_thLast[4] = { -1, -1, -1, -1 };
static void ThLoadClips()
{
    static const char* kinds[4] = { "near_", "mid_", "far_", "rare_" };
    for (int k = 0; k < 4; ++k) g_thClipN = ThLoadDir("NewLook_thunder", kinds[k], k, 1, g_thClip, g_thClipN, kThClipMax);
    int n[4] = {};
    for (int i = 0; i < g_thClipN; ++i) ++n[g_thClip[i].kind];
    Log("thunder: %d recordings (near %d, mid %d, far %d, rare %d)%s", g_thClipN, n[0], n[1], n[2], n[3], g_thClipN ? "" : ": no thunder (scripts\\NewLook_thunder missing?)");
}
// a clip of that kind (or the nearest kind that has one), not the last one played of it
static int ThPick(int kind, unsigned& rs)
{
    static const int order[3][3] = { { 0, 1, 2 }, { 1, 0, 2 }, { 2, 1, 0 } };
    for (int o = 0; o < 3; ++o) {
        int k = order[kind][o], cnt = 0;
        for (int i = 0; i < g_thClipN; ++i) cnt += g_thClip[i].kind == k;
        if (!cnt) continue;
        int pick = -1;
        for (int t = 0; t < 4; ++t) {
            int r = (int)(ThRand(rs) * cnt), m = -1;
            for (int i = 0; i < g_thClipN; ++i) if (g_thClip[i].kind == k && r-- == 0) { m = i; break; }
            pick = m;
            if (m != g_thLast[k] || cnt == 1) break;
        }
        g_thLast[k] = pick;
        return pick;
    }
    return -1;
}

static bool ThInit()
{
    if (g_xaM) return true;
    if (g_xaTried) return false;
    g_xaTried = true;
    HMODULE m = LoadLibraryA("xaudio2_9.dll");
    ThXACreate cr = m ? (ThXACreate)GetProcAddress(m, "XAudio2Create") : 0;
    ThX3Init x3i = m ? (ThX3Init)GetProcAddress(m, "X3DAudioInitialize") : 0;
    g_x3Calc = m ? (ThX3Calc)GetProcAddress(m, "X3DAudioCalculate") : 0;
    if (!cr || !x3i || !g_x3Calc) { Log("sound: xaudio2_9.dll %s (XAudio2Create %p, X3DAudio %p %p): no thunder, no rain", m ? "loaded" : "not found", cr, x3i, g_x3Calc); return false; }
    HRESULT hr = cr(&g_xa, 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr) || !g_xa) { Log("sound: XAudio2Create failed %08x", (unsigned)hr); g_xa = 0; return false; }
    hr = g_xa->CreateMasteringVoice(&g_xaM, XAUDIO2_DEFAULT_CHANNELS, XAUDIO2_DEFAULT_SAMPLERATE, 0, 0, 0, AudioCategory_GameEffects);
    if (FAILED(hr) || !g_xaM) { Log("sound: CreateMasteringVoice failed %08x", (unsigned)hr); g_xaM = 0; g_xa->Release(); g_xa = 0; return false; }
    XAUDIO2_VOICE_DETAILS vd; g_xaM->GetVoiceDetails(&vd);
    g_xaCh = vd.InputChannels; g_xaRate = vd.InputSampleRate;
    g_xaM->GetChannelMask(&g_xaMask);
    if (g_xaCh > 8) g_xaCh = 8;
    if (FAILED(x3i(g_xaMask, X3DAUDIO_SPEED_OF_SOUND, g_x3d))) { Log("sound: X3DAudioInitialize failed"); g_xaM->DestroyVoice(); g_xaM = 0; g_xa->Release(); g_xa = 0; return false; }
    // the LFE's place among the channels (the mask's set bits in order)
    if (g_xaMask & SPEAKER_LOW_FREQUENCY) { int k = 0; for (DWORD b = 1; b < SPEAKER_LOW_FREQUENCY; b <<= 1) if (g_xaMask & b) ++k; g_xaLfe = k; }
    {   // dev.357: the limiter
        ThCreateFX cfx = (ThCreateFX)GetProcAddress(m, "CreateFX");
        IUnknown* fx = 0;
        bool ok = false;
        if (cfx && SUCCEEDED(cfx(kClsidLimiter, &fx, 0, 0)) && fx) {
            XAUDIO2_EFFECT_DESCRIPTOR ed = { fx, TRUE, g_xaCh };
            XAUDIO2_EFFECT_CHAIN ch = { 1, &ed };
            if (SUCCEEDED(g_xaM->SetEffectChain(&ch))) {
                ThLimiterParams lp = { 4, 1000 };
                g_xaM->SetEffectParameters(0, &lp, sizeof(lp));
                ok = true;
            }
            fx->Release();
        }
        Log("sound: the master limiter %s", ok ? "on" : "failed (thunder may clip)");
    }
    Log("sound: XAudio2 2.9 on, %u channels (mask %#x, LFE %d), %u Hz", g_xaCh, (unsigned)g_xaMask, g_xaLfe, vd.InputSampleRate);
    ThLoadClips();
    return true;
}
// (silent while another window is in front: the game's own sound stops then too); once a frame
static void SndFront()
{
    if (!g_xaM) return;
    DWORD fpid = 0; HWND fw = GetForegroundWindow();
    if (fw) GetWindowThreadProcessId(fw, &fpid);
    bool fg = fpid == GetCurrentProcessId();
    static int was = -1;
    if (was != (int)fg) { if (was >= 0) Log("sound: %s", fg ? "the game in front again: sound on" : "another window in front: thunder and rain muted"); was = fg; }
    g_xaM->SetVolume(fg ? 1.0f : 0.0f);
}
static int g_thId;
static char g_thLastMsg[160];
static double g_thLastMsgT;
// the clip's own level (dB of full scale) in its first second from frame 'at': quiet = a part that is hardly heard
static float ThClipDb(const short* pcm, int len, int sr, int at)
{
    int e = at + sr; e = e > len ? len : e;
    double s = 0; int n = 0;
    for (int i = at < 0 ? 0 : at; i < e; ++i) { s += (double)pcm[i] * pcm[i]; ++n; }
    return n ? 10.0f * log10f((float)(s / n) / (32768.0f * 32768.0f) + 1e-12f) : -120.0f;
}
static void ThNote(const char* fmt, ...)
{
    va_list a; va_start(a, fmt); _vsnprintf(g_thLastMsg, sizeof(g_thLastMsg) - 1, fmt, a); va_end(a);
    g_thLastMsg[sizeof(g_thLastMsg) - 1] = 0; g_thLastMsgT = NowS();
    Log("%s", g_thLastMsg);
}

static void ThFree(ThSlot& s)
{
    for (int k = 0; k < 2; ++k) if (s.v[k]) { s.v[k]->DestroyVoice(); s.v[k] = 0; }
    memset(&s, 0, sizeof(s));
}

// lightning.inc, at a strike: the channel (world points), the strength; inCloud: no ground strike
static void ThunderQueue(const ThPt* pts, int n, float gain, bool inCloud)
{
    if (g_p[629].v <= 0 || n < 2 || !g_camKnown || !ThInit() || !g_thClipN) {
        Log("thunder: none for this strike (%s)", g_p[629].v <= 0 ? "volume 0" : n < 2 ? "no channel" : !g_camKnown ? "camera unknown" : !g_xaM ? "no XAudio2" : "no recordings");
        return;
    }
    // a free slot, else the one that began longest ago (dev.353: not a waiting one first)
    int at = -1; double old = 1e30;
    for (int i = 0; i < kThMax && at < 0; ++i) if (!g_th[i].used) at = i;
    if (at < 0) {
        for (int i = 0; i < kThMax; ++i) if (g_th[i].started[0] && g_th[i].t0 < old) { old = g_th[i].t0; at = i; }
        if (at < 0) for (int i = 0; i < kThMax; ++i) if (g_th[i].t0 < old) { old = g_th[i].t0; at = i; }
    }
    if (g_th[at].used) ThNote("thunder #%d: dropped (all %d slots busy: the oldest makes room)", g_th[at].id, kThMax);
    ThFree(g_th[at]);
    ThSlot& s = g_th[at];
    float cam[3] = { g_cam[3][0], g_cam[3][1], g_cam[3][2] };
    unsigned rs = (unsigned)(NowS() * 1000.0) ^ (unsigned)n * 7919u;
    // the channel's nearest point (the clap) and its cloud part (the rumble)
    float best = 1e30f, nearP[3] = {}, cloudP[3] = {}, cw = 0, topY = -1e30f;
    for (int i = 0; i < n; ++i) if (pts[i].p[1] > topY) topY = pts[i].p[1];
    for (int i = 0; i < n; ++i) {
        if (pts[i].w <= 0) continue;
        float r[3] = { pts[i].p[0] - cam[0], pts[i].p[1] - cam[1], pts[i].p[2] - cam[2] };
        float d = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
        if (d < best) { best = d; for (int q = 0; q < 3; ++q) nearP[q] = pts[i].p[q]; }
        if (pts[i].p[1] > topY - 400) { for (int q = 0; q < 3; ++q) cloudP[q] += pts[i].p[q]; cw += 1; }
    }
    if (cw > 0) for (int q = 0; q < 3; ++q) cloudP[q] /= cw; else for (int q = 0; q < 3; ++q) cloudP[q] = nearP[q];
    float dC = sqrtf((cloudP[0] - cam[0]) * (cloudP[0] - cam[0]) + (cloudP[1] - cam[1]) * (cloudP[1] - cam[1]) + (cloudP[2] - cam[2]) * (cloudP[2] - cam[2]));
    float km = best / 1000.0f, spk = g_p[630].v;   // (seconds a km)
    float jit = (ThRand(rs) - 0.5f) * 0.8f;   // (the kinds' borders blurred)
    int kind = km + jit < 1.5f ? 0 : km + jit < 5.0f ? 1 : 2;
    if (inCloud && kind == 0) kind = 1;
    int c0 = ThPick(kind, rs);
    if (c0 < 0) return;
    {   // the rare one
        static double lastRare = -1e9;
        int r = -1;
        for (int i = 0; i < g_thClipN; ++i) if (g_thClip[i].kind == 3) { r = i; break; }
        if (r >= 0 && kind == 0 && km < 1.2f && NowS() - lastRare > 120 && ThRand(rs) < 0.125f) { c0 = r; kind = 3; lastRare = NowS(); }
    }
    float lvl = 1.0f / (1 + 0.15f * fmaxf(0.0f, km - 0.4f)) * gain;   // (dev.357: was 0.25 a km: far ones lost in the rain)   // (dev.353: was 0.9 / (1 + 0.45 ..): mid ones too quiet)
    s.used = true; s.t0 = NowS(); s.lead = km * spk; s.id = ++g_thId; s.km = km; s.clip[0] = c0; s.clip[1] = -1;
    // the clap
    ThPart& a = s.part[0];
    a.pcm = g_thClip[c0].pcm; a.len = g_thClip[c0].len; a.sr = g_thClip[c0].sr;
    for (int q = 0; q < 3; ++q) a.pos[q] = nearP[q];
    a.ratio = kind == 3 ? 1.0f : (1.03f - 0.01f * fminf(km, 7.0f)) * (0.97f + 0.06f * ThRand(rs));   // (dev.358: was 1.1 - 0.035 km, x0.96-1.04)
    a.cutoff = fminf(16000.0f, 15000.0f / (1 + km * 0.5f) + 1000);
    if (kind == 2) a.cutoff = fmaxf(a.cutoff, 11000.0f - 300.0f * fminf(km, 15.0f));   // (dev.359: the far recordings sound far already: was 3-4 kHz, the user: all bass, no highs)
    if (kind == 2) a.ratio = fmaxf(a.ratio, 0.99f);   // (dev.355: was 9000 / (1 + 0.8 km) + 600: 3-5 kHz at 1-3 km, dull)
    a.vol = lvl; a.delay = 0; a.lfe = kind == 2 ? 0.2f : 0.45f;   // (dev.359: less of the far ones to the sub)
    // the rumble from the cloud (near and mid ones): a far recording, its own way, later by the extra distance
    int c1 = -1;
    if (kind == 0) {   // (dev.358: near ones only: the new recordings roll by themselves)
        c1 = ThPick(2, rs);
        if (c1 >= 0 && c1 != c0) {
            ThPart& b = s.part[1];
            b.pcm = g_thClip[c1].pcm; b.len = g_thClip[c1].len; b.sr = g_thClip[c1].sr;
            for (int q = 0; q < 3; ++q) b.pos[q] = cloudP[q];
            b.ratio = 0.88f + 0.12f * ThRand(rs);
            b.cutoff = 4000.0f / (1 + dC / 1000.0f * 0.3f) + 500;   // (dev.355: was 2500 / (1 + 0.5 km) + 300)
            b.vol = lvl * 0.35f; b.lfe = 0.3f;
            b.delay = fmaxf(0.0f, (dC - best) / 1000.0f * spk) * 0.6f + 0.3f + 0.5f * ThRand(rs);
            s.clip[1] = c1;
        } else c1 = -1;
    }
    Log("thunder #%d: %s (%s, %.1f km, in %.1f s, x%.2f pitch %.2f)%s%s", s.id, g_thClip[c0].name, kind == 0 ? "near" : kind == 1 ? "mid" : kind == 2 ? "far" : "RARE", km, s.lead, lvl, a.ratio,
        c1 >= 0 ? " + the cloud's " : "", c1 >= 0 ? g_thClip[c1].name : "");
}

// the listener (the camera now) in its own frame (front +z, up +y, right +x: whatever hand the world is)
static void ThFrame(float* R, float* U, float* F)
{
    float r0[3], r1[3], t0[3], t1[3];
    CamRay(0.5f, 0.5f, F); CamRay(0.0f, 0.5f, r0); CamRay(1.0f, 0.5f, r1); CamRay(0.5f, 0.0f, t0); CamRay(0.5f, 1.0f, t1);
    float lr = 0, lu = 0;
    for (int j = 0; j < 3; ++j) { R[j] = r1[j] - r0[j]; U[j] = t0[j] - t1[j]; lr += R[j] * R[j]; lu += U[j] * U[j]; }
    lr = sqrtf(lr) + 1e-9f; lu = sqrtf(lu) + 1e-9f;
    for (int j = 0; j < 3; ++j) { R[j] /= lr; U[j] /= lu; }
}
static float g_thMtxSum[kThMax][2];   // (dev.354: the speakers' share at the last placing, for the log)
static void ThPlace(ThSlot& s, float vol)
{
    float R[3], U[3], f[3];
    ThFrame(R, U, f);
    X3DAUDIO_LISTENER L = {};
    L.OrientFront.z = 1; L.OrientTop.y = 1;
    for (int k = 0; k < 2; ++k) {
        if (!s.v[k]) continue;
        const float* p = s.part[k].pos;
        float rel[3] = { p[0] - g_cam[3][0], p[1] - g_cam[3][1], p[2] - g_cam[3][2] };
        X3DAUDIO_EMITTER E = {};
        E.OrientFront.z = 1; E.OrientTop.y = 1;
        E.Position.x = rel[0] * R[0] + rel[1] * R[1] + rel[2] * R[2];
        E.Position.y = rel[0] * U[0] + rel[1] * U[1] + rel[2] * U[2];
        E.Position.z = rel[0] * f[0] + rel[1] * f[1] + rel[2] * f[2];
        E.ChannelCount = 1;
        E.CurveDistanceScaler = 1e7f;   // (no attenuation here: the level is made by distance already)
        E.DopplerScaler = 0;
        FLOAT32 mtx[8] = {};
        X3DAUDIO_DSP_SETTINGS D = {};
        D.SrcChannelCount = 1; D.DstChannelCount = g_xaCh; D.pMatrixCoefficients = mtx;
        g_x3Calc(g_x3d, &L, &E, X3DAUDIO_CALCULATE_MATRIX, &D);
        if (g_xaLfe >= 0 && g_xaLfe < (int)g_xaCh) mtx[g_xaLfe] = s.part[k].lfe;   // (the lows to the sub too; dev.359: by kind)
        s.v[k]->SetOutputMatrix(g_xaM, 1, g_xaCh, mtx);
        float sm = 0; for (UINT32 c = 0; c < g_xaCh; ++c) if ((int)c != g_xaLfe) sm += mtx[c] * mtx[c];
        g_thMtxSum[&s - g_th][k] = sqrtf(sm);
        s.v[k]->SetVolume(vol * s.part[k].vol * kThGain);
    }
}

// dev.356 (the user: let me hear every variant): ThunderTestClip (632) a recording's number (in the order of the log's
// list: near, mid, far), ThunderTestPlay (633) plays it as it is (no distance filter, pitch 1, in front, the thunder
// volume) and steps to the next one; the menu's status line names it.
static IXAudio2SourceVoice* g_thTestV;
static int g_thTestLast = -1;
static double g_thTestT = -1e9;
static void ThTestTick()
{
    if (g_p[633].v <= 0.5f) return;
    g_p[633].v = 0;
    if (!ThInit() || !g_thClipN) { Log("thunder test: no sound or no recordings"); return; }
    if (g_thTestV) { g_thTestV->DestroyVoice(); g_thTestV = 0; }
    int i = (int)(g_p[632].v + 0.5f);
    if (i < 0 || i >= g_thClipN) i = 0;
    const ThClip& c = g_thClip[i];
    WAVEFORMATEX wf = {};
    wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 1; wf.nSamplesPerSec = c.sr; wf.wBitsPerSample = 16;
    wf.nBlockAlign = 2; wf.nAvgBytesPerSec = c.sr * 2;
    if (FAILED(g_xa->CreateSourceVoice(&g_thTestV, &wf, 0, 2.0f, 0, 0, 0))) { g_thTestV = 0; Log("thunder test: a voice failed"); return; }
    XAUDIO2_BUFFER b = {};
    b.Flags = XAUDIO2_END_OF_STREAM; b.AudioBytes = c.len * 2; b.pAudioData = (const BYTE*)c.pcm;
    g_thTestV->SubmitSourceBuffer(&b);
    float mtx[8] = {};
    int fl = 0, fr = g_xaCh > 1 ? 1 : 0, fc = -1, k = 0;
    for (DWORD bit = 1; bit; bit <<= 1) if (g_xaMask & bit) { if (bit == SPEAKER_FRONT_CENTER) fc = k; ++k; }
    mtx[fl] = 0.6f; mtx[fr] = 0.6f;
    if (fc >= 0 && fc < (int)g_xaCh) mtx[fc] = 0.6f;
    if (g_xaLfe >= 0 && g_xaLfe < (int)g_xaCh) mtx[g_xaLfe] = 0.45f;
    g_thTestV->SetOutputMatrix(g_xaM, 1, g_xaCh, mtx);
    g_thTestV->SetVolume((g_p[629].v > 0 ? g_p[629].v : 1.0f) * kThGain);
    g_thTestV->Start(0, XAUDIO2_COMMIT_NOW);
    g_thTestLast = i; g_thTestT = NowS();
    ThNote("thunder test: %d of %d: %s, %.1f s, its loudest second %.0f dB", i + 1, g_thClipN, c.name, c.len / (float)c.sr,
           [&]() { float m = -120; for (int a = 0; a < c.len; a += c.sr / 4) { float d = ThClipDb(c.pcm, c.len, c.sr, a); if (d > m) m = d; } return m; }());
    g_p[632].v = (float)((i + 1) % g_thClipN);
}

// once a frame (LightningTick): start each part when its sound arrives, follow the camera, free the ended
static void ThunderTick(bool on)
{
    ThTestTick();
    if (!g_xaM) return;
    SndFront();
    float vol = g_p[629].v;
    double now = NowS();
    for (int i = 0; i < kThMax; ++i) {
        ThSlot& s = g_th[i];
        if (!s.used) continue;
        if (!on || vol <= 0 || !g_camKnown) {
            ThNote("thunder #%d: dropped (%s)", s.id, !on ? "lightning off or the effects off (Y)" : vol <= 0 ? "volume 0" : "camera unknown");
            ThFree(s); continue;
        }
        bool live = false, placed = false;
        for (int k = 0; k < 2; ++k) {
            ThPart& P = s.part[k];
            if (!P.pcm || P.len <= 0) continue;
            if (!s.started[k]) {
                double since = now - s.t0 - s.lead - P.delay;
                if (since < 0) { live = true; continue; }
                s.started[k] = true;
                int skip = (int)(since * P.sr * P.ratio);
                if (skip >= P.len - P.sr / 4) {   // (too late: that part left out)
                    ThNote("thunder #%d %s: left out: %.1f s late (the clip %.1f s)", s.id, k ? "rumble" : "clap", since, P.len / (float)P.sr / P.ratio);
                    continue;
                }
                WAVEFORMATEX wf = {};
                wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 1; wf.nSamplesPerSec = P.sr; wf.wBitsPerSample = 16;
                wf.nBlockAlign = 2; wf.nAvgBytesPerSec = P.sr * 2;
                if (FAILED(g_xa->CreateSourceVoice(&s.v[k], &wf, XAUDIO2_VOICE_USEFILTER, 2.0f, 0, 0, 0))) { s.v[k] = 0; Log("thunder: a voice failed"); continue; }
                XAUDIO2_BUFFER b = {};
                b.Flags = XAUDIO2_END_OF_STREAM; b.AudioBytes = P.len * 2; b.pAudioData = (const BYTE*)P.pcm;
                b.PlayBegin = skip > 0 ? skip : 0;
                if (FAILED(s.v[k]->SubmitSourceBuffer(&b))) { s.v[k]->DestroyVoice(); s.v[k] = 0; continue; }
                s.v[k]->SetFrequencyRatio(P.ratio);
                XAUDIO2_FILTER_PARAMETERS fp = { LowPassFilter, fminf(1.0f, 2 * sinf(3.1415927f * P.cutoff / (g_xaRate ? g_xaRate : 48000))), 1.0f };
                s.v[k]->SetFilterParameters(&fp);
                ThPlace(s, vol); placed = true;
                s.v[k]->Start(0, XAUDIO2_COMMIT_NOW);
                live = true;
                {
                    int from = skip > 0 ? skip : 0;
                    float own = ThClipDb(P.pcm, P.len, P.sr, from);
                    float out = vol * P.vol * kThGain * g_thMtxSum[i][k], heard = own + 20 * log10f(out + 1e-6f);
                    ThNote("thunder #%d %s: %s started at %.2f s of it, its first second %.0f dB, x%.2f x3.5 (speakers %.2f) -> %.0f dB, lowpass %.0f Hz, %.1f s long%s",
                           s.id, k ? "rumble" : "clap", g_thClip[s.clip[k] >= 0 ? s.clip[k] : 0].name, from / (float)P.sr, own, vol * P.vol, g_thMtxSum[i][k],
                           heard, P.cutoff, (P.len - from) / (float)P.sr / P.ratio, heard < -40 ? "  <- QUIET" : "");
                }
                continue;
            }
            if (!s.v[k]) continue;
            XAUDIO2_VOICE_STATE vs;
            s.v[k]->GetState(&vs, XAUDIO2_VOICE_NOSAMPLESPLAYED);
            if (vs.BuffersQueued > 0) live = true;
        }
        if (!live) { Log("thunder #%d: ended (%.1f s after the flash)", s.id, now - s.t0); ThFree(s); continue; }
        if (!placed) ThPlace(s, vol);
    }
}
// dev.354: the menu's status line: the strikes now
static void ThStatus(char* o, int n)
{
    int w = _snprintf(o, n - 1, "thunder: volume %.2f, delay %.1f s/km, %s, %d recordings", g_p[629].v, g_p[630].v,
                      !g_xaM ? (g_xaTried ? "NO SOUND DEVICE" : "sound not started yet") : "sound on", g_thClipN);
    if (w < 0) w = n - 1;
    double now = NowS();
    for (int i = 0; i < kThMax && w < n - 60; ++i) {
        const ThSlot& s = g_th[i];
        if (!s.used) continue;
        const char* st = !s.started[0] ? "waiting" : s.v[0] || s.v[1] ? "playing" : s.part[1].pcm && !s.started[1] ? "rumble waiting" : "silent";
        int r = _snprintf(o + w, n - 1 - w, "   #%d %s %.1f km %s", s.id, g_thClip[s.clip[0]].name, s.km, st);
        w = r < 0 ? n - 1 : w + r;
        if (!s.started[0] && w < n - 20) { r = _snprintf(o + w, n - 1 - w, " %.1f s", s.t0 + s.lead - now); w = r < 0 ? n - 1 : w + r; }
    }
    if (g_thTestLast >= 0 && now - g_thTestT < 60 && w < n - 40) {
        int r = _snprintf(o + w, n - 1 - w, "   | test: %s played, next %d of %d: %s", g_thClip[g_thTestLast].name, (int)(g_p[632].v + 0.5f) + 1, g_thClipN,
                          g_thClip[(int)(g_p[632].v + 0.5f) % (g_thClipN ? g_thClipN : 1)].name);
        w = r < 0 ? n - 1 : w + r;
    }
    if (g_thLastMsg[0] && now - g_thLastMsgT < 20 && w < n - 30) _snprintf(o + w, n - 1 - w, "   | last: %s", g_thLastMsg + 9);
    o[n - 1] = 0;
}
