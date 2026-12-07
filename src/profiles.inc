// ---------------------------------------------------------------- 2.2.0-dev.468: settings profiles (the user)
// Five slots, each a file scripts\NewLook_profiles\profileN.ini with a [NewLook] section as the main ini's (SaveIni /
// LoadIni with g_iniPath pointed at it for the moment). In the menu: the Quality group, shown while the quality is
// custom: Profile (the slot), Load (L), Save here (L). Loading saves the main ini at once (it is the settings now).
static const int P_PROF = 720, P_PROF_LOAD = 721, P_PROF_SAVE = 722, kProfN = 5;
static void ProfPath(int n, char* out) { sprintf(out, "%sNewLook_profiles\\profile%d.ini", g_dir, n); }
static int ProfSlot() { int n = (int)(g_p[P_PROF].v + 0.5f); return n < 1 ? 1 : n > kProfN ? kProfN : n; }
static bool ProfRu() { return g_p[P_LANG].v > 0.5f; }
// 2.2.0-dev.469: a profile's name: profileN.txt beside it (UTF-8, one line; Russian too), typed in the menu (L on
// "Profile: rename"; the keyboard layout's own letters via ToUnicodeEx; Enter keeps, Esc leaves it as it was)
static const int P_PROF_REN = 723;
static volatile LONG g_profBlock;   // every key held back from the game (menukeys.inc): while typing, then till all are up
static int g_profTyping;            // the slot whose name is typed (0 none)
static char g_profBuf[96];
static bool g_profDown[256];
static void ProfNamePath(int n, char* out) { sprintf(out, "%sNewLook_profiles\\profile%d.txt", g_dir, n); }
static void ProfNameGet(int n, char* out, int cap)
{
    out[0] = 0;
    char p[MAX_PATH]; ProfNamePath(n, p);
    FILE* f = fopen(p, "rb");
    if (!f) return;
    int r = (int)fread(out, 1, cap - 1, f); fclose(f);
    out[r < 0 ? 0 : r] = 0;
    if ((unsigned char)out[0] == 0xEF && (unsigned char)out[1] == 0xBB && (unsigned char)out[2] == 0xBF) memmove(out, out + 3, strlen(out + 3) + 1);
    for (char* c = out; *c; ++c) if (*c == '\r' || *c == '\n') { *c = 0; break; }
}
static void ProfNameSet(int n, const char* s)
{
    char p[MAX_PATH]; ProfNamePath(n, p);
    if (!s[0]) { DeleteFileA(p); return; }
    FILE* f = fopen(p, "wb");
    if (f) { fwrite(s, 1, strlen(s), f); fclose(f); }
}
// slot n saved? when: its date (dd.mm hh:mm); name: its [Profile] Name= ("" none)
static bool ProfInfo(int n, char* when, char* name = 0, int cap = 0)
{
    char p[MAX_PATH]; ProfPath(n, p);
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExA(p, GetFileExInfoStandard, &a)) return false;
    if (when) {
        FILETIME lt; SYSTEMTIME st;
        FileTimeToLocalFileTime(&a.ftLastWriteTime, &lt); FileTimeToSystemTime(&lt, &st);
        sprintf(when, "%02d.%02d %02d:%02d", st.wDay, st.wMonth, st.wHour, st.wMinute);
    }
    if (name) ProfNameGet(n, name, cap);   // (2.2.0-dev.469: profileN.txt)
    return true;
}
static const char* ProfText(int n)   // the slot's value text
{
    static char b[160];
    char w[32] = "", nm[96] = "";
    if (g_profTyping == n) { sprintf(b, "%d: %s_", n, g_profBuf); return b; }   // (2.2.0-dev.469: typed now)
    if (!ProfInfo(n, w, nm, sizeof(nm))) sprintf(b, ProfRu() ? "%d (пусто)" : "%d (empty)", n);
    else if (nm[0]) sprintf(b, "%d: %s", n, nm);
    else sprintf(b, ProfRu() ? "%d (сохранён %s)" : "%d (saved %s)", n, w);
    return b;
}
// what 1 load, 2 save: the slot's file; a message back
static const char* ProfDo(int what)
{
    static char msg[160];
    int n = ProfSlot();
    char p[MAX_PATH], keep[MAX_PATH];
    ProfPath(n, p);
    strcpy(keep, g_iniPath);
    if (what == 2) {
        char d[MAX_PATH]; sprintf(d, "%sNewLook_profiles", g_dir); CreateDirectoryA(d, 0);
        g_p[P_PROF_LOAD].v = g_p[P_PROF_SAVE].v = g_p[P_PROF_REN].v = 0;
        strcpy(g_iniPath, p); SaveIni(); strcpy(g_iniPath, keep);
        sprintf(msg, ProfRu() ? "профиль %d: настройки сохранены в него" : "profile %d: the settings saved into it", n);
        Log("profile %d saved (%s)", n, p);
        return msg;
    }
    if (!ProfInfo(n, 0)) { sprintf(msg, ProfRu() ? "профиль %d пуст: сначала сохраните в него" : "profile %d is empty: save into it first", n); return msg; }
    strcpy(g_iniPath, p);
    LoadIni(); PresetMemLoad();
    strcpy(g_iniPath, keep);
    g_p[P_PROF].v = (float)n; g_p[P_PROF_LOAD].v = g_p[P_PROF_SAVE].v = 0;
    SaveIni();   // the main ini: these are the settings now
    sprintf(msg, ProfRu() ? "профиль %d загружен" : "profile %d loaded", n);
    Log("profile %d loaded (%s)", n, p);
    return msg;
}

