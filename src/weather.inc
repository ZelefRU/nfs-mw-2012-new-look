// ---------------------------------------------------------------- 1.82: the weather
// One state drives what was set by hand before: rain now (0..1) and how cloudy it is (0..1), by hand or by itself (a
// walk through clear, fair, cloudy, overcast, drizzle, rain, heavy rain: minutes a phase, rain only from overcast on).
// Rain comes and goes over ~20 s, clouds over ~40 s. From them, every frame:
// - the sky: our clouds' cover, type, cirrus, dark rain bellies and their shadows, between the sky's presets (clear ..
//   storm) by the cloudiness: overcast while it rains (the sun dimmed by the cloud shadows);
// - the ground: wet in a minute or two of rain (WeatherSoak), dry again over WeatherDry minutes when it stops; the
//   puddles fill over WeatherPuddles minutes of rain and drain slower than the ground dries;
// - the haze thicker in rain (and fog: WeatherFog);
// - the car's drops: rain landing only while it falls (carrain.inc: g_wxRain), by how hard.
// The settings it moves change in the menu as it goes; the ones set by hand are kept when it is turned on and put
// back when it is turned off.
// 1.89: kinds of weather (WeatherKind; 0: rain and clouds by hand): each where the clouds and rain go and what comes
// with it: the drops' size and fall, the wind and its gusts, the haze, the dawn's haze, fog, cirrus. A change flows
// over WeatherChange minutes (the clouds; the rain in half that). By itself it walks between the kinds along the ways
// weather goes (clear -> fair -> cloudy -> overcast -> drizzle -> rain ...; a storm clears through "after the rain"),
// each kind as common as the time of day makes it (a misty dawn only at dawn, fog at night and in the morning,
// storms in the afternoon); picking a kind in the menu goes there now (by itself: the walk goes on from it).
static const int P_WX = 208;   // 208 on, 209 rain by hand, 210 clouds by hand, 211 by itself, 212 minutes a phase,
                               // 213 soak minutes, 214 dry minutes, 215 puddles' minutes, 216 fog
static const int kWxOwned[] = { 65, 112, 181, 184, 16, 93, 99, 100, 101, 102,   // wet ground, puddles, their water x2, haze, the sky's 5
                                219, 222, 224, 226, 149,                        // 1.89: drop size, wind, gusts, the drops' fall, the dawn's haze
                                14, 20, 94, 96,                                 // dev.371: sun warmth, haze blue, cloud brightness, cloud speed
                                182, 178, 177, 167, 306, 175 };                 // dev.372: puddle sizes, big ones' amount, pavements, rims, wet sharpness
static const int P_WX_KIND = 237, P_WX_CHANGE = 238;   // 1.89
static const int kWxN = sizeof(kWxOwned) / sizeof(kWxOwned[0]);
static float g_wxBase[kWxN];
static bool g_wxWasOn;
static float g_wxCloud, g_wxWet, g_wxPuddle, g_wxRainTo, g_wxCloudTo;
static int g_wxPhase = 2;
static double g_wxPhaseLeft;   // seconds
static unsigned g_wxLogT;
static float g_wxTestDt;       // (tests only: a fixed time step)
// a kind: where the clouds (0..1, the sky by WxSky) and the rain go; with it (x the settings set by hand): drop size,
// their fall, the wind, its gusts, the haze, the dawn's haze; fog (0..1, at least WeatherFog), cirrus (+); how common
// (over hours), its phase (x WeatherPhase minutes); where it may go next by itself (-1: no more)
// 2.2.0-dev.371 (the user: "the weather tab with every possible setting"): each kind's values editable in the menu (the
// WEATHER section's "the kinds" rows: pick one, change it; saved by themselves to scripts\NewLook_weather.txt), five new
// kinds (showers under cumulus, light rain under broken cloud, golden evening, pink dawn haze, grey mist), each kind's
// own cloud look (type, rain bellies, speed, brightness), sun warmth, haze colour, lightning, rain that comes and goes
// (showers: a cycle), when in the day it comes more often; the next kind now (Ctrl+Shift+W or WeatherNext); a phase's
// length in our clock's hours (WeatherHours).
struct WxPhase { const char* name; const char* ru; const char* id;
    float on, cloud, rain, pulse, pulseMin, drop, fall, wind, gust, haze, dawn, fog, cirrus, type, bellies, speed, warm,
          hazeBlue, bright, light, share, minutes, from, to, in, out,
          wetMin, wetMax, soak, dry, pudMax, pudFill, pudSize, bigSize, bigAmt, pudWater, wetOther, rim, wetSharp;   // (dev.372: the ground)
    int next[6]; };
