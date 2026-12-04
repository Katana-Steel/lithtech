// Sound for the engine Worker. The Worker keeps the OpenAL state (web/engine/web_al.cpp) and sends the
// commands of each frame in one message; the page plays them with Web Audio. When a sound ends, the
// page writes its play generation into a SharedArrayBuffer, which the blocked Worker can read.
// The same buffer holds, per source, the serial of the last queued buffer that ended (a stream, as the
// movie player uses), and in slot 0 whether the AudioContext runs.

export const OP = {
  play: 1, stop: 2, gain: 3, loop: 4, position: 5, referenceDistance: 6, maxDistance: 7,
  listenerPosition: 8, listenerOrientation: 9, deleteSource: 10, deleteBuffer: 11, pitch: 12,
  queue: 13, playQueue: 14,
};
const MAX_SOURCES = 1024;
const CMD_SIZE = 8;
// More commands than this in one frame means a loop in the engine; log where it comes from.
const MAX_FRAME_CMDS = 100000;

// OpenAL's default model (AL_INVERSE_DISTANCE_CLAMPED) holds the gain constant beyond AL_MAX_DISTANCE.
// The Web Audio 'inverse' model does not, so a source farther than max sits at max, in the same direction.
export function clampToMaxDistance(listener, position, max) {
  const d = Math.hypot(position[0] - listener[0], position[1] - listener[1], position[2] - listener[2]);
  if (!(d > max) || max <= 0) return position;
  const k = max / d;
  return position.map((p, i) => listener[i] + (p - listener[i]) * k);
}

export function createAudioStateBuffer() {
  return new SharedArrayBuffer(2 * MAX_SOURCES * 4);
}

const FADE_IN_SECONDS = 0.005;

function fadeIn(buffer) {
  const out = new AudioBuffer({ numberOfChannels: buffer.numberOfChannels, length: buffer.length, sampleRate: buffer.sampleRate });
  const n = Math.min(buffer.length, Math.ceil(FADE_IN_SECONDS * buffer.sampleRate));
  for (let c = 0; c < buffer.numberOfChannels; c++) {
    const data = buffer.getChannelData(c).slice();
    for (let i = 0; i < n; i++) data[i] *= i / n;
    out.copyToChannel(data, c);
  }
  return out;
}

// Worker side: Module.webAudio for the EM_JS functions of web_al.cpp.
export function makeAudioBridge(stateBuffer, post) {
  const ended = new Int32Array(stateBuffer, 0, MAX_SOURCES);
  const processed = new Int32Array(stateBuffer, MAX_SOURCES * 4, MAX_SOURCES);
  let cmds = [];
  let buffers = [];
  let transfer = [];
  let dropped = 0;
  return {
    cmd(op, id, a, b, c, d, e, f) {
      if (cmds.length >= MAX_FRAME_CMDS * CMD_SIZE) {
        if (dropped++ === 0) post(`audio: more than ${MAX_FRAME_CMDS} commands in one frame (op ${op}), dropping the rest. Stack: ${new Error().stack}`);
        return;
      }
      cmds.push(op, id, a, b, c, d, e, f);
    },
    buffer(id, channels, rate) {
      // A buffer must reach the page before the play command that uses it, so flush the commands first.
      buffers.push({ id, channels, rate, after: cmds.length / CMD_SIZE });
      for (const ch of channels) transfer.push(ch.buffer);
    },
    ended(id) {
      return Atomics.load(ended, id);
    },
    processed(id) {
      return Atomics.load(processed, id);
    },
    running() {
      return Atomics.load(ended, 0);
    },
    flush() {
      if (!cmds.length && !buffers.length) return;
      post({ type: 'audio', t: performance.timeOrigin + performance.now(), cmds: new Float64Array(cmds), buffers }, transfer);
      if (dropped) post(`audio: ${dropped} commands dropped in one frame`);
      dropped = 0;
      cmds = [];
      buffers = [];
      transfer = [];
    },
  };
}

