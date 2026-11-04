// ---------------------------------------------------------------- menu (overlay text)
// Lines of coloured pieces, drawn with GDI into the overlay texture. 1.96: two views (the first line, Menu): simple,
// the sections (sections.inc) with their switch and their main settings under the selected one; advanced, every
// setting by section (sub-headings in them), only the selected section open. U opens a list of the views. Load
// figures come last, in grey.

// a group of the menu: group 0 the menu and quality, then the sections
static int g_order[512], g_orderGroup[512], g_orderCount, g_groupCount;   // menu position -> parameter, its group
static bool g_menuAdv;   // the view the order was made for

static bool MenuAdv() { return g_p[P_MENU_ADV].v > 0.5f; }
// the rows of group g in the current view (sub-headings < 0 too); n: how many
static int GroupRows(int g, short* rows)
{
    int n = 0;
    if (g == 0) {
        rows[n++] = P_MENU_ADV; rows[n++] = P_LANG; rows[n++] = P_QUALITY;   // (dev.33: the language)
        if (MenuAdv()) rows[n++] = P_FAST;
        return n;
    }
    if (g == 1 + kSecN) {   // dev.24: DroneCam's (its switch first)
        // (dev.24c: the preset second; the pilot's after the drone's; the crash scene last)
        // (dev.33: in sub-headings)
        static const short kDcAdv[] = { 344, H_DCDRONE, 330, 331, 332, 333, 334, 335, 336, 337, 338, 339, 340, 341,
                                        H_DCPILOT, 345, 346, 347, 353, 348, 349, 350, 351, 352, H_DCDRIFT, 326, 327, 328, 329,
                                        H_DCCRASH, 342, 343, H_DCCOP, 354, 355, 356, 358, 359, 357, 360, 361, 362, 363, 364,
                                        H_DCNLOOK, 365, 366, 367, 370, 371, 368, 369, H_DCNZOOM, 372, 373, 374, 375,
                                        H_DCNKIND, 379, 376, 377, 378, H_DCSHAKE, 380, 381, 382, 383, 384, 385, 386, 387, 388,
                                        H_DCIDLE, 389, 390, 391, 393, 394, 395, 396, H_DCTRAIL, 397, 398, 399, 400, 405, 406, 407, 408, 409, 410, 401, 402, 403, 404, H_SMOKE, 411, 412, 413, 415, 414, H_PLATE, 416, 417, 418, 421, 422, 419, 420, H_TRPATH, 423, 424, 425 };
        static const short kDcSimple[] = { 344, 327, 333 };
        rows[n++] = P_DC0;
        if (MenuAdv()) for (int k = 0; k < (int)(sizeof(kDcAdv) / sizeof(kDcAdv[0])); ++k) rows[n++] = kDcAdv[k];
        else for (int k = 0; k < 3; ++k) rows[n++] = kDcSimple[k];
        return n;
    }
    const SecDef& S = kSec[g - 1];
    rows[n++] = (short)(P_SEC0 + g - 1);
    if (MenuAdv()) for (int k = 0; k < S.na; ++k) rows[n++] = S.adv[k];
    else for (int k = 0; k < S.ns; ++k) rows[n++] = S.simple[k];
    return n;
}
static void MenuInit()
{
    int keep = g_orderCount ? g_order[g_sel % g_orderCount] : P_MENU_ADV;
    g_menuAdv = MenuAdv();
    g_orderCount = 0;
    g_groupCount = 1 + kSecN + (DcOk() ? 1 : 0);
    if (g_groupCount > 1 + kSecN) DcPull();
    for (int gI = 0; gI < g_groupCount; ++gI) {
        short rows[128];
        int n = GroupRows(gI, rows);
        for (int k = 0; k < n && g_orderCount < 512; ++k)
            if (rows[k] >= 0) { g_order[g_orderCount] = rows[k]; g_orderGroup[g_orderCount++] = gI; }
    }
    // the selection kept (in the simple view a setting it does not show: its section's switch)
    int to = -1, sec = SecKilling(keep) >= 0 ? SecKilling(keep) : -1;
    for (int k = 0; k < g_orderCount && to < 0; ++k) if (g_order[k] == keep) to = k;
    if (to < 0)
        for (int s = 0; s < kSecN && sec < 0; ++s)
            for (int k = 0; k < kSec[s].na && sec < 0; ++k) if (kSec[s].adv[k] == keep) sec = s;
    if (to < 0 && sec >= 0) for (int k = 0; k < g_orderCount && to < 0; ++k) if (g_order[k] == P_SEC0 + sec) to = k;
    g_sel = to < 0 ? 0 : to;
}
static Param& SelParam() { return g_p[g_order[g_sel % g_orderCount]]; }
static int SelIdx() { return g_order[g_sel % g_orderCount]; }
// the group (0: menu, 1 + s: section s) a parameter is shown in, -1 none
static int GroupOfParam(int p)
{
    if (p == P_MENU_ADV || p == P_QUALITY || p == P_FAST || p == P_LANG) return 0;
    if (DcIdx(p) >= 0) return 1 + kSecN;
    if (SecOf(p) >= 0) return 1 + SecOf(p);
    for (int s = 0; s < kSecN; ++s) for (int k = 0; k < kSec[s].na; ++k) if (kSec[s].adv[k] == p) return 1 + s;
    return -1;
}

