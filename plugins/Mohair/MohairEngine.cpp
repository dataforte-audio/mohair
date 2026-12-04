/*
 * Mohair - Big Muff Pi family emulation.
 *
 * Circuit solver.  Each transistor stage is solved on its own nodes with
 * an Ebers-Moll NPN (both junctions) and trapezoidal capacitor
 * companions; the two clippers add the anti-parallel diode pair and the
 * C6/C5 feedback network as a fourth node.  The passive tone stack and
 * the op-amp (V4) path are solved separately.  Stage-by-stage keeps the
 * Newton systems at 3x3 / 4x4, cheap enough for a Pi while still being
 * a circuit solve rather than a fitted transfer function.
 *
 * Sources: Aion FX Halo (Big Muff Pi) and Corvus (op-amp) traces,
 * Kit Rae's Big Muff Pi version schematics, ElectroSmash's V3 analysis.
 *
 * Copyright (C) 2026 Dataforte
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "MohairEngine.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>

namespace mohair {

namespace {

constexpr double kVT   = 0.02585;   // thermal voltage at 300 K
constexpr double kVCC  = 9.0;       // battery / supply rail
constexpr double kIS   = 6.0e-15;   // generic silicon NPN saturation current
constexpr double kBF   = 400.0;     // forward beta (2N5088 / BC550 class)
constexpr double kBR   = 3.0;       // reverse beta
constexpr double kISD  = 8.0e-15;   // 1N914 saturation current
constexpr double kPOT  = 100e3;     // Sustain / Tone / Volume, 100k linear
constexpr double kPOT_OPAMP = 10e3; // op-amp tone pot
constexpr double kPI   = 3.14159265358979323846;

inline double clampd(double x, double lo, double hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}

// exp with a linear extension above 38, and its derivative
inline double sexp(double x)
{
    if (x > 38.0)
        return std::exp(38.0) * (1.0 + (x - 38.0));
    return std::exp(x);
}

inline double sexpd(double x)
{
    return x > 38.0 ? std::exp(38.0) : std::exp(x);
}

// Small dense MNA system (max 4 unknowns).
struct Mna
{
    enum { N = 4 };
    double A[N][N];
    double b[N];
    const double* x;

    void clear()
    {
        std::memset(A, 0, sizeof A);
        std::memset(b, 0, sizeof b);
    }

    void R(int i, int j, double g)
    {
        if (i == j) { A[i][i] += g; return; }
        A[i][i] += g; A[j][j] += g;
        A[i][j] -= g; A[j][i] -= g;
    }

    // capacitor companion: current i->j = g*(vi-vj) - ieq
    void C(int i, int j, double g, double ieq)
    {
        if (g <= 0.0) return;
        R(i, j, g);
        b[i] += ieq;
        b[j] -= ieq;
    }

    // capacitor from node i to ground (ground is not an unknown)
    void Cg(int i, double g, double ieq)
    {
        if (g <= 0.0) return;
        A[i][i] += g;
        b[i] += ieq;
    }

    void bjt(int bi, int ci, int ei)
    {
        const double vb = x[bi], vc = x[ci], ve = x[ei];
        const double ebe = sexp((vb - ve) / kVT);
        const double ebc = sexp((vb - vc) / kVT);
        const double ib = kIS / kBF * (ebe - 1.0) + kIS / kBR * (ebc - 1.0);
        const double ic = kIS * (ebe - ebc) - kIS / kBR * (ebc - 1.0);
        const double ie = -(ib + ic);

        b[bi] -= ib;
        b[ci] -= ic;
        b[ei] -= ie;

        const double dib[3] = {
            kIS / kBF / kVT * ebe + kIS / kBR / kVT * ebc,
            -kIS / kBR / kVT * ebc,
            -kIS / kBF / kVT * ebe
        };
        const double dic[3] = {
            kIS / kVT * ebe - kIS / kVT * ebc - kIS / kBR / kVT * ebc,
            kIS / kVT * ebc + kIS / kBR / kVT * ebc,
            -kIS / kVT * ebe
        };
        const double die[3] = {
            -dib[0] - dic[0], -dib[1] - dic[1], -dib[2] - dic[2]
        };

        A[bi][bi] += dib[0]; A[bi][ci] += dib[1]; A[bi][ei] += dib[2];
        A[ci][bi] += dic[0]; A[ci][ci] += dic[1]; A[ci][ei] += dic[2];
        A[ei][bi] += die[0]; A[ei][ci] += die[1]; A[ei][ei] += die[2];

        b[bi] += dib[0] * vb + dib[1] * vc + dib[2] * ve;
        b[ci] += dic[0] * vb + dic[1] * vc + dic[2] * ve;
        b[ei] += die[0] * vb + die[1] * vc + die[2] * ve;
    }

    // linearised hybrid-pi NPN at the solved DC point (AC solve)
    void bjtLinear(int bi, int ci, int ei, double rpi, double gm, double ro)
    {
        const double gpi = 1.0 / rpi, go = 1.0 / ro;
        A[bi][bi] += gpi; A[bi][ei] -= gpi; A[ei][bi] -= gpi; A[ei][ei] += gpi;
        A[ci][bi] += gm;  A[ci][ei] -= gm;  A[ei][bi] -= gm;  A[ei][ei] += gm;
        A[ci][ci] += go;  A[ci][ei] -= go;  A[ei][ci] -= go;  A[ei][ei] += go;
    }

    // anti-parallel silicon pair between a and b
    void diodePair(int ai, int bi)
    {
        const double v = x[ai] - x[bi];
        const double a = clampd(v / kVT, -40.0, 40.0);
        const double ea = std::exp(a), inv = 1.0 / ea;
        const double sn = 0.5 * (ea - inv);
        const double cs = 0.5 * (ea + inv);
        const double i = 2.0 * kISD * sn;
        const double d = 2.0 * kISD / kVT * cs;
        b[ai] -= i;
        b[bi] += i;
        A[ai][ai] += d; A[ai][bi] -= d;
        A[bi][ai] -= d; A[bi][bi] += d;
        b[ai] += d * v;
        b[bi] -= d * v;
    }

    bool solve(double* out) const
    {
        double m[N][N + 1];
        for (int i = 0; i < N; ++i) {
            for (int j = 0; j < N; ++j) m[i][j] = A[i][j];
            m[i][N] = b[i];
        }
        for (int col = 0; col < N; ++col) {
            int piv = col;
            for (int r = col + 1; r < N; ++r)
                if (std::fabs(m[r][col]) > std::fabs(m[piv][col])) piv = r;
            if (std::fabs(m[piv][col]) < 1e-18) return false;
            if (piv != col)
                for (int j = col; j <= N; ++j) std::swap(m[piv][j], m[col][j]);
            const double inv = 1.0 / m[col][col];
            for (int r = col + 1; r < N; ++r) {
                const double f = m[r][col] * inv;
                if (f == 0.0) continue;
                for (int j = col; j <= N; ++j) m[r][j] -= f * m[col][j];
            }
        }
        for (int i = N - 1; i >= 0; --i) {
            double s = m[i][N];
            for (int j = i + 1; j < N; ++j) s -= m[i][j] * out[j];
            out[i] = s / m[i][i];
        }
        return true;
    }
};

} // namespace

// --------------------------------------------------------------------
// Component sets.  Values are the Aion FX "Big Muff Versions" table
// (compiled from Kit Rae's schematics); the op-amp model uses the Aion
// Corvus (1978 V4) values.
// --------------------------------------------------------------------

static const Engine::Variant kVariants[6] = {
    // Triangle 1969/70
    { 33e3, 100e3, 470e3, 100.0, 10e3, 100e-9, 500e-12,
      820.0, 8.2e3, 100e3, 100e-9, 100e-9,
      470e3, 100.0, 10e3, 500e-12, 100e-9,
      8.2e3, 100e3, 100e-9,
      470e3, 100.0, 15e3, 500e-12, 100e-9,
      33e3, 33e3, 4e-9, 10e-9, 100e-9,
      390e3, 100e3, 12e3, 2.7e3, 100e-9 },
    // Ram's Head '73 (Gilmour)
    { 33e3, 100e3, 470e3, 100.0, 10e3, 100e-9, 470e-12,
      560.0, 10e3, 100e3, 100e-9, 100e-9,
      470e3, 100.0, 10e3, 470e-12, 100e-9,
      10e3, 100e3, 100e-9,
      470e3, 100.0, 10e3, 470e-12, 100e-9,
      33e3, 33e3, 4e-9, 12e-9, 100e-9,
      470e3, 100e3, 10e3, 2.7e3, 100e-9 },
    // Green Russian (Civil War)
    { 39e3, 100e3, 470e3, 390.0, 12e3, 100e-9, 500e-12,
      1000.0, 10e3, 100e3, 100e-9, 100e-9,
      470e3, 390.0, 12e3, 500e-12, 47e-9,
      10e3, 100e3, 100e-9,
      470e3, 390.0, 12e3, 500e-12, 47e-9,
      22e3, 20e3, 3.9e-9, 10e-9, 100e-9,
      470e3, 100e3, 10e3, 2.7e3, 100e-9 },
    // Black Russian
    { 39e3, 100e3, 470e3, 390.0, 12e3, 100e-9, 470e-12,
      1000.0, 10e3, 100e3, 100e-9, 100e-9,
      470e3, 390.0, 12e3, 470e-12, 47e-9,
      10e3, 100e3, 100e-9,
      470e3, 390.0, 12e3, 470e-12, 47e-9,
      22e3, 20e3, 3.9e-9, 10e-9, 100e-9,
      470e3, 100e3, 10e3, 2.7e3, 100e-9 },
    // NYC reissue (2000)
    { 39e3, 100e3, 510e3, 100.0, 10e3, 1e-6, 470e-12,
      1800.0, 10e3, 100e3, 1e-6, 1e-6,
      470e3, 390.0, 10e3, 470e-12, 1e-6,
      10e3, 100e3, 1e-6,
      470e3, 390.0, 10e3, 470e-12, 1e-6,
      22e3, 22e3, 3.9e-9, 10e-9, 1e-6,
      470e3, 100e3, 10e3, 2e3, 1e-6 },
    // Tone Wicker (2008, wicker off)
    { 39e3, 100e3, 470e3, 120.0, 10e3, 1e-6, 470e-12,
      560.0, 10e3, 100e3, 470e-9, 1e-6,
      470e3, 120.0, 10e3, 470e-12, 1e-6,
      10e3, 100e3, 1e-6,
      470e3, 120.0, 10e3, 470e-12, 2.2e-6,
      27e3, 27e3, 3.3e-9, 10e-9, 470e-9,
      470e3, 100e3, 10e3, 2.2e3, 1e-6 },
};

// --------------------------------------------------------------------

Engine::Engine()
    : fModel(kModelRamsHead), fPendingModel(kModelRamsHead)
    , fMids(0), fPendingMids(0)
    , fWicker(0), fPendingWicker(0)
    , fToneBypass(0), fPendingToneBypass(0)
    , fSustain(0.5), fSustainTarget(0.5)
    , fTone(0.5), fToneTarget(0.5)
    , fVolume(0.5), fVolumeTarget(0.5)
    , fFadeState(0), fFadePos(0), fFadeLen(1), fFadeGain(1.0)
    , fSampleRate(48000.0)
    , fOutHpX(0.0), fOutHpY(0.0)
{
    std::memset(&v, 0, sizeof v);
    std::memset(&tone, 0, sizeof tone);
    std::memset(&op, 0, sizeof op);
}

double Engine::clampd(double x, double lo, double hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}

// --------------------------------------------------------------------
// setup
// --------------------------------------------------------------------

void Engine::selectVariant(int model)
{
    if (model == kModelOpAmp) {
        v = kVariants[1];   // keep the transistor stages valid
        return;
    }
    int idx = (model < kModelOpAmp) ? model : model - 1;
    if (idx < 0) idx = 0;
    if (idx > 5) idx = 5;
    v = kVariants[idx];
}

void Engine::prepareStages()
{
    const double wick = fWicker == 0 ? 1.0 : (fWicker == 1 ? 0.9 : 0.65);
    const double c2 = v.C2 * wick;
    const double c5 = v.C5 * wick;
    const double c8 = v.C8 * wick;

    q1.Rc = v.R6; q1.Re = v.R5; q1.Rb = v.R3; q1.Rf = v.R4;
    q1.Rser = v.R2; q1.Rl = 100e3;
    q1.Cf = c2; q1.C6 = 0; q1.C5 = 0;
    q1.diode = false; q1.biasDivider = false;

    q2.Rc = v.R12; q2.Re = v.R11; q2.Rb = v.R9; q2.Rf = v.R10;
    q2.Rser = v.R8; q2.Rl = 27e3;
    q2.Cf = 0; q2.C6 = v.C6; q2.C5 = c5;
    q2.diode = true; q2.biasDivider = false;

    q3.Rc = v.R17; q3.Re = v.R16; q3.Rb = v.R14; q3.Rf = v.R15;
    q3.Rser = v.R13 + 9700.0; q3.Rl = 50e3;
    q3.Cf = 0; q3.C6 = v.C9; q3.C5 = c8;
    q3.diode = true; q3.biasDivider = false;

    q4.Rc = v.R22; q4.Re = v.R23; q4.Rb = 0; q4.Rf = 0;
    q4.Rser = 25e3; q4.Rl = 100e3;
    q4.Cf = 0; q4.C6 = 0; q4.C5 = 0;
    q4.diode = false; q4.biasDivider = true;
    q4.gBiasVcc = 1.0 / v.R20;
    q4.gBiasGnd = 1.0 / v.R21;

    Stage* st[4] = { &q1, &q2, &q3, &q4 };
    for (Stage* s : st) {
        s->gf = s->Cf > 0 ? 2.0 * s->Cf * fSampleRate : 0.0;
        s->g6 = s->C6 > 0 ? 2.0 * s->C6 * fSampleRate : 0.0;
        s->g5 = s->C5 > 0 ? 2.0 * s->C5 * fSampleRate : 0.0;
        s->grc = 1.0 / s->Rc;
        s->gre = 1.0 / s->Re;
        s->grb = s->Rb > 0 ? 1.0 / s->Rb : 0.0;
        s->grf = s->Rf > 0 ? 1.0 / s->Rf : 0.0;
        s->grser = 1.0 / s->Rser;
        s->grl = 1.0 / s->Rl;
        if (!s->biasDivider) { s->gBiasVcc = 0.0; s->gBiasGnd = 0.0; }
        std::memset(s->x, 0, sizeof s->x);
        std::memset(s->dc, 0, sizeof s->dc);
    }

    tone.vHp = tone.iHp = 0.0;
    tone.vLp = tone.iLp = 0.0;
    std::memset(tone.x, 0, sizeof tone.x);
    std::memset(tone.dc, 0, sizeof tone.dc);
}

// Solve one stage at DC: caps open, input open, diode branch open.
void Engine::solveStageDc(Stage& s)
{
    s.x[0] = s.x[1] = s.x[2] = s.x[3] = 0.0;
    // warm start near a typical bias point
    s.x[0] = 0.65; s.x[1] = 0.05; s.x[2] = 5.0; s.x[3] = 0.0;

    for (int it = 0; it < 80; ++it) {
        Mna m;
        m.clear();
        m.x = s.x;
        const int b = 0, e = 1, c = 2, mm = 3;

        if (s.grb > 0) m.R(b, b, s.grb);
        if (s.gBiasVcc > 0) { m.R(b, b, s.gBiasVcc); m.b[b] += s.gBiasVcc * kVCC; }
        if (s.gBiasGnd > 0) m.R(b, b, s.gBiasGnd);
        if (s.grf > 0) m.R(b, c, s.grf);
        m.R(e, e, s.gre);
        m.R(c, c, s.grc);
        m.b[c] += s.grc * kVCC;
        m.R(c, c, s.grl);
        m.bjt(b, c, e);
        // m node: floating at DC; pin it
        m.A[mm][mm] = 1.0;
        m.b[mm] = 0.0;

        double nx[4];
        if (!m.solve(nx)) break;
        double err = 0.0;
        for (int i = 0; i < 4; ++i) { err = std::max(err, std::fabs(nx[i] - s.x[i])); s.x[i] = nx[i]; }
        if (err < 1e-10) break;
    }

    std::memcpy(s.dc, s.x, sizeof s.dc);
    const double vbe = s.dc[0] - s.dc[1];
    const double ic = kIS * (sexp(vbe / kVT) - 1.0);
    s.gm = std::max(ic, 1e-9) / kVT;
    s.rpi = kBF / s.gm;
    s.ro = (100.0 + std::max(s.dc[2], 0.0)) / std::max(ic, 1e-9);
}

void Engine::prepareFilters()
{
    const double twoPi = 2.0 * kPI;
    auto coef = [](double fc) {
        return std::exp(-2.0 * kPI * std::max(fc, 0.1) / 48000.0);
    };
    auto corner = [&](double R, double C) { return 1.0 / (twoPi * std::max(R, 1.0) * std::max(C, 1e-15)); };
    const double rsh1 = (v.R3 * q1.rpi) / (v.R3 + q1.rpi);
    const double rsh2 = (v.R9 * q2.rpi) / (v.R9 + q2.rpi);
    const double rsh3 = (v.R14 * q3.rpi) / (v.R14 + q3.rpi);
    const double rsh4 = (v.R20 * v.R21) / (v.R20 + v.R21);
    fPreA1 = coef(corner(v.R2 + rsh1, v.C1));
    fPreA2 = coef(corner(v.R8 + rsh2, v.C4));
    fPreA3 = coef(corner(v.R13 + 9700.0 + rsh3, v.C7));
    fPreA4 = coef(corner(25000.0 + rsh4, v.C12));
}

// Solve the tone stack at DC (caps open) for the Q4 coupling state.
void Engine::solveDc()
{
    solveStageDc(q1);
    solveStageDc(q2);
    solveStageDc(q3);
    solveStageDc(q4);

    // tone network DC: nodes s, hp, lp, w; source = Q3 collector
    {
        const double x = clampd(fTone, 1e-4, 1.0 - 1e-4);
        const double rtop = (1.0 - x) * kPOT;
        const double rbot = x * kPOT;
        const double grout = 1.0 / std::max(1.0 / (q3.grc + 1.0 / q3.ro + q3.grf), 1.0);
        Mna m;
        m.clear();
        m.x = tone.dc;
        const int sn = 0, hp = 1, lp = 2, w = 3;
        m.R(sn, sn, grout);
        m.b[sn] += grout * q3.dc[2];
        m.R(hp, hp, 1.0 / v.R18);
        m.R(sn, lp, 1.0 / v.R19);
        m.R(hp, w, 1.0 / std::max(rtop, 1.0));
        m.R(w, lp, 1.0 / std::max(rbot, 1.0));
        double n[4] = { 0, 0, 0, 0 };
        if (m.solve(n)) {
            tone.dc[0] = n[0]; tone.dc[1] = n[1];
            tone.dc[2] = n[2]; tone.dc[3] = n[3];
        }
    }
}

void Engine::resetStates()
{
    for (Stage* s : { &q1, &q2, &q3, &q4 }) {
        std::memset(s->x, 0, sizeof s->x);
        s->vMill = s->iMill = 0.0;
        s->v6 = s->i6 = s->v5 = s->i5 = 0.0;
    }
    fPre1.x = fPre1.y = 0.0;
    fPre2.x = fPre2.y = 0.0;
    fPre3.x = fPre3.y = 0.0;
    fPre4.x = fPre4.y = 0.0;
    fOutHp.x = fOutHp.y = 0.0;
    fOutHpX = q4.dc[2];
    fOutHpY = 0.0;
    fSusV = 0.0;
    fSusI = 0.0;

    tone.vHp = tone.vLp = 0.0;
    tone.iHp = tone.iLp = 0.0;

    op.vo = 0.0; op.v7 = 0.0; op.i7 = 0.0;
    op.hp1x = op.hp1y = op.hp2x = op.hp2y = op.hp3x = op.hp3y = 0.0;
    op.vhp = op.ihp = op.vla = op.ila = op.vlp = op.ilp = 0.0;
    op.vbp = op.ibp = 0.0;
}

void Engine::prepare(double sampleRate)
{
    fSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    fFadeLen = std::max(1, int(0.003 * fSampleRate));
    fModel = fPendingModel = kModelRamsHead;
    fMids = fPendingMids = 0;
    fWicker = fPendingWicker = 0;
    fToneBypass = fPendingToneBypass = 0;
    fSustain = fSustainTarget = 0.5;
    fTone = fToneTarget = 0.5;
    fVolume = fVolumeTarget = 0.5;
    selectVariant(fModel);
    prepareStages();
    solveDc();
    prepareFilters();
    resetStates();
    fFadeState = 2;
    fFadePos = 0;
    fFadeGain = 0.0;
}

void Engine::reset()
{
    selectVariant(fModel);
    prepareStages();
    solveDc();
    prepareFilters();
    resetStates();
}

void Engine::setParams(const float* values)
{
    fSustainTarget = clampd(values[kParamSustain], 0.0, 10.0) / 10.0;
    fToneTarget    = clampd(values[kParamTone], 0.0, 10.0) / 10.0;
    fVolumeTarget  = clampd(values[kParamVolume], 0.0, 10.0) / 10.0;

    const int model = int(clampd(values[kParamModel] + 0.5f, 0.0, kModelCount - 1));
    const int mids  = int(clampd(values[kParamMids] + 0.5f, 0.0, 2.0));
    const int wick  = int(clampd(values[kParamWicker] + 0.5f, 0.0, 2.0));
    const int tbyp  = values[kParamToneBypass] > 0.5f ? 1 : 0;

    if (model != fPendingModel || mids != fPendingMids ||
        wick != fPendingWicker || tbyp != fPendingToneBypass) {
        fPendingModel = model;
        fPendingMids = mids;
        fPendingWicker = wick;
        fPendingToneBypass = tbyp;
        if (fFadeState == 0) {
            fFadeState = 1;
            fFadePos = 0;
        }
    }
}

// --------------------------------------------------------------------
// one stage
// --------------------------------------------------------------------

double Engine::runStage(Stage& s, double vin)
{
    const int b = 0, e = 1, c = 2, mm = 3;

    double x[4] = { s.x[0], s.x[1], s.x[2], s.x[3] };
    for (int it = 0; it < 7; ++it) {
        Mna m;
        m.clear();
        m.x = x;

        if (s.grb > 0) m.R(b, b, s.grb);
        if (s.gBiasVcc > 0) m.R(b, b, s.gBiasVcc);
        if (s.gBiasGnd > 0) m.R(b, b, s.gBiasGnd);
        if (s.grf > 0) m.R(b, c, s.grf);
        m.R(e, e, s.gre);
        m.R(c, c, s.grc);
        m.R(c, c, s.grl);

        // input source through the series resistor (AC offset)
        m.A[b][b] += s.grser;
        m.b[b] += s.grser * vin;

        if (s.gf > 0)
            m.C(c, b, s.gf, s.gf * s.vMill + s.iMill);

        if (s.diode) {
            m.C(c, mm, s.g6, s.g6 * s.v6 + s.i6);
            m.C(mm, b, s.g5, s.g5 * s.v5 + s.i5);
            m.diodePair(mm, b);
        } else {
            m.A[mm][mm] = 1.0;
            m.b[mm] = 0.0;
        }

        m.bjtLinear(b, c, e, s.rpi, s.gm, s.ro);

        double nx[4];
        if (!m.solve(nx)) break;
        double err = 0.0;
        for (int i = 0; i < 4; ++i) { err = std::max(err, std::fabs(nx[i] - x[i])); x[i] = nx[i]; }
        if (err < 1e-8) break;
    }
    bool bad = false;
    for (int i = 0; i < 4; ++i) if (!std::isfinite(x[i])) bad = true;
    if (bad) std::memcpy(x, s.dc, sizeof s.x);
    std::memcpy(s.x, x, sizeof s.x);

    if (s.gf > 0) {
        const double ieqMill = s.gf * s.vMill + s.iMill;
        const double vNew = x[c] - x[b];
        s.iMill = s.gf * vNew - ieqMill;
        s.vMill = vNew;
    }
    return x[c];
}

// --------------------------------------------------------------------
// sustain divider: Q1 collector -> C3 -> pot -> wiper
// --------------------------------------------------------------------

double Engine::runSustain(double vc1)
{
    const double xpos = clampd(fSustain, 1e-4, 1.0 - 1e-4);
    const double rtop = (1.0 - xpos) * kPOT;
    const double rbot = xpos * kPOT;
    const double r7 = v.R7;
    const double rl = v.R8 + (v.R9 * q2.rpi) / (v.R9 + q2.rpi);

    const double g3 = 2.0 * v.C3 * fSampleRate;
    const double ieq = g3 * fSusV + fSusI;
    const double grout = 1.0 / std::max(1.0 / (q1.grc + 1.0 / q1.ro + q1.grf), 1.0);
    const double gx = g3 * grout / (g3 + grout);

    Mna m;
    m.clear();
    m.x = tone.x;
    const int p = 0, w = 1;
    m.R(p, p, gx);
    m.b[p] += gx * vc1 - ieq * grout / (g3 + grout);
    m.R(p, w, 1.0 / std::max(rtop, 1.0));
    m.R(w, w, 1.0 / std::max(rbot + r7, 1.0));
    m.R(w, w, 1.0 / std::max(rl, 1.0));

    m.A[2][2] = 1.0; m.b[2] = 0.0;
    m.A[3][3] = 1.0; m.b[3] = 0.0;
    double n[4] = { 0.0, 0.0, 0.0, 0.0 };
    if (!m.solve(n)) return 0.0;

    const double vp = n[p];
    const double vw = n[w];
    const double va = (grout * vc1 + g3 * vp + ieq) / (grout + g3);
    fSusV = va - vp;
    fSusI = g3 * fSusV - ieq;
    (void)gx;
    return vw;
}

// --------------------------------------------------------------------
// tone stack: Q3 collector -> HP/LP -> pot -> wiper
// --------------------------------------------------------------------

double Engine::runTone(double vc3, double& rth)
{
    const double xpos = clampd(fTone, 1e-4, 1.0 - 1e-4);
    const double rtop = (1.0 - xpos) * kPOT;
    const double rbot = xpos * kPOT;
    rth = std::max(1.0, rtop * rbot / std::max(rtop + rbot, 1.0));

    // mids: scoop = stock HP/LP; flat = C10 on both; hump = C10 + open LP
    double chp = v.C10;   // high-pass series cap (the smaller one)
    double clp = v.C11;   // low-pass shunt cap (the larger one)
    if (fMids >= 1) clp = v.C10;
    if (fMids >= 2) clp = 1e-12;

    const double ghp = 2.0 * chp * fSampleRate;
    const double glp = 2.0 * clp * fSampleRate;
    const double ieqHp = ghp * tone.vHp + tone.iHp;
    const double ieqLp = glp * tone.vLp + tone.iLp;
    const double grout = 1.0 / std::max(1.0 / (q3.grc + 1.0 / q3.ro + q3.grf), 1.0);

    // nodes: s (after Q3 output resistance), hp, lp, w
    Mna m;
    m.clear();
    m.x = tone.x;
    const int sn = 0, hp = 1, lp = 2, w = 3;
    m.R(sn, sn, grout);
    m.b[sn] += grout * vc3;
    // C_HP from s to hp
    m.C(sn, hp, ghp, ieqHp);
    m.R(hp, hp, 1.0 / v.R18);
    // LP: R19 from s to lp, C_LP from lp to ground
    m.R(sn, lp, 1.0 / v.R19);
    m.Cg(lp, glp, ieqLp);
    // pot
    m.R(hp, w, 1.0 / std::max(rtop, 1.0));
    m.R(w, lp, 1.0 / std::max(rbot, 1.0));

    double n[4] = { 0.0, 0.0, 0.0, 0.0 };
    if (!m.solve(n)) return 0.0;

    tone.x[0] = n[sn]; tone.x[1] = n[hp]; tone.x[2] = n[lp]; tone.x[3] = n[w];
    tone.vHp = n[sn] - n[hp];
    tone.iHp = ghp * tone.vHp - ieqHp;
    tone.vLp = n[lp];
    tone.iLp = glp * tone.vLp - ieqLp;
    return n[w];
}

// --------------------------------------------------------------------
// output stage (Q4) and volume
// --------------------------------------------------------------------

double Engine::runQ4(double vw, double rth)
{
    q4.Rser = std::max(rth, 1.0);
    q4.grser = 1.0 / q4.Rser;
    return runStage(q4, vw);
}

// --------------------------------------------------------------------
// op-amp path (1978 V4): 4558 gain stages, 741 clipper, passive tone
// --------------------------------------------------------------------

double Engine::hpOnePole(double in, double& x, double& y, double fc)
{
    const double a = std::exp(-2.0 * kPI * fc / fSampleRate);
    y = a * (y + in - x);
    x = in;
    return y;
}

double Engine::hpOnePoleA(double in, double& x, double& y, double a)
{
    y = a * (y + in - x);
    x = in;
    return y;
}

double Engine::runClipper741(double vin)
{
    constexpr double R9 = 8.2e3, R10 = 470e3, C7 = 330e-12;
    const double g7 = 2.0 * C7 * fSampleRate;
    const double ieq = g7 * op.v7 + op.i7;
    const double iin = vin / R9;

    double v = op.vo;
    for (int it = 0; it < 10; ++it) {
        const double a = clampd(v / (3.0 * kVT), -40.0, 40.0);
        const double id = 2.0 * kISD * std::sinh(a);
        const double did = 2.0 * kISD / (3.0 * kVT) * std::cosh(a);
        const double F = v / R10 + g7 * v - ieq + id + iin;
        const double dF = 1.0 / R10 + g7 + did;
        const double dv = -F / dF;
        v += dv;
        if (!std::isfinite(v)) v = 0.0;
        v = clampd(v, -7.0, 7.0);
        if (std::fabs(dv) < 1e-9) break;
    }
    op.vo = v;
    op.v7 = v;
    op.i7 = g7 * v - ieq;
    return v;
}

double Engine::toneOpamp(double vo)
{
    const double xpos = clampd(fTone, 1e-4, 1.0 - 1e-4);
    const double rtop = (1.0 - xpos) * kPOT_OPAMP;
    const double rbot = xpos * kPOT_OPAMP;

    double chp = 100e-9;   // C9
    double clp = 120e-9;   // C10
    if (fMids >= 1) chp = 120e-9;
    if (fMids >= 2) clp = 1e-12;

    const double g8 = 2.0 * 1e-6 * fSampleRate;    // C8 1uF
    const double g9 = 2.0 * chp * fSampleRate;     // C9/C10
    const double g10 = 2.0 * clp * fSampleRate;    // C10
    const double ieq8 = g8 * op.vla + op.ila;
    const double ieq9 = g9 * op.vhp + op.ihp;
    const double ieq10 = g10 * op.vlp + op.ilp;

    // nodes: hp=0, la=1, lp=2, w=3
    Mna m;
    m.clear();
    m.x = tone.x;
    const int hp = 0, la = 1, lp = 2, w = 3;
    // C9 (or C10) from vo to hp
    m.R(hp, hp, g9);
    m.b[hp] += ieq9 + g9 * vo;
    m.R(hp, hp, 1.0 / 47e3);                    // R14
    // C8 from vo to la, R11 la-lp
    m.R(la, la, g8);
    m.b[la] += ieq8 + g8 * vo;
    m.R(la, lp, 1.0 / 5.6e3);                   // R11
    // C10 and R12 from lp to gnd
    m.R(lp, lp, g10);
    m.b[lp] += ieq10;
    m.R(lp, lp, 1.0 / 1.2e3);                   // R12
    // pot
    m.R(hp, w, 1.0 / std::max(rtop, 1.0));
    m.R(w, lp, 1.0 / std::max(rbot, 1.0));

    double n[4] = { 0.0, 0.0, 0.0, 0.0 };
    if (!m.solve(n)) return 0.0;

    op.vhp = n[hp] - vo; op.ihp = g9 * op.vhp - ieq9;
    op.vla = n[la] - vo; op.ila = g8 * op.vla - ieq8;
    op.vlp = n[lp];      op.ilp = g10 * op.vlp - ieq10;
    return n[w];
}

double Engine::bypassOpamp(double vo)
{
    // C11 150n + R13 47k into the 100k volume pot
    const double fc = 1.0 / (2.0 * kPI * (47e3 + 100e3) * 150e-9);
    const double hp = hpOnePole(vo, op.vbp, op.ibp, fc);
    return hp * (100e3 / 147e3);
}

double Engine::runOpAmp(double in)
{
    const double a1 = -330e3 / 56e3;
    const double hp1 = hpOnePole(in, op.hp1x, op.hp1y, 1.0 / (2.0 * kPI * 56e3 * 150e-9));
    const double s1 = a1 * hp1;

    const double a2 = 1.0 + 560e3 / 62e3;
    const double hp2 = hpOnePole(s1, op.hp2x, op.hp2y, 1.0 / (2.0 * kPI * 47e3 * 4.7e-9));
    const double s2 = a2 * hp2;

    const double hp3 = hpOnePole(s2, op.hp3x, op.hp3y, 1.0 / (2.0 * kPI * 8.2e3 * 1e-6));
    const double s3 = fSustain * hp3;

    const double vo = runClipper741(s3);
    if (fToneBypass)
        return fVolume * bypassOpamp(vo);
    return fVolume * toneOpamp(vo);
}

// --------------------------------------------------------------------
// process
// --------------------------------------------------------------------

void Engine::process(const float* in, float* out, uint32_t frames)
{
    const double smooth = 1.0 - std::exp(-1.0 / (0.004 * fSampleRate));

    for (uint32_t i = 0; i < frames; ++i) {
        // smoothed continuous controls
        fSustain += (fSustainTarget - fSustain) * smooth;
        fTone += (fToneTarget - fTone) * smooth;
        fVolume += (fVolumeTarget - fVolume) * smooth;

        // discrete switch fade
        if (fFadeState == 1) {
            fFadePos++;
            fFadeGain = 1.0 - double(fFadePos) / double(fFadeLen);
            if (fFadePos >= fFadeLen) {
                fModel = fPendingModel;
                fMids = fPendingMids;
                fWicker = fPendingWicker;
                fToneBypass = fPendingToneBypass;
                selectVariant(fModel);
                prepareStages();
                solveDc();
                resetStates();
                fFadeGain = 0.0;
                fFadeState = 2;
                fFadePos = 0;
            }
        } else if (fFadeState == 2) {
            fFadePos++;
            fFadeGain = double(fFadePos) / double(fFadeLen);
            if (fFadePos >= fFadeLen) { fFadeGain = 1.0; fFadeState = 0; }
        }

        const double xin = in[i];
        double y;
        if (fModel == kModelOpAmp) {
            y = runOpAmp(xin);
        } else {
            const double vc1 = runStage(q1, hpOnePoleA(xin, fPre1.x, fPre1.y, fPreA1));
            const double vw = runSustain(vc1);
            const double vc2 = runStage(q2, hpOnePoleA(vw, fPre2.x, fPre2.y, fPreA2));
            const double vc3 = runStage(q3, hpOnePoleA(vc2, fPre3.x, fPre3.y, fPreA3));
            double rth = 0.0;
            const double vtw = runTone(vc3, rth);
            const double vq4 = fToneBypass ? vc3 : vtw;
            const double rser = fToneBypass ? 0.0 : rth;
            const double vc4 = runQ4(hpOnePoleA(vq4, fPre4.x, fPre4.y, fPreA4), rser);
            const double hpo = hpOnePole(vc4, fOutHpX, fOutHpY,
                                         1.0 / (2.0 * kPI * 100e3 * v.C13));
            y = fVolume * hpo;
        }

        double trim = 1.0;
        switch (fModel) {
        case kModelOpAmp: trim = 0.08; break;
        case kModelTriangle: trim = 0.85; break;
        case kModelGreenRussian: trim = 1.6; break;
        case kModelBlackRussian: trim = 1.4; break;
        case kModelNYC: trim = 0.9; break;
        case kModelToneWicker: trim = 0.95; break;
        default: break;
        }
        out[i] = float(y * fFadeGain * trim * 2.0);
    }
}

} // namespace mohair
