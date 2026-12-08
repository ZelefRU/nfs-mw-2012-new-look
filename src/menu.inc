// ---------------------------------------------------------------- menu (overlay text)
// Lines of coloured pieces, drawn with GDI into the overlay texture. 1.96: two views (the first line, Menu): simple,
// the sections (sections.inc) with their switch and their main settings under the selected one; advanced, every
// setting by section (sub-headings in them), only the selected section open. U opens a list of the views. Load
// figures come last, in grey.

// a group of the menu: group 0 the menu and quality, then the sections
static const int kOrderMax = 1024;   // 2.2.0-dev.301: was 512: the advanced view (every section + DroneCam) ran past it and PHOTO was cut off
static int g_order[kOrderMax], g_orderGroup[kOrderMax], g_orderCount, g_groupCount;   // menu position -> parameter, its group
static signed char g_orderHead[kOrderMax];   // 2.2.0-dev.304: a sub-heading's row: its -H (g_order: its first setting); 0 a setting
static short g_orderHeadN[kOrderMax];        // (the settings under that sub-heading)
static bool g_menuAdv;   // the view the order was made for
// 2.2.0-dev.304: the menu in tabs (U the next one): the settings, the lamp editor (view 24), DroneCam with the photo mode,
// the views. One view of the settings (the simple / advanced choice gone): a section's switch, its main settings, then
// its sub-headings, closed (one row with how many under it) until L opens one (K closes it)
// (2.2.0-dev.335: + TAB_MAIN, the windows' Graphics tab: each section's switch and main settings only; TAB_SET is their Fine tab)
enum { TAB_SET, TAB_LAMPS, TAB_DC, TAB_VIEWS, TAB_MAIN, kTabN };
static const char* kTabNames[kTabN] = { "Settings", "Lamps", "DroneCam", "Views", "Main" };
static int g_menuTab, g_tabPrevView;
static int g_tabSelP[kTabN] = { -1, -1, -1, -1, -1 }, g_tabSelH[kTabN];
static bool g_subOpen[128];   // a sub-heading open (by -H)
static bool g_viewPicker;      // (the views tab; declared here since 2.2.0-dev.304)

static bool MenuAdv() { return true; }   // (2.2.0-dev.304: one view; P_MENU_ADV no longer read)
// the rows of group g in the current view (sub-headings < 0 too); n: how many
static int GroupRows(int g, short* rows)
{
    int n = 0;
    if (g == 0) {
        rows[n++] = P_LANG; rows[n++] = P_QUALITY;   // (dev.33: the language; 2.2.0-dev.304: the menu's view gone)
        if (g_p[P_QUALITY].v < 0.5f) { rows[n++] = P_PROF; rows[n++] = P_PROF_LOAD; rows[n++] = P_PROF_SAVE; rows[n++] = P_PROF_REN; }   // (2.2.0-dev.468: profiles, while custom)
        rows[n++] = 710;   // (2.2.0-dev.423: WeKeepFx, the world editor's effects)
        rows[n++] = P_FAST; rows[n++] = 491; rows[n++] = 492;   // (2.2.0-dev.132: the pass profile's parts)
        return n;
    }
    if (g == 1 + kSecN) {   // dev.24: DroneCam's (its switch first)
        // (dev.24c: the preset second; the pilot's after the drone's; the crash scene last)
        // (dev.33: in sub-headings)
        static const short kDcAdv[] = { 344, H_DCDRONE, 330, 331, 332, 333, 334, 335, 336, 337, 338, 339, 340, 341,
                                        H_DCPILOT, 345, 346, 347, 353, 348, 349, 350, 351, 352, H_DCDRIFT, 326, 327, 328, 329,
                                        H_DCCRASH, 342, 343, H_DCREPLAY, 745, 737, 738, 739, 740, 741, 742, 735, 736, 743, 744, 746, 747, H_DCBB, 748, 749, 750, 751, 752, 753, 754, 755, 756, 757, 758, 759, 760, 761, 762, 763, 764, 765, H_DCFIN, 766, 767, 768, 769, 770, 771, 772, 773, 774, H_DCNM, 775, 776, 782, 783, 779, 784, 785, 786, 787, H_DCCOP, 354, 355, 356, 358, 359, 357, 360, 361, 362, 363, 364,
                                        H_DCNLOOK, 365, 366, 367, 370, 371, 368, 369, H_DCNZOOM, 372, 373, 374, 375,
                                        H_DCNKIND, 379, 376, 377, 378, H_DCSHAKE, 380, 381, 382, 383, 384, 385, 386, 387, 388,
                                        H_DCIDLE, 389, 780, 781, 390, 391, 393, 394, 395, 396, H_DCTRAIL, 397, 398, 399, 400, 405, 406, 407, 408, 409, 410, 401, 402, 403, 404, H_PLATE, 416, 417, 418, 421, 422, 419, 420, H_TRPATH, 423, 424, 425 };
        static const short kDcSimple[] = { 344, 327, 333 };
        rows[n++] = P_DC0;
        if (MenuAdv()) for (int k = 0; k < (int)(sizeof(kDcAdv) / sizeof(kDcAdv[0])); ++k) rows[n++] = kDcAdv[k];
        else for (int k = 0; k < 3; ++k) rows[n++] = kDcSimple[k];
        return n;
    }
    if (g == 2 + kSecN) {   // 2.2.0: the photo mode (its switch first)
        static const short kPhAdv[] = { H_PHCAM, 439, 427, 428, 440, 441, 443, H_PHDOF, 429, 430, 431, 437, H_PHBLUR, 432, 433, 434, 789, 792, 798, 793, 796, 795, 797, H_PHSCR, 435, 436 };
        static const short kPhSimple[] = { 439, 429, 432 };
        rows[n++] = P_PHOTO_ON;
        if (MenuAdv()) for (int k = 0; k < (int)(sizeof(kPhAdv) / sizeof(kPhAdv[0])); ++k) rows[n++] = kPhAdv[k];
        else for (int k = 0; k < 3; ++k) rows[n++] = kPhSimple[k];
        return n;
    }
    const SecDef& S = kSec[g - 1];
    rows[n++] = (short)(SecP(g - 1));
    if (MenuAdv()) for (int k = 0; k < S.na; ++k) rows[n++] = S.adv[k];
    else for (int k = 0; k < S.ns; ++k) rows[n++] = S.simple[k];
    return n;
}
// 2.2.0-dev.304: a group's main settings (shown under its switch, before its sub-headings)
static int GroupMain(int g, short* m)
{
    int n = 0;
    if (g == 1 + kSecN) { m[n++] = 344; m[n++] = 327; m[n++] = 333; }
    else if (g == 2 + kSecN) { m[n++] = 439; m[n++] = 429; m[n++] = 432; }
    else if (g >= 1 && g <= kSecN) for (int k = 0; k < kSec[g - 1].ns && n < 8; ++k) if (kSec[g - 1].simple[k] != SecP(g - 1)) m[n++] = kSec[g - 1].simple[k];
    return n;
}
static int TabGroups(int tab, int* gs)
{
    int n = 0;
    if (tab == TAB_LAMPS) gs[n++] = 1 + S_LAMPS;
    else if (tab == TAB_DC && g_groupCount > 1 + kSecN) { gs[n++] = 1 + kSecN; if (g_groupCount > 2 + kSecN) gs[n++] = 2 + kSecN; }
    else if (tab == TAB_MAIN) { gs[n++] = 0; for (int s = 0; s < kSecN; ++s) gs[n++] = 1 + s; }   // (2.2.0-dev.335: the quality first)
    else { for (int s = 0; s < kSecN; ++s) gs[n++] = 1 + s; gs[n++] = 0; }
    return n;
}
static void OrderAdd(int p, int g, int head, int hn)
{
    if (g_orderCount >= kOrderMax) return;
    g_order[g_orderCount] = p; g_orderGroup[g_orderCount] = g;
    g_orderHead[g_orderCount] = (signed char)head; g_orderHeadN[g_orderCount] = (short)hn;
    ++g_orderCount;
}
static void OrderGroup(int g)
{
    short rows[200], mr[8];
    if (g_menuTab == TAB_MAIN) {   // 2.2.0-dev.335: the switch and the main settings only (the rest: the Fine tab)
        if (g == 0) { OrderAdd(P_QUALITY, 0, 0, 0);
            if (g_p[P_QUALITY].v < 0.5f) { OrderAdd(P_PROF, 0, 0, 0); OrderAdd(P_PROF_LOAD, 0, 0, 0); OrderAdd(P_PROF_SAVE, 0, 0, 0); OrderAdd(P_PROF_REN, 0, 0, 0); }   // (2.2.0-dev.468)
            OrderAdd(P_LANG, 0, 0, 0); OrderAdd(710, 0, 0, 0); return; }   // (2.2.0-dev.423: + WeKeepFx)
        int n = GroupRows(g, rows), nm = GroupMain(g, mr);
        if (n) OrderAdd(rows[0], g, 0, 0);
        for (int i = 0; i < nm; ++i) OrderAdd(mr[i], g, 0, 0);
        return;
    }
    int n = GroupRows(g, rows), nm = GroupMain(g, mr), k = 0;
    if (g > 0 && n) OrderAdd(rows[k++], g, 0, 0);   // its switch
    for (int i = 0; i < nm; ++i) OrderAdd(mr[i], g, 0, 0);
    for (; k < n && rows[k] >= 0; ++k) {   // the settings before its first sub-heading
        bool dup = false;
        for (int i = 0; i < nm; ++i) dup = dup || mr[i] == rows[k];
        if (!dup) OrderAdd(rows[k], g, 0, 0);
    }
    while (k < n) {   // (2.2.0-dev.465: a main setting not again inside a sub-heading)
        int h = -rows[k++];
        short sub[128]; int cnt = 0;
        for (; k < n && rows[k] >= 0; ++k) {
            bool dup = false;
            for (int i = 0; i < nm; ++i) dup = dup || mr[i] == rows[k];
            if (!dup && cnt < 128) sub[cnt++] = rows[k];
        }
        if (!cnt || h <= 0 || h >= 128) continue;
        OrderAdd(sub[0], g, h, cnt);
        if (g_subOpen[h]) for (int i = 0; i < cnt; ++i) OrderAdd(sub[i], g, 0, 0);
    }
}
static void MenuOrder(int keepP, int keepH)
{
    g_menuAdv = true;
    g_orderCount = 0;
    g_groupCount = 1 + kSecN + (DcOk() ? 2 : 0);   // (2.2.0: + PHOTO)
    if (g_groupCount > 1 + kSecN) DcPull();
    if (g_menuTab == TAB_DC && g_groupCount <= 1 + kSecN) g_menuTab = TAB_SET;
    int gs[40], ng = TabGroups(g_menuTab == TAB_VIEWS ? TAB_SET : g_menuTab, gs);
    for (int i = 0; i < ng; ++i) OrderGroup(gs[i]);
    if (!g_orderCount) OrderAdd(P_LANG, 0, 0, 0);
    if (g_orderCount >= kOrderMax) Log("menu: more than %d rows, the rest cut off", kOrderMax);
    int to = -1;
    for (int k = 0; k < g_orderCount && to < 0; ++k) if (g_order[k] == keepP && g_orderHead[k] == keepH) to = k;
    for (int k = 0; k < g_orderCount && to < 0; ++k) if (g_order[k] == keepP) to = k;
    if (to < 0 && keepP >= 0) {   // (a setting in a closed sub-heading: its group's switch)
        int g = GroupOfParam(keepP);
        for (int k = 0; k < g_orderCount && to < 0; ++k) if (g_orderGroup[k] == g) to = k;
    }
    g_sel = to < 0 ? 0 : to;
}
static void MenuInit()
{
    MenuOrder(g_orderCount ? g_order[g_sel % g_orderCount] : P_LANG, g_orderCount ? g_orderHead[g_sel % g_orderCount] : 0);
}
static void MenuTabSet(int t)
{
    if (t == g_menuTab) return;
    if (g_orderCount) { g_tabSelP[g_menuTab] = g_order[g_sel % g_orderCount]; g_tabSelH[g_menuTab] = g_orderHead[g_sel % g_orderCount]; }
    if (g_menuTab == TAB_LAMPS && g_view == 24) g_view = g_tabPrevView == 24 ? 0 : g_tabPrevView;   // the lamp editor closed
    if (t == TAB_LAMPS && g_view != 24) { g_tabPrevView = g_view; g_view = 24; }                     // opened
    g_menuTab = t;
    g_viewPicker = t == TAB_VIEWS;
    MenuOrder(g_tabSelP[t], g_tabSelH[t]);
}
static void MenuTabNext()
{
    if (g_menuStyle) {   // 2.2.0-dev.335: Graphics, Camera, Fine, Views (the lamps: F3)
        int t = g_menuTab == TAB_MAIN ? (DcOk() ? TAB_DC : TAB_SET) : g_menuTab == TAB_DC ? TAB_SET : g_menuTab == TAB_SET ? TAB_VIEWS : TAB_MAIN;
        MenuTabSet(t);
        return;
    }
    int t = (g_menuTab + 1) % kTabN;
    if (t == TAB_DC && !DcOk()) t = TAB_VIEWS;
    if (t == TAB_MAIN) t = TAB_SET;
    MenuTabSet(t);
}
// 2.2.0-dev.335: F3 (dev.336; was F2) / Esc: the lamp editor (its own window) in or out
static void MenuLampMode(bool on)
{
    if (on) { g_overlay = true; MenuTabSet(TAB_LAMPS); return; }
    if (g_menuTab == TAB_LAMPS) MenuTabSet(g_menuStyle ? TAB_MAIN : TAB_SET);
    else if (g_view == 24) g_view = 0;
}
// 2.2.0-dev.335: Shift+I/O: the group before / after as the menu shows them (was by number: the tabs' own order skipped)
static void MenuGroupStep(int dir)
{
    if (!g_orderCount) return;
    int cur = g_orderGroup[g_sel % g_orderCount], starts[64], n = 0, at = 0;
    for (int k = 0; k < g_orderCount && n < 64; ++k)
        if (k == 0 || g_orderGroup[k] != g_orderGroup[k - 1]) { if (g_orderGroup[k] == cur) at = n; starts[n++] = k; }
    if (n) g_sel = starts[(at + dir + n) % n];
}
static void MenuTabSync()   // the lamp editor opened or closed another way (the ini's view, the view list)
{
    if (g_view == 24 && (g_menuTab == TAB_SET || g_menuTab == TAB_DC || g_menuTab == TAB_MAIN)) { g_tabPrevView = 0; MenuTabSet(TAB_LAMPS); }
    else if (g_menuTab == TAB_LAMPS && g_view != 24) MenuTabSet(g_menuStyle ? TAB_MAIN : TAB_SET);
    g_viewPicker = g_menuTab == TAB_VIEWS;
}
// a sub-heading's row selected: L opens it, K closes it, J either way
static bool MenuHeadKey(bool k, bool l, bool j)
{
    if (!g_orderCount || !(k || l || j)) return false;
    int h = g_orderHead[g_sel % g_orderCount];
    if (h <= 0) return false;
    g_subOpen[h] = l ? true : k ? false : !g_subOpen[h];
    MenuInit();
    return true;
}
static Param& SelParam() { return g_p[g_order[g_sel % g_orderCount]]; }
static int SelIdx() { return g_order[g_sel % g_orderCount]; }
// the group (0: menu, 1 + s: section s) a parameter is shown in, -1 none
static int GroupOfParam(int p)
{
    if (p == P_MENU_ADV || p == P_QUALITY || p == P_FAST || p == P_LANG || p == 491 || p == 492) return 0;
    if (p == P_PHOTO_ON || p == 427 || p == 428 || (p >= 429 && p <= 437) || (p >= 439 && p <= 441) || p == 443) return 2 + kSecN;   // (2.2.0)
    if (DcIdx(p) >= 0) return 1 + kSecN;
    if (SecOf(p) >= 0) return 1 + SecOf(p);
    for (int s = 0; s < kSecN; ++s) for (int k = 0; k < kSec[s].na; ++k) if (kSec[s].adv[k] == p) return 1 + s;
    return -1;
}

