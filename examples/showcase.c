/* All-in-one CUI showcase app: includes all Gallery + Extended pages plus
 * dedicated Persian/RTL shaping, Win32 Backdrop/Titlebar, Perf stats, and
 * 500-row Scroll-Blit stress testing. */
#include <cui/cui.h>
#include <cui/cui_app.h>
#include "gallery_ui.h"
#include "gallery_more.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct showcase_state {
    gallery gal;
    int extra_page; /* -1 = gallery page, 0 = Persian/RTL, 1 = Perf/Backdrop/Scroll-Blit */
    bool show_sidebar;
    char filter[64];

    /* FPS & timing telemetry */
    double fps_avg;
    double frame_ms;
    double idle_hz;
    bool prev_active;
    float prev_wakeup;
    bool continuous_redraw;
    bool reduced_motion;

    /* Backdrop & Scroll-Blit controls */
    float backdrop_opacity;
    bool stress_fade_edges;
    bool stress_virtual;
    int stress_selected;

    /* Persian / RTL demo state */
    int rtl_dir_mode; /* 0 = RTL, 1 = LTR, 2 = AUTO */
    bool rtl_sw1;
    bool rtl_sw2;
    bool rtl_chk;
    int rtl_tab;
    int rtl_table_row;
    char rtl_name[128];
    char rtl_notes[512];
} showcase_state;

static const char *extra_names[2] = {
    "Persian & RTL",
    "Perf, Backdrop & Scroll-Blit"
};

static const char *extra_icons[2] = {
    CUI_ICON_GLOBE,
    CUI_ICON_ZAP
};

static bool contains_ci(const char *haystack, const char *needle) {
    if (!needle || !needle[0]) return true;
    size_t nlen = strlen(needle);
    for (size_t i = 0; haystack[i]; i++) {
        size_t j = 0;
        while (j < nlen && haystack[i + j] &&
               tolower((unsigned char)haystack[i + j]) == tolower((unsigned char)needle[j])) {
            j++;
        }
        if (j == nlen) return true;
    }
    return false;
}

static void select_gallery_page(showcase_state *s, cui_ctx *ui, int page) {
    s->gal.page = page;
    s->extra_page = -1;
    s->gal.drawer = false;
    cui_scroll_to(ui, "main", 0);
}

static void select_extra_page(showcase_state *s, cui_ctx *ui, int idx) {
    s->extra_page = idx;
    s->gal.drawer = false;
    cui_scroll_to(ui, "main", 0);
}

static int total_all_pages(void) {
    return gallery_page_total() + 2;
}

static int current_flat_index(const showcase_state *s) {
    if (s->extra_page >= 0) return gallery_page_total() + s->extra_page;
    return s->gal.page;
}

static void set_flat_index(showcase_state *s, cui_ctx *ui, int idx) {
    int gt = gallery_page_total();
    int total = gt + 2;
    if (idx < 0) idx = 0;
    if (idx >= total) idx = total - 1;
    if (idx >= gt) select_extra_page(s, ui, idx - gt);
    else select_gallery_page(s, ui, idx);
}

static const char *flat_page_name(int idx) {
    int gt = gallery_page_total();
    if (idx >= gt && idx < gt + 2) return extra_names[idx - gt];
    return gallery_page_name(idx);
}

static void paint_swatch_circle(cui_ctx *ui, cui_rect r, void *data) {
    struct { cui_color c; bool active; } *d = data;
    cui_vec2 c = { r.x + r.w * 0.5f, r.y + r.h * 0.5f };
    if (d->active) cui_draw_circle(ui, c, r.w * 0.5f, cui_color_of(ui, CUI_COLOR_FOREGROUND));
    cui_draw_circle(ui, c, r.w * 0.5f - (d->active ? 2.0f : 0.0f), cui_color_of(ui, CUI_COLOR_SURFACE_MUTED));
    cui_draw_circle(ui, c, r.w * 0.5f - 4.0f, d->c);
}

