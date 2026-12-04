/*
 * Mohair - Big Muff Pi family emulation.
 *
 * Circuit-solver engine: four common-emitter stages (Ebers-Moll, both
 * junctions), the two diode feedback clippers (C6/C5 networks), the
 * passive tone stack and the op-amp (V4) path.  Component values are
 * switched by MODEL; the clippers and the transistor bias are solved
 * per sample with a small Newton iteration.
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef MOHAIR_ENGINE_HPP_INCLUDED
#define MOHAIR_ENGINE_HPP_INCLUDED

#include <cstdint>

namespace mohair {

// Parameter indices, matching DistrhoPluginInfo.h and presets/mohair.json.
enum Param {
    kParamSustain = 0,
    kParamTone,
    kParamVolume,
    kParamModel,      // 0..6
    kParamToneBypass, // 0 = tone active, 1 = bypass
    kParamMids,       // 0 = scoop, 1 = flat, 2 = hump
    kParamWicker,     // 0 = off, 1 = half, 2 = full
    kParamCount
};

enum Model {
    kModelTriangle = 0,
    kModelRamsHead,
    kModelOpAmp,
    kModelGreenRussian,
    kModelBlackRussian,
    kModelNYC,
    kModelToneWicker,
    kModelCount
};

class Engine
{
public:
    Engine();

    void prepare(double sampleRate);
    void reset();

    // Push the current parameter values (same order as Param).
    void setParams(const float* values);

    void process(const float* in, float* out, uint32_t frames);

public:
    struct Variant
    {
        // Q1
        double R2, R3, R4, R5, R6;
        double C1, C2;
        // sustain
        double R7, R8, R9, C3, C4;
        // Q2
        double R10, R11, R12, C5, C6;
        // interstage
        double R13, R14, C7;
        // Q3
        double R15, R16, R17, C8, C9;
        // tone
        double R18, R19, C10, C11, C12;
        // Q4
        double R20, R21, R22, R23, C13;
    };

    struct Stage
    {
        // configuration
        double Rc, Re, Rb, Rf, Rser, Rl;
        double Cf, C6, C5;
        double gBiasVcc, gBiasGnd;   // Q4 divider (0 for the others)
        bool diode;
        bool biasDivider;

        // conductances
        double gf, g6, g5;
        double grc, gre, grb, grf, grser, grl;

        // state: Miller cap, diode-branch caps
        double vMill, iMill;
        double v6, i6, v5, i5;

        // node solution (b, e, c, m) and DC point
        double x[4];
        double dc[4];

        // small-signal parameters at the DC point
        double gm, rpi, ro;
    };

    struct Tone
    {
        double vHp, iHp;   // C_HP
        double vLp, iLp;   // C_LP
        double x[4];       // s (after Q3 output R), hp, lp, w
        double dc[4];
    };

    struct OpAmp
    {
        // stage one-pole high-pass states (x, y)
        double hp1x, hp1y;
        double hp2x, hp2y;
        double hp3x, hp3y;
        // 741 feedback cap state
        double v7, i7;
        // tone stack cap states
        double vhp, ihp, vla, ila, vlp, ilp;
        // bypass high-pass state
        double vbp, ibp;
        // clipper node
        double vo;
        double dcVo;
    };

    void selectVariant(int model);
    void prepareStages();
    void solveStageDc(Stage& s);
    void prepareFilters();
    void solveDc();
    void resetStates();

    // per-sample blocks
    double runStage(Stage& s, double vin);
    double runSustain(double vc1);
    double runTone(double vc3, double& rth);
    double runQ4(double vw, double rth);
    double runOpAmp(double in);

    double runClipper741(double vin);
    double toneOpamp(double vo);
    double bypassOpamp(double vo);

    // helpers
    void solveStageNewton(Stage& s, double vin, bool dc);
    void updateStageStates(Stage& s, double vin);
    double hpOnePole(double in, double& x, double& y, double fc);
    static double hpOnePoleA(double in, double& x, double& y, double a);

    static double clampd(double x, double lo, double hi);

    // active variant
    Variant v;
    int fModel;
    int fPendingModel;
    int fMids;
    int fPendingMids;
    int fWicker;
    int fPendingWicker;
    int fToneBypass;
    int fPendingToneBypass;

    // smoothed controls
    double fSustain, fSustainTarget;
    double fTone, fToneTarget;
    double fVolume, fVolumeTarget;

    // discrete-switch fade
    int fFadeState;   // 0 normal, 1 fade out, 2 fade in
    int fFadePos;
    int fFadeLen;
    double fFadeGain;

    double fSampleRate;

    Stage q1, q2, q3, q4;
    Tone tone;
    OpAmp op;

    // inter-stage coupling high-passes (C1/C4/C7/C12) and output blocker
    struct OnePole { double x = 0.0, y = 0.0; };
    OnePole fPre1, fPre2, fPre3, fPre4, fOutHp;
    double fPreA1 = 0.0, fPreA2 = 0.0, fPreA3 = 0.0, fPreA4 = 0.0;

    // sustain C3 state and output DC blocker
    double fSusV, fSusI;
    double fOutHpX, fOutHpY;
};

} // namespace mohair

#endif
