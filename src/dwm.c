/* Desktop Window Manager options: backdrop, blur, dark mode, rounded corners, caption / border colours
 * and shadows for WinShell's windows and (optionally) every program window. dwmapi.dll is loaded at run time.
 * Wine ignores most of these calls; real Windows honours them. */
#include "app.h"
#include <string.h>

typedef LONG (WINAPI *SetAttr_t)(HWND, DWORD, const void *, DWORD);
typedef struct { DWORD flags; BOOL enable; HRGN rgn; BOOL transition; } BlurBehind;
typedef LONG (WINAPI *Blur_t)(HWND, const BlurBehind *);
typedef struct { int l, r, t, b; } Margins;
typedef LONG (WINAPI *Extend_t)(HWND, const Margins *);
static HMODULE g_dll; static SetAttr_t g_set; static Blur_t g_blur; static Extend_t g_ext; static int g_tried, g_was_on;

static int load(void) {
    if (g_tried) return g_set != NULL; g_tried = 1; g_dll = LoadLibraryW(L"dwmapi.dll"); if (!g_dll) return 0;
    g_set = (SetAttr_t)GetProcAddress(g_dll, "DwmSetWindowAttribute"); g_blur = (Blur_t)GetProcAddress(g_dll, "DwmEnableBlurBehindWindow"); g_ext = (Extend_t)GetProcAddress(g_dll, "DwmExtendFrameIntoClientArea"); return g_set != NULL;
}
static DWORD colorref_attr(const char *hex) { if (!hex[0]) return 0xFFFFFFFF; COLORREF c = c_hex(hex, 0); return c & 0xFFFFFF; }
static void one(HWND h, int ours, int on) {
    if (!h || !IsWindow(h) || !load()) return;
    DWORD dark = on && cfg_bool("dwm_dark"), corner = 0, back = 1, cap = 0xFFFFFFFF, border = 0xFFFFFFFF; const char *c = cfg_str("dwm_corners"), *b = cfg_str("dwm_backdrop");
    if (on) { corner = !strcmp(c, "round") ? 2 : (!strcmp(c, "small") ? 3 : (!strcmp(c, "square") ? 1 : 0)); back = !strcmp(b, "mica") ? 2 : (!strcmp(b, "acrylic") ? 3 : (!strcmp(b, "tabbed") ? 4 : 1)); cap = colorref_attr(cfg_str("dwm_caption_color")); border = colorref_attr(cfg_str("dwm_border_color")); }
    g_set(h, 20, &dark, 4); g_set(h, 33, &corner, 4); g_set(h, 34, &border, 4); g_set(h, 35, &cap, 4); g_set(h, 38, &back, 4);
    if (ours) {
        if (g_blur) { BlurBehind bb; memset(&bb, 0, sizeof bb); bb.flags = 1; bb.enable = on && cfg_bool("dwm_blur"); g_blur(h, &bb); }
        if (g_ext) { Margins m = { 0, 0, 0, 0 }; if (on && cfg_bool("dwm_shadows")) { m.l = m.r = m.t = m.b = 1; } g_ext(h, &m); }
    }
}
static BOOL CALLBACK app_cb(HWND h, LPARAM lp) {
    if (!IsWindowVisible(h) || GetWindow(h, GW_OWNER)) return TRUE; LONG_PTR st = GetWindowLongPtrW(h, GWL_STYLE); if ((st & WS_CAPTION) != WS_CAPTION) return TRUE;
    wchar_t cls[64]; GetClassNameW(h, cls, 64); if (!wcsncmp(cls, L"WinShell", 8)) return TRUE; DWORD pid = 0; GetWindowThreadProcessId(h, &pid); if (pid == GetCurrentProcessId()) return TRUE; one(h, 0, (int)lp); return TRUE;
}
void dwm_apply(void) {
    int on = cfg_bool("dwm_enabled"); if (!on && !g_was_on) return; g_was_on = on;
    one(bar_hwnd(), 1, on); one(start_hwnd(), 1, on); one(settings_hwnd(), 1, on); one(editor_hwnd(), 1, on); one(preview_hwnd(), 1, on);
    if (cfg_bool("dwm_apply_apps") || !on) EnumWindows(app_cb, on && cfg_bool("dwm_apply_apps"));
}
void dwm_tick(void) { static int n; if (!cfg_bool("dwm_enabled") || !cfg_bool("dwm_apply_apps")) return; if (++n % 50 == 0) EnumWindows(app_cb, 1); }
