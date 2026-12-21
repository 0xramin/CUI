/* Window state and placement: opens at a saved place, moves, maximizes, minimizes and restores
 * the window, and reads its state and placement back after each step.
 *   cui_test_window_state [--custom-title-bar]
 * --custom-title-bar runs the same steps with cui_app_desc.custom_title_bar.
 * Needs a display; without one it skips. A step the window manager does not carry out within
 * two seconds fails on Windows and macOS and is reported as skipped elsewhere (an X11 window
 * manager without EWMH, or one that cannot minimize).
 * A tiling window manager gives a window a slot instead of the size it asks for. When the window
 * opens at another size than its own, the test opens one that asks for a third size: if that one
 * gets the same size, it is the slot, and the window must come back to it instead of its own size.
 * If not, the size is wrong and the test fails. */
#include <cui/cui_app.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
static bool strict;       /* the system always carries out state changes */
static cui_vec2 slot;     /* the content size a tiling window manager gives every window; 0x0 without one */
static bool slot_saved;   /* the placement holds the slot, not the size asked for (see learn_slot) */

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

static bool has_size(cui_vec2 s, float w, float h) { return close_to(s.x, w) && close_to(s.y, h); }

static cui_app *open_window(const cui_window_placement *at, bool custom) {
    return cui_app_create(&(cui_app_desc){ .title = "CUI window state test", .placement = at, .custom_title_bar = custom });
}

/* Called while the window has another size than it asked for: finds out whether a window that asks
 * for a third size gets the same one, and opens the window again. */
static cui_app *find_slot(cui_app *app, const cui_window_placement *at, bool custom) {
    cui_vec2 got = cui_app_size(app);
    cui_app_destroy(app);
    cui_app *other = cui_app_create(&(cui_app_desc){ .title = "CUI window state test: a third size", .width = 400, .height = 300, .custom_title_bar = custom });
    if (other) {
        settle(other, 0.5);
        cui_vec2 s = cui_app_size(other);
        if (has_size(s, got.x, got.y) && !has_size(s, 400, 300)) slot = s;
    }
    app = open_window(at, custom);
    if (other) cui_app_destroy(other);   /* only now: an X server without clients may restart */
    if (slot.x > 0) printf("note: the window manager tiles: every window gets %.0fx%.0f\n", slot.x, slot.y);
    else printf("note: the window opened at %.0fx%.0f, and the window manager does not tile\n", got.x, got.y);
    return app;
}

/* Looks at what the placement holds after the window got its size. The backends differ in what they save for a
 * tiled window: X11 the slot, Wayland the size the window asked for if the compositor says that
 * the window is tiled, else the slot. Later checks expect the one found here. */
static void learn_slot(cui_app *app) {
    cui_window_placement p;
    slot_saved = slot.x > 0 && cui_app_placement(app, &p) && has_size(slot, (float)p.width, (float)p.height);
}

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
    if (slot_saved) { w = (int)(slot.x + 0.5f); h = (int)(slot.y + 0.5f); }
    snprintf(line, sizeof line, "%s: normal size %dx%d", what, w, h);
    expect(close_to((float)p.width, (float)w) && close_to((float)p.height, (float)h), line);
    if (p.has_position) {
        snprintf(line, sizeof line, "%s: normal place %d,%d", what, x, y);
        bool there = close_to((float)p.x, (float)x) && close_to((float)p.y, (float)y);
        if (there || slot.x <= 0) expect(there, line);
        else printf("skip: %s: the window manager tiles the window and placed it at %d,%d\n", line, p.x, p.y);
    }
}

