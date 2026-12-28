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
    int above, below;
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

    int ymax = 0, ymin = 0;
    for (int c = 32; c <= 126; c++) {
        const Glyph *g = &f->g[c];
        if (!g->present) continue;
        for (int s = 0; s < g->nstrokes; s++)
            for (int i = 0; i < g->strokes[s].n; i++) {
                int y = -g->strokes[s].pts[i].y; // JHF is y-down; SHX is y-up
                if (y > ymax) ymax = y;
                if (y < ymin) ymin = y;
            }
    }
    f->above = ymax > 0 ? ymax : 1;
    f->below = ymin < 0 ? -ymin : 0;
    if (f->above > 255) f->above = 255;
    if (f->below > 255) f->below = 255;
    return 1;
}

// ---------------------------------------------------------------------------
// SHX encode (AutoCAD-86 unifont 1.0)
// ---------------------------------------------------------------------------

static const char SHX_HDR[] = "AutoCAD-86 unifont 1.0\r\n\x1a";

static void encode_glyph(const Glyph *g, Buf *out)
{
    put8(out, 0x00); // shape-name NUL

    int curx = 0, cury = 0;
    for (int k = 0; k < g->nstrokes; k++) {
        const Stroke *st = &g->strokes[k];
        if (st->n == 0) continue;
        int tx = st->pts[0].x - g->left, ty = -st->pts[0].y;
        put8(out, 0x02); // pen up
        put_move(out, tx - curx, ty - cury);
        curx = tx; cury = ty;
        put8(out, 0x01); // pen down
        for (int i = 1; i < st->n; i++) {
            tx = st->pts[i].x - g->left;
            ty = -st->pts[i].y;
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
        encode_glyph(&f->g[c], &g);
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


// ---------------------------------------------------------------------------
// Main window
// ---------------------------------------------------------------------------

static LRESULT CALLBACK main_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR cmd, int show)
{
    (void)hPrev;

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
    wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"Jhf2ShxMain";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(0, L"Jhf2ShxMain", L"JHF to SHX font converter",
                                WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, 760, 540,
                                NULL, NULL, hInst, NULL);
    if (!hwnd) return 1;

    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return 0;
}
