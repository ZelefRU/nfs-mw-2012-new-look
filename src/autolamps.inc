// ---------------------------------------------------------------- lamps on every post (templates)
// A template is one post set up by hand: its mesh (how the game draws that kind of post) and its lamps in the
// post's own axes, with their colour / group. While driving, every 8th frame the draws of a template's mesh have
// their constants copied (the post's world matrix is in them) and read back a few frames later; every standing post
// of that kind without lamps gets the template's lamps, tied to it (so they go out when it is knocked down).
// Templates: NewLook_lamp_templates.txt. Make one: select a lamp tied to a post (picked this session), Shift+I.

struct TplBulb { float local[3], c[3]; int group;
                 // 2.2.0-dev.53: its aim in the post's axes (0 0 0: none), cone, shape, glow, channel, breakable
                 int ext; float dir[3], cone, width, height; int glowSet; float glow, glowR, beam, halo; int channel, breakable; float fit; float spill; };   // (2.2.0-dev.413: spill: its light outside the cone, %, saved after " $")
     // (2.2.0-dev.65: fit: its own shadow fitting, saved after " ^")
struct Template {
    UINT indexCount, startIndex, stride; INT baseVertex;   // the mesh
    int cbSlot, cbOff;                                     // where its position is in the VS constants
    int nb; TplBulb b[4];
    char name[32];   // 2.2.0-dev.54: its name (typed when made; Ctrl+H the list)
    // 2.2.0-dev.146: made from a world editor (Ctrl+J) object: lay 2 = its matrix transposed in the constants (else
    // rows); stat = not a breakable prop: its lamps are not tied (never looked for in memory, never go out), an object
    // of the kind with lamps there already (within 1 m) gets none
    int lay, stat;
    // 2.2.0-dev.148: the same piece again inside the object (a bridge's lamp heads, all one mesh): the template's lamps
    // are put on each, moved by these (the object's own units; the first is 0 0 0)
    int nrep; float rep[32][3];
};
// 2.2.0-dev.146: the world editor's last pick (worldedit.inc fills it): the draw of the object, where its matrix is
struct TplWeSrc { bool ok; int kind; UINT a, b, stride; INT base; int slot, off; unsigned char lay; float T[3], X[3][3]; };
static TplWeSrc g_tplWe;
static void TplRepAsk(int slot);   // (2.2.0-dev.148: worldedit.inc)
// 2.2.0-dev.147: the lamp editor picks the object itself (the world editor's pick, Ctrl+J not opened): its result goes
// to TplMakeWe (worldedit.inc)
static bool g_weLampPick;
static bool WeLampPickStart();
static const int kTplMax = 64;   // (2.2.0-dev.149: was 16)
static Template g_tpl[kTplMax];
static int g_tplCount, g_autoAdded, g_autoTied;
static char g_tplPath[MAX_PATH];
static int g_tplNameAsk = -1;   // (2.2.0-dev.54: a template just made: its name to be typed)
static int TplLampCount(int t) { int n = 0; for (int k = 0; k < g_mapCount; ++k) n += g_map[k].tpl == t; return n; }   // (2.2.0-dev.54)

// 2.2.0-dev.149: templates of one name are a set: the list sorted by name (then as made), each numbered in its set
static int TplOrder(int* ord)
{
    for (int t = 0; t < g_tplCount; ++t) ord[t] = t;
    std::sort(ord, ord + g_tplCount, [](int x, int y) { int c = _stricmp(g_tpl[x].name, g_tpl[y].name); return c ? c < 0 : x < y; });
    return g_tplCount;
}
static void TplMember(int t, int* k, int* n)
{
    *k = 0; *n = 0;
    for (int q = 0; q < g_tplCount; ++q) if (!_stricmp(g_tpl[q].name, g_tpl[t].name)) { ++*n; if (q <= t) ++*k; }
}
// 2.2.0-dev.150: the sets in the list's order: ord[] (TplOrder), where each set starts; the set of a template
static bool TplSameSet(int a, int b) { return !_stricmp(g_tpl[a].name, g_tpl[b].name); }
static char g_tplLastName[32];   // the name typed last (a new template's name starts as it: one more of that set)
static void TplSave();
// its lamps' group (the template's and the lamps from it on the map)
static void TplSetGroup(int t, int g)
{
    Template& T = g_tpl[t];
    for (int k = 0; k < T.nb; ++k) T.b[k].group = g;
    int n = 0;
    for (int i = 0; i < g_mapCount; ++i) if (g_map[i].tpl == t) { g_map[i].group = g; ++n; }
    g_mapDirty = true;
    TplSave();
    sprintf(g_lampMsg, "template \"%s\": group %s (%d lamps on the map changed too)", T.name, g >= 0 && g < g_presetCount ? g_presets[g].name : "none", n);
}
// the selected lamp's settings (colour, group, cone, shape, glow, channel, breakable, shadow fitting; not its place
// or aim) into the template: the lamps it puts from now on
static void TplTakeLamp(int t, const MapLamp& L)
{
    Template& T = g_tpl[t];
    for (int k = 0; k < T.nb; ++k) {
        TplBulb& b = T.b[k];
        memcpy(b.c, L.c, 12); b.group = L.group;
        b.cone = L.cone; b.width = L.width; b.height = L.height;
        b.glowSet = L.glowSet; b.glow = L.glow; b.glowR = L.glowR; b.beam = L.beam; b.halo = L.halo;
        b.channel = L.channel; b.breakable = L.breakable; b.fit = L.fit; b.spill = L.spill; b.ext = 1;
    }
    // (2.2.0-dev.150: its lamps on the map too, but their own place and aim; the user: one set's lamps half in one
    // group, half in another: those put before the template's group was changed kept the old one)
    int n = 0;
    for (int i = 0; i < g_mapCount; ++i) {
        MapLamp& M = g_map[i];
        if (M.tpl != t || &M == &L) continue;
        memcpy(M.c, L.c, 12); M.group = L.group;
        M.cone = L.cone; M.width = L.width; M.height = L.height;
        M.glowSet = L.glowSet; M.glow = L.glow; M.glowR = L.glowR; M.beam = L.beam; M.halo = L.halo;
        M.channel = L.channel; M.breakable = L.breakable; M.fit = L.fit; M.spill = L.spill;
        ++n;
    }
    g_mapDirty = true;
    TplSave();
    sprintf(g_lampMsg, "template \"%s\": the selected lamp's settings taken, its %d lamps on the map changed too", T.name, n);
}

