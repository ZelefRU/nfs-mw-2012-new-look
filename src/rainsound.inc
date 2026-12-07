// ---------------------------------------------------------------- 2.2.0-dev.353: the rain's sound (the user: the game has none)
// Through thunder.inc's XAudio2. RainSound (631): the volume (0 off). Only while the world is drawn (dev.355).
// dev.360 (the user: while driving it never changes, plainly laid on top): the recordings steered, nothing made up:
// speed, the wind's gusts, a slow random breath, a roof over the camera (rain.inc RainSndProbe: the rain map).
// dev.361: the user's own chosen recordings (tools/rain_prep2.py: scripts\NewLook_rain\rain_<kind>_NN.wav, 16-bit
// MONO seamless loops <= 30 s), eight layers:
//   light, medium, heavy  the open rain by its strength (crossfading), louder / brighter / more of the heavy with speed
//   amb                   the town's rain around, under everything (also heard, muffled, from a tunnel)
//   after                 drops after the rain: the rain gone, the ground still wet
//   tunnel                rain heard from a tunnel / under a bridge (by the roof over the camera)
//   tyres                 the wet road under the car: by speed (pitch 0.75 -> 1.15) and how wet the road is
//   carroof               on the car's roof / glass: the camera on the player's car (hood / bumper / inside)
// dev.363 (the user: "Rain on roofs" and "Rain against window" only from the car): both moved to carroof; medium plays
// the heavy files when it has none of its own; RainRoofAround (635) 1: the car-roof layer all round too (as before);
// RainLayer* (636-643): each layer's own volume (0 = off) to try in the game.
// Each layer on 4 mono voices (front L/R, rear L/R), each from another point of its loops (another file when the
// layer has more): wide without stereo files, half the memory (NFS13 is 32-bit). The rear ones on the front when
// there are no rear speakers.
enum { RN_LIGHT, RN_MEDIUM, RN_HEAVY, RN_AMB, RN_AFTER, RN_TUNNEL, RN_TYRES, RN_CARROOF, RN_N };
static const char* kRnPrefix[RN_N] = { "rain_light_", "rain_medium_", "rain_heavy_", "rain_amb_", "rain_after_", "rain_tunnel_", "rain_tyres_", "rain_carroof_" };
static const char* kRnName[RN_N] = { "light", "medium", "heavy", "amb", "after", "tunnel", "tyres", "carroof" };
static const int kRnClipMax = 24;
static ThClip g_rnClip[kRnClipMax];
static int g_rnClipN;
static bool g_rnLoaded;
static IXAudio2SourceVoice* g_rnV[RN_N][4];   // [layer][front L, front R, rear L, rear R]
static bool g_rnPlay[RN_N];
static float g_rnLvl[RN_N];
static float g_rnCov, g_rnSpd, g_rnCar, g_rnBr[RN_N], g_rnBrTo[RN_N], g_rnBrT[RN_N];   // (the roof, the speed, the camera on the car, the breath)

