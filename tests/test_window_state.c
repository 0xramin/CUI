/* Window state and placement: opens at a saved place, moves, maximizes, minimizes and restores
 * the window, and reads its state and placement back after each step.
 *   cui_test_window_state [--custom-title-bar] [--strict-geometry] [--negative-control-mismatch]
 * --custom-title-bar runs the same steps with cui_app_desc.custom_title_bar.
 * --strict-geometry (or CUI_TEST_STRICT_GEOMETRY=1) requires the window manager to honor the
 * requested 520x380 size and coordinates (controlled free-placement desktop). Without it on
 * non-strict systems, if the window manager enforces a tiled/constrained normal slot on open
 * (either updating both cui_app_size and cui_app_placement to that slot, or on native Wayland
 * with XDG_TOPLEVEL_STATE_TILED_* reporting the tiled slot from cui_app_size while keeping the
 * requested floating size in cui_app_placement), state transitions and restore consistency are
 * still verified strictly against that WM-imposed slot instead of skipping.
 * --negative-control-mismatch shifts expected restored geometry by +19x+13 so the test must fail
 * whenever a display is available (returns 77 without a display).
 * Needs a display; without one it skips. A step the window manager does not carry out within
 * two seconds fails on Windows and macOS and is reported as skipped elsewhere (an X11 window
 * manager without EWMH, or one that cannot minimize). */
#include <cui/cui_app.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
static bool strict;   /* the system always carries out state changes */
static bool strict_geometry;
static bool negative_control;

typedef struct {
    int x, y;
    int size_w, size_h;    /* normal content size (WM slot when tiled, else requested) */
    int place_w, place_h;  /* normal saved placement size (WM slot or preserved requested size) */
    bool imposed_size;     /* WM overrode requested normal size (e.g. tiling slot) */
    bool imposed_place;    /* WM overrode requested normal position */
} test_wm_geom;

static const char *state_name(cui_window_state s) {
    return s == CUI_WINDOW_MAXIMIZED ? "maximized" : s == CUI_WINDOW_MINIMIZED ? "minimized" : "normal";
}

/* Draws one frame of the test window, without spinning while the window is minimized. */
static bool step(cui_app *app) {
    if (!cui_app_frame(app)) return false;
    cui_ctx *ui = cui_app_ui(app);
    cui_column(ui, .pad = 16) {
        cui_text(ui, "window state test");
    }
    cui_request_wakeup(ui, 0.02f);
    return true;
}

/* Runs frames for the given time. */
static void settle(cui_app *app, double seconds) {
    double until = cui_time(cui_app_ui(app)) + seconds;
    while (cui_time(cui_app_ui(app)) < until && step(app)) {}
}

/* Runs frames until the window is in the state, then lets its geometry settle. */
static bool reach(cui_app *app, cui_window_state want, const char *what) {
    double until = cui_time(cui_app_ui(app)) + 2.0;
    while (cui_app_window_state(app) != want && cui_time(cui_app_ui(app)) < until && step(app)) {}
    bool ok = cui_app_window_state(app) == want;
    if (ok) settle(app, 0.3);
    if (ok) printf("ok: %s: %s\n", what, state_name(want));
    else if (strict) { printf("fail: %s: state is %s, not %s\n", what, state_name(cui_app_window_state(app)), state_name(want)); failures++; }
    else printf("skip: %s: the window manager left the window %s\n", what, state_name(cui_app_window_state(app)));
    return ok;
}

static void expect(bool ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "fail", what);
    if (!ok) failures++;
}

static bool close_to(float a, float b) { return a - b <= 1.0f && b - a <= 1.0f; }

/* Checks the saved normal size, the place where the system reports one, and the state the
 * window opens in again: maximized also for a window minimized from maximized. */