// the simple view's own names (plain words); others: the setting's label
// 1.96l: the settings added since the last release: a dot before them, easy to find. 1.99: green, new or changed since
// 1.98 (the last one published; emptied at each release); orange, the experimental ones (the grass, the weather
// section: its switch and settings), kept
static const int kNewParamsOld[] = { 489, 488, 487, 44, 486, 485, 484, 483, 482, 481, 480, 479, 478, 477, 476, 475, 474, 473, 472, 471, 470, 469, 468, 467, 466, 465, 464, 463, 462, 461, 460, 459, 427, 428, 429, 430, 431, 432, 433, 434, 435, 436, 437, 438, 439, 440, 441, 442, 443, 444, 445, 446, 447, 448, 449, 450, 451, 452, 453, 454, 455, 456, 457, 458 };   // (new since 2.1.0: the photo mode)
static const int kExpParams[] = { 625, 626, 627, 628, 629, 630, 631, 632, 633, 634, 635, 636, 637, 638, 639, 640, 641, 642, 643, 644, 645, 646, 647, 648, 649, 650, 651, 652, 653, 654, 655, 656, 657, 658, 659, 660, 661, 662, 663, 664, 665, 666, 667, 668, 669, 670, 671, 672, 673, 674, 675, 676, 677, 678, 679, 680, 681, 682, 683, 684, 685, 686, 687, 688, 689, 690, 691, 692, 693, 694, 261, 262, 263, 264, 291, 208, 209, 210, 211, 212, 213, 214, 215, 216, 237, 238, 304, 307, 308, 309, 310, 311, 312, 313, 314, 315, 316, 317, 318, 319, 320, 321, 322, 323, 324 };   // (2.1.0: the seasons experimental)
static const int kExpSection = 2;   // (WEATHER: an orange dot by its name)
// 2.2.0-dev.117: the marks by version (the user: too many green dots, all alike). Every setting with the build it came in
// (2.2.0-dev.N; c 1: changed a lot then, not new). Its mark:
//   a star (white): new to the player: added after the build the menu was last opened in (an earlier session: the ini's
//                   [NewLookMenu] SeenDev; written when the menu is first shown in a newer build, the stars stay till
//                   the game is restarted);
//   a dot coloured by its age in builds: red the last, orange 2-3 back, yellow ~5, green ~9, cyan ~12, blue ~16,
//                   violet ~20-25; older: grey (still new since the last release);
//   a ring (the same colours): changed then, not new;
//   a small square (orange-yellow): experimental (kExpParams; before the version's).
// A section's name has the mark of its newest setting. NEW SETTING: { p, dev } at the top of kParamVer; A SETTING
// CHANGED (its meaning, range, a big step in what it does): its entry moved to the top with dev now and c 1.
// A release: kVerBase += the line's last dev (the next line's dev.1 is then one more), the entries kept.
struct ParamVer { short p; short dev; short c; };
static const ParamVer kParamVer[] = {
    { 784, 522 }, { 785, 522 }, { 786, 522 }, { 787, 522 },
    { 777, 521, 1 },
    { 782, 520 }, { 783, 520 },
    { 766, 519 }, { 767, 519 }, { 768, 519 }, { 769, 519 }, { 770, 519 }, { 771, 519 }, { 772, 519 }, { 773, 519 }, { 774, 519 }, { 775, 519 }, { 776, 519 }, { 777, 519 }, { 778, 519 }, { 779, 519 }, { 780, 519 }, { 781, 519 },
    { 765, 518 },
    { 748, 517 }, { 749, 517 }, { 750, 517 }, { 751, 517 }, { 752, 517 }, { 753, 517 }, { 754, 517 }, { 755, 517 }, { 756, 517 }, { 757, 517 }, { 758, 517 }, { 759, 517 }, { 760, 517 }, { 761, 517 }, { 762, 517 }, { 763, 517 }, { 764, 517 },
    { 343, 516, 1 }, { 735, 516 }, { 736, 516 }, { 737, 516 }, { 738, 516 }, { 739, 516 }, { 740, 516 }, { 741, 516 }, { 742, 516 }, { 743, 516 }, { 744, 516 }, { 745, 516 }, { 746, 516 }, { 747, 516 },
    { 607, 508, 1 }, { 558, 505, 1 }, { 734, 507 }, { 733, 506 }, { 732, 504 }, { 61, 504, 1 }, { 729, 501 }, { 730, 501 }, { 731, 501 }, { 727, 500 }, { 728, 500 }, { 725, 499 }, { 726, 499 }, { 604, 498, 1 }, { 199, 498, 1 }, { 724, 497 }, { 723, 469 }, { 720, 468 }, { 721, 468 }, { 722, 468 }, { 240, 466, 1 }, { 719, 464 }, { 718, 460 }, { 717, 454 }, { 716, 434 }, { 715, 431 }, { 714, 431 }, { 713, 429 }, { 712, 428 }, { 711, 425 }, { 710, 422 }, { 709, 407 }, { 708, 404 }, { 707, 399 }, { 706, 398 }, { 705, 397 }, { 704, 395 }, { 703, 393 }, { 699, 391 }, { 700, 391 }, { 701, 391 }, { 702, 391 }, { 698, 385 }, { 695, 385, 1 }, { 696, 384 }, { 697, 384 }, { 692, 376 }, { 693, 376 }, { 694, 377 }, { 691, 374 }, { 678, 372 }, { 679, 372 }, { 680, 372 }, { 681, 372 }, { 682, 372 }, { 683, 372 }, { 684, 372 }, { 685, 372 }, { 686, 372 }, { 687, 372 }, { 688, 372 }, { 689, 372 }, { 690, 372 },
    { 646, 371 }, { 647, 371 }, { 648, 371 }, { 649, 371 }, { 650, 371 }, { 651, 371 }, { 652, 371 }, { 653, 371 }, { 654, 371 }, { 655, 371 }, { 656, 371 }, { 657, 371 }, { 658, 371 }, { 659, 371 }, { 660, 371 }, { 661, 371 }, { 662, 371 }, { 663, 371 }, { 664, 371 }, { 665, 371 }, { 666, 371 }, { 667, 371 }, { 668, 371 }, { 669, 371 }, { 670, 371 }, { 671, 371 }, { 672, 371 }, { 673, 371 }, { 674, 371 }, { 675, 371 }, { 676, 371 }, { 677, 371 },
    { 798, 539 },
    { 411, 537, 1 },
    { 789, 529 }, { 790, 529 }, { 791, 529 }, { 792, 529 }, { 793, 529 }, { 794, 529 }, { 795, 529 }, { 796, 529 }, { 797, 531 },
    { 788, 526 }, { 237, 371, 1 }, { 645, 368 }, { 644, 364 }, { 635, 363 }, { 636, 363 }, { 637, 363 }, { 638, 363 }, { 639, 363 }, { 640, 363 }, { 641, 363 }, { 642, 363 }, { 643, 363 }, { 634, 362 }, { 632, 356 }, { 633, 356 }, { 630, 353 }, { 631, 353 }, { 629, 351 }, { 628, 347 }, { 625, 346 }, { 626, 346 }, { 627, 346 }, { 624, 343 }, { 623, 331 }, { 622, 329 }, { 621, 328 }, { 620, 322 }, { 619, 321 }, { 618, 320 }, { 616, 318 }, { 617, 318 }, { 615, 315, 1 }, { 198, 299, 1 }, { 615, 313 }, { 614, 308 }, { 611, 307 }, { 612, 307 }, { 613, 307 }, { 609, 297 }, { 610, 297 }, { 608, 295 }, { 607, 294 }, { 605, 292 }, { 606, 294, 1 }, { 197, 292, 1 }, { 199, 292, 1 }, { 604, 290 }, { 602, 286 }, { 603, 286 }, { 601, 284 }, { 597, 283 }, { 598, 283 }, { 599, 283 }, { 600, 283 }, { 594, 274 }, { 595, 274 }, { 596, 274 }, { 593, 271, 1 }, { 593, 270 }, { 592, 267 }, { 591, 264 }, { 590, 261 }, { 589, 257 }, { 586, 254 }, { 587, 254 }, { 588, 254 }, { 585, 249 }, { 581, 249, 1 }, { 584, 247 }, { 577, 246 }, { 578, 246 }, { 579, 246 }, { 580, 246 }, { 581, 246 }, { 582, 246 }, { 583, 246 }, { 574, 246, 1 }, { 570, 245 }, { 571, 245 }, { 572, 245 }, { 573, 245 }, { 574, 245 }, { 575, 245 }, { 576, 245 }, { 569, 244 }, { 565, 244, 1 }, { 568, 238 }, { 562, 238, 1 }, { 562, 234 }, { 563, 234 }, { 564, 234 }, { 565, 234 }, { 566, 234 }, { 567, 234 }, { 554, 234, 1 }, { 561, 229 }, { 559, 227 }, { 560, 227 }, { 556, 226 }, { 557, 226 }, { 558, 226 }, { 554, 225 }, { 555, 225 }, { 553, 223 }, { 552, 219 }, { 550, 215 }, { 551, 215 }, { 546, 213 }, { 547, 213 }, { 548, 213 }, { 549, 213 }, { 157, 213, 1 }, { 544, 212 }, { 545, 212 }, { 538, 209 }, { 539, 209 }, { 540, 209 }, { 541, 209 }, { 542, 209 }, { 543, 209 }, { 533, 202 }, { 534, 202 }, { 535, 202 }, { 536, 202 }, { 537, 202 }, { 307, 200, 1 }, { 527, 200 }, { 528, 200 }, { 529, 200 }, { 530, 200 }, { 531, 200 }, { 532, 200 }, { 524, 198 }, { 525, 198 }, { 526, 198 }, { 519, 197 }, { 520, 197 }, { 521, 197 }, { 522, 197 }, { 523, 197 }, { 518, 196 }, { 516, 196 }, { 517, 195 }, { 514, 194 }, { 515, 194 }, { 513, 191 }, { 512, 188 }, { 511, 186 }, { 510, 184 }, { 509, 182 }, { 506, 181 }, { 507, 181 }, { 508, 181 }, { 505, 179 }, { 504, 177 }, { 503, 175 }, { 501, 170 }, { 502, 170 }, { 498, 167 }, { 499, 167 }, { 500, 167 }, { 495, 166 }, { 496, 166 }, { 497, 166 }, { 494, 144 }, { 491, 132 }, { 492, 132 }, { 493, 132 }, { 490, 125 }, { 44, 114, 1 }, { 487, 112 }, { 480, 109 }, { 486, 108 }, { 485, 107 }, { 484, 106 },
    { 483, 104 }, { 482, 102 }, { 481, 101 }, { 476, 92 }, { 477, 91 }, { 478, 91 }, { 479, 91 }, { 474, 80 },
    { 475, 80 }, { 472, 79 }, { 473, 79 }, { 471, 76 }, { 470, 73 }, { 468, 70 }, { 469, 70 }, { 467, 68 },
    { 465, 67 }, { 466, 67 }, { 464, 64 }, { 463, 63 }, { 462, 62 }, { 461, 61 }, { 460, 58 }, { 459, 54 },
    { 458, 53 }, { 457, 51 }, { 456, 47 }, { 453, 43 }, { 454, 43 }, { 455, 43 }, { 450, 38 }, { 451, 38 },
    { 452, 38 }, { 448, 34 }, { 449, 34 }, { 446, 33 }, { 447, 33 }, { 445, 27 }, { 444, 24 }, { 438, 5 },
    { 443, 3 }, { 427, 1 }, { 428, 1 }, { 429, 1 }, { 430, 1 }, { 431, 1 }, { 432, 1 }, { 433, 1 }, { 434, 1 },
    { 435, 1 }, { 436, 1 }, { 437, 1 }, { 439, 1 }, { 440, 1 }, { 441, 1 }, { 442, 1 }
};
static const int kVerBase = 0;   // (2.2.0's builds: dev.N as they are)
static int NlDev()
{
    static int d = -1;
    if (d < 0) { const char* s = strstr(NL_VERSION, "dev."); d = kVerBase + (s ? atoi(s + 4) : 0); }
    return d;
}
static const ParamVer* VerOf(int p)
{
    for (int k = 0; k < (int)(sizeof(kParamVer) / sizeof(kParamVer[0])); ++k) if (kParamVer[k].p == p) return &kParamVer[k];
    return 0;
}
static int SeenDev() { return g_seenDev > 0 ? g_seenDev : NlDev() - 1; }   // (none yet: only this build's are stars)
static void MenuSeenNote()   // the menu shown: this build seen (the next session's stars start after it)
{
    static bool done;
    if (done) return;
    done = true;
    if (g_seenDev >= NlDev()) return;
    char b[16];
    sprintf(b, "%d", NlDev());
    WritePrivateProfileStringA("NewLookMenu", "SeenDev", b, g_iniPath);
}
// the colour of an age in builds: red (1) .. violet (25), each build a step; older grey
static COLORREF AgeColor(int age)
{
    static const float a[] = { 1, 3, 5, 8, 11, 14, 17, 20, 25 }, h[] = { 0, 32, 55, 100, 140, 185, 220, 260, 290 };
    if (age > 25) return RGB(150, 150, 150);
    float x = (float)(age < 1 ? 1 : age), hue = h[8];
    for (int k = 0; k < 8; ++k) if (x <= a[k + 1]) { hue = h[k] + (h[k + 1] - h[k]) * (x - a[k]) / (a[k + 1] - a[k]); break; }
    // HSL, s 0.9, l 0.62: bright enough on the dark panel (blue too)
    float l = 0.62f, s = 0.9f, c = (1 - fabsf(2 * l - 1)) * s, hp = hue / 60, xx = c * (1 - fabsf(fmodf(hp, 2) - 1)), m = l - c / 2;
    float r = 0, g = 0, b = 0;
    if (hp < 1) { r = c; g = xx; } else if (hp < 2) { r = xx; g = c; } else if (hp < 3) { g = c; b = xx; }
    else if (hp < 4) { g = xx; b = c; } else if (hp < 5) { r = xx; b = c; } else { r = c; b = xx; }
    return RGB((int)((r + m) * 255 + 0.5f), (int)((g + m) * 255 + 0.5f), (int)((b + m) * 255 + 0.5f));
}
static const COLORREF C_STAR = RGB(255, 255, 255);
static const COLORREF C_SQ = RGB(255, 185, 0);   // (the experimental: as C_EXP, declared below)
#define MK_STAR "\xE2\x98\x85"
#define MK_DOT "\xE2\x80\xA2"
#define MK_RING "\xE2\x97\xA6"
#define MK_SQ "\xE2\x96\xA0"   // (2.2.0-dev.119: a full square; the small one read as a dot)
#define MK_BIG "\xE2\x97\x8F"   // (dev.119: the last build: a big dot)
// a setting's mark: false none
// 2.2.0-dev.467 (the user): only two marks, a small dot: red = new since NewLook 2.1.0, violet = changed since then
// (kParamVer: every entry is a 2.2.0 build, after 2.1.0). No stars, no age colours, no experimental squares.
static const COLORREF C_NEWDOT = RGB(255, 72, 72), C_UPDDOT = RGB(175, 110, 255);
static bool MarkOf(int p, COLORREF& c, const char*& m, int* dev = 0)
{
    const ParamVer* v = VerOf(p);
    if (!v) return false;
    if (dev) *dev = v->dev;
    c = v->c ? C_UPDDOT : C_NEWDOT;
    m = MK_DOT;
    return true;
}
// a section's: its newest setting's (a star if any is new to the player)
static bool SecMarkOf(int s, COLORREF& c, const char*& m)
{
    int best = -1;
    for (int k = 0; k < (int)(sizeof(kParamVer) / sizeof(kParamVer[0])); ++k)
        if (kParamVer[k].dev > best && GroupOfParam(kParamVer[k].p) == 1 + s) best = kParamVer[k].dev;
    if (best < 0) return false;
    bool anyNew = false;   // (2.2.0-dev.467: red if the section has a new setting, else violet)
    for (int k = 0; k < (int)(sizeof(kParamVer) / sizeof(kParamVer[0])); ++k)
        if (!kParamVer[k].c && GroupOfParam(kParamVer[k].p) == 1 + s) anyNew = true;
    c = anyNew ? C_NEWDOT : C_UPDDOT;
    m = MK_DOT;
    return true;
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
    case 285: return "Paint finish"; case 605: return "New paint model"; case 109: return "Paint reflections";   // 2.2.0-dev.464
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
        if (idx == SecP(S_TIME) && g_p[P_SS].v < 0.5f) return "ON (needs SHADOWS > our shadow maps)";
        return "ON";
    }
    if (idx == P_DC0 || idx == 343 || idx == 354 || idx == 365 || idx == 372 || idx == 389 || idx == 397) return c ? "ON" : "OFF";
    if (idx == P_LANG) return c ? "Russian" : "English";   // (dev.33)   // (dev.24: DroneCam on, its crash scene)
    if (idx == 592) { static const char* k[] = { "OFF (every lamp live)", "ON", "ON + where: green baked, red live" }; return k[c < 0 ? 0 : c > 2 ? 2 : c]; }   // (2.2.0-dev.267)
    if (idx == 593) { static const char* k[] = { "OFF", "penumbra tiles", "screen rays: red long, yellow car" }; return k[c < 0 ? 0 : c > 2 ? 2 : c]; }   // (2.2.0-dev.271)
    if (idx == 596) { static const char* k[] = { "OFF (full size)", "ON, glossy sharp", "ON everywhere" }; return k[c < 0 ? 0 : c > 2 ? 2 : c]; }   // (2.2.0-dev.274)
    if (idx == 459) { static const char* k[] = { "off (all)", "on", "off at our lamps" }; return k[c < 0 ? 0 : c > 2 ? 2 : c]; }   // (2.2.0-dev.60)
    if (idx == 708) { static const char* k[] = { "none", "1 GlossFix", "2 wet darkening", "4 wet reflection", "8 streaks", "16 shared wetness", "32 rain map", "64 ground map", "128 bad numbers", "256 reflection apply", "512 wetness 0", "1024 lone-pixel cut", "2048 haze fade" }; return k[c < 0 ? 0 : c > 12 ? 12 : c]; }   // (2.2.0-dev.407)
    if (idx == 472) { static const char* k[] = { "0: never cut", "1: cut last", "2: normal", "3", "4", "5: cut first" }; return k[c < 0 ? 0 : c > 5 ? 5 : c]; }   // (2.2.0-dev.79)
    if (idx == 473 && c == 0) return "all full";
    if (idx == 475 && c <= 1) return "off (every frame)";
    if ((idx == 476 || idx == 477 || idx == 479 || idx == 480 || idx == 481 || idx == 485 || idx == 486 || idx == 487 || idx == 488 || idx == 597 || idx == 599) && c <= 0) return "off";   // (2.2.0-dev.91)
    if (idx == 471) { static const char* k[] = { "off", "white hot", "black hot", "ironbow", "rainbow" }; return k[c < 0 ? 0 : c > 4 ? 4 : c]; }   // (2.2.0-dev.76)
    if (idx == 470) { static const char* k[] = { "map only", "new: map + detail", "old: screen ray" }; return k[c < 0 ? 0 : c > 2 ? 2 : c]; }   // (2.2.0-dev.73)
    if (idx == 460) { static const char* k[] = { "none", "as the game", "not on the ground" }; return k[c < 0 ? 0 : c > 2 ? 2 : c]; }   // (2.2.0-dev.58)
    if (idx == 344) { static const char* kDp[] = { "custom", "Classic (calm)", "Dynamic", "RealDrone (a pilot flies it)" }; return kDp[c < 0 ? 0 : c > 3 ? 3 : c]; }
    switch (idx) {
    case P_PROF: return ProfText(c < 1 ? 1 : c);   // 2.2.0-dev.468
    case P_PROF_LOAD: return Ru() ? "L: загрузить" : "L: load";
    case P_PROF_SAVE: return Ru() ? "L: сохранить сюда" : "L: save here";
    case P_PROF_REN: return g_profTyping ? (Ru() ? "Enter / Esc" : "Enter / Esc") : Ru() ? "L: переименовать" : "L: rename";   // 2.2.0-dev.469
    case P_QUALITY: return kQualNames[c < 0 ? 0 : c > kQualTop ? kQualTop : c];
    case P_MENU_ADV: return c ? "ADVANCED (every setting)" : "SIMPLE (the main settings; K/L: advanced)";
    case P_FAST: case P_LAMP_AUTO: case P_AUTO_LAMPS: case P_LAMP_SHADOW_MAPS: case P_LAMP_SHADOW_CUT: case P_SOFT_SUN: case P_LOOK: case P_SKY: case P_SS: return c ? "ON" : "OFF";
    case P_POM: return c ? "ON" : "OFF";
    case 208: case 211: case 227: case 230: return c ? "ON" : "OFF";   // 1.82: the weather, by itself; 1.84: the dark patch under the car
    case P_SS_HALF: return c ? "half (edges kept)" : "full";
    case P_SS_SKIP: return c ? "ON (only past ours)" : "OFF";
    case P_SUN_PATH: return !c ? "the game's (a loop)" : g_p[P_SS].v > 0.5f ? "ours (by the clock)" : "ours: needs SHADOWS > our shadow maps ON";
    case 187: return c <= 0 ? "OFF (all maps, as usual)" : c == 1 ? "only map 1 (red, near)" : c == 2 ? "only map 2 (green)" : c == 3 ? "only map 3 (blue)" : "only map 4 (yellow, far)";
    case 474: case P_SUN_DEBUG: case P_SKY_NIGHT: case P_SSR_SKY: case P_LG + 7: case P_NOISE + 3: case P_SSR_EARLY: case 186: case 188: case 189: case 190: case 195: return c ? "ON" : "OFF";
    case 192: return c <= 0 ? "auto (seen sky, the probe where unseen)" : c == 1 ? "seen sky only (its mean where unseen)" : c == 2 ? "probe only (matched)" : "probe only, as drawn (no matching)";
    case 194: return c ? "ON (stored by the sky's level now)" : "OFF (as seen)";
    case P_NOISE: return c <= 0 ? "none (raw: the noise as it is)" : c == 1 ? "by gloss (puddles sharp)" : "always 3x3 (soft)";
    case P_LG + 1: return c >= 2 ? "ALWAYS ON (by day too: tunnels)" : c ? "ON (at night)" : "OFF (not drawn: faster)";   // (2.2.0-dev.213: 2)
    case P_LG: { static char b[96]; if (c >= 0 && c < g_presetCount) sprintf(b, Ru() ? "%s   (фонарей: %d)" : "%s   (%d lamps)", g_presets[c].name, c < kMaxGroups ? g_groupLamps[c] : 0); else sprintf(b, "-"); return b; }
    case P_LG + 5: { static char b[64]; if (v > 0) sprintf(b, Ru() ? "%.0f м" : "%.0f m", v); else sprintf(b, Ru() ? "как у «Фонарей» (%.0f м)" : "the Lamps' (%.0f m)", g_p[P_LAMP_RADIUS].v); return b; }
    case P_LG + 6: { static char b[64]; if (v > 0) sprintf(b, Ru() ? "%.0f м" : "%.0f m", v); else sprintf(b, Ru() ? "как у «Фонарей» (%.0f м)" : "the Lamps' (%.0f m)", g_p[P_LAMP_REACH].v); return b; }
    case P_HAZE_DAWN: { static char b[64]; sprintf(b, Ru() ? "x%.2f   (сейчас x%.2f%s)" : "x%.2f   (now x%.2f%s)", v, g_hazeMul, g_sunActive ? "" : Ru() ? ": наше солнце выкл" : ": our sun off"); return b; }
    case P_NIGHT_EV: { static char b[64]; sprintf(b, Ru() ? "%+.2f EV   (сейчас ночь на %.0f%%)%s" : "%+.2f EV   (now %.0f%% night)%s", v, g_nightF * 100, g_p[P_LOOK].v > 0.5f ? "" : Ru() ? "  нужен ЦВЕТ ВКЛ" : "  needs LOOK ON"); return b; }
    case P_SUN_COL: return c ? "ours (by its height: orange low)" : "the game's";
    case 272: {   // 1.98c: whose eye adaptation; ours: what it sees now
        static char b[128];
        if (!c) return Ru() ? "игры (ослаблена строкой ниже)" : "the game's (weakened by the row below)";
        if (g_aeDiagOk) sprintf(b, Ru() ? "наша   (сейчас: сцена %+.1f EV от ясного дня, x%.2f от игры)" : "ours   (now: the scene %+.1f EV of a clear day, x%.2f of the game's)", g_aeDiag[4] - g_aeDiag[0], exp2f(g_aeDiag[2] - g_aeDiag[5]));
        else sprintf(b, Ru() ? "наша" : "ours");
        return b;
    }
    case 268: { static char b[64]; if (g_p[272].v > 0.5f) sprintf(b, Ru() ? "%.2f   (только для игры)" : "%.2f   (the game's only)", v); else sprintf(b, "%.2f", v); return b; }
    case 275: case 276: case 277: { static char b[48]; sprintf(b, "%+.1f EV", v); return b; }
    case P_CLOCK: case P_SUNRISE: case P_SUNSET: {   // as a time of day; the clock: now, the sun
        static char b[96];
        float h = idx == P_CLOCK ? g_sp.hour : v;
        int hm = (int)(h * 60 + 0.5f) % 1440;
        if (idx == P_CLOCK) sprintf(b, Ru() ? "%+.2f ч   сейчас %02d:%02d, %s на %.0f° над горизонтом%s" : "%+.2f h   now %02d:%02d, our %s %.0f deg up%s", v, hm / 60, hm % 60,
                                    g_sp.moon ? (Ru() ? "наша луна" : "moon") : (Ru() ? "наше солнце" : "sun"), g_sp.ourEl, g_sunActive ? "" : Ru() ? " (наше солнце выкл)" : " (our sun off)");
        else sprintf(b, "%02d:%02d", hm / 60, hm % 60);
        return b;
    }
    case 491: return c <= 0 ? "everything" : c > kSecN ? "the grass" : kSec[c - 1].name;   // (2.2.0-dev.132)
    case 492: return c <= 0 ? "day and night" : c == 1 ? "day only" : "night only";
    case 494: return c ? "ON (127.0.0.1:27060)" : "OFF";   // (2.2.0-dev.144)
    case 712: return c <= 0 ? "OFF" : c == 1 ? "all" : "without all (list, cut, far, hid)";   // (2.2.0-dev.429)
    case 493: { static char b[32]; if (v <= 0) sprintf(b, "OFF"); else sprintf(b, Ru() ? "%.0f с" : "%.0f s", v); return b; }
    case P_MOON_SHADOWS: return c ? "our moon (the sun's arc, our shadows)" : "the game's moon (its shadows)";
    case P_PBR: return c ? "modern (GGX, PBR)" : "the game's (Blinn-Phong)";
    case P_SS + 2: return c <= 0 ? "2048 x 4 (64 MB)" : c == 1 ? "3072 x 4 (144 MB)" : "4096 x 4 (256 MB)";
    case P_BOUNCE_ALL: return c ? "all lights" : "sun only";
    case P_LAMP_SRC: return c == 0 ? "found only" : c == 1 ? "map + found" : "map only";
    case P_LAMP_RES: return c >= 2 ? "a quarter (fastest)" : c ? "half of the screen" : "the screen's";   // (2.2.0-dev.114: a quarter)
    case P_LOOK_PRESET: return c == 1 ? "overcast photo" : c == 2 ? "clear and punchy" : c == 3 ? "warm film" : c == 4 ? "photo (DLSS-like)" : c == 5 ? "DLSS 5 (uplift)" : "custom";
    case P_KNOCK: return c ? "falls with the post" : "goes out";
    case 546: return c ? "our sun's height (the row below)" : "the game's light (its own clock)";   // 2.2.0-dev.213
    case 547: { static char b[96]; sprintf(b, Ru() ? "%.1f°   (наше солнце сейчас %.1f°, фонари вкл на %.0f%%)" : "%.1f deg   (our sun now %.1f deg, lamps %.0f%% on)", v, g_lampSunEl, (1 - g_lampDayF) * 100); return b; }
    case 549: { static char b[48]; sprintf(b, "%+.1f EV", v); return b; }
    case 461: return c <= 0 ? "OFF (the widest cascade)" : c == 1 ? "ON (all cascades)" : "TEST: nearer cascades only";   // 2.2.0-dev.383
    case 456: return c <= 0 ? "OFF" : c == 1 ? "breakable lamps (Ctrl+B)" : "+ all at game's road lamps";   // 2.2.0-dev.51
    case 457: { static char b[48]; if (v <= 0) sprintf(b, "OFF"); else sprintf(b, Ru() ? "%.0f м" : "%.0f m", v); return b; }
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
        static char b[200];
        if (c <= 0) return "by hand (rain, clouds below)";
        int k = c - 1 < kWxPhaseN ? c - 1 : kWxPhaseN - 1;
        char nt[96]; WxNextText(nt, sizeof(nt));   // (dev.373: then what, when)
        sprintf(b, "%s%s%s%s", WxName(k), g_p[P_WX + 3].v > 0.5f ? (Ru() ? "   (сама)" : "   (by itself)") : "", nt[0] && g_p[P_WX + 3].v > 0.5f ? "  \xE2\x86\x92 " : "", g_p[P_WX + 3].v > 0.5f ? nt : "");
        return b;
    }
    case 648: { static char b[80]; int k = c - 1 < 0 ? 0 : c - 1; sprintf(b, "%d. %s", k + 1, WxName(k)); return b; }   // 2.2.0-dev.371
    case 662: if (v < 0) return "by the clouds (cloudiness)"; break;
    case 671: case 672: { static char b[16]; int hm = (int)(v * 60 + 0.5f) % 1440; sprintf(b, "%02d:%02d", hm / 60, hm % 60); return b; }
    case 647: if (v <= 0) return "OFF (real minutes)"; break;
    case P_SKY + 12: { static const char* w[] = { "custom", "clear", "fair (cumulus)", "cloudy", "overcast", "storm", "cirrus" }; return w[c < 0 ? 0 : c > 6 ? 6 : c]; }
    }
    return 0;
}