// the simple view's own names (plain words); others: the setting's label
// 1.96l: the settings added since the last release: a dot before them, easy to find. 1.99: green, new or changed since
// 1.98 (the last one published; emptied at each release); orange, the experimental ones (the grass, the weather
// section: its switch and settings), kept
static const int kNewParams[] = { 109, 271, 272, 273, 274, 275, 276, 277, 279, 280, 281, 282, 283, 284, 285, 286, 287, 288, 289, 292, 293, 294, 295, 296, 297, 298, 299, 300, 301, 302, 303, 304, 305, 306, 307, 308, 309, 310, 311, 312, 313, 314, 315, 316, 317, 318, 319, 320, 321, 322, 323, 324, 325, 326, 327, 328, 329, 330, 331, 332, 333, 334, 335, 336, 337, 338, 339, 340, 341, 342, 343, 344, 345, 346, 347, 348, 349, 350, 351, 352, 353, 354, 355, 356, 357, 358, 359, 360, 361, 362, 363, 364, 365, 366, 367, 368, 369, 370, 371, 372, 373, 374, 375, 376, 377, 378, 379, 380, 381, 382, 383, 384, 385, 386, 387, 388, 389, 390, 391, 392, 393, 394, 395, 396, 397, 398, 399, 400, 401, 402, 403, 404, 405, 406, 407, 408, 409, 410, 411, 412, 413, 414, 415, 416, 417, 418, 419, 420, 421, 422, 423, 424, 425, 426 };
static const int kExpParams[] = { 261, 262, 263, 264, 291, 208, 209, 210, 211, 212, 213, 214, 215, 216, 237, 238, 304, 307, 308, 309, 310, 311, 312, 313, 314, 315, 316, 317, 318, 319, 320, 321, 322, 323, 324 };   // (2.1.0: the seasons experimental)
static const int kExpSection = 2;   // (WEATHER: an orange dot by its name)
static int ParamDot(int p)   // 0 none, 1 new (green), 2 experimental (orange)
{
    for (int k = 0; k < (int)(sizeof(kExpParams) / sizeof(kExpParams[0])); ++k) if (kExpParams[k] == p) return 2;
    for (int k = 0; k < (int)(sizeof(kNewParams) / sizeof(kNewParams[0])); ++k) if (kNewParams[k] == p) return 1;
    return 0;
}

static const char* SimpleLabel(int p)
{
    switch (p) {
    case P_MENU_ADV: return "Menu";
    case P_QUALITY: return "Quality";
    case 138: return "Clock shift, h"; case 139: return "Sunrise at"; case 140: return "Sunset at";
    case 103: return "Sky (a preset)"; case 93: return "Cloud cover"; case 104: return "Cloud quality (costs)";
    case 237: return "Weather now"; case 211: return "Changes by itself"; case 238: return "A change takes, minutes";
    case 115: return "Shadow quality (costs)"; case 116: return "Shadow reach, m (costs)"; case 114: return "Shadow softness (sun size)";
    case 6: return "Ambient occlusion"; case 62: return "Sky occlusion (costs)"; case 21: return "Bounce light (costs)";
    case 16: return "Haze"; case 19: return "Light shafts (costs)";
    case 64: return "Reflections"; case 67: return "Reflection resolution, % (costs)"; case 265: return "Sharp detail at full size";
    case 65: return "Wet ground"; case 112: return "Small puddles (mirrors)"; case 177: return "Big puddles (matte)";
    case 129: return "Parallax on roads (costs)"; case 125: return "Relief (costs)"; case 121: return "Lighting model";
    case 26: return "Lamp brightness"; case 39: return "Lamp shadows on walls (costs)"; case 44: return "Lamp light at half resolution";
    case 71: return "Headlight beams in the air"; case 75: return "Traffic cars' lights";
    case 217: return "Falling rain"; case 230: return "Drops on the lens"; case 200: return "Drops on the car";
    case 222: return "Wind, m/s"; case 231: return "Leaves sway (costs)";
    case 61: return "Look (a preset)"; case 46: return "Exposure, EV"; case 47: return "Contrast";
    }
    return g_p[p].label;
}

