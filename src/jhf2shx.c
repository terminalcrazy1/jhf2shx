// jhf2shx - Hershey (.jhf) to Autodesk single-line (.shx) font converter with preview
// Plain Win32 API, C, single file. Build: make (MinGW-w64 gcc).

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

// ---------------------------------------------------------------------------
// Byte buffer
// ---------------------------------------------------------------------------

typedef struct {
    unsigned char *d;
    size_t n, cap;
} Buf;

static void die_oom(void)
{
    MessageBoxW(NULL, L"Out of memory", L"jhf2shx", MB_ICONERROR);
    ExitProcess(1);
}

static void buf_reserve(Buf *b, size_t extra)
{
    if (b->n + extra <= b->cap) return;
    size_t cap = b->cap ? b->cap : 1024;
    while (cap < b->n + extra) cap *= 2;
    unsigned char *nd = (unsigned char *)realloc(b->d, cap);
    if (!nd) die_oom();
    b->d = nd;
    b->cap = cap;
}

static void put8(Buf *b, unsigned v)
{
    buf_reserve(b, 1);
    b->d[b->n++] = (unsigned char)(v & 0xFF);
}

static void put16(Buf *b, unsigned v)
{
    put8(b, v);
    put8(b, v >> 8);
}

static void put32(Buf *b, unsigned v)
{
    put8(b, v);
    put8(b, v >> 8);
    put8(b, v >> 16);
    put8(b, v >> 24);
}

static void put_bytes(Buf *b, const void *data, size_t len)
{
    buf_reserve(b, len);
    memcpy(b->d + b->n, data, len);
    b->n += len;
}

// SHX XY-displacement command (0x08), split into signed-byte chunks
static void put_move(Buf *b, int dx, int dy)
{
    while (dx != 0 || dy != 0) {
        int cx = dx, cy = dy;
        if (cx > 127) cx = 127; else if (cx < -127) cx = -127;
        if (cy > 127) cy = 127; else if (cy < -127) cy = -127;
        put8(b, 0x08);
        put8(b, (unsigned char)(signed char)cx);
        put8(b, (unsigned char)(signed char)cy);
        dx -= cx;
        dy -= cy;
    }
}

// ---------------------------------------------------------------------------
// JHF (Hershey / James Hurt format)
// ---------------------------------------------------------------------------

#define MAX_STROKES 48
#define MAX_PTS     256

typedef struct { short x, y; } Pt;
typedef struct { Pt pts[MAX_PTS]; int n; } Stroke;

typedef struct {
    int present;
    int left, right;
    int nstrokes;
    Stroke strokes[MAX_STROKES];
} Glyph;

typedef struct {
    Glyph g[128]; // indexed by ASCII
    int above, below; // SHX header: cap height above baseline, descent below baseline
    int baseline;     // JHF y of the baseline (y-down; 9 for standard Hershey grids)
    char name[64];
} Font;

static int parse_int(const unsigned char **pp, const unsigned char *end)
{
    const unsigned char *p = *pp;
    while (p < end && (*p == ' ' || *p == '\t')) p++;
    if (p >= end || *p < '0' || *p > '9') return -1;
    int v = 0;
    while (p < end && *p >= '0' && *p <= '9') {
        v = v * 10 + (*p - '0');
        p++;
    }
    *pp = p;
    return v;
}

// Returns 1 on success, 0 if line is malformed/blank
static int parse_jhf_line(const unsigned char *line, const unsigned char *end, int ascii, Glyph *g)
{
    const unsigned char *p = line;
    int code = parse_int(&p, end);
    if (code < 0) return 0;
    int count = parse_int(&p, end);
    if (count < 1) return 0;
    // glyph code field is decorative; order of lines is the ASCII mapping
    (void)code;

    int avail = (int)(end - p) / 2;
    if (count > avail) count = avail;
    if (count < 1) return 0;

    memset(g, 0, sizeof(*g));
    g->present = 1;
    int cur = -1;
    for (int i = 0; i < count; i++) {
        int cx = p[2 * i];
        int cy = p[2 * i + 1];
        if (i == 0) {
            g->left = cx - 'R';
            g->right = cy - 'R';
            continue;
        }
        if (cx == ' ') { // pen up
            cur = -1;
            continue;
        }
        if (cur < 0) {
            if (g->nstrokes >= MAX_STROKES) break;
            cur = g->nstrokes++;
            g->strokes[cur].n = 0;
        }
        Stroke *s = &g->strokes[cur];
        if (s->n < MAX_PTS) {
            s->pts[s->n].x = (short)(cx - 'R');
            s->pts[s->n].y = (short)(cy - 'R');
            s->n++;
        }
    }
    (void)ascii;
    return 1;
}

