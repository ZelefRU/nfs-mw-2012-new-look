// ---------------------------------------------------------------- 1.96: sections, quality presets
// Each part of the mod is a section with its own switch (a parameter: Sec<Name> in the ini). Off: the settings that
// switch its effects off (its "kill" list) are set to their off values and the player's own values are kept aside:
// the menu shows them, the ini saves them, turning the section on puts them back. Enforced every frame (SecEnforce):
// the weather drives some of them (the haze, the wet ground) and would bring them back.
// The quality presets set the settings that cost (resolutions, reach, budgets, the costly extras); High = the
// defaults. Changing one of them by hand: Custom (its values kept: going back to Custom brings them back).
static const int P_QUALITY = 240, P_MENU_ADV = 241, P_SEC0 = 242, P_SEC_CARS = 719;   // (2.2.0-dev.464: CARS' switch: 719, not in the row)
enum { S_TIME, S_SKY, S_WX, S_SHADOW, S_AO, S_AIR, S_REFL, S_WET, S_MAT, S_LAMPS, S_CARL, S_RAIN, S_WIND, S_LOOK, S_CARS, kSecN };   // (2.2.0-dev.464: + S_CARS)
static int SecP(int s) { return s == S_CARS ? P_SEC_CARS : P_SEC0 + s; }   // a section's switch (2.2.0-dev.464)
// rows of a menu group: >= 0 a parameter, < 0 a sub-heading (kSubHeads[-1 - row])
static const char* kSubHeads[] = {
    "clock", "the sun", "night", "debug", "look", "quality (what it costs)", "by hand (Weather now: by hand)", "the ground",
    "our shadow maps", "softness", "the game's shadow maps (when ours are off)", "contact shadows", "test", "ambient light",
    "ambient occlusion (near)", "sky occlusion (large)", "bounce light", "by the time of day", "the reflected sky",
    "noise / sparkle (find what makes it)", "puddles: small mirrors", "puddles: big, matte", "lighting model", "relief",
    "parallax", "shadows", "posts", "lamp groups (the map's lamps by kind)", "the player's car", "traffic",
    "the aimed car's lights moved (fix a car model)", "falling", "on the lens", "on the car", "light", "colour", "detail",
    "lens", "anti-aliasing (ours: FXAA, heavy)", "season",
    // dev.33: DroneCam's
    "the drone", "pilot (RealDrone)", "drift", "distance, crash", "cop scene", "nitro: the look", "nitro: the zoom",
    "nitro: kinds, curve", "shakes", "idle camera", "tail-light trails", "tyre smoke", "nitro plate", "traffic paths",
    "photo mode (the ' key: DroneCam's free camera)", "camera", "depth of field", "motion blur", "screen", "lightning", "sound", "the kinds (edit them; saved in NewLook_weather.txt)",
    // 2.2.0-dev.464: the regrouped menu
    "far mountains", "clouds", "the night sky", "the game's clouds", "haze", "the sun and shafts", "screen reflections", "the game's reflections", "water", "wet ground", "puddles: where", "spray from the wheels", "grass", "glow", "where they shine", "the game's lamps and effects", "on the car: drops", "on the car: running drops", "on the car: rivulets", "on the car: glints", "on the car: drying, glass", "wind", "spring", "autumn", "winter", "star filter", "lens smear", "headlight ray bursts", "special modes", "finish", "paint", "reflections on the car", "light and shade on the car", "tyres", "crash replay (Crash: 2)", "billboard jump", "race finish scene", "near miss", "motion blur" };
