/* Win32 window backdrops: the DWM material behind the window and the per-pixel
 * alpha that lets it show through. The translucent mode changes only the
 * background alpha; the components stay opaque. Check the native window's
 * caption style, layered bounds, corner region and resize hit targets too.
 *   cui_test_backdrop_win32
 * The backdrop type is read back with DwmGetWindowAttribute; a system without it
 * reports -1 and the material checks allow that. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dwmapi.h>
#include <cui/cui_app.h>

#include <stdio.h>
#include <stdlib.h>

static int failures;

static void expect(bool ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "fail", what);
    if (!ok) failures++;
}

static int cui__backdrop_type(HWND hwnd) {
    int value = -1;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, 38 /* DWMWA_SYSTEMBACKDROP_TYPE */, &value, sizeof value))) return value;
    return -1;
}

static int cui__legacy_mica(HWND hwnd) {
    BOOL value = FALSE;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, 1029 /* legacy Mica */, &value, sizeof value))) return value != FALSE;
    return -1;
}

static bool cui__is_layered(HWND hwnd) { return (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_LAYERED) != 0; }

static bool cui__step(cui_app *app) {
    if (!cui_app_frame(app)) return false;
    cui_ctx *ui = cui_app_ui(app);
    cui_label(ui, "backdrop test");
    cui_request_wakeup(ui, 0.02f);
    return true;
}

static void cui__settle(cui_app *app) {
    int n = 0;
    while (n++ < 10 && cui__step(app)) {}
}

/* The alpha of the frame's top-left background pixel, or -1 when it cannot be read. */
static int cui__frame_alpha(cui_app *app) {
    cui_vec2 size = cui_app_size(app);
    int w = (int)(size.x * cui_dpi_scale(cui_app_ui(app)) + 0.5f);
    int h = (int)(size.y * cui_dpi_scale(cui_app_ui(app)) + 0.5f);
    if (w <= 0 || h <= 0) return -1;
    uint8_t *pixels = malloc((size_t)w * (size_t)h * 4);
    if (!pixels) return -1;
    int alpha = cui_app_screenshot(app, pixels, w, h) ? pixels[3] : -1;
    free(pixels);
    return alpha;
}

static RECT cui__client_in_screen(HWND hwnd) {
    RECT r = {0};
    GetClientRect(hwnd, &r);
    MapWindowPoints(hwnd, NULL, (POINT *)&r, 2);
    return r;
}

static LRESULT cui__backdrop_hit(HWND hwnd, LONG x, LONG y) {
    return SendMessageW(hwnd, WM_NCHITTEST, 0, MAKELPARAM((SHORT)x, (SHORT)y));
}

static void cui__check_layered_frame(HWND hwnd) {
    RECT client = cui__client_in_screen(hwnd), outer;
    expect(GetWindowRect(hwnd, &outer) && EqualRect(&client, &outer), "layered content fills the entire window");
    LONG x = (client.left + client.right) / 2, y = (client.top + client.bottom) / 2;
    expect(cui__backdrop_hit(hwnd, x, y) == HTCLIENT, "layered content hits as client");
    expect(cui__backdrop_hit(hwnd, x, client.top) == HTTOP &&
           cui__backdrop_hit(hwnd, x, client.bottom - 1) == HTBOTTOM &&
           cui__backdrop_hit(hwnd, client.left, y) == HTLEFT &&
           cui__backdrop_hit(hwnd, client.right - 1, y) == HTRIGHT, "all four layered edges still resize");

    HRGN clip = CreateRectRgn(0, 0, 0, 0);
    LONG w = client.right - client.left, h = client.bottom - client.top;
    expect(clip && GetWindowRgn(hwnd, clip) == COMPLEXREGION &&
           !PtInRegion(clip, 0, 0) && !PtInRegion(clip, w - 1, 0) &&
           !PtInRegion(clip, 0, h - 1) && !PtInRegion(clip, w - 1, h - 1) &&
           PtInRegion(clip, w / 2, 0) && PtInRegion(clip, w - 1, h / 2), "layered corners are clipped but the region reaches the straight edges");
    if (clip) DeleteObject(clip);
}

static void cui__check_opaque(cui_app *app, HWND hwnd) {
    expect(cui_app_backdrop(app) == CUI_BACKDROP_NONE, "opaque mode is the active backdrop");
    expect(!cui__is_layered(hwnd), "opaque mode is not layered");
    int type = cui__backdrop_type(hwnd);
    /* AUTO is also opaque in the client when no material was enabled. */
    expect(type == -1 || type == 0 || type == 1, "opaque mode leaves the DWM material off");
    expect(cui__frame_alpha(app) == 255, "opaque mode clears to alpha 255");
}