static void TplSave()
{
    FILE* f = fopen(g_tplPath, "w");
    if (!f) return;
    fprintf(f, "# NewLook lamp templates: mesh (index count, start index, base vertex, vertex stride), constants slot / offset of\n"
               "# its position, then per lamp: local x y z (in the post's axes), r g b, group. Made with Shift+I.\n");
    for (int t = 0; t < g_tplCount; ++t) {
        const Template& T = g_tpl[t];
        fprintf(f, "%u %u %d %u %d %d %d", T.indexCount, T.startIndex, T.baseVertex, T.stride, T.cbSlot, T.cbOff, T.nb);
        for (int k = 0; k < T.nb; ++k)
            fprintf(f, "  %.4f %.4f %.4f %.4f %.4f %.4f %d", T.b[k].local[0], T.b[k].local[1], T.b[k].local[2], T.b[k].c[0], T.b[k].c[1],
                    T.b[k].c[2], T.b[k].group);
        fprintf(f, "  |");   // 2.2.0-dev.53: then per lamp: aim (post's axes) x y z, cone, width, height, glow set, glow, glow radius, cone / halo in the air, channel, breakable
        for (int k = 0; k < T.nb; ++k) {
            const TplBulb& b = T.b[k];
            fprintf(f, "  %.4f %.4f %.4f %.2f %.3f %.3f %d %.2f %.2f %.1f %.1f %d %d", b.dir[0], b.dir[1], b.dir[2], b.cone, b.width, b.height,
                    b.glowSet, b.glow, b.glowR, b.beam, b.halo, b.channel, b.breakable);
        }
        fprintf(f, "  ^");   // 2.2.0-dev.65: per lamp its own shadow fitting (0 = LampShadowFitting)
        for (int k = 0; k < T.nb; ++k) fprintf(f, " %.2f", T.b[k].fit);
        { bool any = false; for (int k = 0; k < T.nb; ++k) any = any || T.b[k].spill > 0;   // 2.2.0-dev.413: per lamp its light outside the cone (%)
          if (any) { fprintf(f, "  $"); for (int k = 0; k < T.nb; ++k) fprintf(f, " %g", T.b[k].spill); } }
        if (T.lay || T.stat) {   // (2.2.0-dev.146: a world editor object's; dev.148: then its pieces' places)
            fprintf(f, "  & %d %d %d", T.lay, T.stat, T.nrep);
            for (int r = 0; r < T.nrep; ++r) fprintf(f, " %.3f %.3f %.3f", T.rep[r][0], T.rep[r][1], T.rep[r][2]);
        }
        fprintf(f, "  ~ %s\n", T.name);   // (2.2.0-dev.54: its name)
    }
    fclose(f);
}

static void TplLoad()
{
    g_tplCount = 0;
    FILE* f = fopen(g_tplPath, "r");
    if (!f) return;
    char line[1024];
    while (fgets(line, sizeof(line), f) && g_tplCount < kTplMax) {
        if (line[0] == '#') continue;
        Template T;
        memset(&T, 0, sizeof(T));
        int n = 0;
        if (sscanf(line, "%u %u %d %u %d %d %d%n", &T.indexCount, &T.startIndex, &T.baseVertex, &T.stride, &T.cbSlot, &T.cbOff, &T.nb, &n) < 7)
            continue;
        const char* p = line + n;
        int ok = 0;
        for (int k = 0; k < T.nb && k < 4; ++k) {
            int used = 0;
            TplBulb& b = T.b[k];
            if (sscanf(p, "%f %f %f %f %f %f %d%n", &b.local[0], &b.local[1], &b.local[2], &b.c[0], &b.c[1], &b.c[2], &b.group, &used) < 7) break;
            p += used;
            ++ok;
        }
        T.nb = ok;
        for (int k = 0; k < ok; ++k) { T.b[k].beam = T.b[k].halo = 1; }
        const char* bar = strchr(p, '|');   // 2.2.0-dev.53: the lamps' aim etc.
        if (bar) {
            p = bar + 1;
            for (int k = 0; k < ok; ++k) {
                int used = 0;
                TplBulb& b = T.b[k];
                if (sscanf(p, "%f %f %f %f %f %f %d %f %f %f %f %d %d%n", &b.dir[0], &b.dir[1], &b.dir[2], &b.cone, &b.width, &b.height,
                           &b.glowSet, &b.glow, &b.glowR, &b.beam, &b.halo, &b.channel, &b.breakable, &used) < 13) break;
                b.ext = 1;
                p += used;
            }
        }
        {   // 2.2.0-dev.65: the lamps' own shadow fitting ("^" before the name)
            const char* nm0 = strstr(line, "~ ");
            const char* up = strchr(line, '^');
            if (up && (!nm0 || up < nm0)) {
                p = up + 1;
                for (int k = 0; k < ok; ++k) { int used = 0; if (sscanf(p, "%f%n", &T.b[k].fit, &used) < 1) break; p += used; T.b[k].fit = T.b[k].fit < 0.05f ? 0 : T.b[k].fit > 3 ? 3 : T.b[k].fit; }
            }
        }
        {   // 2.2.0-dev.413: the lamps' light outside the cone ("$" before the name)
            const char* nm0 = strstr(line, "~ ");
            const char* dp = strchr(line, '$');
            if (dp && (!nm0 || dp < nm0)) {
                p = dp + 1;
                for (int k = 0; k < ok; ++k) { int used = 0; float v = 0; if (sscanf(p, "%f%n", &v, &used) < 1) break; p += used; T.b[k].spill = v < 0 ? 0 : v > 100 ? 100 : v; }
            }
        }
        {   // 2.2.0-dev.146: "& lay stat" before the name
            const char* nm0 = strstr(line, "~ ");
            const char* am = strchr(line, '&');
            if (am && (!nm0 || am < nm0)) {
                int used = 0;
                if (sscanf(am + 1, "%d %d%n", &T.lay, &T.stat, &used) >= 2) {
                    const char* q = am + 1 + used;
                    int n = 0, u2 = 0;
                    if (sscanf(q, "%d%n", &n, &u2) >= 1) {   // (2.2.0-dev.148)
                        q += u2;
                        for (int r = 0; r < n && r < 32; ++r) {
                            if (sscanf(q, "%f %f %f%n", &T.rep[r][0], &T.rep[r][1], &T.rep[r][2], &u2) < 3) break;
                            q += u2; T.nrep = r + 1;
                        }
                    }
                }
            }
        }
        if (const char* nm = strstr(line, "~ ")) {   // (2.2.0-dev.54: its name)
            int k = 0;
            for (nm += 2; *nm && *nm != '\r' && *nm != '\n' && k < 31; ++nm) T.name[k++] = *nm == ' ' ? '_' : *nm;
            T.name[k] = 0;
        }
        if (!T.name[0]) sprintf(T.name, "template_%d", g_tplCount + 1);
        if (ok) g_tpl[g_tplCount++] = T;
    }
    fclose(f);
    Log("lamp templates: %d", g_tplCount);
}