// parameters that are a choice, not a number
static const char* ChoiceText(int idx, float v)
{
    int c = (int)(v + 0.5f);
    if (SecOf(idx) >= 0) {   // 1.96: a section's switch
        if (!c) return "OFF";
        if (idx == P_SEC0 + S_TIME && g_p[P_SS].v < 0.5f) return "ON (needs SHADOWS > our shadow maps)";
        return "ON";
    }
    if (idx == P_DC0 || idx == 343 || idx == 354 || idx == 365 || idx == 372 || idx == 389 || idx == 397) return c ? "ON" : "OFF";
    if (idx == P_LANG) return c ? "Russian" : "English";   // (dev.33)   // (dev.24: DroneCam on, its crash scene)
    if (idx == 344) { static const char* kDp[] = { "custom", "Classic (calm)", "Dynamic", "RealDrone (a pilot flies it)" }; return kDp[c < 0 ? 0 : c > 3 ? 3 : c]; }
    switch (idx) {
    case P_QUALITY: return kQualNames[c < 0 ? 0 : c > 4 ? 4 : c];
    case P_MENU_ADV: return c ? "ADVANCED (every setting)" : "SIMPLE (the main settings; K/L: advanced)";
    case P_FAST: case P_LAMP_AUTO: case P_AUTO_LAMPS: case P_LAMP_SHADOW_MAPS: case P_LAMP_SHADOW_CUT: case P_SOFT_SUN: case P_LOOK: case P_SKY: case P_SS: return c ? "ON" : "OFF";
    case P_POM: return c ? "ON" : "OFF";
    case 208: case 211: case 227: case 230: return c ? "ON" : "OFF";   // 1.82: the weather, by itself; 1.84: the dark patch under the car
    case P_SS_HALF: return c ? "half (edges kept)" : "full";
    case P_SS_SKIP: return c ? "ON (only past ours)" : "OFF";
    case P_SUN_PATH: return !c ? "the game's (a loop)" : g_p[P_SS].v > 0.5f ? "ours (by the clock)" : "ours: needs SHADOWS > our shadow maps ON";
    case 187: return c <= 0 ? "OFF (all maps, as usual)" : c == 1 ? "only map 1 (red, near)" : c == 2 ? "only map 2 (green)" : c == 3 ? "only map 3 (blue)" : "only map 4 (yellow, far)";
    case P_SUN_DEBUG: case P_SKY_NIGHT: case P_SSR_SKY: case P_LG + 7: case P_NOISE + 3: case P_SSR_EARLY: case 186: case 188: case 189: case 190: case 195: return c ? "ON" : "OFF";
    case 192: return c <= 0 ? "auto (seen sky, the probe where unseen)" : c == 1 ? "seen sky only (its mean where unseen)" : c == 2 ? "probe only (matched)" : "probe only, as drawn (no matching)";
    case 194: return c ? "ON (stored by the sky's level now)" : "OFF (as seen)";
    case P_NOISE: return c <= 0 ? "none (raw: the noise as it is)" : c == 1 ? "by gloss (puddles sharp)" : "always 3x3 (soft)";
    case P_LG + 1: return c ? "ON" : "OFF (not drawn: faster)";
    case P_LG: { static char b[96]; if (c >= 0 && c < g_presetCount) sprintf(b, "%s   (%d lamps)", g_presets[c].name, c < 32 ? g_groupLamps[c] : 0); else sprintf(b, "-"); return b; }
    case P_LG + 5: { static char b[64]; if (v > 0) sprintf(b, "%.0f m", v); else sprintf(b, "the Lamps' (%.0f m)", g_p[P_LAMP_RADIUS].v); return b; }
    case P_LG + 6: { static char b[64]; if (v > 0) sprintf(b, "%.0f m", v); else sprintf(b, "the Lamps' (%.0f m)", g_p[P_LAMP_REACH].v); return b; }
    case P_HAZE_DAWN: { static char b[64]; sprintf(b, "x%.2f   (now x%.2f%s)", v, g_hazeMul, g_sunActive ? "" : ": our sun off"); return b; }
    case P_NIGHT_EV: { static char b[64]; sprintf(b, "%+.2f EV   (now %.0f%% night)%s", v, g_nightF * 100, g_p[P_LOOK].v > 0.5f ? "" : "  needs LOOK ON"); return b; }
    case P_SUN_COL: return c ? "ours (by its height: orange low)" : "the game's";
    case 272: {   // 1.98c: whose eye adaptation; ours: what it sees now
        static char b[128];
        if (!c) return "the game's (weakened by the row below)";
        if (g_aeDiagOk) sprintf(b, "ours   (now: the scene %+.1f EV of a clear day, x%.2f of the game's)", g_aeDiag[4] - g_aeDiag[0], exp2f(g_aeDiag[2] - g_aeDiag[5]));
        else sprintf(b, "ours");
        return b;
    }
    case 268: { static char b[64]; if (g_p[272].v > 0.5f) sprintf(b, "%.2f   (the game's only)", v); else sprintf(b, "%.2f", v); return b; }
    case 275: case 276: case 277: { static char b[48]; sprintf(b, "%+.1f EV", v); return b; }
    case P_CLOCK: case P_SUNRISE: case P_SUNSET: {   // as a time of day; the clock: now, the sun
        static char b[96];
        float h = idx == P_CLOCK ? g_sp.hour : v;
        int hm = (int)(h * 60 + 0.5f) % 1440;
        if (idx == P_CLOCK) sprintf(b, "%+.2f h   now %02d:%02d, our %s %.0f deg up%s", v, hm / 60, hm % 60, g_sp.moon ? "moon" : "sun", g_sp.ourEl,
                                    g_sunActive ? "" : " (our sun off)");
        else sprintf(b, "%02d:%02d", hm / 60, hm % 60);
        return b;
    }
    case P_MOON_SHADOWS: return c ? "our moon (the sun's arc, our shadows)" : "the game's moon (its shadows)";
    case P_PBR: return c ? "modern (GGX, PBR)" : "the game's (Blinn-Phong)";
    case P_SS + 2: return c <= 0 ? "2048 x 4 (64 MB)" : c == 1 ? "3072 x 4 (144 MB)" : "4096 x 4 (256 MB)";
    case P_BOUNCE_ALL: return c ? "all lights" : "sun only";
    case P_LAMP_SRC: return c == 0 ? "found only" : c == 1 ? "map + found" : "map only";
    case P_LAMP_RES: return c ? "half of the screen" : "the screen's";
    case P_LOOK_PRESET: return c == 1 ? "overcast photo" : c == 2 ? "clear and punchy" : c == 3 ? "warm film" : c == 4 ? "photo (DLSS-like)" : "custom";
    case P_KNOCK: return c ? "falls with the post" : "goes out";
    case P_SKY + 14: return c <= 0 ? "25% of the screen" : c == 1 ? "50% of the screen" : c == 2 ? "80% of the screen" : "100% (full)";
    case P_SKY_VIEWS: return c <= 0 ? "the game's (default)" : "ours (our sky and clouds)";
    case 290: return c <= 0 ? "off" : c == 1 ? "all magenta (1)" : c == 2 ? "albedo magenta" : c == 3 ? "additive G3 magenta" :
                     c == 4 ? "no additive G3" : c == 5 ? "normal straight up" : c == 6 ? "both alphas 1" : c == 7 ? "albedo alpha 1" :
                     c == 8 ? "G3 alpha 1" : c == 9 ? "matte, no specular" : c == 10 ? "picture before the game's sun" :
                     c == 11 ? "picture after the game's sun" : c == 12 ? "picture after our sun pass" :
                     c == 13 ? "albedo right after the blades" : c == 14 ? "albedo at the game's sun" : c == 15 ? "depth at the game's sun (green ok, red wrong)" : "why blades drop (colours)";
    case 285: return c <= 0 ? "the game's" : c == 1 ? "colour" : c == 2 ? "pearl" : c == 3 ? "colour shift (chameleon)" : c == 4 ? "candy" :
                     c == 5 ? "chrome" : c == 6 ? "satin (semi-gloss)" : c == 7 ? "matte" : "matte metallic (frozen)";
    case 237: {   // 1.89: the weather's kind
        static char b[96];
        if (c <= 0) return "by hand (rain, clouds below)";
        int k = c - 1 < kWxPhaseN ? c - 1 : kWxPhaseN - 1;
        sprintf(b, "%s%s", kWxPhases[k].name, g_p[P_WX + 3].v > 0.5f ? "   (by itself)" : "");
        return b;
    }
    case P_SKY + 12: { static const char* w[] = { "custom", "clear", "fair (cumulus)", "cloudy", "overcast", "storm", "cirrus" }; return w[c < 0 ? 0 : c > 6 ? 6 : c]; }
    }
    return 0;
}

