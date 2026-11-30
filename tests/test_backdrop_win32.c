/* Win32 window backdrops: the DWM material behind the window and the per-pixel
 * alpha that lets it show through. The translucent mode changes only the
 * background alpha; the components stay opaque. A layered window has no system
 * title bar, border or shadow; cui_test_title_bar_win32 covers cui_title_bar,
 * which an app draws in these modes.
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

/* Translucency needs no DWM material, so these checks also run on systems where
 * the window material is unavailable. */
static void cui__check_translucent(cui_app *app, HWND hwnd) {
    cui_app_set_backdrop(app, CUI_BACKDROP_TRANSLUCENT);
    cui_app_set_opacity(app, 191);
    cui__settle(app);
    expect(cui_app_backdrop(app) == CUI_BACKDROP_TRANSLUCENT, "the translucent mode is the active backdrop");
    expect(cui__is_layered(hwnd), "the translucent mode uses a layered window for its per-pixel alpha");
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

    cui_app_set_backdrop(app, CUI_BACKDROP_NONE);
    cui__settle(app);
    expect(!cui__is_layered(hwnd), "opaque mode removes the layered style");
    type = cui__backdrop_type(hwnd);
    printf("opaque DWM backdrop type: %d\n", type);
    expect(type == -1 || type == 1, "opaque mode sets DWMWA_SYSTEMBACKDROP_TYPE to NONE");
    expect(cui_app_backdrop(app) == CUI_BACKDROP_NONE, "opaque mode is the active backdrop");
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    cui_app *app = cui_app_create(&(cui_app_desc){
        .title = "CUI backdrop test", .width = 420, .height = 300,
        .hidden = true, .custom_title_bar = false, .backdrop = CUI_BACKDROP_WINDOW,
    });
    if (!app) { printf("fail: create a window with a window material\n"); return 1; }
    HWND hwnd = cui_app_native_window(app);
    cui__settle(app);
    printf("renderer: %s\n", cui_app_is_software(app) ? "software" : "gpu/opengl");
    if (cui_app_backdrop(app) != CUI_BACKDROP_WINDOW) {
        /* A GPU swapchain cannot show a backdrop and a system without DWM
         * materials reports the opaque fallback. */
        printf("window materials unavailable: testing the fallback\n");
        expect(cui_app_backdrop(app) == CUI_BACKDROP_NONE, "the fallback reports CUI_BACKDROP_NONE");
        expect(!cui__is_layered(hwnd), "the fallback window is not layered");
        int fallback_type = cui__backdrop_type(hwnd);
        expect(fallback_type == -1 || fallback_type == 1, "the fallback leaves the DWM material off");
        int fallback_alpha = cui__frame_alpha(app);
        printf("fallback frame background alpha: %d\n", fallback_alpha);
        expect(fallback_alpha == 255, "the fallback frame background is opaque");
        /* Translucency does not depend on a DWM material; only a renderer that
         * cannot present per-pixel alpha rejects it. */
        bool applied = cui_app_set_backdrop(app, CUI_BACKDROP_TRANSLUCENT);
        cui__settle(app);
        if (applied) {
            expect(cui_app_backdrop(app) == CUI_BACKDROP_TRANSLUCENT, "translucent applies without a window material");
            expect(cui__is_layered(hwnd), "translucent applies a layered window without a window material");
            cui__check_translucent(app, hwnd);
        } else {
            expect(cui_app_backdrop(app) == CUI_BACKDROP_NONE, "the fallback keeps CUI_BACKDROP_NONE");
            expect(!cui__is_layered(hwnd), "the fallback translucent window is not layered");
        }
        cui_app_destroy(app);
        printf("%d failures\n", failures);
        return failures ? 1 : 0;
    }

    expect(!cui__is_layered(hwnd), "the window material keeps the window non-layered");
    int type = cui__backdrop_type(hwnd);
    printf("window DWM backdrop type: %d\n", type);
    expect(type == -1 || type == 2, "the window material sets DWMWA_SYSTEMBACKDROP_TYPE to MAINWINDOW");
    if (type == 2) expect(cui_app_backdrop(app) == CUI_BACKDROP_WINDOW, "the window material is the active backdrop");

    int alpha = cui__frame_alpha(app);
    printf("frame background alpha: %d\n", alpha);
    if (type == 2) expect(alpha == 0, "the window material clears the frame background to alpha 0");
    else printf("DWM material unavailable: alpha check skipped\n");

    bool exact = cui_app_set_backdrop(app, CUI_BACKDROP_SIDEBAR);
    cui__settle(app);
    type = cui__backdrop_type(hwnd);
    printf("sidebar DWM backdrop type: %d\n", type);
    expect(type == -1 || type == 4, "the sidebar material sets DWMWA_SYSTEMBACKDROP_TYPE to TABBEDWINDOW");
    if (type == 4) expect(exact && cui_app_backdrop(app) == CUI_BACKDROP_SIDEBAR, "the sidebar material is the active backdrop");

    bool applied_blur = cui_app_set_backdrop(app, CUI_BACKDROP_BLUR);
    cui__settle(app);
    type = cui__backdrop_type(hwnd);
    printf("blur DWM backdrop type: %d\n", type);
    alpha = cui__frame_alpha(app);
    printf("blur frame background alpha: %d\n", alpha);
    if (applied_blur) {
        expect(type == -1 || type == 3, "blur sets DWMWA_SYSTEMBACKDROP_TYPE to TRANSIENTWINDOW");
        expect(cui_app_backdrop(app) == CUI_BACKDROP_BLUR, "blur is the active backdrop");
        expect(alpha == 0, "blur clears the frame background to alpha 0");
    } else {
        expect(cui_app_backdrop(app) == CUI_BACKDROP_NONE, "blur falls back to the opaque backdrop");
        expect(type == -1 || type == 1, "the blur fallback leaves the DWM material off");
        expect(alpha == 255, "the blur fallback is opaque");
    }

    cui_app_set_backdrop(app, CUI_BACKDROP_POPOVER);
    cui__settle(app);
    type = cui__backdrop_type(hwnd);
    printf("popover DWM backdrop type: %d\n", type);
    expect(type == -1 || type == 3, "the popover material sets DWMWA_SYSTEMBACKDROP_TYPE to TRANSIENTWINDOW");

    bool always_applied = cui_app_set_backdrop(app, CUI_BACKDROP_BLUR_ALWAYS);
    cui__settle(app);
    type = cui__backdrop_type(hwnd);
    printf("blur always DWM backdrop type: %d\n", type);
    expect(type == -1 || type == 1, "the always-on blur leaves the DWM material off");
    alpha = cui__frame_alpha(app);
    printf("always-on blur frame background alpha: %d\n", alpha);
    if (always_applied) {
        expect(cui__is_layered(hwnd), "the always-on blur uses a layered window for its per-pixel alpha");
        expect(alpha == 0, "the always-on blur clears the frame background to alpha 0");
    } else {
        expect(cui_app_backdrop(app) == CUI_BACKDROP_NONE, "the always-on blur falls back to the opaque backdrop");
        expect(!cui__is_layered(hwnd), "the always-on blur fallback removes the layered window");
        expect(alpha == 255, "the always-on blur fallback is opaque");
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
    printf("%d failures\n", failures);
    return failures ? 1 : 0;
}