static int jhf_load(const unsigned char *buf, size_t len, Font *f)
{
    memset(f, 0, sizeof(*f));
    int next_ascii = 32;
    size_t pos = 0;

    while (pos < len && next_ascii <= 126) {
        size_t e = pos;
        while (e < len && buf[e] != '\n') e++;
        size_t le = e;
        if (le > pos && buf[le - 1] == '\r') le--;

        // non-blank?
        size_t k = pos;
        while (k < le && (buf[k] == ' ' || buf[k] == '\t')) k++;
        if (k < le) {
            if (parse_jhf_line(buf + pos, buf + le, next_ascii, &f->g[next_ascii]))
                next_ascii++;
        }
        pos = (e < len) ? e + 1 : len;
    }

    if (next_ascii == 32) return 0; // no glyphs

    // Hershey fonts are y-down with the baseline at y=+9, caps at y=-12.
    // Find the baseline as the most common bottom ink y of A-Z (Q has a tail,
    // so the mode is the baseline); fall back to 9.
    int freq[256] = {0};
    int baseline = 9, best = 0;
    for (int c = 'A'; c <= 'Z'; c++) {
        const Glyph *g = &f->g[c];
        if (!g->present) continue;
        int any = 0, bot = 0;
        for (int s = 0; s < g->nstrokes; s++)
            for (int i = 0; i < g->strokes[s].n; i++) {
                int y = g->strokes[s].pts[i].y;
                if (!any || y > bot) bot = y;
                any = 1;
            }
        if (!any) continue;
        int k = bot + 128;
        if (k < 0 || k > 255) continue;
        freq[k]++;
        if (freq[k] > best) { best = freq[k]; baseline = bot; }
    }
    f->baseline = baseline;

    // SHX header metrics, baseline-anchored like Autodesk's modern SHX fonts
    // (e.g. romans.shx: above=21, below=7):
    //   above = cap height (baseline - highest uppercase point)
    //   below = descent (lowest point - baseline)
    // Fusion scales SHX glyphs by (text size / above), so above must be the
    // cap height, not the max y extent of the whole font.
    int capmin = 0, allmin = 0, allmax = 0, havecap = 0, haveall = 0;
    for (int c = 32; c <= 126; c++) {
        const Glyph *g = &f->g[c];
        if (!g->present) continue;
        for (int s = 0; s < g->nstrokes; s++)
            for (int i = 0; i < g->strokes[s].n; i++) {
                int y = g->strokes[s].pts[i].y;
                if (!haveall || y < allmin) allmin = y;
                if (!haveall || y > allmax) allmax = y;
                haveall = 1;
                if (c >= 'A' && c <= 'Z') {
                    if (!havecap || y < capmin) capmin = y;
                    havecap = 1;
                }
            }
    }
    f->above = havecap ? baseline - capmin : (haveall ? baseline - allmin : 21);
    f->below = haveall ? allmax - baseline : 0;
    if (f->above < 1) f->above = 1;
    if (f->below < 0) f->below = 0;
    if (f->above > 255) f->above = 255;
    if (f->below > 255) f->below = 255;
    return 1;
}

// ---------------------------------------------------------------------------
// SHX encode (AutoCAD-86 unifont 1.0)
// ---------------------------------------------------------------------------

static const char SHX_HDR[] = "AutoCAD-86 unifont 1.0\r\n\x1a";

