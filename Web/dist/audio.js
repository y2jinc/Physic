export class PhysicWebAudio {
    constructor() {
        this.ctx = null;
        this.bgmBuffer = null;
        this.bgmSource = null;
        this.bgmGain = null;
        this.bgmEnabled = true;
        this.curVolume = 0.25;
        this.curPitch = 1.0;
    }
    ensureContext() {
        if (!this.ctx) {
            const win = window;
            const AudioCtx = window.AudioContext ?? win.webkitAudioContext;
            if (!AudioCtx)
                return null;
            this.ctx = new AudioCtx();
        }
        if (this.ctx.state === "suspended") {
            this.ctx.resume().catch(() => { });
        }
        return this.ctx;
    }
    playSFX(type, pitchMult = 1.0) {
        const ctx = this.ensureContext();
        if (!ctx)
            return;
        const sampleRate = 22050;
        let duration = 0.14;
        let startFreq = 260;
        let endFreq = 80;
        let noiseMix = 0.25;
        let volume = 0.36;
        let dualTone = false;
        switch (type) {
            case "swing":
                duration = 0.07;
                startFreq = 420;
                endFreq = 160;
                noiseMix = 0.45;
                volume = 0.18;
                break;
            case "punch":
                duration = 0.16;
                startFreq = 220;
                endFreq = 55;
                noiseMix = 0.65;
                volume = 0.40;
                break;
            case "kick":
                duration = 0.20;
                startFreq = 160;
                endFreq = 580;
                noiseMix = 0.30;
                volume = 0.42;
                dualTone = true;
                break;
            case "chain": {
                const p = Math.max(0.8, Math.min(2.4, pitchMult));
                duration = 0.18;
                startFreq = 320 * p;
                endFreq = 95 * Math.min(2.0, p);
                noiseMix = 0.55;
                volume = 0.44;
                dualTone = true;
                break;
            }
            case "armor":
                duration = 0.15;
                startFreq = 520;
                endFreq = 180;
                noiseMix = 0.40;
                volume = 0.40;
                dualTone = true;
                break;
            case "ult":
                duration = 0.42;
                startFreq = 480;
                endFreq = 48;
                noiseMix = 0.50;
                volume = 0.50;
                dualTone = true;
                break;
            case "jump":
                duration = 0.11;
                startFreq = 240;
                endFreq = 540;
                noiseMix = 0.05;
                volume = 0.24;
                break;
            case "dodge":
                duration = 0.12;
                startFreq = 620;
                endFreq = 260;
                noiseMix = 0.35;
                volume = 0.26;
                break;
            case "stun":
                duration = 0.22;
                startFreq = 150;
                endFreq = 90;
                noiseMix = 0.20;
                volume = 0.38;
                break;
            case "hurt":
                duration = 0.28;
                startFreq = 190;
                endFreq = 52;
                noiseMix = 0.60;
                volume = 0.46;
                break;
            case "fever":
                duration = 0.36;
                startFreq = 330 * pitchMult;
                endFreq = 880 * pitchMult;
                noiseMix = 0.12;
                volume = 0.42;
                dualTone = true;
                break;
        }
        const numSamples = Math.max(64, Math.round(duration * sampleRate));
        const buffer = ctx.createBuffer(1, numSamples, sampleRate);
        const data = buffer.getChannelData(0);
        let phase = 0;
        let phase2 = 0;
        let rng = 0x13579bdf;
        const twoPiOverSr = (2 * Math.PI) / sampleRate;
        for (let i = 0; i < numSamples; i++) {
            const progress = i / numSamples;
            const env = Math.pow(1 - progress, 1.35);
            const curFreq = startFreq + (endFreq - startFreq) * progress;
            phase += curFreq * twoPiOverSr;
            phase2 += curFreq * 1.5 * twoPiOverSr;
            const tone1 = (Math.sin(phase) >= 0 ? 0.65 : -0.65) + 0.35 * Math.sin(phase);
            const tone2 = dualTone ? 0.5 * Math.sin(phase2) : 0;
            rng = (Math.imul(rng, 1664525) + 1013904223) >>> 0;
            const noise = ((rng & 0xffff) / 32768.0) - 1.0;
            data[i] = ((tone1 + tone2) * (1 - noiseMix) + noise * noiseMix) * env * volume;
        }
        const src = ctx.createBufferSource();
        src.buffer = buffer;
        src.connect(ctx.destination);
        src.start();
    }
    buildWarriorsStrideBuffer(ctx) {
        if (this.bgmBuffer)
            return this.bgmBuffer;
        const sr = 22050;
        const numBars = 32;
        const stepsPerBar = 16;
        const totalSteps = numBars * stepsPerBar;
        const stepSec = 60.0 / 132.0 / 4.0;
        const totalSamples = 1282909;
        const mix = new Float32Array(totalSamples);
        const twoPiOverSr = (2 * Math.PI) / sr;
        const midiToFreq = (m) => 440.0 * Math.pow(2.0, (m - 69.0) / 12.0);
        const smoothBrass = (ph, br) => {
            const b = Math.max(0.2, Math.min(1.0, br));
            return 0.56 * Math.sin(ph)
                + 0.30 * b * Math.sin(ph * 2)
                + 0.18 * b * Math.sin(ph * 3)
                + 0.10 * b * Math.sin(ph * 4)
                + 0.06 * b * Math.sin(ph * 5)
                + 0.03 * b * Math.sin(ph * 6);
        };
        const smoothPulse25 = (ph) => 0.52 * Math.sin(ph) + 0.36 * Math.sin(ph * 2) + 0.17 * Math.sin(ph * 3) + 0.07 * Math.sin(ph * 5);
        const softTri = (ph) => {
            let n = (ph / (2 * Math.PI)) % 1.0;
            if (n < 0)
                n += 1.0;
            return n < 0.5 ? (4 * n - 1) : (3 - 4 * n);
        };
        const bars = [
            [38, 45, 40, [50, 53, 57]], [36, 43, 38, [48, 52, 55]], [34, 41, 36, [46, 50, 53]], [33, 40, 36, [45, 49, 52]],
            [38, 45, 40, [50, 53, 57]], [36, 43, 38, [48, 52, 55]], [34, 41, 36, [46, 50, 53]], [36, 43, 38, [48, 52, 55]],
            [38, 45, 41, [50, 53, 57]], [38, 45, 40, [50, 53, 57]], [43, 50, 41, [55, 58, 62]], [33, 40, 36, [45, 49, 52]],
            [38, 45, 40, [50, 53, 57]], [36, 43, 38, [48, 52, 55]], [34, 41, 36, [46, 50, 53]], [33, 40, 36, [45, 49, 52]],
            [34, 41, 36, [46, 50, 53]], [36, 43, 38, [48, 52, 55]], [38, 45, 41, [50, 53, 57]], [41, 48, 43, [53, 57, 60]],
            [43, 50, 45, [55, 58, 62]], [33, 40, 36, [45, 48, 52]], [34, 41, 36, [46, 50, 53]], [33, 40, 36, [45, 49, 52]],
            [38, 45, 40, [50, 53, 57]], [36, 43, 38, [48, 52, 55]], [34, 41, 36, [46, 50, 53]], [36, 43, 38, [48, 52, 55]],
            [38, 45, 41, [50, 53, 57]], [34, 41, 36, [46, 50, 53]], [36, 43, 38, [48, 52, 55]], [33, 40, 36, [45, 49, 52]],
        ];
        const melody = [
            [0, 4, 69, 0, 0.96], [4, 2, 65, 0, 0.88], [6, 2, 69, 0, 0.92], [8, 6, 74, 0, 1.00], [14, 2, 72, 0, 0.86],
            [16, 4, 72, 0, 0.94], [20, 2, 67, 0, 0.88], [22, 2, 72, 0, 0.90], [24, 6, 76, 0, 0.98], [30, 2, 74, 0, 0.86],
            [32, 4, 74, 0, 0.96], [36, 2, 70, 0, 0.88], [38, 2, 74, 0, 0.92], [40, 4, 77, 0, 0.98], [44, 4, 74, 0, 0.90],
            [48, 6, 73, 0, 0.94], [54, 2, 69, 0, 0.86], [56, 6, 73, 0, 0.92],
            [64, 4, 69, 0, 0.96], [68, 2, 65, 0, 0.88], [70, 2, 69, 0, 0.92], [72, 6, 74, 0, 1.00], [78, 2, 76, 0, 0.90],
            [80, 4, 76, 0, 0.96], [84, 2, 72, 0, 0.88], [86, 2, 76, 0, 0.92], [88, 6, 79, 0, 1.00], [94, 2, 77, 0, 0.90],
            [96, 4, 77, 0, 0.96], [100, 4, 74, 0, 0.92], [104, 4, 70, 0, 0.90], [108, 4, 74, 0, 0.92],
            [112, 8, 76, 72, 0.98], [120, 4, 72, 67, 0.90], [124, 4, 76, 72, 0.92],
            [128, 2, 74, 0, 0.94], [130, 2, 74, 0, 0.88], [132, 4, 69, 0, 0.92], [136, 4, 72, 0, 0.92], [140, 4, 74, 0, 0.94],
            [144, 6, 77, 0, 0.98], [150, 2, 76, 0, 0.88], [152, 4, 74, 0, 0.92],
            [160, 2, 74, 0, 0.94], [162, 2, 74, 0, 0.88], [164, 4, 70, 0, 0.92], [168, 4, 74, 0, 0.94], [172, 4, 77, 0, 0.96],
            [176, 6, 76, 0, 0.96], [182, 2, 73, 0, 0.88], [184, 6, 69, 0, 0.90],
            [192, 4, 74, 0, 0.94], [196, 2, 72, 0, 0.88], [198, 2, 69, 0, 0.86], [200, 4, 72, 0, 0.92], [204, 4, 74, 0, 0.94],
            [208, 4, 76, 0, 0.96], [212, 2, 74, 0, 0.88], [214, 2, 72, 0, 0.88], [216, 6, 76, 0, 0.96],
            [224, 4, 77, 0, 0.96], [228, 4, 74, 0, 0.92], [232, 4, 70, 0, 0.90], [236, 4, 74, 0, 0.92],
            [240, 8, 73, 69, 0.96], [248, 4, 76, 73, 0.94], [252, 4, 73, 69, 0.90],
            [256, 6, 77, 74, 1.00], [262, 2, 74, 70, 0.90], [264, 4, 77, 74, 0.96], [268, 4, 81, 77, 0.98],
            [272, 6, 79, 76, 0.98], [278, 2, 76, 72, 0.90], [280, 6, 79, 76, 0.96],
            [288, 6, 81, 77, 1.00], [294, 2, 77, 74, 0.92], [296, 4, 74, 69, 0.94], [300, 4, 77, 74, 0.94],
            [304, 6, 81, 77, 0.98], [310, 2, 79, 76, 0.92], [312, 6, 77, 72, 0.94],
            [320, 4, 79, 74, 0.96], [324, 4, 77, 74, 0.94], [328, 4, 74, 70, 0.94], [332, 4, 70, 67, 0.90],
            [336, 4, 76, 72, 0.96], [340, 4, 74, 69, 0.92], [344, 6, 72, 69, 0.92],
            [352, 4, 74, 70, 0.96], [356, 4, 77, 74, 0.98], [360, 4, 79, 74, 0.98], [364, 4, 81, 77, 1.00],
            [368, 8, 81, 76, 1.00], [376, 4, 76, 73, 0.94],
            [384, 4, 81, 74, 1.00], [388, 2, 77, 74, 0.92], [390, 2, 81, 74, 0.96], [392, 6, 86, 81, 1.00], [398, 2, 84, 79, 0.92],
            [400, 4, 84, 79, 0.98], [404, 2, 79, 76, 0.92], [406, 2, 84, 79, 0.96], [408, 6, 88, 84, 1.00], [414, 2, 86, 81, 0.92],
            [416, 4, 86, 81, 1.00], [420, 2, 82, 77, 0.92], [422, 2, 86, 81, 0.96], [424, 4, 89, 82, 1.00], [428, 4, 86, 81, 0.94],
            [432, 6, 84, 79, 0.98], [438, 2, 79, 76, 0.92], [440, 6, 76, 72, 0.94],
            [448, 4, 74, 69, 0.96], [452, 4, 77, 74, 0.96], [456, 6, 81, 77, 0.98], [462, 2, 77, 74, 0.90],
            [464, 4, 77, 74, 0.96], [468, 4, 74, 70, 0.94], [472, 6, 70, 65, 0.92],
            [480, 4, 72, 67, 0.94], [484, 4, 76, 72, 0.96], [488, 6, 79, 76, 0.98],
            [496, 8, 76, 73, 0.96], [504, 4, 73, 69, 0.92],
        ];
        let rng = 0x51a7f329;
        const nextNoise = () => {
            rng = (Math.imul(rng, 1664525) + 1013904223) >>> 0;
            return ((rng & 0xffff) / 32768.0) - 1.0;
        };
        for (let step = 0; step < totalSteps; step++) {
            const bar = Math.floor(step / stepsPerBar);
            const local = step % stepsPerBar;
            const start = Math.round(step * stepSec * sr);
            const isChorus = bar >= 16;
            const isSectionStart = local === 0 && (bar === 0 || bar === 8 || bar === 16 || bar === 24);
            const isFill = (bar === 7 || bar === 15 || bar === 23 || bar === 31) && local >= 12;
            const [bRoot, bFifth, bWalk, chord] = bars[bar];
            if (isSectionStart) {
                const len = Math.min(totalSamples - start, Math.floor(0.55 * sr));
                let prev = 0;
                for (let i = 0; i < len; i++) {
                    const t = i / sr;
                    const n = nextNoise();
                    const hp = n - prev * 0.75;
                    prev = n;
                    mix[start + i] += hp * Math.exp(-t * 5.8) * 0.11;
                }
            }
            if ((local === 0 || local === 8 || (local === 14 && bar % 2 === 1)) && !isFill) {
                const vel = (local === 0 || local === 8) ? 0.34 : 0.24;
                const len = Math.min(totalSamples - start, Math.floor(0.12 * sr));
                let ph = 0;
                for (let i = 0; i < len; i++) {
                    const t = i / sr;
                    ph += (48 + 118 * Math.exp(-t * 42)) * twoPiOverSr;
                    mix[start + i] += Math.sin(ph) * Math.exp(-t * 22) * vel;
                }
            }
            if ((!isFill && (local === 4 || local === 12)) || (isFill && (local === 12 || local === 14))) {
                const vel = isChorus ? 0.23 : 0.20;
                const len = Math.min(totalSamples - start, Math.floor(0.11 * sr));
                let ph = 0;
                let prev = 0;
                for (let i = 0; i < len; i++) {
                    const t = i / sr;
                    ph += (195 + 50 * Math.exp(-t * 40)) * twoPiOverSr;
                    const body = Math.sin(ph) * Math.exp(-t * 30) * 0.48;
                    const n = nextNoise();
                    const snap = (n - prev * 0.32) * Math.exp(-t * 22) * 0.52;
                    prev = n;
                    mix[start + i] += (body + snap) * vel;
                }
            }
            if (isFill && (local === 13 || local === 15)) {
                const base = local === 13 ? 165 : 122;
                const len = Math.min(totalSamples - start, Math.floor(0.12 * sr));
                let ph = 0;
                for (let i = 0; i < len; i++) {
                    const t = i / sr;
                    ph += base * (0.72 + 0.45 * Math.exp(-t * 24)) * twoPiOverSr;
                    mix[start + i] += Math.sin(ph) * Math.exp(-t * 18) * 0.26;
                }
            }
            if (local % 2 === 0 && !isFill) {
                const vel = local % 4 === 2 ? 0.044 : 0.024;
                const len = Math.min(totalSamples - start, Math.floor(0.022 * sr));
                let prev = 0;
                for (let i = 0; i < len; i++) {
                    const t = i / sr;
                    const n = nextNoise();
                    const hp = n - prev;
                    prev = n;
                    mix[start + i] += hp * Math.exp(-t * 140) * vel;
                }
            }
            if (local === 0 || local === 2 || local === 6 || local === 8 || local === 10 || local === 12 || local === 14) {
                let bm = bRoot;
                if (local === 2 || local === 10)
                    bm = bRoot + 12;
                else if (local === 6)
                    bm = bFifth;
                else if (local === 12 || local === 14)
                    bm = bWalk + (local === 14 ? 12 : 0);
                const freq = midiToFreq(bm);
                const vel = (local === 0 || local === 8) ? 0.29 : 0.21;
                const dur = stepSec * (local === 2 || local === 10 ? 1.15 : 1.65);
                const len = Math.min(totalSamples - start, Math.round(dur * sr));
                let ph = 0;
                for (let i = 0; i < len; i++) {
                    const t = i / sr;
                    ph += freq * twoPiOverSr;
                    const att = Math.min(1, t / 0.005);
                    const rel = Math.min(1, (dur - t) / 0.018);
                    const pluck = 0.58 + 0.42 * Math.exp(-t * 14);
                    const w = 0.52 * softTri(ph) + 0.34 * Math.sin(ph) + 0.14 * Math.exp(-t * 18) * Math.sin(ph * 2);
                    mix[start + i] += w * att * rel * pluck * vel;
                }
            }
            if ((local === 0 || local === 6 || local === 12) && !isFill) {
                const dur = stepSec * (local === 0 ? 2.6 : 1.6);
                const len = Math.min(totalSamples - start, Math.round(dur * sr));
                const vel = isChorus ? 0.115 : 0.090;
                const phs = [0, 0, 0];
                const freqs = chord.map(midiToFreq);
                for (let i = 0; i < len; i++) {
                    const t = i / sr;
                    const att = Math.min(1, t / 0.012);
                    const rel = Math.min(1, (dur - t) / 0.045);
                    const br = 0.45 + 0.55 * Math.exp(-t * 8);
                    let sum = 0;
                    for (let n = 0; n < 3; n++) {
                        phs[n] += freqs[n] * twoPiOverSr;
                        sum += smoothBrass(phs[n], br);
                    }
                    mix[start + i] += (sum * 0.33) * att * rel * vel;
                }
            }
        }
        for (const [step, lsteps, midi, harm, vel] of melody) {
            const start = Math.round(step * stepSec * sr);
            const dur = lsteps * stepSec * 0.91;
            const len = Math.min(totalSamples - start, Math.round(dur * sr));
            const bf = midiToFreq(midi);
            const hf = harm > 0 ? midiToFreq(harm) : 0;
            let ph = 0;
            let hph = 0;
            for (let i = 0; i < len; i++) {
                const t = i / sr;
                const vib = Math.max(0, Math.min(1, (t - 0.08) / 0.14)) * 0.0044;
                const vm = 1 + vib * Math.sin(2 * Math.PI * 5.6 * t);
                ph += bf * vm * twoPiOverSr;
                const att = Math.min(1, t / 0.014);
                const rel = Math.min(1, (dur - t) / 0.036);
                const br = 0.62 + 0.38 * Math.exp(-t * 6.5);
                let s = smoothBrass(ph, br) * 0.22;
                if (harm > 0) {
                    hph += hf * vm * twoPiOverSr;
                    s += smoothPulse25(hph) * 0.085;
                }
                mix[start + i] += s * att * rel * vel;
            }
        }
        const buffer = ctx.createBuffer(1, totalSamples, sr);
        const out = buffer.getChannelData(0);
        let lp = 0;
        for (let i = 0; i < totalSamples; i++) {
            lp += 0.68 * (mix[i] - lp);
            let s = Math.tanh(lp * 1.14) * 0.74;
            if (i < 64)
                s *= i / 64.0;
            else if (i >= totalSamples - 64)
                s *= (totalSamples - 1 - i) / 64.0;
            out[i] = s;
        }
        this.bgmBuffer = buffer;
        return buffer;
    }
    startBGM() {
        if (!this.bgmEnabled)
            return;
        const ctx = this.ensureContext();
        if (!ctx || this.bgmSource)
            return;
        const buffer = this.buildWarriorsStrideBuffer(ctx);
        const gain = ctx.createGain();
        gain.gain.value = this.curVolume;
        gain.connect(ctx.destination);
        const src = ctx.createBufferSource();
        src.buffer = buffer;
        src.loop = true;
        src.playbackRate.value = this.curPitch;
        src.connect(gain);
        src.start(0);
        this.bgmSource = src;
        this.bgmGain = gain;
    }
    stopBGM() {
        if (this.bgmSource) {
            try {
                this.bgmSource.stop();
            }
            catch {
                // Ignore already-stopped source errors
            }
            this.bgmSource.disconnect();
            this.bgmSource = null;
        }
        if (this.bgmGain) {
            this.bgmGain.disconnect();
            this.bgmGain = null;
        }
    }
    setBGMEnabled(enabled) {
        this.bgmEnabled = enabled;
        if (!enabled)
            this.stopBGM();
        else
            this.startBGM();
    }
    updateBGMState(feverActive, duckVolume) {
        if (!this.bgmEnabled || !this.bgmSource || !this.bgmGain || !this.ctx)
            return;
        const targetVol = duckVolume ? 0.10 : (feverActive ? 0.30 : 0.24);
        const targetPitch = duckVolume ? 0.98 : (feverActive ? 1.045 : 1.0);
        this.curVolume += (targetVol - this.curVolume) * 0.12;
        this.curPitch += (targetPitch - this.curPitch) * 0.10;
        this.bgmGain.gain.setTargetAtTime(this.curVolume, this.ctx.currentTime, 0.04);
        this.bgmSource.playbackRate.setTargetAtTime(this.curPitch, this.ctx.currentTime, 0.04);
    }
}
export const physicAudio = new PhysicWebAudio();
//# sourceMappingURL=audio.js.map