static void expect_size(cui_app *app, int w, int h, const char *what) {
    cui_vec2 s = cui_app_size(app);
    if (slot.x > 0) { w = (int)(slot.x + 0.5f); h = (int)(slot.y + 0.5f); }
    char line[160];
    snprintf(line, sizeof line, "%s: content %.0fx%.0f, expected %dx%d", what, s.x, s.y, w, h);
    expect(has_size(s, (float)w, (float)h), line);
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    bool custom = argc > 1 && strcmp(argv[1], "--custom-title-bar") == 0;
    const int x = 120, y = 140, w = 520, h = 380;
    cui_window_placement at = { .x = x, .y = y, .width = w, .height = h, .has_position = true };
    cui_app *app = open_window(&at, custom);
    if (!app) {
        fprintf(stderr, "skip: could not create app (no display?)\n");
        return 0;
    }
    const char *backend = cui_app_backend(app);
#if defined(_WIN32) || defined(__APPLE__)
    strict = true;   /* the system carries out state changes with every backend */
#endif
    printf("backend=%s strict=%d custom_title_bar=%d\n", backend, strict, custom);
    /* before the window manager has placed the window, the placement is still the saved one; only
     * a Wayland compositor gives the window a slot as it is created */
    if (!strict && !has_size(cui_app_size(app), (float)w, (float)h)) app = find_slot(app, &at, custom);
    if (app) {
        learn_slot(app);
        expect_placement(app, x, y, w, h, CUI_WINDOW_NORMAL, "right after opening");
        settle(app, 0.5);
        if (!strict && slot.x <= 0 && !has_size(cui_app_size(app), (float)w, (float)h)) {
            app = find_slot(app, &at, custom);
            if (app) settle(app, 0.5);
        }
    }
    if (!app) {
        printf("fail: could not open the window again\n");
        return 1;
    }
    learn_slot(app);
    if (reach(app, CUI_WINDOW_NORMAL, "open at a saved place")) {
        expect_size(app, w, h, "open at a saved place");
        expect_placement(app, x, y, w, h, CUI_WINDOW_NORMAL, "open at a saved place");
    }

    const int x2 = 200, y2 = 180;
    cui_app_set_position(app, x2, y2);
    settle(app, 0.5);
    expect_placement(app, x2, y2, w, h, CUI_WINDOW_NORMAL, "set_position");

    cui_app_maximize(app);
    if (reach(app, CUI_WINDOW_MAXIMIZED, "maximize")) {
        cui_vec2 s = cui_app_size(app);
        const cui_vec2 normal = slot.x > 0 ? slot : (cui_vec2){ (float)w, (float)h };
        bool grew = s.x > normal.x + 1 || s.y > normal.y + 1;
        /* SDL on X11 reports a maximize as soon as it asks for one, also when no window manager
         * runs to carry it out (Xvfb without one) */
        if (grew || strict) expect(grew, "maximize: the content grew");
        else printf("skip: maximize: reported, but the content did not grow (no window manager?)\n");
        expect_placement(app, x2, y2, w, h, CUI_WINDOW_MAXIMIZED, "maximized");
        cui_app_restore(app);
        if (reach(app, CUI_WINDOW_NORMAL, "restore from maximized")) {
            expect_size(app, w, h, "restore from maximized");
            expect_placement(app, x2, y2, w, h, CUI_WINDOW_NORMAL, "restore from maximized");
        }
    }

    cui_app_minimize(app);
    if (reach(app, CUI_WINDOW_MINIMIZED, "minimize")) {
        expect_placement(app, x2, y2, w, h, CUI_WINDOW_NORMAL, "minimized");
        cui_app_restore(app);
        if (reach(app, CUI_WINDOW_NORMAL, "restore from minimized")) {
            expect_size(app, w, h, "restore from minimized");
            expect_placement(app, x2, y2, w, h, CUI_WINDOW_NORMAL, "restore from minimized");
        }
    }

    /* restoring a window that was minimized from maximized brings it back maximized */
    cui_app_maximize(app);
    if (reach(app, CUI_WINDOW_MAXIMIZED, "maximize again")) {
        cui_app_minimize(app);
        if (reach(app, CUI_WINDOW_MINIMIZED, "minimize a maximized window")) {
            expect_placement(app, x2, y2, w, h, CUI_WINDOW_MAXIMIZED, "minimized from maximized");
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
                expect_placement(app, x2, y2, w, h, CUI_WINDOW_NORMAL, "minimized right after a restore");
                cui_app_restore(app);
                reach(app, CUI_WINDOW_NORMAL, "restore after minimizing right after a restore");
            }
        }
        /* and a maximize between them, all before a frame: the window comes back maximized */
        cui_app_restore(app);
        cui_app_maximize(app);
        cui_app_minimize(app);
        if (reach(app, CUI_WINDOW_MINIMIZED, "minimize right after a restore and a maximize")) {
            expect_placement(app, x2, y2, w, h, CUI_WINDOW_MAXIMIZED, "minimized right after a restore and a maximize");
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
    slot_saved = false;   /* no slot yet: the saved size is still the one asked for */
    app = open_window(&at, custom);
    expect(app != NULL, "open maximized: window created");
    if (app) {
        cui_app_maximize(app);
        if (reach(app, CUI_WINDOW_MAXIMIZED, "open maximized")) {
            expect_placement(app, x, y, w, h, CUI_WINDOW_MAXIMIZED, "open maximized");
            cui_app_restore(app);
            if (reach(app, CUI_WINDOW_NORMAL, "restore after opening maximized")) {
                learn_slot(app);
                expect_size(app, w, h, "restore after opening maximized");
                expect_placement(app, x, y, w, h, CUI_WINDOW_NORMAL, "restore after opening maximized");
            }
        }
        cui_app_destroy(app);
    }

    /* a restore right after cui_app_create wins over the saved maximized state */
    app = open_window(&at, custom);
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
