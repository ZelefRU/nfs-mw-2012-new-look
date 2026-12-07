// ---------------------------------------------------------------- the lamp map page's link
// 2.2.0-dev.144 (MapLink, 494): the lamp map page (_NFSLight\tools\lampmap.html) shows where the player is and reloads
// the lamps when they are saved. A tiny read-only HTTP server on 127.0.0.1:27060 (this computer only), its own thread:
//   GET /pos        {"t":ms,"cam":[x,y,z],"fwd":[x,y,z],"car":[x,y,z] or null,"carFwd":[x,y,z],"lampsTime":n,"lampsN":n}
//   GET /state, /shot  the lamps' states live (Debug: lamp state on) / at the last Shift+U (2.2.0-dev.187)
//   GET /lamps      NewLook_lamps.txt as on disk; /presets, /templates: the lamp groups' and templates' files
//   GET /lscache    the lamp shadow faces on the disk: "<hash> <face bits>" lines (2.2.0-dev.266)
// CORS open (the page is a local file or a data: page), the private network preflight answered. Off: the port let go.
#pragma comment(lib, "ws2_32.lib")

static CRITICAL_SECTION g_mlLock;
static char g_mlPos[512];
static volatile LONG g_mlThread;
static DWORD g_mlNext;
static unsigned g_mlServed;