static cui_button_variant backdrop_variant(cui_window_backdrop cur, cui_window_backdrop mode) {
    return cur == mode ? CUI_BUTTON_PRIMARY : CUI_BUTTON_DEFAULT;
}

static const char *backdrop_label(cui_window_backdrop b) {
    switch (b) {
    case CUI_BACKDROP_WINDOW: return "Window (Mica)";
    case CUI_BACKDROP_SIDEBAR: return "Sidebar (Mica Alt)";
    case CUI_BACKDROP_POPOVER: return "Popover (Acrylic)";
    case CUI_BACKDROP_BLUR: return "Blur";
    case CUI_BACKDROP_BLUR_ALWAYS: return "Blur Always";
    case CUI_BACKDROP_TRANSLUCENT: return "Translucent";
    default: return "Opaque";
    }
}

static void page_persian_rtl(cui_ctx *ui, showcase_state *s) {
    cui_direction dir = s->rtl_dir_mode == 0 ? CUI_DIRECTION_RTL
                      : (s->rtl_dir_mode == 1 ? CUI_DIRECTION_LTR : CUI_DIRECTION_AUTO);

    cui_card(ui, .gap = 12) {
        cui_row(ui, .gap = 12, .align = CUI_ALIGN_CENTER, .wrap = true) {
            cui_column(ui, .gap = 2, .width = CUI_FILL) {
                cui_heading(ui, "Persian, Arabic & Bidirectional Text", 4);
                cui_secondary(ui, "Tests HarfBuzz + FriBidi shaping, Win32 Arabic/Persian fallback font, and RTL layout mirroring.");
            }
            static const char *dir_labels[3] = { "RTL", "LTR", "Auto" };
            cui_segmented(ui, "rtl-dir", dir_labels, 3, &s->rtl_dir_mode, .size = CUI_SIZE_SM);
        }
    }

    cui_column(ui, .direction = dir, .gap = 16, .width = CUI_FILL) {
        cui_alert(ui, "آزمایش متن فارسی و چیدمان راست‌به‌چپ",
                  .description = "سلام! این صفحه برای تست شکل‌دهی حروف فارسی/عربی، اعداد ۰۱۲۳۴۵۶۷۸۹ و متن ترکیبی CUI v1.0 در حالت RTL و LTR طراحی شده است.",
                  .tone = CUI_TONE_ACCENT,
                  .icon = CUI_ICON_SPARKLES);

        cui_card(ui, .gap = 14) {
            cui_heading(ui, "فرم و ورودی متن فارسی", 3);
            cui_text(ui, "ترکیب متن فارسی همراه با کلمات انگلیسی مثل Framebuffer، Scroll-Blit و عدد 144 Hz بدون بهم‌ریختگی ترتیب کلمات.",
                     .color = CUI_COLOR_TEXT_SECONDARY);

            cui_box(ui, .dir = CUI_GRID, .columns = 2, .min_column_width = 240, .gap = 12) {
                cui_input(ui, "fa-name", s->rtl_name, sizeof s->rtl_name,
                          .label = "نام پروژه",
                          .placeholder = "نام را وارد کنید...",
                          .clearable = true);
                cui_column(ui, .gap = 8, .justify = CUI_JUSTIFY_CENTER) {
                    cui_switch(ui, "رندر نرم‌افزاری بهینه (SIMD + Scroll-Blit)", &s->rtl_sw1);
                    cui_switch(ui, "همگام‌سازی خودکار فریم با مانیتور", &s->rtl_sw2);
                    cui_checkbox(ui, "پشتیبانی کامل از حروف فارسی (گ چ پ ژ ی ک)", &s->rtl_chk);
                }
            }

            cui_textarea(ui, "fa-notes", s->rtl_notes, sizeof s->rtl_notes,
                         .label = "یادداشت چندخطی فارسی",
                         .height = 90);

            cui_row(ui, .gap = 8, .wrap = true) {
                if (cui_button(ui, "ذخیره تنظیمات", .variant = CUI_BUTTON_PRIMARY, .icon = CUI_ICON_CHECK))
                    cui_toast(ui, "تنظیمات ذخیره شد", .description = "تست اعلان (Toast) فارسی با موفقیت انجام شد.", .tone = CUI_TONE_SUCCESS);
                if (cui_button(ui, "تست هشدار", .variant = CUI_BUTTON_OUTLINE, .icon = CUI_ICON_BELL))
                    cui_toast(ui, "هشدار نمونه فارسی", .tone = CUI_TONE_WARNING);
                cui_badge(ui, "فعال", .tone = CUI_TONE_SUCCESS, .dot = true);
                cui_badge(ui, "فونت سیستم ویندوز", .tone = CUI_TONE_NEUTRAL);
            }

            static const char *fa_tabs[3] = { "نمای کلی", "عملکرد", "گزارش" };
            cui_tabs(ui, "fa-tabs", fa_tabs, 3, &s->rtl_tab);
            cui_progress(ui, 0.72f, .label = "پیشرفت تست‌ها");
        }

        cui_card(ui, .gap = 10) {
            cui_heading(ui, "جدول نمونه راست‌به‌چپ", 4);
            cui_table_column cols[4] = {
                { "بخش", CUI_FILL, CUI_TEXT_LEFT, false },
                { "وضعیت", CUI_PX(130), CUI_TEXT_LEFT, false },
                { "حالت", CUI_PX(120), CUI_TEXT_LEFT, false },
                { "زمان", CUI_PX(90), CUI_TEXT_RIGHT, false },
            };
            static const char *trows[4][4] = {
                { "موتور شکل‌دهی فارسی (HarfBuzz)", "تایید شده", "پیش‌فرض", "0.2 ms" },
                { "شخصی‌سازی فونت جایگزین ویندوز", "تایید شده", "خودکار", "0.1 ms" },
                { "بافر مستقیم CreateDIBSection", "تایید شده", "Win32", "0.4 ms" },
                { "اسکرول سریع Scroll-Blit", "تایید شده", "افزایشی", "0.3 ms" },
            };
            cui_table(ui, "fa-table", cols, 4, .selectable = true, .striped = true) {
                for (int r = 0; r < 4; r++) {
                    if (cui_table_row(ui, s->rtl_table_row == r)) s->rtl_table_row = r;
                    cui_table_cell_text(ui, trows[r][0]);
                    cui_table_cell(ui);
                    cui_badge(ui, trows[r][1], .tone = CUI_TONE_SUCCESS, .dot = true);
                    cui_table_cell_text(ui, trows[r][2]);
                    cui_table_cell_text(ui, trows[r][3]);
                }
            }
        }
    }
}