static void encode_glyph(const Glyph *g, int baseline, Buf *out)
{
    put8(out, 0x00); // shape-name NUL

    int curx = 0, cury = 0;
    for (int k = 0; k < g->nstrokes; k++) {
        const Stroke *st = &g->strokes[k];
        if (st->n == 0) continue;
        // JHF is y-down; SHX is y-up with y=0 at the baseline.
        int tx = st->pts[0].x - g->left, ty = baseline - st->pts[0].y;
        put8(out, 0x02); // pen up
        put_move(out, tx - curx, ty - cury);
        curx = tx; cury = ty;
        put8(out, 0x01); // pen down
        for (int i = 1; i < st->n; i++) {
            tx = st->pts[i].x - g->left;
            ty = baseline - st->pts[i].y;
            if (tx == curx && ty == cury) continue;
            put_move(out, tx - curx, ty - cury);
            curx = tx; cury = ty;
        }
    }

    int adv = (g->right - g->left) + 1;
    if (adv < 1) adv = 1;
    put8(out, 0x02); // pen up
    put_move(out, adv - curx, 0 - cury);
    put8(out, 0x00); // end of shape
}

static void shx_encode(const Font *f, Buf *out)
{
    Buf body = {0};
    int entries = 0;

    for (int c = 32; c <= 126; c++) {
        if (!f->g[c].present) continue;
        Buf g = {0};
        encode_glyph(&f->g[c], f->baseline, &g);
        put16(&body, (unsigned)c);
        put16(&body, (unsigned)g.n);
        put_bytes(&body, g.d, g.n);
        free(g.d);
        entries++;
    }

    put_bytes(out, SHX_HDR, sizeof(SHX_HDR) - 1);
    put32(out, (unsigned)(entries + 1));
    size_t nameLen = strlen(f->name);
    put16(out, (unsigned)(nameLen + 1 + 6));
    put_bytes(out, f->name, nameLen);
    put8(out, 0);
    put8(out, (unsigned)f->above);
    put8(out, (unsigned)f->below);
    put8(out, 0); // modes: horizontal only
    put8(out, 0);
    put8(out, 0);
    put8(out, 0);
    put_bytes(out, body.d, body.n);
    free(body.d);
}

// ---------------------------------------------------------------------------
// SHX decode (for preview)
// ---------------------------------------------------------------------------

typedef struct {
    const unsigned char *p;
    int len;
} Slice;

typedef struct {
    int valid;
    Slice g[128];
    int above, below;
    char name[64];
} ShxDec;

