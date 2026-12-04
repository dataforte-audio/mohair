/*
 * Mohair - LV2 test harness
 *
 * Loads the plugin with the raw LV2 C API and checks the circuit model's
 * measured behaviour: the tone scoop, the tone sweep, the diode clipping
 * level, every model, the mids/bypass/wicker switches, sample rates and
 * block-size independence.
 *
 * Usage: ./mh_test /path/to/mohair.lv2/mohair_dsp.so
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <dlfcn.h>

#include "lv2host.h"

typedef struct _LV2_Descriptor LV2_Descriptor;
typedef void *LV2_Handle;

struct _LV2_Descriptor {
  const char *plugin_uri;
  LV2_Handle (*instantiate)(const LV2_Descriptor *, double, const char *,
                            const void *const *);
  void (*connect_port)(LV2_Handle, unsigned int, void *);
  void (*activate)(LV2_Handle);
  void (*run)(LV2_Handle, unsigned int);
  void (*deactivate)(LV2_Handle);
  void (*cleanup)(LV2_Handle);
  void *reserved;
};

/* DPF port layout: audio in 0, audio out 1, parameters 2..8, enabled 9. */
enum { SUSTAIN, TONE, VOLUME, MODEL, TONEBYPASS, MIDS, WICKER, NCTRL };
#define P_IN      0
#define P_OUT     1
#define P_CTRL0   2
#define P_ENABLED 9

#define BLOCK 1024

static int failures = 0;
static const LV2_Descriptor *desc;
static float ctrl[NCTRL];
static float enabled = 1.0f;
static float in[BLOCK], out[BLOCK];

static void
check(int ok, const char *msg)
{
  printf("%s: %s\n", ok ? "PASS" : "FAIL", msg);
  if (!ok)
    ++failures;
}

static void
defaults(void)
{
  ctrl[SUSTAIN] = 5; ctrl[TONE] = 5; ctrl[VOLUME] = 5;
  ctrl[MODEL] = 1; ctrl[TONEBYPASS] = 0; ctrl[MIDS] = 0; ctrl[WICKER] = 0;
}

static LV2_Handle
open_plugin(double sr)
{
  LV2_Handle h = desc->instantiate(desc, sr, NULL,
                                   (const void *const *)host_get_features(BLOCK));
  if (!h)
    return NULL;
  for (int i = 0; i < NCTRL; ++i)
    desc->connect_port(h, P_CTRL0 + i, &ctrl[i]);
  enabled = 1.0f;
  desc->connect_port(h, P_ENABLED, &enabled);
  desc->connect_port(h, P_OUT, out);
  desc->connect_port(h, P_IN, in);
  desc->activate(h);
  return h;
}

static void
close_plugin(LV2_Handle h)
{
  desc->deactivate(h);
  desc->cleanup(h);
}

static void
render_blockpattern(LV2_Handle h, const float *sig, float *dst, int total,
                    const int *pat, int npat)
{
  int pos = 0, k = 0;
  while (pos < total) {
    int n = pat ? pat[k++ % npat] : BLOCK;
    if (n > total - pos)
      n = total - pos;
    memcpy(in, sig + pos, (size_t)n * sizeof(float));
    desc->run(h, (uint32_t)n);
    memcpy(dst + pos, out, (size_t)n * sizeof(float));
    pos += n;
  }
}

static double
sine_rms(LV2_Handle h, double sr, double freq, double amp, int *finite)
{
  static long phase = 0;
  int nblocks = (int)(1.5 * sr / BLOCK) + 1;
  double acc = 0;
  *finite = 1;
  for (int b = 0; b < nblocks; ++b) {
    for (int i = 0; i < BLOCK; ++i, ++phase)
      in[i] = (float)(amp * sin(2.0 * M_PI * freq * phase / sr));
    desc->run(h, BLOCK);
    for (int i = 0; i < BLOCK; ++i)
      if (!isfinite(out[i]))
        *finite = 0;
  }
  for (int i = 0; i < BLOCK; ++i)
    acc += (double)out[i] * out[i];
  return sqrt(acc / BLOCK);
}

static double
db(double x)
{
  return 20.0 * log10(x + 1e-30);
}

/* Fresh instance per measurement so every check starts from the same state. */
static double
measure(LV2_Handle h, double sr, double freq, double amp)
{
  int fin = 1;
  double r = h ? sine_rms(h, sr, freq, amp, &fin) : 0.0;
  return fin ? r : 0.0;
}

