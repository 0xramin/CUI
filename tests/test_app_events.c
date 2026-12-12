/* A window close request ends the loop or, intercepted, waits for the app. */
#define _POSIX_C_SOURCE 200809L
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#if defined(CUI_EVENTS_SDL2)
#include <SDL.h>
#elif defined(CUI_EVENTS_SDL3)
#include <SDL3/SDL.h>
#elif defined(CUI_EVENTS_GLFW)
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#elif defined(CUI_EVENTS_WAYLAND)
#include <dlfcn.h>
#include <string.h>
#include "xdg-shell-client-protocol.h"
#else
#include <X11/Xlib.h>
#endif
#include <stdint.h>
#endif
#include <cui/cui_app.h>
#include <stdio.h>
#include <stdlib.h>

static int failures;

static void expect(bool ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "fail", what);
    if (!ok) failures++;
}

#ifdef _WIN32
/* What the system's close button sends. */
static bool post_close(cui_app *app) {
    return PostMessageW(cui_app_native_window(app), WM_CLOSE, 0, 0) != 0;
}
#else
#if defined(CUI_EVENTS_SDL2)
static bool post_close(cui_app *app) {
    SDL_Event event = { 0 };
    event.type = SDL_WINDOWEVENT;
    event.window.windowID = SDL_GetWindowID(cui_app_native_window(app));
    event.window.event = SDL_WINDOWEVENT_CLOSE;
    return event.window.windowID && SDL_PushEvent(&event) == 1;
}
#elif defined(CUI_EVENTS_SDL3)
static bool post_close(cui_app *app) {
    SDL_Event event = { 0 };
    event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    event.window.windowID = SDL_GetWindowID(cui_app_native_window(app));
    return event.window.windowID && SDL_PushEvent(&event);
}
#elif defined(CUI_EVENTS_GLFW)
/* GLFW sets the flag before calling the handler. Setting it alone calls no handler. */
static bool post_close(cui_app *app) {
    GLFWwindow *win = cui_app_native_window(app);
    GLFWwindowclosefun close = glfwSetWindowCloseCallback(win, NULL);
    if (!close) return false;
    glfwSetWindowCloseCallback(win, close);
    glfwSetWindowShouldClose(win, GLFW_TRUE);
    close(win);
    cui_request_redraw(cui_app_ui(app));
    return true;
}
#elif defined(CUI_EVENTS_WAYLAND)
/* Only the compositor can send xdg_toplevel.close. Capture the registered listener
 * in this executable so a hidden window can exercise it under any compositor. */
static struct wl_proxy *toplevel;

int wl_proxy_add_listener(struct wl_proxy *proxy, void (**listener)(void), void *data) {
    union {
        void *address;
        int (*add)(struct wl_proxy *, void (**)(void), void *);
    } fn = { dlsym(RTLD_NEXT, "wl_proxy_add_listener") };
    if (!fn.address) return -1;
    int result = fn.add(proxy, listener, data);
    if (!result && !strcmp(wl_proxy_get_class(proxy), "xdg_toplevel")) toplevel = proxy;
    return result;
}

static bool post_close(cui_app *app) {
    if (!toplevel) return false;
    const struct xdg_toplevel_listener *listener = wl_proxy_get_listener(toplevel);
    if (!listener || !listener->close) return false;
    listener->close(wl_proxy_get_user_data(toplevel), (struct xdg_toplevel *)toplevel);
    cui_request_redraw(cui_app_ui(app));
    return true;
}
#else
/* What a window manager sends for the close button, from a connection of its own. */
static bool post_close(cui_app *app) {
    Display *display = XOpenDisplay(NULL);
    if (!display) return false;
    XEvent event = { 0 };
    event.xclient.type = ClientMessage;
    event.xclient.window = (Window)(uintptr_t)cui_app_native_window(app);
    event.xclient.message_type = XInternAtom(display, "WM_PROTOCOLS", False);
    event.xclient.format = 32;
    event.xclient.data.l[0] = (long)XInternAtom(display, "WM_DELETE_WINDOW", False);
    bool posted = XSendEvent(display, event.xclient.window, False, NoEventMask, &event) != 0;
    XSync(display, False);
    XCloseDisplay(display);
    return posted;
}
#endif
#endif

static void test_intercepted_close(cui_app *app) {
    cui_app_set_intercept_close(app, true);
    expect(!cui_app_close_requested(app), "no close request at first");
    expect(post_close(app) && cui_app_frame(app), "an intercepted close keeps the loop running");
#ifdef CUI_EVENTS_GLFW
    expect(!glfwWindowShouldClose(cui_app_native_window(app)), "interception clears GLFW's close flag");
#endif
    expect(cui_app_close_requested(app) && !cui_app_close_requested(app), "the request reads true once");
    expect(post_close(app) && post_close(app) && cui_app_frame(app) && cui_app_close_requested(app)
           && !cui_app_close_requested(app), "two requests before the read count as one");
    expect(post_close(app) && cui_app_frame(app), "a third request is kept");
    cui_app_set_intercept_close(app, false);
    expect(!cui_app_close_requested(app), "turning interception off drops the pending request");
    cui_app_set_intercept_close(app, true);
#if defined(CUI_EVENTS_SDL2) || defined(CUI_EVENTS_SDL3)
    /* A process-wide quit (for example Ctrl-C) follows a different SDL event path. */
#ifdef CUI_EVENTS_SDL2
    SDL_Event quit = { .type = SDL_QUIT };
#else
    SDL_Event quit = { .type = SDL_EVENT_QUIT };
#endif
    expect(SDL_PushEvent(&quit) == 1 && cui_app_frame(app) && cui_app_close_requested(app),
           "interception also keeps an SDL quit request");
#endif
    cui_app_quit(app);
    expect(!cui_app_frame(app), "cui_app_quit ends an intercepting loop");
}

int main(void) {
#if defined(CUI_EVENTS_WAYLAND)
    if (!getenv("WAYLAND_DISPLAY") && !getenv("WAYLAND_SOCKET")) return 77;
#elif defined(CUI_EVENTS_X11)
    if (!getenv("DISPLAY")) return 77;
#elif !defined(_WIN32)
    if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) return 77;
#endif
#ifdef GLFW_WAYLAND_LIBDECOR
    /* Hidden test windows need no decoration plugin or GTK connection. */
    glfwInitHint(GLFW_WAYLAND_LIBDECOR, GLFW_WAYLAND_DISABLE_LIBDECOR);
#endif
    cui_app_desc desc = { .title = "App events", .hidden = true, .renderer = CUI_RENDERER_SOFTWARE };
    cui_app *app = cui_app_create(&desc);
    expect(app != NULL, "create the loop-form app");
    if (!app) return 1;
    expect(cui_app_frame(app), "draw the first frame");
    test_intercepted_close(app);
    cui_app_destroy(app);
#ifdef CUI_EVENTS_WAYLAND
    toplevel = NULL;
#endif

    app = cui_app_create(&desc);
    expect(app != NULL, "create an app that does not intercept");
    if (!app) return 1;
    expect(post_close(app) && !cui_app_frame(app), "a close request ends the loop by default");
    cui_app_destroy(app);
    return failures != 0;
}
