// ---------------------------------------------------------------- the menu in windows (2.2.0-dev.335)
// The approved mockup (menu_mockup3.html): separate windows instead of one text sheet (ini [NewLook] MenuStyle=1, the
// default; 0 the old text menu of BuildMenu, kept as it was).
//   settings (P): tabs Graphics (each section's switch and main settings, large: "< High >" or pips) / Camera (DroneCam,
//                 photo) / Fine (every setting, compact, sub-headings) / Views; the sections on the left; a preview
//                 window on the right: a static picture of the selected setting (scripts\NewLook_preview\<ini key>_<value>.png,
//                 else <ini key>.png, .jpg too; a section: its switch's key), what it does, its default and cost
//   lamps (F3, Esc or F3 out; dev.336: was F2, DroneCam uses it): one small window in the top-right corner: the selected lamp and the groups nearby
//   keys (F1): a panel at the bottom, the current mode's keys; otherwise one line there: F1, the mode's main keys, FPS
//   debug: a window under the settings, only with MenuDebugInfo=1
// Built as a list of commands (panels, fills, text, pictures; UiList), drawn with GDI into the text texture (and a second
// one for the bottom) only when the list changed (its hash). Panels get alpha 235, pictures 255, the rest 0.
#include <wincodec.h>
#pragma comment(lib, "ole32.lib")

#define TR(en, ru) (Ru() ? (ru) : (en))

static const COLORREF U_BG = RGB(13, 15, 19), U_HEAD = RGB(22, 25, 30), U_LINE = RGB(46, 51, 58), U_MAIN = RGB(243, 245, 247),
                      U_SEC = RGB(164, 173, 183), U_DIM = RGB(100, 109, 120), U_ACC = RGB(79, 176, 255), U_SEL = RGB(255, 212, 90),
                      U_SELBG = RGB(44, 40, 26), U_SELLN = RGB(112, 96, 44), U_ON = RGB(98, 208, 138), U_OFF = RGB(228, 103, 95),
                      U_COST = RGB(255, 160, 74), U_CHG = RGB(95, 211, 255), U_PIP = RGB(57, 65, 74), U_CAP = RGB(32, 37, 44),
                      U_MSG = RGB(255, 190, 110), U_BOX = RGB(21, 25, 30), U_FOOT = RGB(8, 9, 11);
static const int kUiAlpha = 235;

static bool g_keysHelp;            // F1: the keys panel
static int g_uiMainW = 860;        // the main texture's content width (its place: the lamp window sits at the right edge)
static bool g_uiMainRight;
static int g_uiBotW, g_uiBotH;     // the bottom texture's content
static ID3D11Texture2D* g_uiBotTex;
static ID3D11ShaderResourceView* g_uiBotSrv;
static const int kUiBotTW = 1400, kUiBotTH = 420;

// ---- fonts (made once; a run of symbols in a text goes to the symbol font: Segoe UI / Consolas have no arrows, stars)
enum { UF_UI, UF_UIB, UF_HEAD, UF_SMALL, UF_MONO, UF_MONOB, UF_SYM, UF_SYMS, UF_TITLE, kUfN };
static HFONT g_uf[kUfN];
static int g_ufAsc[kUfN], g_ufH[kUfN];
static HDC g_uiDc;
static void UiFonts()
{
    if (g_uiDc) return;
    g_uiDc = CreateCompatibleDC(0);
    struct FD { int h, w; const wchar_t* face; };
    static const FD k[kUfN] = { { 19, FW_NORMAL, L"Segoe UI" }, { 19, FW_SEMIBOLD, L"Segoe UI" }, { 17, FW_SEMIBOLD, L"Bahnschrift" },
                                { 16, FW_NORMAL, L"Segoe UI" }, { 17, FW_NORMAL, L"Consolas" }, { 17, FW_BOLD, L"Consolas" },
                                { 18, FW_NORMAL, L"Segoe UI Symbol" }, { 15, FW_NORMAL, L"Segoe UI Symbol" }, { 21, FW_SEMIBOLD, L"Bahnschrift" } };
    for (int i = 0; i < kUfN; ++i) {
        g_uf[i] = CreateFontW(k[i].h, 0, 0, 0, k[i].w, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, DEFAULT_PITCH, k[i].face);
        SelectObject(g_uiDc, g_uf[i]);
        TEXTMETRICW tm = {};
        GetTextMetricsW(g_uiDc, &tm);
        g_ufAsc[i] = tm.tmAscent; g_ufH[i] = tm.tmHeight;
    }
}
static bool UiIsSym(wchar_t c) { return c >= 0x2100 && c < 0xE000; }
static int UiSymFont(int f) { return f == UF_SMALL || f == UF_MONO || f == UF_MONOB ? UF_SYMS : UF_SYM; }
static int UiWide(const char* s, wchar_t* w, int cap)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, w, cap);
    if (n <= 0) { w[0] = 0; return 0; }
    return n - 1;
}
// the width of a text (its runs in their fonts)
static int UiW(int f, const char* s)
{
    UiFonts();
    static wchar_t w[1024];
    int n = UiWide(s, w, 1024), tot = 0;
    for (int i = 0; i < n; ) {
        bool sym = UiIsSym(w[i]);
        int j = i;
        while (j < n && UiIsSym(w[j]) == sym) ++j;
        SelectObject(g_uiDc, g_uf[sym ? UiSymFont(f) : f]);
        SIZE sz = {};
        GetTextExtentPoint32W(g_uiDc, w + i, j - i, &sz);
        tot += sz.cx;
        i = j;
    }
    return tot;
}
// s cut to maxW (an ellipsis at the end)
static const char* UiFit(int f, const char* s, int maxW)
{
    static char b[4][512]; static int k;
    char* o = b[k++ & 3];
    strncpy(o, s, 500); o[500] = 0;
    if (UiW(f, o) <= maxW) return o;
    int n = (int)strlen(o);
    while (n > 0) {
        do --n; while (n > 0 && ((unsigned char)o[n] & 0xC0) == 0x80);
        while (n > 0 && o[n - 1] == ' ') --n;
        strcpy(o + n, "\xE2\x80\xA6");
        if (UiW(f, o) <= maxW) break;
    }
    return o;
}

// ---- the command list
enum { UC_PANEL, UC_FILL, UC_TEXT, UC_IMAGE, UC_STRIP };   // (2.2.0-dev.462: UC_STRIP: the paint finish's colour strip, s: its parameter)
struct UiCmd { unsigned char t, f, r, pad; COLORREF c, c2; short x, y, w, h; int s; };
struct UiList { UiCmd c[1800]; int n; char pool[160000]; int pn; int W, H; };
static UiList g_ulMain, g_ulBot;
static UiList* g_ul = &g_ulMain;
static void UiBegin(UiList& L) { g_ul = &L; L.n = 0; L.pn = 0; L.W = L.H = 0; }
static UiCmd* UiAdd(unsigned char t, int x, int y, int w, int h)
{
    UiList& L = *g_ul;
    if (L.n >= (int)(sizeof(L.c) / sizeof(L.c[0]))) return 0;
    UiCmd& c = L.c[L.n++];
    memset(&c, 0, sizeof(c));
    c.t = t; c.x = (short)x; c.y = (short)y; c.w = (short)w; c.h = (short)h; c.s = -1;
    if (t == UC_PANEL) { if (x + w > L.W) L.W = x + w; if (y + h > L.H) L.H = y + h; }
    return &c;
}
static int UiPool(const char* s)
{
    UiList& L = *g_ul;
    int n = (int)strlen(s) + 1;
    if (L.pn + n > (int)sizeof(L.pool)) return -1;
    memcpy(L.pool + L.pn, s, n);
    L.pn += n;
    return L.pn - n;
}
static void UPanel(int x, int y, int w, int h, COLORREF bg = U_BG, int r = 8)
{
    UiCmd* c = UiAdd(UC_PANEL, x, y, w, h);
    if (c) { c->c = bg; c->c2 = U_LINE; c->r = (unsigned char)r; }
}
static void UFill(int x, int y, int w, int h, COLORREF col, int r = 0)
{
    UiCmd* c = UiAdd(UC_FILL, x, y, w, h);
    if (c) { c->c = col; c->r = (unsigned char)r; }
}
// align 0: left at x; 1: centred in x..x+w; 2: right at x+w. Returns its width
static int UText(int x, int y, int f, COLORREF col, const char* s, int align = 0, int w = 0)
{
    if (!s || !*s) return 0;
    int tw = UiW(f, s);
    int px = align == 1 ? x + (w - tw) / 2 : align == 2 ? x + w - tw : x;
    UiCmd* c = UiAdd(UC_TEXT, px, y, tw, g_ufH[f]);
    if (c) { c->f = (unsigned char)f; c->c = col; c->s = UiPool(s); }
    return tw;
}
static int UTextF(int x, int y, int f, COLORREF col, const char* fmt, ...)
{
    char b[1024];
    va_list ap; va_start(ap, fmt);
    _vsnprintf(b, sizeof(b) - 1, fmt, ap);
    va_end(ap);
    b[sizeof(b) - 1] = 0;
    return UText(x, y, f, col, b);
}
static void UImage(int x, int y, int w, int h, const char* path)
{
    UiCmd* c = UiAdd(UC_IMAGE, x, y, w, h);
    if (c) c->s = UiPool(path);
}
// a text in lines of at most w pixels (at spaces); the lines used
static int UWrap(int x, int y, int w, int f, COLORREF col, const char* s, int maxLines, int lineH)
{
    if (!s) return 0;
    char line[600];
    int lines = 0;
    while (*s && lines < maxLines) {
        while (*s == ' ') ++s;
        int n = 0, lastFit = 0;
        for (int i = 0; ; ++i) {
            if (s[i] == ' ' || !s[i]) {
                if (i > 590) break;
                memcpy(line, s, i); line[i] = 0;
                if (UiW(f, line) > w && lastFit) break;
                lastFit = i;
                if (!s[i]) break;
            }
        }
        n = lastFit ? lastFit : (int)strlen(s);
        if (n > 590) n = 590;
        memcpy(line, s, n); line[n] = 0;
        bool more = s[n] != 0;
        if (lines == maxLines - 1 && more) {   // the last line: the rest cut with an ellipsis
            char all[600];
            _snprintf(all, 599, "%s %s", line, s + n); all[599] = 0;
            UText(x, y + lines * lineH, f, col, UiFit(f, all, w));
        } else UText(x, y + lines * lineH, f, col, UiFit(f, line, w));
        s += n;
        ++lines;
    }
    return lines;
}
// a key's cap (a small dark box with the key's name)
static int UKey(int x, int y, const char* k)
{
    int w = UiW(UF_MONO, k) + 12;
    UFill(x, y + 1, w, g_ufH[UF_MONO] + 3, RGB(58, 66, 76), 3);
    UFill(x, y, w, g_ufH[UF_MONO] + 2, U_CAP, 3);
    UText(x + 6, y + 1, UF_MONO, U_MAIN, k);
    return w;
}

