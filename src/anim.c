/* Slide / fade / zoom / pop animations (with optional bounce) for the taskbar, the Start panel and
 * other programs' windows: open, close, minimise, maximise, restore. */
#include "app.h"
#include <string.h>
#include <math.h>

#define MAX_ANIM 24
typedef struct { HWND h; RECT from, to, restore; DWORD t0, late; int ms, a_from, a_to, end, on, bounce, added; } Anim;
static Anim g_a[MAX_ANIM];
static HWND g_timer_wnd;
static int g_running;
static LRESULT CALLBACK anim_proc(HWND h, UINT m, WPARAM w, LPARAM l);

static void ensure(void) {
    if (g_timer_wnd) return;
    WNDCLASSW wc; memset(&wc, 0, sizeof wc); wc.lpfnWndProc = anim_proc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"WinShellAnim"; RegisterClassW(&wc);
    g_timer_wnd = CreateWindowExW(0, L"WinShellAnim", L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, wc.hInstance, NULL);
}
int anim_busy(HWND h) { for (int i = 0; i < MAX_ANIM; i++) if (g_a[i].on && g_a[i].h == h) return 1; return 0; }

static int is_ours(HWND h) { wchar_t c[48]; GetClassNameW(h, c, 48); return !wcsncmp(c, L"WinShell", 8); }
static void layered(Anim *a) {
    LONG_PTR ex = GetWindowLongPtrW(a->h, GWL_EXSTYLE);
    if (!(ex & WS_EX_LAYERED)) { SetWindowLongPtrW(a->h, GWL_EXSTYLE, ex | WS_EX_LAYERED); a->added = !is_ours(a->h); }
}
static void unlayer(Anim *a) {
    if (!a->added || !IsWindow(a->h)) return; LONG_PTR ex = GetWindowLongPtrW(a->h, GWL_EXSTYLE); SetWindowLongPtrW(a->h, GWL_EXSTYLE, ex & ~(LONG_PTR)WS_EX_LAYERED); a->added = 0; InvalidateRect(a->h, NULL, TRUE);
}
static void put(Anim *a, RECT r, int alpha) {
    SetWindowPos(a->h, NULL, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    if (alpha >= 0) { layered(a); SetLayeredWindowAttributes(a->h, 0, (BYTE)alpha, LWA_ALPHA); }
}
static void finish(Anim *a) {
    a->on = 0; if (!IsWindow(a->h)) return;
    if (a->end == ANIM_END_HIDE) { ShowWindow(a->h, SW_HIDE); put(a, a->restore, a->a_to < 0 ? -1 : a->a_to); }
    else if (a->end == ANIM_END_CLOSE) { PostMessageW(a->h, WM_CLOSE, 0, 0); a->on = 1; a->late = GetTickCount() + 600; if (!a->late) a->late = 1; }   /* snap back if the program refuses to close */
    else if (a->end == ANIM_END_MIN) { ShowWindow(a->h, SW_MINIMIZE); put(a, a->restore, 255); unlayer(a); }
    else if (a->end == ANIM_END_MAX) { ShowWindow(a->h, SW_MAXIMIZE); put(a, a->to, 255); unlayer(a); }
    else { put(a, a->to, a->a_to); if (a->a_to >= 255) unlayer(a); }
}
static double ease(const Anim *a, double t) {
    if (!a->bounce) return 1 - (1 - t) * (1 - t) * (1 - t);
    double c1 = 1.70158, c3 = c1 + 1, u = t - 1; return 1 + c3 * u * u * u + c1 * u * u;          /* ease-out-back: overshoots and settles */
}
static void tick(void) {
    int any = 0; DWORD now = GetTickCount();
    for (int i = 0; i < MAX_ANIM; i++) {
        Anim *a = &g_a[i]; if (!a->on) continue;
        if (!IsWindow(a->h)) { a->on = 0; continue; }
        if (a->late) { if ((int)(now - a->late) >= 0) { a->late = 0; a->on = 0; put(a, a->restore, 255); unlayer(a); } else any = 1; continue; }
        double t = a->ms > 0 ? (double)(now - a->t0) / a->ms : 1; if (t > 1) t = 1;
        if (t >= 1) { finish(a); if (a->on) any = 1; continue; }
        double e = ease(a, t), ee = e > 1 ? 1 : (e < 0 ? 0 : e);
        RECT r; r.left = a->from.left + (int)((a->to.left - a->from.left) * e); r.top = a->from.top + (int)((a->to.top - a->from.top) * e);
        r.right = a->from.right + (int)((a->to.right - a->from.right) * e); r.bottom = a->from.bottom + (int)((a->to.bottom - a->from.bottom) * e);
        if (r.right - r.left < 20) r.right = r.left + 20; if (r.bottom - r.top < 20) r.bottom = r.top + 20;
        int al = a->a_from < 0 || a->a_to < 0 ? -1 : a->a_from + (int)((a->a_to - a->a_from) * ee);
        put(a, r, al); any = 1;
    }
    if (!any && g_running) { KillTimer(g_timer_wnd, 1); g_running = 0; }
}
static LRESULT CALLBACK anim_proc(HWND h, UINT m, WPARAM w, LPARAM l) { if (m == WM_TIMER) { tick(); return 0; } return DefWindowProcW(h, m, w, l); }

void anim_run(HWND h, RECT from, RECT to, int ms, int a_from, int a_to, int end, RECT restore) {
    ensure(); Anim *slot = NULL;
    for (int i = 0; i < MAX_ANIM; i++) if (g_a[i].on && g_a[i].h == h) slot = &g_a[i];
    for (int i = 0; i < MAX_ANIM && !slot; i++) if (!g_a[i].on) slot = &g_a[i];
    if (!slot) return;
    int keep_added = slot->on && slot->h == h ? slot->added : 0; memset(slot, 0, sizeof *slot); slot->added = keep_added;
    slot->h = h; slot->from = from; slot->to = to; slot->restore = restore; slot->t0 = GetTickCount(); slot->ms = ms < 20 ? 20 : ms; slot->a_from = a_from; slot->a_to = a_to; slot->end = end; slot->on = 1; slot->bounce = cfg_bool("anim_bounce");
    put(slot, from, a_from);
    if (!g_running) { SetTimer(g_timer_wnd, 1, 15, NULL); g_running = 1; }
}
void anim_cancel(HWND h) { for (int i = 0; i < MAX_ANIM; i++) if (g_a[i].on && g_a[i].h == h) { g_a[i].on = 0; unlayer(&g_a[i]); } }

RECT anim_offset(RECT r, const char *dir, int dist) {
    int dx = 0, dy = 0;
    if (!strcmp(dir, "left")) dx = -dist; else if (!strcmp(dir, "right")) dx = dist; else if (!strcmp(dir, "up")) dy = -dist; else if (!strcmp(dir, "down")) dy = dist;
    OffsetRect(&r, dx, dy); return r;
}
const char *anim_edge_dir(const char *pos) { if (!strcmp(pos, "top")) return "up"; if (!strcmp(pos, "left")) return "left"; if (!strcmp(pos, "right")) return "right"; return "down"; }

/* ---------------------------------------------------------- program windows */
enum { K_OPEN, K_CLOSE, K_MIN, K_MAX, K_REST };
static int kind_cfg(int kind, int *ms, const char **eff, const char **dir) {
    switch (kind) {
    case K_OPEN: *ms = cfg_int("anim_app_ms"); *eff = cfg_str("anim_app_effect"); *dir = cfg_str("anim_app_dir"); return cfg_bool("anim_app_on");
    case K_CLOSE: *ms = cfg_int("anim_app_close_ms"); *eff = cfg_str("anim_app_close_effect"); *dir = cfg_str("anim_app_close_dir"); return cfg_bool("anim_app_close_on");
    case K_MIN: *ms = cfg_int("anim_min_ms"); *eff = cfg_str("anim_min_effect"); *dir = "down"; return cfg_bool("anim_min_on");
    case K_MAX: *ms = cfg_int("anim_max_ms"); *eff = cfg_str("anim_max_effect"); *dir = "up"; return cfg_bool("anim_max_on");
    default: *ms = cfg_int("anim_rest_ms"); *eff = cfg_str("anim_rest_effect"); *dir = "up"; return cfg_bool("anim_rest_on");
    }
}
static RECT shrink(RECT r, int pct) { int w = r.right - r.left, h = r.bottom - r.top, dx = w * pct / 200, dy = h * pct / 200; InflateRect(&r, -dx, -dy); return r; }

/* "in" animations (open / restore) go from the effect's start state to r; "out" ones (close) from r to the end state. */
static void do_effect(HWND h, int kind, RECT r, int in, RECT other_end, int end, RECT restore) {
    int ms; const char *eff, *dir; kind_cfg(kind, &ms, &eff, &dir); RECT a = r, b = r; int af = -1, at = -1;
    if (other_end.right > other_end.left) { if (in) a = other_end; else b = other_end; }          /* explicit target (taskbar button / work area) */
    else if (!strcmp(eff, "slide")) { int sw, sh; screen_size(&sw, &sh); int dist = (!strcmp(dir, "left") || !strcmp(dir, "right")) ? (sw < 480 ? sw : 480) : (sh < 360 ? sh : 360); dist = dist * 2 / 3; if (in) a = anim_offset(r, dir, dist); else b = anim_offset(r, dir, dist); }
    else if (!strcmp(eff, "zoom") || !strcmp(eff, "pop")) { if (in) a = shrink(r, 22); else b = shrink(r, 22); }
    if (strcmp(eff, "slide") != 0 || other_end.right > other_end.left) { af = in ? 0 : 255; at = in ? 255 : 0; }
    anim_run(h, a, b, ms, af, at, end, restore);
    if (!strcmp(eff, "pop")) for (int i = 0; i < MAX_ANIM; i++) if (g_a[i].on && g_a[i].h == h) g_a[i].bounce = 1;
}
static int usable(HWND h, RECT *r) { return h && IsWindow(h) && !IsIconic(h) && GetWindowRect(h, r) && r->right - r->left > 40; }

void anim_window(HWND h, int closing) {
    RECT r; int ms; const char *e, *d; int on = kind_cfg(closing ? K_CLOSE : K_OPEN, &ms, &e, &d);
    if (!cfg_bool("animations") || !on || !usable(h, &r) || IsZoomed(h)) { if (closing) PostMessageW(h, WM_CLOSE, 0, 0); return; }
    RECT none = { 0, 0, 0, 0 }; do_effect(h, closing ? K_CLOSE : K_OPEN, r, !closing, none, closing ? ANIM_END_CLOSE : ANIM_END_NONE, r);
}
/* ------------------------------------------------------------------ ghost animations
 * Minimise / maximise / restore animate a SNAPSHOT of the window: a small topmost layered window that scales
 * smoothly, while the real window changes state at once. The real window is never resized step by step, so it
 * keeps its size and position (restore returns to where it was) and there is no glitchy re-layout. */
typedef struct { HWND w, target; HBITMAP bmp; int bw, bh, a_from, a_to, ms, bounce, hid, added, active, own; RECT from, to; DWORD t0; } Ghost;
static Ghost g_g; static int g_greg;
static struct { HWND h; HBITMAP b; int w, hh; } g_gc[8]; static int g_gcn, g_gcr;       /* last picture of each window (also used by the previews) */

static void gc_put(HWND h, HBITMAP b, int w, int hh) {
    for (int i = 0; i < g_gcn; i++) if (g_gc[i].h == h) { if (g_gc[i].b && g_gc[i].b != g_g.bmp) DeleteObject(g_gc[i].b); g_gc[i].b = b; g_gc[i].w = w; g_gc[i].hh = hh; return; }
    int i = g_gcn < 8 ? g_gcn++ : (g_gcr++ % 8); if (g_gc[i].b && g_gc[i].b != g_g.bmp) DeleteObject(g_gc[i].b); g_gc[i].h = h; g_gc[i].b = b; g_gc[i].w = w; g_gc[i].hh = hh;
}
HBITMAP anim_cached_bitmap(HWND h, int *w, int *hh) { for (int i = 0; i < g_gcn; i++) if (g_gc[i].h == h && g_gc[i].b) { *w = g_gc[i].w; *hh = g_gc[i].hh; return g_gc[i].b; } return NULL; }
static HBITMAP capture_win(HWND h, int *bw, int *bh) {
    RECT r; if (!GetWindowRect(h, &r)) return NULL; int w = r.right - r.left, hh = r.bottom - r.top; if (w < 8 || hh < 8 || w > 4000 || hh > 4000) return NULL;
    HDC dc = GetDC(NULL), mem = CreateCompatibleDC(dc); HBITMAP b = CreateCompatibleBitmap(dc, w, hh); HGDIOBJ o = SelectObject(mem, b);
    BOOL ok = PrintWindow(h, mem, 0) || PrintWindow(h, mem, 1); SelectObject(mem, o); DeleteDC(mem); ReleaseDC(NULL, dc);
    if (!ok) { DeleteObject(b); return NULL; } *bw = w; *bh = hh; return b;
}
void thumb_note(HWND h) {                     /* remember what the window looked like, for minimised previews */
    RECT r; if (!GetWindowRect(h, &r) || (long)(r.right - r.left) * (r.bottom - r.top) > 2600000L) return; int w, hh; HBITMAP b = capture_win(h, &w, &hh); if (b) gc_put(h, b, w, hh);
}
static void ghost_end(void) {
    if (!g_g.active) return; g_g.active = 0;
    if (g_g.w) { KillTimer(g_g.w, 1); DestroyWindow(g_g.w); }
    if (g_g.target && g_g.hid && IsWindow(g_g.target)) {
        SetLayeredWindowAttributes(g_g.target, 0, 255, LWA_ALPHA);
        if (g_g.added) { LONG_PTR ex = GetWindowLongPtrW(g_g.target, GWL_EXSTYLE); SetWindowLongPtrW(g_g.target, GWL_EXSTYLE, ex & ~(LONG_PTR)WS_EX_LAYERED); } InvalidateRect(g_g.target, NULL, TRUE);
    }
    if (g_g.own && g_g.bmp) DeleteObject(g_g.bmp); memset(&g_g, 0, sizeof g_g);
}
static LRESULT CALLBACK ghost_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc; GetClientRect(h, &rc);
        if (g_g.bmp) { HDC mem = CreateCompatibleDC(dc); HGDIOBJ o = SelectObject(mem, g_g.bmp); SetStretchBltMode(dc, COLORONCOLOR); StretchBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, g_g.bw, g_g.bh, SRCCOPY); SelectObject(mem, o); DeleteDC(mem); }
        EndPaint(h, &ps); return 0; }
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_TIMER) {
        double t = g_g.ms > 0 ? (double)(GetTickCount() - g_g.t0) / g_g.ms : 1; if (t >= 1) { ghost_end(); return 0; }
        double e, u = t - 1; if (g_g.bounce) e = 1 + 2.70158 * u * u * u + 1.70158 * u * u; else e = 1 - (1 - t) * (1 - t) * (1 - t);
        RECT a = g_g.from, b = g_g.to, r; r.left = a.left + (int)((b.left - a.left) * e); r.top = a.top + (int)((b.top - a.top) * e); r.right = a.right + (int)((b.right - a.right) * e); r.bottom = a.bottom + (int)((b.bottom - a.bottom) * e);
        if (r.right - r.left < 24) r.right = r.left + 24; if (r.bottom - r.top < 24) r.bottom = r.top + 24; double ee = e < 0 ? 0 : (e > 1 ? 1 : e);
        SetWindowPos(h, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE); SetLayeredWindowAttributes(h, 0, (BYTE)(g_g.a_from + (int)((g_g.a_to - g_g.a_from) * ee)), LWA_ALPHA); InvalidateRect(h, NULL, FALSE); return 0; }
    return DefWindowProcW(h, m, w, l);
}
static void ghost_start(HWND target, HBITMAP bmp, int bw, int bh, RECT from, RECT to, int ms, int af, int at, int bounce, int hide, int own) {
    ghost_end(); if (!bmp) return;
    if (!g_greg) { WNDCLASSW wc; memset(&wc, 0, sizeof wc); wc.lpfnWndProc = ghost_proc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"WinShellGhost"; RegisterClassW(&wc); g_greg = 1; }
    g_g.target = target; g_g.bmp = bmp; g_g.bw = bw; g_g.bh = bh; g_g.from = from; g_g.to = to; g_g.ms = ms < 40 ? 40 : ms; g_g.a_from = af; g_g.a_to = at; g_g.bounce = bounce; g_g.t0 = GetTickCount(); g_g.active = 1; g_g.own = own;
    g_g.w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"WinShellGhost", L"", WS_POPUP, from.left, from.top, from.right - from.left, from.bottom - from.top, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!g_g.w) { log_write("WARN: could not create the animation snapshot window"); if (own) DeleteObject(bmp); memset(&g_g, 0, sizeof g_g); return; }
    SetLayeredWindowAttributes(g_g.w, 0, (BYTE)af, LWA_ALPHA);
    if (hide && target && IsWindow(target)) { LONG_PTR ex = GetWindowLongPtrW(target, GWL_EXSTYLE); if (!(ex & WS_EX_LAYERED)) { SetWindowLongPtrW(target, GWL_EXSTYLE, ex | WS_EX_LAYERED); SetLayeredWindowAttributes(target, 0, 0, LWA_ALPHA); g_g.added = 1; g_g.hid = 1; } }
    ShowWindow(g_g.w, SW_SHOWNA); SetTimer(g_g.w, 1, 15, NULL);
}
static int ghost_cfg(int kind, int *ms, const char **eff) { const char *d; return cfg_bool("animations") && kind_cfg(kind, ms, eff, &d); }
static int want_bounce(const char *e) { return !strcmp(e, "pop") || cfg_bool("anim_bounce"); }
static RECT bar_slot(HWND h) { RECT tb; if (!bar_entry_rect(h, &tb)) tb = bar_rect(); if (tb.right - tb.left < 24) tb.right = tb.left + 24; if (tb.bottom - tb.top < 24) tb.bottom = tb.top + 24; return tb; }