// 2.2.0-dev.469: L on "Profile: rename": the slot's name typed
static const char* ProfTypeStart()
{
    static char msg[200];
    int n = ProfSlot();
    if (!ProfInfo(n, 0)) { sprintf(msg, ProfRu() ? "профиль %d пуст: сначала сохраните в него" : "profile %d is empty: save into it first", n); return msg; }
    ProfNameGet(n, g_profBuf, sizeof(g_profBuf));
    g_profTyping = n;
    InterlockedExchange(&g_profBlock, 1);
    for (int k = 0; k < 256; ++k) g_profDown[k] = (GetAsyncKeyState(k) & 0x8000) != 0;   // (the keys held now do not type)
    sprintf(msg, ProfRu() ? "профиль %d: введите имя; Enter: готово, Esc: отмена, Backspace: стереть" : "profile %d: type its name; Enter done, Esc cancel, Backspace erase", n);
    return msg;
}
// once a frame (Keys): true while a name is typed (no other key works then); a message into msg when done
static bool ProfTypeTick(char* msg)
{
    if (!g_profTyping) {
        if (g_profBlock) {   // the game gets keys back once all are up (no Enter / Esc reaching it)
            bool any = false;
            for (int vk = 8; vk < 256 && !any; ++vk) any = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (!any) InterlockedExchange(&g_profBlock, 0);
        }
        return false;
    }
    HKL hkl = GetKeyboardLayout(g_hwnd ? GetWindowThreadProcessId(g_hwnd, 0) : 0);
    BYTE ks[256] = {};
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000) ks[VK_SHIFT] = 0x80;
    if (GetKeyState(VK_CAPITAL) & 1) ks[VK_CAPITAL] = 1;
    if ((GetAsyncKeyState(VK_CONTROL) & 0x8000) && (GetAsyncKeyState(VK_MENU) & 0x8000)) ks[VK_CONTROL] = ks[VK_MENU] = 0x80;   // AltGr
    for (int vk = 8; vk < 256; ++vk) {
        bool d = (GetAsyncKeyState(vk) & 0x8000) != 0, fire = d && !g_profDown[vk];
        g_profDown[vk] = d;
        if (!fire) continue;
        if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || (vk >= VK_LSHIFT && vk <= VK_RMENU) || vk == VK_CAPITAL || vk == VK_LWIN || vk == VK_RWIN) continue;
        int n = g_profTyping;
        if (vk == VK_RETURN || vk == VK_ESCAPE) {
            if (vk == VK_RETURN) {
                char* s = g_profBuf; while (*s == ' ') ++s;
                size_t l = strlen(s); while (l && s[l - 1] == ' ') s[--l] = 0;
                ProfNameSet(n, s);
                if (s[0]) sprintf(msg, ProfRu() ? "профиль %d: имя «%s»" : "profile %d: named \"%s\"", n, s);
                else sprintf(msg, ProfRu() ? "профиль %d: без имени" : "profile %d: no name", n);
                Log("profile %d named (%s)", n, s);
            } else sprintf(msg, ProfRu() ? "профиль %d: имя не менялось" : "profile %d: name kept", n);
            g_profTyping = 0;
            return true;
        }
        if (vk == VK_BACK) {
            size_t l = strlen(g_profBuf);
            if (l) { --l; while (l && ((unsigned char)g_profBuf[l] & 0xC0) == 0x80) --l; g_profBuf[l] = 0; }
            continue;
        }
        wchar_t wb[4];
        int r = ToUnicodeEx(vk, MapVirtualKeyExA(vk, MAPVK_VK_TO_VSC, hkl), ks, wb, 4, 4, hkl);   // (4: the keyboard's state kept)
        if (r < 1 || wb[0] < 32) continue;
        char u[8];
        int m = WideCharToMultiByte(CP_UTF8, 0, wb, 1, u, sizeof(u), 0, 0);
        size_t l = strlen(g_profBuf);
        if (m > 0 && l + m < 64) { memcpy(g_profBuf + l, u, m); g_profBuf[l + m] = 0; }
    }
    return true;
}
