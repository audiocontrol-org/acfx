// The CAT22 encoder block model, for analysis only (Task 9): the band filters (Task 3), the
// detector loop (Task 4), the gain law (gain-law.ts, fitted to the gain-stage sweep) and the
// summing networks (Task 6), with the direct and correction branches kept apart until the
// Output 2 sum. It exposes the taps C2 reads: tp33, pin 8 and pin 4.
//
// Pin 10 to tp35 (the input amplifier, upstream of the input low-pass) is taken as a unity
// buffer: no transfer for it is derived (filters.md, "Reference points"). The filter driver
// (tp34 to tp33) is unity (filters.md). Pin 10 reaches each band's stimulus node through the
// input low-pass and the band filter: these are acfx's own filter models, which is how the
// sweep's stimulus-node levels are reached from pin 10 (ruling R11).
//
// Two analyses share the summing netlists (summing-network.ts):
//   - simulate: the time domain at sampleRateHz. The filters are the Task 3 realisations
//     (discretise); the compressors run sample by sample (compressor-sim.ts); the summing
//     networks step by the trapezoidal rule. A band that is off keeps running in the card,
//     but its output reaches nothing the taps read, so its compressor is not computed;
//   - smallSignal: the analog domain, linearised at the zero-signal bias: each control line at
//     its baseline from the sweep, so each compressor is its small-signal gain G0·M̂(f)·H(Vc0).
//     The rectifier gives no small-signal output at rest, so the detector loop does not enter.
import { complex, mul, add, response, abs as cabs, type Complex } from "@/analog";
import { band1, band2, band3, band4, inputLowPass } from "@/band-filters";
import { createCompressor, type Compressor, type CompressorOptions, type DetectorSample } from "@/compressor-sim";
import { type Band } from "@/detector";
import type { DigitalFilter } from "@/digital";
import { makeupTransfer } from "@/gain-element";
import { attenuatorFactor } from "@/gain-law";
import { lawFor, loadGainLaws } from "@/gain-law-file";
import { acSolve, transientStepper, type TransientStepper } from "@/mna";
import { discretise } from "@/realisation";
import { additionNetlist, bandInput, lineNetlist, outputSum } from "@/summing-network";
import { BANDS } from "@/summation";
import type { TransferFunction } from "@/analog";

export type { Complex } from "@/analog";

export type Taps = { tp33: Float64Array; pin8: Float64Array; pin4: Float64Array };
export interface BlockConfig {
  bandsOn: readonly boolean[];
}

export function bandFilter(band: Band): TransferFunction {
  return band === 1 ? band1() : band === 2 ? band2() : band === 3 ? band3() : band4();
}

function onBands(config: BlockConfig): Band[] {
  if (config.bandsOn.length !== 4) throw new Error(`bandsOn must have 4 entries, got ${config.bandsOn.length}`);
  return BANDS.filter((_, i) => config.bandsOn[i] === true);
}

/** A direct-form II transposed IIR filter run sample by sample. */
interface Iir {
  step(x: number): number;
}

function iir(f: DigitalFilter): Iir {
  const b = f.b;
  const a = f.a;
  const n = Math.max(b.length, a.length);
  const z = new Float64Array(n);
  return {
    step(x: number): number {
      const y = (b[0] ?? 0) * x + (z[0] ?? 0);
      for (let i = 1; i < n; i++) z[i - 1] = (b[i] ?? 0) * x - (a[i] ?? 0) * y + (z[i] ?? 0);
      return y;
    },
  };
}

/**
 * Sees each running compressor's input sample, exactly as passed to its step, and (if detector is
 * given) its detector's accepted sample after the step; it changes nothing. The detector sample is
 * the compressor's own object, overwritten by its next step: copy it to keep it.
 */
export interface BlockObserver {
  compressorInput(band: Band, x: number): void;
  detector?(band: Band, sample: Readonly<DetectorSample>): void;
}

export interface BlockModel {
  /** Runs the next samples of pin 10 (volts); state carries over between calls. */
  process(pin10: Float64Array): Taps;
  compressors: readonly Compressor[];
}