static const int kWxF = 39;   // the values from on to wetSharp (the menu's rows 649..674 + 678..690, the file's columns)
static int WxPi(int j) { return j < 26 ? 649 + j : 678 + (j - 26); }   // (dev.372: a value's menu row)
//  on cloud rain pulse pmin | drop fall wind gust haze dawn fog cirrus | type bellies speed warm hazeBlue bright light | share minutes | from to in out
//  | (dev.372) wetMin wetMax soak dry pudMax pudFill pudSize bigSize bigAmt pudWater wetOther rim wetSharp
static const WxPhase kWxDef[] = {
    { "clear", "ясно", "clear",                                    1, 0.06f, 0, 0, 4,  1, 1, 0.6f, 0.7f, 0.75f, 0.4f, 0, 0.1f,  -1, 1, 1, 0, 1, 1, 1,  0.12f, 1.0f,  0, 0, 1, 1,  0, 1, 1, 1.2f, 1, 1, 1, 1, 1, 1, 1, 1, 1,  { 2, 1, 3, 14, 15, -1 } },
    { "clear, misty dawn", "ясно, туманный рассвет", "misty_dawn",  1, 0.10f, 0, 0, 4,  1, 1, 0.3f, 0.4f, 1.3f, 2.2f, 0.15f, 0,  -1, 1, 1, 0, 1, 1, 1,  0.05f, 0.6f,  4, 9, 5, 0,  0.15f, 1, 1, 0.8f, 1, 1, 1, 1, 1, 1, 1.1f, 1, 0.9f,  { 0, 2, 6, 15, -1 } },
    { "fair (cumulus)", "малооблачно (кучевые)", "fair",            1, 0.32f, 0, 0, 4,  1, 1, 1, 1, 1, 1, 0, 0,  -1, 1, 1, 0, 1, 1, 1,  0.11f, 1.0f,  0, 0, 1, 1,  0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  { 0, 4, 3, 1, 12, -1 } },
    { "hazy, humid", "дымка, влажно", "hazy",                       1, 0.42f, 0, 0, 4,  1, 1, 0.5f, 0.5f, 1.9f, 1.6f, 0.1f, 0.35f,  -1, 1, 1, 0, 1, 1, 1,  0.07f, 0.8f,  11, 19, 1.5f, 0.7f,  0.05f, 1, 1, 0.9f, 1, 1, 1, 1, 1, 1, 1, 1, 1,  { 2, 4, 0, -1 } },
    { "cloudy", "облачно", "cloudy",                                1, 0.58f, 0, 0, 4,  1, 1, 1, 1.2f, 1, 1, 0, 0,  -1, 1, 1, 0, 1, 1, 1,  0.11f, 1.0f,  0, 0, 1, 1,  0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  { 2, 5, 3, 11, 13, -1 } },
    { "overcast", "пасмурно", "overcast",                           1, 0.80f, 0, 0, 4,  1, 1, 1, 1, 1.2f, 1, 0, 0,  -1, 1, 1, 0, 1, 1, 1,  0.10f, 1.0f,  0, 0, 1, 1,  0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  { 4, 7, 6, 8, 16, -1 } },
    { "fog", "туман", "fog",                                        1, 0.82f, 0, 0, 4,  1, 1, 0.2f, 0.3f, 1.6f, 1.5f, 0.6f, 0,  -1, 1, 1, 0, 1, 1, 1,  0.06f, 0.6f,  21, 9, 2, 0.6f,  0.25f, 1, 1, 0.6f, 1, 1, 1, 1, 1, 1, 1.2f, 1, 0.85f,  { 5, 4, 1, 16, -1 } },
    { "drizzle", "морось", "drizzle",                               1, 0.86f, 0.25f, 0, 4,  0.6f, 0.75f, 0.8f, 0.8f, 1.4f, 1, 0.1f, 0,  -1, 1, 1, 0, 1, 1, 1,  0.09f, 1.0f,  0, 0, 1, 1,  0, 0.8f, 0.8f, 1, 0.35f, 0.7f, 0.8f, 0.8f, 0.7f, 0.8f, 1.1f, 0.8f, 0.9f,  { 5, 8, 13, -1 } },
    { "rain", "дождь", "rain",                                      1, 0.93f, 0.6f, 0, 4,  1, 1, 1, 1, 1, 1, 0, 0,  -1, 1, 1, 0, 1, 1, 1,  0.13f, 1.0f,  0, 0, 1, 1,  0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  { 7, 9, 10, 11, -1 } },
    { "downpour", "ливень", "downpour",                             1, 1.0f, 1.0f, 0, 4,  1.4f, 1.1f, 1, 1, 1, 1, 0, 0,  -1, 1, 1, 0, 1, 1, 1,  0.07f, 0.7f,  0, 0, 1, 1,  0, 1, 1.5f, 1, 1, 1.6f, 1.4f, 1.2f, 1.2f, 1, 1, 1.3f, 1,  { 8, 10, -1 } },
    { "storm (wind, gusts)", "гроза (ветер, порывы)", "storm",      1, 1.0f, 1.0f, 0, 4,  1.25f, 1.1f, 2.2f, 2, 1, 1, 0, 0,  -1, 1, 1, 0, 1, 1, 1,  0.06f, 0.6f,  13, 21, 2, 0.5f,  0, 1, 1.4f, 1, 1, 1.4f, 1.3f, 1.15f, 1.15f, 1, 1, 1.2f, 1,  { 9, 8, 11, -1 } },
    { "after the rain", "после дождя", "after_rain",                1, 0.45f, 0, 0, 4,  1, 1, 1.2f, 1.3f, 1.3f, 1.3f, 0.05f, 0,  -1, 1, 1, 0, 1, 1, 1,  0.05f, 0.7f,  0, 0, 1, 1,  0, 1, 1, 0.8f, 1, 1, 1, 1, 1, 1, 1, 1, 1,  { 2, 4, 3, 12, -1 } },
    // dev.371: new
    { "showers (cumulus)", "ливни урывками (кучевые)", "showers",   1, 0.62f, 0.75f, 1, 5,  1.2f, 1.05f, 1.3f, 1.6f, 1, 1, 0, 0,  0.8f, 3, 1.4f, 0, 1, 1.1f, 0.5f,  0.06f, 0.8f,  11, 20, 1.5f, 0.5f,  0, 1, 1.3f, 1.1f, 0.8f, 1.3f, 1.1f, 1, 1, 1, 1, 1, 1,  { 2, 4, 11, 8, -1 } },
    { "light rain, broken cloud", "слабый дождь, разрывы облаков", "light_rain_broken", 1, 0.66f, 0.2f, 0.35f, 6,  0.7f, 0.85f, 0.9f, 1, 1.2f, 1, 0, 0.1f,  0.45f, 1.5f, 1, 0, 0.9f, 1, 0,  0.07f, 0.8f,  0, 0, 1, 1,  0, 0.75f, 0.8f, 1.1f, 0.3f, 0.7f, 0.7f, 0.7f, 0.6f, 0.8f, 1, 0.8f, 0.9f,  { 4, 7, 2, -1 } },
    { "golden evening", "золотой вечер", "golden_evening",          1, 0.14f, 0, 0, 4,  1, 1, 0.5f, 0.6f, 0.9f, 1, 0, 0.35f,  -1, 1, 0.8f, 0.35f, 0.6f, 1.1f, 1,  0.06f, 0.7f,  17, 22, 4, 0,  0, 1, 1, 1.4f, 1, 1, 1, 1, 1, 1, 1, 1, 1,  { 0, 2, 3, -1 } },
    { "pink dawn haze", "розовая дымка рассвета", "pink_dawn",      1, 0.18f, 0, 0, 4,  1, 1, 0.3f, 0.4f, 1.5f, 2, 0.05f, 0.4f,  -1, 1, 1, 0.2f, 0.5f, 1, 1,  0.05f, 0.6f,  4, 9, 4, 0,  0.1f, 1, 1, 0.9f, 1, 1, 1, 1, 1, 1, 1, 1, 1,  { 0, 2, 3, 1, -1 } },
    { "grey mist", "серая мгла", "grey_mist",                       1, 0.72f, 0, 0, 4,  1, 1, 0.3f, 0.3f, 2, 1.6f, 0.35f, 0,  -1, 1, 0.5f, -0.25f, 0.3f, 0.8f, 1,  0.05f, 0.7f,  0, 10, 2, 0.3f,  0.3f, 1, 1, 0.5f, 1, 1, 1, 1, 1, 1, 1.2f, 1, 0.85f,  { 5, 6, 4, -1 } },
};
static const int kWxPhaseN = sizeof(kWxDef) / sizeof(kWxDef[0]);
static WxPhase g_wxKinds[kWxPhaseN];   // (the defaults + NewLook_weather.txt; the menu edits them)
static bool g_wxKindsLoaded;
static char g_wxPath[MAX_PATH];
static volatile LONG g_wxNextReq;      // (Ctrl+Shift+W: the next kind now)
static float g_wxShower = -1;          // (showers: the rain's cycle now, 0 dry .. 1 raining; -1 none)
static bool Ru();   // (lang.inc)
static const char* WxName(int k) { k = k < 0 ? 0 : k >= kWxPhaseN ? kWxPhaseN - 1 : k; return Ru() ? g_wxKinds[k].ru : g_wxKinds[k].name; }
static void WxKindsSave()
{
    FILE* f = fopen(g_wxPath, "w");
    if (!f) return;
    fprintf(f, "# NewLook weather kinds (edited in the menu: WEATHER, \"the kinds\"; saved by themselves). One line a kind: its id, then\n"
               "# on cloud rain pulse pulseMinutes drop fall wind gusts haze dawnHaze fog cirrus cloudType(<0: by the clouds) bellies\n"
               "# cloudSpeed sunWarmth hazeBlue cloudBright lightning share phaseX fromHour toHour inX outX wetMin wetMax soakX dryX\n"
               "# puddleMax puddleFillX smallPuddleSizeX bigPuddleSizeX bigPuddlesX puddleWaterX pavementsWetX rimX wetSharpX.\n"
               "# A line deleted: its defaults; missing values at a line's end: theirs.\n");
    for (int k = 0; k < kWxPhaseN; ++k) {
        fprintf(f, "%s", g_wxKinds[k].id);
        const float* F = &g_wxKinds[k].on;
        for (int j = 0; j < kWxF; ++j) fprintf(f, " %.3g", F[j]);
        fprintf(f, "\n");
    }
    fclose(f);
}
static void WxKindsLoad()
{
    memcpy(g_wxKinds, kWxDef, sizeof(g_wxKinds));
    sprintf(g_wxPath, "%sNewLook_weather.txt", g_dir);
    FILE* f = fopen(g_wxPath, "r");
    int n = 0;
    if (f) {
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            if (line[0] == '#') continue;
            char id[48]; int off = 0;
            if (sscanf(line, "%47s%n", id, &off) != 1) continue;
            int k = 0;
            while (k < kWxPhaseN && strcmp(g_wxKinds[k].id, id)) ++k;
            if (k == kWxPhaseN) continue;
            float* F = &g_wxKinds[k].on;
            const char* p = line + off;
            for (int j = 0; j < kWxF; ++j) { float v; int o; if (sscanf(p, "%f%n", &v, &o) != 1) break; F[j] = v; p += o; }
            ++n;
        }
        fclose(f);
    }
    Log("weather: %d kinds, %d of them from NewLook_weather.txt", kWxPhaseN, n);
}
// the menu's "the kinds" rows (648 which, 649..674 its values, 675 back to defaults, 676 go to it, 677 all back)
static const int P_WXK = 648;
static void WxEditTick()
{
    if (!g_wxKindsLoaded) { WxKindsLoad(); g_wxKindsLoaded = true; }
    static int lastSel = -1;
    static float last[kWxF];
    static DWORD dirtyAt;
    int sel = (int)(g_p[P_WXK].v + 0.5f) - 1;
    sel = sel < 0 ? 0 : sel >= kWxPhaseN ? kWxPhaseN - 1 : sel;
    g_p[P_WXK].v = (float)(sel + 1);
    float* F = &g_wxKinds[sel].on;
    bool reload = sel != lastSel;
    if (g_p[P_WXK + 27].v > 0.5f) {
        g_p[P_WXK + 27].v = 0;
        memcpy(F, &kWxDef[sel].on, sizeof(float) * kWxF);
        reload = true; dirtyAt = GetTickCount() | 1;
        Log("weather: kind %s back to its defaults", g_wxKinds[sel].name);
    }
    if (g_p[P_WXK + 29].v > 0.5f) {
        g_p[P_WXK + 29].v = 0;
        memcpy(g_wxKinds, kWxDef, sizeof(g_wxKinds));
        reload = true; dirtyAt = GetTickCount() | 1;
        Log("weather: all kinds back to their defaults");
    }
    if (g_p[P_WXK + 28].v > 0.5f) {
        g_p[P_WXK + 28].v = 0;
        g_p[P_WX_KIND].v = (float)(sel + 1);
        Log("weather: go to %s (the kinds' row)%s", g_wxKinds[sel].name, g_p[P_WX].v > 0.5f ? "" : ": the weather is off");
    }
    if (reload) {
        for (int j = 0; j < kWxF; ++j) { g_p[WxPi(j)].v = j == 13 && F[j] < 0 ? -0.05f : F[j]; last[j] = g_p[WxPi(j)].v; }
        lastSel = sel;
    } else {
        for (int j = 0; j < kWxF; ++j)
            if (g_p[WxPi(j)].v != last[j]) { F[j] = last[j] = g_p[WxPi(j)].v; dirtyAt = GetTickCount() | 1; }
    }
    if (dirtyAt && GetTickCount() - dirtyAt > 1000) { WxKindsSave(); dirtyAt = 0; Log("weather: kind %s changed, saved", g_wxKinds[sel].name); }
}
static float WxRnd();
static int g_wxNextK = -1;   // dev.373: the kind after this one, picked when this one starts (shown in the menu)
static double WxPhaseLen(int k) { return 60.0 * g_p[P_WX + 4].v * fmaxf(g_wxKinds[k].minutes, 0.05f) * (0.6 + 0.8 * WxRnd()); }
static const int kWxKN = 29;   // (dev.372: + the ground's 13 at 16..28)
static float g_wxK[kWxKN] = { 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 0, 1, 1, 1, 0, 0.4f, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };   // now: drop, fall, wind, gust, haze, dawn, fog, cirrus;
// (dev.371) rain bellies x, cloud speed x, sun warmth +, haze blue x, cloud brightness x, lightning x, own cloud type (weight, value)
static int g_wxShown = -999;                          // the WeatherKind we set (another value there: picked by hand)
static float WxHourNow();                             // (sunshadow.inc: our clock, hours; -1: our sun off)
// how common a kind is at this hour (x its share)
static float WxTod(int k, float h)
{
    const WxPhase& w = g_wxKinds[k];   // (dev.371: its own hours: from .. to (over midnight if from > to; equal: none))
    if (w.on < 0.5f) return 0;
    bool win = fabsf(w.from - w.to) > 0.01f;
    if (h < 0) return !win || w.out > 0 ? 1.0f : 0.0f;
    if (!win) return fmaxf(w.out, 0.0f);
    bool inside = w.from < w.to ? h >= w.from && h < w.to : h >= w.from || h < w.to;
    return fmaxf(inside ? w.in : w.out, 0.0f);
}
// the next kind by itself: one of its ways (or stays a while), by how common each is now
// dev.374 (the user: "storm, rain, drizzle, drizzle, rain, now drizzle again: some order, repeats not so often"): the
// weather keeps a direction (g_wxTrend: +1 getting worse, -1 clearing up): a way that goes on in it weighs 1 + 5 t, one
// back 1 - 0.9 t (t = WeatherTrend), the kind just left x (1 - 0.8 t), staying x (1 - 0.6 t) and never twice running;
// the direction turns at the end of a way (no kind further on), and now and then by chance (4 % + 25 % x (1 - t)).
// How bad a kind is: its clouds + 2 x its rain.
static int g_wxTrend = 1, g_wxPrev = -1, g_wxStays;
static float WxLevel(int k) { return g_wxKinds[k].cloud + 2 * g_wxKinds[k].rain; }
static void WxMoved(int from, int to)   // (a switch done: its memory)
{
    if (to == from) { ++g_wxStays; return; }
    g_wxStays = 0; g_wxPrev = from;
    float d = WxLevel(to) - WxLevel(from);
    if (d > 0.05f) g_wxTrend = 1; else if (d < -0.05f) g_wxTrend = -1;
}
static int WxNextKind(int k)
{
    float h = WxHourNow(), w[8], sum = 0;
    int to[8], n = 0;
    float t = g_p[691].v; t = t < 0 ? 0 : t > 1 ? 1 : t;
    int dir = WxRnd() < 0.04f + 0.25f * (1 - t) ? -g_wxTrend : g_wxTrend;
    for (int pass = 0; pass < 2; ++pass) {
        n = 0; sum = 0;
        float fwd = 0;
        for (int j = 0; j < 6 && g_wxKinds[k].next[j] >= 0; ++j) {
            int c = g_wxKinds[k].next[j];
            float x = g_wxKinds[c].share * WxTod(c, h), d = (WxLevel(c) - WxLevel(k)) * dir;
            if (d > 0.05f) { fwd += x; x *= 1 + 5 * t; } else if (d < -0.05f) x *= 1 - 0.9f * t;
            if (c == g_wxPrev) x *= 1 - 0.8f * t;
            to[n] = c; w[n] = x; sum += x; ++n;
        }
        if (fwd > 0 || pass) break;
        dir = -dir;   // (the end of its way: it turns)
    }
    to[n] = k; w[n] = g_wxStays >= 1 || WxTod(k, h) <= 0 ? 0.0f : 0.25f * sum * (1 - 0.6f * t); sum += w[n++];   // (stays: rarer, never twice running)
    if (sum <= 0) return g_wxKinds[k].next[0];
    float r = WxRnd() * sum;
    for (int j = 0; j < n; ++j) { if (r < w[j]) return to[j]; r -= w[j]; }
    return to[n - 1];
}