// the views, in groups, for the U list
struct ViewItem { int view; const char* group; int dev; };   // (2.2.0-dev.128: dev: the build it came in: its mark, as the settings')
static const ViewItem kViewList[] = {
    { 0, "picture" }, { 1, "picture" }, { 24, "picture" },
    { 4, "shadows" }, { 33, "shadows" }, { 5, "shadows" }, { 2, "shadows" }, { 16, "shadows" }, { 17, "shadows" }, { 18, "shadows" }, { 43, "shadows" }, { 48, "shadows", 271 }, { 50, "shadows", 328 },
    { 3, "light" }, { 7, "light" }, { 21, "light" }, { 22, "light" }, { 23, "light" }, { 49, "light", 275 }, { 8, "light" }, { 6, "light" }, { 44, "light", 112 }, { 45, "light", 112 },
    { 19, "air" }, { 20, "air" },
    { 25, "surfaces" }, { 26, "surfaces" }, { 27, "surfaces" }, { 34, "surfaces" }, { 35, "surfaces" }, { 36, "surfaces" }, { 37, "surfaces" }, { 38, "surfaces" },
    { 39, "cars" }, { 40, "cars" }, { 41, "cars" }, { 54, "cars", 509 },   // (2.2.0-dev.128: were left out of the list)
    { 28, "reflections" }, { 29, "reflections" }, { 30, "reflections" }, { 31, "reflections" }, { 32, "reflections" }, { 46, "reflections", 127 }, { 47, "reflections", 127 },
    { 51, "reflections", 404 }, { 52, "reflections", 404 }, { 53, "reflections", 404 },   // (2.2.0-dev.404: WetDebug)
    { 42, "traffic" },   // (dev.58m)
};
static const int kViewListCount = sizeof(kViewList) / sizeof(kViewList[0]);
static int ViewListPos() { for (int i = 0; i < kViewListCount; ++i) if (kViewList[i].view == g_view) return i; return 0; }