// Page side.
export class AudioPlayer {
  constructor(stateBuffer, log) {
    this.log = log;
    this.ended = new Int32Array(stateBuffer, 0, MAX_SOURCES);
    this.processed = new Int32Array(stateBuffer, MAX_SOURCES * 4, MAX_SOURCES);
    this.ctx = new AudioContext({ latencyHint: 'interactive' });
    this.master = this.ctx.createGain();
    this.analyser = this.ctx.createAnalyser();
    this.analyser.fftSize = 2048;
    this.master.connect(this.ctx.destination);
    this.master.connect(this.analyser);
    this.buffers = new Map();
    this.sources = new Map();
    this.stats = { batches: 0, cmds: 0, plays: 0, latencies: [], peak: 0, rmsMax: 0, clamped: 0 };
    this.listenerPosition = [0, 0, 0];
    this.loggedLong = new Set();
    const params = new URLSearchParams(location.search);
    this.trace = params.has('audiotrace');
    this.captureSeconds = Number(params.get('audiocapture')) || 0;
    if (this.trace || this.captureSeconds) this.startTap();
    this.panningModel = 'equalpower';
    const publishState = () => Atomics.store(this.ended, 0, this.ctx.state === 'running' ? 1 : 0);
    publishState();
    this.ctx.onstatechange = () => {
      publishState();
      log(`audio: context ${this.ctx.state}`);
    };
    this.sample = new Float32Array(this.analyser.fftSize);
    setInterval(() => this.measure(), 100);
    setInterval(() => this.report(), 10000);
    document.addEventListener('visibilitychange', () => {
      if (document.hidden) this.ctx.suspend();
      else this.resume();
    });
  }

  // 'HRTF' sounds right on headphones and costs more per voice; 'equalpower' is a plain stereo pan.
  // Retail on Windows asked DirectSound for its full HRTF on each 3D buffer.
  setPanningModel(model, reason) {
    if (model !== 'HRTF' && model !== 'equalpower') {
      this.log(`audio: unknown panning model ${model}, keeping ${this.panningModel}`);
      return;
    }
    this.panningModel = model;
    let changed = 0;
    for (const s of this.sources.values()) {
      if (s.panner) {
        s.panner.panningModel = model;
        changed++;
      }
    }
    this.log(`audio: 3D panning model ${model} (${reason}), ${changed} live panners changed`);
  }

  resume() {
    if (this.ctx.state !== 'running') {
      this.ctx.resume().catch((e) => this.log(`audio: resume refused (${e.name})`));
    }
  }

  source(id) {
    let s = this.sources.get(id);
    if (!s) {
      s = { node: null, gain: this.ctx.createGain(), panner: null, loop: false, position: [0, 0, 0], ref: 1, max: 1e9,
        stream: { playing: false, pending: [], nodes: new Set(), end: 0, count: 0 } };
      s.gain.connect(this.master);
      this.sources.set(id, s);
    }
    return s;
  }

  panner(s) {
    if (!s.panner) {
      s.panner = new PannerNode(this.ctx, {
        panningModel: this.panningModel, distanceModel: 'inverse', refDistance: s.ref, maxDistance: s.max, rolloffFactor: 1,
      });
      s.panner.connect(s.gain);
    }
    const [x, y, z] = clampToMaxDistance(this.listenerPosition, s.position, s.max);
    if (x !== s.position[0] || y !== s.position[1] || z !== s.position[2]) this.stats.clamped++;
    s.panner.positionX.value = x;
    s.panner.positionY.value = y;
    s.panner.positionZ.value = z;
    return s.panner;
  }