static float WxRnd() { static unsigned s = 0x2545F491u; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s >> 8) / 16777216.0f; }
static float WxSmooth(float a, float b, float x) { float t = (x - a) / (b - a); t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }

// the sky's 5 (cover, type, cirrus, rain bellies, cloud shadows) at a cloudiness: between sky.inc's presets clear, fair,
// cloudy, overcast, storm
static void WxSky(float c, float* o)
{
    static const float st[5] = { 0.0f, 0.3f, 0.55f, 0.78f, 1.0f };
    static const float W[5][5] = { { 0.12f, 0.5f, 0.35f, 0, 0.85f }, { 0.4f, 0.55f, 0.2f, 0, 0.85f }, { 0.65f, 0.6f, 0.1f, 0.15f, 0.85f },
                                   { 1.0f, 0.12f, 0, 0.35f, 0.9f }, { 0.95f, 0.95f, 0, 1.0f, 1.0f } };
    int k = 0;
    while (k < 3 && c > st[k + 1]) ++k;
    float t = (c - st[k]) / (st[k + 1] - st[k]);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    for (int j = 0; j < 5; ++j) o[j] = W[k][j] + (W[k + 1][j] - W[k][j]) * t;
}

// once a frame (Present)
static float WxCloudNow() { return g_wxCloud; }   // 2.2.0-dev.391 (grade.inc: TodWhiteBalance)

