# Platforms

A build has one window backend, set with `-DCUI_PLATFORM=` (`auto` is Win32 on Windows, Cocoa on macOS and X11 on Linux), and optionally one GPU renderer. `cui_app_backend` returns the backend's name.

| System | Window backend | Renderers | Window position |
|---|---|---|---|
| Windows | `win32` | OpenGL, software, Direct3D 12 (`CUI_D3D12`) | read and set |
| macOS | `cocoa` | OpenGL, software, Metal (`CUI_METAL`) | read and set |
| Linux, X11 | `x11` | OpenGL (GLX), software, Vulkan (`CUI_VULKAN`) | read and set |
| Linux, Wayland | `wayland` | OpenGL (EGL), software, Vulkan (`CUI_VULKAN`) | compositor controlled |
| Any | `sdl2`, `glfw` | OpenGL, software | as the library gives it |

The GPU renderers and the Wayland window are built with CMake only, not in the single-file distribution. `CUI_RENDERER=gpu` picks the GPU renderer at run time; [Performance](performance.md#direct3d-12-vulkan-and-metal-against-opengl) compares them.

On Windows, `cui_app_file_dialog` with `CUI_FILE_FOLDER` works from either a single-threaded or a multithreaded COM apartment. The call waits for selection or cancellation in both cases.

## Wayland windows

`-DCUI_PLATFORM=wayland` builds a native Wayland window (`src/platform/cui_app_wayland.c`) in place of the X11 one: it needs no X11, but does not run on a bare X server. CMake needs `pkg-config`, `wayland-client`, `wayland-egl`, `wayland-cursor`, `xkbcommon`, `wayland-protocols` 1.31 or newer and `wayland-scanner` (Debian and Ubuntu: `pkg-config libwayland-dev libxkbcommon-dev wayland-protocols`). The window is drawn at the display's own pixels, fractional scales included, and the compositor decides the scale (`CUI_SCALE` does nothing). It uses the compositor's title bar, or draws a plain one where there is none (GNOME). A window can neither read nor set its position. Not there yet: input methods, dropped files, touch and the primary selection; a hidden app drawn with Vulkan shows its window when a screenshot is taken.

## Window backgrounds

Normal windows are opaque. To request a different background before the window is shown, use `cui_app_create_with_backdrop` (or `cui_app_run_with_backdrop` for the callback loop):

```c
cui_app *app = cui_app_create_with_backdrop(NULL, CUI_BACKDROP_WINDOW, 0);
if (!app) return 1;
cui_window_backdrop active = cui_app_backdrop(app); /* may be CUI_BACKDROP_NONE */
```

The role is independent of the backend; it maps to a native material where supported:

| Value | Meaning | Windows |
|---|---|---|
| `CUI_BACKDROP_NONE` | An ordinary opaque window. The default. | ordinary window |
| `CUI_BACKDROP_TRANSLUCENT` | The desktop shows through the background; `opacity` controls how much. | layered window |
| `CUI_BACKDROP_BLUR` | A blur behind the window, following window focus. | desktop Acrylic (Windows 11 22H2+) |
| `CUI_BACKDROP_BLUR_ALWAYS` | A blur that stays when the window is not focused. | legacy Acrylic accent |
| `CUI_BACKDROP_WINDOW` | The platform's window material. | Mica (Windows 11 21H2+; 22H2+ for the system backdrop type) |
| `CUI_BACKDROP_SIDEBAR` | The sidebar or tabbed variant. | Mica Alt (Windows 11 22H2+) |
| `CUI_BACKDROP_POPOVER` | The transient variant. | desktop Acrylic (Windows 11 22H2+) |

The background is transparent where the material shows, while components draw as usual. Opacity applies only to `CUI_BACKDROP_TRANSLUCENT`: 0 is transparent, 255 is opaque. Call `cui_app_set_opacity` on the window thread to change the current translucent background or set the opacity before switching to it. `cui_app_set_backdrop` returns 1 when the requested role is in use and 0 if it falls back; check `cui_app_backdrop` for the role actually applied. An unknown role returns 0 without changing the current backdrop. An unsupported or unknown startup role does not prevent window creation.

For language bindings, the role is a signed 32-bit integer and both opacity and the setter's 0/1 result are unsigned 8-bit integers. Pass the opaque `cui_app *` handle; the `*_with_backdrop` functions accept `NULL` for default window options, so no C struct is required. If you pass non-default `cui_app_desc` options, use the layout from the headers that match your library.

On Windows the DWM materials are drawn behind the whole window, but only show where the window has no pixels of its own. CUI extends the DWM frame over the client area and clears the frame background to the alpha the mode asks for: 0 for the materials and the always-on blur, `opacity` for the translucent mode. The software renderer copies its premultiplied 32-bit DIB into the window in one operation; a separate clear could be visible to DWM. For a custom title bar over a system material, it restores the last complete frame during activation and presents again on a focus change even if the app's pixels did not change. The OpenGL renderer asks for a composed pixel format; with a layered window, OpenGL reads the frame back before presenting it. Components draw as usual and stay opaque. The optional Direct3D 12 renderer presents an opaque swapchain, so use the software or OpenGL renderer with these materials. Before Windows 11 22H2 the DWM has no system backdrop type. On Windows 11 21H2, `CUI_BACKDROP_WINDOW` uses the legacy Mica attribute and stays applied when that attribute succeeds. If a material cannot be applied, the setter returns 0. The window normally falls back to opaque (`CUI_BACKDROP_NONE`). If always-on blur fails and Windows also fails to restore the opaque frame, the window stays layered and falls back to `CUI_BACKDROP_TRANSLUCENT` so it can still present frames. Check `cui_app_backdrop` for the role in use.

`CUI_BACKDROP_TRANSLUCENT` and `CUI_BACKDROP_BLUR_ALWAYS` use a per-pixel layered window so only the background is transparent. Windows draws no system title bar, border or shadow for these modes. CUI fills the window edge to edge, with rounded corners and a one-pixel theme outline when it isn't maximized. Resizable windows keep their resize hit targets just inside the edges. Fully transparent client pixels are raised to alpha 1 so they still receive the mouse; the clipped corners stay outside the window.

For a title bar in a layered mode, set `cui_app_desc.custom_title_bar` and draw one with [`cui_title_bar`](components-more.md#title-bar). The other modes keep the system border and shadow, and keep the system caption only if `custom_title_bar` is off.

Windows deliberately replaces Mica, Mica Alt and desktop Acrylic with a neutral color when a window loses focus; that is system policy, not a CUI setting. `CUI_BACKDROP_BLUR_ALWAYS` keeps the blur in that state, at the cost of using an undocumented Windows API that may change in a future release. Its tint follows the light or dark theme. Set `.follow_system_theme = true` to follow the OS light/dark setting along with the material.

The roles are meant to map naturally to other platforms. A macOS backend would map `CUI_BACKDROP_WINDOW` to the under-window or window vibrancy, `CUI_BACKDROP_SIDEBAR` to the sidebar vibrancy, `CUI_BACKDROP_POPOVER` to the popover or HUD vibrancy, `CUI_BACKDROP_BLUR` and `CUI_BACKDROP_BLUR_ALWAYS` to the active or follows-window-state vibrancy, and `CUI_BACKDROP_TRANSLUCENT` to a cleared `NSWindow` background. A Linux backend would use the compositor's blur protocol or atom where it has one (for example `org_kde_kwin_blur` on Wayland, or the KWin and picom X11 atoms), and fall back to `CUI_BACKDROP_TRANSLUCENT` or an opaque window where there is none. Only the Win32 backend implements these roles today. Other backends leave the window opaque, reject every role except `CUI_BACKDROP_NONE`, and report `CUI_BACKDROP_NONE`.

The `backdrop` example switches between all the modes with keys 1-7 or by clicking; `CUI_BACKDROP=window|sidebar|popover|blur|blur-always|translucent|none` picks one at startup. The Windows names `mica`, `mica-alt`, `acrylic`, `acrylic-legacy` and `transparent` are accepted as aliases. The example keeps the system title bar and does not draw one itself, so the two layered modes have none; it says so on screen. An app that needs a title bar in those modes sets `custom_title_bar` and draws `cui_title_bar`, as [`examples/titlebar.c`](../examples/titlebar.c) shows.
