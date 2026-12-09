// images.h - ask the terminal whether it can show Sixel or ReGIS pictures, and tell vtscreen.
//
// Scenes can add pictures over their letters: made of pixels (a Raster), or of shapes (a vtpen Drawing: line art, say). That only
// works on a terminal that understands Sixel or ReGIS, so a program that runs scenes calls vtshow_enable_images() once, before
// it opens a Display. It uses vtpen's probe (https://github.com/briefnotion/vtpen) to ask, and says so to
// vtscreen::set_image_support (Sixel) and set_regis_support (ReGIS, which draws shapes as lines).
// It does nothing, and everything stays letters, when:
//   - vtscreen is too old to have pictures made of pixels (no VTSCREEN_IMAGES),
//   - vtpen's headers are not on the include path (compile with -I<vtpen>/include),
//   - its input or output is not a terminal (a Unix terminal, or the Windows console),
//   - the terminal does not answer or does not do Sixel or ReGIS, or
//   - the environment variable VTSHOW_NO_IMAGES is set (to compare with and without).
// VTSHOW_NO_REGIS=1 keeps drawings as Sixel pixels on a terminal that also does ReGIS (to compare the two).
#pragma once

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <string>

#include "vtscreen/vtscreen.h"

#if defined(VTSCREEN_IMAGES) && defined(_WIN32) && __has_include("vtpen_probe_win.h")
#include <io.h>

#include "vtpen_probe_win.h"
#define VTSHOW_CAN_PROBE 1
#define VTSHOW_ISATTY(fd) _isatty(fd)
#elif defined(VTSCREEN_IMAGES) && !defined(_WIN32) && __has_include("vtpen_probe_posix.h")
#include <unistd.h>

#include "vtpen_probe_posix.h"
#define VTSHOW_CAN_PROBE 1
#define VTSHOW_ISATTY(fd) isatty(fd)
#endif

#ifdef VTSHOW_CAN_PROBE
using VtshowCaps = vtpen::Capabilities;
#else
struct VtshowCaps {};                    // (no probe here: nothing to hold)
#endif

#ifdef VTSHOW_CAN_PROBE
// Tell vtscreen what the terminal can draw, from what it said: Sixel pixels, and ReGIS for drawings made of shapes
// (VTSHOW_NO_REGIS=1 keeps drawings as pixels, to compare the two). The ReGIS screen is as big as the terminal says its pictures
// may be, at most the window; the terminal needs to say how big a cell is. What was said before is forgotten first, so this can
// be called again after a resize.
inline void vtshow_set_support(const vtpen::Capabilities& cap) {
    vtscreen::set_image_support(0, 0);
    if (cap.usable()) vtscreen::set_image_support(cap.cell_w, cap.cell_h);
#ifdef VTSCREEN_VECTORS
    vtscreen::set_regis_support(0, 0, 0, 0);
    if (cap.regis && cap.cell_w > 0 && cap.cell_h > 0 && !std::getenv("VTSHOW_NO_REGIS")) {
        int w = cap.max_width > 0 ? cap.max_width : 800, h = cap.max_height > 0 ? cap.max_height : 480;
        if (cap.window_w > 0) w = std::min(w, cap.window_w);
        if (cap.window_h > 0) h = std::min(h, cap.window_h);
        vtscreen::set_regis_support(cap.cell_w, cap.cell_h, w, h);
    }
#endif
}
#endif

// Ask the terminal once, before a Display is opened, and tell vtscreen. If `capabilities` is given it receives what the terminal
// said (to hand to a VtshowResize).
inline void vtshow_enable_images(VtshowCaps* capabilities = nullptr) {
#ifdef VTSHOW_CAN_PROBE
    if (std::getenv("VTSHOW_NO_IMAGES")) return;
    if (!VTSHOW_ISATTY(0) || !VTSHOW_ISATTY(1)) return;
    const vtpen::Capabilities cap = vtpen::probe_terminal(0, 1, 1000);
    if (capabilities) *capabilities = cap;
#ifdef VTSCREEN_VECTORS
    // How soft the edges of drawings shown as pixels are (1 hard, 4 smoothest; every step costs bytes: 2 is about a third
    // smaller than 4 and still looks smooth). VTSHOW_PEN_AA=N tries another value.
    if (const char* e = std::getenv("VTSHOW_PEN_AA")) {
        const int x = std::atoi(e);
        if (x > 0) vtscreen::g_vector_edge_levels = std::min(x, 8);
    }
#endif
    vtshow_set_support(cap);
#else
    (void)capabilities;
#endif
}

// Keeps vtscreen's idea of the terminal up to date when the window is resized. The sizes in pixels found at start-up are old after a
// resize, and a ReGIS screen cut from the old window no longer covers a bigger one. It asks again (vtpen's ResizeWatcher), takes the
// answers out of the keys, and tells vtscreen and the open Display. A program that runs its own loop uses it like this:
//
//   VtshowCaps cap; vtshow_enable_images(&cap);      // before the Display is opened
//   VtshowResize resize; resize.start(cap);
//   ... in the loop:
//   if (vtscreen::follow_resize(...)) { display.resize(...); resize.ask(); }
//   std::string typed = ...the bytes next_key() gave...;      // call it every frame, even with none
//   typed = resize.feed(typed, display, o.color);             // the keys, the terminal's answers taken out
//
// It does nothing, and holds no keys back, when the terminal did not answer at start-up, there is no probe (see above), or on Windows
// (vtpen has no resize watcher for the console yet).
class VtshowResize {
public:
#if defined(VTSHOW_CAN_PROBE) && !defined(_WIN32)
    void start(const VtshowCaps& capabilities) {
        if (capabilities.answered) watch_.reset(new vtpen::ResizeWatcher(capabilities, 1));
    }
    void ask() { if (watch_) watch_->ask(); }
    std::string feed(const std::string& bytes, vtscreen::Display& display, bool color) {
        if (!watch_) return bytes;
        std::string keys = watch_->feed(bytes);
        if (watch_->changed()) {
            vtshow_set_support(watch_->capabilities());
            display.enable_images(color ? vtscreen::g_image_cell_w : 0, color ? vtscreen::g_image_cell_h : 0);
#ifdef VTSCREEN_VECTORS
            display.enable_regis(color ? vtscreen::g_regis_cell_w : 0, color ? vtscreen::g_regis_cell_h : 0,
                                 color ? vtscreen::g_regis_surface_w : 0, color ? vtscreen::g_regis_surface_h : 0);
#endif
        }
        return keys;
    }
private:
    std::unique_ptr<vtpen::ResizeWatcher> watch_;
#else
    void start(const VtshowCaps&) {}
    void ask() {}
    std::string feed(const std::string& bytes, vtscreen::Display&, bool) { return bytes; }
#endif
};
