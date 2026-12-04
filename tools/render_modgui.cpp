/*
 * Renders the modgui for Mohair from the same cairo artwork as the plugin
 * UI (plugins/Mohair/Artwork.hpp).
 *
 *   render_modgui <outdir>            modgui images, icon.html, stylesheet.css
 *                                     and modgui.ttl
 *   render_modgui --preview <file> [scale [v0 v1 ...]]
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "../plugins/Mohair/Artwork.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

using namespace mh_art;

static constexpr double CSS_SCALE = 0.8;
static constexpr double IMG_SCALE = 2.0;
static constexpr int KNOB_FRAMES = 61;

static bool g_fractional = false;

static std::string px(double design)
{
    const double v = design * CSS_SCALE;
    if (std::fabs(v - std::round(v)) > 1e-6) {
        std::fprintf(stderr, "error: CSS value %g px is not a whole pixel\n", v);
        g_fractional = true;
    }
    char b[32];
    std::snprintf(b, sizeof b, "%gpx", v);
    return b;
}

static std::string place(double x, double y, double box)
{
    return "left: " + px(x - box / 2) + "; top: " + px(y - box / 2) +
           "; width: " + px(box) + "; height: " + px(box) + ";";
}

static std::string film(const char* img, int frames, double box)
{
    return std::string("background-image: url(/resources/") + img +
           "{{{ns}}}); background-repeat: no-repeat; background-size: " +
           px(box * frames) + " " + px(box) + ";";
}

static bool save(cairo_surface_t* s, const std::string& path)
{
    if (cairo_surface_write_to_png(s, path.c_str()) != CAIRO_STATUS_SUCCESS) {
        std::fprintf(stderr, "cannot write %s\n", path.c_str());
        return false;
    }
    std::printf("wrote %s (%dx%d)\n", path.c_str(),
                cairo_image_surface_get_width(s), cairo_image_surface_get_height(s));
    return true;
}

static bool write_text(const std::string& path, const std::string& body)
{
    std::ofstream f(path);
    f << body;
    std::printf("wrote %s\n", path.c_str());
    return bool(f);
}

static cairo_surface_t* surface(double w, double h, double scale, cairo_t** cr)
{
    cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
                                                    (int)std::lround(w * scale),
                                                    (int)std::lround(h * scale));
    *cr = cairo_create(s);
    cairo_scale(*cr, scale, scale);
    return s;
}

static bool pedal(const std::string& path, unsigned layers, double scale, const State& st = State())
{
    cairo_t* cr;
    cairo_surface_t* s = surface(W, H, scale, &cr);
    draw(cr, st, layers);
    cairo_destroy(cr);
    const bool ok = save(s, path);
    cairo_surface_destroy(s);
    return ok;
}

template <typename F>
static bool strip(const std::string& path, int frames, double box, double scale, F fn)
{
    cairo_t* cr;
    cairo_surface_t* s = surface(box * frames, box, scale, &cr);
    for (int i = 0; i < frames; ++i) {
        cairo_save(cr);
        cairo_translate(cr, i * box + box / 2, box / 2);
        fn(cr, i);
        cairo_restore(cr);
    }
    cairo_destroy(cr);
    const bool ok = save(s, path);
    cairo_surface_destroy(s);
    return ok;
}

static const char* kJacks = R"(    <div class="mod-pedal-input">
        {{#effect.ports.audio.input}}
        <div class="mod-input mod-input-disconnected" title="{{name}}" mod-role="input-audio-port" mod-port-symbol="{{symbol}}">
            <div class="mod-pedal-input-image"></div>
        </div>
        {{/effect.ports.audio.input}}
        {{#effect.ports.midi.input}}
        <div class="mod-input mod-input-disconnected" title="{{name}}" mod-role="input-midi-port" mod-port-symbol="{{symbol}}">
            <div class="mod-pedal-input-image"></div>
        </div>
        {{/effect.ports.midi.input}}
        {{#effect.ports.cv.input}}
        <div class="mod-input mod-input-disconnected" title="{{name}}" mod-role="input-cv-port" mod-port-symbol="{{symbol}}">
            <div class="mod-pedal-input-image"></div>
        </div>
        {{/effect.ports.cv.input}}
    </div>
    <div class="mod-pedal-output">
        {{#effect.ports.audio.output}}
        <div class="mod-output mod-output-disconnected" title="{{name}}" mod-role="output-audio-port" mod-port-symbol="{{symbol}}">
            <div class="mod-pedal-output-image"></div>
        </div>
        {{/effect.ports.audio.output}}
        {{#effect.ports.midi.output}}
        <div class="mod-output mod-output-disconnected" title="{{name}}" mod-role="output-midi-port" mod-port-symbol="{{symbol}}">
            <div class="mod-pedal-output-image"></div>
        </div>
        {{/effect.ports.midi.output}}
        {{#effect.ports.cv.output}}
        <div class="mod-output mod-output-disconnected" title="{{name}}" mod-role="output-cv-port" mod-port-symbol="{{symbol}}">
            <div class="mod-pedal-output-image"></div>
        </div>
        {{/effect.ports.cv.output}}
    </div>
)";

static bool write_modgui_text(const std::string& dir)
{
    std::string html =
        "<div class=\"mod-pedal mh-pedal\">\n"
        "    <div mod-role=\"drag-handle\" class=\"mod-drag-handle\"></div>\n"
        "    <div class=\"mh-knob mh-sustain\" mod-role=\"input-control-port\" mod-port-symbol=\"sustain\" mod-widget=\"film\"></div>\n"
        "    <div class=\"mh-knob mh-tone\" mod-role=\"input-control-port\" mod-port-symbol=\"tone\" mod-widget=\"film\"></div>\n"
        "    <div class=\"mh-knob mh-volume\" mod-role=\"input-control-port\" mod-port-symbol=\"volume\" mod-widget=\"film\"></div>\n"
        "    <div class=\"mh-model\" mod-role=\"input-control-port\" mod-port-symbol=\"model\" mod-widget=\"film\"></div>\n"
        "    <div class=\"mh-toggle mh-tonebypass\" mod-role=\"input-control-port\" mod-port-symbol=\"tonebypass\" mod-widget=\"film\"></div>\n"
        "    <div class=\"mh-toggle mh-mids\" mod-role=\"input-control-port\" mod-port-symbol=\"mids\" mod-widget=\"film\"></div>\n"
        "    <div class=\"mh-toggle mh-wicker\" mod-role=\"input-control-port\" mod-port-symbol=\"wicker\" mod-widget=\"film\"></div>\n"
        "    <div class=\"mh-led mod-light\" mod-role=\"bypass-light\"></div>\n"
        "    <div class=\"mh-foot mod-footswitch\" mod-role=\"bypass\"></div>\n";
    html += kJacks;
    html += "</div>\n";

    std::string css = "/* generated by tools/render_modgui.cpp from Artwork.hpp -- do not edit */\n";
    css += ".mh-pedal { position: relative; width: " + px(W) + "; height: " + px(H) +
           "; background-image: url(/resources/pedal.png{{{ns}}}); background-size: " +
           px(W) + " " + px(H) + "; background-repeat: no-repeat; }\n";
    css += ".mh-pedal .mh-knob, .mh-pedal .mh-model, .mh-pedal .mh-toggle,"
           " .mh-pedal .mh-led, .mh-pedal .mh-foot { position: absolute; cursor: pointer; z-index: 30; }\n";
    css += ".mh-pedal .mh-sustain { " + place(KX[0], KY, KNOB_BOX) + " " + film("knob.png", KNOB_FRAMES, KNOB_BOX) + " }\n";
    css += ".mh-pedal .mh-tone { " + place(KX[1], KY, KNOB_BOX) + " " + film("knob.png", KNOB_FRAMES, KNOB_BOX) + " }\n";
    css += ".mh-pedal .mh-volume { " + place(KX[2], KY, KNOB_BOX) + " " + film("knob.png", KNOB_FRAMES, KNOB_BOX) + " }\n";
    css += ".mh-pedal .mh-model { " + place(MODEL_X, MODEL_Y, MODEL_BOX) + " " + film("model.png", 7, MODEL_BOX) + " }\n";
    css += ".mh-pedal .mh-tonebypass { " + place(TOGGLE_X[0], TOGGLE_Y, TOGGLE_BOX) + " " + film("toggle2.png", 2, TOGGLE_BOX) + " }\n";
    css += ".mh-pedal .mh-mids { " + place(TOGGLE_X[1], TOGGLE_Y, TOGGLE_BOX) + " " + film("toggle3.png", 3, TOGGLE_BOX) + " }\n";
    css += ".mh-pedal .mh-wicker { " + place(TOGGLE_X[2], TOGGLE_Y, TOGGLE_BOX) + " " + film("toggle3.png", 3, TOGGLE_BOX) + " }\n";
    css += ".mod-pedal.mh-pedal .mh-led { " + place(LED_X, LED_Y, LED_BOX) + " " + film("led.png", 2, LED_BOX) + " background-position: 0px 0px; }\n";
    css += ".mod-pedal.mh-pedal .mh-led.off { background-position: 0px 0px; }\n";
    css += ".mod-pedal.mh-pedal .mh-led.on { background-position: -" + px(LED_BOX) + " 0px; }\n";
    css += ".mh-pedal .mh-foot { " + place(FOOT_X, FOOT_Y, FOOT_BOX) + " border-radius: 50%; }\n";
    css += ".mh-pedal .mod-pedal-input, .mh-pedal .mod-pedal-output { top: " + px(300) + "; }\n";

    const std::string ttl =
        "@prefix modgui: <http://moddevices.com/ns/modgui#> .\n"
        "@prefix lv2:    <http://lv2plug.in/ns/lv2core#> .\n\n"
        "<http://dataforte.net/plugins/mohair>\n"
        "    modgui:gui [\n"
        "        modgui:resourcesDirectory <modgui> ;\n"
        "        modgui:iconTemplate <modgui/icon.html> ;\n"
        "        modgui:stylesheet <modgui/stylesheet.css> ;\n"
        "        modgui:screenshot <modgui/screenshot.png> ;\n"
        "        modgui:thumbnail <modgui/thumbnail.png> ;\n"
        "        modgui:brand \"Dataforte\" ;\n"
        "        modgui:label \"Mohair\" ;\n"
        "    ] .\n";

    return write_text(dir + "/icon.html", html) &&
           write_text(dir + "/stylesheet.css", css) &&
           write_text(dir + "/modgui.ttl", ttl);
}