// ---- lines of coloured pieces (dev.33: UTF-8; f 1 bold, 2 the symbol font (icons, sliders: whole cells wide);
// hl: the selected row's bar behind it)
struct MSeg { char t[240]; COLORREF c; unsigned char f; };
struct MLine { MSeg s[20]; int n; short bar; bool hl; unsigned char col; };   // (col: dev.35 0 full width, 1 the sections, 2 the open one)   // (bar: 1.98c a colour strip drawn under a setting: its parameter)
static MLine g_ml[110];
static int g_mlN;
static unsigned char g_mcol;   // dev.35: the column new lines go to
static void MNew() { if (g_mlN < 110) { g_ml[g_mlN].n = 0; g_ml[g_mlN].bar = 0; g_ml[g_mlN].hl = false; g_ml[g_mlN].col = g_mcol; ++g_mlN; } }
static void MSegAddV(COLORREF c, unsigned char f, const char* fmt, va_list ap)
{
    if (!g_mlN) MNew();
    MLine& L = g_ml[g_mlN - 1];
    if (L.n >= 20) return;   // (2.2.0-dev.117: 20, the marks' legend)
    _vsnprintf(L.s[L.n].t, sizeof(L.s[0].t) - 1, fmt, ap);
    L.s[L.n].t[sizeof(L.s[0].t) - 1] = 0;
    L.s[L.n].c = c;
    L.s[L.n].f = f;
    ++L.n;
}
static void MSegAdd(COLORREF c, const char* fmt, ...) { va_list ap; va_start(ap, fmt); MSegAddV(c, 0, fmt, ap); va_end(ap); }
static void MSegSym(COLORREF c, const char* fmt, ...) { va_list ap; va_start(ap, fmt); MSegAddV(c, 2, fmt, ap); va_end(ap); }
static void MSegBold(COLORREF c, const char* fmt, ...) { va_list ap; va_start(ap, fmt); MSegAddV(c, 1, fmt, ap); va_end(ap); }
static void MSegMark(COLORREF c, const char* fmt, ...) { va_list ap; va_start(ap, fmt); MSegAddV(c, 3, fmt, ap); va_end(ap); }   // (2.2.0-dev.117: one cell)
#define MLINE(c, ...) do { MNew(); MSegAdd(c, __VA_ARGS__); } while (0)