// 2.2.0-dev.146 (the user: lamp heads on walls / bridges, many over the map, picked in Ctrl+J with MMB, could not be
// made templates): the object last picked in the world editor (a piece picked: its whole object) and the selected
// lamp, not tied, with the untied lamps within 3 m of it: a template of that object's mesh. Every object drawn with
// it gets those lamps where they are on this one (in its own axes, its scale too); not tied (it is not a prop)
static void TplAim(MapLamp* L, const TplBulb& b, const float* f);
static bool TplMakeWe()
{
    if (!g_tplWe.ok || g_lampSel < 0 || g_lampSel >= g_mapCount || g_map[g_lampSel].hasObj) return false;
    const TplWeSrc& W = g_tplWe;
    MapLamp& S = g_map[g_lampSel];
    if (W.kind != DK_INDEXED || W.slot < 0 || W.slot > 13 || W.off < 0 || !(W.lay == 1 || W.lay == 2 || W.lay == 4)) {
        sprintf(g_lampMsg, "template: the Ctrl+J object is drawn in a way templates do not handle (kind %d, matrix %d)", W.kind, W.lay);
        return true;
    }
    // (2.2.0-dev.147: 600 m, was 60: a big model's origin is far from its pieces: a bridge's lamp 170 m off it)
    if (Dist2(S.p, W.T) > 600.0f * 600.0f) { strcpy(g_lampMsg, "template: the selected lamp is far from the object under the pointer"); return true; }
    float f[16] = {};
    for (int r = 0; r < 3; ++r) for (int j = 0; j < 3; ++j) f[r * 4 + j] = W.X[r][j];
    f[12] = W.T[0]; f[13] = W.T[1]; f[14] = W.T[2]; f[15] = 1;
    float l2[3];
    for (int r = 0; r < 3; ++r) { l2[r] = f[r * 4] * f[r * 4] + f[r * 4 + 1] * f[r * 4 + 1] + f[r * 4 + 2] * f[r * 4 + 2]; if (l2[r] < 1e-8f) l2[r] = 1; }
    Template T;
    memset(&T, 0, sizeof(T));
    T.indexCount = W.a; T.startIndex = W.b; T.baseVertex = W.base; T.stride = W.stride;
    T.cbSlot = W.slot; T.cbOff = W.off + 48; T.lay = W.lay == 2 ? 2 : 1; T.stat = 1;
    int pick[4], np = 0;
    pick[np++] = g_lampSel;
    for (int i = 0; i < g_mapCount && np < 4; ++i)
        if (i != g_lampSel && !g_map[i].hasObj && Dist2(g_map[i].p, S.p) < 3.0f * 3.0f) pick[np++] = i;
    for (int q = 0; q < np; ++q) {
        MapLamp& L = g_map[pick[q]];
        TplBulb& b = T.b[T.nb++];
        float d[3] = { L.p[0] - f[12], L.p[1] - f[13], L.p[2] - f[14] };
        for (int r = 0; r < 3; ++r) b.local[r] = (d[0] * f[r * 4] + d[1] * f[r * 4 + 1] + d[2] * f[r * 4 + 2]) / l2[r];
        memcpy(b.c, L.c, 12);
        b.group = L.group;
        b.ext = 1;
        if (L.cone > 0 || L.width > 0 || L.height > 0) {
            float dw[3], U[3], V[3];
            LampAimAxes(L, dw, U, V);
            float n = 0;
            for (int r = 0; r < 3; ++r) { b.dir[r] = (dw[0] * f[r * 4] + dw[1] * f[r * 4 + 1] + dw[2] * f[r * 4 + 2]) / l2[r]; n += b.dir[r] * b.dir[r]; }
            n = sqrtf(n);
            for (int r = 0; r < 3; ++r) b.dir[r] = n > 1e-6f ? b.dir[r] / n : 0;
        }
        b.cone = L.cone; b.width = L.width; b.height = L.height;
        b.glowSet = L.glowSet; b.glow = L.glow; b.glowR = L.glowR; b.beam = L.beam; b.halo = L.halo;
        b.channel = L.channel; b.breakable = L.breakable; b.fit = L.fit; b.spill = L.spill;
    }
    // (2.2.0-dev.149: always a new one, never replacing: the user names it; the same name as another = one more of
    // that set (#1, #2 in Ctrl+H), each deleted on its own)
    int slot = g_tplCount;
    if (slot >= kTplMax) { strcpy(g_lampMsg, "template: 64 templates already"); return true; }
    {
        for (int k = slot + 1; ; ++k) {
            sprintf(T.name, "template_%d", k);
            bool used = false;
            for (int q = 0; q < g_tplCount; ++q) used |= !strcmp(g_tpl[q].name, T.name);
            if (!used) break;
        }
    }
    g_tpl[slot] = T;
    if (slot == g_tplCount) ++g_tplCount;
    for (int q = 0; q < np; ++q) g_map[pick[q]].tpl = slot;
    g_mapDirty = true;
    TplSave();
    sprintf(g_lampMsg, "template %d from the Ctrl+J object: %d lamp(s) on every object of this kind (mesh of %u indices, not tied)", slot + 1, T.nb, T.indexCount);
    Log("lamp templates: template %d (%s) from the world editor's object at %.2f %.2f %.2f: %d lamp(s), mesh %u/%u/%d stride %u, constants %d+%d, matrix %d",
        slot + 1, T.name, W.T[0], W.T[1], W.T[2], T.nb, T.indexCount, T.startIndex, T.baseVertex, T.stride, T.cbSlot, W.off, (int)W.lay);
    g_tplNameAsk = slot;
    TplRepAsk(slot);   // 2.2.0-dev.148: the same piece elsewhere in the object: read its mesh (worldedit.inc)
    return true;
}

