// GRʷAVE Player: bundled demo track.
//
// "Moth Hymn for a Dying Valve" is an original piece synthesized entirely in code with an
// OfflineAudioContext: no samples, no files, no network. All "randomness" comes from a seeded
// PRNG, so every render is identical.
//
// Key: D minor (A major dominant). Tempo: 88 BPM. 24 bars + a short coda, 70 s total.
// Progression (one bar each, repeated every 4 bars): Dm | Bb | Gm | A
//
//   bars  0- 3   0.0 s  intro      sub drone fades in, sparse music-box drips, creak
//   bars  4- 7  10.9 s  build      music-box arpeggio (L-only, then R-only), soft kick enters
//   bars  8-11  21.8 s  full       kick + hats + ping-pong arpeggio + theremin lead (phrase A)
//   bars 12-15  32.7 s  peak       adds octave bells, 16th hats, lead phrase B, faster autopan
//   bars 16-19  43.6 s  breakdown  drums drop out, dead-air gap, heartbeat thumps, low lead
//   bars 20-23  54.5 s  finale     full band returns, then fades out
//   coda        65.5 s  coda       one Dm chord left ringing in the reverb
//
// Signal flow: instrument buses -> master mix (+ convolution reverb with a procedurally
// generated impulse response, + ping-pong feedback delay) -> high-pass -> compressor ->
// master fade -> destination. After rendering the buffer is peak-normalised to about -1.5 dBFS.

const TITLE = 'Moth Hymn for a Dying Valve';
const SEED = 0x6a57c0de;

const BPM = 88;
const BEAT = 60 / BPM;
const BAR = BEAT * 4;
const BARS = 24;
const DURATION = 70; // seconds, including the reverb tail
const PEAK_TARGET = 0.84; // about -1.5 dBFS

// MIDI roots (low register) and music-box voicings for Dm | Bb | Gm | A.
const CHORDS = [
  { root: 38, box: [74, 77, 81, 86] }, // D5 F5 A5 D6
  { root: 34, box: [70, 74, 77, 82] }, // Bb4 D5 F5 Bb5
  { root: 31, box: [67, 70, 74, 79] }, // G4 Bb4 D5 G5
  { root: 33, box: [69, 73, 76, 81] }, // A4 C#5 E5 A5
];
const ARP_STEPS = [0, 1, 2, 3, 2, 1, 2, 3];

// Lead phrases: [midi, start beat, length in beats] over a 4-bar (16-beat) loop.
// The last note of each phrase is exactly one beat so the final beat can be left empty.
const LEAD_A = [
  [74, 0, 2.5], [72, 2.5, 1.5],
  [70, 4, 3], [69, 7, 1],
  [67, 8, 2], [70, 10, 2],
  [73, 12, 2], [69, 14, 1],
];
const LEAD_B = [
  [77, 0, 1.5], [81, 1.5, 2.5],
  [82, 4, 2], [81, 6, 1], [79, 7, 1],
  [79, 8, 2], [74, 10, 2],
  [76, 12, 2], [73, 14, 1],
];

// Moments of near-silence (seconds): [from, to]. Instruments skip these; reverb tails ring on.
const DIPS = [
  [3 * BAR + 3 * BEAT, 4 * BAR],
  [7 * BAR + 3 * BEAT, 8 * BAR],
  [11 * BAR + 3 * BEAT, 12 * BAR],
  [15 * BAR + 3 * BEAT, 16 * BAR + 1.5 * BEAT],
  [19 * BAR + 3 * BEAT, 20 * BAR],
];