static void expect_placement(cui_app *app, int x, int y, int w, int h, cui_window_state state, const char *what) {
    cui_window_placement p;
    expect(cui_app_placement(app, &p), "cui_app_placement");
    printf("  placement %s: %d,%d %dx%d %s%s\n", what, p.x, p.y, p.width, p.height, state_name(p.state),
           p.has_position ? "" : " (no position)");
    char line[160];
    snprintf(line, sizeof line, "%s: saved state %s", what, state_name(state));
    expect(p.state == state, line);
    snprintf(line, sizeof line, "%s: normal size %dx%d", what, w, h);
    expect(close_to((float)p.width, (float)w) && close_to((float)p.height, (float)h), line);
    if (p.has_position) {
        snprintf(line, sizeof line, "%s: normal place %d,%d", what, x, y);
        expect(close_to((float)p.x, (float)x) && close_to((float)p.y, (float)y), line);
    }
}

static void expect_size(cui_app *app, int w, int h, const char *what) {
    cui_vec2 s = cui_app_size(app);
    char line[160];
    snprintf(line, sizeof line, "%s: content %.0fx%.0f, expected %dx%d", what, s.x, s.y, w, h);
    expect(close_to(s.x, (float)w) && close_to(s.y, (float)h), line);
}

/* Distinguishes WM-enforced tiling/placement from CUI state bugs: on non-strict systems, accepts
 * a non-requested normal content size only when either live content size and normal placement
 * agree on that sane WM slot (X11/XWayland or Wayland without TILED_*), or on positionless
 * Wayland with XDG_TOPLEVEL_STATE_TILED_* where cui_app_placement() intentionally preserves the
 * requested floating normal size while cui_app_size() reports the tiled slot. Once locked on
 * initial open/settle, later transitions must preserve and restore this exact geometry. */
static void detect_wm_geometry(cui_app *app, int req_x, int req_y, int req_w, int req_h,
                               test_wm_geom *g, const char *phase) {
    if (g->imposed_size || strict || strict_geometry) return;
    if (cui_app_window_state(app) != CUI_WINDOW_NORMAL) return;
    cui_window_placement p;
    if (!cui_app_placement(app, &p) || p.state != CUI_WINDOW_NORMAL) return;
    cui_vec2 s = cui_app_size(app);
    if (s.x < 64.0f || s.y < 64.0f) return;
    if (close_to(s.x, (float)req_w) && close_to(s.y, (float)req_h)) return;
    bool placement_matches_slot = close_to(s.x, (float)p.width) && close_to(s.y, (float)p.height);
    bool placement_kept_requested = !p.has_position &&
                                    close_to((float)p.width, (float)req_w) &&
                                    close_to((float)p.height, (float)req_h);
    if (!placement_matches_slot && !placement_kept_requested) return;
    g->size_w = placement_matches_slot ? p.width : (int)(s.x + 0.5f);
    g->size_h = placement_matches_slot ? p.height : (int)(s.y + 0.5f);
    g->place_w = p.width;
    g->place_h = p.height;
    g->imposed_size = true;
    if (p.has_position && !(close_to((float)p.x, (float)req_x) && close_to((float)p.y, (float)req_y))) {
        g->x = p.x;
        g->y = p.y;
        g->imposed_place = true;
    }
    printf("note: %s: window manager enforced normal geometry %dx%d (placement %dx%d, requested %dx%d)%s; verifying restore against WM slot\n",
           phase, g->size_w, g->size_h, g->place_w, g->place_h, req_w, req_h,
           g->imposed_place ? " and fixed position" : "");
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    bool custom = false;
    const char *env_strict = getenv("CUI_TEST_STRICT_GEOMETRY");
    if (env_strict && strcmp(env_strict, "1") == 0) strict_geometry = true;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--custom-title-bar") == 0) custom = true;
        else if (strcmp(argv[i], "--strict-geometry") == 0) strict_geometry = true;
        else if (strcmp(argv[i], "--negative-control-mismatch") == 0) negative_control = true;
        else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf("Usage: cui_test_window_state [--custom-title-bar] [--strict-geometry] [--negative-control-mismatch]\n");
            return 0;
        }
    }
    const int x = 120, y = 140, w = 520, h = 380;
    cui_window_placement at = { .x = x, .y = y, .width = w, .height = h, .has_position = true };
    cui_app *app = cui_app_create(&(cui_app_desc){ .title = "CUI window state test", .placement = &at, .custom_title_bar = custom });
    if (!app) {
        fprintf(stderr, "skip: could not create app (no display?)\n");
        return negative_control ? 77 : 0;
    }
    const char *backend = cui_app_backend(app);
