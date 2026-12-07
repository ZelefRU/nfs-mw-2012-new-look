// 2.2.0-dev.33: a debug tool. The game's shaders are numbered as they are first drawn (the immediate context);
// DbgSkipPS (446) = N skips every draw with pixel shader N, DbgSkipVS (447) = N every draw with vertex shader N,
// to find what draws a thing (the street lamps' pools on the roads): move the slider until it goes. The menu shows
// the shader and its draws; when N changes the PS's disassembly goes to NewLook_textures\picked\dbg_ps_N.txt and
// the log lists the PSs drawn with the chosen VS
static void* g_dbgList[2][2048];
static LONG g_dbgN[2];
static int g_dbgHash[2][8192];   // (index + 1)
static unsigned g_dbgDraws[2], g_dbgDrawsShown[2], g_dbgFrame;
static int g_dbgCur[2] = { -1, -1 };
static ID3D11PixelShader* g_dbgVsPs[32];
static int g_dbgVsPsN;
static int DbgIndex(int w, void* sh)
{
    if (!sh) return -1;
    unsigned h = ((unsigned)((size_t)sh >> 4) * 2654435761u) & 8191;
    for (int k = 0; k < 64; ++k) {
        int& e = g_dbgHash[w][(h + k) & 8191];
        if (!e) {
            if (g_dbgN[w] >= 2048) return -1;
            g_dbgList[w][g_dbgN[w]] = sh;
            e = ++g_dbgN[w];
            return e;
        }
        if (g_dbgList[w][e - 1] == sh) return e;
    }
    return -1;
}
static void DbgDumpPs(int n, ID3D11PixelShader* ps)
{
    unsigned hsh = ((unsigned)(size_t)ps >> 4) * 2654435761u;
    for (int k = 0; k < 64; ++k) {
        PsSlots& c = g_psSlots[(hsh + k) & 4095];
        if (c.ps != ps) { if (!c.ps) break; continue; }
        typedef HRESULT(WINAPI* DisFn)(LPCVOID, SIZE_T, UINT, LPCSTR, ID3DBlob**);
        HMODULE dm = GetModuleHandleA("d3dcompiler_47.dll");
        DisFn dis = dm ? (DisFn)GetProcAddress(dm, "D3DDisassemble") : 0;
        ID3DBlob* b = 0;
        if (c.code && dis && SUCCEEDED(dis(c.code, c.size, 0, 0, &b)) && b) {
            char path[MAX_PATH];
            sprintf(path, "%s\\picked", g_txDir);
            CreateDirectoryA(path, 0);
            unsigned long long ph = 1469598103934665603ull;   // (dev.37: + the code's hash: the numbers differ each run)
            for (SIZE_T q = 0; q < c.size; ++q) { ph ^= ((const unsigned char*)c.code)[q]; ph *= 1099511628211ull; }
            sprintf(path, "%s\\picked\\dbg_ps_%d_%08x.txt", g_txDir, n, (unsigned)ph);
            FILE* f = fopen(path, "wb");
            if (f) { fwrite(b->GetBufferPointer(), 1, b->GetBufferSize() - 1, f); fclose(f); }
            Log("debug skip: PS %d (%s) -> %s", n, PsNameOf(ps), path);
            b->Release();
        }
        break;
    }
}
static bool DbgSkip(ID3D11DeviceContext* ctx)
{
    int want[2] = { (int)(g_p[446].v + 0.5f), (int)(g_p[447].v + 0.5f) };
    if ((!want[0] && !want[1]) || !Immediate(ctx)) return false;
    if (g_dbgFrame != g_frame) {
        g_dbgFrame = g_frame;
        g_dbgDrawsShown[0] = g_dbgDraws[0]; g_dbgDrawsShown[1] = g_dbgDraws[1];
        g_dbgDraws[0] = g_dbgDraws[1] = 0;
        for (int w = 0; w < 2; ++w)
            if (want[w] != g_dbgCur[w]) {
                g_dbgCur[w] = want[w];
                if (w == 0 && want[0] > 0 && want[0] <= g_dbgN[0]) DbgDumpPs(want[0], (ID3D11PixelShader*)g_dbgList[0][want[0] - 1]);
                if (w == 1 && g_dbgVsPsN) {
                    char s[1024] = "";
                    for (int i = 0; i < g_dbgVsPsN && strlen(s) < 900; ++i) { char t[128]; sprintf(t, " #%d %s;", DbgIndex(0, g_dbgVsPs[i]), PsNameOf(g_dbgVsPs[i])); strcat(s, t); }
                    Log("debug skip: the VS before had these PSs:%s", s);
                }
                if (w == 1) g_dbgVsPsN = 0;
            }
    }
    int ip = DbgIndex(0, g_lastPS);
    ID3D11VertexShader* vs = 0;
    ctx->VSGetShader(&vs, 0, 0);
    int iv = DbgIndex(1, vs);
    if (vs) vs->Release();
    if (want[0] && ip == want[0]) { ++g_dbgDraws[0]; return true; }
    if (want[1] && iv == want[1]) {
        ++g_dbgDraws[1];
        bool seen = false;
        for (int i = 0; i < g_dbgVsPsN; ++i) if (g_dbgVsPs[i] == g_lastPS) seen = true;
        if (!seen && g_dbgVsPsN < 32) g_dbgVsPs[g_dbgVsPsN++] = g_lastPS;
        return true;
    }
    return false;
}
static bool DbgOn() { return g_p[446].v >= 0.5f || g_p[447].v >= 0.5f; }
static void DbgLine(char* out, size_t cap)
{
    int p = (int)(g_p[446].v + 0.5f), v = (int)(g_p[447].v + 0.5f);
    const char* name = p > 0 && p <= g_dbgN[0] ? PsNameOf((ID3D11PixelShader*)g_dbgList[0][p - 1]) : "-";
    _snprintf(out, cap, "DEBUG skip: PS %d / %ld (%s) %u draws   VS %d / %ld, %u draws (%d PSs)", p, (long)g_dbgN[0], name,
              g_dbgDrawsShown[0], v, (long)g_dbgN[1], g_dbgDrawsShown[1], g_dbgVsPsN);
    out[cap - 1] = 0;
}
