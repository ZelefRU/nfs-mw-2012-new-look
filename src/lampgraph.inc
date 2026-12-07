// ---------------------------------------------------------------- 2.2.0-dev.428: the lamp count graph (LampGraph 712)
// Bottom right, like RivaTuner's frame time graph: how many map lamps are in each debug-dot state, a sample every
// kLgEvery frames (g_lgNow: counted in LampsUpload when the states were made this frame). White = all with a dot,
// green = in the list (full light), yellow = cut, red = far (cheap), blue = hidden (gave way). Drawn with GDI into a
// texture of the back buffer's format, copied over the picture (as CompileStatusDraw).
// (2.2.0-dev.429: LampGraph 2 = without white (all): the four colours alone, on their own scale; a second line: the
// lamp passes' GPU ms (the list's light, at full size, the glow, the far ones); dev.430: the lamps' CPU ms (near, far
// loops) on a third line)
static const int kLgW = 440, kLgH = 184, kLgHist = 170, kLgEvery = 4, kLgTop = 62, kLgBot = 6, kLgL = 8, kLgR = 8;
static unsigned short g_lgHist[kLgHist][5];   // all, green, yellow, red, blue
static int g_lgPos, g_lgN;
static ID3D11Texture2D* g_lgTex;
static DXGI_FORMAT g_lgFmt;
static void LampGraphDraw(IDXGISwapChain* sc, ID3D11DeviceContext* ctx)
{
    static unsigned s_next;
    bool fresh = g_lgFrame + 2 >= g_frame;   // (the states made a frame or two ago; none: lamps off / day: zeros)
    if (g_frame - s_next < 0x80000000u) {
        s_next = g_frame + kLgEvery;
        unsigned short* h = g_lgHist[g_lgPos];
        for (int k = 0; k < 5; ++k) h[k] = fresh ? (unsigned short)g_lgNow[k] : 0;
        g_lgPos = (g_lgPos + 1) % kLgHist; if (g_lgN < kLgHist) ++g_lgN;
    } else if (g_lgTex) {
        ID3D11Texture2D* bb = 0;
        if (FAILED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb)) || !bb) return;
        D3D11_TEXTURE2D_DESC bd; bb->GetDesc(&bd);
        if (bd.Format == g_lgFmt && bd.Width > (UINT)kLgW + 40 && bd.Height > (UINT)kLgH + 40)
            ctx->CopySubresourceRegion(bb, 0, bd.Width - kLgW - 24, bd.Height - kLgH - 24, 0, g_lgTex, 0, 0);
        bb->Release();
        return;
    }
    ID3D11Texture2D* bb = 0;
    if (FAILED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&bb)) || !bb) return;
    D3D11_TEXTURE2D_DESC bd; bb->GetDesc(&bd);
    int kind = 0;   // 1 BGRA, 2 RGBA, 3 R10G10B10A2
    switch (bd.Format) {
    case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: case DXGI_FORMAT_B8G8R8A8_TYPELESS: kind = 1; break;
    case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: case DXGI_FORMAT_R8G8B8A8_TYPELESS: kind = 2; break;
    case DXGI_FORMAT_R10G10B10A2_UNORM: case DXGI_FORMAT_R10G10B10A2_TYPELESS: kind = 3; break;
    default: break;
    }
    if (!kind || bd.SampleDesc.Count != 1 || bd.Width < (UINT)kLgW + 40 || bd.Height < (UINT)kLgH + 40) {
        static bool said; if (!said) { said = true; Log("lamp graph: the back buffer's format %d (x%u) not handled", (int)bd.Format, bd.SampleDesc.Count); }
        bb->Release(); return;
    }
    if (g_lgTex && g_lgFmt != bd.Format) { g_lgTex->Release(); g_lgTex = 0; }
    if (!g_lgTex) {
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = kLgW; d.Height = kLgH; d.MipLevels = 1; d.ArraySize = 1; d.Format = bd.Format; d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DEFAULT;
        if (FAILED(NlTex2D(__FILE__, __LINE__, &d, 0, &g_lgTex))) { bb->Release(); return; }
        g_lgFmt = bd.Format;
        Log("lamp graph: on");
    }
    // the scale: the most of all over the history, rounded up to 10
    bool noAll = g_p[712].v > 1.5f;
    int top = 10;
    for (int i = 0; i < g_lgN; ++i) for (int k = noAll ? 1 : 0; k < (noAll ? 5 : 1); ++k) if (g_lgHist[i][k] > top) top = g_lgHist[i][k];
    top = (top + 9) / 10 * 10;
    HDC dc = CreateCompatibleDC(0);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = kLgW; bi.bmiHeader.biHeight = -kLgH;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = 0;
    HBITMAP bm = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, 0, 0) : 0;
    if (bm && bits) {
        HGDIOBJ ob = SelectObject(dc, bm);
        RECT r = { 0, 0, kLgW, kLgH };
        HBRUSH br = CreateSolidBrush(RGB(14, 16, 20));
        FillRect(dc, &r, br); DeleteObject(br);
        int gx0 = kLgL, gx1 = kLgW - kLgR, gy0 = kLgTop, gy1 = kLgH - kLgBot;
        {   // grid: quarters
            HPEN gp = CreatePen(PS_SOLID, 1, RGB(42, 46, 54));
            HGDIOBJ op = SelectObject(dc, gp);
            for (int q = 0; q <= 4; ++q) { int y = gy0 + (gy1 - gy0) * q / 4; MoveToEx(dc, gx0, y, 0); LineTo(dc, gx1, y); }
            SelectObject(dc, op); DeleteObject(gp);
        }
        static const COLORREF kCol[5] = { RGB(235, 235, 235), RGB(60, 235, 90), RGB(250, 215, 30), RGB(250, 50, 35), RGB(70, 130, 255) };
        // the lines, oldest left; white last (over the rest)
        static const int kOrder[5] = { 4, 3, 2, 1, 0 };
        for (int oi = 0; oi < 5; ++oi) {
            int k = kOrder[oi];
            if (k == 0 && noAll) continue;
            HPEN pen = CreatePen(PS_SOLID, k == 0 ? 2 : 1, kCol[k]);
            HGDIOBJ op = SelectObject(dc, pen);
            for (int i = 0; i < g_lgN; ++i) {
                int idx = (g_lgPos - g_lgN + i + kLgHist) % kLgHist;
                int x = gx1 - (g_lgN - 1 - i) * (gx1 - gx0) / (kLgHist - 1);
                int y = gy1 - (int)((long)g_lgHist[idx][k] * (gy1 - gy0) / top);
                if (i == 0) MoveToEx(dc, x, y, 0); else LineTo(dc, x, y);
            }
            SelectObject(dc, op); DeleteObject(pen);
        }
        // the numbers now, in their colours, and the scale's top
        HFONT f = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
        HGDIOBJ of = SelectObject(dc, f);
        SetBkMode(dc, TRANSPARENT);
        const unsigned short* now = g_lgHist[(g_lgPos - 1 + kLgHist) % kLgHist];
        bool ru = Ru();
        static const wchar_t* kEn[5] = { L"all", L"list", L"mid", L"far", L"hid" };   // (2.2.0-dev.431: yellow = the list's yellow tier)
        static const wchar_t* kRu[5] = { L"все", L"спис", L"сред", L"дал", L"скр" };
        int x = 8;
        for (int k = noAll ? 1 : 0; k < 5; ++k) {
            wchar_t s[32];
            int n = _snwprintf(s, 31, L"%s %u", ru ? kRu[k] : kEn[k], (unsigned)now[k]); s[31] = 0;
            if (n < 0) n = (int)wcslen(s);
            SetTextColor(dc, kCol[k]);
            TextOutW(dc, x, 4, s, n);
            SIZE sz; GetTextExtentPoint32W(dc, s, n, &sz);
            x += sz.cx + 12;
        }
        {   // the costs: GPU (the list: light pass, full size, glow; the far ones), CPU (the near loop, the far one)
            wchar_t s[160];
            // (2.2.0-dev.432: + all the lamps' light: the lamp passes (with their upload, tiles' share) and the full size)
            int n = _snwprintf(s, 159, ru ? L"GPU: всего %.2f = спис %.2f + полн %.2f + ореол %.2f | дал %.2f мс" : L"GPU: all %.2f = list %.2f + full %.2f + glow %.2f | far %.2f ms",
                               g_gpuMs[PR_LAMPS] + g_gpuMs[PR_LFULL], g_gpuMs[PR_LPASS], g_gpuMs[PR_LFULL], g_gpuMs[PR_LGLOW], g_gpuMs[PR_LFAR]);
            s[159] = 0; if (n < 0) n = (int)wcslen(s);
            SetTextColor(dc, RGB(170, 176, 186));
            TextOutW(dc, 8, 22, s, n);
            n = _snwprintf(s, 159, ru ? L"CPU: ближние %.2f + дальние %.2f мс" : L"CPU: near loop %.2f + far loop %.2f ms", g_lcpuNear, g_lcpuFar);
            s[159] = 0; if (n < 0) n = (int)wcslen(s);
            TextOutW(dc, 8, 40, s, n);
        }
        {
            wchar_t s[16]; int n = _snwprintf(s, 15, L"%d", top); s[15] = 0; if (n < 0) n = (int)wcslen(s);
            SIZE sz; GetTextExtentPoint32W(dc, s, n, &sz);
            SetTextColor(dc, RGB(120, 126, 136));
            TextOutW(dc, kLgW - sz.cx - 6, 4, s, n);
        }
        GdiFlush();
        unsigned* px = (unsigned*)bits;
        for (int k = 0; k < kLgW * kLgH; ++k) {
            unsigned c = px[k] & 0xffffff, r8 = (c >> 16) & 255, g8 = (c >> 8) & 255, b8 = c & 255;
            px[k] = kind == 1 ? (c | 0xff000000u) : kind == 2 ? (0xff000000u | (b8 << 16) | (g8 << 8) | r8)
                  : (3u << 30) | ((b8 * 1023 / 255) << 20) | ((g8 * 1023 / 255) << 10) | (r8 * 1023 / 255);
        }
        ctx->UpdateSubresource(g_lgTex, 0, 0, bits, kLgW * 4, 0);
        SelectObject(dc, of); DeleteObject(f);
        SelectObject(dc, ob);
    }
    if (bm) DeleteObject(bm);
    if (dc) DeleteDC(dc);
    ctx->CopySubresourceRegion(bb, 0, bd.Width - kLgW - 24, bd.Height - kLgH - 24, 0, g_lgTex, 0, 0);
    bb->Release();
}