// Shift+I: the selected lamp's post becomes a template (all lamps tied to that post go into it)
static void TplMake()
{
    // 2.2.0-dev.147: an untied lamp selected: the object under the cross (the world editor's pick) becomes the template
    if (g_lampSel >= 0 && g_lampSel < g_mapCount && !g_map[g_lampSel].hasObj) {
        if (WeLampPickStart()) strcpy(g_lampMsg, "template: reading the object under the pointer...");
        return;
    }
    if (g_lampSel < 0 || g_lampSel >= g_mapCount || !g_map[g_lampSel].hasObj) { strcpy(g_lampMsg, "template: select a lamp tied to a post first"); return; }
    MapLamp& S = g_map[g_lampSel];
    bool learnt = g_obHaveWin && g_obHaveT && g_obT[0] == S.obj[0] && g_obT[1] == S.obj[1] && g_obT[2] == S.obj[2];
    // 2.2.0-dev.55: a lamp from a template already: its mesh is known (made again: its lamps and their aim anew)
    bool fromOld = !learnt && S.tpl >= 0 && S.tpl < g_tplCount && S.propState == PS_LIT;
    if (!learnt && !fromOld) {
        strcpy(g_lampMsg, "template: tie the lamp to its post first (Shift+N, click the post)");
        return;
    }
    // its axes: from its instance in memory if found, else from its draw's constants at the pick
    const float* f = S.propState == PS_LIT ? S.propM : g_obM;
    if (f[13] == 0 && f[12] == 0) { strcpy(g_lampMsg, "template: no axes for this post - tie it again"); return; }
    if (!fromOld && (g_obWin.dc.kind != DK_INDEXED || g_obTSlot < 0 || g_obTSlot > 7 || g_obTStride != 4 || g_obTOff < 48)) {
        strcpy(g_lampMsg, "template: this object is drawn in a way templates do not handle");
        return;
    }
    Template T;
    memset(&T, 0, sizeof(T));
    if (fromOld) {
        const Template& O = g_tpl[S.tpl];
        T.indexCount = O.indexCount; T.startIndex = O.startIndex; T.baseVertex = O.baseVertex; T.stride = O.stride;
        T.cbSlot = O.cbSlot; T.cbOff = O.cbOff;
    } else {
        T.indexCount = g_obWin.dc.a; T.startIndex = g_obWin.dc.b; T.baseVertex = g_obWin.dc.base; T.stride = g_obWin.vbStride[0];
        T.cbSlot = g_obTSlot; T.cbOff = g_obTOff;
    }
    for (int i = 0; i < g_mapCount && T.nb < 4; ++i) {
        MapLamp& L = g_map[i];
        if (!L.hasObj || L.obj[0] != S.obj[0] || L.obj[1] != S.obj[1] || L.obj[2] != S.obj[2]) continue;
        TplBulb& b = T.b[T.nb++];
        float d[3] = { L.p[0] - f[12], L.p[1] - f[13], L.p[2] - f[14] };
        for (int r = 0; r < 3; ++r) b.local[r] = d[0] * f[r * 4] + d[1] * f[r * 4 + 1] + d[2] * f[r * 4 + 2];
        memcpy(b.c, L.c, 12);
        b.group = L.group;
        // 2.2.0-dev.53: its aim into the post's axes (the same as its place), and the rest of its set-up
        b.ext = 1;
        if (L.cone > 0 || L.width > 0 || L.height > 0) {
            float dw[3], U[3], V[3];
            LampAimAxes(L, dw, U, V);
            float n = 0;
            for (int r = 0; r < 3; ++r) { b.dir[r] = dw[0] * f[r * 4] + dw[1] * f[r * 4 + 1] + dw[2] * f[r * 4 + 2]; n += b.dir[r] * b.dir[r]; }
            n = sqrtf(n);
            for (int r = 0; r < 3; ++r) b.dir[r] = n > 1e-6f ? b.dir[r] / n : 0;
        }
        b.cone = L.cone; b.width = L.width; b.height = L.height;
        b.glowSet = L.glowSet; b.glow = L.glow; b.glowR = L.glowR; b.beam = L.beam; b.halo = L.halo;
        b.channel = L.channel; b.breakable = L.breakable; b.fit = L.fit; b.spill = L.spill;
    }
    // the same mesh again replaces its template
    int slot = g_tplCount;
    for (int t = 0; t < g_tplCount; ++t)
        if (g_tpl[t].indexCount == T.indexCount && g_tpl[t].startIndex == T.startIndex && g_tpl[t].baseVertex == T.baseVertex) slot = t;
    if (slot >= kTplMax) { strcpy(g_lampMsg, "template: 64 templates already"); return; }
    if (slot < g_tplCount) strcpy(T.name, g_tpl[slot].name);   // (2.2.0-dev.54: made again: its name kept)
    else {
        for (int k = slot + 1; ; ++k) {   // a free name
            sprintf(T.name, "template_%d", k);
            bool used = false;
            for (int q = 0; q < g_tplCount; ++q) used |= !strcmp(g_tpl[q].name, T.name);
            if (!used) break;
        }
    }
    g_tpl[slot] = T;
    if (slot == g_tplCount) ++g_tplCount;
    // 2.2.0-dev.61: made again: its lamps on other posts (their post's axes known: found standing) take the new cone,
    // shape, glow, channel and aim of the template's lamp nearest to them on their post
    int upd = 0;
    for (int i = 0; i < g_mapCount; ++i) {
        MapLamp& L = g_map[i];
        if (L.tpl != slot || !L.hasObj || L.propState != PS_LIT) continue;
        if (L.obj[0] == S.obj[0] && L.obj[1] == S.obj[1] && L.obj[2] == S.obj[2]) continue;   // (the template's own post)
        const float* g = L.propM;
        int bk = -1; float bd = 1.5f * 1.5f;
        for (int k = 0; k < T.nb; ++k) {
            float q[3];
            for (int j = 0; j < 3; ++j) q[j] = g[12 + j] + T.b[k].local[0] * g[j] + T.b[k].local[1] * g[4 + j] + T.b[k].local[2] * g[8 + j];
            float dd = Dist2(q, L.p);
            if (dd < bd) { bd = dd; bk = k; }
        }
        if (bk < 0) continue;
        const TplBulb& b = T.b[bk];
        L.cone = b.cone; L.width = b.width; L.height = b.height;
        L.glowSet = b.glowSet; L.glow = b.glow; L.glowR = b.glowR; L.beam = b.beam; L.halo = b.halo;
        L.channel = b.channel; L.breakable = (unsigned char)b.breakable; L.fit = b.fit; L.spill = b.spill;
        if (b.dir[0] != 0 || b.dir[1] != 0 || b.dir[2] != 0) {
            float dw[3], n = 0;
            for (int j = 0; j < 3; ++j) { dw[j] = b.dir[0] * g[j] + b.dir[1] * g[4 + j] + b.dir[2] * g[8 + j]; n += dw[j] * dw[j]; }
            n = sqrtf(n);
            if (n > 1e-6f) {
                for (int j = 0; j < 3; ++j) dw[j] /= n;
                L.aimYaw = atan2f(dw[0], dw[2]) * 57.29578f;
                L.aimPitch = asinf(dw[1] < -1 ? -1 : dw[1] > 1 ? 1 : dw[1]) * 57.29578f;
            }
        }
        ++upd;
    }
    if (upd) Log("lamp templates: %d lamps of template %d set up anew", upd, slot + 1);
    for (int i = 0; i < g_mapCount; ++i)   // its lamps: from it
        if (g_map[i].hasObj && g_map[i].obj[0] == S.obj[0] && g_map[i].obj[1] == S.obj[1] && g_map[i].obj[2] == S.obj[2]) g_map[i].tpl = slot;
    g_mapDirty = true;
    TplSave();
    Log("lamp templates: template %d (%s): %d lamp(s) on every post of this kind (mesh of %u indices)", slot + 1, T.name, T.nb, T.indexCount);
    g_tplNameAsk = slot;   // 2.2.0-dev.54: its name typed now (Keys; Esc keeps the one it has)
}