static const COLORREF C_TITLE = RGB(245, 245, 245), C_ON = RGB(90, 225, 120), C_OFF = RGB(235, 95, 85), C_GROUP = RGB(110, 190, 255),
                      C_ITEM = RGB(205, 205, 205), C_SEL = RGB(255, 215, 90), C_HINT = RGB(135, 165, 195), C_DIM = RGB(125, 125, 125),
                      C_MSG = RGB(255, 190, 110), C_OBJ = RGB(240, 160, 90), C_EXP = RGB(255, 185, 0),
                      C_NEW = RGB(80, 235, 90),    // (1.99: the new settings' dot)
                      C_BAR = RGB(95, 170, 255), C_SUB = RGB(150, 150, 175), C_HELP = RGB(185, 205, 225);   // (dev.33)
static const COLORREF C_HL = RGB(66, 56, 20);   // (dev.33: the selected row's bar)
// 2.2.0-dev.48: the group list's state (its keys: newlook.cpp GroupPickTick)
static bool g_gpOpen;
static int g_gpCur = -1;          // the group under the cursor (-1 = custom)
static char g_gpFilter[32];
static int GpList(int* out);
// 2.2.0-dev.48: a lamp colour as a swatch (its brightest channel full)
static COLORREF Swatch(const float* c)
{
    float m = c[0] > c[1] ? c[0] : c[1]; if (c[2] > m) m = c[2];
    if (m <= 0) return RGB(60, 60, 60);
    return RGB((int)(255 * sqrtf(c[0] / m)), (int)(255 * sqrtf(c[1] / m)), (int)(255 * sqrtf(c[2] / m)));
}
// 2.2.0-dev.54: the template list's state (its keys: newlook.cpp TplListTick)
static bool g_tlOpen, g_tlDown[256];
static int g_tlCur;
// the template list (Ctrl+H): a row each: name, lamps on the map, lamps per post; the cursor, the lamp's own marked
static void TplListDraw(const MapLamp* L)
{
    MNew();
    MSegSym(C_GROUP, "▦");
    MSegBold(C_GROUP, " TEMPLATES (%d of 64)", g_tplCount);
    // (2.2.0-dev.150: one name's templates are a set: its row, and its templates under it while the cursor is in it
    // (as the menu's groups); a set of one is one row. 22 rows at most, round the cursor)
    static int ord[kTplMax];
    struct Row { int t, kind, k, n; };   // kind 0: one template, 1: a set's row, 2: a template in an open set
    static Row rows[kTplMax * 2];
    int n = TplOrder(ord), nr = 0, curRow = 0;
    for (int q = 0; q < n; ) {
        int e = q;
        while (e < n && TplSameSet(ord[e], ord[q])) ++e;
        int sz = e - q;
        bool open = false;
        for (int r = q; r < e; ++r) if (ord[r] == g_tlCur) open = true;
        if (sz == 1) { if (ord[q] == g_tlCur) curRow = nr; rows[nr++] = { ord[q], 0, 1, 1 }; }
        else {
            if (!open) rows[nr++] = { ord[q], 1, 0, sz };
            else {
                rows[nr++] = { ord[q], 1, 0, sz };
                for (int r = q; r < e; ++r) { if (ord[r] == g_tlCur) curRow = nr; rows[nr++] = { ord[r], 2, r - q + 1, sz }; }
            }
        }
        q = e;
    }
    int from = curRow - 11; if (from > nr - 22) from = nr - 22; if (from < 0) from = 0;
    if (from > 0) MLINE(C_DIM, "    ... %d above", from);
    for (int ri = from; ri < nr && ri < from + 22; ++ri) {
        const Row& R = rows[ri];
        int t = R.t;
        const Template& T = g_tpl[t];
        float c[3] = { 0.5f, 0.5f, 0.5f };
        if (T.nb) { if (T.b[0].group >= 0 && T.b[0].group < g_presetCount) ColourOf(g_presets[T.b[0].group].hue, g_presets[T.b[0].group].sat, 1, c); else memcpy(c, T.b[0].c, 12); }
        MNew();
        if (R.kind == 1) {   // a set: its name, how many, its lamps
            bool open = false, own = false;
            int lamps = 0;
            for (int q = 0; q < g_tplCount; ++q) if (TplSameSet(q, t)) { lamps += TplLampCount(q); if (q == g_tlCur) open = true; if (L && L->tpl == q) own = true; }
            MSegAdd(open ? C_GROUP : C_DIM, open ? "  ▾ " : own ? "  * " : "  ▸ ");
            MSegSym(Swatch(c), "●");
            MSegAdd(open ? C_GROUP : C_ITEM, " %-28.28s", T.name);
            MSegAdd(C_DIM, "  %4d lamps on the map   %d templates", lamps, R.n);
            continue;
        }
        bool cur = t == g_tlCur, own = L && L->tpl == t;
        if (cur) g_ml[g_mlN - 1].hl = true;
        if (R.kind == 2) MSegAdd(cur ? C_SEL : C_DIM, cur ? "      > " : own ? "      * " : "        ");
        else MSegAdd(cur ? C_SEL : C_DIM, cur ? "  > " : own ? "  * " : "    ");
        MSegSym(Swatch(c), "●");
        char nm[48];
        if (R.kind == 2) sprintf(nm, "%d", R.k); else sprintf(nm, "%.24s", T.name);
        int w = R.kind == 2 ? 24 : 28;
        if (cur) MSegBold(C_SEL, " %-*.*s", w, w, nm); else MSegAdd(own ? C_GROUP : C_ITEM, " %-*.*s", w, w, nm);
        MSegAdd(C_DIM, "  %4d lamps on the map   %d a %s", TplLampCount(t), T.nb * (T.nrep > 1 ? T.nrep : 1), T.stat ? "object" : "post");
        MSegAdd(C_DIM, "   group %s", T.nb && T.b[0].group >= 0 && T.b[0].group < g_presetCount ? g_presets[T.b[0].group].name : "none");
    }
    if (from + 22 < nr) MLINE(C_DIM, "    ... %d below", nr - from - 22);
    if (!g_tplCount) MLINE(C_DIM, "    none yet: select a lamp tied to a post (Shift+N), Shift+H");
    MLINE(C_DIM, "  any object: select an untied lamp on it, pointer on the object, Shift+H");   // (2.2.0-dev.147)
    MLINE(C_HINT, "  I/O or Up/Down move   Ctrl or Shift + I/O: the set before / after   Enter: its lamps selected   Esc close");
    MLINE(C_HINT, "  K/L or Left/Right: its lamps' group (Shift: the whole set's)   Shift+Enter: the whole set's lamps");
    MLINE(C_HINT, "  Ctrl+U: the selected lamp's settings into it and its lamps   Ctrl+R rename (a used name: into that set)");
    MLINE(C_HINT, "  Ctrl+D delete it (lamps stay)   Ctrl+X it AND its lamps");
    MLINE(C_DIM, "  * = this lamp's template   a post made again replaces its template; an object's never does");
}
// 2.2.0-dev.48: the group list (Ctrl+G): three a row, colour, name, lamps; the cursor, the lamp's own group marked
static void GroupListDraw(const MapLamp& L)
{
    int list[kMaxGroups + 2], n = GpList(list);
    MNew();
    MSegSym(C_GROUP, "\xE2\x96\xA6");
    MSegBold(C_GROUP, " GROUPS (%d)", g_presetCount);
    MSegAdd(C_ITEM, "   find: ");
    MSegBold(C_SEL, "%s_", g_gpFilter);
    MSegAdd(C_HINT, "   (type)");
    // 2.2.0-dev.339: up to 256 groups: 20 rows shown round the cursor's
    int rows = (n + 2) / 3, curRow = 0;
    for (int i = 0; i < n; ++i) if (list[i] == g_gpCur) curRow = i / 3;
    int r0 = curRow - 10, r1;
    r0 = r0 > rows - 20 ? rows - 20 : r0;
    r0 = r0 < 0 ? 0 : r0;
    r1 = r0 + 20 < rows ? r0 + 20 : rows;
    if (r0 > 0) MLINE(C_DIM, "  ... %d more above", r0 * 3);
    for (int r = r0; r < r1; ++r) {
        MNew();
        MSegAdd(C_ITEM, "  ");
        for (int c = 0; c < 3 && r * 3 + c < n; ++c) {
            int g = list[r * 3 + c];
            bool cur = g == g_gpCur, own = g == L.group;
            float gc[3] = { 0.5f, 0.5f, 0.5f };
            if (g >= 0) ColourOf(g_presets[g].hue, g_presets[g].sat, 1, gc); else memcpy(gc, L.c, 12);
            char nm[64];
            if (g >= 0) _snprintf(nm, sizeof(nm), "%-18.18s%4d", g_presets[g].name, g < kMaxGroups ? g_groupLamps[g] : 0);
            else _snprintf(nm, sizeof(nm), "%-22s", "custom (own colour)");
            nm[sizeof(nm) - 1] = 0;
            MSegAdd(cur ? C_SEL : C_DIM, cur ? "> " : own ? "* " : "  ");
            MSegSym(g >= 0 ? Swatch(gc) : C_DIM, "\xE2\x97\x8F");
            if (cur) MSegBold(C_SEL, " %s   ", nm);
            else MSegAdd(g >= 0 && g_presets[g].on < 0.5f ? C_DIM : own ? C_GROUP : C_ITEM, " %s   ", nm);
        }
    }
    if (r1 < rows) MLINE(C_DIM, "  ... %d more below", n - r1 * 3);
    if (!n) MLINE(C_DIM, "  no group has \"%s\" in its name (Backspace, Esc)", g_gpFilter);
    MLINE(C_HINT, "  arrows move   Enter: %d lamp(s) into it   Esc close", MultiCount() > 1 ? MultiCount() : 1);
    MLINE(C_HINT, "  Ctrl+N new group   Ctrl+R rename   Ctrl+D delete");
    MLINE(C_DIM, "  * = this lamp's group   grey = off   the number = its lamps");
}

