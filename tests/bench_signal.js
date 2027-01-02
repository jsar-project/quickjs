// Loaded by bench_signal.c. No timers, event loop or rendering in the graph.
function reference() {
    let active, flushing = false;
    const queue = new Set();

    function read(s) {
        if (active) {
            active.sources.add(s);
            s.users.add(active.ref);
        }
    }

    class State {
        constructor(value) {
            this.value = value;
            this.users = new Set();
        }
        get() {
            read(this);
            return this.value;
        }
        set(value) {
            if (active) throw TypeError();
            if (Object.is(this.value, value)) return;
            this.value = value;
            if (!this.users.size) return;
            const stack = [this];
            while (stack.length) {
                const s = stack.pop();
                for (const ref of s.users) {
                    const user = ref.deref();
                    if (!user) {
                        s.users.delete(ref);
                    } else if (user instanceof Subscription) {
                        queue.add(ref);
                    } else if (!user.dirty) {
                        user.valid = false;
                        user.dirty = true;
                        stack.push(user);
                    }
                }
            }
        }
    }

    class Computed {
        constructor(fn) {
            if (typeof fn !== "function") throw TypeError();
            this.fn = fn;
            this.ref = new WeakRef(this);
            this.users = new Set();
            this.sources = new Set();
        }
        get() {
            read(this);
            if (this.busy) {
                active.valid = false;
                throw TypeError();
            }
            if (this.valid) return this.value;
            for (const s of this.sources) s.users.delete(this.ref);
            this.sources.clear();
            const parent = active;
            active = this;
            this.dirty = false;
            this.valid = this.busy = true;
            try {
                const fn = this.fn;
                return this.value = fn();
            } catch (err) {
                this.valid = false;
                this.value = undefined;
                throw err;
            } finally {
                if (!this.valid && parent) parent.valid = false;
                this.busy = false;
                active = parent;
            }
        }
    }

    class Subscription {
        constructor(source, cb) {
            this.source = source;
            this.cb = cb;
            this.ref = new WeakRef(this);
            source.users.add(this.ref);
        }
        dispose() {
            queue.delete(this.ref);
            this.source?.users.delete(this.ref);
            this.source = this.cb = undefined;
        }
    }

    function watch(source, cb) {
        if (!(source instanceof State || source instanceof Computed) ||
            typeof cb !== "function") throw TypeError();
        return new Subscription(source, cb);
    }

    function flush() {
        if (active || flushing) throw TypeError();
        flushing = true;
        try {
            for (const ref of [...queue]) {
                queue.delete(ref);
                const cb = ref.deref()?.cb;
                if (cb) cb();
            }
        } finally {
            flushing = false;
        }
    }
    return { State, Computed, watch, flush };
}

function setup(native, name) {
    const { State, Computed, watch, flush } = native ? Signal : reference();
    const root = new State(0);
    let version = 0;
    if (name === "read")
        return n => {
            let sum = 0;
            for (let i = 0; i < n; i++) sum += root.get();
            return sum;
        };
    if (name === "write")
        return n => {
            for (let i = 0; i < n; i++) root.set(++version);
            return root.get();
        };
    if (name === "chain") {
        let tail = root;
        for (let i = 0; i < 100; i++) {
            const prev = tail;
            tail = new Computed(() => prev.get() + 1);
        }
        tail.get();
        return n => {
            let sum = 0;
            for (let i = 0; i < n; i++) {
                root.set(++version);
                sum += tail.get();
            }
            return sum;
        };
    }

    const fan = name === "fan";
    const subs = [];
    let sum = 0, count = 0;
    for (let i = 0; i < (fan ? 100 : 10000); i++) {
        const source = fan || i === 0 ? root : new State(0);
        const c = new Computed(() => source.get() + 1);
        c.get();
        subs.push(watch(c, () => { count++; sum += c.get(); }));
    }
    return n => {
        count = sum = 0;
        for (let i = 0; i < n; i++) {
            root.set(++version);
            flush();
        }
        if (count !== n * (fan ? subs.length : 1)) throw Error("lost invalidation");
        return sum;
    };
}