enum { H_CLOCK = -1, H_SUN = -2, H_NIGHT = -3, H_DEBUG = -4, H_LOOK = -5, H_QUAL = -6, H_BYHAND = -7, H_GROUND = -8, H_MAPS = -9,
       H_SOFT = -10, H_GAMEMAPS = -11, H_CONTACT = -12, H_TEST = -13, H_AMB = -14, H_AO = -15, H_SKYOCC = -16, H_BOUNCE = -17,
       H_BYTIME = -18, H_RSKY = -19, H_NOISE = -20, H_PSMALL = -21, H_PBIG = -22, H_MODEL = -23, H_RELIEF = -24, H_PARALLAX = -25,
       H_SHADOWS = -26, H_POSTS = -27, H_LGROUPS = -28, H_PLAYER = -29, H_TRAFFIC = -30, H_AIMED = -31, H_FALL = -32, H_LENS = -33,
       H_CAR = -34, H_LIGHT = -35, H_COLOUR = -36, H_DETAIL = -37, H_LENSFX = -38, H_AA = -39, H_SEASON = -40,
       H_DCDRONE = -41, H_DCPILOT = -42, H_DCDRIFT = -43, H_DCCRASH = -44, H_DCCOP = -45, H_DCNLOOK = -46, H_DCNZOOM = -47,
       H_DCNKIND = -48, H_DCSHAKE = -49, H_DCIDLE = -50, H_DCTRAIL = -51, H_SMOKE = -52, H_PLATE = -53, H_TRPATH = -54, H_PHOTO = -55, H_PHCAM = -56, H_PHDOF = -57, H_PHBLUR = -58, H_PHSCR = -59, H_LIGHTNING = -60, H_SOUND = -61, H_WXKINDS = -62,
       H_FAR = -63, H_CLOUDS = -64, H_NIGHTSKY = -65, H_GAMECLOUDS = -66, H_HAZE = -67, H_SUNSHAFTS = -68, H_SSRGEN = -69, H_GAMEREFL = -70, H_RIVER = -71, H_WETGROUND = -72, H_PWHERE = -73, H_SPRAY = -74, H_GRASS = -75, H_GLOW = -76, H_WHERE = -77, H_GAMELAMPS = -78, H_CARDROPS = -79, H_CARRUN = -80, H_RIVULETS = -81, H_GLINTS = -82, H_CARDRY = -83, H_WIND = -84, H_SPRING = -85, H_AUTUMN = -86, H_WINTER = -87, H_STAR = -88, H_SMEAR = -89, H_BURST = -90, H_SPECIAL = -91, H_FINISH = -92, H_PAINT = -93, H_CARREFL = -94, H_CARLIGHT = -95, H_TYRES = -96, H_DCREPLAY = -97, H_DCBB = -98, H_DCFIN = -99, H_DCNM = -100, H_MBLUR = -101 };