// dev.33: each group's icon (the symbol font): the menu, the sections, DroneCam
static const char* GroupIcon(int g)
{
    static const char* k[] = { "\xE2\x98\x80", "\xE2\x98\x81", "\xE2\x98\x82", "\xE2\x97\x90", "\xE2\x97\x8D", "\xE2\x89\x8B", "\xE2\x97\x88",
                               "\xE2\x89\x88", "\xE2\x96\xA6", "\xE2\x9C\xA6", "\xE2\x97\x89", "\xE2\x98\x94", "\xE2\x9D\x80", "\xE2\x9C\xBA", "\xE2\x96\xB0" };   // (2.2.0-dev.464: CARS)
    if (g <= 0) return "\xE2\x9A\x99";            // the menu: a gear
    if (g == 1 + kSecN) return "\xE2\x9C\x88";    // DroneCam: a plane
    if (g == 2 + kSecN) return "\xE2\x97\x8E";    // 2.2.0 the photo mode: a lens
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
    int d = P.step >= 0.999f ? 0 : P.step >= 0.099f ? 1 : P.step >= 0.0099f ? 2 : P.step >= 0.00099f ? 3 : 4;
    while (d < (P.step < 0.00099f ? 4 : 3) && fabsf(v * powf(10.0f, (float)d) - floorf(v * powf(10.0f, (float)d) + 0.5f)) > 0.02f) ++d;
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
    MSegAdd(g_userOn ? C_ON : C_OFF, "%s", L(!g_userOn ? "[ OFF - the game's own picture ]" : g_enabled ? "[ ON ]" : "[ ON - every section off: no cost ]"));   // (dev.332)
    MSegAdd(C_DIM, "  Y      ");
    MSegAdd(C_TITLE, "%s", L("view: "));
    MSegAdd(g_view ? C_SEL : C_ITEM, "%d %s", g_view, kViews[g_view]);   // (1.98c: with its number)
    {   // 2.2.0-dev.304: the tabs
        MNew();
        for (int t = 0; t < kTabN; ++t) {
            if (t == TAB_DC && !DcOk()) continue;
            if (t == TAB_MAIN && g_menuTab != TAB_MAIN) continue;   // (2.2.0-dev.335: the windows' tab)
            if (t == g_menuTab) MSegBold(C_SEL, " [ %s ] ", L(kTabNames[t]));
            else MSegAdd(C_GROUP, "   %s   ", L(kTabNames[t]));
        }
        MSegAdd(C_HINT, "%s", L("     U: next tab"));
    }
    if (g_lampMsg[0]) MLINE(C_MSG, "%s", g_lampMsg);
    if (DbgOn()) { char dl[256]; DbgLine(dl, sizeof dl); MLINE(C_MSG, "%s", dl); }   // 2.2.0-dev.33
    if (!g_viewPicker) {   // (1.99: what the dots mean; 2.2.0-dev.117: the marks by version, MarkOf)
        MenuSeenNote();
        MNew();
        MSegMark(C_STAR, MK_STAR);
        MSegAdd(C_DIM, "%s", L(" new to you   added in dev."));
        static const int ages[] = { 1, 3, 6, 10, 15, 20 };
        for (int k = 0; k < 6; ++k) { MSegMark(AgeColor(ages[k]), ages[k] <= 1 ? MK_BIG : MK_DOT); MSegAdd(C_DIM, "%d ", NlDev() - kVerBase - ages[k]); }
        MSegMark(AgeColor(99), MK_DOT);
        MSegAdd(C_DIM, "%s", L("older  "));
        MSegMark(AgeColor(3), MK_RING);
        MSegAdd(C_DIM, "%s", L(" changed  "));
        MSegMark(C_EXP, MK_SQ);
        MSegAdd(C_DIM, "%s", L(" experimental"));
    }
    MNew();

    bool editSel = g_view == 24 && (g_lampSel >= 0 || g_zoneSel >= 0);   // I/O/K/L work on the selected lamp / zone
    if (g_viewPicker) {
        // ---- the view list
        MLINE(C_GROUP, "%s", L("VIEWS   [I/O] choose (shown at once)   [U] next tab"));
        const char* last = "";
        int pos = ViewListPos();
        // 2.2.0-dev.130: a window of rows round the chosen one (the list, with its group lines, ran off the text's
        // bottom: 42 and the traffic's group were not seen, the user); its size the settings' (shrunk to fit)
        static short rows[160];   // >= 0 an item, < 0 -1 - the item whose group line it is
        int nr = 0, rowPos = 0;
        for (int i = 0; i < kViewListCount && nr < 158; ++i) {
            if (strcmp(last, kViewList[i].group)) { rows[nr++] = (short)(-1 - i); last = kViewList[i].group; }
            if (i == pos) rowPos = nr;
            rows[nr++] = (short)i;
        }
        int maxR = g_menuWin > 8 ? g_menuWin : 8;
        int r0 = 0, r1 = nr;
        if (nr > maxR) {
            r0 = rowPos - maxR / 2;
            if (r0 > nr - maxR) r0 = nr - maxR;
            if (r0 < 0) r0 = 0;
            r1 = r0 + maxR;
        }
        if (r0 > 0) MLINE(C_DIM, "    ^ %d more", r0);
        last = "";
        for (int r = r0; r < r1; ++r) {
            int i = rows[r] < 0 ? -1 - rows[r] : rows[r];
            if (rows[r] < 0 || strcmp(last, kViewList[i].group)) {
                if (rows[r] >= 0) MLINE(C_DIM, "  %s ...", kViewList[i].group);   // (the window starts inside a group)
                else MLINE(C_DIM, "  %s", kViewList[i].group);
                last = kViewList[i].group;
                if (rows[r] < 0) continue;
            }
            // (2.2.0-dev.128: + the mark: a star new to you, a dot by its age, as the settings')
            COLORREF ic = i == pos ? C_SEL : C_ITEM, mc = ic;
            const char* mk = " ";
            int vd = kViewList[i].dev;
            if (vd > 0) {
                if (vd > SeenDev()) { mc = C_STAR; mk = MK_STAR; }
                else { mc = AgeColor(NlDev() - vd); mk = NlDev() - vd <= 1 ? MK_BIG : MK_DOT; }
            }
            MNew();
            MSegAdd(ic, "    %s %2d ", i == pos ? ">" : " ", kViewList[i].view);
            MSegMark(mc, "%s", mk);
            MSegAdd(ic, " %s", kViews[kViewList[i].view]);
        }
        if (r1 < nr) MLINE(C_DIM, "    v %d more", nr - r1);
    } else {
        // ---- 2.2.0-dev.304: the tab's sections on the left (icon, name, mark, on / off), the selected one's rows on the right:
        // its switch, its main settings, its sub-headings (closed: one row and how many; L opens, K closes)
        int selGroup = editSel ? -1 : g_orderGroup[g_sel % g_orderCount];
        int selHead = editSel ? 0 : g_orderHead[g_sel % g_orderCount];
        int selP = editSel || selHead ? -1 : SelIdx();
        bool adv = true;
        if (g_menuTab == TAB_LAMPS) {   // the lamp groups round the camera
            int cnt[kMaxGroups + 1] = {}, any = 0;
            for (int k = 0; k < g_mapCount; ++k) {
                if (!g_camKnown || Dist2(g_map[k].p, g_cam[3]) > 60.0f * 60.0f) continue;
                int g = g_map[k].group;
                ++cnt[g >= 0 && g < kMaxGroups ? g : kMaxGroups]; ++any;
            }
            MNew();
            MSegBold(C_GROUP, "%s", L("LAMP GROUPS WITHIN 60 M: "));
            int shown = 0;
            for (int pass = 0; pass < 8 && any; ++pass) {   // the biggest first
                int best = -1;
                for (int g = 0; g <= kMaxGroups; ++g) if (cnt[g] > 0 && (best < 0 || cnt[g] > cnt[best])) best = g;
                if (best < 0) break;
                float gc[3] = { 0.6f, 0.6f, 0.6f };
                if (best < kMaxGroups && best < g_presetCount) ColourOf(g_presets[best].hue, g_presets[best].sat, 1, gc);
                bool own = g_lampSel >= 0 && g_lampSel < g_mapCount && g_map[g_lampSel].group == (best < kMaxGroups ? best : -1);
                MSegSym(Swatch(gc), "  \xE2\x97\x8F");
                MSegAdd(own ? C_SEL : C_ITEM, " %s %d", best < kMaxGroups && best < g_presetCount ? g_presets[best].name : L("custom"), cnt[best]);
                cnt[best] = 0; ++shown;
            }
            if (!shown) MSegAdd(C_DIM, "%s", L(g_camKnown ? "no map lamps here" : "(the camera not known yet)"));
            MNew();
        }
        if (!(g_menuTab == TAB_LAMPS && editSel)) {
            int gs[40], ng = TabGroups(g_menuTab, gs);
            for (int gi = 0; gi < ng; ++gi) {
                int gI = gs[gi], s = gI - 1;
                bool open = gI == selGroup;
                bool ph = s == kSecN + 1;   // (2.2.0: the photo mode's group)
                bool dc = s == kSecN || ph;   // (dev.24: DroneCam's group)
                const char* gName = s < 0 ? L("QUALITY & MENU") : L(ph ? kPhName : dc ? kDcName : kSec[s].name);
                bool secOn = s < 0 || (ph ? g_p[P_PHOTO_ON].v > 0.5f : dc ? g_p[P_DC0].v > 0.5f : g_p[SecP(s)].v > 0.5f);
                g_mcol = 1;
                MNew();
                if (open) g_ml[g_mlN - 1].hl = true;
                MSegSym(open ? C_SEL : C_GROUP, open ? "\xE2\x96\xB8" : " ");
                MSegSym(secOn ? C_GROUP : C_DIM, "%s", GroupIcon(gI));
                MSegBold(open ? C_SEL : C_GROUP, " %s", Pad(gName, 36));
                { COLORREF mc; const char* mk; if (s >= 0 && SecMarkOf(s, mc, mk)) MSegMark(mc, "%s", mk); else MSegAdd(C_DIM, " "); }
                if (s >= 0) MSegAdd(secOn ? C_ON : C_OFF, " %s", L(secOn ? "ON" : "OFF"));
                if (!open) continue;
                g_mcol = 2;
                MNew();
                MSegSym(C_BAR, "%s", GroupIcon(gI));
                MSegBold(C_TITLE, " %s", gName);
                if (s >= 0) MSegAdd(secOn ? C_ON : C_OFF, "   %s", L(secOn ? "ON" : "OFF"));
                if (!dc && s >= 0 && s < kSecN && g_qbCost[s] > -1e8f) MSegAdd(g_qbCost[s] > 2 ? C_OFF : C_DIM, "   %s", QbCostText(s));
                MNew();
                int k0 = 0, k1;
                while (k0 < g_orderCount && g_orderGroup[k0] != gI) ++k0;
                k1 = k0;
                while (k1 < g_orderCount && g_orderGroup[k1] == gI) ++k1;
                int n = k1 - k0, selRow = g_sel % g_orderCount - k0;
                if (selRow < 0 || selRow >= n) selRow = 0;
                int first = 0, last = n, W = g_menuWin;
                if (n > W) { first = selRow - W / 2 < 0 ? 0 : selRow - W / 2; last = first + W < n ? first + W : n; if (last - first < W) first = last - W < 0 ? 0 : last - W; }
                if (first > 0) MLINE(C_DIM, "        ... %d %s", first, L("more above"));
                for (int r = first; r < last; ++r) {
                    int k = k0 + r, idx = g_order[k], h = g_orderHead[k];
                    bool sel = k == g_sel % g_orderCount;
                    if (h > 0) {   // a sub-heading
                        bool o = g_subOpen[h];
                        MNew();
                        if (sel) g_ml[g_mlN - 1].hl = true;
                        MSegAdd(sel ? C_SEL : C_SUB, "  %s ", sel ? ">" : " ");
                        MSegSym(sel ? C_SEL : C_SUB, "%s", o ? "\xE2\x96\xBE" : "\xE2\x96\xB8");
                        MSegBold(sel ? C_SEL : o ? C_SUB : C_GROUP, " %s", L(kSubHeads[h - 1]));
                        if (!o) MSegAdd(C_DIM, "  (%d)", g_orderHeadN[k]);
                        continue;
                    }
                    const Param& P = g_p[idx];
                    float uv = UserValue(idx);
                    bool dim = !secOn && SecOf(idx) < 0 && idx != P_DC0 && idx != P_PHOTO_ON;   // (a switched-off section's settings: grey, their own values)
                    MNew();
                    if (sel) g_ml[g_mlN - 1].hl = true;
                    if (SecOf(idx) >= 0 || idx == P_DC0 || idx == P_PHOTO_ON) MSegAdd(sel ? C_SEL : C_ITEM, "  %s %s", sel ? ">" : " ", Pad(L("the whole section"), 40));
                    else {
                        const char* ind = "    ";
                        COLORREF mc; const char* mk;
                        if (MarkOf(idx, mc, mk)) { MSegAdd(C_DIM, "  "); MSegMark(mc, "%s", mk); ind = ""; }   // (2.2.0-dev.117: by version)
                        MSegAdd(sel ? C_SEL : dim ? C_DIM : C_ITEM, "%s%s %s", ind, sel ? ">" : " ", Pad(LabelOf(idx, P.label), 38));
                    }
                    const char* ch = ChoiceText(idx, uv);
                    if (ch) {
                        bool isOff = !strcmp(ch, "OFF"), isOn = !strncmp(ch, "ON", 2);
                        MSegAdd(dim ? C_DIM : isOff ? C_OFF : isOn ? C_ON : (sel ? C_SEL : C_ITEM), "%s", L(ch));
                    } else {
                        char vb[32];
                        strcpy(vb, ValueText(P, uv));
                        MSegAdd(dim ? C_DIM : sel ? C_SEL : C_ITEM, "%s", Pad(vb, 7));
                        if (SecOf(idx) < 0) MSlider(P, uv, dim);
                    }
                    if (uv != P.def && SecOf(idx) < 0 && idx != P_QUALITY && idx != P_LANG && idx != P_DC0 && idx != P_PHOTO_ON) MSegAdd(C_DIM, "   (%s %s)", L("default"), ValueText(P, P.def));
                    if (dim && SecKilling(idx) >= 0) MSegAdd(C_DIM, "%s", L("   (the section is off)"));
                    if (idx >= 287 && idx <= 289 && g_p[285].v > 0.5f) { MNew(); g_ml[g_mlN - 1].bar = (short)idx; MSegAdd(C_DIM, " "); }   // (1.98c: its colour strip)
                    if (g_bench[idx].valid) {
                        const BenchRes& br = g_bench[idx];
                        double c = br.on - br.off;
                        if (fabs(c) < br.noise) MSegAdd(C_DIM, "   bench: under the noise (%.2f ms)", br.noise);
                        else MSegAdd(c > 1.0 ? C_OFF : C_DIM, "   bench %+.2f ms%s", c, br.bound ? "" : " (or more)");
                    }
                    if (g_ppCostOk[idx][0] || g_ppCostOk[idx][1]) {   // 1.98c: the pass profile's (Ctrl+Shift+B): what it costs
                        char cb2[120], *q = cb2;
                        float most = 0;
                        q += sprintf(q, "   costs:");
                        for (int d = 0; d < 2; ++d) {
                            if (!g_ppCostOk[idx][d]) continue;
                            float c = g_ppCost[idx][d], e = g_ppCostErr[idx][d];
                            if (c > most) most = c;
                            if (fabsf(c) <= e * 1.5f) q += sprintf(q, " %s ~0", d ? "night" : "day");
                            else q += sprintf(q, " %s %.2f ms", d ? "night" : "day", c);
                        }
                        MSegAdd(most > 1.0f ? C_OFF : C_DIM, "%s", cb2);
                    }
                }
                if (last < n) MLINE(C_DIM, "        ... %d %s", n - last, L("more below"));
            }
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
        if (selHead > 0) {   // 2.2.0-dev.304
            MNew(); MSegSym(C_BAR, "%s", g_subOpen[selHead] ? "\xE2\x96\xBE" : "\xE2\x96\xB8"); MSegBold(C_TITLE, " %s", L(kSubHeads[selHead - 1]));
            MLINE(C_HELP, "%s", L("    L opens it, K closes it, J either way"));
        } else if (selP >= 0 && !secHead) {
            const Param& P = g_p[selP];
            MNew();
            MSegSym(C_BAR, "\xE2\x93\x98");
            MSegBold(C_TITLE, " %s", LabelOf(selP, P.label));
            {   // (2.2.0-dev.117: its mark and the build it came in)
                COLORREF mc; const char* mk; int dv = 0;
                if (MarkOf(selP, mc, mk, &dv)) {
                    MSegAdd(C_DIM, "   ");
                    MSegMark(mc, "%s", mk);
                    const ParamVer* v = VerOf(selP);
                    if (dv < 0) MSegAdd(C_DIM, "%s", L(" experimental"));
                    else MSegAdd(C_DIM, " %s dev.%d", L(v && v->c ? "changed in" : "new in"), dv - kVerBase);
                }
            }
            if (help) MWrap(C_HELP, help, hw, adv ? 7 : 3, "    ");
            if (!ChoiceText(selP, UserValue(selP)))
                MLINE(C_DIM, "    %s %g .. %g   %s %g   %s %g", L("range"), P.mn, P.mx, L("step"), P.step, L("default"), P.def);
            if (selP == 591) {   // 2.2.0-dev.265: what BakeScan has kept (its debug)
                char sp[MAX_PATH];
                sprintf(sp, "%sNewLook_bake\\scan.bin", g_dir);
                WIN32_FILE_ATTRIBUTE_DATA fa;
                double mb = GetFileAttributesExA(sp, GetFileExInfoStandard, &fa) ? ((double)fa.nFileSizeHigh * 4294967296.0 + fa.nFileSizeLow) / 1048576.0 : 0;
                if (g_scWasOn) MLINE(C_OBJ, L("    kept: %llu cells in %u blocks, scan.bin %.1f MB; %llu points seen; %d cells waiting (saved every 30 s)"), g_scSaved, g_scBlocks, mb, g_scPoints, g_scN);
                else MLINE(C_DIM, L("    scan.bin: %.1f MB (NewLookBake.exe reads it; delete it to start over)"), mb);
            }
            if (selP == 593) {   // 2.2.0-dev.270 (LampPenTiles): the last read-back
                if (g_p[593].v < 0.5f || g_penTiles < 0) MLINE(C_DIM, "%s", L("    on: yellow a penumbra pixel, red its tile, green a tile without (the shares in NewLook.log)"));
                else MLINE(C_OBJ, L("    tiles with lamps: %d, with a penumbra: %d (%d%%); penumbra pixels %.1f%%"), g_penTiles, g_penSoft,
                           g_penTiles ? g_penSoft * 100 / g_penTiles : 0, 100.0f * g_penPx);
                if (g_p[593].v > 0.5f && g_penTiles >= 0 && g_penSplit)
                    MLINE(C_OBJ, L("    screen rays (of the pixels with lamps): car %.1f%%, long %.1f%%"), 100.0f * g_penCar, 100.0f * g_penLong);
            }
            if (selP == 592) {   // 2.2.0-dev.267 (LampBaked): the bake read, the table, the lamps changed since
                if (!g_bkThread) MLINE(C_DIM, "%s", L(g_viewR == 24 ? "    off in the lamp editor (every lamp live there)" : "    NewLookBake.exe makes NewLook_bake\\light.nlb (area_light.nlb: a test square)"));
                else {
                    char info[200];
                    EnterCriticalSection(&g_bkCs); strcpy(info, g_bkInfo); LeaveCriticalSection(&g_bkCs);
                    MLINE(C_OBJ, "    %s", info[0] ? info : L("reading..."));
                    if (g_bkValid) MLINE(C_OBJ, L("    round the camera: %d cells in %d tiles (to %.0f m), %d%% of the table%s"), g_bkCells, g_bkTiles, g_bkC[3], g_bkCells * 100 / kBkSize, g_bkDrop ? " !" : "");
                    if (g_bkLampsN) MLINE(g_bkStaleN ? C_MSG : C_DIM, L("    map lamps baked: %d; changed since the bake: %d (live round them: bake again)"), g_bkBakedN, g_bkStaleN);
                }
            }
        } else if (selGroup > kSecN) {
            bool ph = selGroup == 2 + kSecN;
            MNew(); MSegSym(C_BAR, "%s", GroupIcon(selGroup)); MSegBold(C_TITLE, " %s", L(ph ? kPhName : kDcName));
            MWrap(C_HELP, L(ph ? kPhHint : kDcHint), hw, adv ? 7 : 3, "    ");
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
            float lcol[3];
            LampColour(L, lcol);
            int mn = MultiCount();
            MNew();
            MSegSym(Swatch(lcol), "\xE2\x97\x8F");
            MSegBold(C_OBJ, " LAMP %d", g_lampSel + 1);
            MSegAdd(C_DIM, "   at %.1f %.1f %.1f", L.p[0], L.p[1], L.p[2]);
            if (mn > 1) MSegBold(RGB(70, 220, 255), "   + %d more selected", mn - 1);
            if (g_tlOpen) TplListDraw(&L);   // (2.2.0-dev.54)
            else if (g_gpOpen) GroupListDraw(L);
            else for (int oi = 0; oi < kLampPropN; ++oi) {
                int q = kLampOrder[oi];
                char v[96];
                if (q == 0) sprintf(v, "%s", L.group < 0 ? "custom (own colour)" : g_presets[L.group].name);
                else if (q == 1) sprintf(v, "%.0f%s", g_selHue, L.group >= 0 ? "   (the group's)" : "");
                else if (q == 2) sprintf(v, "%.2f%s", g_selSat, L.group >= 0 ? "   (the group's)" : "");
                else if (q == 3) sprintf(v, "%.2f%s", g_selPow, L.group >= 0 ? "   (the group's)" : "");
                else if (q == 5) sprintf(v, L.cone > 0 ? "%.0f   (a spot)" : "0   (all round)", L.cone);
                else if (q == 6) sprintf(v, "%.0f%s", L.aimYaw, L.cone > 0 || L.width > 0 || L.height > 0 ? "" : "   (for a spot or a shape)");
                else if (q == 7) sprintf(v, "%.0f   (-90 down, 0 level, 90 up)", L.aimPitch);
                else if (q == 8) sprintf(v, L.width > 0 || L.height > 0 ? "%.2f   (a rectangle facing the aim: a sign)" : "%.2f   (0 0: a point)", L.width);
                else if (q == 9) sprintf(v, "%.2f", L.height);
                else if (q == 10) sprintf(v, !L.glowSet ? "1.0   (default)" : L.glow <= 0 ? "0   (none)" : "%.1f", L.glow);
                else if (q == 11) sprintf(v, L.glowSet && L.glowR > 0 ? "%.1f m" : "0   (the Lamps' light radius)", L.glowR);
                else if (q == 12) sprintf(v, "%.1f%s", L.beam, L.cone > 0 ? "   (x the Lamps' cone)" : "   (for a spot)");
                else if (q == 15) {   // 2.2.0-dev.87
                    bool g = L.group >= 0 && L.group < g_presetCount;
                    if (L.prio >= 0) sprintf(v, "%d   (its own; 0 never cut .. 5 first)", L.prio);
                    else sprintf(v, "%d   (%s; Ctrl+K/L its own)", g ? (int)(g_presets[L.group].prio + 0.5f) : 2, g ? "the group's" : "default");
                }
                else if (q == 16) {
                    bool g = L.group >= 0 && L.group < g_presetCount;
                    if (L.stat >= 0) sprintf(v, "%s   (its own)", L.stat > 0 ? "on" : "off");
                    else sprintf(v, "%s   (%s; Ctrl+K/L its own)", g && g_presets[L.group].stat > 0.5f ? "on" : "off", g ? "the group's" : "default");
                }
                else if (q == 14) { if (L.fit > 0) sprintf(v, "%.2f   (its own: nothing nearer casts)", L.fit); else sprintf(v, "%.2f   (LampShadowFitting)", g_p[464].v); }
                else if (q == 17) sprintf(v, "%s", LampShownBreakable(L) ? "yes   (out when knocked down)" : L.breakable == 2 ? "no   (never out)" : "no");   // 2.2.0-dev.365
                else if (q == 18) { bool ga = L.group >= 0 && L.group < g_presetCount && g_presets[L.group].on > 1.5f; sprintf(v, "%s", ga ? "yes   (the group's; Ctrl+K/L this lamp)" : L.always ? "yes   (this lamp's own)" : "no   (at night)"); }
                else if (q == 19) { const char* sx = L.cone > 0 ? "" : "   (for a spot)"; if (L.spill > 0) sprintf(v, "%g %%%s", L.spill, sx); else sprintf(v, "0   (only the cone)%s", sx); }   // 2.2.0-dev.413
                else if (q == 13) sprintf(v, "%.1f%s", L.halo, L.cone > 0 || L.width > 0 || L.height > 0 ? "   (x the Lamps' halo)" : "   (for a spot or a shape)");
                else if (q == 20) sprintf(v, "%s", L.blink ? "ON" : "off");   // 2.2.0-dev.450
                else if (q >= 21 && q <= 25) { float t = q == 21 ? L.bOn : q == 22 ? L.bOff : q == 23 ? L.bIn : q == 24 ? L.bOut : L.bPh; if (L.blink) sprintf(v, "%g s", t); else sprintf(v, "-"); }
                else if (L.channel) sprintf(v, "%d   (cut by zones of channel %d and zones for all)", L.channel, L.channel);
                else sprintf(v, "0   (cut only by zones for all lamps)");
                // 2.2.0-dev.48: in sections (an icon and a name at the first row of each), the group's own values in blue
                static const char* secIcon[] = { "\xE2\x96\xA6", "\xE2\x97\x89", "\xE2\x97\x88", "\xE2\x86\x97", "\xE2\x9C\xA6", "\xE2\x97\x8E", "\xE2\x97\x90", "\xE2\x97\x90" };
                static const char* secName[] = { "GROUP", "COLOUR", "SHAPE", "AIM", "GLOW", "ZONE", "SHADOW", "BLINK" };
                static const int secOf[26] = { 0, 1, 1, 1, 5, 2, 3, 3, 2, 2, 4, 4, 4, 4, 6, 6, 6, 0, 0, 2, 7, 7, 7, 7, 7, 7 };   // (2.2.0-dev.413: + outside the cone)
                  // (2.2.0-dev.365: + breakable, always on)   // (2.2.0-dev.87: + priority, static)   // (2.2.0-dev.65: + its shadow fitting)
                static const unsigned qb[26] = { 0, 0, 0, 0, 16, 1, 0, 0, 2, 2, 4, 4, 8, 8, 32, 0, 0, 64, 0, 128, 256, 256, 256, 256, 256, 0 };   // (2.2.0-dev.67: the fitting: the group's)
                bool inG = L.group >= 0 && L.group < g_presetCount;
                bool shared = inG && (q >= 1 && q <= 3 ? true : q == 15 ? L.prio < 0 : q == 16 ? L.stat < 0 : (g_presets[L.group].set & qb[q]) != 0);
                bool first = oi == 0 || secOf[kLampOrder[oi - 1]] != secOf[q];
                bool sel = q == g_lampProp;
                MNew();
                if (sel) g_ml[g_mlN - 1].hl = true;
                if (first) { MSegSym(C_GROUP, "%s", secIcon[secOf[q]]); MSegBold(C_GROUP, " %-7s", secName[secOf[q]]); }
                else MSegAdd(C_ITEM, "         ");
                MSegAdd(sel ? C_SEL : C_ITEM, "%s %-13s ", sel ? ">" : " ", kLampProps[q]);
                if (q == 0) {
                    if (inG) {
                        float gc[3];
                        ColourOf(g_presets[L.group].hue, g_presets[L.group].sat, 1, gc);
                        MSegSym(Swatch(gc), "\xE2\x97\x8F");
                        MSegBold(sel ? C_SEL : C_TITLE, " %s", g_presets[L.group].name);
                        MSegAdd(C_DIM, "   %d lamps%s", L.group < kMaxGroups ? g_groupLamps[L.group] : 0, g_presets[L.group].on < 0.5f ? "   (OFF)" : g_presets[L.group].on > 1.5f ? "   (ALWAYS ON)" : "");
                    } else MSegAdd(sel ? C_SEL : C_ITEM, "custom (own colour)");
                    MSegAdd(C_HINT, "   Ctrl+G list");
                } else {
                    if (q == 1) MSegSym(Swatch(lcol), "\xE2\x97\x8F ");
                    MSegAdd(sel ? C_SEL : shared ? C_GROUP : C_ITEM, "%s", v);
                    if (shared) MSegSym(C_GROUP, "  \xE2\x97\x86");   // (the group's: all its lamps)
                }
            }
            if (L.hasObj) {
                static const char* st[] = { "-", "looking for it in the game's memory", "found, standing", "KNOCKED DOWN", "knocked down, gone" };
                MLINE(C_ITEM, "    tied to the object at %.1f %.1f %.1f: %s", L.obj[0], L.obj[1], L.obj[2], st[L.propState >= 0 && L.propState <= 4 ? L.propState : 0]);
            } else MLINE(C_DIM, "    not tied to an object");
            if (L.tpl >= 0 && L.tpl < g_tplCount) {   // 2.2.0-dev.54
                MNew(); MSegAdd(C_DIM, "    from template: "); MSegBold(C_GROUP, "%s", g_tpl[L.tpl].name);
                MSegAdd(C_DIM, "   %d lamps from it", TplLampCount(L.tpl)); MSegAdd(C_HINT, "   (Ctrl+H list)");
            }
            MNew(); MSegAdd(C_DIM, "    breakable: "); MSegAdd(LampShownBreakable(L) ? C_ON : C_DIM, "%s", LampShownBreakable(L) ? "yes" : L.breakable == 2 ? "no (never goes out)" : "no"); MSegAdd(C_HINT, "   (Ctrl+B)");   // 2.2.0-dev.51 (dev.264: as GlCanKnock; 2 named)
            {   // 2.2.0-dev.213
                bool ga = L.group >= 0 && L.group < g_presetCount && g_presets[L.group].on > 1.5f;
                MNew(); MSegAdd(C_DIM, "    always on: "); MSegAdd(L.always || ga ? C_ON : C_DIM, "%s", ga ? "yes (its group)" : L.always ? "yes (by day too)" : "no (at night)");
                MSegAdd(C_HINT, "%s", L.group >= 0 ? "   (Ctrl+E the group, Ctrl+Shift+E this lamp)" : "   (Ctrl+E)");   // (2.2.0-dev.264)
            }
            if (g_p[500].v > 0.5f) {   // 2.2.0-dev.264: LampZones for it (the debug the user asked for)
                if (OrphanExempt(L)) MLINE(C_DIM, "    zone check: off for it (not breakable, always on, or its post found standing)");
                else if (L.orphan) MLINE(C_SEL, "    zone check: OUT - nothing of the game's seen round it (Ctrl+B: never out)");
                else if (L.probeSeen) MLINE(C_DIM, "    zone check: the game's things seen round it: kept lit");
                else MLINE(C_DIM, "    zone check: %d empty look(s) of 10", (int)L.probeEmpty);
            }
            if (L.glHits >= 20 && GlCanKnock(L))   // 2.2.0-dev.47
                MLINE(L.glKnock > 0.5f ? C_SEL : C_ITEM, "    the game's lamp here: %s", L.glKnock > 0.5f ? "GONE (knocked down): ours is out" : g_frame - L.glSeen <= 3 ? "drawn" : "not drawn now");
        } else if (g_zoneSel >= 0 && g_zoneSel < g_zoneCount) {
            const Zone& Z = g_zone[g_zoneSel];
            MLINE(C_OBJ, "ZONE %d   at %.1f %.1f %.1f   (light from outside does not get in)", g_zoneSel + 1, Z.c[0], Z.c[1], Z.c[2]);
            float v[5] = { Z.h[0], Z.h[1], Z.h[2], Z.yaw, Z.soft };
            for (int q = 0; q < 5; ++q) MLINE(q == g_zoneProp ? C_SEL : C_ITEM, "  %s %-22s %.1f", q == g_zoneProp ? ">" : " ", kZoneProps[q], v[q]);
            if (Z.channel) MLINE(g_zoneProp == 5 ? C_SEL : C_ITEM, "  %s %-22s %d   (lamps with a white ring)", g_zoneProp == 5 ? ">" : " ", kZoneProps[5], Z.channel);
            else MLINE(g_zoneProp == 5 ? C_SEL : C_ITEM, "  %s %-22s all lamps", g_zoneProp == 5 ? ">" : " ", kZoneProps[5]);
        } else if (g_tlOpen) TplListDraw(0);   // (2.2.0-dev.54)
        else MLINE(C_DIM, "nothing selected - put the red cross on a lamp dot or a zone square and click");
        MLINE(C_ITEM, "in the cross: %s%s%s", g_tgtDel >= 0 ? "map lamp (red ring)  " : "", g_tgtAdd >= 0 ? "found lamp (white ring)" : "",
              g_tgtDel < 0 && g_tgtAdd < 0 ? (g_aim[3] > 0.5f ? "a surface" : "nothing") : "");
        if (g_obConnect || strcmp(g_obStatus, "off")) MLINE(g_obConnect ? C_SEL : C_ITEM, "object tools: %s%s", g_obConnect ? "CONNECT - click the object | " : "", g_obStatus);
        if (g_obConnect && g_obHoverText[0]) MLINE(C_ITEM, "  %s", g_obHoverText);   // (2.2.0-dev.137)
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
        MLINE(C_HINT, "              +/- scale   [ ] turn 15 deg (Shift: 1)   , . its baked light -/+ 25%% (windows kept)");
        MLINE(C_HINT, "              Backspace reset   Ins show hidden   Home edits on/off   Ctrl+Z undo  Ctrl+Y redo (%d / %d)   Ctrl+J close",
              g_weUndoN, g_weRedoN);
    }
    if (g_viewPicker) MLINE(C_HINT, "%s", L("keys: I/O choose a view   U next tab   P hide"));   // (2.2.0-dev.304: per tab)
    else if (editSel) MLINE(C_HINT, "%s", L("keys: I/O value   K/L change   handles: hold LMB, move the mouse   U next tab"));
    else {
        MLINE(C_HINT, "%s", L("keys: I/O select   K/L change (a heading: open / close)   Shift+I/O section   J default   H save   U next tab   P hide"));
        if (g_menuTab == TAB_SET) MLINE(C_HINT, "%s", L("bench: Ctrl+B quick (sections, 2-3 min)   Ctrl+Shift+B passes (3 min)   Shift+B the selected setting   B stops"));
        if (g_menuTab == TAB_SET) MLINE(C_HINT, "%s", L("      Y the mod on / off   Shift+P reload   Shift+U capture"));
    }
    if (g_view == 24) {
        MLINE(C_HINT, "editor: LMB select/drag   Ctrl+LMB more lamps   MMB add   Del delete");
        MLINE(C_HINT, "        Shift+N tie   Shift+H template (post / Ctrl+J object)   Ctrl+H templates   Shift+B zone   Shift+T shadows");
        MLINE(C_HINT, "        Ctrl+Z/Y undo/redo (%d/%d)   Ctrl+C/V copy/paste   +Shift: within 30 m", g_undoN, g_redoN);
        MLINE(C_HINT, "groups: Ctrl+G list   Ctrl+A select its lamps   Ctrl+R rename   Ctrl+B breakable   Ctrl+E always on (a group's: the group; +Shift: the lamps)");
        MNew(); MSegAdd(C_HINT, "        "); MSegSym(C_GROUP, "\xE2\x97\x86");
        MSegAdd(C_HINT, " group's: K/L sets all its lamps (Ctrl+K/L: selected only)");
    }

    // ---- load (grey, last)
    MNew();
    char pt[2048];   // (2.2.0-dev.118: was 512: the profile text ran past it)
    ProfText(pt, sizeof(pt));
    char* nl = strchr(pt, '\n');
    if (nl) {
        *nl = 0;
        char* l2 = nl + 1;
        char* e = strchr(l2, '\n');
        if (e) *e = 0;
        MLINE(C_DIM, "%s", pt);
        if (MenuAdv() && g_menuDbg) MLINE(C_DIM, "%s", l2);   // (2.2.0-dev.302: the passes' times: debug only)
    }
    for (int q = 0; q < 3; ++q) if (g_qbSummary[q][0] && (g_menuDbg || g_qbPhase >= 0)) MLINE(g_qbPhase >= 0 ? C_MSG : q ? C_DIM : C_ITEM, "%s", g_qbSummary[q]);
    if (!MenuAdv() || !g_menuDbg) { if (g_compileError[0]) MLINE(C_OFF, "HLSL: %.120s", g_compileError); return; }   // (2.2.0-dev.302: the rest only with MenuDebugInfo=1)
    MLINE(C_DIM, "lamps: %d found, %d in map, %d lit now (car lights %d, %d hidden, %d out of view%s; near band %d%s)   templates %d, auto %d added / %d tied   zones %d", g_lampCount, g_mapCount, g_lampUse,
          g_carLit, g_carHid, g_carOut, LampDbgOn() ? (g_lampCutN ? ", some cut: yellow dots" : ", none cut") : "", g_nearBandN, g_midOff ? ", middle band off" : "", g_tplCount, g_autoAdded, g_autoTied, g_zoneCount);
    if (g_benchMod.valid) MLINE(C_DIM, "bench: the whole mod costs %+.2f ms of GPU frame (%.2f -> %.2f ms)", g_benchMod.on - g_benchMod.off, g_benchMod.off, g_benchMod.on);
    MLINE(C_DIM, "lamp shadow maps: %u faces drawn, %u objects drawn last frame (of %u)", g_lsFacesMade, g_lsLastDraws, g_lsLastIdx);
    if ((g_p[625].v > 0 && g_p[208].v > 0.5f) || g_thTestLast >= 0) { char tb[400]; ThStatus(tb, sizeof(tb)); MLINE(C_DIM, "%s", tb); }
    if (g_rnLoaded && g_p[208].v > 0.5f) { char tb[300]; RnStatus(tb, sizeof(tb)); MLINE(C_DIM, "%s", tb); }   // 2.2.0-dev.360   // 2.2.0-dev.354 (thunder.inc)
    if (g_wxRain >= 0)   // 1.82
        MLINE(C_DIM, "weather: rain %.2f (to %.2f), clouds %.2f (to %.2f), wet ground %.2f, puddles %.2f%s%s%s", g_wxRain, g_wxRainTo, g_wxCloud, g_wxCloudTo,
              g_wxWet, g_wxPuddle, g_p[P_WX + 3].v > 0.5f || g_p[P_WX_KIND].v > 0.5f ? "   going to: " : "",
              g_p[P_WX + 3].v > 0.5f || g_p[P_WX_KIND].v > 0.5f ? WxName(g_wxPhase) : "",
              g_p[P_WX + 3].v > 0.5f && g_wxPhaseLeft > 0 ? " (by itself)" : "");
    MLINE(C_DIM, "hitches (frames over 50 ms) since the last log line: %u (%u with our effects off), the worst %.0f ms (%.0f of it the game's own / not hooked)",
          g_htHitches, g_htHitchesOff, g_htWorst, g_htWorstRest);   // 1.81d (hitch.inc; the log has each one's parts)
    if (g_compileError[0]) MLINE(C_OFF, "HLSL: %.120s", g_compileError);
    else if (!g_sunCount && g_lastReject[0]) MLINE(C_OFF, "skipped: %s", g_lastReject);
}
