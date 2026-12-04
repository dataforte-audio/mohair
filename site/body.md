The Big Muff Pi is not one pedal but a family: a four-transistor fuzz with
two diode-feedback clipping stages and a passive tone control, revised dozens
of times between 1969 and today. Mohair puts seven of the significant circuit
versions in one plugin, each built from its own traced component set rather
than from a single model with a tone-shaping EQ in front.

MODEL selects the version: Triangle 1969, the V2 1973 Ram's Head circuit, the
1978 op-amp redesign, the Green Russian Civil War circuit, the Black Russian,
the 2000 NYC reissue and the 2008 Tone Wicker. SUSTAIN, TONE and VOLUME are
the three original controls. TONE BYPASS removes the tone stack, MIDS switches
between the stock scoop, flat mids and a mid hump, and WICKER opens the three
high-frequency filters in three steps.

## Circuit model

The faceplate is drawn in cairo as a brushed mohair surface — a mottled
pile, a directional nap, a fuzzy case fringe and a fluffy rust band — and the
same drawing produces the modgui.

The audio path is solved, not fitted. The four common-emitter stages use an
Ebers-Moll transistor with both junctions and trapezoidal capacitor
companions; each clipping stage adds the anti-parallel 1N914 pair and the
series C6/C5 feedback network as a fourth node, solved with a small Newton
iteration per sample. The passive tone stack is a nodal solve with the tone
pot as a continuous parameter, and the op-amp version is a separate 4558 /
741 path with the three-plus-three diode clipper in the 741's feedback loop.

The high-pass coupling, the tone-stack insertion loss and the clipper levels
are derived from the component values, so the variants differ in gain, bass
response, clipping band and mid shape for the same reasons the pedals do.

## Deviations

The clippers use a generic high-gain silicon NPN (Ebers-Moll) rather than the
specific 2N5088 / BC550 / KT3102 parts, whose low-frequency behaviour is very
close in this circuit. The diodes are a symmetric 1N914 pair. The WICKER
switch is faithful on the Tone Wicker model and a documented brightening
extension on the others. The op-amp model has no wicker change (that circuit
has no 470 pF filters). The MIDS switch follows the Aion FX Halo mod on the
transistor circuits and is adapted for the op-amp tone stack. The README lists
every estimate and the sources.