// ---- pictures (WIC): read once, scaled into their box (its shape kept), a few kept
struct UiImg { char path[MAX_PATH]; int bw, bh, w, h; unsigned* px; DWORD used; };
static UiImg g_uiImg[6];
static IWICImagingFactory* g_wic;
static const UiImg* UiImgGet(const char* path, int bw, int bh)
{
    UiImg* slot = 0;
    for (int i = 0; i < 6; ++i) if (!strcmp(g_uiImg[i].path, path) && g_uiImg[i].bw == bw && g_uiImg[i].bh == bh) { g_uiImg[i].used = GetTickCount(); return &g_uiImg[i]; }
    for (int i = 0; i < 6; ++i) if (!slot || g_uiImg[i].used < slot->used) slot = &g_uiImg[i];
    free(slot->px);
    memset(slot, 0, sizeof(*slot));
    strncpy(slot->path, path, MAX_PATH - 1);
    slot->bw = bw; slot->bh = bh; slot->used = GetTickCount();
    if (!g_wic) {
        static bool tried;
        if (tried) return slot;
        tried = true;
        HRESULT hc = CoInitializeEx(0, COINIT_MULTITHREADED);   // (RPC_E_CHANGED_MODE: the thread has COM already)
        static const CLSID clsid = { 0xcacaf262, 0x9370, 0x4615, { 0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a } };   // CLSID_WICImagingFactory
        HRESULT hr = CoCreateInstance(clsid, 0, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), (void**)&g_wic);
        Log("menu: WIC %s (COM 0x%08lx, 0x%08lx)", SUCCEEDED(hr) ? "ready" : "not available: no preview pictures", (unsigned long)hc, (unsigned long)hr);
        if (FAILED(hr)) { g_wic = 0; return slot; }
    }
    wchar_t wp[MAX_PATH];
    if (!MultiByteToWideChar(CP_ACP, 0, path, -1, wp, MAX_PATH)) return slot;
    IWICBitmapDecoder* dec = 0; IWICBitmapFrameDecode* fr = 0; IWICBitmapScaler* sc = 0; IWICFormatConverter* cv = 0;
    UINT iw = 0, ih = 0;
    static const GUID bgra = { 0x6fddc324, 0x4e03, 0x4bfe, { 0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0f } };   // GUID_WICPixelFormat32bppBGRA
    bool ok = SUCCEEDED(g_wic->CreateDecoderFromFilename(wp, 0, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
              SUCCEEDED(dec->GetFrame(0, &fr)) && SUCCEEDED(fr->GetSize(&iw, &ih)) && iw && ih;
    if (ok) {
        float s = (float)bw / iw < (float)bh / ih ? (float)bw / iw : (float)bh / ih;
        slot->w = (int)(iw * s + 0.5f); slot->h = (int)(ih * s + 0.5f);
        if (slot->w < 1) slot->w = 1;
        if (slot->h < 1) slot->h = 1;
        ok = SUCCEEDED(g_wic->CreateBitmapScaler(&sc)) && SUCCEEDED(sc->Initialize(fr, slot->w, slot->h, WICBitmapInterpolationModeFant)) &&
             SUCCEEDED(g_wic->CreateFormatConverter(&cv)) && SUCCEEDED(cv->Initialize(sc, bgra, WICBitmapDitherTypeNone, 0, 0, WICBitmapPaletteTypeCustom));
    }
    if (ok) {
        slot->px = (unsigned*)malloc((size_t)slot->w * slot->h * 4);
        ok = slot->px && SUCCEEDED(cv->CopyPixels(0, slot->w * 4, slot->w * slot->h * 4, (BYTE*)slot->px));
        if (!ok) { free(slot->px); slot->px = 0; }
    }
    if (cv) cv->Release();
    if (sc) sc->Release();
    if (fr) fr->Release();
    if (dec) dec->Release();
    Log("menu: preview %s: %s (%ux%u -> %dx%d)", path, ok ? "read" : "could not be read", iw, ih, slot->w, slot->h);
    return slot;
}
// the preview picture of setting p at value v ("" none); the files looked for again every 2 s
static const char* UiChoice(int p, float v);
static const char* UiPreviewPath(int p, float v, char* want)
{
    static char got[MAX_PATH]; static int lastP = -2, lastV; static DWORD lastT;
    int iv = (int)floorf(v + 0.5f);
    bool choice = UiChoice(p, v) != 0;
    if (p == lastP && (!choice || iv == lastV) && GetTickCount() - lastT < 2000) { sprintf(want, "NewLook_preview\\%s.png", g_p[p].key); return got; }
    lastP = p; lastV = iv; lastT = GetTickCount(); got[0] = 0;
    static const char* ext[] = { ".png", ".jpg" };
    char b[MAX_PATH];
    for (int pass = choice ? 0 : 1; pass < 2 && !got[0]; ++pass)
        for (int e = 0; e < 2 && !got[0]; ++e) {
            if (pass == 0) _snprintf(b, MAX_PATH - 1, "%sNewLook_preview\\%s_%d%s", g_dir, g_p[p].key, iv, ext[e]);
            else _snprintf(b, MAX_PATH - 1, "%sNewLook_preview\\%s%s", g_dir, g_p[p].key, ext[e]);
            b[MAX_PATH - 1] = 0;
            if (GetFileAttributesA(b) != INVALID_FILE_ATTRIBUTES) strcpy(got, b);
        }
    sprintf(want, "NewLook_preview\\%s.png", g_p[p].key);
    return got;
}

// ---- drawing a list into a texture
static unsigned UiBgr(COLORREF c) { return ((unsigned)GetRValue(c) << 16) | ((unsigned)GetGValue(c) << 8) | GetBValue(c); }
static unsigned UiMix(unsigned a, unsigned b, float t)   // a over b by t
{
    int r = (int)(((a >> 16) & 255) * t + ((b >> 16) & 255) * (1 - t)), g = (int)(((a >> 8) & 255) * t + ((b >> 8) & 255) * (1 - t)), bl = (int)((a & 255) * t + (b & 255) * (1 - t));
    return ((unsigned)r << 16) | ((unsigned)g << 8) | (unsigned)bl;
}
static void UiRRect(unsigned* px, unsigned char* mask, int TW, int TH, const UiCmd& c, bool panel)
{
    int x0 = c.x < 0 ? 0 : c.x, y0 = c.y < 0 ? 0 : c.y, x1 = c.x + c.w > TW ? TW : c.x + c.w, y1 = c.y + c.h > TH ? TH : c.y + c.h;
    float r = c.r, hx = c.w * 0.5f, hy = c.h * 0.5f, mx = c.x + hx, my = c.y + hy;
    unsigned col = UiBgr(c.c), bcol = UiBgr(c.c2);
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            float qx = fabsf(x + 0.5f - mx) - (hx - r), qy = fabsf(y + 0.5f - my) - (hy - r);
            float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, in = qx > qy ? qx : qy;
            float d = sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
            float cov = 0.5f - d;
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            unsigned o = panel && d > -1.0f ? bcol : col;
            int i = y * TW + x;
            px[i] = cov >= 1 ? o : UiMix(o, px[i], cov);
            int m = panel ? (int)(kUiAlpha * cov) : mask[i] ? mask[i] : (int)(kUiAlpha * cov);
            if (m > mask[i]) mask[i] = (unsigned char)m;
        }
}
// the list drawn into out (TW x TH BGRA, its alpha made); false: no memory
static bool UiRaster(const UiList& L, int TW, int TH, unsigned* out)
{
    UiFonts();
    HDC dc = CreateCompatibleDC(0);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = TW; bi.bmiHeader.biHeight = -TH; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = 0;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, 0, 0);
    unsigned char* mask = (unsigned char*)calloc((size_t)TW * TH, 1);
    if (!bmp || !bits || !mask) { if (bmp) DeleteObject(bmp); DeleteDC(dc); free(mask); return false; }
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    HGDIOBJ oldFont = SelectObject(dc, g_uf[0]);
    unsigned* px = (unsigned*)bits;
    memset(px, 0, (size_t)TW * TH * 4);
    SetBkMode(dc, TRANSPARENT);
    SetTextAlign(dc, TA_BASELINE | TA_LEFT);
    static wchar_t w[1024];
    for (int i = 0; i < L.n; ++i) {
        const UiCmd& c = L.c[i];
        if (c.t == UC_PANEL || c.t == UC_FILL) { GdiFlush(); UiRRect(px, mask, TW, TH, c, c.t == UC_PANEL); }
        else if (c.t == UC_IMAGE && c.s >= 0) {
            GdiFlush();
            const UiImg* im = UiImgGet(L.pool + c.s, c.w, c.h);
            if (!im || !im->px) continue;
            int ox = c.x + (c.w - im->w) / 2, oy = c.y + (c.h - im->h) / 2;
            for (int y = 0; y < im->h; ++y) {
                int ty = oy + y;
                if (ty < 0 || ty >= TH) continue;
                for (int x = 0; x < im->w; ++x) {
                    int tx = ox + x;
                    if (tx < 0 || tx >= TW) continue;
                    unsigned s = im->px[y * im->w + x], a = s >> 24;
                    int k = ty * TW + tx;
                    px[k] = a >= 255 ? (s & 0xFFFFFF) : UiMix(s & 0xFFFFFF, px[k], a / 255.0f);
                    mask[k] = 255;
                }
            }
        } else if (c.t == UC_STRIP) {   // 2.2.0-dev.462: hue / brightness / saturation strip (as the old menu's, 1.98c); c: hue x1e4, c2: bright% x100 << 16 | sat x1e4
            GdiFlush();
            float hue = (c.c & 0xFFFF) / 10000.0f, br = ((c.c2 >> 16) & 0xFFFF) / 10000.0f, sa = (c.c2 & 0xFFFF) / 10000.0f;
            auto hc = [](float t, float* o) { for (int j = 0; j < 3; ++j) { float f = t + (j == 0 ? 0.0f : j == 1 ? 2.0f / 3 : 1.0f / 3); f -= floorf(f);
                float v = fabsf(f * 6 - 3) - 1; o[j] = v < 0 ? 0 : v > 1 ? 1 : v; } };
            auto tint = [](float* o, float s, float b) { float l = 0.2126f * o[0] + 0.7152f * o[1] + 0.0722f * o[2];
                for (int j = 0; j < 3; ++j) { o[j] = (l + (o[j] - l) * s) * b; o[j] = o[j] > 1 ? 1 : o[j]; } };
            const Param& P = g_p[c.s];
            for (int xx = 0; xx < c.w; ++xx) {
                float t = (xx + 0.5f) / c.w, o[3];
                if (c.s == 287) { if (t < 0.04f) o[0] = o[1] = o[2] = 0.55f; else hc(t, o); }   // (its first piece: 0, the car's own)
                else {
                    if (hue > 0.001f) hc(hue, o); else o[0] = o[1] = o[2] = 1;
                    if (c.s == 288) tint(o, sa, (P.mn + t * (P.mx - P.mn)) * 0.01f);
                    else tint(o, t, br);
                }
                unsigned col = ((unsigned)(o[0] * 255) << 16) | ((unsigned)(o[1] * 255) << 8) | (unsigned)(o[2] * 255);
                int tx = c.x + xx;
                if (tx < 0 || tx >= TW) continue;
                for (int yy = 0; yy < c.h; ++yy) { int ty = c.y + yy; if (ty < 0 || ty >= TH) continue; px[ty * TW + tx] = col; mask[ty * TW + tx] = 255; }
            }
        } else if (c.t == UC_TEXT && c.s >= 0) {
            int n = UiWide(L.pool + c.s, w, 1024), x = c.x, base = c.y + g_ufAsc[c.f];
            SetTextColor(dc, c.c);
            for (int a = 0; a < n; ) {
                bool sym = UiIsSym(w[a]);
                int b = a;
                while (b < n && UiIsSym(w[b]) == sym) ++b;
                int f = sym ? UiSymFont(c.f) : c.f;
                SelectObject(dc, g_uf[f]);
                SelectObject(g_uiDc, g_uf[f]);
                SIZE sz = {};
                GetTextExtentPoint32W(g_uiDc, w + a, b - a, &sz);
                ExtTextOutW(dc, x, base, 0, 0, w + a, b - a, 0);
                x += sz.cx;
                a = b;
            }
        }
    }
    GdiFlush();
    for (size_t i = 0; i < (size_t)TW * TH; ++i) {
        unsigned v = px[i], a = mask[i];
        if (a && a < 255) {
            unsigned mxc = (v >> 16) & 255; if (((v >> 8) & 255) > mxc) mxc = (v >> 8) & 255; if ((v & 255) > mxc) mxc = v & 255;
            a = a + (255 - a) * mxc / 255;
        }
        out[i] = (v & 0xFFFFFF) | (a << 24);
    }
    SelectObject(dc, oldFont);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    free(mask);
    return true;
}
static void UiRender(ID3D11DeviceContext* ctx, const UiList& L, ID3D11Texture2D* tex, int TW, int TH)
{
    unsigned* out = (unsigned*)malloc((size_t)TW * TH * 4);
    if (!out) return;
    if (UiRaster(L, TW, TH, out)) {
        D3D11_MAPPED_SUBRESOURCE m;
        if (SUCCEEDED(ctx->Map(tex, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
            for (int y = 0; y < TH; ++y) memcpy((char*)m.pData + (size_t)y * m.RowPitch, out + (size_t)y * TW, (size_t)TW * 4);
            ctx->Unmap(tex, 0);
        }
    }
    free(out);
}
static unsigned UiHash(const UiList& L)
{
    unsigned h = 2166136261u;
    const unsigned char* p = (const unsigned char*)L.c;
    for (size_t i = 0; i < (size_t)L.n * sizeof(UiCmd); ++i) h = (h ^ p[i]) * 16777619u;
    for (int i = 0; i < L.pn; ++i) h = (h ^ (unsigned char)L.pool[i]) * 16777619u;
    return h;
}

// ---- names and values
static const char* UiGroupName(int g)
{
    static const char* k[kSecN][2] = { { "Sun & time", "Солнце и время" }, { "Sky & clouds", "Небо и облака" }, { "Weather", "Погода" },
                                       { "Shadows", "Тени" }, { "Occlusion & bounce", "Затенение и отсвет" }, { "Air & haze", "Воздух и дымка" },
                                       { "Reflections", "Отражения" }, { "Wet roads", "Мокрые дороги" }, { "Materials", "Материалы" },
                                       { "Street lamps", "Фонари" }, { "Car lights", "Фары" }, { "Rain", "Дождь" },
                                       { "Wind & season", "Ветер и сезон" }, { "Colour", "Цвет" }, { "Cars", "Машины" } };
    if (g <= 0) return TR("Quality", "Качество");
    if (g == 1 + kSecN) return "DroneCam";
    if (g == 2 + kSecN) return TR("Photo mode", "Фоторежим");
    return g - 1 < kSecN ? k[g - 1][Ru() ? 1 : 0] : "?";
}
static bool UiGroupOn(int g)
{
    if (g <= 0) return true;
    if (g == 1 + kSecN) return g_p[P_DC0].v > 0.5f;
    if (g == 2 + kSecN) return g_p[P_PHOTO_ON].v > 0.5f;
    return g_p[SecP(g - 1)].v > 0.5f;
}
static bool UiIsSwitch(int p) { return SecOf(p) >= 0 || p == P_DC0 || p == P_PHOTO_ON; }
// 2.2.0-dev.462: a setting of only 0 and 1 (no steps between) reads On / Off unless it has its own two words
static bool UiIsBin(int p) { const Param& P = g_p[p]; return P.mn == 0 && P.mx == 1 && P.step >= 0.999f; }
static const char* UiChoice(int p, float v)
{
    const char* ch = ChoiceText(p, v);
    if (!ch && UiIsBin(p)) return (int)(v + 0.5f) ? "ON" : "OFF";
    return ch;
}
// 2.2.0-dev.465: a name with a capital first letter (after its leading spaces: a child row's indent); Latin, Cyrillic
static const char* UiCap(const char* s)
{
    static char b[6][256]; static int k;
    char* o = b[k++ % 6];
    strncpy(o, s ? s : "", 255); o[255] = 0;
    unsigned char* p = (unsigned char*)o;
    while (*p == ' ') ++p;
    if (*p >= 'a' && *p <= 'z') *p -= 32;
    else if (p[0] == 0xD0 && p[1] >= 0xB0 && p[1] <= 0xBF) p[1] -= 0x20;                 // а..п
    else if (p[0] == 0xD1 && p[1] >= 0x80 && p[1] <= 0x8F) { p[0] = 0xD0; p[1] += 0x20; }  // р..я
    else if (p[0] == 0xD1 && p[1] == 0x91) { p[0] = 0xD0; p[1] = 0x81; }                  // ё
    return o;
}
// a setting's label without " (costs)": costly set
static const char* UiLabel(int p, bool simple, bool* costly)
{
    static char b[4][256]; static int k;
    char* o = b[k++ & 3];
    const char* sl = simple ? SimpleLabel(p) : 0;
    const char* s = simple && sl != g_p[p].label ? L(sl) : LabelOf(p, g_p[p].label);   // (2.2.0-dev.465: no simple name: its own, translated)
    strncpy(o, s, 250); o[250] = 0;
    bool c = false;
    static const char* cut[] = { " (costs)", " (дорого)", "(costs)", "(дорого)" };
    for (int i = 0; i < 4; ++i) { char* q = strstr(o, cut[i]); if (q) { memmove(q, q + strlen(cut[i]), strlen(q + strlen(cut[i])) + 1); c = true; } }
    if (costly) *costly = c;
    return UiCap(o);
}
// what the bench / the pass profile measured for p ("" nothing)
static const char* UiCostText(int p)
{
    static char b[160];
    b[0] = 0;
    char* q = b;
    if (g_bench[p].valid) {
        const BenchRes& br = g_bench[p];
        double c = br.on - br.off;
        q += fabs(c) < br.noise ? sprintf(q, "%s", TR("under the noise", "в пределах шума")) : sprintf(q, "%+.2f ms GPU", c);
    }
    for (int d = 0; d < 2; ++d) {
        if (!g_ppCostOk[p][d]) continue;
        float c = g_ppCost[p][d], e = g_ppCostErr[p][d];
        if (q != b) q += sprintf(q, ", ");
        if (fabsf(c) <= e * 1.5f) q += sprintf(q, "%s ~0", d ? TR("night", "ночь") : TR("day", "день"));
        else q += sprintf(q, "%s %.2f ms", d ? TR("night", "ночь") : TR("day", "день"), c);
    }
    return b;
}
static const char* UiValueText(int p, float v)
{
    const char* ch = UiChoice(p, v);
    if (UiIsSwitch(p) || p == P_DC0 || p == P_PHOTO_ON) return (int)(v + 0.5f) ? TR("On", "Вкл") : TR("Off", "Выкл");
    if (ch) {
        if (!strcmp(ch, "ON")) return TR("On", "Вкл");
        if (!strcmp(ch, "OFF")) return TR("Off", "Выкл");
        return L(ch);
    }
    return ValueText(g_p[p], v);
}
static COLORREF UiValueColour(int p, float v, bool sel, bool dim)
{
    if (dim) return U_DIM;
    const char* ch = UiChoice(p, v);
    if (UiIsSwitch(p) || (ch && (!strcmp(ch, "ON") || !strcmp(ch, "OFF")))) return (int)(v + 0.5f) ? U_ON : U_OFF;
    return sel ? U_SEL : U_MAIN;
}
// the mark (star / dot by age / ring / square) of a setting at x (its width: 16)
static void UiMark(int x, int y, int p)
{
    COLORREF mc; const char* mk;
    if (MarkOf(p, mc, mk)) UText(x, y + 2, UF_SYMS, mc, mk);
}

// ---- the rows of the open group: [k0, k1) of g_order
static void UiGroupSpan(int g, int& k0, int& k1)
{
    k0 = 0;
    while (k0 < g_orderCount && g_orderGroup[k0] != g) ++k0;
    k1 = k0;
    while (k1 < g_orderCount && g_orderGroup[k1] == g) ++k1;
}
static int UiSettingsOf(int g)   // every setting of a group (sub-headings not counted)
{
    short rows[200];
    int n = GroupRows(g, rows), c = 0;
    for (int i = 0; i < n; ++i) if (rows[i] >= 0) ++c;
    return c;
}

// a large row (Graphics): label, "< choice >" or pips
static void UiBigRow(int x, int y, int w, int idx, bool sel, bool secOn)
{
    const Param& P = g_p[idx];
    float uv = UserValue(idx);
    bool sw = UiIsSwitch(idx), dim = !secOn && !sw;
    if (sel) { UFill(x, y, w, 32, U_SELLN, 6); UFill(x + 1, y + 1, w - 2, 30, U_SELBG, 5); }
    int ty = y + (32 - g_ufH[UF_UI]) / 2;
    bool costly = false;
    const char* lab = sw ? TR("Whole section", "Весь раздел") : UiLabel(idx, true, &costly);
    if (!sw) UiMark(x + 8, ty, idx);
    int vw = 250, lx = x + 28, lw = w - vw - 40;
    int tw = UText(lx, ty, sel ? UF_UIB : UF_UI, sel ? U_SEL : dim ? U_DIM : U_MAIN, UiFit(UF_UI, lab, lw - 70));
    int ex = lx + tw + 8;
    if (costly) ex += UText(ex, ty + 1, UF_SYMS, U_COST, "\xE2\x9A\xA1") + 6;   // a bolt
    if (!sw && uv != P.def && idx != P_QUALITY && idx != P_LANG) UText(ex, ty + 3, UF_SYMS, U_CHG, "\xE2\x97\x8F");   // changed
    int vx = x + w - vw - 10;
    const char* ch = UiChoice(idx, uv);
    COLORREF vc = UiValueColour(idx, uv, sel, dim);
    if (ch || sw) {
        COLORREF ac = sel ? U_SEL : U_DIM;
        UText(vx, ty, UF_SYM, ac, "\xE2\x97\x80");
        UText(vx + vw - 16, ty, UF_SYM, ac, "\xE2\x96\xB6");
        UText(vx + 20, ty, sel ? UF_UIB : UF_UI, vc, UiFit(UF_UI, UiValueText(idx, uv), vw - 44), 1, vw - 40);
    } else {
        float t = P.mx > P.mn ? (uv - P.mn) / (P.mx - P.mn) : 0;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        int f = (int)(t * 10 + 0.5f), px0 = vx + vw - 10 * 17;
        for (int i = 0; i < 10; ++i) UFill(px0 + i * 17, y + 13, 14, 6, i < f ? (dim ? U_DIM : U_ACC) : U_PIP, 2);
        UText(vx, ty, sel ? UF_UIB : UF_UI, vc, ValueText(P, uv), 2, vw - 10 * 17 - 12);
    }
}
// 2.2.0-dev.462: a main setting of its group (the Graphics tab's rows: drawn larger in the Fine tab, above the rest)
static bool UiIsMainRow(int k)
{
    if (g_orderHead[k]) return false;
    short mr[8];
    int n = GroupMain(g_orderGroup[k], mr);
    for (int i = 0; i < n; ++i) if (mr[i] == g_order[k]) return true;
    return false;
}
static bool UiIsDebugHead(int h) { return h == -H_DEBUG || h == -H_TEST || h == -H_NOISE; }
// the paint finish's colour strip under its colour rows (2.2.0-dev.462, as the old menu's 1.98c)
static bool UiHasStrip(int idx) { return idx >= 287 && idx <= 289 && g_p[285].v > 0.5f; }
static void UiStrip(int x, int y, int w, int idx, bool dim)
{
    UiCmd* c = UiAdd(UC_STRIP, x, y, w, 8);
    if (!c) return;
    c->s = idx;
    float br = g_p[288].v * 0.01f;
    c->c = (COLORREF)(int)(g_p[287].v * 10000 + 0.5f);
    c->c2 = (COLORREF)(((unsigned)(int)(br * 10000 + 0.5f) & 0xFFFF) << 16 | ((unsigned)(int)(g_p[289].v * 10000 + 0.5f) & 0xFFFF));
    const Param& P = g_p[idx];
    float t = P.mx > P.mn ? (UserValue(idx) - P.mn) / (P.mx - P.mn) : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    int ax = x + (int)(t * (w - 1) + 0.5f);
    UFill(ax - 1, y - 3, 3, 14, dim ? U_DIM : U_MAIN, 1);   // the marker at the value
    UText(ax - 5, y + 9, UF_SYMS, dim ? U_DIM : U_MAIN, "\xE2\x96\xB2");
}
// a compact row (Fine, Camera): label, value; a sub-heading. big: a main setting (larger). Returns its height
static int UiSmallRow(int x, int y, int w, int k, bool sel, bool secOn)
{
    int idx = g_order[k], h = g_orderHead[k];
    bool big = UiIsMainRow(k);
    int rh = big ? 28 : 24, f = big ? UF_UI : UF_SMALL;
    if (sel) { UFill(x, y, w, rh, U_SELLN, 5); UFill(x + 1, y + 1, w - 2, rh - 2, U_SELBG, 4); }
    int ty = y + (rh - g_ufH[f]) / 2;
    if (h > 0) {
        bool o = g_subOpen[h], dbg = UiIsDebugHead(h);
        COLORREF hc = sel ? U_SEL : dbg ? U_DIM : o ? U_SEC : U_ACC;
        UText(x + 10, ty, UF_SYMS, sel ? U_SEL : dbg ? U_DIM : U_ACC, o ? "\xE2\x96\xBE" : "\xE2\x96\xB8");
        int tw = UText(x + 28, ty - 1, dbg ? UF_SMALL : UF_UIB, hc, UiCap(L(kSubHeads[h - 1])));
        if (!o) UTextF(x + 36 + tw, ty, UF_SMALL, U_DIM, "%d", g_orderHeadN[k]);
        return 26;
    }
    const Param& P = g_p[idx];
    float uv = UserValue(idx);
    bool sw = UiIsSwitch(idx), dim = !secOn && !sw;
    if (big && !sel) UFill(x + 2, y + 5, 3, rh - 10, dim ? U_DIM : U_ACC, 1);   // the main settings' accent
    if (!sw) UiMark(x + 10, ty, idx);
    int vw = 230;
    const char* lab = sw ? TR("Whole section", "Весь раздел") : UiLabel(idx, big, 0);
    int tw = UText(x + 28, ty, big && sel ? UF_UIB : f, sel ? U_SEL : dim ? U_DIM : sw || big ? U_MAIN : U_SEC, UiFit(f, lab, w - vw - 60));
    if (!sw && uv != P.def && idx != P_QUALITY && idx != P_LANG) UText(x + 34 + tw, ty + 2, UF_SYMS, U_CHG, "\xE2\x97\x8F");
    int vx = x + w - vw - 8;
    const char* ch = UiChoice(idx, uv);
    COLORREF vc = UiValueColour(idx, uv, sel, dim);
    if (ch || sw) UText(vx, ty, f, vc, UiFit(f, UiValueText(idx, uv), vw), 2, vw);
    else {
        float t = P.mx > P.mn ? (uv - P.mn) / (P.mx - P.mn) : 0;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        int by = y + rh / 2 - 1;
        UFill(vx + vw - 80, by, 80, 3, U_PIP, 1);
        if (t > 0) UFill(vx + vw - 80, by, (int)(80 * t + 0.5f) > 2 ? (int)(80 * t + 0.5f) : 2, 3, dim ? U_DIM : U_ACC, 1);
        UText(vx, ty, f, vc, ValueText(P, uv), 2, vw - 90);
    }
    if (UiHasStrip(idx)) { UiStrip(x + 28, y + rh + 3, w - 44, idx, dim); return rh + 2 + 24; }
    return rh + 2;
}

// the window's tabs: Graphics, Camera, Fine, Views
static int UiTabs(int x, int y)
{
    static const int order[] = { TAB_MAIN, TAB_DC, TAB_SET, TAB_VIEWS };
    for (int i = 0; i < 4; ++i) {
        int t = order[i];
        if (t == TAB_DC && !DcOk()) continue;
        const char* nm = t == TAB_MAIN ? TR("Graphics", "Графика") : t == TAB_DC ? TR("Camera", "Камера") : t == TAB_SET ? TR("Fine", "Тонкая") : TR("Views", "Виды");
        int w = UiW(UF_UIB, nm) + 20;
        bool cur = t == g_menuTab;
        if (cur) UFill(x, y, w, 24, U_ACC, 4);
        UText(x + 10, y + (24 - g_ufH[UF_UIB]) / 2, UF_UIB, cur ? RGB(8, 19, 32) : U_SEC, nm);
        x += w + 4;
    }
    return x;
}

// the messages under the title (the last action, the shader error, the game's AA, the bench)
static int UiMessages(int x, int y, int w)
{
    int n = 0;
    auto line = [&](COLORREF c, const char* s) { if (s && *s && n < 6) { UText(x, y + n * 20, UF_SMALL, c, UiFit(UF_SMALL, s, w)); ++n; } };
    if (g_viewR != 24) line(U_MSG, g_lampMsg);
    if (g_compileError[0]) { char b[200]; _snprintf(b, 199, "HLSL: %s", g_compileError); b[199] = 0; line(U_OFF, b); }
    if (g_bbW && g_bbH && g_rtW && (double)g_rtW * g_rtH > 1.3 * g_bbW * g_bbH) {
        char b[200];
        double k = (double)g_rtW * g_rtH / ((double)g_bbW * g_bbH);
        sprintf(b, TR("The game's anti-aliasing is ON: every effect costs x%.1f (turn it off in the game's graphics options)",
                      "Сглаживание игры ВКЛЮЧЕНО: каждый эффект стоит x%.1f (выключите его в настройках графики игры)"), k);
        line(U_MSG, b);
    }
    if (g_carEditOn) line(U_MSG, g_carEditMsg);
    if (g_qbPhase >= 0) for (int q = 0; q < 3; ++q) line(U_MSG, g_qbSummary[q]);
    if (DbgOn()) { char dl[256]; DbgLine(dl, sizeof dl); line(U_MSG, dl); }
    return n * 20;
}

// ---- the preview window (the selected setting, sub-heading or group)
static const bool kUiPictures = false;   // 2.2.0-dev.465: the user: the preview pictures off until they are made
static void UiPreview(int x, int y, int w, int selP, int selHead, int selGroup, int minH)
{
    int pad = 12, iw = w - 2 * pad, ih = iw * 9 / 16;
    UiCmd* panel = UiAdd(UC_PANEL, x, y, w, 10);   // (its height set at the end)
    if (panel) { panel->c = U_BG; panel->c2 = U_LINE; panel->r = 8; }
    UFill(x + 1, y + 1, w - 2, 33, U_HEAD, 7); UFill(x + 1, y + 18, w - 2, 16, U_HEAD); UFill(x + 1, y + 34, w - 2, 1, U_LINE);
    UText(x + 14, y + 8, UF_HEAD, U_MAIN, g_viewPicker ? TR("VIEW", "ВИД") : kUiPictures ? TR("PREVIEW", "ПРЕВЬЮ") : TR("ABOUT", "ОПИСАНИЕ"));
    int cy = y + 46;
    int pp = selP >= 0 ? selP : selGroup > 0 && selGroup <= kSecN ? SecP(selGroup - 1) : selGroup == 1 + kSecN ? P_DC0 : selGroup == 2 + kSecN ? P_PHOTO_ON : -1;
    if (!g_viewPicker && kUiPictures) {
        char want[MAX_PATH] = "";
        const char* img = pp >= 0 ? UiPreviewPath(pp, UserValue(pp), want) : "";
        UFill(x + pad, cy, iw, ih, U_BOX, 6);
        if (img[0]) UImage(x + pad, cy, iw, ih, img);
        else {
            UText(x + pad, cy + ih / 2 - 22, UF_SMALL, U_DIM, TR("no picture yet", "картинки пока нет"), 1, iw);
            if (want[0]) UText(x + pad, cy + ih / 2, UF_SMALL, RGB(80, 88, 98), UiFit(UF_SMALL, want, iw - 16), 1, iw);
        }
        cy += ih + 12;
    }
    int tw = iw;
    if (g_viewPicker) {
        UText(x + pad, cy, UF_UIB, U_MAIN, UiFit(UF_UIB, kViews[g_view], tw)); cy += 26;
        UTextF(x + pad, cy, UF_SMALL, U_DIM, TR("view %d   I/O another (shown at once)", "вид %d   I/O другой (сразу на экране)"), g_view); cy += 22;
    } else if (selHead > 0) {
        UText(x + pad, cy, UF_UIB, U_MAIN, UiCap(L(kSubHeads[selHead - 1]))); cy += 26;
        UText(x + pad, cy, UF_SMALL, U_SEC, TR("L opens it, K closes it, J either way", "L открыть, K закрыть, J переключить")); cy += 22;
    } else if (selP >= 0 && !UiIsSwitch(selP)) {
        const Param& P = g_p[selP];
        bool costly = false;
        const char* lab = UiLabel(selP, false, &costly);
        cy += 26 * UWrap(x + pad, cy, tw, UF_UIB, U_MAIN, lab, 2, 24);
        {
            COLORREF mc; const char* mk; int dv = 0;
            if (MarkOf(selP, mc, mk, &dv)) {
                const ParamVer* v = VerOf(selP);
                int mw = UText(x + pad, cy + 2, UF_SYMS, mc, mk);   // (2.2.0-dev.467: the note on new / changed)
                bool upd = v && v->c;
                UTextF(x + pad + mw + 6, cy, UF_SMALL, mc, upd ? TR("Changed since NewLook 2.1.0 (in 2.2.0-dev.%d)", "Обновлено после NewLook 2.1.0 (в 2.2.0-dev.%d)")
                                                               : TR("New since NewLook 2.1.0 (in 2.2.0-dev.%d)", "Новое после NewLook 2.1.0 (в 2.2.0-dev.%d)"), dv - kVerBase);
                cy += 22;
            }
        }
        const char* help = HelpOf(selP);
        if (help) cy += 20 * UWrap(x + pad, cy, tw, UF_SMALL, U_SEC, help, 9, 20) + 6;
        int kx = x + pad, vx = x + pad + 120;
        auto kv = [&](const char* k, COLORREF c, const char* v) { UText(kx, cy, UF_SMALL, U_DIM, k); UText(vx, cy, UF_SMALL, c, UiFit(UF_SMALL, v, tw - 120)); cy += 20; };
        kv(TR("default", "по умолчанию"), U_SEC, UiValueText(selP, P.def));
        if (!UiChoice(selP, UserValue(selP))) {
            char b[96]; sprintf(b, "%g .. %g, %s %g", P.mn, P.mx, TR("step", "шаг"), P.step);
            kv(TR("range", "диапазон"), U_SEC, b);
        }
        const char* ct = UiCostText(selP);
        if (ct[0]) kv(TR("cost", "цена"), U_COST, ct);
        else if (costly) kv(TR("cost", "цена"), U_COST, TR("noticeable (Shift+B measures it)", "заметная (Shift+B измерит)"));
        if (SecKilling(selP) >= 0 && GroupOfParam(selP) > 0 && !UiGroupOn(GroupOfParam(selP))) kv("", U_DIM, TR("the section is off", "раздел выключен"));
    } else if (selGroup >= 0) {
        bool ph = selGroup == 2 + kSecN, dc = selGroup == 1 + kSecN;
        UText(x + pad, cy, UF_UIB, U_MAIN, UiGroupName(selGroup)); cy += 26;
        const char* hint = selGroup == 0 ? TR("the quality preset sets every section's costly settings at once; the language of the menu",
                                              "пресет качества сразу задаёт дорогие настройки всех разделов; язык меню")
                         : L(ph ? kPhHint : dc ? kDcHint : kSec[selGroup - 1].hint);
        cy += 20 * UWrap(x + pad, cy, tw, UF_SMALL, U_SEC, hint, 9, 20) + 6;
        if (selGroup > 0 && selGroup <= kSecN && g_qbCost[selGroup - 1] > -1e8f) {
            UText(x + pad, cy, UF_SMALL, U_DIM, TR("cost", "цена"));
            UText(x + pad + 120, cy, UF_SMALL, U_COST, QbCostText(selGroup - 1));
            cy += 20;
        }
    }
    int h = cy - y + 10;
    if (h < minH) h = minH;
    if (panel) { panel->h = (short)h; if (y + h > g_ul->H) g_ul->H = y + h; if (x + w > g_ul->W) g_ul->W = x + w; }
}

// ---- the settings window (Graphics / Camera / Fine / Views)
static void UiSettings(int maxH)
{
    const int W = 860, PW = 380, X = 0, Y = 0;
    UiCmd* panel = UiAdd(UC_PANEL, X, Y, W, 10);
    if (panel) { panel->c = U_BG; panel->c2 = U_LINE; panel->r = 8; }
    // the title bar
    UFill(X + 1, Y + 1, W - 2, 37, U_HEAD, 7); UFill(X + 1, Y + 20, W - 2, 18, U_HEAD); UFill(X + 1, Y + 38, W - 2, 1, U_LINE);
    int tx = X + 14 + UText(X + 14, Y + 8, UF_TITLE, U_MAIN, "NEWLOOK") + 18;
    UiTabs(tx, Y + 7);
    {
        const char* dv = strstr(NL_VERSION, "dev.");
        const char* st = !g_userOn ? TR("OFF (Y)", "ВЫКЛ (Y)") : g_enabled ? TR("ON (Y)", "ВКЛ (Y)") : TR("ON, all off (Y)", "ВКЛ, всё выкл. (Y)");
        int sw = UiW(UF_UIB, st);
        UText(X + W - 14 - sw, Y + 9, UF_UIB, g_userOn ? U_ON : U_OFF, st);
        UText(X + W - 14 - sw - 12 - UiW(UF_SMALL, dv ? dv : NL_VERSION), Y + 11, UF_SMALL, U_DIM, dv ? dv : NL_VERSION);
    }
    int y0 = Y + 46;
    y0 += UiMessages(X + 14, y0, W - 28);
    if (!g_orderCount) { if (panel) panel->h = (short)(y0 + 20 - Y); return; }
    int selK = g_sel % g_orderCount;
    int selGroup = g_orderGroup[selK], selHead = g_orderHead[selK];
    int selP = selHead ? -1 : g_order[selK];
    // the rail: the tab's groups (views: their groups)
    const int RW = 250, rx = X + 8;
    int ry = y0, railEnd = y0;
    if (g_viewPicker) {
        const char* last = "";
        const char* curG = kViewList[ViewListPos()].group;
        for (int i = 0; i < kViewListCount; ++i) {
            if (!strcmp(last, kViewList[i].group)) continue;
            last = kViewList[i].group;
            bool cur = !strcmp(last, curG);
            if (cur) UFill(rx, ry, RW - 6, 28, U_SELBG, 5);
            UText(rx + 14, ry + (28 - g_ufH[UF_UI]) / 2, UF_UI, cur ? U_SEL : U_SEC, L(last));
            ry += 30;
        }
    } else {
        int gs[40], ng = TabGroups(g_menuTab, gs);
        for (int gi = 0; gi < ng; ++gi) {
            int g = gs[gi];
            bool cur = g == selGroup, on = UiGroupOn(g);
            if (cur) UFill(rx, ry, RW - 6, 28, U_SELBG, 5);
            int ty = ry + (28 - g_ufH[UF_UI]) / 2;
            UText(rx + 10, ty, UF_SYM, cur ? U_SEL : on ? U_ACC : U_DIM, GroupIcon(g));
            UText(rx + 36, ty, UF_UI, cur ? U_SEL : on ? U_SEC : U_DIM, UiFit(UF_UI, UiGroupName(g), RW - 100));
            // (2.2.0-dev.468: no marks by the sections' names: the user; the settings keep theirs)
            if (g == 0) UText(rx, ty + 1, UF_SMALL, U_MAIN, L(kQualNames[(int)(g_p[P_QUALITY].v + 0.5f) < 0 ? 0 : (int)(g_p[P_QUALITY].v + 0.5f) > kQualTop ? kQualTop : (int)(g_p[P_QUALITY].v + 0.5f)]), 2, RW - 18);
            else if (!on) UText(rx, ty + 1, UF_SMALL, U_OFF, TR("off", "выкл"), 2, RW - 18);
            ry += 30;
        }
    }
    railEnd = ry;
    // the rows
    int bx = X + RW + 14, bw = W - RW - 26, by = y0;
    if (g_viewPicker) {
        const char* curG = kViewList[ViewListPos()].group;
        int pos = ViewListPos();
        for (int i = 0; i < kViewListCount; ++i) {
            if (strcmp(kViewList[i].group, curG)) continue;
            bool cur = i == pos;
            if (cur) { UFill(bx, by, bw, 24, U_SELLN, 5); UFill(bx + 1, by + 1, bw - 2, 22, U_SELBG, 4); }
            int ty = by + (24 - g_ufH[UF_SMALL]) / 2;
            UTextF(bx + 10, ty, UF_SMALL, U_DIM, "%2d", kViewList[i].view);
            int vd = kViewList[i].dev;
            if (vd > 0) UText(bx + 34, ty + 2, UF_SYMS, C_NEWDOT, MK_DOT);   // (2.2.0-dev.467: a new view: a red dot)
            UText(bx + 52, ty, UF_SMALL, cur ? U_SEL : U_SEC, UiFit(UF_SMALL, kViews[kViewList[i].view], bw - 64));
            by += 26;
        }
    } else {
        int k0, k1;
        UiGroupSpan(selGroup, k0, k1);
        bool secOn = UiGroupOn(selGroup);
        if (g_menuTab == TAB_MAIN) {
            for (int k = k0; k < k1; ++k) { UiBigRow(bx, by, bw, g_order[k], k == selK, secOn); by += 36; }
            int more = UiSettingsOf(selGroup) - (k1 - k0);
            if (more > 0) {
                by += 4;
                UFill(bx, by, bw, 1, U_LINE);
                UTextF(bx + 10, by + 8, UF_SMALL, U_DIM, TR("%d more settings in the Fine tab (U)", "ещё %d настроек во вкладке «Тонкая» (U)"), more);
                by += 32;
            }
        } else {
            int avail = maxH - y0 - 16, rows = avail / 26 - 3;   // (2.2.0-dev.462: - 3: the main rows taller, the divider, a colour strip)
            if (rows < 6) rows = 6;
            int n = k1 - k0, sr = selK - k0, first = 0, last = n;
            if (n > rows) { first = sr - rows / 2; if (first > n - rows) first = n - rows; if (first < 0) first = 0; last = first + rows; }
            if (first > 0) { UTextF(bx + 28, by + 2, UF_SMALL, U_DIM, TR("%d more above", "ещё %d выше"), first); by += 22; }
            bool wasMain = false;
            for (int r = first; r < last; ++r) {
                int k = k0 + r;
                bool m = UiIsMainRow(k) || (!g_orderHead[k] && UiIsSwitch(g_order[k]));
                if (wasMain && !m) {   // 2.2.0-dev.462: the main settings apart from the rest (dev.465: a line only)
                    UFill(bx + 8, by + 5, bw - 16, 1, U_LINE);
                    by += 12;
                }
                wasMain = m;
                by += UiSmallRow(bx, by, bw, k, k == selK, secOn);
            }
            if (last < n) { UTextF(bx + 28, by + 2, UF_SMALL, U_DIM, TR("%d more below", "ещё %d ниже"), n - last); by += 22; }
        }
    }
    int bodyEnd = by > railEnd ? by : railEnd;
    UFill(X + RW + 4, y0, 1, bodyEnd - y0, U_LINE);
    int h = bodyEnd + 12 - Y;
    if (panel) { panel->h = (short)h; if (h > g_ul->H) g_ul->H = h; }
    UiPreview(X + W + 16, Y, PW, g_viewPicker ? -1 : selP, g_viewPicker ? 0 : selHead, g_viewPicker ? -1 : selGroup, 0);
}

// ---- the world editor's window (under the settings)
static int UiToolWindow(int x, int y, int w)
{
    if (!g_weOn && !g_teOn) return y;
    char ln[8][300]; COLORREF lc[8]; int n = 0;
    auto add = [&](COLORREF c, const char* fmt, ...) {
        if (n >= 8) return;
        va_list ap; va_start(ap, fmt); _vsnprintf(ln[n], 299, fmt, ap); va_end(ap); ln[n][299] = 0; lc[n++] = c;
    };
    if (g_weOn) {
        if (g_weSetN > 1) add(U_MSG, TR("%d selected (moved / turned / scaled / hidden together)", "выбрано %d (двигаются / крутятся / прячутся вместе)"), g_weSetN);
        if (g_weSel) {
            const WeEdit* e = WeFind(g_weSel);
            add(U_MSG, "%s %.2f %.2f %.2f%s%s", g_weSelIsPart ? TR("PIECE at", "ЧАСТЬ в") : TR("OBJECT at", "ОБЪЕКТ в"), g_weSelT[0], g_weSelT[1], g_weSelT[2],
                e && e->hidden ? TR("   hidden", "   скрыт") : "", g_weSelSeen + 2 < g_frame ? TR("   (not drawn now)", "   (сейчас не рисуется)") : "");
            if (e && WeIsMoved(*e)) add(U_SEC, TR("moved %.2f %.2f %.2f m   turned %.0f deg   scale %.2f", "сдвиг %.2f %.2f %.2f м   поворот %.0f°   масштаб %.2f"), e->off[0], e->off[1], e->off[2], e->yaw, e->scale);
        } else add(U_DIM, "%s", TR("nothing selected: the cross on an object, LMB", "ничего не выбрано: крест на объект, ЛКМ"));
        add(U_SEC, TR("world edits: %d (%d hidden, %d moved)%s%s", "правки мира: %d (скрыто %d, сдвинуто %d)%s%s"), g_weN, g_weHidden, g_weMoved,
            g_weApply ? "" : TR("   EDITS OFF (Home)", "   ПРАВКИ ВЫКЛ (Home)"), g_weShowHidden ? TR("   hidden shown (Ins)", "   скрытые показаны (Ins)") : "");
    }
    if (g_teOn) add(U_MSG, "%s", TR("traffic editor open (Ctrl+T closes)", "редактор трафика открыт (Ctrl+T закрыть)"));
    int h = 44 + n * 20;
    UPanel(x, y, w, h);
    UText(x + 14, y + 9, UF_HEAD, U_MAIN, g_weOn ? TR("WORLD EDITOR", "РЕДАКТОР МИРА") : TR("TRAFFIC EDITOR", "РЕДАКТОР ТРАФИКА"));
    UText(x + 14, y + 11, UF_SMALL, U_DIM, TR("F1 keys", "F1 клавиши"), 2, w - 28);
    for (int i = 0; i < n; ++i) UText(x + 14, y + 36 + i * 20, UF_SMALL, lc[i], UiFit(UF_SMALL, ln[i], w - 28));
    return y + h + 12;
}

// ---- the debug window (MenuDebugInfo=1)
static int UiDebugWindow(int x, int y, int w, int maxY)
{
    bool sndOnly = !g_menuDbg && g_p[634].v > 0.5f;   // (2.2.0-dev.362: SoundDebug: the sound's lines alone)
    if (!g_menuDbg && !sndOnly) return y;
    static char pt[2048];
    ProfText(pt, sizeof(pt));
    char ln[24][320]; int n = 0;
    auto add = [&](const char* fmt, ...) {
        if (n >= 24) return;
        va_list ap; va_start(ap, fmt); _vsnprintf(ln[n], 319, fmt, ap); va_end(ap); ln[n][319] = 0; ++n;
    };
    if (sndOnly) {
        if (g_thClipN || g_thTestLast >= 0) { char tb[400]; ThStatus(tb, sizeof(tb)); add("%s", tb); }
        if (g_rnLoaded) { char tb[300]; RnStatus(tb, sizeof(tb)); add("%s", tb); if (g_pbDbg[0]) add("%s", g_pbDbg); } else add("rain sound: not started (no rain yet, or the volume 0)");
        if (g_wxRain >= 0) { char nt[96]; WxNextText(nt, sizeof(nt)); add("weather: %s, rain %.2f, wet ground %.2f%s%s", WxName(g_wxPhase), g_wxRain, g_wxWet, nt[0] ? "; next " : "", nt); }
        int lh = 19, h = 40 + n * lh;
        UPanel(x, y, w, h);
        UText(x + 14, y + 9, UF_HEAD, U_MAIN, TR("SOUND", "ЗВУК"));
        for (int i = 0; i < n; ++i) UText(x + 14, y + 34 + i * lh, UF_SMALL, U_DIM, UiFit(UF_SMALL, ln[i], w - 28));
        return y + h + 12;
    }
    {   // the profile's lines after the first (the FPS: at the bottom)
        char* s = strchr(pt, '\n');
        while (s && *s && n < 8) {
            ++s;
            char* e = strchr(s, '\n');
            int len = e ? (int)(e - s) : (int)strlen(s);
            if (len > 0) { if (len > 318) len = 318; memcpy(ln[n], s, len); ln[n][len] = 0; ++n; }
            s = e;
        }
    }
    for (int q = 0; q < 3; ++q) if (g_qbSummary[q][0] && g_qbPhase < 0) add("%s", g_qbSummary[q]);
    add("lamps: %d found, %d in map, %d lit now (car lights %d, %d hidden, %d out of view; near band %d%s)   templates %d, auto %d / %d   zones %d", g_lampCount, g_mapCount, g_lampUse,
        g_carLit, g_carHid, g_carOut, g_nearBandN, g_midOff ? ", middle band off" : "", g_tplCount, g_autoAdded, g_autoTied, g_zoneCount);
    if (g_benchMod.valid) add("bench: the whole mod %+.2f ms of GPU frame (%.2f -> %.2f ms)", g_benchMod.on - g_benchMod.off, g_benchMod.off, g_benchMod.on);
    add("lamp shadow maps: %u faces drawn, %u objects drawn last frame (of %u)", g_lsFacesMade, g_lsLastDraws, g_lsLastIdx);
    if ((g_p[625].v > 0 && g_p[208].v > 0.5f) || g_thTestLast >= 0) { char tb[400]; ThStatus(tb, sizeof(tb)); add("%s", tb); }
    if (g_rnLoaded) { char tb[300]; RnStatus(tb, sizeof(tb)); add("%s", tb); }   // 2.2.0-dev.360   // 2.2.0-dev.354 (thunder.inc)
    if (g_wxRain >= 0) add("weather: rain %.2f (to %.2f), clouds %.2f (to %.2f), wet ground %.2f, puddles %.2f", g_wxRain, g_wxRainTo, g_wxCloud, g_wxCloudTo, g_wxWet, g_wxPuddle);
    add("hitches (over 50 ms) since the last log line: %u (%u with our effects off), the worst %.0f ms (%.0f the game's own)", g_htHitches, g_htHitchesOff, g_htWorst, g_htWorstRest);
    if (!g_sunCount && g_lastReject[0]) add("skipped: %s", g_lastReject);
    int lh = 19, h = 40 + n * lh;
    if (y + h > maxY) { n = (maxY - y - 40) / lh; if (n <= 0) return y; h = 40 + n * lh; }
    UPanel(x, y, w, h);
    UText(x + 14, y + 9, UF_HEAD, U_MAIN, TR("DEBUG", "ОТЛАДКА"));
    UText(x + 14, y + 11, UF_SMALL, U_DIM, "MenuDebugInfo=1", 2, w - 28);
    for (int i = 0; i < n; ++i) UText(x + 14, y + 34 + i * lh, UF_SMALL, U_DIM, UiFit(UF_SMALL, ln[i], w - 28));
    return y + h + 12;
}

// ---- the lamp window (the lamp editor, view 24)
static void UiLampValue(const MapLamp& L, int q, char* v)
{
    if (q == 0) sprintf(v, "%s", L.group < 0 ? TR("custom", "своя") : g_presets[L.group].name);
    else if (q == 1) sprintf(v, "%.0f", g_selHue);
    else if (q == 2) sprintf(v, "%.2f", g_selSat);
    else if (q == 3) sprintf(v, "%.2f", g_selPow);
    else if (q == 5) { if (L.cone > 0) sprintf(v, "%.0f", L.cone); else sprintf(v, "%s", TR("0 (all round)", "0 (во все стороны)")); }
    else if (q == 6) sprintf(v, "%.0f", L.aimYaw);
    else if (q == 7) sprintf(v, "%.0f", L.aimPitch);
    else if (q == 8) sprintf(v, "%.2f", L.width);
    else if (q == 9) sprintf(v, "%.2f", L.height);
    else if (q == 10) { if (!L.glowSet) sprintf(v, "1.0"); else if (L.glow <= 0) sprintf(v, "0"); else sprintf(v, "%.1f", L.glow); }
    else if (q == 11) { if (L.glowSet && L.glowR > 0) sprintf(v, "%.1f m", L.glowR); else sprintf(v, "%s", TR("lamps' radius", "радиус ламп")); }
    else if (q == 12) sprintf(v, "%.1f", L.beam);
    else if (q == 13) sprintf(v, "%.1f", L.halo);
    else if (q == 14) { if (L.fit > 0) sprintf(v, "%.2f", L.fit); else sprintf(v, "%.2f (%s)", g_p[464].v, TR("default", "общая")); }
    else if (q == 15) {
        bool g = L.group >= 0 && L.group < g_presetCount;
        if (L.prio >= 0) sprintf(v, "%d", L.prio); else sprintf(v, "%d", g ? (int)(g_presets[L.group].prio + 0.5f) : 2);
    } else if (q == 16) {   // 2.2.0-dev.431: the group's light radius
        bool g = L.group >= 0 && L.group < g_presetCount;
        if (L.rad > 0) sprintf(v, "%.0f (%s)", L.rad, TR("this lamp", "своя"));   // (2.2.0-dev.447)
        else if (g && g_presets[L.group].radius > 0) sprintf(v, "%.0f", g_presets[L.group].radius);
        else sprintf(v, "%.0f (%s)", g_p[P_LAMP_RADIUS].v, TR("Lamps'", "общий"));
    } else if (q == 17) {   // 2.2.0-dev.365
        bool br = LampShownBreakable(L);
        sprintf(v, "%s", br ? (L.breakable == 1 ? TR("yes", "да") : TR("yes (tied)", "да (привязана)")) : L.breakable == 2 ? TR("no (never out)", "нет (не гаснет)") : TR("no", "нет"));
    } else if (q == 18) {
        bool ga = L.group >= 0 && L.group < g_presetCount && g_presets[L.group].on > 1.5f;
        sprintf(v, "%s", ga ? TR("yes (group)", "да (группа)") : L.always ? TR("yes (this lamp)", "да (эта лампа)") : TR("no (at night)", "нет (ночью)"));
    } else if (q == 20) {   // 2.2.0-dev.450: blinking
        sprintf(v, "%s", L.blink ? TR("ON", "ВКЛ") : TR("off", "выкл"));
    } else if (q >= 21 && q <= 25) {
        float t = q == 21 ? L.bOn : q == 22 ? L.bOff : q == 23 ? L.bIn : q == 24 ? L.bOut : L.bPh;
        if (!L.blink) sprintf(v, "-"); else sprintf(v, "%g", t);
    } else if (q == 19) {   // 2.2.0-dev.413
        if (L.spill > 0) sprintf(v, "%g %%", L.spill);   // (2.2.0-dev.447: fractions) else sprintf(v, "%s", TR("0 (only the cone)", "0 (только конус)"));
    } else if (L.channel) sprintf(v, "%d", L.channel);
    else sprintf(v, "0 (%s)", TR("all zones", "все зоны"));
}
static const char* UiLampProp(int q)
{
    static const char* ru[26] = { "группа", "оттенок", "насыщенность", "яркость", "канал зон", "конус, °", "поворот", "наклон", "ширина, м",
                                  "высота, м", "свечение", "радиус свечения", "свечение: конус", "свечение: ореол", "подгонка тени, м", "приоритет", "радиус света, м",
                                  "сбивается", "горит всегда", "вне конуса, %",
                                  "моргание", "горит, с", "не горит, с", "разгорание, с", "затухание, с", "сдвиг, с" };   // (2.2.0-dev.450)   // (2.2.0-dev.365; dev.413: + outside the cone)
    return Ru() ? ru[q] : kLampProps[q];
}
// the old text lines (g_ml: the group / template lists) as mono text in the window
static int UiFromML(int x, int y, int w)
{
    int cell = UiW(UF_MONO, "0");
    for (int i = 0; i < g_mlN; ++i) {
        const MLine& L = g_ml[i];
        if (L.hl) UFill(x - 4, y, w + 8, 20, U_SELBG, 4);
        int cx = x;
        for (int k = 0; k < L.n; ++k) {
            const MSeg& S = L.s[k];
            int f = S.f == 1 ? UF_MONOB : S.f >= 2 ? UF_SYMS : UF_MONO;
            COLORREF c = S.c == C_SEL ? U_SEL : S.c == C_ITEM ? U_SEC : S.c == C_DIM ? U_DIM : S.c == C_GROUP ? U_ACC : S.c == C_HINT ? U_DIM : S.c;
            int tw = UText(cx, y + 1, f, c, S.t);
            if (S.f == 3) tw = cell;
            else if (S.f == 2) tw = (tw + cell - 1) / cell * cell;
            cx += tw;
        }
        y += 20;
    }
    return y;
}
static void UiLampWindow()
{
    int W = 430;
    bool lists = g_tlOpen || g_gpOpen;
    bool lamp = g_lampSel >= 0 && g_lampSel < g_mapCount, zone = !lamp && g_zoneSel >= 0 && g_zoneSel < g_zoneCount;
    if (lists) W = 880;
    if (g_bsOpen) W = 600;   // (2.2.0-dev.409: lamps by sample)
    UiCmd* panel = UiAdd(UC_PANEL, 0, 0, W, 10);
    if (panel) { panel->c = U_BG; panel->c2 = U_LINE; panel->r = 8; }
    UFill(1, 1, W - 2, 33, U_HEAD, 7); UFill(1, 18, W - 2, 16, U_HEAD); UFill(1, 34, W - 2, 1, U_LINE);
    int hx = 14;
    float lcol[3] = { 0.6f, 0.6f, 0.6f };
    if (lamp) LampColour(g_map[g_lampSel], lcol);
    hx += UText(hx, 8, UF_SYM, lamp ? Swatch(lcol) : U_ACC, lamp ? "\xE2\x97\x8F" : "\xE2\x9C\xA6") + 8;
    if (g_bsOpen) hx += UText(hx, 8, UF_HEAD, U_MAIN, TR("LAMPS BY SAMPLE", "РАССТАНОВКА ПО ОБРАЗЦУ"));   // (2.2.0-dev.409)
    else if (lamp) hx += UTextF(hx, 8, UF_HEAD, U_MAIN, TR("LAMP %d", "ЛАМПА %d"), g_lampSel + 1);
    else if (zone) hx += UTextF(hx, 8, UF_HEAD, U_MAIN, TR("ZONE %d", "ЗОНА %d"), g_zoneSel + 1);
    else hx += UText(hx, 8, UF_HEAD, U_MAIN, TR("LAMPS", "ЛАМПЫ"));
    if (lamp && MultiCount() > 1) UTextF(hx + 10, 9, UF_SMALL, U_CHG, TR("+ %d selected", "+ ещё %d"), MultiCount() - 1);
    UText(14, 10, UF_SMALL, U_DIM, TR("F3 / Esc exit", "F3 / Esc выйти"), 2, W - 28);
    int y = 44;
    if (g_bsOpen) {   // 2.2.0-dev.409: lamps by sample (lampplace.inc)
        if (lamp) { UTextF(14, y, UF_SMALL, U_DIM, TR("selected: lamp %d%s", "выбрана лампа %d%s"), g_lampSel + 1, MultiCount() > 1 ? TR(" + more", " и другие") : ""); y += 22; }
        LpWindowDraw(W, y);
    } else if (lists) {
        g_mlN = 0; g_mcol = 0;
        if (g_tlOpen) TplListDraw(lamp ? &g_map[g_lampSel] : 0);
        else if (lamp) GroupListDraw(g_map[g_lampSel]);
        y = UiFromML(14, y, W - 28) + 6;
    } else if (lamp) {
        const MapLamp& L = g_map[g_lampSel];
        static const int secOf[26] = { 0, 1, 1, 1, 5, 2, 3, 3, 2, 2, 4, 4, 4, 4, 6, 6, 1, 0, 0, 2, 7, 7, 7, 7, 7, 7 };   // (2.2.0-dev.450: 7 blinking)   // (2.2.0-dev.431: 16 the radius, by the colour)   // (2.2.0-dev.365: + breakable, always on; dev.413: + outside the cone)
        static const unsigned qb[26] = { 0, 0, 0, 0, 16, 1, 0, 0, 2, 2, 4, 4, 8, 8, 32, 0, 0, 64, 0, 128, 256, 256, 256, 256, 256, 0 };   // (2.2.0-dev.451: blinking: the group's)
        static const char* secRu[] = { "группа", "цвет", "форма", "направление", "свечение", "зона", "тень", "моргание" };
        static const char* secEn[] = { "group", "colour", "shape", "aim", "glow", "zone", "shadow", "blinking" };
        int selSec = secOf[g_lampProp >= 0 && g_lampProp < kLampPropN ? g_lampProp : 0];
        bool inG = L.group >= 0 && L.group < g_presetCount;
        for (int oi = 0; oi < kLampPropN; ) {
            int q = kLampOrder[oi], s = secOf[q];
            int e = oi;
            while (e < kLampPropN && secOf[kLampOrder[e]] == s) ++e;
            bool open = s <= 1 || s == selSec;
            if (!open) {   // a closed part: one row (I/O into it opens it)
                UText(16, y + 3, UF_SYMS, U_DIM, "\xE2\x96\xB8");
                UTextF(34, y + 2, UF_SMALL, U_DIM, "%s (%d)", Ru() ? secRu[s] : secEn[s], e - oi);
                y += 22; oi = e; continue;
            }
            if (s > 1) { UText(16, y + 3, UF_SYMS, U_ACC, "\xE2\x96\xBE"); UText(34, y + 2, UF_SMALL, U_ACC, Ru() ? secRu[s] : secEn[s]); y += 22; }
            for (; oi < e; ++oi) {
                q = kLampOrder[oi];
                bool sel = q == g_lampProp;
                bool shared = inG && (q >= 1 && q <= 3 ? true : q == 15 ? L.prio < 0 : q == 16 ? L.rad <= 0 : q == 18 ? !L.always || g_presets[L.group].on > 1.5f : (g_presets[L.group].set & qb[q]) != 0);
                if (sel) { UFill(8, y, W - 16, 24, U_SELLN, 5); UFill(9, y + 1, W - 18, 22, U_SELBG, 4); }
                int ty = y + (24 - g_ufH[UF_MONO]) / 2;
                UText(20, ty, UF_MONO, sel ? U_SEL : U_SEC, UiLampProp(q));
                char v[128];
                UiLampValue(L, q, v);
                int vr = W - 40, vx = 200;
                if (q == 0 && inG) {
                    float gc[3]; ColourOf(g_presets[L.group].hue, g_presets[L.group].sat, 1, gc);
                    int tw = UiW(UF_MONOB, v);
                    UText(vr - tw - 22, ty + 1, UF_SYMS, Swatch(gc), "\xE2\x97\x8F");
                    UText(vx, ty, UF_MONOB, sel ? U_SEL : U_MAIN, UiFit(UF_MONOB, v, vr - vx), 2, vr - vx);
                } else {
                    if (q == 1) UText(vr - UiW(UF_MONO, v) - 22, ty + 1, UF_SYMS, Swatch(lcol), "\xE2\x97\x8F");
                    UText(vx, ty, UF_MONO, sel ? U_SEL : shared ? U_ACC : U_MAIN, UiFit(UF_MONO, v, vr - vx), 2, vr - vx);
                }
                if (shared) UText(W - 32, ty + 1, UF_SYMS, U_ACC, "\xE2\x97\x86");
                y += 25;
            }
        }
        y += 4;
        UFill(12, y, W - 24, 1, U_LINE);
        y += 8;
        char b[200];
        if (inG) { sprintf(b, TR("group: %d lamps%s", "в группе %d ламп%s"), L.group < kMaxGroups ? g_groupLamps[L.group] : 0, g_presets[L.group].on < 0.5f ? TR(" (OFF)", " (ВЫКЛ)") : g_presets[L.group].on > 1.5f ? TR(" (always on)", " (горит всегда)") : ""); UText(14, y, UF_SMALL, U_DIM, b); y += 20; }
        if (L.hasObj) {
            static const char* stE[] = { "-", "looking for it", "found, standing", "KNOCKED DOWN", "knocked down, gone" };
            static const char* stR[] = { "-", "ищется в памяти игры", "найден, стоит", "СБИТ", "сбит, исчез" };
            int st = L.propState >= 0 && L.propState <= 4 ? L.propState : 0;
            sprintf(b, "%s: %s", TR("post", "столб"), Ru() ? stR[st] : stE[st]);
            UText(14, y, UF_SMALL, st == 3 ? U_SEL : U_DIM, b); y += 20;
        } else { UText(14, y, UF_SMALL, U_DIM, TR("not tied to an object (Shift+N)", "не привязана к объекту (Shift+N)")); y += 20; }
        if (L.tpl >= 0 && L.tpl < g_tplCount) { sprintf(b, "%s: %s (%d)", TR("template", "шаблон"), g_tpl[L.tpl].name, TplLampCount(L.tpl)); UText(14, y, UF_SMALL, U_DIM, UiFit(UF_SMALL, b, W - 28)); y += 20; }
        // (2.2.0-dev.365: breakable / always on: rows above now, K/L)
        LsProbe();   // 2.2.0-dev.381: its map toward the cross
        if (g_lsProbeTxt[0]) { y += 20 * UWrap(14, y, W - 28, UF_SMALL, strstr(g_lsProbeTxt, "BLOCKED") ? U_SEL : U_DIM, g_lsProbeTxt, 2, 20); }
        if (g_p[500].v > 0.5f) {
            const char* zt = OrphanExempt(L) ? TR("zone check: off for it", "проверка зон: не для неё") : L.orphan ? TR("zone check: OUT (nothing of the game's round it)", "проверка зон: ПОГАШЕНА (вокруг пусто)")
                           : L.probeSeen ? TR("zone check: kept lit", "проверка зон: горит") : TR("zone check: looking", "проверка зон: смотрит");
            UText(14, y, UF_SMALL, L.orphan ? U_SEL : U_DIM, zt); y += 20;
        }
        if (L.glHits >= 20 && GlCanKnock(L)) {
            UText(14, y, UF_SMALL, L.glKnock > 0.5f ? U_SEL : U_DIM, L.glKnock > 0.5f ? TR("the game's lamp here: GONE (ours is out)", "лампа игры здесь: СБИТА (наша погашена)")
                                                                     : g_frame - L.glSeen <= 3 ? TR("the game's lamp here: drawn", "лампа игры здесь: рисуется") : TR("the game's lamp here: not drawn now", "лампа игры здесь: сейчас не рисуется"));
            y += 20;
        }
    } else if (zone) {
        const Zone& Z = g_zone[g_zoneSel];
        static const char* zr[] = { "ширина (половина), м", "высота (половина), м", "длина (половина), м", "поворот, °", "мягкий край, м", "гасит лампы канала" };
        float v[5] = { Z.h[0], Z.h[1], Z.h[2], Z.yaw, Z.soft };
        for (int q = 0; q < 6; ++q) {
            bool sel = q == g_zoneProp;
            if (sel) { UFill(8, y, W - 16, 24, U_SELLN, 5); UFill(9, y + 1, W - 18, 22, U_SELBG, 4); }
            int ty = y + (24 - g_ufH[UF_MONO]) / 2;
            UText(20, ty, UF_MONO, sel ? U_SEL : U_SEC, Ru() ? zr[q] : kZoneProps[q]);
            char b[64];
            if (q < 5) sprintf(b, "%.1f", v[q]); else if (Z.channel) sprintf(b, "%d", Z.channel); else sprintf(b, "%s", TR("all", "все"));
            UText(200, ty, UF_MONO, sel ? U_SEL : U_MAIN, b, 2, W - 240);
            y += 25;
        }
        UText(14, y + 2, UF_SMALL, U_DIM, TR("light from outside does not get in", "свет снаружи не проходит внутрь")); y += 24;
    } else {
        UText(14, y, UF_SMALL, U_SEC, TR("nothing selected: the red cross on a lamp dot or a zone, LMB", "ничего не выбрано: красный крест на точку лампы или зону, ЛКМ"));
        y += 22;
    }
    // what is in the cross, the object tools, the last message
    {
        char b[200];
        sprintf(b, "%s %s%s%s", TR("in the cross:", "в прицеле:"), g_tgtDel >= 0 ? TR("map lamp  ", "лампа карты  ") : "", g_tgtAdd >= 0 ? TR("found lamp", "найденная лампа") : "",
                g_tgtDel < 0 && g_tgtAdd < 0 ? (g_aim[3] > 0.5f ? TR("a surface", "поверхность") : TR("nothing", "ничего")) : "");
        UText(14, y, UF_SMALL, U_DIM, b); y += 20;
        if (g_obConnect || strcmp(g_obStatus, "off")) {
            sprintf(b, "%s%s", g_obConnect ? TR("CONNECT: click the object | ", "ПРИВЯЗКА: ЛКМ по объекту | ") : "", g_obStatus);
            UText(14, y, UF_SMALL, g_obConnect ? U_SEL : U_DIM, UiFit(UF_SMALL, b, W - 28)); y += 20;
            if (g_obConnect && g_obHoverText[0]) { UText(14, y, UF_SMALL, U_DIM, UiFit(UF_SMALL, g_obHoverText, W - 28)); y += 20; }
        }
        if (g_lampMsg[0]) y += 20 * UWrap(14, y, W - 28, UF_SMALL, U_MSG, g_lampMsg, 2, 20);
    }
    // the groups nearby (60 m)
    {
        int cnt[kMaxGroups + 1] = {}, any = 0;
        for (int k = 0; k < g_mapCount; ++k) {
            if (!g_camKnown || Dist2(g_map[k].p, g_cam[3]) > 60.0f * 60.0f) continue;
            int g = g_map[k].group;
            ++cnt[g >= 0 && g < kMaxGroups ? g : kMaxGroups]; ++any;
        }
        y += 4;
        UFill(1, y, W - 2, 1, U_LINE);
        y += 6;
        int x = 14 + UText(14, y, UF_SMALL, U_DIM, TR("nearby: ", "рядом: "));
        int shown = 0;
        for (int pass = 0; pass < 6 && any; ++pass) {
            int best = -1;
            for (int g = 0; g <= kMaxGroups; ++g) if (cnt[g] > 0 && (best < 0 || cnt[g] > cnt[best])) best = g;
            if (best < 0) break;
            float gc[3] = { 0.6f, 0.6f, 0.6f };
            if (best < kMaxGroups && best < g_presetCount) ColourOf(g_presets[best].hue, g_presets[best].sat, 1, gc);
            char nm[64];
            _snprintf(nm, 63, " %s %d  ", best < kMaxGroups && best < g_presetCount ? g_presets[best].name : TR("custom", "свои"), cnt[best]); nm[63] = 0;
            int need = UiW(UF_SYMS, "\xE2\x97\x8F") + UiW(UF_SMALL, nm);
            if (x + need > W - 14) { y += 20; x = 14; }
            x += UText(x, y + 1, UF_SYMS, Swatch(gc), "\xE2\x97\x8F");
            bool own = lamp && g_map[g_lampSel].group == (best < kMaxGroups ? best : -1);
            x += UText(x, y, UF_SMALL, own ? U_SEL : U_SEC, nm);
            cnt[best] = 0; ++shown;
        }
        if (!shown) UText(x, y, UF_SMALL, U_DIM, g_camKnown ? TR("no map lamps", "ламп карты нет") : TR("(the camera not known yet)", "(камера ещё не известна)"));
        y += 20;
        if (lamp && !lists) { UText(14, y, UF_SYMS, U_ACC, "\xE2\x97\x86"); UText(32, y, UF_SMALL, U_DIM, TR("= the group's value (K/L: all its lamps)", "= значение группы (K/L: все её лампы)")); y += 20; }
    }
    int h = y + 8;
    if (panel) { panel->h = (short)h; if (h > g_ul->H) g_ul->H = h; }
}

// ---- the bottom: the keys panel (F1) and the one line under it
struct UiKeyRow { const char* k; const char* en; const char* ru; };
static int UiKeyColumn(int x, int y, int w, const char* title, const UiKeyRow* r, int n)
{
    UText(x, y, UF_HEAD, U_ACC, title);
    y += 26;
    for (int i = 0; i < n; ++i) {
        int kx = x;
        char kb[64];
        strncpy(kb, r[i].k, 63); kb[63] = 0;
        for (char* t = strtok(kb, "|"); t; t = strtok(0, "|")) kx += UKey(kx, y, t) + 4;
        UText(kx + 6, y + 1, UF_SMALL, U_SEC, UiFit(UF_SMALL, Ru() ? r[i].ru : r[i].en, x + w - kx - 12));
        y += 24;
    }
    return y;
}
static void UiBottom(int W)
{
    bool lamps = g_viewR == 24;
    int y = 0;
    if (g_keysHelp) {
        static const UiKeyRow menu[] = {
            { "P", "menu on / off", "меню вкл/выкл" }, { "Y", "the mod on / off", "мод вкл/выкл" }, { "U", "next tab", "следующая вкладка" },
            { "I|O", "setting", "пункт" }, { "K|L", "value (a heading: open / close)", "значение (заголовок: открыть)" }, { "Shift+I|Shift+O", "section", "раздел" },
            { "J", "default", "по умолчанию" }, { "H", "save", "сохранить" }, { "Shift+P", "reload the ini and shaders", "перечитать ini и шейдеры" } };
        static const UiKeyRow tools[] = {
            { "F3", "lamp editor", "редактор ламп" }, { "Ctrl+J", "world editor", "редактор мира" }, { "Ctrl+T", "traffic editor", "редактор трафика" },
            { "Ctrl+B", "quick bench (2-3 min)", "быстрый тест (2-3 мин)" }, { "Ctrl+Shift+B", "pass profile (3 min)", "профиль проходов (3 мин)" },
            { "Shift+B", "bench the setting", "тест пункта" }, { "B", "stop the bench", "остановить тест" }, { "Shift+U", "capture", "снимок кадра" }, { "Ctrl+Shift+W", "next weather", "следующая погода" }, { "F1", "these keys", "эти клавиши" } };
        static const UiKeyRow edit[] = {
            { "LMB", "select, drag handles", "выбрать, тащить" }, { "Ctrl+LMB", "add to the selection", "добавить к выбору" }, { "MMB", "new lamp", "новая лампа" },
            { "Del", "delete", "удалить" }, { "I|O", "property", "свойство" }, { "K|L", "value", "значение" }, { "Ctrl+K|Ctrl+L", "this lamp only", "только эта лампа" },
            { "Ctrl+Z|Ctrl+Y", "undo / redo", "отмена / повтор" }, { "Ctrl+C|Ctrl+V", "copy / paste (+Shift: 30 m)", "копия / вставка (+Shift: 30 м)" } };
        static const UiKeyRow groups[] = {
            { "Ctrl+G", "group list", "список групп" }, { "Ctrl+A", "the group's lamps", "все лампы группы" }, { "Ctrl+R", "rename", "переименовать" },
            { "Ctrl+B", "breakable", "сбивается" }, { "Ctrl+E", "always on (group)", "горит всегда (группа)" }, { "Ctrl+Shift+E", "always on (lamp)", "горит всегда (лампа)" },
            { "Shift+N", "tie to an object", "привязать к объекту" }, { "Shift+H", "template (post / Ctrl+J object)", "шаблон (столб / Ctrl+J объект)" },
            { "Ctrl+H", "templates", "шаблоны" }, { "Shift+B", "zone", "зона" }, { "Shift+T", "shadows", "тени" } };
        static const UiKeyRow world[] = {
            { "LMB", "object / arrows / ring", "объект / стрелки / кольцо" }, { "MMB", "one piece", "одна часть" }, { "Ctrl+LMB", "add / remove", "добавить / убрать" },
            { "Del", "hide / show", "скрыть / показать" }, { "Ctrl+D", "copy", "копия" }, { "+|-", "scale", "масштаб" }, { "[|]", "turn 15° (Shift: 1°)", "поворот 15° (Shift: 1°)" },
            { ",|.", "baked light -/+25%", "запечённый свет -/+25%" }, { "Backspace", "reset", "сбросить" }, { "Ins|Home", "hidden shown / edits on", "скрытые / правки вкл" },
            { "Ctrl+Z|Ctrl+Y", "undo / redo", "отмена / повтор" }, { "Ctrl+J", "close", "закрыть" } };
        int rows = 12;
        int hk = 46 + 26 + rows * 24;
        UPanel(0, 0, W, hk);
        UText(14, 9, UF_HEAD, U_MAIN, TR("KEYS", "КЛАВИШИ"));
        UText(14, 11, UF_SMALL, U_DIM, TR("for the current mode   F1 closes", "для текущего режима   F1 закрыть"), 2, W - 28);
        UFill(1, 34, W - 2, 1, U_LINE);
        int cw = (W - 28) / 3, cy = 44;
        if (lamps) {
            UiKeyColumn(14, cy, cw, TR("LAMP EDITOR", "РЕДАКТОР ЛАМП"), edit, sizeof(edit) / sizeof(edit[0]));
            UiKeyColumn(14 + cw, cy, cw, TR("GROUPS & TEMPLATES", "ГРУППЫ И ШАБЛОНЫ"), groups, sizeof(groups) / sizeof(groups[0]));
            UiKeyColumn(14 + 2 * cw, cy, cw, TR("MENU", "МЕНЮ"), menu, 6);
        } else {
            UiKeyColumn(14, cy, cw, TR("MENU", "МЕНЮ"), menu, sizeof(menu) / sizeof(menu[0]));
            if (g_weOn) UiKeyColumn(14 + cw, cy, cw, TR("WORLD EDITOR", "РЕДАКТОР МИРА"), world, sizeof(world) / sizeof(world[0]));
            else UiKeyColumn(14 + cw, cy, cw, TR("TOOLS & BENCH", "ИНСТРУМЕНТЫ И ТЕСТЫ"), tools, sizeof(tools) / sizeof(tools[0]));
            UiKeyColumn(14 + 2 * cw, cy, cw, TR("LAMP EDITOR (F3)", "РЕДАКТОР ЛАМП (F3)"), edit, 6);
        }
        y = hk + 10;
    }
    // the line
    UPanel(0, y, W, 30, U_FOOT, 6);
    int x = 12;
    x += UKey(x, y + 5, "F1") + 6;
    x += UText(x, y + 6, UF_SMALL, U_SEC, TR("keys", "клавиши")) + 22;
    const char* hint = lamps ? TR("LMB select · MMB add · Del delete · I/O K/L property · F3 / Esc exit", "ЛКМ выбрать · СКМ добавить · Del удалить · I/O K/L свойство · F3 / Esc выход")
                     : g_viewPicker ? TR("I/O view · U next tab · P hide", "I/O вид · U вкладка · P скрыть")
                     : TR("I/O setting · K/L value · Shift+I/O section · U tab · F3 lamps", "I/O пункт · K/L значение · Shift+I/O раздел · U вкладка · F3 лампы");
    char pt[2048];
    ProfText(pt, sizeof(pt));
    char* nl = strchr(pt, '\n');
    if (nl) *nl = 0;
    int pw = UiW(UF_SMALL, pt);
    UText(x, y + 6, UF_SMALL, U_DIM, UiFit(UF_SMALL, hint, W - x - pw - 40));
    UText(0, y + 6, UF_SMALL, U_SEC, pt, 2, W - 12);
}

// ---- once a text update: both lists made, drawn where they changed
static bool UiBuildMain();
static void UiBuildBottom();
static void UiUpdate(ID3D11DeviceContext* ctx)
{
    UiFonts();
    static bool first = true;
    if (first) {   // the windows start in the Graphics tab
        first = false;
        if (g_menuTab == TAB_SET) MenuTabSet(TAB_MAIN);
        Log("menu: windows (MenuStyle=1); previews from %sNewLook_preview\\<ini key>[_<value>].png", g_dir);
    }
    MenuSeenNote();
    bool lamps = UiBuildMain();
    {
        static unsigned last; static bool had;
        unsigned h = UiHash(g_ulMain) ^ (lamps ? 0x9e3779b9u : 0);
        if (!had || h != last || g_textNew) { had = true; last = h; g_textNew = false; UiRender(ctx, g_ulMain, g_textTex, kTextW, kTextH); }
    }
    if (!g_uiBotTex) {
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = kUiBotTW; d.Height = kUiBotTH; d.MipLevels = 1; d.ArraySize = 1;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DYNAMIC; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_uiBotTex))) return;
        g_dev->CreateShaderResourceView(g_uiBotTex, 0, &g_uiBotSrv);
    }
    UiBuildBottom();
    {
        static unsigned last; static bool had;
        unsigned h = UiHash(g_ulBot);
        if (!had || h != last) { had = true; last = h; UiRender(ctx, g_ulBot, g_uiBotTex, kUiBotTW, kUiBotTH); }
    }
    g_ul = &g_ulMain;
}
static bool UiBuildMain()
{
    int maxH = kTextH;
    if (g_bbH && (int)g_bbH - 24 - 60 < maxH) maxH = (int)g_bbH - 24 - 60;
    if (maxH < 400) maxH = 400;
    UiBegin(g_ulMain);
    bool lamps = g_viewR == 24;
    if (lamps) { UiLampWindow(); g_uiMainRight = true; }
    else {
        UiSettings(maxH);
        g_uiMainRight = false;
        int y = g_ulMain.H + 12;
        y = UiToolWindow(0, y, 1256);
        UiDebugWindow(0, y, 1256, maxH);
    }
    g_uiMainW = g_ulMain.W;
    return lamps;
}
static void UiBuildBottom()
{
    int bw = g_bbW ? (int)g_bbW - 48 : kUiBotTW;
    if (bw > kUiBotTW) bw = kUiBotTW;
    if (bw < 600) bw = 600;
    UiBegin(g_ulBot);
    UiBottom(bw);
    g_uiBotW = g_ulBot.W; g_uiBotH = g_ulBot.H;
}