static void stress_row(cui_ctx *ui, showcase_state *s, int r, float fixed_h) {
    cui_push_id_int(ui, r);
    bool sel = s->stress_selected == r;
    cui_color row_bg = sel ? CUI_COLOR_SURFACE_MUTED
                     : ((r & 1) ? CUI_COLOR_SURFACE : CUI_TRANSPARENT);
    cui_size row_h = fixed_h > 0.0f ? CUI_PX(fixed_h) : (cui_size){ 0 };
    cui_row(ui, .width = CUI_FILL, .height = row_h,
            .pad_x = 10, .pad_y = fixed_h > 0.0f ? 0.0f : 6.0f, .gap = 10,
            .radius = 6, .bg = row_bg, .align = CUI_ALIGN_CENTER) {
        char title_buf[64], val_buf[32];
        snprintf(title_buf, sizeof title_buf, "Row #%03d — ردیف تست اسکرول %d", r + 1, r + 1);
        snprintf(val_buf, sizeof val_buf, "%.1f%%", (float)((r * 17) % 100));
        cui_badge(ui, (r % 5 == 0) ? "Warn" : "OK",
                  .tone = (r % 5 == 0) ? CUI_TONE_WARNING : CUI_TONE_SUCCESS, .dot = true, .size = CUI_SIZE_SM);
        cui_text(ui, title_buf, .width = CUI_FILL, .nowrap = true);
        cui_badge(ui, (r % 3 == 0) ? "SIMD" : ((r % 3 == 1) ? "Scroll-Blit" : "DIB"),
                  .tone = (r % 3 == 0) ? CUI_TONE_ACCENT : CUI_TONE_NEUTRAL, .size = CUI_SIZE_SM);
        cui_text(ui, val_buf, .size = 12, .color = CUI_COLOR_TEXT_SECONDARY, .nowrap = true);
        if (cui_button(ui, sel ? "Selected" : "Select",
                       .size = CUI_SIZE_SM,
                       .variant = sel ? CUI_BUTTON_PRIMARY : CUI_BUTTON_GHOST)) {
            s->stress_selected = r;
        }
    }
    cui_pop_id(ui);
}

