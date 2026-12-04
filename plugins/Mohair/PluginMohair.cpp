/*
 * Mohair - Big Muff Pi family emulation
 * DPF plugin wrapper around the circuit-solver engine.
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "DistrhoPlugin.hpp"
#include "MohairEngine.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

// Preset table and parameter defaults, generated from presets/mohair.json
#include "Presets.hpp"

START_NAMESPACE_DISTRHO

static_assert(preset_data::kParamCount == static_cast<unsigned>(kParamBypass),
              "presets/mohair.json parameter list does not match DistrhoPluginInfo.h");

class PluginMohair : public Plugin
{
public:
    PluginMohair()
        : Plugin(kParamCount, preset_data::kCount, 0)
    {
        for (uint32_t i = 0; i < kParamBypass; ++i)
            fParams[i] = preset_data::kDefaults.value[i];
        fParams[kParamBypass] = 0.0f;

        fEngine.prepare(getSampleRate());
        fEngine.setParams(fParams);
        fDry.resize(getBufferSize());
        fFadeStep = 1.0f / (0.010f * static_cast<float>(getSampleRate()));
    }

protected:
    const char* getLabel() const override { return "mohair"; }
    const char* getDescription() const override
    {
        return "Emulation of the Big Muff Pi family: Triangle, Ram's Head, op-amp, "
               "Green and Black Russian, NYC reissue and Tone Wicker circuits, with "
               "tone bypass, a three-way mids switch and a three-way wicker switch.";
    }
    const char* getMaker() const override { return "Dataforte"; }
    const char* getHomePage() const override { return "https://github.com/dataforte-audio/mohair"; }
    const char* getLicense() const override { return "GPL-2.0-or-later"; }
    uint32_t getVersion() const override { return d_version(0, 1, 0); }
    int64_t getUniqueId() const override { return d_cconst('D', 'm', 'H', 'r'); }

    void initAudioPort(const bool input, const uint32_t index, AudioPort& port) override
    {
        port.groupId = kPortGroupMono;
        Plugin::initAudioPort(input, index, port);
        port.symbol = input ? "in" : "out";
        port.name   = input ? "In" : "Out";
    }

    void initParameter(const uint32_t index, Parameter& p) override
    {
        p.hints = kParameterIsAutomatable;
        p.ranges.min = 0.0f;
        p.ranges.max = 10.0f;
        p.ranges.def = 5.0f;

        switch (index)
        {
        case kParamSustain:  p.name = "SUSTAIN"; p.symbol = "sustain";  break;
        case kParamTone:     p.name = "TONE";    p.symbol = "tone";     break;
        case kParamVolume:   p.name = "VOLUME";  p.symbol = "volume";   break;
        case kParamModel:
            p.hints |= kParameterIsInteger;
            p.name = "MODEL"; p.symbol = "model";
            p.ranges.max = 6.0f;
            p.ranges.def = 1.0f;
            setEnum(p, { "Triangle '69", "V2 '73", "Op-Amp '78", "Soviet '91",
                         "Soviet '98", "NYC 2000", "Wicker '08" });
            break;
        case kParamToneBypass:
            p.hints |= kParameterIsInteger;
            p.name = "TONE BYPASS"; p.symbol = "tonebypass";
            p.ranges.max = 1.0f;
            p.ranges.def = 0.0f;
            setEnum(p, { "Tone active", "Tone bypass" });
            break;
        case kParamMids:
            p.hints |= kParameterIsInteger;
            p.name = "MIDS"; p.symbol = "mids";
            p.ranges.max = 2.0f;
            p.ranges.def = 0.0f;
            setEnum(p, { "Scoop", "Flat", "Hump" });
            break;
        case kParamWicker:
            p.hints |= kParameterIsInteger;
            p.name = "WICKER"; p.symbol = "wicker";
            p.ranges.max = 2.0f;
            p.ranges.def = 0.0f;
            setEnum(p, { "Off", "Half", "Full" });
            break;
        case kParamBypass:
            p.initDesignation(kParameterDesignationBypass);
            break;
        }

        if (index < kParamBypass)
            p.ranges.def = preset_data::kDefaults.value[index];
    }

    void initProgramName(const uint32_t index, String& name) override
    {
        if (index < preset_data::kCount)
            name = preset_data::kEntries[index].name;
    }

    void loadProgram(const uint32_t index) override
    {
        if (index >= preset_data::kCount)
            return;
        for (uint32_t i = 0; i < kParamBypass; ++i)
            fParams[i] = preset_data::kEntries[index].value[i];
    }

    float getParameterValue(const uint32_t index) const override
    {
        return index < kParamCount ? fParams[index] : 0.0f;
    }

    void setParameterValue(const uint32_t index, const float value) override
    {
        if (index < kParamCount)
            fParams[index] = value;
    }

    void activate() override
    {
        fEngine.reset();
        fWet = fParams[kParamBypass] > 0.5f ? 0.0f : 1.0f;
    }

    void deactivate() override {}

    void bufferSizeChanged(const uint32_t newBufferSize) override
    {
        fDry.resize(newBufferSize);
    }

    void sampleRateChanged(const double newSampleRate) override
    {
        fEngine.prepare(newSampleRate);
        fEngine.setParams(fParams);
        fFadeStep = 1.0f / (0.010f * static_cast<float>(newSampleRate));
    }

    void run(const float** inputs, float** outputs, const uint32_t frames) override
    {
        const float* const in = inputs[0];
        float* const out = outputs[0];
        if (frames == 0)
            return;

        const float target = fParams[kParamBypass] > 0.5f ? 0.0f : 1.0f;
        const bool fading = fWet != target;

        if (fading || target == 0.0f)
            std::memcpy(fDry.data(), in, sizeof(float) * frames);

        fEngine.setParams(fParams);
        fEngine.process(in, out, frames);

        if (!fading && target == 1.0f)
            return;
        if (!fading) {
            std::memcpy(out, fDry.data(), sizeof(float) * frames);
            return;
        }
        for (uint32_t i = 0; i < frames; ++i)
        {
            if (fWet < target)
                fWet = std::min(target, fWet + fFadeStep);
            else if (fWet > target)
                fWet = std::max(target, fWet - fFadeStep);
            out[i] = fDry[i] + fWet * (out[i] - fDry[i]);
        }
    }

private:
    mohair::Engine fEngine;
    float fParams[kParamCount] = {};
    std::vector<float> fDry;
    float fWet = 1.0f;
    float fFadeStep = 0.002f;

    static void setEnum(Parameter& p, std::initializer_list<const char*> labels)
    {
        const uint32_t n = static_cast<uint32_t>(labels.size());
        ParameterEnumerationValue* const values = new ParameterEnumerationValue[n];
        uint32_t i = 0;
        for (const char* label : labels)
        {
            values[i].label = label;
            values[i].value = static_cast<float>(i);
            ++i;
        }
        p.enumValues.count = n;
        p.enumValues.restrictedMode = true;
        p.enumValues.values = values;
    }

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginMohair)
};

Plugin* createPlugin()
{
    return new PluginMohair();
}

END_NAMESPACE_DISTRHO