// a speaker's place among the device's channels (-1: none)
static int SndSpk(DWORD bit)
{
    if (!(g_xaMask & bit)) return -1;
    int k = 0;
    for (DWORD b = 1; b < bit; b <<= 1) if (g_xaMask & b) ++k;
    return k < (int)g_xaCh ? k : -1;
}
static void RnStart(int layer)
{
    int idx[kRnClipMax], n = 0;
    for (int i = 0; i < g_rnClipN; ++i) if (g_rnClip[i].kind == layer) idx[n++] = i;
    if (!n && layer == RN_MEDIUM) for (int i = 0; i < g_rnClipN; ++i) if (g_rnClip[i].kind == RN_HEAVY) idx[n++] = i;   // (dev.363)
    if (!n) return;
    int sp[4] = { SndSpk(SPEAKER_FRONT_LEFT), SndSpk(SPEAKER_FRONT_RIGHT), SndSpk(SPEAKER_SIDE_LEFT), SndSpk(SPEAKER_SIDE_RIGHT) };
    if (sp[2] < 0 || sp[3] < 0) { sp[2] = SndSpk(SPEAKER_BACK_LEFT); sp[3] = SndSpk(SPEAKER_BACK_RIGHT); }
    if (sp[0] < 0 || sp[1] < 0) { sp[0] = 0; sp[1] = g_xaCh > 1 ? 1 : 0; }
    bool rear = sp[2] >= 0 && sp[3] >= 0;
    unsigned rs = (unsigned)(NowS() * 977.0) ^ (layer * 7919u);
    for (int i = n - 1; i > 0; --i) { int j = (int)(ThRand(rs) * (i + 1)) % (i + 1); int t = idx[i]; idx[i] = idx[j]; idx[j] = t; }   // (dev.363: 4 of them, at random)
    for (int s = 0; s < 4; ++s) {
        const ThClip& c = g_rnClip[idx[s % n]];
        WAVEFORMATEX wf = {};
        wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 1; wf.nSamplesPerSec = c.sr; wf.wBitsPerSample = 16;
        wf.nBlockAlign = 2; wf.nAvgBytesPerSec = c.sr * 2;
        IXAudio2SourceVoice* v = 0;
        if (FAILED(g_xa->CreateSourceVoice(&v, &wf, XAUDIO2_VOICE_USEFILTER, 2.0f, 0, 0, 0))) { Log("rain sound: a voice failed"); continue; }
        XAUDIO2_BUFFER b = {};
        b.AudioBytes = c.len * 2; b.pAudioData = (const BYTE*)c.pcm;
        b.LoopCount = XAUDIO2_LOOP_INFINITE;
        b.PlayBegin = (UINT32)(((s / (float)4) + 0.25f * ThRand(rs)) * (c.len - 1)) % (UINT32)c.len;   // (each voice elsewhere in it)
        if (FAILED(v->SubmitSourceBuffer(&b))) { v->DestroyVoice(); continue; }
        float mtx[8] = {};
        int o = s < 2 || rear ? sp[s] : sp[s - 2];
        mtx[o] = s < 2 || rear ? 1.0f : 0.6f;
        v->SetOutputMatrix(g_xaM, 1, g_xaCh, mtx);
        v->SetVolume(0);
        v->Start(0, XAUDIO2_COMMIT_NOW);
        g_rnV[layer][s] = v;
    }
    g_rnPlay[layer] = true;
}
static float RnSmooth(float x) { x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
// dev.364: cars passing by on the wet road (the user's recordings scripts\NewLook_rain\rain_pass_NN.wav: one-shots, mono):
// a traffic car (carlights.inc g_car, not the player's) heading past the camera within 9 m at 8+ m/s (relative) gets
// one, started so its loudest part comes at the nearest point; it follows the car round you (X3DAudio, as the thunder);
// the level by how near it passes, the pitch by the speed; by the road's wetness (rain or wet ground). Up to 6 at once,
// a car once in 6 s. RainLayerPass (644): its volume.
static const int kPbClipMax = 12, kPbMax = 6;
static ThClip g_pbClip[kPbClipMax];
static float g_pbPeak[kPbClipMax];
static int g_pbClipN = -1, g_pbNext;
struct PbVoice { IXAudio2SourceVoice* v; int car; float gain; double t0; int logged, clip; };   // (dev.368: car -1 = the test, 6 m in front; t0 / logged: the debug)
static PbVoice g_pb[kPbMax];
static float g_pbDuck;   // (dev.369: 0..1, a pass near: the rain's layers dip under it)
static double g_pbCool[kCars];
static int g_pbCount;
static char g_pbDbg[200];   // (dev.365: the user heard none: the nearest car and why it gets none)
// dev.370: OFF (the user: "works crooked, drop it fully"): no longer called, its menu rows (644, 645) gone, the clips
// moved out of scripts\NewLook_rain (to _NFSLight/rain_pass_removed_dev370). Kept here only as a record.
static void PassByTick(float wetRoad, float vol)
{
    if (g_pbClipN < 0) {
        g_pbClipN = ThLoadDir("NewLook_rain", "rain_pass_", 0, 1, g_pbClip, 0, kPbClipMax);
        for (int i = 0; i < g_pbClipN; ++i) {   // (each one's loudest 0.1 s)
            const ThClip& c = g_pbClip[i];
            int b = c.sr / 10, best = 0; double bm = -1;
            for (int s = 0; s + b <= c.len; s += b) { double e = 0; for (int j = 0; j < b; ++j) e += (double)c.pcm[s + j] * c.pcm[s + j]; if (e > bm) { bm = e; best = s; } }
            g_pbPeak[i] = (best + b * 0.5f) / c.sr;
        }
        Log("rain sound: %d passing-car recordings", g_pbClipN);
    }
    float gain = vol * wetRoad;
    float duck = 0;
    // the playing ones: follow their car, end
    float R[3], U[3], F[3];
    ThFrame(R, U, F);
    X3DAUDIO_LISTENER L = {}; L.OrientFront.z = 1; L.OrientTop.y = 1;
    double now = NowS();
    for (int k = 0; k < kPbMax; ++k) {
        PbVoice& P = g_pb[k];
        if (!P.v) continue;
        XAUDIO2_VOICE_STATE vs; P.v->GetState(&vs, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        if (!vs.BuffersQueued) { P.v->DestroyVoice(); P.v = 0; continue; }
        float rel[3];
        if (P.car >= 0) {
            const Car& C = g_car[P.car];
            float dt = (float)(now - C.t); dt = dt > 1.5f ? 1.5f : dt < 0 ? 0 : dt;
            rel[0] = C.p[0] + C.v[0] * dt - g_cam[3][0]; rel[1] = C.p[1] + C.v[1] * dt + 0.4f - g_cam[3][1]; rel[2] = C.p[2] + C.v[2] * dt - g_cam[3][2];
            if (!(rel[0] == rel[0]) || !(rel[2] == rel[2])) rel[0] = rel[1] = rel[2] = 5;
        } else for (int j = 0; j < 3; ++j) rel[j] = F[j] * 6;
        X3DAUDIO_EMITTER E = {}; E.OrientFront.z = 1; E.OrientTop.y = 1; E.ChannelCount = 1; E.CurveDistanceScaler = 1e7f;
        E.Position.x = rel[0] * R[0] + rel[1] * R[1] + rel[2] * R[2];
        E.Position.y = rel[0] * U[0] + rel[1] * U[1] + rel[2] * U[2];
        E.Position.z = rel[0] * F[0] + rel[1] * F[1] + rel[2] * F[2];
        FLOAT32 mtx[8] = {};
        X3DAUDIO_DSP_SETTINGS D = {}; D.SrcChannelCount = 1; D.DstChannelCount = g_xaCh; D.pMatrixCoefficients = mtx;
        g_x3Calc(g_x3d, &L, &E, X3DAUDIO_CALCULATE_MATRIX, &D);
        if (g_xaLfe >= 0 && g_xaLfe < (int)g_xaCh) mtx[g_xaLfe] = 0.2f;
        P.v->SetOutputMatrix(g_xaM, 1, g_xaCh, mtx);
        float vv = P.car >= 0 ? P.gain * gain : P.gain;
        { float dd = sqrtf(rel[0] * rel[0] + rel[2] * rel[2]); float cl = 1 - (dd - 6) / 24; cl = cl < 0 ? 0 : cl > 1 ? 1 : cl; duck = fmaxf(duck, cl * fminf(1.0f, vv)); }
        P.v->SetVolume(vv);
        if (P.logged < 2 && now - P.t0 > (P.logged ? 1.0 : 0.0)) {   // (dev.368: what it really does: now and a second in)
            XAUDIO2_VOICE_STATE s2; P.v->GetState(&s2, 0);
            float ms = 0; for (UINT32 c = 0; c < g_xaCh; ++c) ms += mtx[c] * mtx[c];
            float mv = 0; g_xaM->GetVolume(&mv);
            Log("rain sound: pass %s %s: volume %.2f (gain %.2f x rain volume and road %.2f), speakers %.2f, %.0f m off, played %llu samples, master %.2f",
                P.car >= 0 ? "of a car" : "TEST", g_pbClip[P.clip].name, vv, P.gain, gain, sqrtf(ms), sqrtf(rel[0] * rel[0] + rel[2] * rel[2]), (unsigned long long)s2.SamplesPlayed, mv);
            ++P.logged;
        }
    }
    g_pbDuck = duck;
    if (g_p[645].v > 0.5f && g_pbClipN > 0) {   // (dev.368: the test: the next one, 6 m in front, at RainSound x RainLayerPass)
        g_p[645].v = 0;
        int k = 0;
        while (k < kPbMax && g_pb[k].v) ++k;
        if (k < kPbMax) {
            int ci = g_pbNext++ % g_pbClipN;
            const ThClip& cl = g_pbClip[ci];
            WAVEFORMATEX wf = {};
            wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 1; wf.nSamplesPerSec = cl.sr; wf.wBitsPerSample = 16;
            wf.nBlockAlign = 2; wf.nAvgBytesPerSec = cl.sr * 2;
            IXAudio2SourceVoice* v = 0;
            if (SUCCEEDED(g_xa->CreateSourceVoice(&v, &wf, 0, 2.0f, 0, 0, 0))) {
                XAUDIO2_BUFFER b = {};
                b.Flags = XAUDIO2_END_OF_STREAM; b.AudioBytes = cl.len * 2; b.pAudioData = (const BYTE*)cl.pcm;
                if (SUCCEEDED(v->SubmitSourceBuffer(&b))) {
                    v->SetVolume(0); v->Start(0, XAUDIO2_COMMIT_NOW);
                    g_pb[k].v = v; g_pb[k].car = -1; g_pb[k].gain = vol > 0 ? vol : 1.0f; g_pb[k].t0 = now; g_pb[k].logged = 0; g_pb[k].clip = ci;
                    Log("rain sound: pass TEST: %s (%d of %d), loudest at %.1f s", cl.name, ci + 1, g_pbClipN, g_pbPeak[ci]);
                } else v->DestroyVoice();
            }
        }
    }
    // new ones (dev.365: the nearest car's numbers kept for the SOUND window / the log)
    int nRec = 0, nOld = 0, nPl = 0; float nd = 1e9, nv = 0, nts = 0, nmiss = 0; const char* why = "no traffic car seen in the last second";
    bool pk = g_playerSeen && g_frame + 1 - g_playerSeen < 30;
    for (int c = 0; c < g_carN; ++c) {
        const Car& C = g_car[c];
        float dt = (float)(now - C.t);
        if (C.age < 2 || dt > 1.0f || dt < -0.5f) { ++nOld; continue; }
        float p[3] = { C.p[0] + C.v[0] * dt, C.p[1] + C.v[1] * dt, C.p[2] + C.v[2] * dt };
        if (pk) { float a = p[0] - g_playerMat[12], b = p[2] - g_playerMat[14]; if (a * a + b * b < 4.0f * 4.0f) { ++nPl; continue; } }   // (the player's own)
        ++nRec;
        float r[3] = { p[0] - g_cam[3][0], p[1] - g_cam[3][1], p[2] - g_cam[3][2] };
        float vr[3] = { C.v[0] - g_camVel[0], 0, C.v[2] - g_camVel[2] };
        float v2 = vr[0] * vr[0] + vr[2] * vr[2];
        float ts = v2 > 1e-4f ? -(r[0] * vr[0] + r[2] * vr[2]) / v2 : 0;
        float m[2] = { r[0] + vr[0] * ts, r[2] + vr[2] * ts };
        float miss = sqrtf(m[0] * m[0] + m[1] * m[1]);
        float d = sqrtf(r[0] * r[0] + r[2] * r[2]);
        int ci = g_pbClipN > 0 ? g_pbNext % g_pbClipN : 0;
        const char* w = gain <= 0.01f ? "the road dry / volume 0" : g_pbClipN <= 0 ? "no recordings" : now < g_pbCool[c] ? "had one lately" : v2 < 64 ? "too slow (relative)" :
                        ts <= 0 ? "going away" : ts > g_pbPeak[ci] ? "not yet" : miss > 9 ? "passes too far" : fabsf(r[1]) > 8 ? "too high / low" : 0;
        if (d < nd) { nd = d; nv = sqrtf(v2) * 3.6f; nts = ts; nmiss = miss; why = w ? w : "starting"; }
        if (w) continue;
        int k = 0;
        while (k < kPbMax && g_pb[k].v) ++k;
        if (k == kPbMax) return;
        const ThClip& cl = g_pbClip[ci];
        WAVEFORMATEX wf = {};
        wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 1; wf.nSamplesPerSec = cl.sr; wf.wBitsPerSample = 16;
        wf.nBlockAlign = 2; wf.nAvgBytesPerSec = cl.sr * 2;
        float ratio = 0.8f + 0.4f * fminf(1.0f, sqrtf(v2) / 40.0f);
        int skip = (int)((g_pbPeak[ci] - ts * ratio) * cl.sr);
        skip = skip < 0 ? 0 : skip >= cl.len ? cl.len - 1 : skip;
        IXAudio2SourceVoice* v = 0;
        if (FAILED(g_xa->CreateSourceVoice(&v, &wf, 0, 2.0f, 0, 0, 0))) return;
        XAUDIO2_BUFFER b = {};
        b.Flags = XAUDIO2_END_OF_STREAM; b.AudioBytes = cl.len * 2; b.pAudioData = (const BYTE*)cl.pcm; b.PlayBegin = skip;
        if (FAILED(v->SubmitSourceBuffer(&b))) { v->DestroyVoice(); return; }
        v->SetFrequencyRatio(ratio);
        v->SetVolume(0);
        v->Start(0, XAUDIO2_COMMIT_NOW);
        g_pb[k].t0 = now; g_pb[k].logged = 0; g_pb[k].clip = ci;
        g_pb[k].v = v; g_pb[k].car = c; g_pb[k].gain = 1.5f / (1 + fmaxf(0.0f, miss - 4) / 6);   // (dev.369: x5 at the call: 0.2 rain volume -> 1.5 at 4 m; was 3.0 x 0.2: played, not heard)   // (dev.367: was 0.9 / (1 + (miss - 3) / 5): fired 50 times, heard none: one voice against the rain's 4 a layer)
        g_pbCool[c] = now + 6;
        ++g_pbNext; ++g_pbCount;
        if (g_pbCount <= 30 || g_pbCount % 50 == 0) Log("rain sound: a car passes (#%d): %s, %.1f m off at %.0f km/h, in %.1f s", g_pbCount, cl.name, miss, sqrtf(v2) * 3.6f, ts);
    }
    if (nd < 1e8f) _snprintf(g_pbDbg, sizeof(g_pbDbg) - 1, "traffic: %d seen now (%d older, %d the player's); the nearest %.0f m, %.0f km/h relative, nearest point in %.1f s at %.1f m: %s",
                             nRec, nOld, nPl, nd, nv, nts, nmiss, why);
    else _snprintf(g_pbDbg, sizeof(g_pbDbg) - 1, "traffic: none seen now (%d followed, %d older, %d the player's): %s", g_carN, nOld, nPl, why);
    g_pbDbg[sizeof(g_pbDbg) - 1] = 0;
    static double lastLog;
    if (gain > 0.01f && now - lastLog > 10) { lastLog = now; Log("rain sound: passing cars: %s", g_pbDbg); }
}
// once a frame (WeatherTick): rain the weather's rain now (<= 0: none), gust its wind's gust factor (1 = calm), wet the
// ground's wetness
static void RainSoundTick(float dt, float rain, float gust, float wet)
{
    float vol = g_enabled ? g_p[631].v : 0.0f, R = rain > 0 ? rain : 0.0f, W = wet > 0 ? wet : 0.0f;
    static double seen = -1e9;   // (dev.355: the world drawn: a sun pass last frame; half a second's grace)
    if (g_lastFrameSun > 0) seen = NowS();
    if (NowS() - seen > 0.5) R = W = 0;
    g_rnWant = vol > 0 && (R > 0.01f || W > 0.05f);   // (rain.inc: the roof probe runs only then)
    if (!g_rnLoaded) {
        if (!g_rnWant || !ThInit()) return;
        g_rnLoaded = true;
        for (int k = 0; k < RN_N; ++k) g_rnClipN = ThLoadDir("NewLook_rain", kRnPrefix[k], k, 1, g_rnClip, g_rnClipN, kRnClipMax);
        int n[RN_N] = {};
        for (int i = 0; i < g_rnClipN; ++i) ++n[g_rnClip[i].kind];
        Log("rain sound: %d loops (light %d, medium %d, heavy %d, amb %d, after %d, tunnel %d, tyres %d, car roof %d)%s", g_rnClipN,
            n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], g_rnClipN ? "" : ": none (scripts\\NewLook_rain missing?)");
    }
    if (!g_xaM || !g_rnClipN) return;
    SndFront();
    float kd = dt > 0 ? 1 - expf(-dt / 0.4f) : 0;
    float cov = g_rnCover > 0 ? g_rnCover : 0.0f;
    g_rnCov += (cov - g_rnCov) * kd;
    float sp = sqrtf(g_camVel[0] * g_camVel[0] + g_camVel[2] * g_camVel[2]) / 45.0f;   // (m/s: 45 = 160 km/h)
    sp = sp > 1 ? 1 : sp;
    g_rnSpd += (sp - g_rnSpd) * (dt > 0 ? 1 - expf(-dt / 0.6f) : 0);
    // the camera on the player's car (hood, bumper, inside): within ~2.5 m of its middle
    // (dev.362: and not much above it: the chase camera is close and higher; the user heard roof rain as the background)
    float car = 0;
    static float carD = 99, carUp = 99;
    if (g_playerSeen && g_frame + 1 - g_playerSeen < 30) {
        float d[3] = { g_cam[3][0] - g_playerMat[12], g_cam[3][1] - g_playerMat[13], g_cam[3][2] - g_playerMat[14] };
        carD = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); carUp = d[1];
        car = (1 - RnSmooth((carD - 2.2f) / 0.5f)) * (1 - RnSmooth((carUp - 1.1f) / 0.4f));
    } else carD = carUp = 99;
    g_rnCar += (car - g_rnCar) * kd;
    {
        static int was = -1;
        int now = g_rnCar > 0.5f ? 1 : 0;
        if (now != was) Log("rain sound: the camera %s the car (%.1f m from its middle, %.1f m up)", now ? "on" : "off", carD, carUp);
        was = now;
    }
    float g = gust - 1; g = g < 0 ? 0 : g > 1 ? 1 : g;
    static unsigned brs = 12345;
    for (int L = 0; L < RN_N; ++L) {
        g_rnBrT[L] -= dt;
        if (g_rnBrT[L] <= 0) { g_rnBrTo[L] = ThRand(brs) * 2 - 1; g_rnBrT[L] = 1.2f + 1.8f * ThRand(brs); }
        g_rnBr[L] += (g_rnBrTo[L] - g_rnBr[L]) * (dt > 0 ? 1 - expf(-dt / 1.2f) : 0);
    }
    {   // (a roof: logged when it comes and goes)
        static int was = -1;
        int now = g_rnCov > 0.5f ? 1 : 0;
        if (was >= 0 && now != was) Log("rain sound: %s (roof %.2f, %.1f m over the camera)", now ? "under a roof: the tunnel's sound" : "in the open again", g_rnCov, g_rnCeil);
        was = now;
    }
    float S = g_rnSpd, C = g_rnCov, Cr = g_rnCar;
    float open = (1 - 0.85f * C) * (1 - 0.5f * Cr);   // (the open rain: down under a roof, half on the car: its roof is louder)
    float want[RN_N];
    want[RN_LIGHT]  = RnSmooth(R / 0.2f) * (1 - 0.7f * RnSmooth((R - 0.35f) / 0.35f)) * open;
    want[RN_MEDIUM] = RnSmooth((R - 0.2f) / 0.3f) * (1 - 0.5f * RnSmooth((R - 0.7f) / 0.3f)) * open;
    want[RN_HEAVY]  = (RnSmooth((R - 0.55f) / 0.45f) + 0.3f * S * RnSmooth(R / 0.3f)) * open;
    want[RN_AMB]    = 0.5f * RnSmooth(R / 0.3f) * (1 - 0.4f * C);
    // (dev.372, the user: drops still heard in clear weather: it played as long as the ground was wet (WeatherDry minutes,
    // or for ever with a kind's damp ground): now only the dripping right after the rain: fading over ~3 min from its end)
    static float sinceRain = 1e9f;
    sinceRain = R > 0.05f ? 0.0f : sinceRain + dt;
    float drip = expf(-sinceRain / 70.0f);
    want[RN_AFTER]  = 0.6f * RnSmooth((W - 0.15f) / 0.4f) * (1 - RnSmooth(R / 0.08f)) * (1 - C) * drip;
    want[RN_TUNNEL] = 0.8f * RnSmooth((C - 0.2f) / 0.6f) * RnSmooth(R / 0.15f);
    want[RN_TYRES]  = RnSmooth(S / 0.1f) * (0.3f + 0.7f * S) * fmaxf(RnSmooth(R / 0.2f), RnSmooth((W - 0.1f) / 0.4f));
    want[RN_CARROOF] = fmaxf(Cr, g_p[635].v > 0.5f ? 0.6f : 0.0f) * RnSmooth(R / 0.15f) * (0.6f + 0.4f * R) * (1 - C);
    for (int L = 0; L < RN_N; ++L) want[L] *= g_p[636 + L].v;   // (dev.363: each layer's own volume)
    if (0) PassByTick(fmaxf(RnSmooth(R / 0.2f), RnSmooth((W - 0.1f) / 0.4f)) * (1 - 0.5f * C), vol * g_p[644].v * 5.0f);   // (dev.369: x5: the wet hiss of a pass sounds like the rain itself)   // (dev.364)
    float common = (1 + 0.45f * S) * (0.9f + 0.2f * g);
    float rate = g_xaRate ? (float)g_xaRate : 48000.0f;
    float k = dt * 1.5f; k = k > 1 ? 1 : k;
    for (int L = 0; L < RN_N; ++L) {
        g_rnLvl[L] += (want[L] * vol - g_rnLvl[L]) * k;
        if (g_rnLvl[L] > 0.002f && !g_rnPlay[L]) {
            RnStart(L);
            char fl[96] = ""; int w = 0;
            for (int i = 0; i < g_rnClipN && w < 80; ++i) if (g_rnClip[i].kind == L || (L == RN_MEDIUM && g_rnClip[i].kind == RN_HEAVY && !w)) w += _snprintf(fl + w, 95 - w, "%s%s", w ? ", " : "", g_rnClip[i].name);
            fl[95] = 0;
            Log("rain sound: + %s (%s)", kRnName[L], fl);
        }
        if (!g_rnPlay[L]) continue;
        if (g_rnLvl[L] <= 0.002f && want[L] * vol <= 0) {   // (quiet: the voices go, they come back with the rain)
            for (int s = 0; s < 4; ++s) if (g_rnV[L][s]) { g_rnV[L][s]->DestroyVoice(); g_rnV[L][s] = 0; }
            g_rnPlay[L] = false; g_rnLvl[L] = 0;
            Log("rain sound: - %s", kRnName[L]);
            continue;
        }
        bool rainL = L <= RN_HEAVY;
        float lv = g_rnLvl[L] * 0.7f * (1 + 0.12f * g_rnBr[L]) * (rainL ? common : 1.0f);
        if (L != RN_CARROOF) lv *= 1 - 0.4f * g_pbDuck;   // (dev.369: a car passing near: the rain dips under it)
        float cutoff = 20000, ratio = 1;
        if (rainL) { cutoff = (9000.0f + 11000.0f * S) * (1 - 0.85f * C); ratio = 1 + 0.05f * S; }
        else if (L == RN_AMB) cutoff = 12000.0f * (1 - 0.8f * C);
        else if (L == RN_TYRES) { ratio = 0.75f + 0.4f * S; cutoff = 4000.0f + 14000.0f * S; }
        else if (L == RN_CARROOF) ratio = 1 + 0.04f * S;
        cutoff = cutoff < 1200 ? 1200 : cutoff;
        XAUDIO2_FILTER_PARAMETERS fp = { LowPassFilter, fminf(1.0f, 2 * sinf(3.1415927f * cutoff / rate)), 1.0f };
        for (int s = 0; s < 4; ++s) {
            IXAudio2SourceVoice* v = g_rnV[L][s];
            if (!v) continue;
            float fb = !rainL ? 1.0f : s < 2 ? 1 + 0.25f * S : 1 - 0.2f * S;   // (moving: the drops come at the front)
            if (L == RN_TYRES) fb = s < 2 ? 0.8f : 1.0f;                        // (the wheels: round you, a little behind)
            v->SetVolume(lv * fb);
            v->SetFilterParameters(&fp);
            v->SetFrequencyRatio(ratio);
        }
    }
}
// the menu's status line (menu.inc / menuui.inc)
static void RnStatus(char* o, int n)
{
    int pn = 0; for (int k = 0; k < kPbMax; ++k) pn += g_pb[k].v != 0;
    int w = _snprintf(o, n - 1, "rain sound: volume %.2f, speed %.0f km/h, roof %s%.2f, camera on the car %.2f, cars passing %d (%d so far); playing:", g_p[631].v, g_rnSpd * 162,
                      g_rnCover < 0 ? "unknown (wetness off?) " : "", g_rnCov, g_rnCar, pn, g_pbCount);
    if (w < 0) w = n - 1;
    for (int L = 0; L < RN_N && w < n - 20; ++L)
        if (g_rnLvl[L] > 0.002f) { int r = _snprintf(o + w, n - 1 - w, " %s %.2f", kRnName[L], g_rnLvl[L]); w = r < 0 ? n - 1 : w + r; }
    o[n - 1] = 0;
}