// ---- render side: copies of the constants of template-mesh draws, read back later
struct AutoCopy { ID3D11Buffer* st; UINT size; int tpl; unsigned frame; };
static AutoCopy g_autoCopy[96];
static int g_autoCopyN;

// 2.2.0-dev.135: the same post's mesh in another copy (another part of the city streamed with its own buffers: its
// start / base differ; the user: a park's double lamps never got lamps, its template's posts elsewhere did). Such a
// draw (the template's index count and stride) is taken as the template's when its shaders and its first texture's
// size and format are those seen on the template's own draws. Each copy counted for the log, taken or not
struct TplLook { ID3D11VertexShader* vs; ID3D11PixelShader* ps; UINT tw, th; DXGI_FORMAT tf; bool known; };
static TplLook g_tplLook[kTplMax];
struct TplAlt { int tpl; UINT start, stride; INT base; unsigned n; bool ok; float at[3]; };
static TplAlt g_tplAlt[24];
static int g_tplAltN;
static unsigned g_autoWhy[kTplMax][4];   // a template's posts this log period: placed, has lamps, tilted, waiting still
static float g_autoTiltMin[kTplMax];
static TplLook TplLookNow(ID3D11DeviceContext* ctx)
{
    TplLook L = {};
    ID3D11VertexShader* vs = 0; ID3D11PixelShader* ps = 0;
    ctx->VSGetShader(&vs, 0, 0); ctx->PSGetShader(&ps, 0, 0);
    L.vs = vs; L.ps = ps;   // (compared only)
    if (vs) vs->Release();
    if (ps) ps->Release();
    ID3D11ShaderResourceView* sv = 0;
    ctx->PSGetShaderResources(0, 1, &sv);
    if (sv) {
        ID3D11Resource* r = 0;
        sv->GetResource(&r);
        D3D11_RESOURCE_DIMENSION dim;
        if (r) {
            r->GetType(&dim);
            if (dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D) { D3D11_TEXTURE2D_DESC td; ((ID3D11Texture2D*)r)->GetDesc(&td); L.tw = td.Width; L.th = td.Height; L.tf = td.Format; }
            r->Release();
        }
        sv->Release();
    }
    return L;
}
// 2.2.0-dev.137: the hover readout's template: exact (its own mesh), or the same count and stride (another copy: taken
// only when its look matches, dev.135)
static const char* TplNameFor(UINT count, UINT start, INT base, UINT stride, bool* exact)
{
    const char* other = 0;
    for (int t = 0; t < g_tplCount; ++t) {
        const Template& T = g_tpl[t];
        if (count != T.indexCount || stride != T.stride) continue;
        if (start == T.startIndex && base == T.baseVertex) { *exact = true; return T.name[0] ? T.name : "(unnamed)"; }
        if (!other) other = T.name[0] ? T.name : "(unnamed)";
    }
    *exact = false;
    return other;
}
static int TplMatch(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    if (d.kind != DK_INDEXED) return -1;
    for (int t = 0; t < g_tplCount; ++t) {
        const Template& T = g_tpl[t];
        if (d.a != T.indexCount) continue;
        ID3D11Buffer* vb = 0; UINT stride = 0, off = 0;
        ctx->IAGetVertexBuffers(0, 1, &vb, &stride, &off);
        if (vb) vb->Release();
        if (stride != T.stride) continue;
        bool same = d.b == T.startIndex && d.base == T.baseVertex;
        if (same) {
            if (t < kTplMax && !g_tplLook[t].known) { g_tplLook[t] = TplLookNow(ctx); g_tplLook[t].known = true;
                Log("auto lamps: template %s's look: texture %ux%u format %d", T.name, g_tplLook[t].tw, g_tplLook[t].th, (int)g_tplLook[t].tf); }
            return t;
        }
        // another copy?
        bool ok = false;
        if (t < kTplMax && g_tplLook[t].known && g_p[P_AUTO_LAMPS + 0].v > 0.5f) {
            TplLook L = TplLookNow(ctx);
            const TplLook& K = g_tplLook[t];
            ok = L.vs == K.vs && L.ps == K.ps && L.tw == K.tw && L.th == K.th && L.tf == K.tf;
        }
        int a = 0;
        for (; a < g_tplAltN; ++a) if (g_tplAlt[a].tpl == t && g_tplAlt[a].start == d.b && g_tplAlt[a].base == d.base) break;
        if (a == g_tplAltN && g_tplAltN < 24) { TplAlt& A = g_tplAlt[g_tplAltN++]; A = {}; A.tpl = t; A.start = d.b; A.base = d.base; A.stride = stride; }
        if (a < 24 && a < g_tplAltN) { ++g_tplAlt[a].n; g_tplAlt[a].ok = ok; memcpy(g_tplAlt[a].at, g_cam[3], 12); }
        if (ok) return t;
    }
    return -1;
}

