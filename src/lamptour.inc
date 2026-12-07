// ---------------------------------------------------------------- 2.2.0-dev.512: the lamp shadow tour (Shift+F3)
// For a ready-made NewLook_lampshadows pack: DroneCam's free camera flies from lamp to lamp (the nearest next) among the
// lamps lit at night whose 6 shadow faces are not on the disk for the current settings (LscFlags, the far plane, the
// fitting), waits there till the faces are drawn and written (LampShadowCache), and goes on. At night only (the lamps
// lit); the camera held (no keys / mouse) while it runs; Shift+F3 stops it. NewLook.log: "lamp tour: ..." lines,
// the lamps that did not get their faces at the end.
static bool g_ltOn;
static int* g_ltList;          // the lamps still to visit (map indices)
static int g_ltN, g_ltTarget = -1, g_ltDone, g_ltFailed, g_ltSkipped, g_ltTotal;
static DWORD g_ltArrive, g_ltLastSave, g_ltStart, g_ltPoll;
static unsigned g_ltSavedAt;   // g_lscSaved at the last check
static float g_ltPos[3];       // where the camera was last put
static int g_ltFailList[512], g_ltFailN;

// does the lamp have all 6 faces on the disk, made for what the game would use now?
static bool LtFacesOk(int i, float farM)
{
    const MapLamp& M = g_map[i];
    float nr = LsNearFor(i), fl = LscFlags();
    for (int face = 0; face < kLsFaces; ++face) {
        char path[MAX_PATH];
        LscName(path, M.p, face);
        FILE* f = fopen(path, "rb");
        if (!f) return false;
        LscHead h;
        bool ok = fread(&h, sizeof(h), 1, f) == 1 && !memcmp(h.magic, "NLSM", 4) && h.ver == 2 && h.res == kLsRes && h.face == face &&
                  fabsf(h.pos[0] - M.p[0]) < 0.02f && fabsf(h.pos[1] - M.p[1]) < 0.02f && fabsf(h.pos[2] - M.p[2]) < 0.02f &&
                  fabsf(h.near_ - nr) < 1e-3f && h.flags == fl && (farM <= 0 || fabsf(h.far_ - farM) < 1e-3f);
        fclose(f);
        if (!ok) return false;
    }
    return true;
}
static float LtFar()
{
    float lsFar = g_p[P_LAMP_RADIUS].v;   // (as the lamp pass works it out)
    for (int q = 0; q < g_presetCount; ++q) if (g_presets[q].radius > lsFar) lsFar = g_presets[q].radius;
    if (g_lampRadMax > lsFar) lsFar = g_lampRadMax;
    return lsFar;
}
static void LtStop(const char* why)
{
    if (!g_ltOn) return;
    g_ltOn = false;
    if (DcHold()) DcHold()(0);
    Log("lamp tour: stopped (%s): %d of %d lamps done, %d did not get their faces, %d had them already on the way; %.1f min",
        why, g_ltDone, g_ltTotal, g_ltFailed, g_ltSkipped, (GetTickCount() - g_ltStart) / 60000.0);
    for (int k = 0; k < g_ltFailN; ++k) {
        const MapLamp& M = g_map[g_ltFailList[k]];
        Log("lamp tour: no faces: lamp %d at %.1f %.1f %.1f", g_ltFailList[k] + 1, M.p[0], M.p[1], M.p[2]);
    }
    sprintf(g_lampMsg, "lamp tour %s: %d done, %d failed (NewLook.log)", why, g_ltDone, g_ltFailed);
}
static void LtStart()
{
    if (!DcSet() || !DcHold()) { strcpy(g_lampMsg, "lamp tour: DroneCam not found (version.dll with DroneCam_SetFreeCam)"); return; }
    if (!LscOn() || g_p[P_LAMP_SHADOW_MAPS].v < 0.5f) { strcpy(g_lampMsg, "lamp tour: turn on lamp shadow maps and \"Lamp shadow maps kept on disk\" first"); return; }
    free(g_ltList);
    g_ltList = (int*)malloc(sizeof(int) * (g_mapCount + 1));
    if (!g_ltList) return;
    float farM = LtFar();
    g_ltN = 0;
    int lit = 0;
    for (int i = 0; i < g_mapCount; ++i) {
        BkRow r;
        BakeRowOf(i, r);
        if (!r.on) continue;   // its group off
        ++lit;
        if (!LtFacesOk(i, farM)) g_ltList[g_ltN++] = i;
    }
    g_ltTotal = g_ltN; g_ltDone = g_ltFailed = g_ltSkipped = g_ltFailN = 0; g_ltTarget = -1;
    g_ltStart = GetTickCount(); g_ltLastSave = g_ltStart; g_ltSavedAt = g_lscSaved;
    Log("lamp tour: %d lit lamps, %d without all 6 faces for now's settings (flags %.0f, reach %.1f m)", lit, g_ltN, LscFlags(), farM);
    if (!g_ltN) { strcpy(g_lampMsg, "lamp tour: every lit lamp has its faces already"); return; }
    g_ltOn = true;
    DcHold()(1);
    if (g_camKnown) memcpy(g_ltPos, g_cam[3], 12);
    sprintf(g_lampMsg, "lamp tour: %d lamps to visit (Shift+F3 stops)", g_ltN);
}
// the next lamp: the nearest still missing (others may have got theirs on the way)
static void LtNext()
{
    float farM = LtFar();
    g_ltTarget = -1;
    while (g_ltN > 0) {
        int bk = 0; float bd = 1e30f;
        for (int k = 0; k < g_ltN; ++k) { float d = Dist2(g_map[g_ltList[k]].p, g_ltPos); if (d < bd) { bd = d; bk = k; } }
        int i = g_ltList[bk];
        g_ltList[bk] = g_ltList[--g_ltN];
        if (LtFacesOk(i, farM)) { ++g_ltSkipped; continue; }
        g_ltTarget = i;
        break;
    }
    if (g_ltTarget < 0) { LtStop("finished"); return; }
    // the camera 9 m off the lamp on the side it came from, 3 m higher, looking at it (the lamps behind it get no maps)
    const MapLamp& M = g_map[g_ltTarget];
    float dx = g_ltPos[0] - M.p[0], dz = g_ltPos[2] - M.p[2], l = sqrtf(dx * dx + dz * dz);
    if (l < 0.5f) { dx = 0; dz = 1; l = 1; }
    float pose[5];
    pose[0] = M.p[0] + dx / l * 9; pose[1] = M.p[1] + 3; pose[2] = M.p[2] + dz / l * 9;
    float fx = M.p[0] - pose[0], fy = M.p[1] - pose[1], fz = M.p[2] - pose[2];
    pose[3] = atan2f(fx, fz); pose[4] = atan2f(fy, sqrtf(fx * fx + fz * fz));
    DcSet()(pose);
    memcpy(g_ltPos, pose, 12);
    g_ltArrive = GetTickCount(); g_ltPoll = g_ltArrive;
}
// every frame (before Keys)
static void LtTick()
{
    if (!g_ltOn) return;
    DWORD now = GetTickCount();
    if (g_lscSaved != g_ltSavedAt) { g_ltSavedAt = g_lscSaved; g_ltLastSave = now; }
    if (now - g_ltLastSave > 60000) { LtStop("no face written for a minute: is it night, are the lamps lit?"); return; }
    if (g_ltTarget < 0) { LtNext(); return; }
    // 1.5 s to arrive and let the world stream in, then till its faces are on the disk (12 s at most)
    if (now - g_ltArrive < 1500 || now - g_ltPoll < 400) return;
    g_ltPoll = now;
    bool ok = LtFacesOk(g_ltTarget, LtFar());
    if (ok) ++g_ltDone;
    else if (now - g_ltArrive > 13500) { ++g_ltFailed; if (g_ltFailN < 512) g_ltFailList[g_ltFailN++] = g_ltTarget; }
    else return;
    int left = g_ltN;
    if ((g_ltDone + g_ltFailed) % 50 == 0)
        Log("lamp tour: %d done, %d failed, %d skipped, %d left; %.1f min", g_ltDone, g_ltFailed, g_ltSkipped, left, (now - g_ltStart) / 60000.0);
    sprintf(g_lampMsg, "lamp tour: %d done, %d failed, %d left (Shift+F3 stops)", g_ltDone, g_ltFailed, left);
    LtNext();
}