/** A streaming block model from rest. */
export function createBlockModel(
  config: BlockConfig,
  sampleRateHz: number,
  options: CompressorOptions = {},
  observer?: BlockObserver,
): BlockModel {
  const on = onBands(config);
  const laws = loadGainLaws();
  const lowPass = iir(discretise(inputLowPass(), sampleRateHz));
  const bands = on.map((band) => ({
    band,
    filter: iir(discretise(bandFilter(band), sampleRateHz)),
    compressor: createCompressor(lawFor(laws, band), sampleRateHz, options),
  }));
  const line: TransientStepper = transientStepper(lineNetlist(config.bandsOn), sampleRateHz);
  const addition: TransientStepper = transientStepper(additionNetlist(), sampleRateHz);
  const lineIndex = line.index("line");
  const pin8Index = addition.index("pin8");
  const tp61Index = addition.index("tp61");
  const sum = outputSum();
  const ys = new Float64Array(4);
  const lineIn = new Float64Array(1);
  return {
    compressors: bands.map((b) => b.compressor),
    process(pin10: Float64Array): Taps {
      const n = pin10.length;
      const taps: Taps = { tp33: new Float64Array(n), pin8: new Float64Array(n), pin4: new Float64Array(n) };
      for (let i = 0; i < n; i++) {
        const v33 = lowPass.step(pin10[i] ?? NaN);
        ys.fill(0);
        if (observer === undefined) {
          for (const b of bands) ys[b.band - 1] = b.compressor.step(b.filter.step(v33));
        } else {
          for (const b of bands) {
            const x = b.filter.step(v33);
            observer.compressorInput(b.band, x);
            ys[b.band - 1] = b.compressor.step(x);
            if (observer.detector !== undefined) observer.detector(b.band, b.compressor.lastSample());
          }
        }
        line.step(ys);
        lineIn[0] = line.voltages[lineIndex] ?? NaN;
        addition.step(lineIn);
        const tp61 = addition.voltages[tp61Index] ?? NaN;
        taps.tp33[i] = v33;
        taps.pin8[i] = addition.voltages[pin8Index] ?? NaN;
        taps.pin4[i] = sum.gain * (v33 + sum.recordScale * tp61);
      }
      return taps;
    },
  };
}

/** The time-domain block model from rest, for pin 10 volts at sampleRateHz. */
export function simulate(config: BlockConfig, input: Float64Array, sampleRateHz: number): Taps {
  return createBlockModel(config, sampleRateHz).process(input);
}

/** Small-signal phasors of tp33, pin 8 and pin 4 per volt at pin 10, linearised at the zero-signal bias. */
export function smallSignal(
  config: BlockConfig,
  frequenciesHz: readonly number[],
): { tp33: Complex[]; pin8: Complex[]; pin4: Complex[] } {
  const on = onBands(config);
  const laws = loadGainLaws();
  const lineNet = lineNetlist(config.bandsOn);
  const addNet = additionNetlist();
  const sum = outputSum();
  const tp33s: Complex[] = [];
  const pin8s: Complex[] = [];
  const pin4s: Complex[] = [];
  const lp = inputLowPass();
  const filters = new Map(BANDS.map((b) => [b, bandFilter(b)]));
  for (const f of frequenciesHz) {
    const v33 = response(lp, f);
    const ys: Complex[] = BANDS.map(() => complex(0));
    for (const band of on) {
      const law = lawFor(laws, band);
      const m = makeupTransfer(band);
      const shape = mul(response(m, f), complex(1 / cabs(response(m, 1000))));
      const g = (10 ** (law.context.baselineGainDb1k / 20)) * attenuatorFactor(law, law.context.baselineControlV);
      const tf = filters.get(band);
      if (tf === undefined) throw new Error(`no filter for band ${band}`);
      ys[band - 1] = mul(complex(g), mul(shape, mul(response(tf, f), v33)));
    }
    const lineV = acSolve(lineNet, f, ys).get("line");
    if (lineV === undefined) throw new Error("small signal: no line voltage");
    const stage = acSolve(addNet, f, [lineV]);
    const pin8 = stage.get("pin8");
    const tp61 = stage.get("tp61");
    if (pin8 === undefined || tp61 === undefined) throw new Error("small signal: addition stage lost a node");
    tp33s.push(v33);
    pin8s.push(pin8);
    pin4s.push(mul(complex(sum.gain), add(v33, mul(complex(sum.recordScale), tp61))));
  }
  return { tp33: tp33s, pin8: pin8s, pin4: pin4s };
}