  // A stream plays its buffers one after the other, without a gap. A buffer that starts the stream,
  // or starts it again after an underrun, fades in, so the start does not click.
  scheduleStream(id, s, buffer, serial, relative) {
    const starts = s.stream.end <= this.ctx.currentTime;
    const node = new AudioBufferSourceNode(this.ctx, { buffer: starts ? fadeIn(buffer) : buffer });
    node.onended = () => {
      s.stream.nodes.delete(node);
      // Keep the highest serial: the value only grows.
      let old = Atomics.load(this.processed, id);
      while (old < serial) old = Atomics.compareExchange(this.processed, id, old, serial) === old ? serial : Atomics.load(this.processed, id);
    };
    node.connect(buffer.numberOfChannels === 1 && !relative ? this.panner(s) : s.gain);
    const lead = s.stream.end - this.ctx.currentTime;
    const at = Math.max(this.ctx.currentTime, s.stream.end);
    if (this.trace && (s.stream.count++ < 30 || lead < 0)) {
      this.log(`audio trace: stream ${id} buffer ${serial} (${(buffer.duration * 1000).toFixed(0)} ms) queued ${(lead * 1000).toFixed(0)} ms ahead${s.stream.end && lead < 0 ? ' (gap)' : ''}`);
    }
    node.start(at);
    s.stream.end = at + buffer.duration;
    s.stream.nodes.add(node);
  }

  stopStream(s) {
    for (const node of s.stream.nodes) {
      node.onended = null;
      try { node.stop(); } catch { /* not started */ }
      node.disconnect();
    }
    s.stream = { playing: false, pending: [], nodes: new Set(), end: 0, count: 0 };
  }

  stopNode(s) {
    this.stopStream(s);
    if (s.node) {
      try { s.node.stop(); } catch { /* not started */ }
      s.node.disconnect();
      s.node = null;
    }
  }

  apply(id, op, a, b, c, d, e, f) {
    const L = this.ctx.listener;
    switch (op) {
      case OP.play: {
        const s = this.source(id);
        this.stopNode(s);
        const buffer = this.buffers.get(a);
        if (!buffer) { this.log(`audio: play of unknown buffer ${a}`); break; }
        const node = new AudioBufferSourceNode(this.ctx, { buffer, loop: d === 1, playbackRate: e || 1 });
        const generation = c;
        const live = { started: this.ctx.currentTime, buffer: a, ended: false };
        node.live = live;
        node.onended = () => {
          live.ended = true;
          Atomics.store(this.ended, id, generation);
          if (this.trace && buffer.duration > 10) this.log(`audio trace: source ${id} buffer ${a} ended at ${this.ctx.currentTime.toFixed(2)}`);
        };
        if (this.trace && buffer.duration > 10) this.log(`audio trace: source ${id} plays buffer ${a} from ${b.toFixed(2)} s at ${this.ctx.currentTime.toFixed(2)}`);
        // OpenAL places only mono sounds in 3D.
        node.connect(buffer.numberOfChannels === 1 ? this.panner(s) : s.gain);
        node.start(0, Math.min(b, buffer.duration));
        this.stats.plays++;
        if (buffer.duration > 10 && !this.loggedLong.has(a)) {
          this.loggedLong.add(a);
          this.log(`audio: playing a long buffer (music): ${buffer.duration.toFixed(1)} s, ${buffer.numberOfChannels} ch, ${buffer.sampleRate} Hz, loop ${d === 1}`);
        }
        s.node = node;
        s.loop = d === 1;
        break;
      }
      case OP.stop: this.stopNode(this.source(id)); break;
      case OP.queue: {
        const s = this.source(id);
        const buffer = this.buffers.get(a);
        if (!buffer) { this.log(`audio: queue of unknown buffer ${a}`); break; }
        if (s.stream.playing) this.scheduleStream(id, s, buffer, b, c === 1);
        else s.stream.pending.push({ buffer, serial: b, relative: c === 1 });
        break;
      }
      case OP.playQueue: {
        const s = this.source(id);
        s.stream.playing = true;
        for (const p of s.stream.pending) this.scheduleStream(id, s, p.buffer, p.serial, p.relative);
        s.stream.pending = [];
        break;
      }
      case OP.pitch: {
        const s = this.source(id);
        if (s.node) s.node.playbackRate.value = a;
        break;
      }
      case OP.gain: this.source(id).gain.gain.value = a; break;
      case OP.loop: {
        const s = this.source(id);
        s.loop = a === 1;
        if (s.node) s.node.loop = s.loop;
        break;
      }
      case OP.position: {
        const s = this.source(id);
        s.position = [a, b, c];
        if (s.panner) this.panner(s);
        break;
      }
      case OP.referenceDistance: {
        const s = this.source(id);
        s.ref = a;
        if (s.panner) s.panner.refDistance = a;
        break;
      }
      case OP.maxDistance: {
        const s = this.source(id);
        s.max = a;
        if (s.panner) { s.panner.maxDistance = a; this.panner(s); }
        break;
      }
      case OP.listenerPosition:
        // Firefox has no AudioParams on the listener, only the older methods.
        if (L.positionX) { L.positionX.value = a; L.positionY.value = b; L.positionZ.value = c; } else L.setPosition(a, b, c);
        this.listenerPosition = [a, b, c];
        for (const s of this.sources.values()) if (s.panner) this.panner(s);
        break;
      case OP.listenerOrientation:
        if (L.forwardX) {
          L.forwardX.value = a; L.forwardY.value = b; L.forwardZ.value = c;
          L.upX.value = d; L.upY.value = e; L.upZ.value = f;
        } else L.setOrientation(a, b, c, d, e, f);
        break;
      case OP.deleteSource: {
        const s = this.sources.get(id);
        if (s) { this.stopNode(s); s.gain.disconnect(); s.panner?.disconnect(); this.sources.delete(id); }
        break;
      }
      case OP.deleteBuffer: this.buffers.delete(id); break;
      default: this.log(`audio: unknown command ${op}`);
    }
  }