static void WeatherTick()
{
    static double last;
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    double now = g_qpf.QuadPart ? (double)q.QuadPart / g_qpf.QuadPart : 0;
    float dt = (float)(last > 0 ? now - last : 0.016);
    last = now;
    dt = dt < 0 ? 0 : dt > 0.25f ? 0.25f : dt;
    if (g_wxTestDt > 0) dt = g_wxTestDt;   // (a test: its own time step)
    // 1.83: the wind: Wind (+ WindStorm in rain), towards WindDir; gusts: its strength and direction wander (a few slow
    // waves); the camera's velocity (from its record read back: the rain's streaks seen from a moving camera)
    {
        static double gt;
        gt += dt;
        float t = (float)fmod(gt, 3600.0), gu = g_p[224].v;
        float sp = g_p[222].v + (g_wxRain > 0 ? g_p[225].v * g_wxRain : 0.0f);
        float g = 1 + gu * (0.45f * sinf(t * 0.63f) * sinf(t * 0.23f + 1) + 0.35f * sinf(t * 1.7f + 2) * sinf(t * 0.41f) + 0.2f * sinf(t * 3.1f));
        float a = (g_p[223].v + gu * 14 * sinf(t * 0.17f) * sinf(t * 0.07f + 2)) * 3.14159265f / 180;
        sp *= g < 0.1f ? 0.1f : g;
        g_wind[0] = sinf(a) * sp; g_wind[1] = 0; g_wind[2] = cosf(a) * sp;
        {   // dev.55: the clouds go the wind's way (slowly turning with it; as fast as before: 9.66 m/s x CloudWind)
            static float cd[2] = { 0.932f, 0.362f };
            float wl = sqrtf(g_wind[0] * g_wind[0] + g_wind[2] * g_wind[2]);
            if (wl > 0.05f) {
                float k = 1 - expf(-dt / 20.0f);
                cd[0] += (g_wind[0] / wl - cd[0]) * k; cd[1] += (g_wind[2] / wl - cd[1]) * k;
                float l = sqrtf(cd[0] * cd[0] + cd[1] * cd[1]);
                if (l > 1e-4f) { cd[0] /= l; cd[1] /= l; }
            }
            float cs = 9.66f * g_p[P_SKY + 5].v;
            g_cloudOff[0] += cd[0] * cs * dt; g_cloudOff[1] += cd[1] * cs * dt;
        }
        static float lastCam[3];
        static unsigned lastCamFrame;
        if (g_camKnown && dt > 0) {
            if (lastCamFrame && g_frame - lastCamFrame < 5) {
                float k = 1 - expf(-dt / 0.12f);
                for (int j = 0; j < 3; ++j) {
                    float v = (g_cam[3][j] - lastCam[j]) / (dt * (g_frame - lastCamFrame));
                    if (fabsf(v) > 150) v = 0;   // (a cut, a reset)
                    g_camVel[j] += (v - g_camVel[j]) * k;
                }
            }
            memcpy(lastCam, g_cam[3], 12);
            lastCamFrame = g_frame;
        }
    }
    WxEditTick();   // dev.371: the kinds' rows, their file
    bool on = g_p[P_WX].v > 0.5f;
    if (on != g_wxWasOn) {   // turned on: the hand-set values kept (the state starts from them); off: put back
        if (on) {
            for (int k = 0; k < kWxN; ++k) g_wxBase[k] = UserValue(kWxOwned[k]);   // (1.96: a switched-off section's own)
            g_wxWet = g_p[65].v; g_wxPuddle = g_p[184].v * (g_p[112].v > 0 ? 1.0f : 0.0f) * 0.5f;
            g_wxRain = 0; g_wxCloud = g_p[93].v;
            g_wxPhase = 0;   // (by itself: from the dry kind nearest the clouds now; its time set at once)
            for (int k = 1; k < kWxPhaseN; ++k)
                if (g_wxKinds[k].rain <= 0 && k != 1 && k != 6 && k < 12 && fabsf(g_wxKinds[k].cloud - g_wxCloud) < fabsf(g_wxKinds[g_wxPhase].cloud - g_wxCloud)) g_wxPhase = k;
            g_wxPhaseLeft = -1e9;
            g_wxShown = -999;   // (1.89: a kind in the menu: taken)
            static const float k0[kWxKN] = { 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 0, 1, 1, 1, 0, 0.4f, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
            memcpy(g_wxK, k0, sizeof(g_wxK));
            Log("weather: on (rain %.2f, clouds %.2f by hand; by itself %d)", g_p[P_WX + 1].v, g_p[P_WX + 2].v, g_p[P_WX + 3].v > 0.5f);
        } else {
            for (int k = 0; k < kWxN; ++k) *UserVal(kWxOwned[k]) = g_wxBase[k];
            g_wxRain = -1; g_wxSnow = -1;
            Log("weather: off (the settings set by hand put back)");
        }
        g_wxWasOn = on;
    }
    LensTick(dt * g_timeMul);   // (2.2.0-dev.537: by the game's time)   // 1.84: rain on the lens (rainfall.inc)
    bool winter = SnowWinter();   // 2.2.0-dev.375: the fall is snow: no lightning, no rain sound, no puddles filling
    LightningTick(dt, on && g_wxWasOn, winter ? 0.0f : g_wxRain, g_wxK[3]);   // 2.2.0-dev.346 (lightning.inc)
    RainSoundTick(dt, on && g_wxWasOn && !winter ? g_wxRain : 0.0f, g_wxK[3], on && g_wxWasOn ? g_wxWet : 0.0f);      // 2.2.0-dev.353 (rainsound.inc)
    bool nextReq = g_p[646].v > 0.5f || InterlockedExchange(&g_wxNextReq, 0);   // dev.371: the next kind now
    g_p[646].v = 0;
    if (nextReq && !on) Log("weather: next: the weather is off (WEATHER: on first)");
    if (!on) { g_wxLnK = 1; g_wxShower = -1; return; }
    // where it goes (1.89): a kind picked in the menu (now); by itself: its walk; else the rain and clouds by hand
    bool self = g_p[P_WX + 3].v > 0.5f;
    int picked = (int)(g_p[P_WX_KIND].v + 0.5f);
    if (picked != g_wxShown) {   // picked by hand (or the ini's at the start): there now
        g_wxShown = picked;
        if (picked > 0) {
            g_wxPhase = picked - 1 < kWxPhaseN ? picked - 1 : kWxPhaseN - 1;
            g_wxPhaseLeft = WxPhaseLen(g_wxPhase);
            g_wxPrev = -1; g_wxStays = 0;   // (dev.374: picked by hand: a fresh start)
            g_wxNextK = WxNextKind(g_wxPhase);
            Log("weather: %s picked%s", g_wxKinds[g_wxPhase].name, self ? " (by itself on from it)" : "");
        }
    }
    if (nextReq) {   // (dev.371: one of its ways, not itself; by hand: on from the nearest)
        int from = g_wxPhase, nk = from;
        for (int t = 0; t < 16 && nk == from; ++t) nk = WxNextKind(from);
        if (nk == from) nk = g_wxKinds[from].next[0] >= 0 ? g_wxKinds[from].next[0] : (from + 1) % kWxPhaseN;
        WxMoved(from, nk);   // (dev.374)
        g_wxPhase = nk; picked = nk + 1;
        g_p[P_WX_KIND].v = (float)picked; g_wxShown = picked;
        g_wxPhaseLeft = WxPhaseLen(nk);
        g_wxNextK = WxNextKind(nk);
        Log("weather: next now: %s -> %s", g_wxKinds[from].name, g_wxKinds[nk].name);
    }
    int kind = picked > 0 || self ? g_wxPhase : -1;
    if (self) {
        // (dev.371: WeatherHours > 0: a phase lasts that many of our clock's hours (x the kind's), it waits while the clock does)
        static float hLast = -1;
        float hrs = g_p[647].v, hNow = WxHourNow();
        double dec = dt;
        if (hrs > 0 && hNow >= 0) {
            float dh = hLast >= 0 ? hNow - hLast : 0;
            if (dh < -12) dh += 24;
            if (dh < 0 || dh > 1) dh = 0;
            dec = dh * 60.0 * g_p[P_WX + 4].v / hrs;
        }
        hLast = hNow;
        g_wxPhaseLeft -= dec;
        if (g_wxPhaseLeft <= 0) {
            if (g_wxPhaseLeft > -1e8) {
                int was = g_wxPhase;
                g_wxPhase = g_wxNextK >= 0 && g_wxNextK < kWxPhaseN && g_wxKinds[g_wxNextK].on > 0.5f ? g_wxNextK : WxNextKind(g_wxPhase);
                WxMoved(was, g_wxPhase);   // (dev.374: its direction, the kind left, a stay)
            }
            g_wxPhaseLeft = WxPhaseLen(g_wxPhase);
            g_wxNextK = WxNextKind(g_wxPhase);   // (dev.373: picked now: the menu shows it and the time left)
            if (hrs > 0 && hNow >= 0) Log("weather: now %s (for %.1f of our clock's hours; our clock %.1f h)", g_wxKinds[g_wxPhase].name, g_wxPhaseLeft / (60.0 * g_p[P_WX + 4].v) * hrs, hNow);
            else Log("weather: now %s (for %.1f min; our clock %.1f h)", g_wxKinds[g_wxPhase].name, g_wxPhaseLeft / 60, hNow);
            Log("weather: after it: %s%s (%s)", g_wxKinds[g_wxNextK].name, g_wxNextK == g_wxPhase ? " (stays one more phase)" : "", g_wxTrend > 0 ? "getting worse" : "clearing up");
        }
        kind = g_wxPhase;
        g_p[P_WX_KIND].v = (float)(kind + 1); g_wxShown = kind + 1;   // (the menu shows where it goes)
    }
    float kTo[kWxKN] = { 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 0, 1, 1, 1, 0, g_wxK[15], 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
    g_wxShower = -1;
    if (kind >= 0) {
        const WxPhase& w = g_wxKinds[kind];
        float pf = 1, cb = 0;
        if (w.pulse > 0 && w.rain > 0) {   // (dev.371: showers: the rain comes and goes on an uneven cycle; the clouds darker in it)
            static double pt;
            pt += dt;
            double c = fmaxf(w.pulseMin, 0.5f) * 60.0;
            float s = sinf(6.2831853f * (float)fmod(pt / c, 1.0)) + 0.45f * sinf(6.2831853f * (float)fmod(pt / (c * 0.37), 1.0) + 1.3f);
            float onv = WxSmooth(-0.15f, 0.35f, s);
            pf = 1 - fminf(w.pulse, 1.0f) * (1 - onv);
            cb = 0.18f * fminf(w.pulse, 1.0f) * onv;
            g_wxShower = onv;
        }
        g_wxCloudTo = fminf(1.0f, w.cloud + cb); g_wxRainTo = w.rain * pf;
        float t[kWxKN] = { w.drop, w.fall, w.wind, w.gust, w.haze, w.dawn, w.fog, w.cirrus, w.bellies, w.speed, w.warm, w.hazeBlue, w.bright, w.light,
                           w.type >= 0 ? 1.0f : 0.0f, w.type >= 0 ? w.type : g_wxK[15],
                           w.wetMin, w.wetMax, w.soak, w.dry, w.pudMax, w.pudFill, w.pudSize, w.bigSize, w.bigAmt, w.pudWater, w.wetOther, w.rim, w.wetSharp };
        memcpy(kTo, t, sizeof(t));
    } else {
        g_wxRainTo = g_p[P_WX + 1].v;
        g_wxCloudTo = g_wxRainTo > 0.01f ? fmaxf(g_p[P_WX + 2].v, 0.84f + 0.16f * g_wxRainTo) : g_p[P_WX + 2].v;
    }
    // clouds first; rain only under clouds thick enough (it comes as they close in, and stops before they open); the
    // change over WeatherChange minutes (~95% by then: 3 time constants; the rain twice as quick)
    float tc = fmaxf(g_p[P_WX_CHANGE].v, 0.05f) * 60 / 3;
    g_wxCloud += (g_wxCloudTo - g_wxCloud) * (1 - expf(-dt / tc));
    for (int j = 0; j < kWxKN; ++j) g_wxK[j] += (kTo[j] - g_wxK[j]) * (1 - expf(-dt / tc));
    // (dev.371: rain from the kind's own clouds (showers, light rain under broken cloud); by hand and the rainy kinds: 0.84 as before)
    float c0 = kind >= 0 ? fminf(0.84f, fmaxf(0.5f, g_wxCloudTo)) : 0.84f;
    float rainCap = WxSmooth(c0 - 0.14f, c0, g_wxCloud);
    float rt = fminf(g_wxRainTo, rainCap);
    g_wxRain += (rt - g_wxRain) * (1 - expf(-dt / fmaxf(tc * 0.5f, 5.0f)));
    if (g_wxRain < 0.002f && rt <= 0) g_wxRain = 0;
    // the ground soaks (exponentially, faster in hard rain), dries at a steady pace; the puddles fill and drain
    // (dev.372: by the kind: soak / dry / fill x its speeds, the ground up to its wetMax, the puddles up to its pudMax, the
    // ground damp anyway down to its wetMin (fog, mist: dew))
    float soak = fmaxf(g_p[P_WX + 5].v, 0.1f) * 60 / fmaxf(g_wxK[18], 0.05f), dry = fmaxf(g_p[P_WX + 6].v, 0.1f) * 60 / fmaxf(g_wxK[19], 0.05f),
          fill = fmaxf(g_p[P_WX + 7].v, 0.1f) * 60 / fmaxf(g_wxK[21], 0.05f);
    float wetMax = fminf(fmaxf(g_wxK[17], 0.0f), 1.0f), wetMin = fminf(fmaxf(g_wxK[16], 0.0f), wetMax), pudMax = fminf(fmaxf(g_wxK[20], 0.0f), 1.0f);
    if (winter) wetMax *= 0.6f;   // (dev.375: snow wets the ground less: slushy, not soaked)
    if (g_wxRain > 0.02f) {
        if (g_wxWet < wetMax) g_wxWet += (wetMax - g_wxWet) * (1 - expf(-dt * 3 * (0.4f + 0.6f * g_wxRain) / soak));
        else g_wxWet = fmaxf(wetMax, g_wxWet - dt / dry);
        if (winter) g_wxPuddle -= dt / (dry * 1.5f);   // (dev.375: snow fills no puddles)
        else if (g_wxPuddle < pudMax) g_wxPuddle = fminf(pudMax, g_wxPuddle + dt * g_wxRain / fill * 1.2f);
        else g_wxPuddle = fmaxf(pudMax, g_wxPuddle - dt / (dry * 1.5f));
    } else {
        if (g_wxWet > wetMin) g_wxWet = fmaxf(wetMin, g_wxWet - dt / dry);
        else g_wxWet += (wetMin - g_wxWet) * (1 - expf(-dt * 3 * 0.4f / soak));
        g_wxPuddle -= dt / (dry * 1.5f);
    }
    g_wxWet = g_wxWet < 0 ? 0 : g_wxWet > 1 ? 1 : g_wxWet;
    g_wxPuddle = g_wxPuddle < 0 ? 0 : g_wxPuddle > 1 ? 1 : g_wxPuddle;
    g_wxSnow = winter ? fmaxf(g_wxRain, 0.0f) : -1.0f;   // (dev.375: the snowfall, season.inc)
    if (g_qbForceRain) { g_wxRain = 0.9f; g_wxCloud = 1; g_wxWet = 1; g_wxPuddle = 1; }   // 1.96: the quick bench's rain (bench.inc)
    // what it drives
    g_p[65].v = g_wxWet;                                           // wet ground
    g_p[112].v = 0.85f * WxSmooth(0.05f, 0.6f, g_wxPuddle);         // puddles (small mirrors)
    g_p[184].v = fminf(1.0f, WxSmooth(0.0f, 0.8f, g_wxPuddle) * fmaxf(g_wxK[25], 0.0f));          // their water (dev.372: x the kind's)
    g_p[181].v = fminf(1.0f, 0.8f * WxSmooth(0.0f, 1.0f, g_wxPuddle) * fmaxf(g_wxK[25], 0.0f));   // the big ones' water
    g_p[16].v = g_wxBase[4] * g_wxK[4] * (1 + 1.2f * g_wxRain) + 3.0f * fmaxf(g_p[P_WX + 8].v, g_wxK[6]);   // haze (fog: stage 4)
    // 1.89: what the kind brings (x the values set by hand; in the settings' ranges)
    auto clampP = [](int i, float v) { g_p[i].v = v < g_p[i].mn ? g_p[i].mn : v > g_p[i].mx ? g_p[i].mx : v; };
    clampP(219, g_wxBase[10] * g_wxK[0]);   // drop size
    clampP(226, g_wxBase[13] * g_wxK[1]);   // their fall
    clampP(222, g_wxBase[11] * g_wxK[2]);   // wind
    clampP(224, g_wxBase[12] * g_wxK[3]);   // gusts
    clampP(149, g_wxBase[14] * g_wxK[5]);   // the dawn's haze
    clampP(94, g_wxBase[17] * g_wxK[12]);   // dev.371: cloud brightness
    clampP(96, g_wxBase[18] * g_wxK[9]);    // the clouds' speed
    clampP(14, g_wxBase[15] + g_wxK[10]);   // sun warmth
    clampP(20, g_wxBase[16] * g_wxK[11]);   // the haze's colour (blue)
    clampP(182, g_wxBase[19] * g_wxK[22]);  // dev.372: the small puddles' size
    clampP(178, g_wxBase[20] * g_wxK[23]);  // the big ones' size
    clampP(177, g_wxBase[21] * g_wxK[24]);  // how many big ones
    clampP(167, g_wxBase[22] * g_wxK[26]);  // pavements, roofs wet
    clampP(306, g_wxBase[23] * g_wxK[27]);  // the soaked rims
    clampP(175, g_wxBase[24] * g_wxK[28]);  // wet reflections' sharpness
    g_wxLnK = g_wxK[13];                    // lightning (lightning.inc)
    float sky[5];
    WxSky(g_wxCloud, sky);
    sky[2] = fminf(sky[2] + g_wxK[7], 1.0f);   // cirrus
    sky[3] = fminf(sky[3] * g_wxK[8], 1.0f);   // dev.371: rain bellies
    sky[1] += (g_wxK[15] - sky[1]) * fminf(g_wxK[14], 1.0f);   // the kind's own cloud type
    g_p[93].v = sky[0]; g_p[100].v = sky[1]; g_p[101].v = sky[2]; g_p[102].v = sky[3]; g_p[99].v = sky[4];
    if (g_frame - g_wxLogT >= 1800) {
        g_wxLogT = g_frame;
        Log("weather: rain %.2f (to %.2f), clouds %.2f (to %.2f), wet ground %.2f, puddles %.2f%s%s%s", g_wxRain, g_wxRainTo, g_wxCloud, g_wxCloudTo,
            g_wxWet, g_wxPuddle, kind >= 0 ? ", going to: " : "", kind >= 0 ? g_wxKinds[kind].name : "", self ? " (by itself)" : "");
        if (g_wxShower >= 0) Log("weather: showers: raining %.0f%% of the cycle now", g_wxShower * 100);
    }
}
// dev.373 (the user: "show how long until the next change and what it will be"): the menu's "Weather now" row, the
// SOUND window, the debug line
static void WxNextText(char* b, int n)
{
    b[0] = 0;
    if (g_p[P_WX].v < 0.5f || g_wxRain < 0) return;
    if (g_p[P_WX + 3].v < 0.5f) { _snprintf(b, n, "%s", Ru() ? "сама не меняется" : "does not change by itself"); b[n - 1] = 0; return; }
    double left = g_wxPhaseLeft < 0 ? 0 : g_wxPhaseLeft;
    char t[40];
    float hrs = g_p[647].v;
    if (hrs > 0 && WxHourNow() >= 0) sprintf(t, Ru() ? "%.1f ч игры" : "%.1f game h", left / (60.0 * fmaxf(g_p[P_WX + 4].v, 0.01f)) * hrs);
    else sprintf(t, "%d:%02d", (int)left / 60, (int)left % 60);
    int nk = g_wxNextK;
    if (nk < 0 || nk >= kWxPhaseN) _snprintf(b, n, Ru() ? "смена через %s" : "changes in %s", t);
    else if (nk == g_wxPhase) _snprintf(b, n, Ru() ? "через %s: ещё фаза того же" : "in %s: the same one more phase", t);
    else _snprintf(b, n, Ru() ? "через %s: %s" : "in %s: %s", t, WxName(nk));
    b[n - 1] = 0;
    size_t l = strlen(b);   // (dev.374: the direction)
    if (l + 24 < (size_t)n) strcat(b, g_wxTrend > 0 ? (Ru() ? " (портится)" : " (getting worse)") : (Ru() ? " (проясняется)" : " (clearing up)"));
}
