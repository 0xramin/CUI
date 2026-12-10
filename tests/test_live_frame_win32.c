/* Posted resize messages run in cui_app_frame's wait, outside the app's frame. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cui/cui_app.h>

#include <math.h>
#include <stdio.h>

typedef struct {
    cui_app *app;
    int calls;
    cui_vec2 viewport;
    bool resize_on_call;
    bool reentry_kept_frame;
} live_frame_state;

static int failures;

static void expect(bool ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "fail", what);
    if (!ok) failures++;
}

static void live_frame(cui_ctx *ui, void *user) {
    live_frame_state *state = user;
    state->calls++;
    state->viewport = cui_viewport_size(ui);
    if (state->resize_on_call) {
        state->resize_on_call = false;
        cui_app_set_size(state->app, 600, 450);
        uint64_t frame = cui_frame_count(ui);
        state->reentry_kept_frame = cui_app_frame(state->app) && cui_frame_count(ui) == frame;
    }
    cui_text(ui, "Live frame");
}

static bool step(cui_app *app) {
    if (!cui_app_frame(app)) return false;
    cui_ctx *ui = cui_app_ui(app);
    cui_text(ui, "Loop frame");
    cui_request_wakeup(ui, 0.02f);
    return true;
}

static bool resize_step(cui_app *app, int width, int height) {
    HWND hwnd = cui_app_native_window(app);
    return PostMessageW(hwnd, WM_ENTERSIZEMOVE, 0, 0)
        && PostMessageW(hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM(width, height))
        && PostMessageW(hwnd, WM_EXITSIZEMOVE, 0, 0)
        && step(app);
}

int main(void) {
    cui_app *app = cui_app_create(&(cui_app_desc){
        .title = "Live frame test", .width = 480, .height = 320, .hidden = true,
    });
    expect(app != NULL, "open the software window");
    if (!app) return 1;

    expect(step(app) && step(app) && step(app), "draw the initial loop frames");
    live_frame_state state = { .app = app };
    expect(resize_step(app, 490, 390) && state.calls == 0, "resize with no callback");

    cui_app_set_live_frame(app, live_frame, &state);
    expect(step(app) && state.calls == 0, "ordinary loop frames do not call the live callback");
    expect(resize_step(app, 500, 400) && state.calls == 1, "draw one live frame for a posted resize");
    expect(fabsf(state.viewport.x - 500) <= 1 && fabsf(state.viewport.y - 400) <= 1,
           "callback sees the new viewport at scale 1");

    cui_app_set_live_frame(app, NULL, NULL);
    expect(resize_step(app, 510, 410) && state.calls == 1, "clear the live callback");

    live_frame_state nested = { .app = app, .resize_on_call = true };
    cui_app_set_live_frame(app, live_frame, &nested);
    expect(resize_step(app, 520, 420) && nested.calls == 1 && !nested.resize_on_call,
           "resizing from the callback does not start a nested live frame");
    expect(nested.reentry_kept_frame, "a reentrant cui_app_frame leaves the live frame open");
    expect(state.calls == 1, "register the new callback data");

    cui_app_destroy(app);
    return failures != 0;
}