static void page_perf_and_scroll(cui_ctx *ui, showcase_state *s) {
    const cui_draw_data *dd = cui_get_draw_data(ui);
    bool sw = cui_app_is_software(NULL);
    const char *backend = cui_app_backend(NULL);
    cui_window_backdrop cur_bd = cui_app_backdrop(NULL);
    bool custom_tb = cui_app_custom_title_bar(NULL);

    char fps_str[32], ft_str[32], draw_str[64];
    if (s->fps_avg > 0.0) snprintf(fps_str, sizeof fps_str, "%.1f fps", s->fps_avg);
    else snprintf(fps_str, sizeof fps_str, "Idle");
    snprintf(ft_str, sizeof ft_str, "%.2f ms", s->frame_ms);
    snprintf(draw_str, sizeof draw_str, "%d cmds / %d verts", dd ? dd->command_count : 0, dd ? dd->vertex_count : 0);

    cui_box(ui, .dir = CUI_GRID, .columns = 4, .min_column_width = 170, .gap = 12) {
        cui_metric(ui, "Renderer", sw ? "Software CPU" : "Hardware GPU", .icon = CUI_ICON_CPU);
        cui_metric(ui, "Frame rate", fps_str, .icon = CUI_ICON_ACTIVITY);
        cui_metric(ui, "Frame delta", ft_str, .icon = CUI_ICON_CLOCK);
        cui_metric(ui, "Draw list", draw_str, .icon = CUI_ICON_LAYERS);
    }

    cui_box(ui, .dir = CUI_GRID, .columns = 2, .min_column_width = 280, .gap = 14) {
        cui_card(ui, .gap = 10) {
            cui_heading(ui, "Win32 Backdrop & Title Bar", 4);
            cui_textf(ui, "Backend: %s | Backdrop: %s | Custom bar: %s",
                      backend ? backend : "unknown", backdrop_label(cur_bd), custom_tb ? "ON" : "OFF");
            cui_row(ui, .gap = 6, .wrap = true) {
                if (cui_button(ui, "Opaque", .size = CUI_SIZE_SM, .variant = backdrop_variant(cur_bd, CUI_BACKDROP_NONE)))
                    cui_app_set_backdrop(NULL, CUI_BACKDROP_NONE);
                if (cui_button(ui, "Window", .size = CUI_SIZE_SM, .variant = backdrop_variant(cur_bd, CUI_BACKDROP_WINDOW)))
                    cui_app_set_backdrop(NULL, CUI_BACKDROP_WINDOW);
                if (cui_button(ui, "Sidebar", .size = CUI_SIZE_SM, .variant = backdrop_variant(cur_bd, CUI_BACKDROP_SIDEBAR)))
                    cui_app_set_backdrop(NULL, CUI_BACKDROP_SIDEBAR);
                if (cui_button(ui, "Popover", .size = CUI_SIZE_SM, .variant = backdrop_variant(cur_bd, CUI_BACKDROP_POPOVER)))
                    cui_app_set_backdrop(NULL, CUI_BACKDROP_POPOVER);
                if (cui_button(ui, "Blur", .size = CUI_SIZE_SM, .variant = backdrop_variant(cur_bd, CUI_BACKDROP_BLUR)))
                    cui_app_set_backdrop(NULL, CUI_BACKDROP_BLUR);
                if (cui_button(ui, "Blur Always", .size = CUI_SIZE_SM, .variant = backdrop_variant(cur_bd, CUI_BACKDROP_BLUR_ALWAYS)))
                    cui_app_set_backdrop(NULL, CUI_BACKDROP_BLUR_ALWAYS);
                if (cui_button(ui, "Translucent", .size = CUI_SIZE_SM, .variant = backdrop_variant(cur_bd, CUI_BACKDROP_TRANSLUCENT)))
                    cui_app_set_backdrop(NULL, CUI_BACKDROP_TRANSLUCENT);
            }
            if (cur_bd == CUI_BACKDROP_TRANSLUCENT) {
                if (cui_slider(ui, "Backdrop Opacity", &s->backdrop_opacity, 40.0f, 255.0f, .format = "%.0f"))
                    cui_app_set_backdrop_opacity(NULL, (uint8_t)s->backdrop_opacity);
            }
        }

        cui_card(ui, .gap = 10) {
            cui_heading(ui, "Window & Profiler Switches", 4);
            cui_switch(ui, "Continuous 60fps+ stress redraw", &s->continuous_redraw,
                       .description = "Forces redraw every frame so FPS / frame-time meters stay active.");
            if (cui_switch(ui, "Reduced motion", &s->reduced_motion,
                           .description = "Skips spring & fade animations across widgets.")) {
                cui_set_reduced_motion(ui, s->reduced_motion);
            }
            if (backend && strcmp(backend, "win32") == 0) {
                bool tb = custom_tb;
                if (cui_switch(ui, "Custom title bar (Win32)", &tb,
                               .description = "Switches live between custom CUI title bar and native Win32 frame.")) {
                    cui_app_set_custom_title_bar(NULL, tb);
                }
            }
        }
    }

    cui_card(ui, .gap = 10) {
        cui_row(ui, .gap = 10, .align = CUI_ALIGN_CENTER, .wrap = true) {
            cui_column(ui, .gap = 2, .width = CUI_FILL) {
                cui_heading(ui, "500-Row Scroll-Blit Stress List", 4);
                cui_secondary(ui, "Scroll inside this box with the wheel or scrollbar. CPU-only software path + 1024-slot Persian shape cache.");
            }
            cui_row(ui, .gap = 12, .wrap = true) {
                cui_checkbox(ui, "Virtual list (cui_virtual_list)", &s->stress_virtual);
                cui_checkbox(ui, "Edge fade overlay (fade_edges)", &s->stress_fade_edges);
            }
        }

        if (s->stress_virtual) {
            int first = 0, last = 0;
            cui_virtual_list(ui, "stress-virt", 500, 38.0f, CUI_PX(360), &first, &last) {
                for (int r = first; r < last; r++) stress_row(ui, s, r, 38.0f);
            }
        } else {
            cui_scroll(ui, .id = "stress-scroll", .width = CUI_FILL, .height = CUI_PX(360),
                       .pad = 6, .gap = 4, .fade_edges = s->stress_fade_edges) {
                for (int r = 0; r < 500; r++) stress_row(ui, s, r, 0.0f);
            }
        }
    }
}