  handle({ t, cmds, buffers }) {
    this.stats.latencies.push(performance.timeOrigin + performance.now() - t);
    this.stats.batches++;
    const n = cmds.length / CMD_SIZE;
    this.stats.cmds += n;
    let next = 0;
    for (let i = 0; i <= n; i++) {
      while (next < buffers.length && buffers[next].after === i) {
        const { id, channels, rate } = buffers[next++];
        const ab = new AudioBuffer({ numberOfChannels: channels.length, length: Math.max(1, channels[0].length), sampleRate: rate });
        channels.forEach((ch, c) => { if (ch.length) ab.copyToChannel(ch, c); });
        this.buffers.set(id, ab);
      }
      if (i < n) {
        const k = i * CMD_SIZE;
        this.apply(cmds[k + 1], cmds[k], cmds[k + 2], cmds[k + 3], cmds[k + 4], cmds[k + 5], cmds[k + 6], cmds[k + 7]);
      }
    }
  }

  // A tap on the output for the traces: per-channel levels each second, and with ?audiocapture=<s>
  // the first seconds of the output as a WAV file, sent to the harness server.
  startTap() {
    const tap = this.ctx.createScriptProcessor(4096, 2, 2);
    const split = { sum: [0, 0], peak: [0, 0], n: 0 };
    const capture = this.captureSeconds ? [new Float32Array(this.captureSeconds * this.ctx.sampleRate), new Float32Array(this.captureSeconds * this.ctx.sampleRate)] : null;
    let captured = 0;
    let captureStart = -1;
    tap.onaudioprocess = (e) => {
      for (let c = 0; c < 2; c++) {
        const d = e.inputBuffer.getChannelData(c);
        for (let i = 0; i < d.length; i++) { split.sum[c] += d[i] * d[i]; split.peak[c] = Math.max(split.peak[c], Math.abs(d[i])); }
      }
      split.n += e.inputBuffer.length;
      if (capture && captured < capture[0].length && this.ctx.state === 'running') {
        if (captureStart < 0) {
          captureStart = performance.now();
          this.log(`audio capture: starts at page time ${(captureStart / 1000).toFixed(3)} s, ${this.ctx.sampleRate} Hz`);
        }
        const n = Math.min(e.inputBuffer.length, capture[0].length - captured);
        for (let c = 0; c < 2; c++) capture[c].set(e.inputBuffer.getChannelData(c).subarray(0, n), captured);
        captured += n;
        if (captured === capture[0].length) this.sendCapture(capture, this.ctx.sampleRate);
      }
    };
    this.master.connect(tap);
    tap.connect(this.ctx.destination);
    this.tapNode = tap;
    setInterval(() => {
      if (!split.n) return;
      const rms = split.sum.map((v) => Math.sqrt(v / split.n));
      this.log(`audio level: L rms ${rms[0].toFixed(4)} peak ${split.peak[0].toFixed(4)}, R rms ${rms[1].toFixed(4)} peak ${split.peak[1].toFixed(4)}, ${this.liveList()}`);
      split.sum = [0, 0]; split.peak = [0, 0]; split.n = 0;
    }, 1000);
  }