static unsigned rd16(const unsigned char *p) { return p[0] | (p[1] << 8); }
static unsigned rd32(const unsigned char *p)
{
    return p[0] | (p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}

static int shx_decode(const Buf *file, ShxDec *d)
{
    memset(d, 0, sizeof(*d));
    const unsigned char *b = file->d;
    size_t n = file->n;
    size_t hdr = sizeof(SHX_HDR) - 1;
    if (!b || n < hdr + 8) return 0;
    if (memcmp(b, SHX_HDR, hdr) != 0) return 0;

    size_t p = hdr;
    unsigned count = rd32(b + p); p += 4;
    unsigned ilen = rd16(b + p); p += 2;
    if (ilen < 1 || p + ilen > n) return 0;

    const unsigned char *info = b + p;
    size_t nl = 0;
    while (nl < ilen && info[nl] != 0 && nl < sizeof(d->name) - 1) {
        d->name[nl] = (char)info[nl];
        nl++;
    }
    d->name[nl] = 0;
    // name NUL, above, below, modes
    size_t mi = 0;
    while (mi < ilen && info[mi] != 0) mi++;
    if (mi + 3 < ilen) {
        d->above = info[mi + 1];
        d->below = info[mi + 2];
    }
    if (d->above <= 0) d->above = 1;
    p += ilen;

    if (count < 1) return 0;
    for (unsigned i = 0; i + 1 < count; i++) {
        if (p + 4 > n) return 0;
        unsigned code = rd16(b + p);
        unsigned len = rd16(b + p + 2);
        p += 4;
        if (p + len > n) return 0;
        if (code < 128) {
            const unsigned char *gp = b + p;
            int gl = (int)len;
            if (gl > 0 && gp[0] == 0) { gp++; gl--; } // strip name NUL
            d->g[code].p = gp;
            d->g[code].len = gl;
        }
        p += len;
    }
    d->valid = 1;
    return 1;
}

// Runs one glyph stream. If hdc != NULL, draws polylines at (ox, oy) with scale.
// Returns the pen X at end of shape (= advance width).
static int run_glyph(HDC hdc, const unsigned char *d, int len, double ox, double oy, double scale)
{
    if (!d || len <= 0) return 0;
    const unsigned char *p = d, *end = d + len;
    int x = 0, y = 0, pd = 0;
    POINT pts[512];
    int np = 0;
    int drawing = hdc != NULL;

    while (p < end) {
        unsigned char c = *p++;
        if (c == 0x00) { // end of shape
            if (drawing && np >= 2) Polyline(hdc, pts, np);
            np = 0;
            break;
        }
        if (c == 0x01) { // pen down: stroke starts at current point
            pd = 1;
            if (drawing) {
                np = 0;
                pts[np].x = (LONG)(ox + x * scale + 0.5);
                pts[np].y = (LONG)(oy - y * scale + 0.5);
                np++;
            }
            continue;
        }
        if (c == 0x02) { // pen up
            if (drawing && np >= 2) Polyline(hdc, pts, np);
            np = 0;
            pd = 0;
            continue;
        }
        if (c == 0x08) { // XY displacement
            if (p + 2 > end) break;
            int dx = (signed char)p[0];
            int dy = (signed char)p[1];
            p += 2;
            x += dx; y += dy;
            if (pd && drawing) {
                if (np == 512) {
                    Polyline(hdc, pts, np);
                    pts[0] = pts[np - 1];
                    np = 1;
                }
                pts[np].x = (LONG)(ox + x * scale + 0.5);
                pts[np].y = (LONG)(oy - y * scale + 0.5);
                np++;
            }
            continue;
        }
        break; // unsupported command byte: stop safely
    }
    return x;
}

// ---------------------------------------------------------------------------
// File IO
// ---------------------------------------------------------------------------

static int read_entire_file(const wchar_t *path, unsigned char **out, size_t *outLen)
{
    *out = NULL; *outLen = 0;
    FILE *fp = _wfopen(path, L"rb");
    if (!fp) return 0;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return 0; }
    long sz = ftell(fp);
    if (sz < 0 || sz > 16 * 1024 * 1024) { fclose(fp); return 0; }
    rewind(fp);
    unsigned char *data = (unsigned char *)malloc((size_t)sz + 1);
    if (!data) { fclose(fp); return 0; }
    size_t got = fread(data, 1, (size_t)sz, fp);
    fclose(fp);
    if (got != (size_t)sz) { free(data); return 0; }
    data[sz] = 0;
    *out = data;
    *outLen = (size_t)sz;
    return 1;
}

static int write_entire_file(const wchar_t *path, const unsigned char *data, size_t len)
{
    FILE *fp = _wfopen(path, L"wb");
    if (!fp) return 0;
    size_t wrote = fwrite(data, 1, len, fp);
    int ok = (wrote == len) && (fclose(fp) == 0);
    return ok;
}

static void stem_upper(const wchar_t *path, char *out, size_t outsz)
{
    const wchar_t *base = path;
    for (const wchar_t *p = path; *p; p++)
        if (*p == L'\\' || *p == L'/') base = p + 1;
    size_t i = 0;
    for (const wchar_t *p = base; *p && *p != L'.' && i + 1 < outsz; p++) {
        wchar_t c = *p;
        if (c >= L'a' && c <= L'z') c -= 32;
        if (c < 32 || c > 126) c = '_';
        out[i++] = (char)c;
    }
    out[i] = 0;
    if (i == 0) { strcpy(out, "JHF"); }
}

static const wchar_t *base_name(const wchar_t *path)
{
    const wchar_t *base = path;
    for (const wchar_t *p = path; *p; p++)
        if (*p == L'\\' || *p == L'/') base = p + 1;
    return base;
}

