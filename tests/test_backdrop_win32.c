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
}

/* Translucency needs no DWM material. Test it independently, including fallback
 * with a renderer that does not support alpha. */
static void cui__check_translucent(cui_app *app, HWND hwnd) {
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

    bool always_applied = cui_app_set_backdrop(app, CUI_BACKDROP_BLUR_ALWAYS);
    cui__settle(app);
    if (always_applied) {
        expect(cui_app_backdrop(app) == CUI_BACKDROP_BLUR_ALWAYS, "the always-on blur is active");
        int type = cui__backdrop_type(hwnd);
        expect(type == -1 || type == 1, "the always-on blur leaves the DWM material off");
        expect(cui__is_layered(hwnd), "the always-on blur uses a layered window for its per-pixel alpha");
        expect(cui__frame_alpha(app) == 0, "the always-on blur clears the frame background to alpha 0");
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
    printf("%d failures\n", failures);
    return failures ? 1 : 0;
}