  liveList() {
    const out = [];
    for (const [id, s] of this.sources) {
      if (s.node?.live && !s.node.live.ended) {
        const b = s.node.buffer;
        out.push(`${id}:sample buf ${s.node.live.buffer} ${b.duration.toFixed(2)} s ${b.numberOfChannels} ch${s.node.loop ? ' loop' : ''} gain ${s.gain.gain.value.toFixed(3)} age ${(this.ctx.currentTime - s.node.live.started).toFixed(1)} s`);
      }
      if (s.stream.nodes.size) out.push(`${id}:stream ${s.stream.nodes.size} buffers ${((s.stream.end - this.ctx.currentTime) * 1000).toFixed(0)} ms ahead gain ${s.gain.gain.value.toFixed(3)}`);
    }
    return `${out.length} live: ${out.join('; ')}`;
  }

  sendCapture(capture, rate) {
    const frames = capture[0].length;
    const wav = new DataView(new ArrayBuffer(44 + frames * 4));
    const str = (o, t) => [...t].forEach((ch, i) => wav.setUint8(o + i, ch.charCodeAt(0)));
    str(0, 'RIFF'); wav.setUint32(4, 36 + frames * 4, true); str(8, 'WAVE'); str(12, 'fmt ');
    wav.setUint32(16, 16, true); wav.setUint16(20, 1, true); wav.setUint16(22, 2, true); wav.setUint32(24, rate, true);
    wav.setUint32(28, rate * 4, true); wav.setUint16(32, 4, true); wav.setUint16(34, 16, true); str(36, 'data'); wav.setUint32(40, frames * 4, true);
    let clipped = 0;
    for (let i = 0; i < frames; i++) {
      for (let c = 0; c < 2; c++) {
        const v = capture[c][i];
        if (Math.abs(v) > 1) clipped++;
        wav.setInt16(44 + i * 4 + c * 2, Math.max(-32768, Math.min(32767, Math.round(v * 32767))), true);
      }
    }
    this.log(`audio capture: ${(frames / rate).toFixed(1)} s done, ${clipped} samples above 1.0, sending`);
    fetch('/capture', { method: 'POST', body: wav.buffer }).then((r) => this.log(`audio capture: sent, ${r.status}`), (e) => this.log(`audio capture: send failed ${e.message}`));
  }

  measure() {
    this.analyser.getFloatTimeDomainData(this.sample);
    let sum = 0;
    let peak = 0;
    for (const v of this.sample) { sum += v * v; peak = Math.max(peak, Math.abs(v)); }
    this.stats.rmsMax = Math.max(this.stats.rmsMax, Math.sqrt(sum / this.sample.length));
    this.stats.peak = Math.max(this.stats.peak, peak);
  }

  report() {
    const st = this.stats;
    const lat = [...st.latencies].sort((x, y) => x - y);
    const q = (p) => (lat.length ? lat[Math.min(lat.length - 1, Math.floor(p * lat.length))].toFixed(2) : '-');
    const voices = [...this.sources.values()].filter((s) => s.node).length;
    this.log(`audio: ${st.batches} batches, ${st.cmds} commands, ${st.plays} plays, post-to-apply median ${q(0.5)} ms p95 ${q(0.95)} ms max ${q(1)} ms, `
      + `output rms max ${st.rmsMax.toFixed(4)} peak ${st.peak.toFixed(4)}, ${voices} voices, ${this.buffers.size} buffers, `
      + `${st.clamped} positions held at the max distance, context ${this.ctx.state}`);
    this.stats = { batches: 0, cmds: 0, plays: 0, latencies: [], peak: 0, rmsMax: 0, clamped: 0 };
  }
}
