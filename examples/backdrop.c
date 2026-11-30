/* Window backdrops: the platform's window, sidebar and popover materials, a
 * blur that follows focus, one that stays when unfocused, and a translucent
 * background. Press 1-7 or click a button to switch. CUI_BACKDROP=... picks
 * one at startup (window, sidebar, popover, blur, blur-always, translucent,
 * none; the Windows names mica, mica-alt, acrylic, acrylic-legacy and
 * transparent are accepted too).
 *
 * Translucent and Blur (always) use a per-pixel layered window. Windows draws
 * no system title bar, border or shadow for such a window, and this example
 * does not draw one either: those two modes have no title bar. The example
 * says so on screen; switch to another mode for the system title bar, or use
 * Alt+F4 to close the window. An app that wants its own bar in a layered mode
 * can set custom_title_bar and draw cui_title_bar; see examples/titlebar.c. */
#include <cui/cui.h>
#include <cui/cui_app.h>

#include <stdlib.h>
#include <string.h>

static const char *cui__backdrop_name(cui_window_backdrop backdrop) {
    switch (backdrop) {
    case CUI_BACKDROP_WINDOW: return "Window";
    case CUI_BACKDROP_SIDEBAR: return "Sidebar";
    case CUI_BACKDROP_POPOVER: return "Popover";
    case CUI_BACKDROP_BLUR: return "Blur";
    case CUI_BACKDROP_BLUR_ALWAYS: return "Blur (always)";
    case CUI_BACKDROP_TRANSLUCENT: return "Translucent";
    default: return "Opaque";
    }
}

static bool cui__layered_backdrop(cui_window_backdrop backdrop) {
    return backdrop == CUI_BACKDROP_TRANSLUCENT || backdrop == CUI_BACKDROP_BLUR_ALWAYS;
}

static cui_button_variant cui__mode_variant(cui_window_backdrop current, cui_window_backdrop mode) {
    return current == mode ? CUI_BUTTON_PRIMARY : CUI_BUTTON_DEFAULT;
}

static cui_window_backdrop cui__backdrop_from_env(void) {
    const char *v = getenv("CUI_BACKDROP");
    if (!v) return CUI_BACKDROP_WINDOW;
    if (!strcmp(v, "window") || !strcmp(v, "mica")) return CUI_BACKDROP_WINDOW;
    if (!strcmp(v, "sidebar") || !strcmp(v, "mica-alt")) return CUI_BACKDROP_SIDEBAR;
    if (!strcmp(v, "popover") || !strcmp(v, "acrylic")) return CUI_BACKDROP_POPOVER;
    if (!strcmp(v, "blur")) return CUI_BACKDROP_BLUR;
    if (!strcmp(v, "blur-always") || !strcmp(v, "acrylic-legacy")) return CUI_BACKDROP_BLUR_ALWAYS;
    if (!strcmp(v, "translucent") || !strcmp(v, "transparent")) return CUI_BACKDROP_TRANSLUCENT;
    if (!strcmp(v, "none")) return CUI_BACKDROP_NONE;
    return CUI_BACKDROP_WINDOW;
}

int main(void) {
    cui_window_backdrop requested = cui__backdrop_from_env();
    cui_app *app = cui_app_create_with_backdrop(&(cui_app_desc){
        .title = "CUI backdrop",
        .width = 540,
        .height = 420,
        .follow_system_theme = true,
    }, requested, 191);
    if (!app) return 1;
    cui_window_backdrop current = cui_app_backdrop(app);   /* the role in use after fallback */
    float opacity = 191;
    while (cui_app_frame(app)) {
        cui_ctx *ui = cui_app_ui(app);
        cui_window_backdrop next = -1;   /* no selection this frame */
        if (cui_key_pressed(ui, CUI_KEY_1)) next = CUI_BACKDROP_WINDOW;
        if (cui_key_pressed(ui, CUI_KEY_2)) next = CUI_BACKDROP_SIDEBAR;
        if (cui_key_pressed(ui, CUI_KEY_3)) next = CUI_BACKDROP_POPOVER;
        if (cui_key_pressed(ui, CUI_KEY_4)) next = CUI_BACKDROP_TRANSLUCENT;
        if (cui_key_pressed(ui, CUI_KEY_5)) next = CUI_BACKDROP_NONE;
        if (cui_key_pressed(ui, CUI_KEY_6)) next = CUI_BACKDROP_BLUR_ALWAYS;
        if (cui_key_pressed(ui, CUI_KEY_7)) next = CUI_BACKDROP_BLUR;

        cui_column(ui, .pad = 24, .gap = 12, .width = CUI_FILL) {
            cui_heading(ui, "Window backdrop", 2);
            cui_secondary(ui, "The platform material shows through the window's background.");
            cui_row(ui, .gap = 8) {
                if (cui_button(ui, "Window", .variant = cui__mode_variant(current, CUI_BACKDROP_WINDOW)))
                    next = CUI_BACKDROP_WINDOW;
                if (cui_button(ui, "Sidebar", .variant = cui__mode_variant(current, CUI_BACKDROP_SIDEBAR)))
                    next = CUI_BACKDROP_SIDEBAR;
                if (cui_button(ui, "Popover", .variant = cui__mode_variant(current, CUI_BACKDROP_POPOVER)))
                    next = CUI_BACKDROP_POPOVER;
            }
            cui_row(ui, .gap = 8) {
                if (cui_button(ui, "Blur", .variant = cui__mode_variant(current, CUI_BACKDROP_BLUR)))
                    next = CUI_BACKDROP_BLUR;
                if (cui_button(ui, "Blur (always)", .variant = cui__mode_variant(current, CUI_BACKDROP_BLUR_ALWAYS)))
                    next = CUI_BACKDROP_BLUR_ALWAYS;
                if (cui_button(ui, "Translucent", .variant = cui__mode_variant(current, CUI_BACKDROP_TRANSLUCENT)))
                    next = CUI_BACKDROP_TRANSLUCENT;
            }
            if (cui_button(ui, "Opaque", .variant = cui__mode_variant(current, CUI_BACKDROP_NONE)))
                next = CUI_BACKDROP_NONE;
            if (next >= 0) {
                requested = next;
                (void)cui_app_set_backdrop(app, requested);
                current = cui_app_backdrop(app);
            }
            cui_textf(ui, "Current: %s (press 1-7)", cui__backdrop_name(current));
            if (requested != current)
                cui_textf(ui, "%s is not available for this window.", cui__backdrop_name(requested));
            if (current == CUI_BACKDROP_TRANSLUCENT) {
                cui_slider(ui, "Opacity", &opacity, 0, 255, .format = "%.0f");
                cui_app_set_opacity(app, (uint8_t)opacity);
            }
            if (cui__layered_backdrop(current)) {
                cui_secondary(ui, "This mode uses a layered window: Windows draws no title bar, border or shadow for it. Switch to another mode for the system title bar; Alt+F4 closes the window.");
            }
        }
    }
    cui_app_destroy(app);
    return 0;
}