// ---- DrawOverlay's part: where the main texture goes; the bottom one drawn
static void UiCb(ID3D11DeviceContext* ctx, const float* rect)
{
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ctx->Map(g_cbText, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, rect, 16); ctx->Unmap(g_cbText, 0); }
}
static void UiMainRect(UINT bw, UINT bh, float* rect)
{
    float x = g_uiMainRight ? (float)bw - 24 - g_uiMainW : 24.0f;
    if (x < 0) x = 0;
    rect[0] = -1.0f + x * 2 / bw; rect[1] = 1.0f - 24.0f * 2 / bh; rect[2] = kTextW * 2.0f / bw; rect[3] = kTextH * 2.0f / bh;
}
static void UiDrawBottom(ID3D11DeviceContext* ctx, UINT bw, UINT bh)
{
    if (!g_uiBotSrv || !g_uiBotH) return;
    float x = ((float)bw - g_uiBotW) * 0.5f, y = (float)bh - 12 - g_uiBotH;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    float rect[4] = { -1.0f + x * 2 / bw, 1.0f - y * 2 / bh, kUiBotTW * 2.0f / bw, kUiBotTH * 2.0f / bh };
    UiCb(ctx, rect);
    ctx->PSSetShaderResources(0, 1, &g_uiBotSrv);
    oDraw(ctx, 4, 0);
    ctx->PSSetShaderResources(0, 1, &g_textSrv);
}