static void render_sidebar(showcase_state *s, cui_ctx *ui, bool drawer) {
    cui_column(ui, .width = drawer ? CUI_FILL : CUI_PX(252), .height = CUI_FILL,
               .bg = drawer ? CUI_TRANSPARENT : CUI_COLOR_SURFACE_MUTED,
               .pad = drawer ? 0 : 10, .gap = 4) {
        cui_search(ui, "nav-filter", s->filter, sizeof s->filter,
                   .placeholder = "Filter 32 pages...",
                   .size = CUI_SIZE_SM,
                   .clearable = true);

        cui_scroll(ui, .id = "nav", .height = CUI_FILL, .gap = 2) {
            cui_nav_section(ui, "Fork Showcase");
            for (int i = 0; i < 2; i++) {
                if (!contains_ci(extra_names[i], s->filter)) continue;
                bool active = (s->extra_page == i);
                if (cui_nav_item(ui, extra_names[i], .icon = extra_icons[i], .selected = active, .group = "showcase-pages"))
                    select_extra_page(s, ui, i);
            }

            cui_gap(ui, 8);
            cui_nav_section(ui, "Core Components");
            for (int i = 0; i < PAGE_COUNT; i++) {
                const char *name = gallery_page_name(i);
                if (!contains_ci(name, s->filter)) continue;
                bool active = (s->extra_page < 0 && s->gal.page == i);
                if (cui_nav_item(ui, name, .icon = gallery_page_icon(i), .selected = active, .group = "showcase-pages"))
                    select_gallery_page(s, ui, i);
            }

            cui_gap(ui, 8);
            cui_nav_section(ui, "Extended Components");
            for (int i = 0; i < gallery_more_count(); i++) {
                int p = PAGE_COUNT + i;
                const char *name = gallery_page_name(p);
                if (!contains_ci(name, s->filter)) continue;
                bool active = (s->extra_page < 0 && s->gal.page == p);
                if (cui_nav_item(ui, name, .icon = gallery_page_icon(p), .selected = active, .group = "showcase-pages"))
                    select_gallery_page(s, ui, p);
            }
        }

        cui_separator(ui);
        cui_column(ui, .gap = 10, .pad = 6) {
            const char *modes[2] = { "Light", "Dark" };
            const char *mode_icons[2] = { CUI_ICON_SUN, CUI_ICON_MOON };
            int mode = s->gal.dark ? 1 : 0;
            if (cui_segmented(ui, "theme", modes, 2, &mode, .full_width = true, .icons = mode_icons, .size = CUI_SIZE_SM)) {
                s->gal.dark = (mode == 1);
                cui_set_theme(ui, s->gal.dark ? CUI_THEME_DARK : CUI_THEME_LIGHT);
            }
            cui_row(ui, .justify = CUI_JUSTIFY_BETWEEN) {
                for (int a = 0; a < CUI_ACCENT_COUNT; a++) {
                    static const unsigned hex[CUI_ACCENT_COUNT] = {
                        0x555555, 0x7747ff, 0x0562ef, 0x00864b, 0xf3ad20, 0xc25300, 0xd1403a, 0xd23286
                    };
                    struct { cui_color c; bool active; } sw_data = { CUI_RGB(hex[a]), s->gal.accent == a };
                    char sw_id[32];
                    snprintf(sw_id, sizeof sw_id, "accent-%d", a);
                    cui_canvas_result cr = cui_canvas(ui, sw_id, CUI_PX(22), CUI_PX(22), paint_swatch_circle, &sw_data, sizeof sw_data);
                    cui_tooltip(ui, cui_accent_name((cui_accent)a));
                    if (cr.clicked) {
                        s->gal.accent = a;
                        cui_set_accent(ui, (cui_accent)a);
                    }
                }
            }
        }
    }
}