static void cui__check_material(cui_app *app, HWND hwnd, cui_window_backdrop role, int expected_type) {
    uint8_t exact = cui_app_set_backdrop(app, role);
    cui__settle(app);
    printf("role %d: exact=%u, DWM type=%d\n", (int)role, (unsigned)exact, cui__backdrop_type(hwnd));
    if (!exact) {
        cui__check_opaque(app, hwnd);
        return;
    }
    expect(cui_app_backdrop(app) == role, "the requested material is active");
    expect(!cui__is_layered(hwnd), "a DWM material is not layered");
    int type = cui__backdrop_type(hwnd);
    expect(type == -1 || type == expected_type, "the DWM backdrop type matches the requested role");
    expect(cui__frame_alpha(app) == 0, "the material clears the frame background to alpha 0");
    expect((GetWindowLongW(hwnd, GWL_STYLE) & WS_CAPTION) == WS_CAPTION, "a system title bar stays on a DWM material");
}

/* Translucency needs no DWM material. Test it independently, including fallback
 * with a renderer that does not support alpha. */
static void cui__check_translucent(cui_app *app, HWND hwnd) {
    RECT before = cui__client_in_screen(hwnd);
    cui_app_set_opacity(app, 191);   /* store it before switching to translucent */
    uint8_t exact = cui_app_set_backdrop(app, CUI_BACKDROP_TRANSLUCENT);
    cui__settle(app);
    if (!exact) {
        expect(!cui_app_is_software(app), "software can apply translucency without a DWM material");
        cui__check_opaque(app, hwnd);
        return;
    }
    expect(cui_app_backdrop(app) == CUI_BACKDROP_TRANSLUCENT, "the translucent mode is the active backdrop");
    expect(cui__is_layered(hwnd), "the translucent mode uses a layered window for its per-pixel alpha");
    cui__check_layered_frame(hwnd);
    RECT in = cui__client_in_screen(hwnd);
    expect(EqualRect(&before, &in), "entering a layered mode preserves the content size and position");
    int type = cui__backdrop_type(hwnd);
    printf("translucent DWM backdrop type: %d\n", type);
    expect(type == -1 || type == 1, "the translucent mode leaves the DWM material off");
    int alpha = cui__frame_alpha(app);
    printf("background alpha at 191: %d\n", alpha);
    expect(alpha == 191, "opacity 191 gives the background alpha 191");

    cui_app_set_opacity(app, 255);
    cui__settle(app);
    alpha = cui__frame_alpha(app);
    printf("background alpha at 255: %d\n", alpha);
    expect(alpha == 255, "opacity 255 leaves the background opaque");

    expect(cui_app_set_backdrop(app, CUI_BACKDROP_NONE) == 1, "switching to opaque succeeds");
    cui__settle(app);
    cui__check_opaque(app, hwnd);
    in = cui__client_in_screen(hwnd);
    expect(EqualRect(&before, &in), "returning to the native frame preserves the content size and position");
    HRGN clip = CreateRectRgn(0, 0, 0, 0);
    expect(clip && GetWindowRgn(hwnd, clip) == ERROR, "returning to the native frame removes the layered corner region");
    if (clip) DeleteObject(clip);
}

static void cui__check_work_area(HWND hwnd) {
    MONITORINFO mi = { .cbSize = sizeof mi };
    RECT in = cui__client_in_screen(hwnd);
    expect(IsZoomed(hwnd) && GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi) &&
           EqualRect(&in, &mi.rcWork), "maximized content fills the work area without covering the taskbar");
    expect(cui__backdrop_hit(hwnd, (in.left + in.right) / 2, in.top) == HTCLIENT, "maximized top edge does not resize");
    if (cui__is_layered(hwnd)) {
        HRGN clip = CreateRectRgn(0, 0, 0, 0);
        expect(clip && GetWindowRgn(hwnd, clip) != COMPLEXREGION, "maximized layered windows are not clipped to rounded corners");
        if (clip) DeleteObject(clip);
    }
}