// ---- a test without the game: the windows drawn over a grey picture into a .bmp (2560 x 1440). tab: TAB_*, keys: the F1
// panel, lamp: >= 0 that map lamp selected in the lamp editor
extern "C" __declspec(dllexport) int __cdecl NewLook_MenuSnapshot(const char* path, int tab, int keys, int lamp, int sel, int ru)
{
    g_p[P_LANG].v = ru ? 1.0f : 0.0f;
    const int SW = 2560, SH = 1440;
    g_bbW = SW; g_bbH = SH;
    g_keysHelp = keys != 0;
    if (lamp >= 0) { g_view = 24; g_lampSel = lamp < g_mapCount ? lamp : -1; if (g_lampSel >= 0) SelLoad(); MenuTabSet(TAB_LAMPS); }
    else { g_view = 0; g_lampSel = -1; MenuTabSet(tab); }
    g_viewPicker = g_menuTab == TAB_VIEWS;
    for (int k = 0; k < g_orderCount; ++k) if (g_order[k] == sel && !g_orderHead[k]) { g_sel = k; break; }
    UiBuildMain(); UiBuildBottom();
    unsigned* scr = (unsigned*)malloc((size_t)SW * SH * 4);
    unsigned* a = (unsigned*)malloc((size_t)kTextW * kTextH * 4);
    unsigned* b = (unsigned*)malloc((size_t)kUiBotTW * kUiBotTH * 4);
    if (!scr || !a || !b) return 0;
    for (int y = 0; y < SH; ++y) for (int x = 0; x < SW; ++x) {   // a dull street-like gradient
        int v = 70 + (int)(60.0f * (1 - (float)y / SH)) + (int)(20.0f * x / SW);
        scr[y * SW + x] = (unsigned)((v * 3 / 4) << 16 | (v * 4 / 5) << 8 | v);
    }
    UiRaster(g_ulMain, kTextW, kTextH, a);
    UiRaster(g_ulBot, kUiBotTW, kUiBotTH, b);
    auto put = [&](const unsigned* src, int tw, int th, int ox, int oy) {
        for (int y = 0; y < th; ++y) for (int x = 0; x < tw; ++x) {
            int sx = ox + x, sy = oy + y;
            if (sx < 0 || sy < 0 || sx >= SW || sy >= SH) continue;
            unsigned s = src[y * tw + x], al = s >> 24;
            if (al) scr[sy * SW + sx] = UiMix(s & 0xFFFFFF, scr[sy * SW + sx], al / 255.0f);
        }
    };
    int mx = g_uiMainRight ? SW - 24 - g_uiMainW : 24;
    put(a, kTextW, kTextH, mx, 24);
    put(b, kUiBotTW, kUiBotTH, (SW - g_uiBotW) / 2, SH - 12 - g_uiBotH);
    FILE* f = fopen(path, "wb");
    if (f) {
        BITMAPFILEHEADER fh = {}; BITMAPINFOHEADER ih = {};
        ih.biSize = sizeof(ih); ih.biWidth = SW; ih.biHeight = -SH; ih.biPlanes = 1; ih.biBitCount = 32;
        fh.bfType = 0x4D42; fh.bfOffBits = sizeof(fh) + sizeof(ih); fh.bfSize = fh.bfOffBits + SW * SH * 4;
        fwrite(&fh, sizeof(fh), 1, f); fwrite(&ih, sizeof(ih), 1, f); fwrite(scr, 4, (size_t)SW * SH, f);
        fclose(f);
    }
    free(scr); free(a); free(b);
    return f ? 1 : 0;
}