struct SecDef {
    const char* name;            // in both views
    const char* hint;            // one line under the menu: what it is, what off saves
    short kill[6]; float killV[6]; short nk;
    short simple[4]; short ns;   // the simple view: under its switch
    short adv[112]; short na;   // (2.2.0-dev.179: 64 -> 80; dev.264: 96)     // the advanced view: every setting of it, with sub-headings (the switch first, added)
};
// (2.0.0: the newer parts in their sections' kill lists too, so all off is the game alone: the far mountains' sun,
// the river's reflections, the car's city fill and paint finish, the grass, our eye adaptation)
static const SecDef kSec[kSecN] = {
    { "SUN & MOON (time of day)", "our sun and moon cross the sky by a clock (shadows turn with them); off: the game's own sun loop",
      { 135, 9, 14, 282 }, { 0, 1, 0, 0 }, 4, { 135, 138, 139, 140 }, 4,   // (1.98b: the sun's path back as its own row: the game's / ours, for showing)
      { 135, H_CLOCK, 138, 139, 140, H_SUN, 141, 142, 136, 9, 148, 14, 143, H_FAR, 282, 516, 517, 518, H_NIGHT, 137, 513, 144, 153, 154, 155, 146, 147, H_DEBUG, 145 }, 29 },   // (1.99: 270 CarTest out: a test)
    { "SKY & CLOUDS", "our sky: moving clouds with their shadows, the city's glow, stars; off: the game's sky (saves the cloud pass)",
      { 91 }, { 0 }, 1, { 103, 93, 104 }, 3,
      { 103, 93, H_CLOUDS, 100, 101, 102, 99, 236, 269, 94, 95, 496, 497, 96, H_LOOK, 301, 615, H_NIGHTSKY, 97, 98, 526, 522, 519, 520, 521, 523, 524, 525, H_GAMECLOUDS, 279, 92, H_QUAL, 495, 104, 105, 294, 256, 267, 283 }, 39 },   // (1.98: SkyTest out of the menu: the pass profile only)
    { "WEATHER", "weather that changes: rain, fog, clouds, roads getting wet and drying; off: as set by hand",
      { 208, 625 }, { 0, 0 }, 2, { 237, 211, 238, 646 }, 4,
      { 237, 646, 211, 238, 212, 691, 647, H_BYHAND, 209, 210, 216, H_GROUND, 213, 214, 215, H_LIGHTNING, 625, 626, 628, H_SOUND, 631, 635, 636, 637, 638, 639, 640, 641, 642, 643, 629, 630, H_WXKINDS, 648, 649, 650, 651, 652, 653, 654, 655, 656, 657, 658, 659, 660, 661, 662, 663, 664, 665, 666, 667, 668, 669, 670, 671, 672, 673, 674, 678, 679, 680, 681, 682, 683, 684, 685, 686, 687, 688, 689, 690, 675, 676, 677, H_DEBUG, 627, 634, 633, 632 }, 81 },   // (2.2.0-dev.346: lightning)
    { "SHADOWS", "our sun shadows: sharp near the caster, soft far, a long reach; off: the game's own (one of the costliest)",
      { 113, 43, 0, 12, 13, 134 }, { 0, 0, 0, 1, 0, 0 }, 6, { 115, 116, 114 }, 3,
      { H_MAPS, 113, 115, 116, 133, 186, 120, 616, 617, 185, 117, 134, H_SOFT, 114, 118, 119, 618, 619, 621, 622, 623, H_GAMEMAPS, 43, 3, 11, 4, 5, H_LOOK, 12, 13, H_DEBUG, 187, 620 }, 33 },   // (dev.318: + 616, 617; dev.320: + 618; dev.321: + 619; dev.322: + 620)
    { "AMBIENT OCCLUSION & BOUNCE LIGHT", "shade in corners and under things, light bounced off bright walls; off: flatter light",
      { 6, 62, 21, 8, 15, 38 }, { 0, 0, 0, 1, 0, 1 }, 6, { 6, 62, 21 }, 3,
      { H_AMB, 8, 15, 38, H_AO, 6, 7, 189, 190, H_SKYOCC, 62, 63, 188, 724, H_BOUNCE, 21, 22, 438, 24, 25, H_QUAL, 292, 295, 296, 297, 298 }, 26 },   // (2.1.0: 292 the checkerboard, 295 the lean sun pass)
    { "AIR (haze, light shafts, sun glow)", "haze in the distance, shafts of sunlight, the glow round the sun; off: clear air",
      { 16, 18, 19, 69 }, { 0, 0, 0, 0 }, 4, { 16, 19 }, 2,
      { 16, 19, H_HAZE, 17, 70, 20, H_BYTIME, 149, 150, 151, 152, H_SUNSHAFTS, 18, 706, 707, 705, H_NIGHT, 69 }, 18 },   // (2.2.0-dev.397: + 705; dev.398: + 706; dev.399: + 707)
    { "REFLECTIONS", "real reflections (screen space) on wet roads, puddles, glossy floors, car paint; off: the game's own",
      { 64, 239, 173, 280, 284 }, { 0, 0, 0, 0, 0 }, 5, { 64, 67, 265 }, 3,
      { 64, 67, 265, H_SSRGEN, 66, 165, 166, 180, 227, 257, 486, H_GAMEREFL, 239, 484, H_RSKY, 191, 193, 194, H_RIVER, 280, 281, H_QUAL, 293, 299, 300, 305, H_NOISE, 173, 168, 170, 176, 171, 169, 172, 174, H_DEBUG, 192 }, 37 },   // (2.1.0: 293 the checkerboard)
    { "WET ROADS & PUDDLES", "roads that stay wet after rain, puddles that mirror the street; off: dry (as the game's own wetness)",
      { 65, 167, 112, 177, 110 }, { 0, 0, 0, 0, 1 }, 5, { 65, 112, 177 }, 3,
      { 65, 112, 177, H_WETGROUND, 167, 175, 703, 704, 709, 734, 729, 730, 731, 110, H_PWHERE, 302, 303, 304, 306, H_PSMALL, 182, 183, 184, H_PBIG, 178, 179, 181, H_SPRAY, 533, 534, 535, 559, 536, 555, 537, 538, 539, 540, 541, 542, 543, H_DEBUG, 708 }, 43 },   // (2.2.0-dev.393: + 703; dev.395: + 704; dev.404: + 708; dev.407: + 709)
    { "MATERIALS (relief, parallax, lighting)", "depth on roads and walls, small shadows in their bumps, the light model; off: flat as the game's",
      { 121, 125, 129, 132, 261 }, { 0, 0, 0, 0, 0 }, 5, { 129, 125, 121 }, 3,
      { H_MODEL, 121, 122, 123, 124, 548, 544, 545, 725, 726, 111, H_RELIEF, 125, 126, 127, 128, H_PARALLAX, 129, 130, 131, 132, 727, 728, H_GRASS, 261, 262, 263, 264, 291, 695, 696, 697, 698, 493 }, 34 },   // (1.99: 290 GrassDebug out: a test)
    { "STREET LAMPS (night)", "the city's lamps light the streets at night, with shadows; off: the game's own baked light",
      { 26, 68 }, { 0, 0 }, 2, { 26, 39, 44 }, 3,
      { 26, 39, 44, H_LIGHT, 35, 28, 714, 457, 30, 546, 547, 469, 715, H_GLOW, 68, 453, 454, 455, 498, 499, 501, 502, 503, H_SHADOWS, 36, 468, 458, 470, 467, 465, 463, 464, 461, 466, 37, 711, 40, 514, 515, 41, 42, 259, H_WHERE, 34, 33, 456, 500, 713, 592, H_GAMELAMPS, 448, 449, 459, 451, 452, 553, 552, 551, 450, 444, 445, H_LGROUPS, 156, 157, 160, 158, 159, 161, 162, 163, 472, H_QUAL, 164, 473, 589, 258, 594, 788, 595, 596, 490, 505, 510, 512, 511, 509, 506, 507, 508, 591, 494, H_DEBUG, 504, 712, 716, 717, 718, 624, 593, 446, 447 }, 101 },   // (2.2.0-dev.423: 710 to the top group, by Quality; dev.425: + 711; dev.428: the debug ones last, own sub-heading, + 712)
    { "CAR LIGHTS", "headlight beams in the air, soft headlight shadows, the traffic's lights on the road; off: the game's",
      { 71, 73, 75, 72 }, { 0, 0, 0, 1 }, 4, { 71, 75 }, 2,
      { H_PLAYER, 72, 73, 71, 74, H_TRAFFIC, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, H_AIMED, 85, 86, 87, 88, 89, 90 }, 23 },
    { "RAIN EFFECTS", "falling rain, splashes, drops on the lens and on the player's car (with WEATHER: when it rains)",
      { 217, 220, 221, 230, 200 }, { 0, 0, 0, 0, 0 }, 5, { 217, 230, 200 }, 3,
      { H_FALL, 217, 233, 235, 226, 218, 219, 220, 221, H_LENS, 230, 228, 229, H_CARDROPS, 200, 234, 482, 483, 201, 481, 205, H_CARRUN, 202, 487, 203, 204, 478, 479, 599, 602, 603, 601, 613, 206, H_RIVULETS, 597, 598, 600, H_GLINTS, 611, 614, 612, H_CARDRY, 207, 476, 477 }, 46 },   // (2.2.0-dev.283: + the rivulets; was 28 of 31: 207, 476, 477 were not shown)
    { "WIND & SEASON", "the wind: leaves sway, the rain slants; the season: autumn's colours, fallen leaves; off: still, summer",
      { 231, 232, 307 }, { 0, 0, 0 }, 3, { 222, 231, 307 }, 3,
      { 222, 231, 307, H_WIND, 223, 224, 225, 232, H_SPRING, 527, 528, 532, 529, 530, 531, H_AUTUMN, 308, 309, 310, 311, 317, 319, 324, 313, 312, 314, 315, 316, H_WINTER, 320, 321, 322, 323, 692, 693, 694, H_DEBUG, 318 }, 38 },   // (2.1.0: + the season)
    { "COLOUR (look)", "colour grading: exposure, contrast, a film look, bloom, sharpening; off: the game's colours",
      { 45, 272, 268 }, { 0, 0, 1 }, 3, { 61, 46, 47 }, 3,
      { 61, H_LIGHT, 46, 272, 268, 273, 274, 426, 549, 275, 276, 277, 47, 106, 699, 700, 48, 49, H_COLOUR, 50, 51, 107, 108, 52, 53, 702, 733, 701, 58, H_DETAIL, 54, 732, 55, 56, H_LENSFX, 57, 59, 60, H_STAR, 562, 563, 564, 565, 566, 584, 568, 569, 567, H_SMEAR, 570, 571, 572, 573, 574, 575, 576, H_BURST, 578, 579, 580, 581, 582, 583, H_QUAL, 577, H_AA, 195, 196, H_SPECIAL, 471, H_DEBUG, 585 }, 72 },   // (2.2.0-dev.391: + 699-702)
    { "CARS (paint, tyres)", "the player's car: the paint finish (chameleon, chrome, matte...), clear coat and flakes, the sky and city in the paint, tyres; off: the game's paint",   // 2.2.0-dev.464
      { 605, 285, 586 }, { 0, 0, 0 }, 3, { 285, 605, 109 }, 3,
      { H_FINISH, 285, 286, 287, 288, 289, H_PAINT, 605, 197, 198, 199, 610, 609, 606, 608, H_CARREFL, 109, 284, 604, 607, 485, 558, H_CARLIGHT, 556, 557, 560, 561, 554, 480, 271, H_TYRES, 586, 587, 588, 590, H_SMOKE, 411, 412, 413, 415, 414 }, 41 },   // (2.2.0-dev.537: + the tyre smoke, out of every section since dev.464)
};
static bool g_qbForceRain, g_qbHold;   // (bench.inc: the quick bench's rain (weather.inc), the sun path's guard held (sunshadow.inc))
static float g_secKeep[kSecN][6];   // the player's values of a section's kill list while it is off
static bool g_secOff[kSecN];        // applied: off

