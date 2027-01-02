// Shared workload for the native global and signal-polyfill's ES module.
// Notification only enqueues a watcher. The host pulls after set returns.
globalThis.setup = function setup(name) {
    const { State, Computed, subtle: { Watcher } } = Signal;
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
    const queue = [], bindings = [];
    const notify = function() { queue.push(this); };
    for (let i = 0; i < (fan ? 100 : 10000); i++) {
        const source = fan || i === 0 ? root : new State(0);
        const c = new Computed(() => source.get() + 1);
        c.get();
        const w = new Watcher(notify);
        w.watch(c);
        bindings.push(w);
    }
    return n => {
        let sum = 0;
        for (let i = 0; i < n; i++) {
            root.set(++version);
            if (queue.length !== (fan ? bindings.length : 1))
                throw Error("unexpected notification count");
            for (let j = 0; j < queue.length; j++) {
                const w = queue[j];
                const pending = w.getPending();
                if (pending.length !== 1) throw Error("lost invalidation");
                sum += pending[0].get();
                w.watch();
            }
            queue.length = 0;
        }
        return sum;
    };
};
