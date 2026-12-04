/*
 * Mohair - pedal artwork, drawn with cairo.
 *
 * Shared by the scalable plugin UI (UIMohair.cpp) and the modgui renderer
 * (tools/render_modgui.cpp), so the desktop GUI and the modgui match.
 * Everything is drawn in a fixed design space of W x H units.
 *
 * The look is our own: a warm oatmeal case with a rust woven band, dark
 * knobs and cream print, recalling a mohair blanket rather than any
 * pedal's trade dress. Names and branding are ours.
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <cairo.h>
#include <cmath>
#include <algorithm>

#include "BrandPath.hpp"

namespace mh_art {

constexpr double W = 300.0;
constexpr double H = 520.0;

struct RGB { double r, g, b; };
constexpr RGB kBodyTop    { 0.910, 0.866, 0.776 };
constexpr RGB kBodyBottom { 0.800, 0.742, 0.636 };
constexpr RGB kBandTop    { 0.760, 0.350, 0.180 };
constexpr RGB kBandBottom { 0.660, 0.270, 0.135 };
constexpr RGB kInk        { 0.180, 0.110, 0.065 };
constexpr RGB kCream      { 0.965, 0.930, 0.855 };
constexpr RGB kDark       { 0.145, 0.115, 0.095 };
constexpr RGB kChrome     { 0.780, 0.760, 0.720 };

enum Kind { kKnob, kSelector, kToggle, kFootswitch };

struct Control {
    int    param;
    Kind   kind;
    double x, y;
    double r;
    double w, h;
    double min, max;
};

// parameter indices (mirrors DistrhoPluginInfo.h)
enum { P_SUSTAIN, P_TONE, P_VOLUME, P_MODEL, P_TONEBYPASS, P_MIDS, P_WICKER,
       P_BYPASS, P_COUNT };

constexpr double KNOB_R   = 40.0;
constexpr double KNOB_BOX = 100.0;
constexpr double MODEL_R  = 36.0;
constexpr double MODEL_BOX = 120.0;
constexpr double TOGGLE_BOX = 60.0;
constexpr double LED_BOX  = 40.0;
constexpr double FOOT_BOX = 80.0;

constexpr double KX[3] = { 60.0, 150.0, 240.0 };
constexpr double KY = 150.0;
constexpr double MODEL_X = 150.0, MODEL_Y = 291.25;
constexpr double MODEL_NAME_Y = 336.0;
constexpr double TOGGLE_X[3] = { 60.0, 150.0, 240.0 };
constexpr double TOGGLE_Y = 410.0;
constexpr double LED_X = 150.0, LED_Y = 30.0;
constexpr double FOOT_X = 150.0, FOOT_Y = 477.5;

constexpr Control kControls[] = {
    { P_SUSTAIN,    kKnob,       KX[0],   KY,      KNOB_R + 4, 0, 0, 0, 10 },
    { P_TONE,       kKnob,       KX[1],   KY,      KNOB_R + 4, 0, 0, 0, 10 },
    { P_VOLUME,     kKnob,       KX[2],   KY,      KNOB_R + 4, 0, 0, 0, 10 },
    { P_MODEL,      kSelector,   MODEL_X, MODEL_Y, MODEL_BOX / 2, MODEL_BOX, MODEL_BOX, 0, 6 },
    { P_TONEBYPASS, kToggle,     TOGGLE_X[0], TOGGLE_Y, 0, TOGGLE_BOX, TOGGLE_BOX, 0, 1 },
    { P_MIDS,       kToggle,     TOGGLE_X[1], TOGGLE_Y, 0, TOGGLE_BOX, TOGGLE_BOX, 0, 2 },
    { P_WICKER,     kToggle,     TOGGLE_X[2], TOGGLE_Y, 0, TOGGLE_BOX, TOGGLE_BOX, 0, 2 },
    { P_BYPASS,     kFootswitch, FOOT_X,  FOOT_Y, 34.0, 0, 0, 0, 1 },
};

struct State {
    float value[P_COUNT] = { 5.0f, 5.0f, 5.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
};

// ---- helpers ---------------------------------------------------------
inline void set(cairo_t* cr, const RGB& c, double a = 1.0)
{
    cairo_set_source_rgba(cr, c.r, c.g, c.b, a);
}

inline void rounded_rect(cairo_t* cr, double x, double y, double w, double h, double r)
{
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, M_PI / 2, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 3 * M_PI / 2);
    cairo_close_path(cr);
}

enum Align { kLeft, kCenter, kRight };

inline void text(cairo_t* cr, const char* s, double x, double y, double size,
                 const RGB& c, Align align = kCenter, bool bold = true,
                 const char* family = "DejaVu Sans", double maxw = 0.0)
{
    cairo_save(cr);
    cairo_select_font_face(cr, family, CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    cairo_text_extents_t e;
    cairo_text_extents(cr, s, &e);
    const double sx = (maxw > 0.0 && e.x_advance > maxw) ? maxw / e.x_advance : 1.0;
    const double w = e.x_advance * sx;
    double x0 = x;
    if (align == kCenter) x0 = x - w / 2;
    else if (align == kRight) x0 = x - w;
    cairo_translate(cr, x0, y);
    cairo_scale(cr, sx, 1.0);
    cairo_move_to(cr, 0, 0);
    set(cr, c);
    cairo_show_text(cr, s);
    cairo_restore(cr);
    cairo_new_path(cr);
}

inline double knob_angle(double norm)
{
    const double deg = -150.0 + 300.0 * norm;
    return (deg - 90.0) * M_PI / 180.0;
}

inline cairo_pattern_t* body_gradient()
{
    cairo_pattern_t* g = cairo_pattern_create_linear(0, 0, 0, H);
    cairo_pattern_add_color_stop_rgb(g, 0, kBodyTop.r, kBodyTop.g, kBodyTop.b);
    cairo_pattern_add_color_stop_rgb(g, 1, kBodyBottom.r, kBodyBottom.g, kBodyBottom.b);
    return g;
}

// ---- parts -----------------------------------------------------------

inline void screw(cairo_t* cr, double x, double y)
{
    cairo_new_path(cr);
    cairo_arc(cr, x, y, 4.2, 0, 2 * M_PI);
    cairo_pattern_t* g = cairo_pattern_create_radial(x - 1, y - 1, 0.5, x, y, 5);
    cairo_pattern_add_color_stop_rgb(g, 0, 0.66, 0.64, 0.60);
    cairo_pattern_add_color_stop_rgb(g, 1, 0.34, 0.32, 0.29);
    cairo_set_source(cr, g);
    cairo_fill(cr);
    cairo_pattern_destroy(g);
    cairo_set_source_rgba(cr, 0.12, 0.10, 0.09, 0.8);
    cairo_set_line_width(cr, 1.0);
    cairo_move_to(cr, x - 2.4, y);
    cairo_line_to(cr, x + 2.4, y);
    cairo_stroke(cr);
}

inline void body(cairo_t* cr)
{
    // case
    cairo_rectangle(cr, 0, 0, W, H);
    cairo_pattern_t* g = body_gradient();
    cairo_set_source(cr, g);
    cairo_fill(cr);
    cairo_pattern_destroy(g);

    // woven texture
    cairo_save(cr);
    cairo_set_line_width(cr, 0.6);
    for (int i = 0; i < 46; ++i) {
        const double y = 3 + i * 11.3;
        set(cr, kInk, 0.035 + 0.012 * ((i % 3) == 0));
        cairo_move_to(cr, 0, y);
        cairo_line_to(cr, W, y + 1.5);
        cairo_stroke(cr);
    }
    for (int i = 0; i < 18; ++i) {
        const double x = 6 + i * 17.0;
        set(cr, kCream, 0.05);
        cairo_move_to(cr, x, 0);
        cairo_line_to(cr, x + 3, H);
        cairo_stroke(cr);
    }
    cairo_restore(cr);

    // rust band behind the knobs
    cairo_rectangle(cr, 0, 104, W, 124);
    cairo_pattern_t* bg = cairo_pattern_create_linear(0, 104, 0, 228);
    cairo_pattern_add_color_stop_rgb(bg, 0, kBandTop.r, kBandTop.g, kBandTop.b);
    cairo_pattern_add_color_stop_rgb(bg, 1, kBandBottom.r, kBandBottom.g, kBandBottom.b);
    cairo_set_source(cr, bg);
    cairo_fill(cr);
    cairo_pattern_destroy(bg);
    // stitched edges
    cairo_save(cr);
    cairo_set_line_width(cr, 0.9);
    const double dash[2] = { 3.0, 3.0 };
    cairo_set_dash(cr, dash, 2, 0);
    set(cr, kCream, 0.45);
    cairo_move_to(cr, 6, 108);
    cairo_line_to(cr, W - 6, 108);
    cairo_move_to(cr, 6, 224);
    cairo_line_to(cr, W - 6, 224);
    cairo_stroke(cr);
    cairo_restore(cr);

    // case edge
    cairo_rectangle(cr, 1.5, 1.5, W - 3, H - 3);
    cairo_set_line_width(cr, 2.4);
    set(cr, kInk, 0.55);
    cairo_stroke(cr);

    // logo
    text(cr, "MOHAIR", W / 2, 78, 35.0, kInk, kCenter, true, "DejaVu Sans", 240);
    text(cr, "F U Z Z   ·   D I S T O R T I O N", W / 2, 96, 6.4, kInk, kCenter, true);

    // knob labels in the band
    text(cr, "SUSTAIN", KX[0], 201, 7.6, kCream, kCenter, true, "DejaVu Sans", 76);
    text(cr, "TONE",    KX[1], 201, 7.6, kCream, kCenter, true, "DejaVu Sans", 76);
    text(cr, "VOLUME",  KX[2], 201, 7.6, kCream, kCenter, true, "DejaVu Sans", 76);

    // model label
    text(cr, "MODEL", MODEL_X, 246, 7.6, kInk, kCenter, true);
    // model name plate
    rounded_rect(cr, MODEL_X - 86, MODEL_NAME_Y - 9, 172, 20, 5);
    set(cr, kDark);
    cairo_fill(cr);
    cairo_set_line_width(cr, 0.8);
    set(cr, kCream, 0.35);
    rounded_rect(cr, MODEL_X - 86, MODEL_NAME_Y - 9, 172, 20, 5);
    cairo_stroke(cr);

    // toggle labels
    text(cr, "TONE",   TOGGLE_X[0], 367, 7.2, kInk, kCenter, true, "DejaVu Sans", 58);
    text(cr, "BYPASS", TOGGLE_X[0], 376, 6.2, kInk, kCenter, true, "DejaVu Sans", 58);
    text(cr, "MIDS",   TOGGLE_X[1], 373, 7.6, kInk, kCenter, true);
    text(cr, "WICKER", TOGGLE_X[2], 373, 7.6, kInk, kCenter, true);

    // footswitch (drawn here; the modgui overlay is transparent)
    cairo_new_path(cr);
    cairo_arc(cr, FOOT_X, FOOT_Y, 32, 0, 2 * M_PI);
    cairo_pattern_t* fg = cairo_pattern_create_radial(FOOT_X - 8, FOOT_Y - 8, 4,
                                                      FOOT_X, FOOT_Y, 36);
    cairo_pattern_add_color_stop_rgb(fg, 0, 0.70, 0.68, 0.64);
    cairo_pattern_add_color_stop_rgb(fg, 0.7, 0.46, 0.44, 0.41);
    cairo_pattern_add_color_stop_rgb(fg, 1, 0.28, 0.26, 0.24);
    cairo_set_source(cr, fg);
    cairo_fill(cr);
    cairo_pattern_destroy(fg);
    cairo_new_path(cr);
    cairo_arc(cr, FOOT_X, FOOT_Y, 23, 0, 2 * M_PI);
    cairo_set_line_width(cr, 1.4);
    set(cr, kInk, 0.55);
    cairo_stroke(cr);
    text(cr, "MOHAIR", FOOT_X, FOOT_Y + 3.5, 8.0, kCream, kCenter, true, "DejaVu Sans", 44);

    // LED bezel (the LED strip draws the dome)
    cairo_new_path(cr);
    cairo_arc(cr, LED_X, LED_Y, 10.5, 0, 2 * M_PI);
    set(cr, kDark);
    cairo_fill(cr);
    cairo_new_path(cr);
    cairo_arc(cr, LED_X, LED_Y, 8.0, 0, 2 * M_PI);
    set(cr, kInk, 0.9);
    cairo_fill(cr);

    // knob sockets
    for (int i = 0; i < 3; ++i) {
        cairo_new_path(cr);
        cairo_arc(cr, KX[i], KY, KNOB_R + 5, 0, 2 * M_PI);
        set(cr, kInk, 0.22);
        cairo_fill(cr);
    }
    // selector socket
    cairo_new_path(cr);
    cairo_arc(cr, MODEL_X, MODEL_Y - 6, MODEL_R + 6, 0, 2 * M_PI);
    set(cr, kInk, 0.20);
    cairo_fill(cr);

    // toggle sockets
    for (int i = 0; i < 3; ++i) {
        rounded_rect(cr, TOGGLE_X[i] - 13, TOGGLE_Y - 20, 26, 40, 6);
        set(cr, kInk, 0.28);
        cairo_fill(cr);
    }

    // maker line
    set(cr, kInk, 0.78);
    mh_brand::draw(cr, W / 2, 514, 9.0);

    // screws
    screw(cr, 14, 14);
    screw(cr, W - 14, 14);
    screw(cr, 14, H - 14);
    screw(cr, W - 14, H - 14);
}

inline void knob(cairo_t* cr, double cx, double cy, double r, double norm)
{
    const double a = knob_angle(norm);
    cairo_new_path(cr);

    cairo_pattern_t* sh = cairo_pattern_create_radial(cx + r * 0.12, cy + r * 0.18, r * 0.7,
                                                      cx + r * 0.12, cy + r * 0.18, r * 1.28);
    cairo_pattern_add_color_stop_rgba(sh, 0, 0, 0, 0, 0.50);
    cairo_pattern_add_color_stop_rgba(sh, 1, 0, 0, 0, 0.0);
    cairo_arc(cr, cx + r * 0.12, cy + r * 0.18, r * 1.28, 0, 2 * M_PI);
    cairo_set_source(cr, sh);
    cairo_fill(cr);
    cairo_pattern_destroy(sh);

    // knurled skirt
    const int lobes = 26, steps = 260;
    for (int i = 0; i <= steps; ++i) {
        const double t = i * 2 * M_PI / steps;
        const double rr = r * (0.955 + 0.035 * cos(lobes * t));
        if (i == 0) cairo_move_to(cr, cx + rr * cos(t), cy + rr * sin(t));
        else        cairo_line_to(cr, cx + rr * cos(t), cy + rr * sin(t));
    }
    cairo_close_path(cr);
    cairo_pattern_t* sk = cairo_pattern_create_linear(cx - r, cy - r, cx + r, cy + r);
    cairo_pattern_add_color_stop_rgb(sk, 0, 0.28, 0.23, 0.19);
    cairo_pattern_add_color_stop_rgb(sk, 0.55, 0.18, 0.15, 0.13);
    cairo_pattern_add_color_stop_rgb(sk, 1, 0.10, 0.08, 0.07);
    cairo_set_source(cr, sk);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(sk);
    cairo_set_source_rgba(cr, 0.06, 0.05, 0.04, 0.9);
    cairo_set_line_width(cr, r * 0.03);
    cairo_stroke(cr);

    // top
    cairo_new_path(cr);
    cairo_arc(cr, cx, cy, r * 0.78, 0, 2 * M_PI);
    cairo_pattern_t* tg = cairo_pattern_create_radial(cx - r * 0.2, cy - r * 0.25, r * 0.1,
                                                      cx, cy, r * 0.85);
    cairo_pattern_add_color_stop_rgb(tg, 0, 0.34, 0.29, 0.24);
    cairo_pattern_add_color_stop_rgb(tg, 1, 0.13, 0.11, 0.09);
    cairo_set_source(cr, tg);
    cairo_fill(cr);
    cairo_pattern_destroy(tg);

    // pointer
    cairo_save(cr);
    cairo_translate(cr, cx, cy);
    cairo_rotate(cr, a);
    cairo_set_line_width(cr, r * 0.10);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    set(cr, kCream);
    cairo_move_to(cr, 0, -r * 0.16);
    cairo_line_to(cr, 0, -r * 0.72);
    cairo_stroke(cr);
    cairo_restore(cr);
    cairo_new_path(cr);

    cairo_new_path(cr);
    cairo_arc(cr, cx, cy, r * 0.10, 0, 2 * M_PI);
    set(cr, kCream, 0.85);
    cairo_fill(cr);
}

inline void selector(cairo_t* cr, double cx, double cy, double r, int index)
{
    // tick marks
    cairo_save(cr);
    cairo_set_line_width(cr, 1.2);
    for (int i = 0; i < 7; ++i) {
        const double a = knob_angle(i / 6.0);
        set(cr, kInk, i == index ? 0.95 : 0.45);
        cairo_move_to(cr, cx + cos(a) * (r + 5), cy + sin(a) * (r + 5));
        cairo_line_to(cr, cx + cos(a) * (r + 10), cy + sin(a) * (r + 10));
        cairo_stroke(cr);
    }
    cairo_restore(cr);

    knob(cr, cx, cy, r, index / 6.0);
}

inline void toggle(cairo_t* cr, double cx, double cy, int pos, int count)
{
    // base plate
    rounded_rect(cr, cx - 12, cy - 18, 24, 36, 5);
    cairo_pattern_t* g = cairo_pattern_create_linear(cx - 12, cy - 18, cx + 12, cy + 18);
    cairo_pattern_add_color_stop_rgb(g, 0, 0.24, 0.20, 0.17);
    cairo_pattern_add_color_stop_rgb(g, 1, 0.11, 0.09, 0.08);
    cairo_set_source(cr, g);
    cairo_fill(cr);
    cairo_pattern_destroy(g);
    cairo_set_line_width(cr, 0.8);
    set(cr, kCream, 0.25);
    rounded_rect(cr, cx - 12, cy - 18, 24, 36, 5);
    cairo_stroke(cr);

    // lever: up = 2, middle = 1, down = 0
    const double t = count <= 2 ? (pos ? -1.0 : 1.0)
                                : (pos == 2 ? -1.0 : (pos == 1 ? 0.0 : 1.0));
    const double tipX = cx + 5.0 * t;
    const double tipY = cy - 14.0 * t;
    cairo_set_line_width(cr, 5.0);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    set(cr, kChrome);
    cairo_move_to(cr, cx, cy + 4);
    cairo_line_to(cr, tipX, tipY);
    cairo_stroke(cr);
    cairo_new_path(cr);
    cairo_arc(cr, tipX, tipY, 4.2, 0, 2 * M_PI);
    cairo_pattern_t* bg = cairo_pattern_create_radial(tipX - 1, tipY - 1, 0.5, tipX, tipY, 4.6);
    cairo_pattern_add_color_stop_rgb(bg, 0, 0.95, 0.93, 0.88);
    cairo_pattern_add_color_stop_rgb(bg, 1, 0.58, 0.56, 0.52);
    cairo_set_source(cr, bg);
    cairo_fill(cr);
    cairo_pattern_destroy(bg);
    cairo_new_path(cr);
    cairo_arc(cr, cx, cy + 4, 3.0, 0, 2 * M_PI);
    set(cr, kInk);
    cairo_fill(cr);
}

inline void led(cairo_t* cr, double cx, double cy, bool on)
{
    cairo_new_path(cr);
    cairo_arc(cr, cx, cy, 6.2, 0, 2 * M_PI);
    cairo_pattern_t* g = cairo_pattern_create_radial(cx - 1.5, cy - 2.0, 0.5, cx, cy, 6.5);
    if (on) {
        cairo_pattern_add_color_stop_rgb(g, 0, 1.0, 0.85, 0.55);
        cairo_pattern_add_color_stop_rgb(g, 0.45, 1.0, 0.42, 0.10);
        cairo_pattern_add_color_stop_rgb(g, 1, 0.62, 0.12, 0.02);
    } else {
        cairo_pattern_add_color_stop_rgb(g, 0, 0.36, 0.10, 0.06);
        cairo_pattern_add_color_stop_rgb(g, 1, 0.18, 0.04, 0.02);
    }
    cairo_set_source(cr, g);
    cairo_fill(cr);
    cairo_pattern_destroy(g);
    cairo_new_path(cr);
    cairo_arc(cr, cx, cy, 6.2, 0, 2 * M_PI);
    cairo_set_line_width(cr, 0.8);
    set(cr, kInk, 0.8);
    cairo_stroke(cr);
}

enum Layer { kLayerBody = 1, kLayerControls = 2, kLayerAll = 3 };

inline void draw(cairo_t* cr, const State& st, unsigned layers = kLayerAll)
{
    if (layers & kLayerBody)
        body(cr);
    if (layers & kLayerControls) {
        knob(cr, KX[0], KY, KNOB_R, st.value[P_SUSTAIN] / 10.0);
        knob(cr, KX[1], KY, KNOB_R, st.value[P_TONE] / 10.0);
        knob(cr, KX[2], KY, KNOB_R, st.value[P_VOLUME] / 10.0);

        const int model = std::max(0, std::min(6, int(st.value[P_MODEL] + 0.5f)));
        static const char* kNames[7] = {
            "TRIANGLE '69", "V2 '73", "OP-AMP '78", "SOVIET '91",
            "SOVIET '98", "NYC 2000", "WICKER '08"
        };
        selector(cr, MODEL_X, MODEL_Y - 6, MODEL_R, model);
        text(cr, kNames[model], MODEL_X, MODEL_NAME_Y + 3.0, 6.8, kCream, kCenter, true,
             "DejaVu Sans", 156);

        toggle(cr, TOGGLE_X[0], TOGGLE_Y, int(st.value[P_TONEBYPASS] + 0.5f), 2);
        toggle(cr, TOGGLE_X[1], TOGGLE_Y, int(st.value[P_MIDS] + 0.5f), 3);
        toggle(cr, TOGGLE_X[2], TOGGLE_Y, int(st.value[P_WICKER] + 0.5f), 3);

        led(cr, LED_X, LED_Y, st.value[P_BYPASS] < 0.5f);
    }
}

} // namespace mh_art
