/*
 * Mohair - scalable cairo UI (DPF).
 *
 * The pedal is drawn by Artwork.hpp in a fixed design space and scaled to
 * the window, keeping the aspect ratio. Interaction is mapped through the
 * artwork's control table:
 *   knobs      drag up/down (Shift: fine), wheel, double-click reset
 *   MODEL      click advances, Shift-click goes back, wheel steps
 *   switches   click advances, Shift-click goes back
 *   footswitch click toggles bypass
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "DistrhoUI.hpp"
#include "Artwork.hpp"
#include "Presets.hpp"

#include <algorithm>
#include <cmath>

START_NAMESPACE_DISTRHO

using DGL_NAMESPACE::CairoGraphicsContext;

static_assert(static_cast<int>(mh_art::P_COUNT) == static_cast<int>(kParamCount),
              "artwork and plugin parameter lists differ");

class UIMohair : public UI
{
public:
    UIMohair()
        : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT)
    {
        const double s = getScaleFactor();
        if (s != 1.0)
            setSize(static_cast<uint>(mh_art::W * s), static_cast<uint>(mh_art::H * s));
        setGeometryConstraints(static_cast<uint>(mh_art::W * 0.5 * s),
                               static_cast<uint>(mh_art::H * 0.5 * s), true, false);

        for (int i = 0; i < mh_art::P_COUNT; ++i)
            fDefaults[i] = fState.value[i];
    }

    ~UIMohair() override
    {
        if (fBodySurface != nullptr)
            cairo_surface_destroy(fBodySurface);
    }

protected:
    void parameterChanged(const uint32_t index, const float value) override
    {
        if (index < static_cast<uint32_t>(mh_art::P_COUNT)) {
            fState.value[index] = value;
            repaint();
        }
    }

    void programLoaded(const uint32_t index) override
    {
        if (index >= preset_data::kCount)
            return;
        for (uint32_t i = 0; i < static_cast<uint32_t>(mh_art::P_COUNT); ++i)
            fState.value[i] = preset_data::kEntries[index].value[i];
        repaint();
    }

    void onCairoDisplay(const CairoGraphicsContext& context) override
    {
        cairo_t* const cr = context.handle;
        updateTransform();

        cairo_set_source_rgb(cr, 0.10, 0.09, 0.08);
        cairo_paint(cr);

        ensureBody();
        cairo_save(cr);
        cairo_translate(cr, fOffX, fOffY);
        cairo_scale(cr, fScale, fScale);
        if (fBodySurface != nullptr) {
            cairo_save(cr);
            cairo_scale(cr, 1.0 / fBodyScale, 1.0 / fBodyScale);
            cairo_set_source_surface(cr, fBodySurface, 0, 0);
            cairo_paint(cr);
            cairo_restore(cr);
        }
        mh_art::draw(cr, fState, mh_art::kLayerControls);
        cairo_restore(cr);
    }

    bool onMouse(const MouseEvent& ev) override
    {
        if (ev.button != 1)
            return false;

        if (!ev.press) {
            if (fDragging >= 0) {
                editParameter(fDragging, false);
                fDragging = -1;
                return true;
            }
            return false;
        }

        const mh_art::Control* c = hit(ev.pos.getX(), ev.pos.getY());
        if (c == nullptr)
            return false;

        if (c->kind == mh_art::kKnob) {
            const bool dbl = c->param == fLastClickParam && ev.time - fLastClickTime < 350;
            fLastClickParam = c->param;
            fLastClickTime = ev.time;
            if (dbl) {
                setValue(c->param, fDefaults[c->param], true);
                return true;
            }
            fDragging = c->param;
            fDragY = ev.pos.getY();
            fDragValue = fState.value[c->param];
            editParameter(c->param, true);
            return true;
        }

        // selector and switches step on click (Shift goes back)
        float v = std::round(fState.value[c->param]);
        v += (ev.mod & kModifierShift) ? -1.0f : 1.0f;
        if (v > c->max) v = static_cast<float>(c->min);
        if (v < c->min) v = static_cast<float>(c->max);
        setValue(c->param, v, true);
        return true;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        if (fDragging < 0)
            return false;
        const mh_art::Control* c = control(fDragging);
        const double span = c->max - c->min;
        double pixelsPerTravel = 200.0 * fScale;
        if (ev.mod & kModifierShift)
            pixelsPerTravel *= 10.0;
        const double dv = (fDragY - ev.pos.getY()) / pixelsPerTravel * span;
        setValue(fDragging, static_cast<float>(fDragValue + dv), false);
        return true;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        const mh_art::Control* c = hit(ev.pos.getX(), ev.pos.getY());
        if (c == nullptr)
            return false;
        if (c->kind == mh_art::kKnob) {
            const double step = (c->max - c->min) / ((ev.mod & kModifierShift) ? 500.0 : 50.0);
            setValue(c->param, static_cast<float>(fState.value[c->param] + ev.delta.getY() * step), true);
            return true;
        }
        float v = std::round(fState.value[c->param]);
        v += ev.delta.getY() > 0.0 ? 1.0f : -1.0f;
        if (v > c->max) v = static_cast<float>(c->min);
        if (v < c->min) v = static_cast<float>(c->max);
        setValue(c->param, v, true);
        return true;
    }

private:
    mh_art::State fState;
    float fDefaults[mh_art::P_COUNT];
    cairo_surface_t* fBodySurface = nullptr;
    double fBodyScale = 0.0;
    double fScale = 1.0, fOffX = 0.0, fOffY = 0.0;
    int fDragging = -1;
    double fDragY = 0.0;
    double fDragValue = 0.0;
    int fLastClickParam = -1;
    uint fLastClickTime = 0;

    // The brushed-mohair case is thousands of strokes; render it once at
    // (at least) 2x design resolution and blit it. The controls are cheap
    // and are the only part that changes with a parameter.
    void ensureBody()
    {
        const double want = std::min(3.0, std::max(2.0, fScale));
        if (fBodySurface != nullptr && fBodyScale >= want - 0.01)
            return;
        if (fBodySurface != nullptr) {
            cairo_surface_destroy(fBodySurface);
            fBodySurface = nullptr;
        }
        fBodyScale = want;
        fBodySurface = cairo_image_surface_create(
            CAIRO_FORMAT_ARGB32,
            static_cast<int>(std::ceil(mh_art::W * want)),
            static_cast<int>(std::ceil(mh_art::H * want)));
        cairo_t* cr = cairo_create(fBodySurface);
        cairo_scale(cr, want, want);
        mh_art::draw(cr, fState, mh_art::kLayerBody);
        cairo_destroy(cr);
    }

    void updateTransform()
    {
        const double w = getWidth(), h = getHeight();
        fScale = std::min(w / mh_art::W, h / mh_art::H);
        fOffX = (w - mh_art::W * fScale) / 2.0;
        fOffY = (h - mh_art::H * fScale) / 2.0;
    }

    static const mh_art::Control* control(const int param)
    {
        for (const mh_art::Control& c : mh_art::kControls)
            if (c.param == param)
                return &c;
        return nullptr;
    }

    const mh_art::Control* hit(const double px, const double py)
    {
        updateTransform();
        const double x = (px - fOffX) / fScale;
        const double y = (py - fOffY) / fScale;
        for (const mh_art::Control& c : mh_art::kControls) {
            if (c.kind == mh_art::kKnob || c.kind == mh_art::kFootswitch) {
                const double dx = x - c.x, dy = y - c.y;
                if (dx * dx + dy * dy <= c.r * c.r)
                    return &c;
            } else {
                if (std::abs(x - c.x) <= c.w / 2 && std::abs(y - c.y) <= c.h / 2)
                    return &c;
            }
        }
        return nullptr;
    }

    void setValue(const int param, float value, const bool gesture)
    {
        const mh_art::Control* c = control(param);
        value = std::max(static_cast<float>(c->min), std::min(static_cast<float>(c->max), value));
        if (c->kind != mh_art::kKnob)
            value = std::round(value);
        if (gesture)
            editParameter(param, true);
        fState.value[param] = value;
        setParameterValue(param, value);
        if (gesture)
            editParameter(param, false);
        repaint();
    }

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(UIMohair)
};

UI* createUI()
{
    return new UIMohair();
}

END_NAMESPACE_DISTRHO