static int SecOf(int p)   // the section whose switch p is (-1: none)
{
    if (p == P_SEC_CARS) return S_CARS;   // (2.2.0-dev.464)
    return p >= P_SEC0 && p < P_SEC0 + S_CARS ? p - P_SEC0 : -1;
}
// dev.24: DroneCam (version.dll) in the menu: its settings by their ini keys (ours "DC_" + its key), read from it and
// changed in it at once (DroneCam_GetParam / SetParam, DroneCam 0.22); the group only when it is there
typedef int(__cdecl* DcGetParamFn)(const char*, float*);
typedef void(__cdecl* DcSetParamFn)(const char*, float);
static DcGetParamFn g_dcGetP;
static DcSetParamFn g_dcSetP;
static bool g_dcLooked;
static bool DcOk()
{
    if (!g_dcLooked) {
        g_dcLooked = true;
        HMODULE m = GetModuleHandleA("version.dll");
        if (m) { g_dcGetP = (DcGetParamFn)GetProcAddress(m, "DroneCam_GetParam"); g_dcSetP = (DcSetParamFn)GetProcAddress(m, "DroneCam_SetParam"); }
        if (!g_dcGetP || !g_dcSetP) g_dcGetP = 0, g_dcSetP = 0;
    }
    return g_dcGetP != 0;
}
static int DcIdx(int p) { return (p >= P_DC0 && p < P_DC0 + P_DC_N) || (p >= P_DC2 && p < P_DC2 + P_DC2_N) || (p >= P_DC3 && p < P_DC3 + P_DC3_N) || (p >= P_DC4 && p < P_DC4 + P_DC4_N) || (p >= P_DC5 && p < P_DC5 + P_DC5_N) ? p - P_DC0 : -1; }   // (2.2.0-dev.516: + the crash replay)   // (dev.36: two ranges; 2.2.0: three)   // (dev.36: two ranges)
static void DcPull()
{
    if (!DcOk()) return;
    static const short kR[5][2] = { { P_DC0, P_DC_N }, { P_DC2, P_DC2_N }, { P_DC3, P_DC3_N }, { P_DC4, P_DC4_N }, { P_DC5, P_DC5_N } };
    for (int r = 0; r < 5; ++r) for (int q = 0; q < kR[r][1]; ++q) {
        Param& P = g_p[kR[r][0] + q];
        float v;
        if (g_dcGetP(P.key + 3, &v)) P.v = v < P.mn ? P.mn : v > P.mx ? P.mx : v;
    }
}
static void DcPush(int p) { if (DcOk() && DcIdx(p) >= 0) g_dcSetP(g_p[p].key + 3, g_p[p].v); }
static const char* kDcName = "DRONE CAM (DroneCam's camera)";
static const char* kPhName = "PHOTO (the free camera, the ' key)";
static const char* kPhHint = "the free camera (' key) as a photo camera: time stops, the HUD hides, a panel shows the values; depth of field and motion blur. Keys: ESDF move, R / Space up, A down, the wheel speed, Ctrl+E / D zoom, Ctrl+S / F roll, G time";
static const char* kDcHint = "the chase camera as a drone (DroneCam, version.dll): its own settings, saved in DroneCam.ini at once";