// 2.2.0-dev.115: the 96 copies a sampled frame went to the first 96 template draws of the frame, always the same ones
// (the common street lamps): posts drawn later (the parks' double lamps) were never read: half a template's posts got
// no lamps, the user. Now a window over the frame's template draws, moved on by 96 each sampled frame (back to the
// start once a frame had room for all); and each template's draws counted for the log
static unsigned g_autoMatchFrame, g_autoMatchN, g_autoSkip;
static bool g_autoFull;
static unsigned g_autoTplSeen[kTplMax], g_autoTplLog;
static void AutoAfterDraw(ID3D11DeviceContext* ctx, const DrawCall& d)
{
    if ((g_frame & 7) || !Immediate(ctx) || g_frameSun) return;
    int t = TplMatch(ctx, d);
    if (t < 0) return;
    if (g_autoMatchFrame != g_frame + 1) {
        if (g_autoMatchFrame) g_autoSkip = g_autoFull ? g_autoSkip + 96 : 0;
        if (g_frame - g_autoTplLog > 1800) {
            g_autoTplLog = g_frame;
            char s[512]; int n = 0;
            for (int q = 0; q < g_tplCount && n < 440; ++q) n += sprintf(s + n, "%s%s %u", q ? ", " : "", g_tpl[q].name, g_autoTplSeen[q]);
            if (g_tplCount) Log("auto lamps: template draws seen (a sampled frame, last): %s; window from %u", s, g_autoSkip);
            // (2.2.0-dev.135: the copies of a template's mesh, and why its posts got no lamps)
            for (int a = 0; a < g_tplAltN; ++a) {
                const TplAlt& A = g_tplAlt[a];
                Log("auto lamps: %s: another copy of its mesh (start %u base %d stride %u): %u draws, %s (camera last at %.0f %.0f %.0f)",
                    g_tpl[A.tpl].name, A.start, A.base, A.stride, A.n, A.ok ? "taken (its look the same)" : "NOT taken (its look differs or unknown)", A.at[0], A.at[1], A.at[2]);
            }
            for (int q = 0; q < g_tplCount && q < kTplMax; ++q)
                if (g_autoWhy[q][0] + g_autoWhy[q][1] + g_autoWhy[q][2] + g_autoWhy[q][3])
                    Log("auto lamps: %s's posts read: %u placed, %u had lamps, %u tilted (least upright %.4f), %u waiting to be seen still",
                        g_tpl[q].name, g_autoWhy[q][0], g_autoWhy[q][1], g_autoWhy[q][2], g_autoTiltMin[q], g_autoWhy[q][3]);
            memset(g_autoWhy, 0, sizeof(g_autoWhy));
            for (int q = 0; q < kTplMax; ++q) g_autoTiltMin[q] = 1;
        }
        memset(g_autoTplSeen, 0, sizeof(g_autoTplSeen));
        g_autoMatchFrame = g_frame + 1; g_autoMatchN = 0; g_autoFull = false;
    }
    if (t < kTplMax) ++g_autoTplSeen[t];
    unsigned idx = g_autoMatchN++;
    if (idx < g_autoSkip) return;
    if (g_autoCopyN >= 96) { g_autoFull = true; return; }
    ID3D11Buffer* cb = 0;
    ctx->VSGetConstantBuffers(g_tpl[t].cbSlot, 1, &cb);
    if (!cb) return;
    D3D11_BUFFER_DESC bd;
    cb->GetDesc(&bd);
    AutoCopy& c = g_autoCopy[g_autoCopyN];
    if ((UINT)g_tpl[t].cbOff + 16 <= bd.ByteWidth) {
        if (!c.st || c.size != bd.ByteWidth) {
            if (c.st) c.st->Release();
            D3D11_BUFFER_DESC sd = {};
            sd.ByteWidth = bd.ByteWidth; sd.Usage = D3D11_USAGE_STAGING; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            c.st = 0;
            if (FAILED(NlBuf(__FILE__, __LINE__, &sd, 0, &c.st))) c.st = 0;
            c.size = bd.ByteWidth;
        }
        if (c.st) { ctx->CopyResource(c.st, cb); c.tpl = t; c.frame = g_frame; ++g_autoCopyN; }
    }
    cb->Release();
}