// ---- 2.2.0-dev.462: every menu row as text (a check without the game: what has no Russian, the groups' contents)
extern "C" __declspec(dllexport) int __cdecl NewLook_MenuDump(const char* path)
{
    FILE* f = fopen(path, "wb");
    if (!f) return 0;
    for (int g = 0; g <= 2 + kSecN; ++g) {
        short rows[200];
        int n = GroupRows(g, rows);
        g_p[P_LANG].v = 0; const char* gen = UiGroupName(g);
        char ge[200]; strncpy(ge, gen ? gen : "?", 199); ge[199] = 0;
        g_p[P_LANG].v = 1; const char* gru = UiGroupName(g);
        fprintf(f, "\n== G%d %s | %s\n", g, ge, gru ? gru : "?");
        short mr[8]; int nm = GroupMain(g, mr);
        fprintf(f, "   main:"); for (int i = 0; i < nm; ++i) fprintf(f, " %d", mr[i]); fprintf(f, "\n");
        for (int i = 0; i < n; ++i) {
            int r = rows[i];
            if (r < 0) {
                const char* he = kSubHeads[-1 - r];
                g_p[P_LANG].v = 1; const char* hr = L(he);
                fprintf(f, "  -- H%d %s | %s%s\n", -r, he, hr, hr == he ? "   [NO RU]" : "");
                continue;
            }
            const Param& P = g_p[r];
            g_p[P_LANG].v = 1;
            const LangRow* lr = LangOf(r);
            const char* ru = lr && lr->ru && lr->ru[0] ? lr->ru : 0;
            fprintf(f, "  %4d %-22s %s | %s  [%g..%g /%g def %g]%s%s%s\n", r, P.key, P.label, ru ? ru : "[NO RU]", P.mn, P.mx, P.step, P.def,
                    lr && lr->help && lr->help[0] ? "" : " [no help]", lr && lr->ruHelp && lr->ruHelp[0] ? "" : " [no ruhelp]",
                    (P.mn == 0 && P.mx == 1 && P.step >= 0.999f) ? " BIN" : "");
            if (P.step >= 0.999f && P.mx - P.mn <= 16) {
                for (float v = P.mn; v <= P.mx + 0.01f; v += P.step) {
                    g_p[P_LANG].v = 0; const char* ch = ChoiceText(r, v);
                    if (!ch) break;
                    char ce[256]; strncpy(ce, ch, 255); ce[255] = 0;
                    g_p[P_LANG].v = 1; const char* cr = L(ce);
                    fprintf(f, "          = %g: %s | %s%s\n", v, ce, cr, !strcmp(cr, ce) && strcmp(ce, "ON") && strcmp(ce, "OFF") ? "   [NO RU]" : "");
                }
            }
        }
    }
    fclose(f);
    return 1;
}