function mulberry32(seed) {
  let a = seed >>> 0;
  return function next() {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

const mtof = (m) => 440 * Math.pow(2, (m - 69) / 12);
const inDip = (t) => DIPS.some(([a, b]) => t >= a - 0.001 && t < b - 0.001);

function sectionOf(bar) {
  if (bar < 4) return 'intro';
  if (bar < 8) return 'build';
  if (bar < 12) return 'full';
  if (bar < 16) return 'peak';
  if (bar < 20) return 'breakdown';
  return 'finale';
}

export async function renderDemoTrack(sampleRate = 44100) {
  const Ctor = globalThis.OfflineAudioContext || globalThis.webkitOfflineAudioContext;
  if (!Ctor) throw new Error('OfflineAudioContext is not available in this browser.');

  const sr = sampleRate;
  const length = Math.ceil(DURATION * sr);
  const ctx = new Ctor(2, length, sr);
  const rnd = mulberry32(SEED);
  const jit = (amt) => (rnd() - 0.5) * 2 * amt;

  // ---------------------------------------------------------------- shared resources
  const noiseSeconds = 2;
  const noiseBuf = ctx.createBuffer(1, Math.floor(noiseSeconds * sr), sr);
  {
    const d = noiseBuf.getChannelData(0);
    for (let i = 0; i < d.length; i++) d[i] = rnd() * 2 - 1;
  }

  // Music-box tine: fundamental plus a few harmonics, one oscillator per note.
  const boxWave = ctx.createPeriodicWave(
    new Float32Array([0, 0, 0, 0, 0, 0, 0, 0]),
    new Float32Array([0, 1, 0.28, 0.04, 0.36, 0.0, 0.12, 0.03]),
  );

  // Procedural reverb impulse response: decorrelated noise, exponential decay (RT60 ~2.6 s),
  // darkening over time with a one-pole low-pass, short pre-delay.
  const irSeconds = 2.8;
  const irLen = Math.floor(irSeconds * sr);
  const ir = ctx.createBuffer(2, irLen, sr);
  for (let ch = 0; ch < 2; ch++) {
    const d = ir.getChannelData(ch);
    const pre = Math.floor(0.018 * sr);
    let y = 0;
    for (let i = pre; i < irLen; i++) {
      const t = (i - pre) / sr;
      const env = Math.pow(10, (-3 * t) / 2.6) * Math.min(1, (i - pre) / (0.012 * sr));
      const a = 0.5 + (0.05 - 0.5) * Math.min(1, t / irSeconds);
      y += a * ((rnd() * 2 - 1) - y);
      d[i] = y * env;
    }
  }

  // ---------------------------------------------------------------- master chain
  const mix = ctx.createGain();
  const dcCut = ctx.createBiquadFilter();
  dcCut.type = 'highpass';
  dcCut.frequency.value = 28;
  const comp = ctx.createDynamicsCompressor();
  comp.threshold.value = -16;
  comp.knee.value = 12;
  comp.ratio.value = 4;
  comp.attack.value = 0.012;
  comp.release.value = 0.25;
  const master = ctx.createGain();
  mix.connect(dcCut);
  dcCut.connect(comp);
  comp.connect(master);
  master.connect(ctx.destination);

  // Outro: settle to a whisper by the coda, then die away. The JS pass adds a hard tail fade.
  const codaT = BARS * BAR;
  master.gain.setValueAtTime(1, 0);
  master.gain.setTargetAtTime(0.12, 59.5, 1.8);
  master.gain.setTargetAtTime(0, codaT + 0.5, 1.4);

  // Reverb (low-cut send -> convolver -> return).
  const revIn = ctx.createGain();
  const revCut = ctx.createBiquadFilter();
  revCut.type = 'highpass';
  revCut.frequency.value = 220;
  const conv = ctx.createConvolver();
  conv.buffer = ir;
  const revOut = ctx.createGain();
  revOut.gain.value = 0.7;
  revIn.connect(revCut);
  revCut.connect(conv);
  conv.connect(revOut);
  revOut.connect(mix);

  // Ping-pong feedback delay (dotted eighth), darkened in the loop.
  const delIn = ctx.createGain();
  const dL = ctx.createDelay(1.5);
  const dR = ctx.createDelay(1.5);
  dL.delayTime.value = BEAT * 0.75;
  dR.delayTime.value = BEAT * 0.75;
  const toneL = ctx.createBiquadFilter();
  const toneR = ctx.createBiquadFilter();
  toneL.type = 'lowpass';
  toneR.type = 'lowpass';
  toneL.frequency.value = 2600;
  toneR.frequency.value = 2600;
  const fbL = ctx.createGain();
  const fbR = ctx.createGain();
  fbL.gain.value = 0.42;
  fbR.gain.value = 0.42;
  const panDL = ctx.createStereoPanner();
  const panDR = ctx.createStereoPanner();
  panDL.pan.value = -0.85;
  panDR.pan.value = 0.85;
  const delOut = ctx.createGain();
  delOut.gain.value = 0.8;
  const delToRev = ctx.createGain();
  delToRev.gain.value = 0.25;
  delIn.connect(dL);
  dL.connect(toneL);
  toneL.connect(panDL);
  panDL.connect(delOut);
  toneL.connect(fbL);
  fbL.connect(dR);
  dR.connect(toneR);
  toneR.connect(panDR);
  panDR.connect(delOut);
  toneR.connect(fbR);
  fbR.connect(dL);
  delOut.connect(mix);
  delOut.connect(delToRev);
  delToRev.connect(revIn);

  // Instrument bus: gain -> optional pan -> mix, with post-pan reverb and delay sends.
  function makeBus({ gain = 1, pan, rev = 0, del = 0 }) {
    const input = ctx.createGain();
    input.gain.value = gain;
    let out = input;
    if (pan !== undefined) {
      const p = ctx.createStereoPanner();
      p.pan.value = pan;
      input.connect(p);
      out = p;
    }
    out.connect(mix);
    const revSend = ctx.createGain();
    revSend.gain.value = rev;
    out.connect(revSend);
    revSend.connect(revIn);
    const delSend = ctx.createGain();
    delSend.gain.value = del;
    out.connect(delSend);
    delSend.connect(delIn);
    return { input, revSend, delSend };
  }

  const droneBus = makeBus({ gain: 1, rev: 0.12 });
  const boxL = makeBus({ pan: -0.8, rev: 0.35, del: 0.22 });
  const boxR = makeBus({ pan: 0.8, rev: 0.35, del: 0.22 });
  const leadBus = makeBus({ gain: 1, rev: 0.5, del: 0.4 });
  const kickBus = makeBus({ gain: 1, rev: 0.04 });
  const hatBusL = makeBus({ pan: -0.5, rev: 0.12 });
  const hatBusR = makeBus({ pan: 0.5, rev: 0.12 });
  const ghostBus = makeBus({ gain: 1, rev: 0.6, del: 0.15 });

  // ---------------------------------------------------------------- sub drone
  {
    const gain = ctx.createGain();
    gain.gain.setValueAtTime(0.0001, 0);
    const sub = ctx.createOscillator();
    sub.type = 'sine';
    const subGain = ctx.createGain();
    subGain.gain.value = 0.55;
    sub.connect(subGain);
    subGain.connect(gain);

    const filt = ctx.createBiquadFilter();
    filt.type = 'lowpass';
    filt.Q.value = 2;
    filt.frequency.setValueAtTime(240, 0);
    filt.frequency.setTargetAtTime(420, 16 * BAR, 1.0);
    filt.frequency.setTargetAtTime(260, 20 * BAR, 1.0);
    const sawGain = ctx.createGain();
    sawGain.gain.value = 0.1;
    const saws = [-7, 7].map((cents) => {
      const o = ctx.createOscillator();
      o.type = 'sawtooth';
      o.detune.value = cents;
      o.connect(filt);
      return o;
    });
    filt.connect(sawGain);
    sawGain.connect(gain);

    const lfo = ctx.createOscillator();
    lfo.frequency.value = 0.07;
    const lfoDepth = ctx.createGain();
    lfoDepth.gain.value = 90;
    lfo.connect(lfoDepth);
    lfoDepth.connect(filt.frequency);

    gain.connect(droneBus.input);

    // Root follows the chord, gliding at each bar line.
    sub.frequency.setValueAtTime(mtof(CHORDS[0].root), 0);
    saws.forEach((o) => o.frequency.setValueAtTime(mtof(CHORDS[0].root + 12), 0));
    for (let bar = 1; bar <= BARS; bar++) {
      const root = bar === BARS ? CHORDS[0].root : CHORDS[bar % 4].root;
      sub.frequency.setTargetAtTime(mtof(root), bar * BAR, 0.3);
      saws.forEach((o) => o.frequency.setTargetAtTime(mtof(root + 12), bar * BAR, 0.3));
    }

    // Level per bar plus the dips, applied in time order.
    const levels = [
      0.25, 0.45, 0.5, 0.5, // intro
      0.55, 0.55, 0.55, 0.55, // build
      0.5, 0.5, 0.5, 0.5, // full
      0.5, 0.5, 0.5, 0.5, // peak
      0.9, 0.9, 0.95, 0.9, // breakdown
      0.6, 0.6, 0.5, 0.35, // finale
      0.3, // coda
    ];
    const events = levels.map((v, i) => ({ t: i * BAR, v, tc: i === 0 ? 2.5 : 0.5 }));
    for (const [a, b] of DIPS) {
      events.push({ t: a - 0.02, v: 0.0001, tc: 0.03 });
      events.push({ t: b, v: levels[Math.min(levels.length - 1, Math.round(b / BAR))], tc: 0.08 });
    }
    events.sort((x, y) => x.t - y.t);
    for (const e of events) gain.gain.setTargetAtTime(e.v, e.t, e.tc);

    sub.start(0);
    saws.forEach((o) => o.start(0));
    lfo.start(0);
    sub.stop(DURATION);
    saws.forEach((o) => o.stop(DURATION));
    lfo.stop(DURATION);
  }

  // ---------------------------------------------------------------- music box
  function boxNote(t, midi, vel, dec, bus) {
    const o = ctx.createOscillator();
    o.setPeriodicWave(boxWave);
    o.frequency.value = mtof(midi);
    o.detune.value = jit(4);
    const g = ctx.createGain();
    g.gain.setValueAtTime(0, t);
    g.gain.linearRampToValueAtTime(vel, t + 0.002);
    g.gain.exponentialRampToValueAtTime(0.0001, t + dec);
    o.connect(g);
    g.connect(bus.input);
    o.start(t);
    o.stop(t + dec + 0.02);
  }

  const BOX_VEL = { intro: 0.42, build: 0.3, full: 0.38, peak: 0.42, breakdown: 0.45, finale: 0.38 };

  for (let bar = 0; bar < BARS; bar++) {
    const sec = sectionOf(bar);
    const chord = CHORDS[bar % 4];
    const lastBeatRest = bar === 3 || bar === 7 || bar === 11 || bar === 15 || bar === 19;
    for (let step = 0; step < 8; step++) {
      let play = false;
      let dec = 1.1;
      let side; // 0 = L, 1 = R
      let midi = chord.box[ARP_STEPS[step]];
      if (sec === 'intro') {
        play = step === 0 || step === 4;
        if (step === 4) midi = chord.box[2];
        dec = 2.2;
        side = bar % 2;
      } else if (sec === 'build') {
        play = true;
        side = bar < 6 ? 0 : 1; // call (left) and response (right)
        if (lastBeatRest && step >= 6) play = false;
      } else if (sec === 'breakdown') {
        play = step === 0 || step === 4;
        if (step === 4) midi = chord.box[2];
        dec = 2.4;
        side = bar % 2;
      } else if (bar === 23) {
        play = step === 0 || step === 2 || step === 4;
        dec = 1.6;
        side = step === 2 ? 1 : 0;
      } else {
        play = true;
        side = step % 2;
        if (lastBeatRest && step >= 6) play = false;
      }
      if (!play) continue;
      const t = Math.max(0, (bar === 0 ? 0.25 : 0) + bar * BAR + step * (BEAT / 2) + jit(0.006));
      if (inDip(t)) continue;
      let vel = BOX_VEL[sec] * (1 + jit(0.12)) * (step === 0 ? 1.25 : 1);
      if (bar === 4) vel *= 0.8;
      boxNote(t, midi, vel, dec, side === 0 ? boxL : boxR);

      // Octave bells answer from the opposite side.
      const bells = sec === 'peak' || (sec === 'finale' && bar < 22);
      if (bells && (step === 3 || step === 7) && !inDip(t + BEAT / 4)) {
        boxNote(t + BEAT / 4, midi + 12, vel * 0.5, 1.6, side === 0 ? boxR : boxL);
      }
    }
  }

  // Coda: Dm spread across the stereo field, left to ring out.
  [[74, boxL], [81, boxR], [86, boxL], [62, boxR]].forEach(([m, bus], i) => {
    boxNote(codaT + i * 0.11, m, 0.7, 4.2, bus);
  });

  // ---------------------------------------------------------------- drums
  function kick(t, vel) {
    const o = ctx.createOscillator();
    o.type = 'sine';
    o.frequency.setValueAtTime(130, t);
    o.frequency.exponentialRampToValueAtTime(42, t + 0.14);
    const g = ctx.createGain();
    g.gain.setValueAtTime(0, t);
    g.gain.linearRampToValueAtTime(vel, t + 0.004);
    g.gain.exponentialRampToValueAtTime(0.001, t + 0.45);
    o.connect(g);
    g.connect(kickBus.input);
    o.start(t);
    o.stop(t + 0.5);
  }

  const hpL = ctx.createBiquadFilter();
  const hpR = ctx.createBiquadFilter();
  hpL.type = 'highpass';
  hpR.type = 'highpass';
  hpL.frequency.value = 6800;
  hpR.frequency.value = 6800;
  hpL.connect(hatBusL.input);
  hpR.connect(hatBusR.input);

  function hat(t, vel, dec, side) {
    const src = ctx.createBufferSource();
    src.buffer = noiseBuf;
    const g = ctx.createGain();
    g.gain.setValueAtTime(0.0001, t);
    g.gain.linearRampToValueAtTime(vel, t + 0.001);
    g.gain.exponentialRampToValueAtTime(0.0001, t + dec);
    src.connect(g);
    g.connect(side === 0 ? hpL : hpR);
    src.start(t, rnd() * (noiseSeconds - 0.5), dec + 0.02);
  }

  for (let bar = 0; bar < BARS; bar++) {
    const sec = sectionOf(bar);
    const t0 = bar * BAR;
    if (sec === 'build' && bar >= 6) {
      kick(t0 + jit(0.004), 0.55);
    }
    if (sec === 'full' || sec === 'peak' || (sec === 'finale' && bar < 23)) {
      const fade = bar === 22 ? 0.8 : 1;
      for (const b of [0, 2.5]) {
        const t = t0 + b * BEAT + jit(0.004);
        if (!inDip(t)) kick(t, (b === 0 ? 0.7 : 0.5) * fade);
      }
      for (let step = 0; step < 8; step++) {
        const t = t0 + step * (BEAT / 2) + jit(0.003);
        if (inDip(t)) continue;
        const open = step === 7 && bar % 2 === 1;
        hat(t, (step % 2 === 0 ? 0.13 : 0.08) * (open ? 1.3 : 1) * (1 + jit(0.15)), open ? 0.16 : 0.045, step % 2);
        if (sec === 'peak' && bar >= 14) {
          const t16 = t + BEAT / 4;
          if (!inDip(t16)) hat(t16, 0.045 * (1 + jit(0.2)), 0.03, (step + 1) % 2);
        }
      }
    }
    if (sec === 'breakdown' && bar >= 17) {
      // Heartbeat: two soft thumps.
      kick(t0 + jit(0.004), 0.4);
      kick(t0 + BEAT * 0.75 + jit(0.004), 0.28);
    }
  }

  // ---------------------------------------------------------------- theremin lead
  {
    const f0 = mtof(LEAD_A[0][0]);
    const oscA = ctx.createOscillator();
    oscA.type = 'sine';
    const oscB = ctx.createOscillator();
    oscB.type = 'triangle';
    oscA.frequency.setValueAtTime(f0, 0);
    oscB.frequency.setValueAtTime(f0, 0);
    const mixB = ctx.createGain();
    mixB.gain.value = 0.35;
    const voice = ctx.createGain();
    voice.gain.setValueAtTime(0, 0);
    const tone = ctx.createBiquadFilter();
    tone.type = 'lowpass';
    tone.frequency.value = 3600;
    const lpan = ctx.createStereoPanner();

    oscA.connect(voice);
    oscB.connect(mixB);
    mixB.connect(voice);
    voice.connect(tone);
    tone.connect(lpan);
    lpan.connect(leadBus.input);

    // Vibrato (cents) that blooms after each note onset.
    const vib = ctx.createOscillator();
    vib.frequency.value = 5.3;
    const vibDepth = ctx.createGain();
    vibDepth.gain.setValueAtTime(0, 0);
    vib.connect(vibDepth);
    vibDepth.connect(oscA.detune);
    vibDepth.connect(oscB.detune);

    // Slow autopan; rate changes by section.
    const pan = ctx.createOscillator();
    pan.frequency.setValueAtTime(0.1, 0);
    pan.frequency.setValueAtTime(0.13, 8 * BAR);
    pan.frequency.setValueAtTime(0.22, 12 * BAR);
    pan.frequency.setValueAtTime(0.07, 16 * BAR);
    pan.frequency.setValueAtTime(0.17, 20 * BAR);
    const panDepth = ctx.createGain();
    panDepth.gain.value = 0.7;
    pan.connect(panDepth);
    panDepth.connect(lpan.pan);

    // Wetter lead in the breakdown.
    leadBus.revSend.gain.setValueAtTime(0.5, 0);
    leadBus.revSend.gain.setValueAtTime(0.95, 16 * BAR);
    leadBus.revSend.gain.setValueAtTime(0.5, 20 * BAR);

    function leadNote(t, dur, midi, level) {
      const f = mtof(midi);
      oscA.frequency.setTargetAtTime(f, t, 0.06);
      oscB.frequency.setTargetAtTime(f, t, 0.06);
      voice.gain.setTargetAtTime(level, t, 0.05);
      voice.gain.setTargetAtTime(0, t + dur - 0.12, 0.09);
      vibDepth.gain.setValueAtTime(0, t);
      vibDepth.gain.linearRampToValueAtTime(22, t + 0.45);
    }

    const plan = [
      { bar: 8, phrase: LEAD_A, shift: 0, level: 0.2 },
      { bar: 12, phrase: LEAD_B, shift: 0, level: 0.24 },
      { bar: 16, phrase: LEAD_A, shift: -12, level: 0.26 },
      { bar: 20, phrase: LEAD_B, shift: 0, level: 0.2 },
    ];
    for (const { bar, phrase, shift, level } of plan) {
      for (const [m, start, len] of phrase) {
        leadNote(bar * BAR + start * BEAT, len * BEAT, m + shift, level);
      }
    }

    oscA.start(0);
    oscB.start(0);
    vib.start(0);
    pan.start(0);
    oscA.stop(DURATION);
    oscB.stop(DURATION);
    vib.stop(DURATION);
    pan.stop(DURATION);
  }

  // ---------------------------------------------------------------- ghosts
  // Reverse swell: filtered noise rising into a bar line, then cut so the reverb tail takes over.
  function swell(tEnd, dur, fromHz, toHz, level, panFrom, panTo) {
    const t0 = tEnd - dur;
    const src = ctx.createBufferSource();
    src.buffer = noiseBuf;
    src.loop = true;
    const bp = ctx.createBiquadFilter();
    bp.type = 'bandpass';
    bp.Q.value = 6;
    bp.frequency.setValueAtTime(fromHz, t0);
    bp.frequency.exponentialRampToValueAtTime(toHz, tEnd);
    const g = ctx.createGain();
    g.gain.setValueAtTime(0.0001, t0);
    g.gain.exponentialRampToValueAtTime(level, tEnd - 0.04);
    g.gain.linearRampToValueAtTime(0.0001, tEnd + 0.06);
    const p = ctx.createStereoPanner();
    p.pan.setValueAtTime(panFrom, t0);
    p.pan.linearRampToValueAtTime(panTo, tEnd);
    src.connect(bp);
    bp.connect(g);
    g.connect(p);
    p.connect(ghostBus.input);
    src.start(t0, rnd() * (noiseSeconds - 0.1));
    src.stop(tEnd + 0.1);
  }

  // Creak: stick-slip sawtooth (random-walk pitch) through a sweeping resonant band-pass.
  function creak(t, dur, level, panFrom, panTo) {
    const n = 48;
    const curve = new Float32Array(n);
    let v = 46;
    for (let i = 0; i < n; i++) {
      v += (rnd() - 0.5) * 14;
      v = Math.min(78, Math.max(30, v));
      curve[i] = v;
    }
    const o = ctx.createOscillator();
    o.type = 'sawtooth';
    o.frequency.setValueCurveAtTime(curve, t, dur);
    const bp = ctx.createBiquadFilter();
    bp.type = 'bandpass';
    bp.Q.value = 10;
    bp.frequency.setValueAtTime(480, t);
    bp.frequency.linearRampToValueAtTime(980, t + dur);
    const g = ctx.createGain();
    g.gain.setValueAtTime(0.0001, t);
    g.gain.exponentialRampToValueAtTime(level, t + dur * 0.35);
    g.gain.exponentialRampToValueAtTime(0.0001, t + dur);
    const p = ctx.createStereoPanner();
    p.pan.setValueAtTime(panFrom, t);
    p.pan.linearRampToValueAtTime(panTo, t + dur);
    o.connect(bp);
    bp.connect(g);
    g.connect(p);
    p.connect(ghostBus.input);
    o.start(t);
    o.stop(t + dur + 0.05);
  }

  swell(4 * BAR, 3.4, 250, 2400, 0.9, -0.9, 0.9);
  swell(8 * BAR, 2.8, 400, 4200, 0.9, 0.8, -0.8);
  swell(12 * BAR, 2.6, 600, 6000, 0.9, -0.8, 0.8);
  swell(20 * BAR, 3.2, 300, 5000, 0.9, 0.9, -0.9);
  creak(2 * BAR + 1.0, 2.2, 0.5, -0.7, 0.5);
  creak(17 * BAR + 0.4, 3.0, 0.5, 0.8, -0.8);
  creak(22 * BAR + 1.0, 2.5, 0.4, -0.6, 0.6);

  // ---------------------------------------------------------------- render and finish
  const buffer = await ctx.startRendering();
  finalize(buffer);
  return { buffer, title: TITLE };
}

// Remove non-finite samples, fade the very start and end to zero, and peak-normalise so the
// track never clips (peak about -1.5 dBFS).
function finalize(buffer) {
  const sr = buffer.sampleRate;
  const n = buffer.length;
  const fadeIn = Math.min(n, Math.floor(0.01 * sr));
  const fadeOut = Math.min(n, Math.floor(1.5 * sr));
  let peak = 0;
  for (let ch = 0; ch < buffer.numberOfChannels; ch++) {
    const d = buffer.getChannelData(ch);
    for (let i = 0; i < fadeIn; i++) d[i] *= i / fadeIn;
    for (let i = 0; i < fadeOut; i++) {
      const k = 0.5 + 0.5 * Math.cos((Math.PI * i) / fadeOut); // 1 -> 0
      d[n - fadeOut + i] *= k;
    }
    for (let i = 0; i < n; i++) {
      let v = d[i];
      if (!Number.isFinite(v)) {
        v = 0;
        d[i] = 0;
      }
      const a = v < 0 ? -v : v;
      if (a > peak) peak = a;
    }
  }
  if (peak > 0) {
    const g = Math.min(16, PEAK_TARGET / peak);
    for (let ch = 0; ch < buffer.numberOfChannels; ch++) {
      const d = buffer.getChannelData(ch);
      for (let i = 0; i < n; i++) d[i] *= g;
    }
  }
}