// A post that has lamps already, or had them (knocked down: it slides away upright before it falls, and must not
// get new lamps where it lands): any tied lamp's post within 2.5 m.
// 2.2.0-dev.152: the tied lamps by their post's place in 4 m cells (as the lamps' own grid, MapGridBuild): "has this
// post lamps?" walked the whole map for each of up to 96 posts read every 8th frame (5300 lamps: ~0.5 M distance tests
// on that frame: a stall). Both grids made at AutoPresent's start and again after a lamp was put
static int g_objGridHead[kMapGrid], g_objGridNext[kMaxMap];
static bool g_autoGridOld = true;
static void AutoGrids()
{
    if (!g_autoGridOld) return;
    g_autoGridOld = false;
    MapGridBuild();
    memset(g_objGridHead, 0xff, sizeof(g_objGridHead));
    for (int i = 0; i < g_mapCount; ++i) {
        if (!g_map[i].hasObj) continue;
        unsigned c = MapCell((int)floorf(g_map[i].obj[0] * 0.25f), (int)floorf(g_map[i].obj[1] * 0.25f), (int)floorf(g_map[i].obj[2] * 0.25f));
        g_objGridNext[i] = g_objGridHead[c];
        g_objGridHead[c] = i;
    }
}
static bool AutoHasLamps(const float* T, int t)
{
    bool has = false;
    AutoGrids();
    int cx = (int)floorf(T[0] * 0.25f), cy = (int)floorf(T[1] * 0.25f), cz = (int)floorf(T[2] * 0.25f);
    for (int ex = -1; ex <= 1; ++ex) for (int ey = -1; ey <= 1; ++ey) for (int ez = -1; ez <= 1; ++ez)
    for (int i = g_objGridHead[MapCell(cx + ex, cy + ey, cz + ez)]; i >= 0; i = g_objGridNext[i]) {
        if (!g_map[i].hasObj) continue;
        float dx = g_map[i].obj[0] - T[0], dy = g_map[i].obj[1] - T[1], dz = g_map[i].obj[2] - T[2];
        if (dx * dx + dz * dz < 2.5f * 2.5f && fabsf(dy) < 3.0f) {
            has = true;
            // 2.2.0-dev.54: a lamp tied to a post of this kind (made before templates were noted): from it
            if (g_map[i].tpl < 0 && dx * dx + dy * dy + dz * dz < 0.01f) { g_map[i].tpl = t; g_mapDirty = true; }
        }
    }
    return has;
}

// candidates: a post gets lamps only once seen at the very same place twice, a second or more apart (standing still)
struct AutoSeen { float T[3]; int tpl; DWORD first; };
static AutoSeen g_autoSeen[128];
static int g_autoSeenN;

static bool AutoStill(int t, const float* T)
{
    DWORD now = GetTickCount();
    for (int i = 0; i < g_autoSeenN; ++i) {   // forget old ones
        if (now - g_autoSeen[i].first > 20000) { g_autoSeen[i--] = g_autoSeen[--g_autoSeenN]; }
    }
    for (int i = 0; i < g_autoSeenN; ++i) {
        AutoSeen& a = g_autoSeen[i];
        if (a.tpl != t || memcmp(a.T, T, 12)) continue;
        if (now - a.first < 1000) return false;
        g_autoSeen[i] = g_autoSeen[--g_autoSeenN];
        return true;
    }
    int slot = g_autoSeenN < 128 ? g_autoSeenN++ : (int)(now % 128);
    memcpy(g_autoSeen[slot].T, T, 12); g_autoSeen[slot].tpl = t; g_autoSeen[slot].first = now;
    return false;
}

// its aim on this object (as on the template's, turned with this one)
static void TplAim(MapLamp* L, const TplBulb& b, const float* f)
{
    L->cone = b.cone; L->width = b.width; L->height = b.height;
    L->glowSet = b.glowSet; L->glow = b.glow; L->glowR = b.glowR; L->beam = b.beam; L->halo = b.halo;
    L->channel = b.channel; L->breakable = (unsigned char)b.breakable; L->fit = b.fit; L->spill = b.spill;
    if (b.dir[0] != 0 || b.dir[1] != 0 || b.dir[2] != 0) {
        float dw[3], n = 0;
        for (int j = 0; j < 3; ++j) { dw[j] = b.dir[0] * f[j] + b.dir[1] * f[4 + j] + b.dir[2] * f[8 + j]; n += dw[j] * dw[j]; }
        n = sqrtf(n);
        if (n > 1e-6f) {
            for (int j = 0; j < 3; ++j) dw[j] /= n;
            L->aimYaw = atan2f(dw[0], dw[2]) * 57.29578f;
            L->aimPitch = asinf(dw[1] < -1 ? -1 : dw[1] > 1 ? 1 : dw[1]) * 57.29578f;
        }
    }
}
// 2.2.0-dev.146: a world editor object's template: not tied; an object with a lamp within 1 m of where its first lamp
// goes has them already (a lamp moved by hand further than that gets one again)
static void AutoPlaceStatic(int t, const float* f)
{
    const Template& T = g_tpl[t];
    // (2.2.0-dev.148: each copy of the piece in the object: its lamps; one with a lamp within 1 m of its first has them)
    static float p[32 * 4][3];
    static int pk[32 * 4];
    int np = 0, nrep = T.nrep > 0 ? T.nrep : 1;
    for (int r = 0; r < nrep; ++r) {
        float o[3] = { 0, 0, 0 };
        if (T.nrep > 0) memcpy(o, T.rep[r], 12);
        float q0[3];
        for (int j = 0; j < 3; ++j) q0[j] = f[12 + j] + (T.b[0].local[0] + o[0]) * f[j] + (T.b[0].local[1] + o[1]) * f[4 + j] + (T.b[0].local[2] + o[2]) * f[8 + j];
        AutoGrids();
        if (MapNearestGrid(q0, 1.0f) >= 0) continue;   // (2.2.0-dev.152: the grid)
        for (int k = 0; k < T.nb; ++k, ++np) {
            for (int j = 0; j < 3; ++j) p[np][j] = f[12 + j] + (T.b[k].local[0] + o[0]) * f[j] + (T.b[k].local[1] + o[1]) * f[4 + j] + (T.b[k].local[2] + o[2]) * f[8 + j];
            pk[np] = k;
        }
    }
    if (!np) { if (t < kTplMax) ++g_autoWhy[t][1]; return; }
    if (!AutoStill(t, f + 12)) { if (t < kTplMax) ++g_autoWhy[t][3]; return; }
    if (t < kTplMax) ++g_autoWhy[t][0];
    for (int n = 0; n < np; ++n) {
        int k = pk[n];
        AutoGrids();
        if (MapNearestGrid(p[n], 0.3f) >= 0) continue;
        if (g_mapCount >= kMaxMap) return;
        MapLamp* L = &g_map[g_mapCount++];
        MapLampClear(*L);
        memcpy(L->p, p[n], 12);
        memcpy(L->c, T.b[k].c, 12);
        L->group = T.b[k].group;
        if (T.b[k].ext) TplAim(L, T.b[k], f);
        L->tpl = t;
        ++g_autoAdded;
        g_autoGridOld = true;
    }
    g_mapDirty = true;
}