static void cui__check_custom_backdrops(void) {
    cui_app *app = cui_app_create_with_backdrop(&(cui_app_desc){
        .title = "CUI custom backdrop test", .width = 420, .height = 300, .custom_title_bar = true,
    }, CUI_BACKDROP_BLUR, 191);
    expect(app != NULL, "create a backdrop with a custom title bar");
    if (!app) return;
    HWND hwnd = cui_app_native_window(app);
    cui__settle(app);
    RECT before = cui__client_in_screen(hwnd);
    bool blur = cui_app_backdrop(app) == CUI_BACKDROP_BLUR;
    if (blur) {
        expect((GetWindowLongW(hwnd, GWL_STYLE) & WS_CAPTION) != WS_CAPTION, "DWM glass cannot draw a duplicate caption on a custom bar");
        cui_app_maximize(app);
        cui__settle(app);
        cui__check_work_area(hwnd);
    } else {
        puts("custom caption on DWM glass: not exercised (blur unavailable)");
        cui_app_maximize(app);
        cui__settle(app);
    }
    if (cui_app_set_backdrop(app, CUI_BACKDROP_TRANSLUCENT)) {
        cui__settle(app);
        cui__check_work_area(hwnd);
        cui_app_restore(app);
        cui__settle(app);
        cui__check_layered_frame(hwnd);
        RECT in = cui__client_in_screen(hwnd);
        expect(EqualRect(&before, &in), "switching backdrops while maximized preserves the restore rectangle");
        cui_app_maximize(app);
        cui__settle(app);
        cui__check_work_area(hwnd);
    } else {
        puts("layered custom frame: not exercised (translucency unavailable)");
        cui_app_restore(app);
        cui__settle(app);
    }
    if (blur) {
        expect(cui_app_set_backdrop(app, CUI_BACKDROP_BLUR), "switch back to glass at runtime");
        expect((GetWindowLongW(hwnd, GWL_STYLE) & WS_CAPTION) != WS_CAPTION, "a custom title bar stays captionless after changing roles");
        cui__settle(app);
        cui__check_work_area(hwnd);
    }
    cui_app_destroy(app);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    expect(cui_app_set_backdrop(NULL, CUI_BACKDROP_NONE) == 0, "setting a role with no running app fails");
    cui_app *app = cui_app_create_with_backdrop(&(cui_app_desc){
        .title = "CUI backdrop test", .width = 420, .height = 300, .hidden = true,
    }, CUI_BACKDROP_WINDOW, 0);
    if (!app) { printf("fail: create a window with a window material\n"); return 1; }
    HWND hwnd = cui_app_native_window(app);
    cui__settle(app);
    printf("renderer: %s\n", cui_app_is_software(app) ? "software" : "gpu/opengl");
    cui_window_backdrop initial = cui_app_backdrop(app);
    expect(initial == CUI_BACKDROP_WINDOW || initial == CUI_BACKDROP_NONE, "startup reports the applied role or opaque fallback");
    expect(cui_app_set_backdrop(NULL, INT32_MAX) == 0, "an unknown role is rejected through the current-app shorthand");
    expect(cui_app_backdrop(NULL) == initial, "an unknown role leaves the active role alone");
    if (initial == CUI_BACKDROP_WINDOW) {
        int type = cui__backdrop_type(hwnd);
        expect(type == -1 || type == 2, "the startup window material is Mica");
        expect(cui__frame_alpha(app) == 0, "startup Mica clears to alpha 0");
    } else {
        cui__check_opaque(app, hwnd);
    }
    int mica = cui__legacy_mica(hwnd);
    expect(cui_app_set_backdrop(app, CUI_BACKDROP_NONE) == 1, "switching from the window material to opaque succeeds");
    cui__settle(app);
    cui__check_opaque(app, hwnd);
    if (mica == 1) expect(cui__legacy_mica(hwnd) == 0, "leaving Mica clears the legacy attribute");
    else printf("legacy Mica readback: not exercised\n");

    cui__check_material(app, hwnd, CUI_BACKDROP_SIDEBAR, 4);
    cui__check_material(app, hwnd, CUI_BACKDROP_BLUR, 3);
    cui__check_material(app, hwnd, CUI_BACKDROP_POPOVER, 3);

    RECT before_blur = cui__client_in_screen(hwnd);
    bool always_applied = cui_app_set_backdrop(app, CUI_BACKDROP_BLUR_ALWAYS);
    cui__settle(app);
    if (always_applied) {
        expect(cui_app_backdrop(app) == CUI_BACKDROP_BLUR_ALWAYS, "the always-on blur is active");
        int type = cui__backdrop_type(hwnd);
        expect(type == -1 || type == 1, "the always-on blur leaves the DWM material off");
        expect(cui__is_layered(hwnd), "the always-on blur uses a layered window for its per-pixel alpha");
        cui__check_layered_frame(hwnd);
        expect(cui__frame_alpha(app) == 0, "the always-on blur clears the frame background to alpha 0");
        RECT in = cui__client_in_screen(hwnd);
        expect(EqualRect(&before_blur, &in), "switching from a system frame to layered blur preserves the content size and position");
    } else {
        cui__check_opaque(app, hwnd);
    }

    /* The DIB that carries the frame's alpha is remade when the window grows;
     * before that it kept its first size and the next frame overran it. */
    cui_vec2 before = cui_app_size(app);
    cui_app_set_size(app, (int)before.x + 80, (int)before.y + 120);
    cui__settle(app);
    cui_vec2 grown = cui_app_size(app);
    printf("size before growing: %.0fx%.0f, after: %.0fx%.0f\n", before.x, before.y, grown.x, grown.y);
    expect(grown.x > before.x || grown.y > before.y, "the alpha surface follows a larger window");

    cui__check_translucent(app, hwnd);

    cui_app_destroy(app);
    cui__check_custom_backdrops();
    printf("%d failures\n", failures);
    return failures ? 1 : 0;
}