static void MlSendAll(SOCKET c, const char* p, int n)
{
    while (n > 0) { int k = send(c, p, n, 0); if (k <= 0) return; p += k; n -= k; }
}
static void MlReply(SOCKET c, int code, const char* type, const char* body, int len)
{
    char h[512];
    int hn = _snprintf(h, sizeof(h) - 1,
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, OPTIONS\r\n"
        "Access-Control-Allow-Headers: *\r\nAccess-Control-Allow-Private-Network: true\r\nCache-Control: no-store\r\n"
        "Content-Length: %d\r\nConnection: close\r\n\r\n",
        code, code == 200 ? "OK" : code == 204 ? "No Content" : "Not Found", type, len);
    MlSendAll(c, h, hn);
    if (len > 0) MlSendAll(c, body, len);
}
static void MlFile(SOCKET c, const char* path, const char* type = "text/plain; charset=utf-8")
{
    FILE* f = fopen(path, "rb");
    if (!f) { MlReply(c, 404, "text/plain", "no file", 7); return; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0 || n > 16 * 1024 * 1024) { fclose(f); MlReply(c, 404, "text/plain", "too big", 7); return; }
    char* b = (char*)malloc(n + 1);
    if (!b) { fclose(f); return; }
    n = (long)fread(b, 1, n, f);
    fclose(f);
    MlReply(c, 200, type, b, (int)n);
    free(b);
}
// 2.2.0-dev.266: the lamp shadow faces on the disk (NewLook_lampshadows\<hash>_<face>.lsm), for the page's "no shadow
// maps" view (what the bake still lacks): one line a lamp place, "<hash> <face bits>", from the folder's listing
static int MlHashCmp(const void* a, const void* b) { unsigned x = *(const unsigned*)a, y = *(const unsigned*)b; return x < y ? -1 : x > y ? 1 : 0; }
static void MlLsCache(SOCKET c)
{
    char pat[MAX_PATH];
    _snprintf(pat, MAX_PATH - 1, "%sNewLook_lampshadows\\*.lsm", g_dir); pat[MAX_PATH - 1] = 0;
    int cap = 65536, n = 0;
    unsigned* e = (unsigned*)malloc(cap * 2 * sizeof(unsigned));   // (hash, face) pairs
    if (!e) { MlReply(c, 404, "text/plain", "", 0); return; }
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            unsigned hs; int face;
            if (sscanf(fd.cFileName, "%8x_%d.lsm", &hs, &face) != 2 || face < 0 || face > 5) continue;
            if (n == cap) { unsigned* m = (unsigned*)realloc(e, cap * 4 * sizeof(unsigned)); if (!m) break; e = m; cap *= 2; }
            e[n * 2] = hs; e[n * 2 + 1] = 1u << face; ++n;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    qsort(e, n, 2 * sizeof(unsigned), MlHashCmp);
    char* b = (char*)malloc((size_t)n * 14 + 64);
    if (!b) { free(e); MlReply(c, 404, "text/plain", "", 0); return; }
    int len = 0;
    for (int k = 0; k < n;) {
        unsigned hs = e[k * 2], bits = 0;
        while (k < n && e[k * 2] == hs) bits |= e[k * 2 + 1], ++k;
        len += sprintf(b + len, "%08x %u\n", hs, bits);
    }
    MlReply(c, 200, "text/plain", b, len);
    free(b); free(e);
}
static void MlServe(SOCKET c)
{
    DWORD to = 2000;
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof(to));
    char req[2048];
    int n = recv(c, req, sizeof(req) - 1, 0);
    if (n <= 0) return;
    req[n] = 0;
    ++g_mlServed;
    if (!strncmp(req, "OPTIONS ", 8)) { MlReply(c, 204, "text/plain", "", 0); return; }
    if (strncmp(req, "GET ", 4)) { MlReply(c, 404, "text/plain", "", 0); return; }
    const char* u = req + 4;
    char path[MAX_PATH];
    if (!strncmp(u, "/pos", 4)) {
        char b[512];
        EnterCriticalSection(&g_mlLock);
        strcpy(b, g_mlPos[0] ? g_mlPos : "{}");
        LeaveCriticalSection(&g_mlLock);
        MlReply(c, 200, "application/json", b, (int)strlen(b));
    }
    else if (!strncmp(u, "/state", 6) || !strncmp(u, "/shot", 5)) {   // 2.2.0-dev.187: the lamps' states (LampStateSnap)
        int n2 = 0; char* b = LampStateCopy(u[1] == 's' && u[2] == 'h', n2);
        if (b) { MlReply(c, 200, "application/json", b, n2); free(b); }
        else MlReply(c, 200, "application/json", "null", 4);
    }
    else if (!strncmp(u, "/lscache", 8)) MlLsCache(c);   // (2.2.0-dev.266)
    else if (!strncmp(u, "/lamps", 6)) MlFile(c, g_mapPath);
    else if (!strncmp(u, "/presets", 8)) { _snprintf(path, MAX_PATH - 1, "%sNewLook_lamp_presets.txt", g_dir); path[MAX_PATH - 1] = 0; MlFile(c, path); }
    else if (!strncmp(u, "/templates", 10)) { _snprintf(path, MAX_PATH - 1, "%sNewLook_lamp_templates.txt", g_dir); path[MAX_PATH - 1] = 0; MlFile(c, path); }
    // the page itself and its picture / settings (Claude's browser blocks a local page's requests to 127.0.0.1 but opens
    // it as an address: the page then reads its own server): scripts\NewLook_lampmap.html etc., else the same in _NFSLight\tools (no NewLook_)
    else {
        static const struct { const char* url; const char* file; const char* type; } kF[] = {
            { "/ ", "lampmap.html", "text/html; charset=utf-8" }, { "/lampmap.html", "lampmap.html", "text/html; charset=utf-8" },
            { "/lampmap_bg.png", "lampmap_bg.png", "image/png" }, { "/lampmap_bg.jpg", "lampmap_bg.jpg", "image/jpeg" },
            { "/lampmap_bg.webp", "lampmap_bg.webp", "image/webp" }, { "/lampmap_settings.json", "lampmap_settings.json", "application/json" } };
        for (int k = 0; k < (int)(sizeof(kF) / sizeof(kF[0])); ++k) {
            if (strncmp(u, kF[k].url, strlen(kF[k].url))) continue;
            _snprintf(path, MAX_PATH - 1, "%sNewLook_%s", g_dir, kF[k].file); path[MAX_PATH - 1] = 0;
            if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) { _snprintf(path, MAX_PATH - 1, "%s..\\_NFSLight\\tools\\%s", g_dir, kF[k].file); path[MAX_PATH - 1] = 0; }
            MlFile(c, path, kF[k].type);
            return;
        }
        MlReply(c, 404, "text/plain", "", 0);
    }
}
static DWORD WINAPI MlThread(void*)
{
    WSADATA wd;
    if (WSAStartup(MAKEWORD(2, 2), &wd)) { Log("map link: no sockets"); return 0; }
    for (;;) {
        while (g_p[494].v < 0.5f) Sleep(500);
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) { Sleep(5000); continue; }
        BOOL ex = TRUE;
        setsockopt(s, SOL_SOCKET, (int)(~SO_REUSEADDR), (const char*)&ex, sizeof(ex));
        sockaddr_in a = {};
        a.sin_family = AF_INET; a.sin_port = htons(27060); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);   // this computer only
        if (bind(s, (sockaddr*)&a, sizeof(a)) || listen(s, 8)) {
            Log("map link: port 27060 taken (another program?): tried again in 30 s");
            closesocket(s);
            Sleep(30000);
            continue;
        }
        Log("map link: the lamp map page: http://127.0.0.1:27060/ in a browser");
        while (g_p[494].v >= 0.5f) {
            fd_set rs; FD_ZERO(&rs); FD_SET(s, &rs);
            timeval tv = { 0, 500000 };
            if (select(0, &rs, 0, 0, &tv) <= 0) continue;
            SOCKET c = accept(s, 0, 0);
            if (c == INVALID_SOCKET) continue;
            MlServe(c);
            closesocket(c);
        }
        closesocket(s);
        Log("map link: off");
    }
}

