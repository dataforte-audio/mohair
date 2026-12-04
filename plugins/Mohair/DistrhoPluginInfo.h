/*
 * Mohair - Big Muff Pi family emulation
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND   "Dataforte"
#define DISTRHO_PLUGIN_NAME    "Mohair"
#define DISTRHO_PLUGIN_URI     "http://dataforte.net/plugins/mohair"
#define DISTRHO_PLUGIN_CLAP_ID "net.dataforte.mohair"

#define DISTRHO_PLUGIN_BRAND_ID  Dfte
#define DISTRHO_PLUGIN_UNIQUE_ID mHai

#define DISTRHO_PLUGIN_HAS_UI          1
#define DISTRHO_PLUGIN_IS_RT_SAFE      1
#define DISTRHO_PLUGIN_NUM_INPUTS      1
#define DISTRHO_PLUGIN_NUM_OUTPUTS     1
#define DISTRHO_PLUGIN_WANT_PROGRAMS   1

// static modgui shipped in modgui/ (rendered from Artwork.hpp)
#define DISTRHO_PLUGIN_USES_MODGUI        1
#define DISTRHO_PLUGIN_USES_CUSTOM_MODGUI 1

#define DISTRHO_PLUGIN_LV2_CATEGORY    "lv2:DistortionPlugin"
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx|Distortion|Mono"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "audio-effect", "distortion", "mono"

#define DISTRHO_UI_USE_CAIRO       1
#define DISTRHO_UI_USER_RESIZABLE  1
#define DISTRHO_UI_DEFAULT_WIDTH   300
#define DISTRHO_UI_DEFAULT_HEIGHT  520

enum Parameters {
    kParamSustain,
    kParamTone,
    kParamVolume,
    kParamModel,
    kParamToneBypass,
    kParamMids,
    kParamWicker,
    kParamBypass,
    kParamCount
};

#endif // DISTRHO_PLUGIN_INFO_H_INCLUDED