#if defined(_WIN32) || defined(__APPLE__)
    strict = true;   /* the system carries out state changes with every backend */
    strict_geometry = true;
#endif
    printf("backend=%s strict=%d strict_geometry=%d negative_control=%d custom_title_bar=%d\n",
           backend, strict, strict_geometry, negative_control, custom);

    test_wm_geom g = { .x = x, .y = y, .size_w = w, .size_h = h, .place_w = w, .place_h = h };
    detect_wm_geometry(app, x, y, w, h, &g, "right after opening");
    /* before the window manager has placed the window, the placement is still the saved one
     * (unless a tiling Wayland compositor already configured the slot during creation) */
    expect_placement(app, g.x, g.y, g.place_w, g.place_h, CUI_WINDOW_NORMAL, "right after opening");

    settle(app, 0.5);
    detect_wm_geometry(app, x, y, w, h, &g, "open at a saved place");
    const int check_size_w = g.size_w + (negative_control ? 19 : 0);
    const int check_size_h = g.size_h + (negative_control ? 13 : 0);
    const int check_place_w = g.place_w + (negative_control ? 19 : 0);
    const int check_place_h = g.place_h + (negative_control ? 13 : 0);
    if (reach(app, CUI_WINDOW_NORMAL, "open at a saved place")) {
        expect_size(app, check_size_w, check_size_h, "open at a saved place");
        expect_placement(app, g.x, g.y, check_place_w, check_place_h, CUI_WINDOW_NORMAL, "open at a saved place");
    }

    const int x2 = 200, y2 = 180;
    int place_x = x2, place_y = y2;
    cui_app_set_position(app, x2, y2);
    settle(app, 0.5);
    if (g.imposed_size) {
        cui_window_placement moved;
        if (cui_app_placement(app, &moved) && moved.has_position &&
            close_to((float)moved.x, (float)g.x) && close_to((float)moved.y, (float)g.y)) {
            place_x = g.x;
            place_y = g.y;
            printf("note: set_position: window manager kept enforced slot %d,%d (requested %d,%d)\n",
                   place_x, place_y, x2, y2);
        }
    }
    expect_placement(app, place_x, place_y, check_place_w, check_place_h, CUI_WINDOW_NORMAL, "set_position");

    cui_app_maximize(app);
    if (reach(app, CUI_WINDOW_MAXIMIZED, "maximize")) {
        cui_vec2 s = cui_app_size(app);
        bool grew = s.x > (float)g.size_w + 1 || s.y > (float)g.size_h + 1;
        /* SDL on X11 reports a maximize as soon as it asks for one, also when no window manager
         * runs to carry it out (Xvfb without one) */
        if (grew || strict) expect(grew, "maximize: the content grew");
        else printf("skip: maximize: reported, but the content did not grow (no window manager?)\n");
        expect_placement(app, place_x, place_y, check_place_w, check_place_h, CUI_WINDOW_MAXIMIZED, "maximized");
        cui_app_restore(app);
        if (reach(app, CUI_WINDOW_NORMAL, "restore from maximized")) {
            expect_size(app, check_size_w, check_size_h, "restore from maximized");
            expect_placement(app, place_x, place_y, check_place_w, check_place_h, CUI_WINDOW_NORMAL, "restore from maximized");
        }
    }

    cui_app_minimize(app);
    if (reach(app, CUI_WINDOW_MINIMIZED, "minimize")) {
        expect_placement(app, place_x, place_y, check_place_w, check_place_h, CUI_WINDOW_NORMAL, "minimized");
        cui_app_restore(app);
        if (reach(app, CUI_WINDOW_NORMAL, "restore from minimized")) {
            expect_size(app, check_size_w, check_size_h, "restore from minimized");
            expect_placement(app, place_x, place_y, check_place_w, check_place_h, CUI_WINDOW_NORMAL, "restore from minimized");
        }
    }

    /* restoring a window that was minimized from maximized brings it back maximized */
    cui_app_maximize(app);
    if (reach(app, CUI_WINDOW_MAXIMIZED, "maximize again")) {
        cui_app_minimize(app);
        if (reach(app, CUI_WINDOW_MINIMIZED, "minimize a maximized window")) {
            expect_placement(app, place_x, place_y, check_place_w, check_place_h, CUI_WINDOW_MAXIMIZED, "minimized from maximized");
            cui_app_restore(app);
            reach(app, CUI_WINDOW_MAXIMIZED, "restore to maximized");
        }
        cui_app_restore(app);
        reach(app, CUI_WINDOW_NORMAL, "restore to normal");
        /* a restore takes effect at once: minimized right after it, before the next frame, the
         * window opens normal again, not maximized */
        cui_app_maximize(app);
        if (reach(app, CUI_WINDOW_MAXIMIZED, "maximize before a restore and minimize")) {
            cui_app_restore(app);
            cui_app_minimize(app);
            if (reach(app, CUI_WINDOW_MINIMIZED, "minimize right after a restore")) {
                expect_placement(app, place_x, place_y, check_place_w, check_place_h, CUI_WINDOW_NORMAL, "minimized right after a restore");
                cui_app_restore(app);
                reach(app, CUI_WINDOW_NORMAL, "restore after minimizing right after a restore");
            }
        }
        /* and a maximize between them, all before a frame: the window comes back maximized */
        cui_app_restore(app);
        cui_app_maximize(app);
        cui_app_minimize(app);
        if (reach(app, CUI_WINDOW_MINIMIZED, "minimize right after a restore and a maximize")) {
            expect_placement(app, place_x, place_y, check_place_w, check_place_h, CUI_WINDOW_MAXIMIZED, "minimized right after a restore and a maximize");
            cui_app_restore(app);
            reach(app, CUI_WINDOW_MAXIMIZED, "restore to maximized after a restore and a maximize");
            cui_app_restore(app);
            reach(app, CUI_WINDOW_NORMAL, "restore to normal after a restore and a maximize");
        }
    }
    cui_app_destroy(app);

    /* a window saved maximized opens maximized and restores to its saved size, also when the app
     * maximizes it as well right after cui_app_create, as an app that opens maximized does */
    at.state = CUI_WINDOW_MAXIMIZED;
    app = cui_app_create(&(cui_app_desc){ .title = "CUI window state test", .placement = &at, .custom_title_bar = custom });
    expect(app != NULL, "open maximized: window created");
    if (app) {
        cui_app_maximize(app);
        if (reach(app, CUI_WINDOW_MAXIMIZED, "open maximized")) {
            const int max_saved_w = w + (negative_control ? 19 : 0);
            const int max_saved_h = h + (negative_control ? 13 : 0);
            expect_placement(app, x, y, max_saved_w, max_saved_h, CUI_WINDOW_MAXIMIZED, "open maximized");
            cui_app_restore(app);
            if (reach(app, CUI_WINDOW_NORMAL, "restore after opening maximized")) {
                expect_size(app, check_size_w, check_size_h, "restore after opening maximized");
                expect_placement(app, g.imposed_place ? g.x : x, g.imposed_place ? g.y : y,
                                 check_place_w, check_place_h, CUI_WINDOW_NORMAL, "restore after opening maximized");
            }
        }
        cui_app_destroy(app);
    }

    /* a restore right after cui_app_create wins over the saved maximized state */
    app = cui_app_create(&(cui_app_desc){ .title = "CUI window state test", .placement = &at, .custom_title_bar = custom });
    expect(app != NULL, "restore before the first frame: window created");
    if (app) {
        cui_app_restore(app);
        if (reach(app, CUI_WINDOW_NORMAL, "restore before the first frame")) {
            settle(app, 0.5);
            expect(cui_app_window_state(app) == CUI_WINDOW_NORMAL, "restore before the first frame: still normal after frames");
        }
        cui_app_destroy(app);
    }

    printf("%s: %d failed\n", failures ? "FAILED" : "passed", failures);
    return failures ? 1 : 0;
}