// Load a JHF file, encode to SHX bytes. On success fills font and out; returns 1.
static int convert_file(const wchar_t *jhfPath, Font *font, Buf *out)
{
    unsigned char *raw = NULL;
    size_t rawLen = 0;
    if (!read_entire_file(jhfPath, &raw, &rawLen)) return 0;
    int ok = jhf_load(raw, rawLen, font);
    free(raw);
    if (!ok) return 0;
    stem_upper(jhfPath, font->name, sizeof(font->name));
    memset(out, 0, sizeof(*out));
    shx_encode(font, out);
    return 1;
}

// ---------------------------------------------------------------------------
// GUI state
// ---------------------------------------------------------------------------

#define IDC_BTN_OPEN   1001
#define IDC_BTN_SAVE   1002
#define IDC_EDIT_TEXT  1003
#define IDC_SLIDER     1004
#define IDC_STATIC_FILE 1005
#define IDC_STATIC_SIZE 1006
#define IDC_STATUS     1007
#define IDC_PREVIEW    1008

#define PREVIEW_CLASS L"Jhf2ShxPreview"

static struct {
    HWND hwnd, hOpen, hSave, hEdit, hSlider, hFile, hSize, hStatus, hPreview;
    HFONT hFont;
    int dpi;
    int has_font, has_shx;
    int size_px;
    wchar_t srcPath[MAX_PATH];
    wchar_t srcStem[64];
    Font *font;   // heap: ~2 MB
    Buf shx;
    ShxDec dec;
} S;

#define SC(v) MulDiv((v), S.dpi, 96)

static void set_status(const wchar_t *text)
{
    if (S.hStatus) SetWindowTextW(S.hStatus, text);
}

static void update_preview(void)
{
    if (S.hPreview) InvalidateRect(S.hPreview, NULL, FALSE);
}

static void do_load_jhf(const wchar_t *path)
{
    Font *tmp = (Font *)calloc(1, sizeof(Font));
    if (!tmp) die_oom();
    Buf nb = {0};
    if (!convert_file(path, tmp, &nb)) {
        free(tmp);
        MessageBoxW(S.hwnd, L"Could not parse this .jhf file.", L"jhf2shx", MB_ICONERROR);
        return;
    }
    ShxDec nd;
    if (!shx_decode(&nb, &nd)) {
        free(tmp);
        free(nb.d);
        MessageBoxW(S.hwnd, L"Internal error: encoded SHX failed to decode.", L"jhf2shx", MB_ICONERROR);
        return;
    }
    free(S.font);
    S.font = tmp;
    free(S.shx.d);
    S.shx = nb;
    S.dec = nd;
    S.has_font = 1;
    S.has_shx = 1;
    wcsncpy(S.srcPath, path, MAX_PATH - 1);
    S.srcPath[MAX_PATH - 1] = 0;

    const wchar_t *base = base_name(path);
    SetWindowTextW(S.hFile, base);
    // stem without extension for default save name
    wcsncpy(S.srcStem, base, 63);
    S.srcStem[63] = 0;
    wchar_t *dot = wcsrchr(S.srcStem, L'.');
    if (dot) *dot = 0;

    int glyphs = 0;
    for (int c = 32; c <= 126; c++) if (S.dec.g[c].p) glyphs++;

    wchar_t msg[256];
    swprintf(msg, 256, L"%s: %d glyphs, %zu bytes SHX, cap %d / desc %d",
             S.font->name, glyphs, S.shx.n, S.font->above, S.font->below);
    set_status(msg);
    EnableWindow(S.hSave, TRUE);
    update_preview();
}

static void do_open(void)
{
    wchar_t path[MAX_PATH] = L"";
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = S.hwnd;
    ofn.lpstrFilter = L"Hershey fonts (*.jhf)\0*.jhf\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Open Hershey font";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&ofn)) do_load_jhf(path);
}