// the views, in groups, for the U list
struct ViewItem { int view; const char* group; };
static const ViewItem kViewList[] = {
    { 0, "picture" }, { 1, "picture" }, { 24, "picture" },
    { 4, "shadows" }, { 33, "shadows" }, { 5, "shadows" }, { 2, "shadows" }, { 16, "shadows" }, { 17, "shadows" }, { 18, "shadows" },
    { 3, "light" }, { 7, "light" }, { 21, "light" }, { 22, "light" }, { 23, "light" }, { 8, "light" }, { 6, "light" },
    { 19, "air" }, { 20, "air" },
    { 25, "surfaces" }, { 26, "surfaces" }, { 27, "surfaces" }, { 34, "surfaces" }, { 35, "surfaces" }, { 36, "surfaces" }, { 37, "surfaces" }, { 38, "surfaces" },
    { 28, "reflections" }, { 29, "reflections" }, { 30, "reflections" }, { 31, "reflections" }, { 32, "reflections" },
    { 42, "traffic" },   // (dev.58m)
};
static const int kViewListCount = sizeof(kViewList) / sizeof(kViewList[0]);
static bool g_viewPicker;
static int ViewListPos() { for (int i = 0; i < kViewListCount; ++i) if (kViewList[i].view == g_view) return i; return 0; }

// ---- lines of coloured pieces (dev.33: UTF-8; f 1 bold, 2 the symbol font (icons, sliders: whole cells wide);
// hl: the selected row's bar behind it)
struct MSeg { char t[240]; COLORREF c; unsigned char f; };
struct MLine { MSeg s[10]; int n; short bar; bool hl; unsigned char col; };   // (col: dev.35 0 full width, 1 the sections, 2 the open one)   // (bar: 1.98c a colour strip drawn under a setting: its parameter)
static MLine g_ml[110];
static int g_mlN;
static unsigned char g_mcol;   // dev.35: the column new lines go to
static void MNew() { if (g_mlN < 110) { g_ml[g_mlN].n = 0; g_ml[g_mlN].bar = 0; g_ml[g_mlN].hl = false; g_ml[g_mlN].col = g_mcol; ++g_mlN; } }
static void MSegAddV(COLORREF c, unsigned char f, const char* fmt, va_list ap)
{
    if (!g_mlN) MNew();
    MLine& L = g_ml[g_mlN - 1];
    if (L.n >= 10) return;
    _vsnprintf(L.s[L.n].t, sizeof(L.s[0].t) - 1, fmt, ap);
    L.s[L.n].t[sizeof(L.s[0].t) - 1] = 0;
    L.s[L.n].c = c;
    L.s[L.n].f = f;
    ++L.n;
}
static void MSegAdd(COLORREF c, const char* fmt, ...) { va_list ap; va_start(ap, fmt); MSegAddV(c, 0, fmt, ap); va_end(ap); }
static void MSegSym(COLORREF c, const char* fmt, ...) { va_list ap; va_start(ap, fmt); MSegAddV(c, 2, fmt, ap); va_end(ap); }
static void MSegBold(COLORREF c, const char* fmt, ...) { va_list ap; va_start(ap, fmt); MSegAddV(c, 1, fmt, ap); va_end(ap); }
#define MLINE(c, ...) do { MNew(); MSegAdd(c, __VA_ARGS__); } while (0)

static const COLORREF C_TITLE = RGB(245, 245, 245), C_ON = RGB(90, 225, 120), C_OFF = RGB(235, 95, 85), C_GROUP = RGB(110, 190, 255),
                      C_ITEM = RGB(205, 205, 205), C_SEL = RGB(255, 215, 90), C_HINT = RGB(135, 165, 195), C_DIM = RGB(125, 125, 125),
                      C_MSG = RGB(255, 190, 110), C_OBJ = RGB(240, 160, 90), C_EXP = RGB(255, 160, 40),
                      C_NEW = RGB(80, 235, 90),    // (1.99: the new settings' dot)
                      C_BAR = RGB(95, 170, 255), C_SUB = RGB(150, 150, 175), C_HELP = RGB(185, 205, 225);   // (dev.33)
static const COLORREF C_HL = RGB(66, 56, 20);   // (dev.33: the selected row's bar)

// dev.33: each group's icon (the symbol font): the menu, the sections, DroneCam
static const char* GroupIcon(int g)
{
    static const char* k[] = { "\xE2\x98\x80", "\xE2\x98\x81", "\xE2\x98\x82", "\xE2\x97\x90", "\xE2\x97\x8D", "\xE2\x89\x8B", "\xE2\x97\x88",
                               "\xE2\x89\x88", "\xE2\x96\xA6", "\xE2\x9C\xA6", "\xE2\x97\x89", "\xE2\x98\x94", "\xE2\x9D\x80", "\xE2\x9C\xBA" };
    if (g <= 0) return "\xE2\x9A\x99";            // the menu: a gear
    if (g == 1 + kSecN) return "\xE2\x9C\x88";    // DroneCam: a plane
    return g - 1 < (int)(sizeof(k) / sizeof(k[0])) ? k[g - 1] : "\xE2\x97\x8F";
}
// a slider: where v sits between the setting's ends (10 cells)
static void MSlider(const Param& P, float v, bool dim)
{
    float t = P.mx > P.mn ? (v - P.mn) / (P.mx - P.mn) : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    int f = (int)(t * 10 + 0.5f);
    char a[64] = "", b[64] = "";
    for (int i = 0; i < f; ++i) strcat(a, "\xE2\x94\x81");       // heavy line
    for (int i = f; i < 10; ++i) strcat(b, "\xE2\x94\x80");      // light line
    MSegSym(C_DIM, "  ");
    if (f) MSegSym(dim ? C_DIM : C_BAR, "%s", a);
    if (f < 10) MSegSym(C_DIM, "%s", b);
}
// a long text in lines of at most w characters (at spaces)
static void MWrap(COLORREF c, const char* s, int w, int maxLines, const char* indent)
{
    char line[400];
    int lines = 0;
    while (*s && lines < maxLines) {
        int n = 0, i = 0, lastSp = -1;
        for (; s[i]; ++i) {
            if (((unsigned char)s[i] & 0xC0) != 0x80) { if (n == w) break; ++n; }
            if (s[i] == ' ') lastSp = i;
        }
        int cut = s[i] && lastSp > 0 ? lastSp : i;
        if (cut > 390) cut = 390;
        memcpy(line, s, cut); line[cut] = 0;
        MLINE(c, "%s%s", indent, line);
        s += cut;
        while (*s == ' ') ++s;
        ++lines;
    }
}

