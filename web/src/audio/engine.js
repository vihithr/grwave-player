// Web Audio graph + position-based transport (design.md section 6).
//
//   AudioBufferSource -> Gain(volume) -> ChannelSplitter(2) -> AnalyserNode L / R
//                              \-> destination
//   mono sources go through a ChannelMerger so L = R.
//
// The transport never trusts the source node for the position: it remembers
// (startOffset, startTime) and derives the position from ctx.currentTime.
// Pause = remember position + stop the source. Seek / resume = new source at offset.

export const STATE = Object.freeze({ STOPPED: 0, PLAYING: 1, PAUSED: 2 });

const FFT_SIZE = 2048;
const END_EPSILON = 0.02;

/** Perceptual volume taper: slider 0..1 -> linear gain. */
export function volumeToGain(v) {
  return v * v;
}

export class Engine {
  /**
   * @param {{sampleRate?: number, onContext?: (ctx: AudioContext) => void, onEnded?: () => void}} [opts]
   */
  constructor({ sampleRate = 44100, onContext = null, onEnded = null } = {}) {
    this.preferredRate = sampleRate;
    this.onContext = onContext;
    this.onEnded = onEnded;

    this.ctx = null;
    this.gain = null;
    this.merger = null;
    this.analyserL = null;
    this.analyserR = null;

    this.buffer = null;
    this.source = null;
    this.state = STATE.STOPPED;
    this.startOffset = 0;
    this.startTime = 0;
    this.pausedPos = 0;

    this.volume = 0.8;
    this.muted = false;
  }

  /** Create the AudioContext + graph. Call from a user gesture. */
  ensureContext() {
    if (this.ctx) return this.ctx;
    const AC = globalThis.AudioContext || globalThis.webkitAudioContext;
    if (!AC) throw new Error('Web Audio is not supported in this browser');
    let ctx;
    try {
      ctx = new AC({ sampleRate: this.preferredRate, latencyHint: 'interactive' });
    } catch {
      ctx = new AC();
    }
    this.ctx = ctx;

    const gain = ctx.createGain();
    gain.channelCount = 2;
    gain.channelCountMode = 'explicit';
    gain.channelInterpretation = 'speakers';
    gain.gain.value = this._targetGain();

    const merger = ctx.createChannelMerger(2);
    merger.connect(gain);

    const splitter = ctx.createChannelSplitter(2);
    const anL = ctx.createAnalyser();
    const anR = ctx.createAnalyser();
    anL.fftSize = anR.fftSize = FFT_SIZE;
    anL.smoothingTimeConstant = anR.smoothingTimeConstant = 0;

    gain.connect(splitter);
    splitter.connect(anL, 0);
    splitter.connect(anR, 1);
    gain.connect(ctx.destination);

    this.gain = gain;
    this.merger = merger;
    this.analyserL = anL;
    this.analyserR = anR;

    if (this.onContext) this.onContext(ctx);
    return ctx;
  }

  /** Resume a suspended context. Safe to call repeatedly. */
  resume() {
    if (this.ctx && this.ctx.state === 'suspended') {
      return this.ctx.resume().catch(() => {});
    }
    return Promise.resolve();
  }

  get duration() {
    return this.buffer ? this.buffer.duration : 0;
  }

  get position() {
    if (!this.buffer) return 0;
    if (this.state === STATE.PLAYING && this.ctx) {
      const p = this.startOffset + (this.ctx.currentTime - this.startTime);
      return p < 0 ? 0 : p > this.buffer.duration ? this.buffer.duration : p;
    }
    return this.pausedPos;
  }

  /** Select a decoded buffer. Position 0, stopped. */
  load(buffer) {
    this._killSource();
    this.buffer = buffer;
    this.pausedPos = 0;
    this.state = STATE.STOPPED;
  }

  /** Drop the current buffer (track change / removal). */
  unload() {
    this._killSource();
    this.buffer = null;
    this.pausedPos = 0;
    this.state = STATE.STOPPED;
  }

  play() {
    if (!this.buffer || this.state === STATE.PLAYING) return false;
    this.ensureContext();
    let offset = this.pausedPos;
    if (offset >= this.buffer.duration - END_EPSILON) offset = 0;
    this._startSource(offset);
    this.state = STATE.PLAYING;
    return true;
  }

  pause() {
    if (this.state !== STATE.PLAYING) return false;
    const pos = this.position;
    this._killSource();
    this.pausedPos = pos;
    this.state = STATE.PAUSED;
    return true;
  }

  stop() {
    this._killSource();
    this.pausedPos = 0;
    this.state = STATE.STOPPED;
  }

  seek(seconds) {
    if (!this.buffer) return;
    const max = Math.max(0, this.buffer.duration - 0.05);
    const t = seconds < 0 ? 0 : seconds > max ? max : seconds;
    if (this.state === STATE.PLAYING) {
      this._killSource();
      this._startSource(t);
    } else {
      this.pausedPos = t;
    }
  }

  setVolume(v) {
    this.volume = v < 0 ? 0 : v > 1 ? 1 : v;
    this._applyGain();
  }

  setMuted(m) {
    this.muted = !!m;
    this._applyGain();
  }

  /**
   * Copy the newest 2048-sample windows straight into the (WASM heap) views.
   * Returns false when there is no graph yet.
   */
  pull(left, right) {
    if (!this.analyserL) return false;
    this.analyserL.getFloatTimeDomainData(left);
    this.analyserR.getFloatTimeDomainData(right);
    return true;
  }

  // -- internals ----------------------------------------------------------

  _targetGain() {
    return this.muted ? 0 : volumeToGain(this.volume);
  }

  _applyGain() {
    if (!this.gain) return;
    const t = this.ctx.currentTime;
    this.gain.gain.setTargetAtTime(this._targetGain(), t, 0.02);
  }

  _startSource(offset) {
    const ctx = this.ctx;
    const src = ctx.createBufferSource();
    src.buffer = this.buffer;
    if (this.buffer.numberOfChannels === 1) {
      src.connect(this.merger, 0, 0);
      src.connect(this.merger, 0, 1);
    } else {
      src.connect(this.gain);
    }
    src.onended = () => this._sourceEnded(src);
    this.source = src;
    this.startOffset = offset;
    this.startTime = ctx.currentTime;
    src.start(0, offset);
  }

  _killSource() {
    const s = this.source;
    if (!s) return;
    this.source = null;
    s.onended = null;
    try { s.stop(); } catch { /* already stopped */ }
    try { s.disconnect(); } catch { /* not connected */ }
  }

  _sourceEnded(src) {
    // A deliberate stop detaches onended first, so reaching here with the
    // current source means the buffer played to its natural end.
    if (src !== this.source) return;
    this.source = null;
    try { src.disconnect(); } catch { /* ignore */ }
    this.state = STATE.STOPPED;
    this.pausedPos = 0;
    if (this.onEnded) this.onEnded();
  }
}
