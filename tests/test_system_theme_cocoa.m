/* An idle macOS window that follows the system's theme takes a change of it at once, without waiting
 * for an event. The appearance of the test itself stands in for the system's. */
#include <cui/cui_app.h>
#import <Cocoa/Cocoa.h>
#include <stdio.h>

static int g_checks, g_failed;
#define CHECK(c) do { g_checks++; if (!(c)) { g_failed++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static cui_app *app;
static int frames;

static void later(double seconds, void (^block)(void)) {
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(seconds * 1e9)), dispatch_get_main_queue(), block);
}
static void set_system(cui_theme_mode mode) API_AVAILABLE(macos(10.14)) {
    NSApp.appearance = [NSAppearance appearanceNamed:mode == CUI_THEME_DARK ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
}

int main(void) {
    if (@available(macOS 10.14, *)) {} else return 77;
    @autoreleasepool {
        /* a window that is gone no longer listens */
        cui_app_destroy(cui_app_create(&(cui_app_desc){ .title = "Gone", .hidden = true }));
        app = cui_app_create(&(cui_app_desc){ .title = "System theme", .width = 300, .height = 200, .hidden = true });
        CHECK(app != NULL);
        if (!app) return 1;
        if (@available(macOS 10.14, *)) {
            set_system(CUI_THEME_LIGHT);
            cui_app_follow_system_theme(app, true);
            later(0.8, ^{
                CHECK(cui_get_theme_mode(cui_app_ui(app)) == CUI_THEME_LIGHT);
                CHECK(!cui_needs_redraw(cui_app_ui(app)));   /* idle: nothing but the change can wake it */
                set_system(CUI_THEME_DARK);
            });
            later(1.6, ^{
                CHECK(cui_get_theme_mode(cui_app_ui(app)) == CUI_THEME_DARK);
                CHECK(cui_theme_get(cui_app_ui(app))->colors[CUI_TOKEN_BACKGROUND].r < 60);   /* and drawn with it */
                cui_app_follow_system_theme(app, false);
                set_system(CUI_THEME_LIGHT);
            });
            later(2.2, ^{
                CHECK(cui_get_theme_mode(cui_app_ui(app)) == CUI_THEME_DARK);
                cui_app_quit(app);
                cui_app_wake(app);
            });
        }
        while (cui_app_frame(app)) {
            frames++;
            cui_text(cui_app_ui(app), "Theme");
        }
        CHECK(frames > 0 && frames < 200);
        cui_app_destroy(app);
    }
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