static int g_menuWin = 26;   // dev.34: rows an open section shows (UpdateText shrinks it so the help fits)

// dev.34: a value with as many decimals as its step (0.012 was shown 0.01), none for whole ones
static const char* ValueText(const Param& P, float v)
{
    static char b[4][32]; static int k; char* o = b[k++ & 3];
    int d = P.step >= 0.999f ? 0 : P.step >= 0.099f ? 1 : P.step >= 0.0099f ? 2 : 3;
    while (d < 3 && fabsf(v * powf(10.0f, (float)d) - floorf(v * powf(10.0f, (float)d) + 0.5f)) > 0.02f) ++d;
    sprintf(o, "%.*f", d, v);
    return o;
}

static void BuildMenu()
{
    g_mlN = 0;
    g_mcol = 0;
    // ---- title
    MNew();
    MSegBold(C_TITLE, "NewLook " NL_VERSION "  ");
    MSegAdd(g_enabled ? C_ON : C_OFF, "%s", L(g_enabled ? "[ ON ]" : "[ OFF - the game's own picture ]"));
    MSegAdd(C_DIM, "  Y      ");
    MSegAdd(C_TITLE, "%s", L("view: "));
    MSegAdd(g_view ? C_SEL : C_ITEM, "%d %s", g_view, kViews[g_view]);   // (1.98c: with its number)
    MSegAdd(C_DIM, "%s", L("  (U: list)"));
    if (g_lampMsg[0]) MLINE(C_MSG, "%s", g_lampMsg);
    if (!g_viewPicker) {   // (1.99: what the dots mean)
        MNew();
        MSegSym(C_NEW, "\xE2\x97\x8F");
        MSegAdd(C_DIM, "%s", L(" new since 1.98    "));
        MSegSym(C_EXP, "\xE2\x97\x8F");
        MSegAdd(C_DIM, "%s", L(" experimental"));
    }
    MNew();

    bool editSel = g_view == 24 && (g_lampSel >= 0 || g_zoneSel >= 0);   // I/O/K/L work on the selected lamp / zone
    if (g_viewPicker) {
        // ---- the view list
        MLINE(C_GROUP, "VIEWS   [I/O] choose (shown at once)   [U] close");
        const char* last = "";
        int pos = ViewListPos();
        for (int i = 0; i < kViewListCount; ++i) {
            if (strcmp(last, kViewList[i].group)) { MLINE(C_DIM, "  %s", kViewList[i].group); last = kViewList[i].group; }
            MLINE(i == pos ? C_SEL : C_ITEM, "    %s %2d %s", i == pos ? ">" : " ", kViewList[i].view, kViews[kViewList[i].view]);
        }
    } else {
        // ---- parameters, in groups (the selected one's group open). 1.96: group 0 the menu and quality (always shown),
        // then the sections: simple, the switch line with its main settings under it when selected; advanced, a heading
        // per section, its every setting (with sub-headings) when selected. dev.33: icons, sliders, the selected row's
        // bar, then what the selected setting does (in the menu's language)
        int selGroup = editSel ? -1 : g_orderGroup[g_sel % g_orderCount];
        int selP = editSel ? -1 : SelIdx();
        bool adv = MenuAdv();
        for (int gI = 0; gI < g_groupCount; ++gI) {
            short rows[128];
            int n = GroupRows(gI, rows);
            bool open = gI == selGroup;
            int s = gI - 1;
            bool dc = s == kSecN;   // (dev.24: DroneCam's group)
            const char* gName = L(dc ? kDcName : s >= 0 ? kSec[s].name : "");
            bool secOn = s < 0 || (dc ? g_p[P_DC0].v > 0.5f : g_p[P_SEC0 + s].v > 0.5f);
            g_mcol = adv ? 1 : 0;   // (dev.36: the menu's own rows on the left too: the right column starts at the top)
            if (s == 0 && adv) MNew();
            if (s >= 0 && adv) {
                // dev.35: two columns: the sections on the left, the open one's settings (and the help) on the right
                g_mcol = 1;
                MNew();
                if (open) g_ml[g_mlN - 1].hl = true;
                MSegSym(open ? C_SEL : C_GROUP, open ? "\xE2\x96\xB8" : " ");
                MSegSym(secOn ? C_GROUP : C_DIM, "%s", GroupIcon(gI));
                MSegBold(open ? C_SEL : C_GROUP, " %s", Pad(gName, 36));
                if (s == kExpSection) MSegSym(C_EXP, "\xE2\x97\x8F"); else MSegAdd(C_DIM, " ");
                MSegAdd(secOn ? C_ON : C_OFF, " %s", L(secOn ? "ON" : "OFF"));
                if (!open) continue;
                g_mcol = 2;
                MNew();
                MSegSym(C_BAR, "%s", GroupIcon(gI));
                MSegBold(C_TITLE, " %s", gName);
                MSegAdd(secOn ? C_ON : C_OFF, "   %s", L(secOn ? "ON" : "OFF"));
                if (!dc && g_qbCost[s] > -1e8f) MSegAdd(g_qbCost[s] > 2 ? C_OFF : C_DIM, "   %s", QbCostText(s));
                MNew(); MNew();
            }
            if (s == 0 && !adv) MNew();   // (a gap after the menu and quality)
            // a long section: the rows round the selection
            int selRow = 0;
            for (int k = 0; k < n; ++k) if (rows[k] == selP) selRow = k;
            int first = 0, last = n;
            int W = g_menuWin;
            if (open && n > W) { first = selRow - W / 2 < 0 ? 0 : selRow - W / 2; last = first + W < n ? first + W : n; if (last - first < W) first = last - W < 0 ? 0 : last - W; }
            if (first > 0) MLINE(C_DIM, "        ... %d %s", first, L("more above"));
            for (int k = first; k < last; ++k) {
                int idx = rows[k];
                bool head = s >= 0 && k == 0 && !adv;   // the simple view's switch line: the section's name
                if (!head && !open && s >= 0) break;
                if (idx < 0) { MNew(); MSegAdd(C_SUB, "      "); MSegSym(C_SUB, "\xE2\x94\x80\xE2\x94\x80"); MSegBold(C_SUB, " %s ", L(kSubHeads[-1 - idx])); MSegSym(C_SUB, "\xE2\x94\x80\xE2\x94\x80");
                    if (idx == H_DCTRAIL && g_trCarId) {   // (dev.51: which car's settings these are)
                        char nm[64];
                        if (g_trCarName[0]) _snprintf(nm, sizeof(nm) - 1, "%s", g_trCarName); else _snprintf(nm, sizeof(nm) - 1, "%08X", g_trCarId);
                        nm[sizeof(nm) - 1] = 0;
                        MSegAdd(C_SUB, Ru() ? "  машина %s: %s" : "  car %s: %s", nm,
                                g_trCarOwn ? (Ru() ? "свои настройки" : "its own settings") : (Ru() ? "общие (изменишь - станут её)" : "the general ones (a change makes them its own)"));
                    }
                    continue; }
                bool sel = idx == selP;
                const Param& P = g_p[idx];
                float uv = UserValue(idx);
                bool dim = !secOn && SecOf(idx) < 0 && idx != P_DC0;   // (a switched-off section's settings: grey, their own values)
                MNew();
                if (sel) g_ml[g_mlN - 1].hl = true;
                if (head) {
                    MSegAdd(sel ? C_SEL : C_GROUP, "%s ", sel ? ">" : " ");
                    MSegSym(secOn ? C_GROUP : C_DIM, "%s", GroupIcon(gI));
                    MSegBold(sel ? C_SEL : C_GROUP, " %s ", Pad(gName, 38));
                }
                else if (SecOf(idx) >= 0) MSegAdd(sel ? C_SEL : C_ITEM, "  %s %s", sel ? ">" : " ", Pad(L("the whole section"), 40));
                else {
                    if (s < 0 && !adv) { MSegSym(C_GROUP, "%s", GroupIcon(0)); MSegAdd(C_ITEM, " "); }
                    const char* ind = adv || s < 0 ? "  " : "      ";
                    if (int dot = ParamDot(idx)) { MSegAdd(C_DIM, "%.*s", (int)strlen(ind) - 2, ind); MSegSym(dot == 2 ? C_EXP : C_NEW, "\xE2\x80\xA2"); ind = ""; }
                    MSegAdd(sel ? C_SEL : dim ? C_DIM : C_ITEM, "%s%s %s", ind, sel ? ">" : " ", Pad(LabelOf(idx, adv ? P.label : SimpleLabel(idx)), adv && s < 0 ? 30 : 39));   // (dev.34: wider, a gap before the value)
                }
                const char* ch = ChoiceText(idx, uv);
                if (ch) {
                    bool isOff = !strcmp(ch, "OFF"), isOn = !strncmp(ch, "ON", 2);
                    MSegAdd(dim ? C_DIM : isOff ? C_OFF : isOn ? C_ON : (sel ? C_SEL : C_ITEM), "%s", L(ch));
                } else {
                    char vb[32];
                    strcpy(vb, ValueText(P, uv));
                    MSegAdd(dim ? C_DIM : sel ? C_SEL : C_ITEM, "%s", Pad(vb, 7));
                    if (!head && SecOf(idx) < 0) MSlider(P, uv, dim);
                }
                if (head && !dc && g_qbCost[s] > -1e8f) MSegAdd(g_qbCost[s] > 2 ? C_OFF : C_DIM, "   %s", QbCostText(s));
                if (!head && uv != P.def && SecOf(idx) < 0 && idx != P_QUALITY && idx != P_MENU_ADV && idx != P_LANG) MSegAdd(C_DIM, "   (%s %s)", L("default"), ValueText(P, P.def));
                if (dim && SecKilling(idx) >= 0) MSegAdd(C_DIM, "%s", L("   (the section is off)"));
                if (adv && idx >= 287 && idx <= 289 && g_p[285].v > 0.5f) { MNew(); g_ml[g_mlN - 1].bar = (short)idx; MSegAdd(C_DIM, " "); }   // (1.98c: its colour strip)
                if (adv && g_bench[idx].valid) {
                    const BenchRes& r = g_bench[idx];
                    double c = r.on - r.off;
                    if (fabs(c) < r.noise) MSegAdd(C_DIM, "   bench: under the noise (%.2f ms)", r.noise);
                    else MSegAdd(c > 1.0 ? C_OFF : C_DIM, "   bench %+.2f ms%s", c, r.bound ? "" : " (or more)");
                }
                if (g_ppCostOk[idx][0] || g_ppCostOk[idx][1]) {   // 1.98c: the pass profile's (Ctrl+Shift+B): what it costs
                    char b[120], *q = b;
                    float most = 0;
                    q += sprintf(q, "   costs:");
                    for (int d = 0; d < 2; ++d) {
                        if (!g_ppCostOk[idx][d]) continue;
                        float c = g_ppCost[idx][d], e = g_ppCostErr[idx][d];
                        if (c > most) most = c;
                        if (fabsf(c) <= e * 1.5f) q += sprintf(q, " %s ~0", d ? "night" : "day");
                        else q += sprintf(q, " %s %.2f ms", d ? "night" : "day", c);
                    }
                    MSegAdd(most > 1.0f ? C_OFF : C_DIM, "%s", b);
                }
            }
            if (last < n && open) MLINE(C_DIM, "        ... %d %s", n - last, L("more below"));
        }
        int hw = adv ? 60 : 100;   // (dev.36: under the sections, on the left)
        if (adv) g_mcol = 1;
        // ---- dev.33: what the selected setting does (its words in the menu's language, its range), else the section
        MNew();
        MNew();
        MSegSym(C_DIM, "\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80"
                       "\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80");
        bool secHead = selP >= 0 && (SecOf(selP) >= 0 || selP == P_DC0);
        const char* help = selP >= 0 && !secHead ? HelpOf(selP) : 0;
        if (selP >= 0 && !secHead) {
            const Param& P = g_p[selP];
            MNew();
            MSegSym(C_BAR, "\xE2\x93\x98");
            MSegBold(C_TITLE, " %s", LabelOf(selP, P.label));
            if (help) MWrap(C_HELP, help, hw, adv ? 7 : 3, "    ");
            if (!ChoiceText(selP, UserValue(selP)))
                MLINE(C_DIM, "    %s %g .. %g   %s %g   %s %g", L("range"), P.mn, P.mx, L("step"), P.step, L("default"), P.def);
        } else if (selGroup > kSecN) {
            MNew(); MSegSym(C_BAR, "%s", GroupIcon(selGroup)); MSegBold(C_TITLE, " %s", L(kDcName));
            MWrap(C_HELP, L(kDcHint), hw, adv ? 7 : 3, "    ");
        } else if (selGroup > 0) {
            MNew(); MSegSym(C_BAR, "%s", GroupIcon(selGroup)); MSegBold(C_TITLE, " %s", L(kSec[selGroup - 1].name));
            MWrap(C_HELP, L(kSec[selGroup - 1].hint), hw, adv ? 7 : 3, "    ");
        }
        g_mcol = 0;
        // 1.96: the game's own anti-aliasing draws the picture larger (2x: 2560x2880 for 2560x1440): every effect costs that much more
        if (g_bbW && g_bbH && g_rtW && (double)g_rtW * g_rtH > 1.3 * g_bbW * g_bbH) {
            double x = (double)g_rtW * g_rtH / ((double)g_bbW * g_bbH);
            MLINE(C_MSG, "The game's anti-aliasing is ON: it draws %ux%u for a %ux%u screen (x%.1f the pixels): every effect costs x%.1f.", g_rtW, g_rtH, g_bbW, g_bbH, x, x);
            MLINE(C_MSG, "    Turned off in the game's graphics options: much faster.");
        }
    }

    if (g_carEditOn) { MNew(); MLINE(C_OBJ, "%s", g_carEditMsg); }

    // ---- the selected lamp / zone (lamp editor)
    if (g_view == 24) {
        MNew();
        if (g_lampSel >= 0 && g_lampSel < g_mapCount) {
            const MapLamp& L = g_map[g_lampSel];
            MLINE(C_OBJ, "LAMP %d   at %.1f %.1f %.1f", g_lampSel + 1, L.p[0], L.p[1], L.p[2]);
            for (int q = 0; q < 5; ++q) {
                char v[96];
                if (q == 0) sprintf(v, "%s", L.group < 0 ? "custom (own colour)" : g_presets[L.group].name);
                else if (q == 1) sprintf(v, "%.0f%s", g_selHue, L.group >= 0 ? "   (set by the group)" : "");
                else if (q == 2) sprintf(v, "%.2f%s", g_selSat, L.group >= 0 ? "   (set by the group)" : "");
                else if (q == 3) sprintf(v, "%.2f%s", g_selPow, L.group >= 0 ? "   (set by the group)" : "");
                else if (L.channel) sprintf(v, "%d   (cut by zones of channel %d and zones for all)", L.channel, L.channel);
                else sprintf(v, "0   (cut only by zones for all lamps)");
                MLINE(q == g_lampProp ? C_SEL : C_ITEM, "  %s %-14s %s", q == g_lampProp ? ">" : " ", kLampProps[q], v);
            }
            if (L.hasObj) {
                static const char* st[] = { "-", "looking for it in the game's memory", "found, standing", "KNOCKED DOWN", "knocked down, gone" };
                MLINE(C_ITEM, "    tied to the object at %.1f %.1f %.1f: %s", L.obj[0], L.obj[1], L.obj[2], st[L.propState >= 0 && L.propState <= 4 ? L.propState : 0]);
            } else MLINE(C_DIM, "    not tied to an object");
        } else if (g_zoneSel >= 0 && g_zoneSel < g_zoneCount) {
            const Zone& Z = g_zone[g_zoneSel];
            MLINE(C_OBJ, "ZONE %d   at %.1f %.1f %.1f   (light from outside does not get in)", g_zoneSel + 1, Z.c[0], Z.c[1], Z.c[2]);
            float v[5] = { Z.h[0], Z.h[1], Z.h[2], Z.yaw, Z.soft };
            for (int q = 0; q < 5; ++q) MLINE(q == g_zoneProp ? C_SEL : C_ITEM, "  %s %-22s %.1f", q == g_zoneProp ? ">" : " ", kZoneProps[q], v[q]);
            if (Z.channel) MLINE(g_zoneProp == 5 ? C_SEL : C_ITEM, "  %s %-22s %d   (lamps with a white ring)", g_zoneProp == 5 ? ">" : " ", kZoneProps[5], Z.channel);
            else MLINE(g_zoneProp == 5 ? C_SEL : C_ITEM, "  %s %-22s all lamps", g_zoneProp == 5 ? ">" : " ", kZoneProps[5]);
        } else MLINE(C_DIM, "nothing selected - put the red cross on a lamp dot or a zone square and click");
        MLINE(C_ITEM, "in the cross: %s%s%s", g_tgtDel >= 0 ? "map lamp (red ring)  " : "", g_tgtAdd >= 0 ? "found lamp (white ring)" : "",
              g_tgtDel < 0 && g_tgtAdd < 0 ? (g_aim[3] > 0.5f ? "a surface" : "nothing") : "");
        if (g_obConnect || strcmp(g_obStatus, "off")) MLINE(g_obConnect ? C_SEL : C_ITEM, "object tools: %s%s", g_obConnect ? "CONNECT - click the object | " : "", g_obStatus);
    }

    // ---- the world editor (worldedit.inc)
    if (g_weOn) {
        MNew();
        if (g_weSetN > 1) MLINE(C_OBJ, "%d SELECTED (moved / turned / scaled / hidden together; the last picked:)", g_weSetN);
        if (g_weSel) {
            const WeEdit* e = WeFind(g_weSel);
            MLINE(C_OBJ, "%s at %.2f %.2f %.2f%s%s", g_weSelIsPart ? "PIECE of the object" : "OBJECT", g_weSelT[0], g_weSelT[1], g_weSelT[2], e && e->hidden ? "   HIDDEN" : "",
                  g_weSelSeen + 2 < g_frame ? "   (not drawn now)" : "");
            if (e && WeIsMoved(*e)) MLINE(C_ITEM, "  moved %.2f %.2f %.2f m   turned %.0f deg   scale %.2f", e->off[0], e->off[1], e->off[2], e->yaw, e->scale);
        } else MLINE(C_DIM, "nothing selected - put the red cross on an object and click (LMB)");
        MLINE(C_ITEM, "world edits: %d (%d hidden, %d moved)%s%s", g_weN, g_weHidden, g_weMoved, g_weApply ? "" : "   EDITS OFF (Home)",
              g_weShowHidden ? "   hidden ones SHOWN in red (Ins)" : "");
    }

    // ---- keys
    MNew();
    if (g_weOn) {
        MLINE(C_HINT, "world editor: LMB pick the object / drag the arrows and the ring   MMB pick one piece of it   Ctrl+LMB / Ctrl+MMB add / remove");
        MLINE(C_HINT, "              Del hide / show (a copy: delete)   Ctrl+D copy (props: worldtools\\bake.bat puts them in the game)");
        MLINE(C_HINT, "              +/- scale   [ ] turn 15 deg (Shift: 1)");
        MLINE(C_HINT, "              Backspace reset   Ins show hidden   Home edits on/off   Ctrl+Z undo  Ctrl+Y redo (%d / %d)   Ctrl+J close",
              g_weUndoN, g_weRedoN);
    }
    if (g_viewPicker) MLINE(C_HINT, "keys: I/O choose a view   U close");
    else if (editSel) MLINE(C_HINT, "keys: I/O pick a value   K/L change   arrows/squares/ring: hold LMB and move the mouse   Del delete");
    else if (!MenuAdv()) {
        MLINE(C_HINT, "%s", L("keys: I/O select   K/L change   Shift+I/O next section   J default   H save   P hide menu   Y the mod on / off"));
        MLINE(C_HINT, "%s", L("      Ctrl+B benchmark: what costs how much here, day and night (2-3 min; park the car, hands off; B stops)"));
    } else {
        MLINE(C_HINT, "%s", L("keys: I/O select   Shift+I/O section   K/L change   J default   H save all   P hide   Shift+P reload   Shift+U capture   U views"));
        MLINE(C_HINT, "%s", L("bench: Ctrl+B quick (sections, 2-3 min)   Ctrl+Shift+B passes (3 min)   Shift+B the selected setting   B stops"));
    }
    if (g_view == 24) {
        MLINE(C_HINT, "editor: LMB select / drag   Shift+J or Del delete");
        MLINE(C_HINT, "        Shift+O tie the lamp to an object   Shift+I post template   Shift+B zone   Shift+T shadow research");
        MLINE(C_HINT, "        Ctrl+Z undo  Ctrl+Y redo  (%d / %d)   Ctrl+C copy lamp   Ctrl+V paste   Ctrl+Shift+V paste to lamps within 30 m",
              g_undoN, g_redoN);
    }

    // ---- load (grey, last)
    MNew();
    char pt[512];
    ProfText(pt);
    char* nl = strchr(pt, '\n');
    if (nl) {
        *nl = 0;
        char* l2 = nl + 1;
        char* e = strchr(l2, '\n');
        if (e) *e = 0;
        MLINE(C_DIM, "%s", pt);
        if (MenuAdv()) MLINE(C_DIM, "%s", l2);
    }
    for (int q = 0; q < 3; ++q) if (g_qbSummary[q][0]) MLINE(g_qbPhase >= 0 ? C_MSG : q ? C_DIM : C_ITEM, "%s", g_qbSummary[q]);
    if (!MenuAdv()) { if (g_compileError[0]) MLINE(C_OFF, "HLSL: %.120s", g_compileError); return; }
    MLINE(C_DIM, "lamps: %d found, %d in map, %d lit now   templates %d, auto %d added / %d tied   zones %d", g_lampCount, g_mapCount, g_lampUse,
          g_tplCount, g_autoAdded, g_autoTied, g_zoneCount);
    if (g_benchMod.valid) MLINE(C_DIM, "bench: the whole mod costs %+.2f ms of GPU frame (%.2f -> %.2f ms)", g_benchMod.on - g_benchMod.off, g_benchMod.off, g_benchMod.on);
    MLINE(C_DIM, "lamp shadow maps: %u faces drawn, %u objects drawn last frame (of %u)", g_lsFacesMade, g_lsLastDraws, g_lsLastIdx);
    if (g_wxRain >= 0)   // 1.82
        MLINE(C_DIM, "weather: rain %.2f (to %.2f), clouds %.2f (to %.2f), wet ground %.2f, puddles %.2f%s%s%s", g_wxRain, g_wxRainTo, g_wxCloud, g_wxCloudTo,
              g_wxWet, g_wxPuddle, g_p[P_WX + 3].v > 0.5f || g_p[P_WX_KIND].v > 0.5f ? "   going to: " : "",
              g_p[P_WX + 3].v > 0.5f || g_p[P_WX_KIND].v > 0.5f ? kWxPhases[g_wxPhase].name : "",
              g_p[P_WX + 3].v > 0.5f && g_wxPhaseLeft > 0 ? " (by itself)" : "");
    MLINE(C_DIM, "hitches (frames over 50 ms) since the last log line: %u (%u with our effects off), the worst %.0f ms (%.0f of it the game's own / not hooked)",
          g_htHitches, g_htHitchesOff, g_htWorst, g_htWorstRest);   // 1.81d (hitch.inc; the log has each one's parts)
    if (g_compileError[0]) MLINE(C_OFF, "HLSL: %.120s", g_compileError);
    else if (!g_sunCount && g_lastReject[0]) MLINE(C_OFF, "skipped: %s", g_lastReject);
}