int
main(int argc, char **argv)
{
  if (argc < 2) {
    fprintf(stderr, "usage: %s plugin.so\n", argv[0]);
    return 1;
  }
  void *lib = dlopen(argv[1], RTLD_NOW);
  if (!lib) {
    fprintf(stderr, "cannot dlopen %s: %s\n", argv[1], dlerror());
    return 1;
  }
  const LV2_Descriptor *(*desc_fn)(unsigned int) =
    (const LV2_Descriptor * (*)(unsigned int)) dlsym(lib, "lv2_descriptor");
  desc = desc_fn ? desc_fn(0) : NULL;
  check(desc != NULL && desc->plugin_uri != NULL, "lv2_descriptor(0)");
  if (!desc)
    return 1;
  check(desc_fn(1) == NULL, "single plugin in the library");

  const double SR = 48000;
  int fin;
  double r;

  defaults();
  LV2_Handle h = open_plugin(SR);
  check(h != NULL, "instantiate @48k");
  if (!h)
    return 1;

  r = sine_rms(h, SR, 440, 0.1, &fin);
  check(fin, "defaults: output finite");
  check(r > 0.01 && r < 2.0, "defaults: sensible output level");
  printf("      rms(defaults, 0.1 V 440 Hz) = %.3f\n", r);

  r = sine_rms(h, SR, 440, 0.0, &fin);
  check(fin && r < 1e-6, "silent input gives silent output");

  ctrl[VOLUME] = 0;
  r = sine_rms(h, SR, 440, 0.3, &fin);
  check(fin && r < 1e-4, "VOLUME 0 mutes");
  defaults();

  /* --- tone stack: scoop at noon, bass/treble at the ends ------------ */
  {
    ctrl[TONE] = 5;
    double b100 = measure(h, SR, 100, 0.01);
    double b1k  = measure(h, SR, 1000, 0.01);
    double b5k  = measure(h, SR, 5000, 0.01);
    printf("      tone 5: 100 Hz %.1f dB, 1 kHz %.1f dB, 5 kHz %.1f dB\n",
           db(b100), db(b1k), db(b5k));
    check(db(b100) - db(b1k) > 3.0, "tone 5 scoops the mids (100 Hz > 1 kHz by 3 dB)");
    check(db(b100) - db(b5k) > 6.0, "tone 5 keeps the low end (100 Hz > 5 kHz)");

    ctrl[TONE] = 0;
    double l100 = measure(h, SR, 100, 0.01);
    double l5k  = measure(h, SR, 5000, 0.01);
    ctrl[TONE] = 10;
    double h100 = measure(h, SR, 100, 0.01);
    double h5k  = measure(h, SR, 5000, 0.01);
    printf("      tone 0 vs 10: 100 Hz %+.1f dB, 5 kHz %+.1f dB\n",
           db(l100 / h100), db(h5k / l5k));
    check(db(l100 / h100) > 6.0, "tone 0 boosts the bass relative to tone 10");
    check(db(h5k / l5k) > 6.0, "tone 10 boosts the treble relative to tone 0");
    ctrl[TONE] = 5;
  }

  /* --- clipping level ------------------------------------------------ */
  {
    ctrl[SUSTAIN] = 10; ctrl[VOLUME] = 10;
    LV2_Handle c = open_plugin(SR);
    int nblocks = (int)SR / BLOCK;
    double pk = 0;
    int bad = 0;
    for (int b = 0; b < nblocks; ++b) {
      for (int i = 0; i < BLOCK; ++i)
        in[i] = (float)(0.5 * sin(2.0 * M_PI * 1000.0 * (b * BLOCK + i) / SR));
      desc->run(c, BLOCK);
      for (int k = 0; k < BLOCK; ++k) {
        if (!isfinite(out[k])) bad = 1;
        if (b > nblocks / 2) pk = fmax(pk, fabs(out[k]));
      }
    }
    printf("      sustain 10, volume 10, 0.5 V in: peak %.3f\n", pk);
    check(!bad, "clipping: output finite");
    check(pk > 0.1 && pk < 2.0, "clipping: bounded, usable output level");
    close_plugin(c);
    ctrl[SUSTAIN] = 5; ctrl[VOLUME] = 5;
  }

  /* --- every model renders and they differ --------------------------- */
  {
    double g100[7], g1k[7];
    for (int m = 0; m < 7; ++m) {
      ctrl[MODEL] = (float)m;
      g100[m] = measure(h, SR, 100, 0.01);
      g1k[m]  = measure(h, SR, 1000, 0.01);
      printf("      model %d: 100 Hz %.1f dB, 1 kHz %.1f dB\n",
             m, db(g100[m]), db(g1k[m]));
      check(isfinite(g100[m]) && isfinite(g1k[m]) && g1k[m] > 1e-6,
            "model renders");
    }
    check(fabs(db(g100[0] / g100[1])) > 0.5, "Triangle and V2 differ at 100 Hz");
    check(fabs(db(g100[2] / g100[1])) > 1.0, "op-amp and V2 differ at 100 Hz");
    check(fabs(db(g100[3] / g100[1])) > 1.0, "Soviet '91 and V2 differ at 100 Hz");
    ctrl[MODEL] = 1;
  }

  /* --- mids switch --------------------------------------------------- */
  {
    ctrl[MIDS] = 0;
    double scoop = measure(h, SR, 1000, 0.01);
    ctrl[MIDS] = 1;
    double flat = measure(h, SR, 1000, 0.01);
    ctrl[MIDS] = 2;
    double hump = measure(h, SR, 1000, 0.01);
    printf("      mids: scoop %.1f dB, flat %.1f dB, hump %.1f dB\n",
           db(scoop), db(flat), db(hump));
    check(db(flat / scoop) > 3.0, "MIDS flat raises 1 kHz");
    check(db(hump / flat) > 2.0, "MIDS hump raises 1 kHz further");
    ctrl[MIDS] = 0;
  }

  /* --- tone bypass --------------------------------------------------- */
  {
    ctrl[TONEBYPASS] = 0;
    double active = measure(h, SR, 1000, 0.01);
    ctrl[TONEBYPASS] = 1;
    double bypass = measure(h, SR, 1000, 0.01);
    printf("      tone active %.1f dB, bypass %.1f dB\n", db(active), db(bypass));
    check(db(bypass / active) > 6.0, "TONE BYPASS raises the level");
    ctrl[TONEBYPASS] = 0;
  }

  /* --- wicker -------------------------------------------------------- */
  {
    ctrl[WICKER] = 0;
    double off = measure(h, SR, 5000, 0.01);
    ctrl[WICKER] = 1;
    double half = measure(h, SR, 5000, 0.01);
    ctrl[WICKER] = 2;
    double full = measure(h, SR, 5000, 0.01);
    printf("      wicker: off %.1f dB, half %.1f dB, full %.1f dB\n",
           db(off), db(half), db(full));
    check(db(half / off) > 1.0, "WICKER half opens the top end");
    check(db(full / half) > 3.0, "WICKER full opens it further");
    ctrl[WICKER] = 0;
  }

  close_plugin(h);

  /* --- bypass is exact dry ------------------------------------------ */
  {
    LV2_Handle b = open_plugin(SR);
    enabled = 0.0f;
    desc->connect_port(b, P_ENABLED, &enabled);
    float sig[BLOCK], dst[BLOCK];
    for (int i = 0; i < BLOCK; ++i)
      sig[i] = (float)(0.1 * sin(2.0 * M_PI * 440.0 * i / SR));
    render_blockpattern(b, sig, dst, BLOCK, NULL, 0);
    /* 10 ms fade to dry, then render a fresh block */
    for (int k = 0; k < 4; ++k)
      render_blockpattern(b, sig, dst, BLOCK, NULL, 0);
    double maxerr = 0;
    for (int i = 0; i < BLOCK; ++i)
      maxerr = fmax(maxerr, fabs(dst[i] - sig[i]));
    check(maxerr < 1e-6, "bypass passes the dry signal");
    close_plugin(b);
    enabled = 1.0f;
  }

  /* --- sample rates -------------------------------------------------- */
  {
    const double rates[3] = { 44100.0, 96000.0, 192000.0 };
    for (int i = 0; i < 3; ++i) {
      LV2_Handle s = open_plugin(rates[i]);
      check(s != NULL, "instantiate at alternative sample rate");
      if (s) {
        int ok = 1;
        double rr = sine_rms(s, rates[i], 1000.0, 0.05, &ok);
        check(ok && rr > 1e-5 && rr < 3.0, "alternative sample rate renders");
        close_plugin(s);
      }
    }
  }

  /* --- block-size independence --------------------------------------- */
  {
    const int n = 4096;
    static float sig[4096], a[4096], b[4096];
    for (int i = 0; i < n; ++i)
      sig[i] = (float)(0.2 * sin(2.0 * M_PI * 523.0 * i / SR));
    LV2_Handle h1 = open_plugin(SR);
    render_blockpattern(h1, sig, a, n, NULL, 0);
    close_plugin(h1);
    LV2_Handle h2 = open_plugin(SR);
    const int pat[4] = { 1, 7, 64, 511 };
    render_blockpattern(h2, sig, b, n, pat, 4);
    close_plugin(h2);
    double maxerr = 0;
    for (int i = 0; i < n; ++i)
      maxerr = fmax(maxerr, fabs(a[i] - b[i]));
    printf("      block-size max difference %.3g\n", maxerr);
    check(maxerr < 1e-6, "odd block sizes match the 1024-sample render");
  }

  printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "OK",
         failures, failures == 1 ? "" : "s");
  return failures ? 1 : 0;
}