int main(int argc, char** argv)
{
    if (argc >= 3 && std::string(argv[1]) == "--preview") {
        const double scale = argc >= 4 ? std::atof(argv[3]) : 1.0;
        State st;
        for (int i = 4; i < argc && i - 4 < P_COUNT; ++i)
            st.value[i - 4] = static_cast<float>(std::atof(argv[i]));
        return pedal(argv[2], kLayerAll, scale, st) ? 0 : 1;
    }
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <outdir> | --preview <file.png> [scale [values...]]\n", argv[0]);
        return 1;
    }
    const std::string dir = argv[1];
    const double sc = CSS_SCALE * IMG_SCALE;
    bool ok = true;

    ok &= pedal(dir + "/pedal.png", kLayerBody, sc);
    ok &= strip(dir + "/knob.png", KNOB_FRAMES, KNOB_BOX, sc, [](cairo_t* cr, int i) {
        knob(cr, 0, 0, KNOB_R, i / double(KNOB_FRAMES - 1));
    });
    ok &= strip(dir + "/model.png", 7, MODEL_BOX, sc, [](cairo_t* cr, int i) {
        selector(cr, 0, -6, MODEL_R, i);
        static const char* names[7] = {
            "TRIANGLE '69", "V2 '73", "OP-AMP '78", "SOVIET '91",
            "SOVIET '98", "NYC 2000", "WICKER '08"
        };
        text(cr, names[i], 0, MODEL_NAME_Y - MODEL_Y + 3.0, 6.8, kCream, kCenter, true,
             "DejaVu Sans", 108);
    });
    ok &= strip(dir + "/toggle2.png", 2, TOGGLE_BOX, sc, [](cairo_t* cr, int i) {
        toggle(cr, 0, 0, i, 2);
    });
    ok &= strip(dir + "/toggle3.png", 3, TOGGLE_BOX, sc, [](cairo_t* cr, int i) {
        toggle(cr, 0, 0, i, 3);
    });
    ok &= strip(dir + "/led.png", 2, LED_BOX, sc, [](cairo_t* cr, int i) {
        led(cr, 0, 0, i == 1);
    });
    ok &= pedal(dir + "/screenshot.png", kLayerAll, CSS_SCALE);
    ok &= pedal(dir + "/thumbnail.png", kLayerAll, CSS_SCALE * 0.3);

    ok &= write_modgui_text(dir);
    if (g_fractional) {
        std::fprintf(stderr, "error: fix the layout in Artwork.hpp (positions must snap to "
                             "1.25 design units)\n");
        return 1;
    }
    return ok ? 0 : 1;
}