// a post found standing: its lamps from the template, unless it has them already
static void AutoPlace(int t, const float* f /* rows at f[0..11], position f[12..14] */)
{
    const Template& T = g_tpl[t];
    if (T.stat) { AutoPlaceStatic(t, f); return; }   // (2.2.0-dev.146)
    // (2.2.0-dev.135: the reasons counted; upright from 0.995 (5.7 deg) to 0.985 (10 deg): a post on a slope may lean)
    if (t < kTplMax && (g_autoTiltMin[t] == 0 || f[5] < g_autoTiltMin[t])) g_autoTiltMin[t] = f[5];
    if (f[5] < 0.985f) { if (t < kTplMax) ++g_autoWhy[t][2]; return; }   // not standing upright (knocked down, or moving)
    if (AutoHasLamps(f + 12, t)) { if (t < kTplMax) ++g_autoWhy[t][1]; return; }   // done already (or knocked down, sliding)
    if (!AutoStill(t, f + 12)) { if (t < kTplMax) ++g_autoWhy[t][3]; return; }  // not seen standing still yet
    if (t < kTplMax) ++g_autoWhy[t][0];
    for (int k = 0; k < T.nb; ++k) {
        float p[3];
        for (int j = 0; j < 3; ++j) p[j] = f[12 + j] + T.b[k].local[0] * f[j] + T.b[k].local[1] * f[4 + j] + T.b[k].local[2] * f[8 + j];
        // a lamp placed by hand there already: tie it instead of adding another
        int nearIdx = -1;
        float bd = 2.0f * 2.0f;
        for (int i = 0; i < g_mapCount; ++i) {
            if (g_map[i].hasObj) continue;
            float d = Dist2(g_map[i].p, p);
            if (d < bd) { bd = d; nearIdx = i; }
        }
        MapLamp* L;
        if (nearIdx >= 0) { L = &g_map[nearIdx]; ++g_autoTied; }
        else {
            if (g_mapCount >= kMaxMap) return;
            L = &g_map[g_mapCount++];
            MapLampClear(*L);
            memcpy(L->p, p, 12);
            memcpy(L->c, T.b[k].c, 12);
            L->group = T.b[k].group;
            const TplBulb& b = T.b[k];
            if (b.ext) {   // 2.2.0-dev.53: aimed as on the template's post, turned with this one
                L->cone = b.cone; L->width = b.width; L->height = b.height;
                L->glowSet = b.glowSet; L->glow = b.glow; L->glowR = b.glowR; L->beam = b.beam; L->halo = b.halo;
                L->channel = b.channel; L->breakable = (unsigned char)b.breakable; L->fit = b.fit; L->spill = b.spill;
                if (b.dir[0] != 0 || b.dir[1] != 0 || b.dir[2] != 0) {
                    float dw[3], n = 0;
                    for (int j = 0; j < 3; ++j) { dw[j] = b.dir[0] * f[j] + b.dir[1] * f[4 + j] + b.dir[2] * f[8 + j]; n += dw[j] * dw[j]; }
                    n = sqrtf(n);
                    if (n > 1e-6f) {
                        for (int j = 0; j < 3; ++j) dw[j] /= n;
                        L->aimYaw = atan2f(dw[0], dw[2]) * 57.29578f;
                        L->aimPitch = asinf(dw[1] < -1 ? -1 : dw[1] > 1 ? 1 : dw[1]) * 57.29578f;
                    }
                }
            }
            ++g_autoAdded;
        }
        memcpy(L->obj, f + 12, 12);
        L->hasObj = 1;
        L->tpl = t;   // (2.2.0-dev.54)
        L->propState = PS_SEARCH;
        g_autoGridOld = true;   // (2.2.0-dev.152)
    }
    g_mapDirty = true;
}

static void AutoPresent(ID3D11DeviceContext* ctx)
{
    // the copies of 3 frames ago (never waiting); then the slots are free again
    if (!g_autoCopyN) return;
    if (g_frame - g_autoCopy[0].frame < 3) return;
    g_autoGridOld = true;   // (2.2.0-dev.152: the map may have changed since: both grids anew, once)
    int before = g_autoAdded + g_autoTied;
    for (int i = 0; i < g_autoCopyN; ++i) {
        AutoCopy& c = g_autoCopy[i];
        D3D11_MAPPED_SUBRESOURCE m;
        if (ctx->Map(c.st, 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) != S_OK) return;   // not yet: next frame
        float f[16];
        memcpy(f, (const char*)m.pData + g_tpl[c.tpl].cbOff - 48, 64);   // rows, then the position
        ctx->Unmap(c.st, 0);
        if (g_tpl[c.tpl].lay == 2) {   // (2.2.0-dev.146: transposed: to rows)
            float g[16];
            for (int r = 0; r < 3; ++r) { for (int j = 0; j < 3; ++j) g[r * 4 + j] = f[j * 4 + r]; g[r * 4 + 3] = 0; }
            g[12] = f[3]; g[13] = f[7]; g[14] = f[11]; g[15] = 1;
            memcpy(f, g, 64);
        }
        AutoPlace(c.tpl, f);
        // 2.2.0-dev.149: other templates on the same mesh (made again on it: kept, not replaced): theirs too
        const Template& C = g_tpl[c.tpl];
        for (int t2 = 0; t2 < g_tplCount; ++t2) {
            if (t2 == c.tpl) continue;
            const Template& O = g_tpl[t2];
            if (O.indexCount == C.indexCount && O.startIndex == C.startIndex && O.baseVertex == C.baseVertex && O.stride == C.stride &&
                O.cbSlot == C.cbSlot && O.cbOff == C.cbOff && O.lay == C.lay && O.stat == C.stat) AutoPlace(t2, f);
        }
    }
    g_autoCopyN = 0;
    if (g_autoAdded + g_autoTied != before)
        sprintf(g_lampMsg, "auto lamps: %d added, %d existing tied (map has %d)", g_autoAdded, g_autoTied, g_mapCount);
}