static void frame(cui_ctx *ui, void *user) {
    showcase_state *s = user;
    gallery *g = &s->gal;

    float dt = cui_delta_time(ui);
    if (dt > 0.0001f && dt < 0.25f) {
        double inst_fps = 1.0 / (double)dt;
        if (s->prev_active) {
            s->frame_ms = (double)dt * 1000.0;
            if (s->fps_avg <= 0.0) s->fps_avg = inst_fps;
            else s->fps_avg = s->fps_avg * 0.85 + inst_fps * 0.15;
        } else if (s->prev_wakeup > 0.0f && s->prev_wakeup <= 0.25f) {
            s->idle_hz = s->idle_hz <= 0.0 ? inst_fps : (s->idle_hz * 0.8 + inst_fps * 0.2);
        }
    }

    if (!cui_wants_keyboard(ui)) {
        if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_K)) g->palette_open = !g->palette_open;
        if (cui_shortcut(ui, CUI_MOD_PRIMARY, CUI_KEY_J)) {
            g->dark = !g->dark;
            cui_set_theme(ui, g->dark ? CUI_THEME_DARK : CUI_THEME_LIGHT);
        }
    }

    bool narrow = cui_viewport_size(ui).x < 780;
    if (!narrow) g->drawer = false;

    int flat = current_flat_index(s);
    int total = total_all_pages();

    cui_column(ui, .width = CUI_FILL, .height = CUI_FILL, .bg = CUI_COLOR_BACKGROUND) {
        cui_title_bar(ui, "showcase-tb", .icon = CUI_ICON_LAYERS, .title = "CUI All-In-One Showcase (CPU Software)") {
            if (narrow) {
                if (cui_icon_button(ui, CUI_ICON_MENU, .size = CUI_SIZE_SM, .tooltip = "Pages"))
                    g->drawer = true;
            } else {
                if (cui_icon_button(ui, CUI_ICON_PANEL_LEFT, .size = CUI_SIZE_SM,
                                    .tooltip = s->show_sidebar ? "Hide sidebar" : "Show sidebar"))
                    s->show_sidebar = !s->show_sidebar;
            }
            if (cui_icon_button(ui, CUI_ICON_ARROW_LEFT, .size = CUI_SIZE_SM, .tooltip = "Previous page", .disabled = flat <= 0))
                set_flat_index(s, ui, flat - 1);
            if (cui_icon_button(ui, CUI_ICON_ARROW_RIGHT, .size = CUI_SIZE_SM, .tooltip = "Next page", .disabled = flat >= total - 1))
                set_flat_index(s, ui, flat + 1);
            cui_spacer(ui);
            cui_badge(ui, "CPU SW", .tone = CUI_TONE_ACCENT, .size = CUI_SIZE_SM);
            bool timer_idle = !s->prev_active && s->prev_wakeup > 0.0f && s->prev_wakeup <= 0.25f;
            char perf_badge[32];
            if (timer_idle) {
                double hz = s->idle_hz > 0.0 ? s->idle_hz : (1.0 / (double)s->prev_wakeup);
                snprintf(perf_badge, sizeof perf_badge, "%.0f Hz idle", hz);
            } else if (s->fps_avg > 0.0) {
                snprintf(perf_badge, sizeof perf_badge, "%.0f fps", s->fps_avg);
            } else {
                snprintf(perf_badge, sizeof perf_badge, "Idle");
            }
            cui_badge(ui, perf_badge, .tone = CUI_TONE_NEUTRAL, .size = CUI_SIZE_SM);
            cui_tooltip(ui, timer_idle
                ? "Idle wakeup timer (e.g. Voice 20 Hz polling, not lag). Active FPS updates during scroll/animation or Continuous redraw."
                : "Active render FPS measured during scroll, animation, or Continuous redraw.");
            if (cui_icon_button(ui, CUI_ICON_GLOBE, .size = CUI_SIZE_SM, .tooltip = "Persian & RTL test page"))
                select_extra_page(s, ui, 0);
            if (cui_icon_button(ui, CUI_ICON_ZAP, .size = CUI_SIZE_SM, .tooltip = "Perf & Scroll-Blit page"))
                select_extra_page(s, ui, 1);
            if (cui_icon_button(ui, g->dark ? CUI_ICON_SUN : CUI_ICON_MOON, .size = CUI_SIZE_SM, .tooltip = "Toggle theme (Ctrl+J)")) {
                g->dark = !g->dark;
                cui_set_theme(ui, g->dark ? CUI_THEME_DARK : CUI_THEME_LIGHT);
            }
        }

        cui_row(ui, .width = CUI_FILL, .height = CUI_FILL, .align = CUI_ALIGN_STRETCH) {
            if (!narrow && s->show_sidebar) {
                render_sidebar(s, ui, false);
                cui_separator(ui);
            }
            cui_scroll(ui, .id = "main", .width = CUI_FILL, .fade_edges = false) {
                cui_row(ui, .justify = CUI_JUSTIFY_CENTER, .align = CUI_ALIGN_START) {
                    cui_column(ui, .width = CUI_FILL, .max_width = 960,
                               .pad_x = narrow ? 16 : 36, .pad_top = narrow ? 12 : 28, .pad_bottom = 64, .gap = 18) {
                        if (s->extra_page >= 0 || g->page != PAGE_OVERVIEW) {
                            cui_column(ui, .gap = 4, .pad_bottom = 4) {
                                cui_heading(ui, flat_page_name(flat), 2);
                            }
                        }
                        if (s->extra_page == 0) page_persian_rtl(ui, s);
                        else if (s->extra_page == 1) page_perf_and_scroll(ui, s);
                        else gallery_render_page(ui, g, g->page);
                    }
                }
            }
        }
    }

    cui_sheet(ui, "Components", &g->drawer, .side = CUI_SIDE_LEFT, .size = 280) {
        render_sidebar(s, ui, true);
    }
    gallery_render_dialogs(ui, g);
    if (s->continuous_redraw) cui_request_redraw(ui);
    s->prev_active = s->continuous_redraw || cui_needs_redraw(ui);
    s->prev_wakeup = cui_next_wakeup(ui);
}

