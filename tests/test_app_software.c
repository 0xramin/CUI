/* Windows drawn by the software renderer: the first frame comes without a wait. */
#include <cui/cui_app.h>

#include <stdio.h>
#include <stdlib.h>

static int failures;

/** Report a failed check and go on with the others. */
static void expect(bool ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    if (!ok) failures++;
}

/** Create a hidden window with the software renderer. */
static cui_app *create_app(void) {
    return cui_app_create(&(cui_app_desc){
        .title = "CUI software test", .width = 640, .height = 480, .hidden = true,
        .renderer = CUI_RENDERER_SOFTWARE
    });
}

/** Frames are a refresh period apart, but the first one has no frame before it to keep that
 * distance from. Its delta time is the time since cui_app_create: at 60 Hz it never was below
 * 16 ms when the app waited, so one quick start is enough, and a busy machine gets a few tries. */
static void test_first_frame_does_not_wait(void) {
    float best = 1;
    for (int i = 0; i < 10 && best >= 0.010f; i++) {
        cui_app *app = create_app();
        if (!app) break;
        if (cui_app_frame(app) && cui_delta_time(cui_app_ui(app)) < best) best = cui_delta_time(cui_app_ui(app));
        cui_app_destroy(app);
    }
    printf("first frame %.1f ms after the window was created\n", best * 1000.0f);
    expect(best < 0.010f, "the first frame starts without waiting for a refresh period");
}

int main(void) {
#if !defined(_WIN32) && !defined(__APPLE__)
    if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) {
        puts("skip: the software window test needs a display");
        return 77;
    }
#endif
    test_first_frame_does_not_wait();
    return failures != 0;
}
