// Also run this file in the same module as signal-polyfill (SIGNALS.md).
// These checks use only the common API and no host-specific scheduling.
(function({ State, Computed, subtle }) {
    function check(ok, name) {
        if (!ok) throw Error(name);
    }
    const { Watcher, currentComputed, untrack } = subtle;
    const s = new State(2);
    const flour = new Computed(() => s.get() * 100);
    s.set(7);
    check(flour.get() === 700, "late read");

    let runs = 0, pulls = 0, errors = 0;
    const parity = new Computed(function() {
        runs++;
        check(this === parity && currentComputed() === this, "receiver");
        return s.get() % 2;
    });
    const next = new Computed(() => { pulls++; return parity.get(); });
    check(runs === 0 && next.get() === 1, "lazy");
    s.set(9);
    check(next.get() === 1 && runs === 2 && pulls === 1, "prune");

    let last;
    const bad = new Computed(() => { errors++; s.get(); throw Error(); });
    for (let i = 0; i < 2; i++) {
        try { bad.get(); } catch (e) {
            if (i) check(last === e, "same exception");
            last = e;
        }
    }
    check(errors === 1 && last, "cache exception");

    const log = [];
    const w = new Watcher(function() {
        check(this === w, "watcher receiver");
        log.push("notify");
        try { untrack(() => s.get()); } catch { log.push("frozen"); }
    });
    w.watch(next);
    s.set(10);
    log.push("after");
    s.set(11);
    check(log.join() === "notify,frozen,after", "synchronous and coalesced");
    check(w.getPending()[0] === next, "pending");
    check(next.get() === 1 && !w.getPending().length, "pull");
    w.watch();
    s.set(12);
    check(log.length === 5, "rearm");
    w.unwatch(next);
    check(!subtle.hasSinks(s), "release");
    const other = new State(0);
    const writer = new Computed(() => { other.set(1); return other.get(); });
    check(writer.get() === 1, "write inside computation");
})(Signal);