int main(int argc, char **argv) {
    static showcase_state s;
    gallery_init(&s.gal);
    s.extra_page = -1;
    s.show_sidebar = true;
    s.backdrop_opacity = 215.0f;
    s.stress_selected = -1;
    s.rtl_sw1 = true;
    s.rtl_chk = true;
    s.rtl_table_row = 0;
    snprintf(s.rtl_name, sizeof s.rtl_name, "پروژه رابط کاربری CUI");
    snprintf(s.rtl_notes, sizeof s.rtl_notes,
             "سلام! این یک متن نمونه فارسی برای بررسی اتصال حروف (HarfBuzz) و چیدمان راست‌به‌چپ است.\nLine 2: English + اعداد ۱۲۳۴۵ و ۰۹۸.");

    cui_app_desc desc = {
        .title = "CUI All-In-One Showcase (CPU Software)",
        .width = 1320,
        .height = 860,
        .min_width = 760,
        .min_height = 520,
        .renderer = CUI_RENDERER_SOFTWARE,
        .custom_title_bar = true,
    };
    bool use_backdrop = false;
    cui_window_backdrop bd = CUI_BACKDROP_NONE;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--system-frame")) desc.custom_title_bar = false;
        else if (!strcmp(argv[i], "--backdrop")) { use_backdrop = true; bd = CUI_BACKDROP_WINDOW; }
        else if (!strcmp(argv[i], "--rtl")) s.extra_page = 0;
        else if (!strcmp(argv[i], "--perf")) s.extra_page = 1;
        else if (!strcmp(argv[i], "--voice")) { s.extra_page = -1; s.gal.page = PAGE_COUNT + 20; }
    }

    return use_backdrop
        ? cui_app_run_with_backdrop(&desc, bd, (uint8_t)s.backdrop_opacity, frame, &s)
        : cui_app_run(&desc, frame, &s);
}