// the player's own value of a parameter (kept aside while its section is off)
static float* UserVal(int p)
{
    for (int s = 0; s < kSecN; ++s)
        if (g_secOff[s])
            for (int k = 0; k < kSec[s].nk; ++k) if (kSec[s].kill[k] == p) return &g_secKeep[s][k];
    return &g_p[p].v;
}
static float UserValue(int p) { return *UserVal(p); }
// the section of a parameter's kill list (-1: none)
static int SecKilling(int p)
{
    for (int s = 0; s < kSecN; ++s)
        for (int k = 0; k < kSec[s].nk; ++k) if (kSec[s].kill[k] == p) return s;
    return -1;
}
// every frame (and after the keys, the ini): each section as its switch says
static void SecEnforce()
{
    g_p[0].v = 0;   // 2.2.0-dev.465: ContactStrength (screen contact shadows) out of the menu and off: they ghost behind the car (MODLOG "off by default")
    for (int s = 0; s < kSecN; ++s) {
        const SecDef& S = kSec[s];
        bool on = g_p[SecP(s)].v > 0.5f;
        if (!on) {
            for (int k = 0; k < S.nk; ++k) {
                float& v = g_p[S.kill[k]].v;
                if (!g_secOff[s] || v != S.killV[k]) { g_secKeep[s][k] = v; v = S.killV[k]; }   // (driven meanwhile: the new one kept)
            }
            if (!g_secOff[s]) Log("section %s: off", S.name);
            g_secOff[s] = true;
        } else if (g_secOff[s]) {
            for (int k = 0; k < S.nk; ++k) g_p[S.kill[k]].v = g_secKeep[s][k];
            g_secOff[s] = false;
            Log("section %s: on", S.name);
        }
    }
}
// 1.96b: our sun pass (the game's sun light drawn again by ours) only while a section drawn in it is on: all of them
// off, the game's own (the picture as the game's, not ours with everything at zero)
static bool SecSunPass()
{
    static const int k[] = { S_TIME, S_SKY, S_SHADOW, S_AO, S_AIR, S_REFL, S_WET, S_MAT, S_LAMPS, S_CARL, S_RAIN, S_CARS };
    if (g_teOn) return true;   // dev.58z9: the traffic editor draws its paths in it
    for (int i = 0; i < (int)(sizeof(k) / sizeof(k[0])); ++i) if (g_p[SecP(k[i])].v > 0.5f) return true;
    return false;
}
// 2.2.0-dev.116: of the sections drawn in the sun pass only STREET LAMPS on (the full-size sun draw is then needed only
// while lamps light this frame: by day it redrew the game's picture as it was, ~1 ms at 5120x1440)
static bool SecSunOnlyLamps()
{
    static const int k[] = { S_TIME, S_SKY, S_SHADOW, S_AO, S_AIR, S_REFL, S_WET, S_MAT, S_CARL, S_RAIN, S_CARS };
    if (g_teOn) return false;
    for (int i = 0; i < (int)(sizeof(k) / sizeof(k[0])); ++i) if (g_p[SecP(k[i])].v > 0.5f) return false;
    return true;
}
static bool SecOn(int s) { return g_p[SecP(s)].v > 0.5f; }
// the ini read again: the values there are the player's (nothing kept aside)
static void SecReset() { for (int s = 0; s < kSecN; ++s) g_secOff[s] = false; }