void anim_minimize(HWND h) {
    RECT r; int ms, bw, bh; const char *e;
    if (!ghost_cfg(K_MIN, &ms, &e) || !usable(h, &r)) { ShowWindow(h, SW_MINIMIZE); return; }
    HBITMAP b = capture_win(h, &bw, &bh); if (!b) { ShowWindow(h, SW_MINIMIZE); return; }
    gc_put(h, b, bw, bh); int fade = !strcmp(e, "fade");
    ShowWindow(h, SW_MINIMIZE);                                   /* the real window leaves at once and keeps its size */
    ghost_start(h, b, bw, bh, r, fade ? r : bar_slot(h), ms, 255, fade ? 0 : 70, want_bounce(e), 0, 0);
}
void anim_maximize(HWND h) {
    RECT r, wk = work_rect(); int ms, bw, bh; const char *e;
    if (!ghost_cfg(K_MAX, &ms, &e) || !usable(h, &r) || IsZoomed(h)) { ShowWindow(h, SW_MAXIMIZE); return; }
    HBITMAP b = capture_win(h, &bw, &bh); if (!b) { ShowWindow(h, SW_MAXIMIZE); return; }
    gc_put(h, b, bw, bh); int fade = !strcmp(e, "fade");
    ghost_start(h, b, bw, bh, r, fade ? r : wk, ms, 255, fade ? 0 : 255, want_bounce(e), !fade, 0);
    ShowWindow(h, SW_MAXIMIZE);                                   /* normal position is stored = where the button was clicked */
}
void anim_restore(HWND h) {
    int ms, bw, bh; const char *e; RECT r, from; int on = ghost_cfg(K_REST, &ms, &e);
    if (IsIconic(h)) {
        HBITMAP b = on ? anim_cached_bitmap(h, &bw, &bh) : NULL; ShowWindow(h, SW_RESTORE);
        if (!b || !GetWindowRect(h, &r) || r.right - r.left < 40) return; int fade = !strcmp(e, "fade");
        ghost_start(h, b, bw, bh, fade ? r : bar_slot(h), r, ms, fade ? 0 : 70, 255, want_bounce(e), !fade, 0);
    } else if (IsZoomed(h)) {
        if (!on || !GetWindowRect(h, &from)) { ShowWindow(h, SW_RESTORE); return; }
        HBITMAP b = capture_win(h, &bw, &bh); ShowWindow(h, SW_RESTORE);
        if (!b || !GetWindowRect(h, &r)) { if (b) DeleteObject(b); return; } int fade = !strcmp(e, "fade");
        ghost_start(h, b, bw, bh, fade ? r : from, r, ms, 255, fade ? 0 : 255, want_bounce(e), !fade, 1);
    } else ShowWindow(h, SW_RESTORE);
}