static void do_save(void)
{
    if (!S.has_shx) return;
    wchar_t path[MAX_PATH];
    wcsncpy(path, S.srcStem[0] ? S.srcStem : L"font", MAX_PATH - 1);
    path[MAX_PATH - 1] = 0;
    if (wcslen(path) + 5 < MAX_PATH) wcscat(path, L".shx");

    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = S.hwnd;
    ofn.lpstrFilter = L"AutoCAD shape font (*.shx)\0*.shx\0All files (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Save SHX font";
    ofn.lpstrDefExt = L"shx";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (!GetSaveFileNameW(&ofn)) return;

    if (!write_entire_file(path, S.shx.d, S.shx.n)) {
        MessageBoxW(S.hwnd, L"Could not write the .shx file.", L"jhf2shx", MB_ICONERROR);
        return;
    }
    wchar_t msg[MAX_PATH + 96];
    swprintf(msg, sizeof(msg) / sizeof(msg[0]), L"Saved %zu bytes to %s", S.shx.n, base_name(path));
    set_status(msg);
}

// ---------------------------------------------------------------------------
// Preview rendering
// ---------------------------------------------------------------------------

static void preview_paint(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);

    HBRUSH white = CreateSolidBrush(RGB(255, 255, 255));
    FillRect(hdc, &rc, white);
    DeleteObject(white);

    if (!S.has_shx || !S.dec.valid) {
        SetTextColor(hdc, RGB(128, 128, 128));
        SetBkMode(hdc, TRANSPARENT);
        HGDIOBJ oldf = SelectObject(hdc, S.hFont);
        RECT tr = rc;
        DrawTextW(hdc, L"Open a .jhf file to preview its .shx output", -1, &tr,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, oldf);
        EndPaint(hwnd, &ps);
        return;
    }

    wchar_t text[1024] = L"";
    if (S.hEdit) GetWindowTextW(S.hEdit, text, 1024);

    int pad = SC(10);
    int above = S.dec.above > 0 ? S.dec.above : 1;
    double scale = (double)S.size_px / (double)above;
    double asc = above * scale;
    double desc = S.dec.below * scale;
    int lineh = (int)((asc + desc) * 1.18);
    if (lineh < S.size_px) lineh = S.size_px;

    int pw = S.size_px / 24;
    if (pw < 1) pw = 1;
    if (pw > 4) pw = 4;
    HPEN pen = CreatePen(PS_SOLID, pw, RGB(0, 0, 0));
    HGDIOBJ oldp = SelectObject(hdc, pen);
    int saved = SaveDC(hdc);
    int cw = rc.right, ch = rc.bottom;
    IntersectClipRect(hdc, pad, pad, cw - pad, ch - pad);

    double x0 = pad, basey = pad + asc;
    double penx = x0;

    for (const wchar_t *t = text; *t; t++) {
        wchar_t ch2 = *t;
        if (ch2 == L'\r') continue;
        if (ch2 == L'\n') { penx = x0; basey += lineh; if (basey - asc > ch - pad) break; continue; }
        if (ch2 < 32 || ch2 > 126) ch2 = L' ';

        const Slice *sl = &S.dec.g[ch2];
        int adv = 0;
        if (sl->p) adv = run_glyph(NULL, sl->p, sl->len, 0, 0, 1.0);
        else if (ch2 == L' ') adv = above / 2;
        if (adv <= 0) adv = above / 2;

        if (penx + adv * scale > cw - pad && penx > x0 + 0.5) {
            penx = x0;
            basey += lineh;
        }
        if (basey + desc > ch - pad) break;
        if (sl->p) run_glyph(hdc, sl->p, sl->len, penx, basey, scale);
        penx += adv * scale;
    }

    RestoreDC(hdc, saved);
    SelectObject(hdc, oldp);
    DeleteObject(pen);
    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK preview_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT:
        preview_paint(hwnd);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN:
        SetFocus(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// Main window
// ---------------------------------------------------------------------------

static HWND hSizeLabel, hTextLabel;

static void layout_all(void)
{
    if (!S.hwnd || !S.hOpen) return;
    RECT rc;
    GetClientRect(S.hwnd, &rc);
    int m = SC(10), bh = SC(26), gap = SC(8);
    int bw = SC(124);
    int y = m;

    MoveWindow(S.hOpen, m, y, bw, bh, TRUE);
    MoveWindow(S.hSave, rc.right - m - bw, y, bw, bh, TRUE);
    int fx = m + bw + gap;
    MoveWindow(S.hFile, fx, y, rc.right - m - bw - gap - fx, bh, TRUE);

    y += bh + gap;
    MoveWindow(hTextLabel, m, y + SC(5), SC(36), bh, TRUE);
    int ex = m + SC(44);
    MoveWindow(S.hEdit, ex, y, rc.right - m - ex, bh, TRUE);

    y += bh + gap;
    MoveWindow(S.hSlider, m, y, SC(260), bh, TRUE);
    MoveWindow(hSizeLabel, m + SC(260) + gap, y + SC(5), SC(120), bh, TRUE);

    y += bh + gap;
    int statusH = SC(20);
    int statusY = rc.bottom - m - statusH;
    MoveWindow(S.hPreview, m, y, rc.right - 2 * m, statusY - gap - y, TRUE);
    MoveWindow(S.hStatus, m, statusY, rc.right - 2 * m, statusH, TRUE);
}

static HWND mk(const wchar_t *cls, const wchar_t *text, DWORD style, DWORD exStyle, int id)
{
    return CreateWindowExW(exStyle, cls, text, style | WS_CHILD | WS_VISIBLE,
                           0, 0, 10, 10, S.hwnd, (HMENU)(INT_PTR)id, NULL, NULL);
}

static LRESULT CALLBACK main_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        S.hwnd = hwnd;
        S.dpi = (int)GetDpiForWindow(hwnd);
        if (S.dpi <= 0) S.dpi = 96;

        NONCLIENTMETRICSW ncm;
        ncm.cbSize = sizeof(ncm);
        if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0))
            S.hFont = CreateFontIndirectW(&ncm.lfMessageFont);
        if (!S.hFont) S.hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

        INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
        InitCommonControlsEx(&icc);

        S.hOpen = mk(L"BUTTON", L"Open .JHF...", BS_PUSHBUTTON | WS_TABSTOP, 0, IDC_BTN_OPEN);
        S.hSave = mk(L"BUTTON", L"Save .SHX...", BS_PUSHBUTTON | WS_TABSTOP, 0, IDC_BTN_SAVE);
        S.hFile = mk(L"STATIC", L"(no file)", SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS | SS_NOPREFIX, 0, IDC_STATIC_FILE);
        hTextLabel = mk(L"STATIC", L"Text:", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, IDC_STATIC_SIZE);
        S.hEdit = mk(L"EDIT", L"ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz 0123456789 !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~",
                     WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, IDC_EDIT_TEXT);
        SendMessageW(S.hEdit, EM_SETLIMITTEXT, 1023, 0);
        S.hSlider = mk(L"msctls_trackbar32", L"", WS_TABSTOP | TBS_HORZ | TBS_AUTOTICKS, 0, IDC_SLIDER);
        SendMessageW(S.hSlider, TBM_SETRANGE, TRUE, MAKELONG(8, 120));
        SendMessageW(S.hSlider, TBM_SETPOS, TRUE, 40);
        SendMessageW(S.hSlider, TBM_SETTICFREQ, 8, 0);
        hSizeLabel = mk(L"STATIC", L"Size: 40 px", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, 0, IDC_STATIC_SIZE);
        S.hStatus = mk(L"STATIC", L"Open a Hershey .jhf font to begin.", SS_LEFT | SS_CENTERIMAGE | SS_ENDELLIPSIS | SS_NOPREFIX, 0, IDC_STATUS);

        HFONT f = S.hFont;
        HWND kids[] = { S.hOpen, S.hSave, S.hFile, S.hEdit, S.hSlider, hSizeLabel, hTextLabel, S.hStatus };
        for (int i = 0; i < (int)(sizeof(kids) / sizeof(kids[0])); i++)
            SendMessageW(kids[i], WM_SETFONT, (WPARAM)f, FALSE);

        S.hPreview = CreateWindowExW(0, PREVIEW_CLASS, L"", WS_CHILD | WS_VISIBLE,
                                     0, 0, 10, 10, hwnd, (HMENU)(INT_PTR)IDC_PREVIEW, NULL, NULL);

        S.size_px = 40;
        EnableWindow(S.hSave, FALSE);
        layout_all();
        return 0;
    }
    case WM_SIZE:
        layout_all();
        update_preview();
        return 0;
    case WM_HSCROLL:
        if ((HWND)lp == S.hSlider) {
            S.size_px = (int)SendMessageW(S.hSlider, TBM_GETPOS, 0, 0);
            wchar_t b[32];
            swprintf(b, 32, L"Size: %d px", S.size_px);
            SetWindowTextW(hSizeLabel, b);
            update_preview();
        }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        int code = HIWORD(wp);
        if (id == IDC_BTN_OPEN && code == BN_CLICKED) { do_open(); return 0; }
        if (id == IDC_BTN_SAVE && code == BN_CLICKED) { do_save(); return 0; }
        if (id == IDC_EDIT_TEXT && code == EN_CHANGE) { update_preview(); return 0; }
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        HWND ctl = (HWND)lp;
        if (ctl == S.hStatus || ctl == S.hFile || ctl == hSizeLabel || ctl == hTextLabel) {
            SetBkMode(dc, TRANSPARENT);
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        break;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// CLI: --convert in.jhf out.shx
// ---------------------------------------------------------------------------

static int cli_convert(int argc, wchar_t **argv)
{
    if (argc < 3) return 2;
    Font *f = (Font *)calloc(1, sizeof(Font));
    if (!f) return 2;
    Buf out = {0};
    int ok = convert_file(argv[1], f, &out);
    if (ok) ok = write_entire_file(argv[2], out.d, out.n);
    free(out.d);
    free(f);
    return ok ? 0 : 1;
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

static int split_cmdline(PWSTR cmd, wchar_t *argv[], int maxargs)
{
    int argc = 0;
    PWSTR p = cmd;
    static wchar_t buf[8][MAX_PATH];
    while (*p && argc < maxargs) {
        while (*p == L' ' || *p == L'\t') p++;
        if (!*p) break;
        int n = 0;
        wchar_t *dst = buf[argc];
        if (*p == L'"') {
            p++;
            while (*p && *p != L'"' && n < MAX_PATH - 1) dst[n++] = *p++;
            if (*p == L'"') p++;
        } else {
            while (*p && *p != L' ' && *p != L'\t' && n < MAX_PATH - 1) dst[n++] = *p++;
        }
        dst[n] = 0;
        argv[argc] = dst;
        argc++;
    }
    return argc;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR cmd, int show)
{
    (void)hPrev; (void)show;

    wchar_t *argv[8];
    int argc = split_cmdline(cmd, argv, 8);
    if (argc >= 2 && wcscmp(argv[0], L"--convert") == 0)
        return cli_convert(argc, argv);

    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = main_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    if (!wc.hIcon) wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    wc.hIconSm = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                                   LR_DEFAULTCOLOR);
    if (!wc.hIconSm) wc.hIconSm = wc.hIcon;
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"Jhf2ShxMain";
    RegisterClassExW(&wc);

    WNDCLASSEXW pc;
    memset(&pc, 0, sizeof(pc));
    pc.cbSize = sizeof(pc);
    pc.lpfnWndProc = preview_proc;
    pc.hInstance = hInst;
    pc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    pc.hbrBackground = NULL;
    pc.style = CS_HREDRAW | CS_VREDRAW;
    pc.lpszClassName = PREVIEW_CLASS;
    RegisterClassExW(&pc);

    HWND hwnd = CreateWindowExW(0, L"Jhf2ShxMain", L"JHF to SHX font converter",
                                WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT, 760, 540,
                                NULL, NULL, hInst, NULL);
    if (!hwnd) return 1;

    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    if (argc >= 1 && argv[0][0] && argv[0][0] != L'-')
        do_load_jhf(argv[0]);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}