// ---- quality presets: 1 low, 2 medium, 3 high (the defaults), 4 ultra, 5 extreme (everything at its best, whatever it costs); 0 custom
// (2.2.0-dev.466: redone for every costly setting of today; EXTREME new. Ultra: more reach, budgets and resolution with the
// over-2-frames tricks kept; EXTREME: those off too. LensDropsOn (230) out: a look, not a cost)
struct QualRow { short p; float v[5]; };
static const float QK = -12345.0f;   // 2.2.0-dev.468: a preset leaves this setting as it is (not set, not matched)
static const QualRow kQual[] = {
    { 115, { 0, 1, 2, 2, 2 } },                 // shadow map resolution: 2048 3072 4096 (4096 x 4 = 256 MB in 4 textures of 64: the most under D3D11's ~128 MB a texture)
    { 116, { 270, 450, 810, 810, 810 } },       // shadow maps' reach, m
    { 133, { 1, 1, 1, 0, 0 } },                 // their mask at half resolution
    { 186, { 0, 0, 0, 1, 1 } },                 // buildings out of view cast (the city's height map)
    { 120, { 150, 250, 400, 800, 2000 } },      // kept shadows: objects a frame while redrawn
    { 617, { 300, 400, 600, 1200, 2500 } },     // kept casters a frame
    { 185, { 0.6f, 0.45f, 0.3f, 0.2f, 0.1f } }, // far maps drawn again as the sun moves (less: more often)
    { 62, { 0, 0.9f, 0.9f, 0.9f, 0.9f } },      // sky occlusion
    { 21, { 0, 0, 4, 4, 4 } },                  // bounce light (the user, dev.468: off on Medium)                  // bounce light
    { 438, { 8, 8, 16, 24, 24 } },              // its rays
    { 292, { 1, 1, 1, 1, 0 } },                 // sky occlusion, bounce over 2 frames
    { 297, { 1, 1, 0, 0, 0 } },                 // sun mask taps over 2 frames
    { 104, { 0.2f, 0.3f, 0.5f, 0.8f, 1 } },     // cloud quality (steps)
    { 105, { 0, 1, 2, 2, 3 } },                 // cloud resolution: 25 50 80 80 100 %
    { 294, { 1, 1, 1, 1, 0 } },                 // clouds marched over 2 frames
    { 256, { 2, 1, 1, 1, 0 } },                 // clouds faster (0 as before)
    { 495, { 10, 15, 20, 30, 60 } },            // cloud reach, km
    { 283, { 1, 2, 2, 3, 6 } },                 // the reflections' sky: faces redrawn a frame
    { 513, { 1, 1, 1, 1, 0 } },                 // night: moon shadow mask at 1/4
    { 19, { 0, 1, 1, 1, 1 } },                  // light shafts
    { 705, { 0, 1, 1, 1, 1 } },                 // sun rays through gaps
    { 67, { 50, 70, 100, 100, 100 } },          // reflections' resolution, %
    { 66, { 150, 250, 400, 400, 400 } },        // reflections up to, m
    { 165, { 150, 250, 380, 500, 500 } },       // their rays, m
    { 293, { 1, 0, 0, 0, 0 } },                 // their rays over 2 frames
    { 180, { 0, 0, 0, 0, 1 } },                 // their source before the game's effects (a copy of the frame)
    { 125, { 0, 1, 1, 1, 1 } },                 // relief
    { 298, { 0, 1, 1, 1, 1 } },                 // relief sky: 2 directions
    { 129, { 0, 1, 1, 1, 1 } },                 // parallax on roads
    { 132, { 0, 0, 1.5f, 1.5f, 1.5f } },        // parallax on buildings, cm
    { 727, { 0, 0, 2.0f, 2.0f, 2.0f } },        // parallax on brick paving, cm (dev.500)
    { 728, { 0, 0.5f, 1, 1, 1 } },               // close-up surface grain (dev.500)
    { 262, { 40, 70, 100, 100, 100 } },         // grass distance, m
    { 291, { 10, 10, 15, 25, 50 } },            // grass full detail to, m
    { 44, { 2, 1, 1, 0, 0 } },                  // lamp light: a quarter, half, full size
    { 36, { 0, 1, 1, 1, 1 } },                  // lamp shadows (screen space)
    { 41, { 100, 200, 400, 800, 2000 } },       // lamp shadow objects a frame
    { 164, { 64, 128, 256, 256, 256 } },        // lamps a frame
    { 473, { 8, 16, 24, 48, 96 } },             // lamps at full quality
    { 458, { 30, 40, 60, 100, 200 } },          // screen shadows up to, m
    { 515, { 30, 45, 60, 100, 150 } },          // soft shadows up to, m
    { 468, { 30, 45, 60, 90, 120 } },           // full detail up to, m
    { 490, { 4, 2, 2, 1, 1 } },                 // glow made every N frames
    { 595, { 1, 0, 0, 0, 0 } },                 // glow at a quarter size
    { 596, { 1, 0, 0, 0, 0 } },                 // strongest lamp's shadow at half size (glossy sharp)
    { 589, { 0, 1, 1, 1, 1 } },                 // cars: lamp light at full size
    { 501, { 0, 1, 1, 2, 3 } },                 // far cones' quality
    { 231, { 0, 3, 3, 3, 3 } },                 // leaves sway
    { 232, { 0, 0, 3, 3, 3 } },                 // leaves flutter
    { 319, { 80, 120, 150, 250, 400 } },        // autumn: fallen leaves distance, m
    { 324, { 1, 1.5f, 2, 3, 6 } },              // autumn: leaf detail distance
    { 694, { 20, 30, 40, 80, 200 } },           // winter: real snow distance, m
    { 577, { 0, 0, 0, 1, 1 } },                 // stars / smear / bursts at full size
    // 2.2.0-dev.468 (the user): Low / Medium: no star filter, smear, ray bursts (the rest: as set)
    { 562, { 0, 0, QK, QK, QK } }, { 570, { 0, 0, QK, QK, QK } }, { 578, { 0, 0, QK, QK, QK } },
    // grass only from Ultra
    { 261, { 0, 0, 0, 1, 1 } },
    // Low: our street lamps off (STREET LAMPS' switch) and the game's own light in full: its lamps, halos, beams,
    // near lights, glows, baked light. Above Low these are left as set (the lighting is never changed by a preset)
    // 2.2.0-dev.470: "Low only" rows (a value on Low, QK above): leaving Low puts the player's values back (QualLowKeep)
    { 251, { 0, QK, QK, QK, QK } },
    { 249, { 0, QK, QK, QK, QK } },             // WET ROADS off (the user, dev.470)
    { 109, { 0, QK, QK, QK, QK } },             // car paint's screen reflections off (the user, dev.470)
    { 448, { 1, QK, QK, QK, QK } }, { 449, { 1, QK, QK, QK, QK } }, { 451, { 1, QK, QK, QK, QK } }, { 452, { 1, QK, QK, QK, QK } },
    { 459, { 1, QK, QK, QK, QK } }, { 552, { 1, QK, QK, QK, QK } }, { 444, { 1, QK, QK, QK, QK } }, { 450, { 1, QK, QK, QK, QK } },
};
static const int kQualN = sizeof(kQual) / sizeof(kQual[0]);
static const int kQualTop = 5;   // the highest preset (2.2.0-dev.466: EXTREME)
static const char* kQualNames[kQualTop + 1] = { "custom", "Low", "Medium", "High", "Ultra", "Extreme" };
static float g_qualCustom[kQualN];
static bool g_qualCustomHas;
static float g_qualLowKeep[kQualN];   // 2.2.0-dev.470: the values before Low (its "Low only" rows put back when leaving it)
static bool g_qualLowHas;
static bool QualLowOnly(int i) { if (kQual[i].v[0] == QK) return false; for (int q = 1; q < kQualTop; ++q) if (kQual[i].v[q] != QK) return false; return true; }
// the preset the player's values are (0: none of them)
static int QualMatch()
{
    for (int q = 1; q <= kQualTop; ++q) {
        bool all = true;
        for (int i = 0; i < kQualN && all; ++i) all = kQual[i].v[q - 1] == QK || fabsf(UserValue(kQual[i].p) - kQual[i].v[q - 1]) < 1e-3f;
        if (all) return q;
    }
    return 0;
}
static bool IsQualMember(int p) { for (int i = 0; i < kQualN; ++i) if (kQual[i].p == p) return true; return false; }
static void QualApply(int q)
{
    if (q < 1 || q > kQualTop) {   // custom: the player's own values back
        if (g_qualCustomHas) { for (int i = 0; i < kQualN; ++i) *UserVal(kQual[i].p) = g_qualCustom[i]; SecEnforce(); }
        return;
    }
    for (int i = 0; i < kQualN; ++i) if (kQual[i].v[q - 1] != QK) *UserVal(kQual[i].p) = kQual[i].v[q - 1];
    SecEnforce();   // (2.2.0-dev.468: Low switches STREET LAMPS)
    Log("quality: %s", kQualNames[q]);
}
// after a key changed parameter idx (before: its value then): the preset's choice and its custom memory
static const char* QualChanged(int idx, float before)
{
    if (idx == P_QUALITY) {
        int now = (int)(g_p[idx].v + 0.5f), was = (int)(before + 0.5f);
        if (now == was) return 0;
        if (was == 0) { for (int i = 0; i < kQualN; ++i) g_qualCustom[i] = UserValue(kQual[i].p); g_qualCustomHas = true; }
        if (now == 1) { for (int i = 0; i < kQualN; ++i) g_qualLowKeep[i] = UserValue(kQual[i].p); g_qualLowHas = true; }   // (2.2.0-dev.470)
        QualApply(now);
        if (was == 1 && now > 1 && g_qualLowHas) {   // (2.2.0-dev.470: out of Low: its "Low only" rows as they were)
            for (int i = 0; i < kQualN; ++i) if (QualLowOnly(i)) *UserVal(kQual[i].p) = g_qualLowKeep[i];
            g_qualLowHas = false;
            SecEnforce();
        }
        return now ? 0 : g_qualCustomHas ? "quality: custom (your settings back)" : "quality: custom";
    }
    if (IsQualMember(idx)) {
        int m = QualMatch();
        if ((int)(g_p[P_QUALITY].v + 0.5f) != m) { g_p[P_QUALITY].v = (float)m; return m ? 0 : "changed by hand: quality custom"; }
    }
    return 0;
}
// the ini: custom's values (QualityCustom=...), the preset shown by what the values are
static void QualLoad()
{
    char b[1024];
    GetPrivateProfileStringA("NewLook", "QualityCustom", "", b, sizeof(b), g_iniPath);
    char* p = b;
    int i = 0;
    for (; i < kQualN; ++i) { char* e; float v = strtof(p, &e); if (e == p) break; g_qualCustom[i] = v; p = e; }
    g_qualCustomHas = i == kQualN;
    GetPrivateProfileStringA("NewLook", "QualityLowKeep", "", b, sizeof(b), g_iniPath);   // (2.2.0-dev.470)
    p = b;
    for (i = 0; i < kQualN; ++i) { char* e; float v = strtof(p, &e); if (e == p) break; g_qualLowKeep[i] = v; p = e; }
    g_qualLowHas = i == kQualN;
    g_p[P_QUALITY].v = (float)QualMatch();
}
static void QualLowLine(char* out)   // 2.2.0-dev.470: QualityLowKeep's value (only while Low)
{
    *out = 0;
    if ((int)(g_p[P_QUALITY].v + 0.5f) != 1 || !g_qualLowHas) return;
    for (int i = 0; i < kQualN; ++i) sprintf(out + strlen(out), "%s%.3f", i ? " " : "", g_qualLowKeep[i]);
}
static void QualSaveLine(char* out)   // QualityCustom's value
{
    if (g_p[P_QUALITY].v < 0.5f) { for (int i = 0; i < kQualN; ++i) g_qualCustom[i] = UserValue(kQual[i].p); g_qualCustomHas = true; }
    *out = 0;
    if (!g_qualCustomHas) return;
    for (int i = 0; i < kQualN; ++i) sprintf(out + strlen(out), "%s%.3f", i ? " " : "", g_qualCustom[i]);
}