// at Present: where the camera and the player's car are, 10 times a second
static void MapLinkTick()
{
    if (g_p[494].v < 0.5f) return;
    if (!InterlockedExchange(&g_mlThread, 1)) {
        InitializeCriticalSection(&g_mlLock);
        CloseHandle(CreateThread(0, 0, MlThread, 0, 0, 0));
    }
    DWORD now = GetTickCount();
    if ((LONG)(now - g_mlNext) < 0) return;
    g_mlNext = now + 100;
    if (!g_camKnown) return;   // (the last known stays)
    float fwd[3] = { 0, 0, 1 };
    CamRay(0.5f, 0.5f, fwd);
    float fl = sqrtf(fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2]);
    if (fl > 1e-6f) for (int j = 0; j < 3; ++j) fwd[j] /= fl;
    char car[160] = "null, \"carFwd\": null";
    if (g_playerSeen && g_frame + 1 - g_playerSeen < 30) {
        const float* m = g_playerMat;
        float l = sqrtf(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]);
        if (l < 1e-6f) l = 1;
        _snprintf(car, sizeof(car) - 1, "[%.2f, %.2f, %.2f], \"carFwd\": [%.3f, %.3f, %.3f]", m[12], m[13], m[14], m[8] / l, m[9] / l, m[10] / l);
        car[sizeof(car) - 1] = 0;
    }
    WIN32_FILE_ATTRIBUTE_DATA fa;
    unsigned long long lt = 0;
    if (GetFileAttributesExA(g_mapPath, GetFileExInfoStandard, &fa)) lt = ((unsigned long long)fa.ftLastWriteTime.dwHighDateTime << 32) | fa.ftLastWriteTime.dwLowDateTime;
    char b[512];
    _snprintf(b, sizeof(b) - 1, "{\"t\": %lu, \"cam\": [%.2f, %.2f, %.2f], \"fwd\": [%.3f, %.3f, %.3f], \"car\": %s, \"lampsTime\": %llu, \"lampsN\": %d, \"version\": \"%s\"}",
              now, g_cam[3][0], g_cam[3][1], g_cam[3][2], fwd[0], fwd[1], fwd[2], car, lt, g_mapCount, NL_VERSION);
    b[sizeof(b) - 1] = 0;
    EnterCriticalSection(&g_mlLock);
    strcpy(g_mlPos, b);
    LeaveCriticalSection(&g_mlLock);
}
