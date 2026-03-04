export class Arc {
    constructor(points, samplesPerSeg = 200) {
        this.points = points;
        this.samplesPerSeg = samplesPerSeg;
        this.samples = [];
        this.total = 0;
        this.dirty = true;
    }
    markDirty() {
        this.dirty = true;
    }
    get totalLength() {
        return this.total;
    }
    rebuild(evalFn) {
        const n = this.points.length;
        this.samples = [];
        this.total = 0;
        if (n < 4) {
            this.dirty = false;
            return;
        }
        let prev = evalFn(0).pos;
        this.samples.push({ t: 0, s: 0 });
        for (let i = 0; i < n; i++) {
            for (let j = 1; j <= this.samplesPerSeg; j++) {
                const t = i + j / this.samplesPerSeg;
                const p = evalFn(t).pos;
                const dx = p[0] - prev[0];
                const dy = p[1] - prev[1];
                this.total += Math.hypot(dx, dy);
                this.samples.push({ t, s: this.total });
                prev = p;
            }
        }
        this.dirty = false;
    }
    wrapS(s) {
        if (this.total <= 0)
            return 0;
        s = s % this.total;
        if (s < 0)
            s += this.total;
        return s;
    }
    // s -> t, arc-length parameter to t
    tAtArcLength(s) {
        if (this.samples.length === 0)
            return 0;
        if (s <= 0)
            return this.samples[0].t;
        if (s >= this.total)
            return this.samples[this.samples.length - 1].t;
        let lo = 0;
        let hi = this.samples.length - 1;
        while (lo + 1 < hi) {
            const mid = (lo + hi) >> 1;
            if (this.samples[mid].s < s)
                lo = mid;
            else
                hi = mid;
        }
        const a = this.samples[lo];
        const b = this.samples[hi];
        const span = b.s - a.s;
        const u = span > 0 ? (s - a.s) / span : 0;
        return a.t + (b.t - a.t) * u;
    }
    tAtWrappedArcLength(s) {
        const n = this.points.length;
        return this.tAtArcLength(this.wrapS(s)) % n;
    }
    sliderToArcT(slider) {
        const n = this.points.length;
        const frac = (slider % n) / n;
        const targetS = frac * this.total;
        return this.tAtArcLength(targetS) % n;
    }
    // slider -> s, slider parameter to arc-length parameter
    sliderToArcS(slider) {
        const n = this.points.length;
        const frac = (slider % n) / n;
        return frac * this.total;
    }
    approxDtForDistance(px) {
        const n = this.points.length;
        if (n <= 0 || this.total <= 0)
            return 0.2;
        return (px * n) / this.total;
    }
    ensure(evalFn) {
        if (this.dirty || this.samples.length === 0) {
            this.rebuild(evalFn);
        }
    }
}
