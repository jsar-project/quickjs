import * as std from "qjs:std";
import { assert, assertThrows } from "./assert.js";

const { State, Computed, subtle } = Signal;
const { Watcher, untrack, currentComputed, watched, unwatched,
        introspectSources, introspectSinks, hasSources, hasSinks } = subtle;

assertThrows(TypeError, () => State(1));
assertThrows(TypeError, () => new Computed(1));
assertThrows(TypeError, () => new Watcher(null));
assertThrows(TypeError, () => Watcher(() => {}));
assertThrows(TypeError, () => State.prototype.get.call(new Computed(() => 1)));
assertThrows(TypeError, () => Computed.prototype.get.call(new State()));
assertThrows(TypeError, () => State.prototype.set.call({}));
class Counter extends State {}
assert(new Counter(5).get(), 5);

{
    const s = new State(NaN);
    let calls = 0;
    const c = new Computed(() => { calls++; return s.get(); });
    assert(calls, 0);
    assert(c.get(), NaN);
    s.set(NaN);
    assert(c.get(), NaN);
    assert(calls, 1);
    s.set(0);
    assert(s.get(), 0);
    assert(c.get(), 0);
    s.set(-0);
    assert(c.get(), -0);
    assert(calls, 3);
    const o = {};
    s.set(o);
    assert(c.get() === o);
    s.set(o);
    assert(c.get() === o);
    assert(calls, 4);
}

// Calling a computed only when an immediate input changed matters even
// when an indirect dependency scheduled a notification.
{
    const s = new State(1);
    let n = 0, m = 0, calls = 0;
    const parity = new Computed(() => { n++; return s.get() % 2; });
    const c = new Computed(() => { m++; return parity.get(); });
    const w = new Watcher(() => calls++);
    w.watch(c);
    assert(n, 0);
    assert(c.get(), 1);
    s.set(3);
    assert(calls, 1);
    assert(w.getPending()[0] === c);
    assert(c.get(), 1);
    assert(n, 2);
    assert(m, 1);
    assert(w.getPending().length, 0);
    w.watch();
    s.set(4);
    assert(c.get(), 0);
    assert(m, 2);
    w.unwatch(c);
}

{
    let stateThis, computedThis, equalsThis;
    const s = new State(1, {
        equals(a, b) { stateThis = this; return a % 2 === b % 2; }
    });
    s.set(3);
    assert(stateThis === s);
    assert(s.get(), 1);
    const c = new Computed(function() {
        computedThis = this;
        assert(currentComputed() === this);
        return { value: s.get() };
    }, {
        equals(a, b) { equalsThis = this; return a.value < 5 && b.value < 5; }
    });
    const first = c.get();
    s.set(2);
    assert(first === c.get());
    assert(computedThis === c && equalsThis === c);
    s.set(7);
    assert(c.get().value, 7);
    assert(currentComputed(), null);
    assertThrows(TypeError, () => new State(1, { equals: 1 }));
    assertThrows(TypeError, () => new Computed(() => 0, { [watched]: 1 }));
}

{
    const flag = new State(true), a = new State(2), b = new State(7);
    let reads = 0, calls = 0;
    const select = new Computed(() => {
        reads++;
        return flag.get() ? a.get() : b.get();
    });
    const left = new Computed(() => select.get() + 1);
    const right = new Computed(() => select.get() * 2);
    const total = new Computed(() => left.get() + right.get() + left.get());
    const w = new Watcher(() => calls++);
    w.watch(total);
    assert(reads, 0);
    assert(total.get(), 10);
    const inputs = introspectSources(total);
    assert(inputs.length, 2);
    assert(inputs[0] === left && inputs[1] === right);
    assert(hasSinks(a) && !hasSinks(b));
    flag.set(false);
    b.set(8);
    assert(reads, 1);
    assert(calls, 1);
    assert(total.get(), 34);
    assert(!hasSinks(a) && hasSinks(b));
    w.watch();
    a.set(3);
    assert(calls, 1);
    assert(reads, 2);
    w.unwatch(total);
    assert(!hasSinks(b) && hasSources(total));
}

{
    const servings = new State(2);
    const flour = new Computed(() => servings.get() * 100);
    const seen = [];
    const first = new Watcher(() => seen.push("old"));
    first.watch(flour);
    assert(flour.get(), 200);
    servings.set(7);
    const second = new Watcher(() => seen.push("live"));
    second.watch(flour);
    assert(flour.get(), 700);
    first.unwatch(flour);
    assert(seen.join(), "old");
    servings.set(8);
    servings.set(9);
    assert(seen.join(), "old,live");
    assert(second.getPending()[0] === flour);
    assert(flour.get(), 900);
    second.watch();
    servings.set(10);
    assert(seen.join(), "old,live,live");
    second.unwatch(flour);
    assert(flour.get(), 1000);
}

{
    const s = new State(0);
    let runs = 0;
    const bad = new Computed(() => {
        runs++;
        if (!s.get()) throw Error("retry");
        return s.get();
    });
    let error;
    try { bad.get(); } catch (e) { error = e; }
    assert(error instanceof Error);
    try { bad.get(); } catch (e) { assert(error === e); }
    const outer = new Computed(() => {
        try { return bad.get(); } catch { return -1; }
    });
    assert(outer.get(), -1);
    assert(runs, 1);
    assert(currentComputed(), null);
    s.set(4);
    assert(outer.get(), 4);
    assert(runs, 2);

    const loop = new State(true);
    const a = new Computed(() => loop.get() ? b.get() : s.get());
    const b = new Computed(() => a.get());
    assertThrows(TypeError, () => a.get());
    loop.set(false);
    assert(b.get(), 4);
    const writer = new Computed(() => {
        s.set(s.get() + 1);
        return s.get();
    });
    assert(writer.get(), 5);
    assert(writer.get(), 5);
    assert(b.get(), 5);
}

{
    const flag = new State(true);
    const a = new Computed(() => flag.get() ? b.get() : 42);
    let calls = 0, attempts = 0;
    const b = new Computed(() => {
        attempts++;
        try { return a.get(); } catch { return -1; }
    });
    const w = new Watcher(() => calls++);
    w.watch(b);
    assert(a.get(), -1);
    assert(a.get(), -1);
    assert(attempts, 1);
    flag.set(false);
    assert(calls, 1);
    assert(b.get(), 42);
    assert(a.get(), 42);
    w.watch();
    flag.set(true);
    assert(a.get(), -1);
    w.unwatch(b);
    assert(!hasSinks(flag) && !hasSinks(a) && !hasSinks(b));
}

{
    const s = new State(0), t = new State(0);
    const c = new Computed(() => s.get() + t.get());
    let count = 0;
    const w = new Watcher(function() {
        assert(this === w);
        count++;
        std.gc();
        assertThrows(TypeError, () => s.get());
        assertThrows(TypeError, () => c.get());
        assertThrows(TypeError, () => untrack(() => s.set(0)));
        assertThrows(TypeError, () => w.watch());
        assertThrows(TypeError, () => w.unwatch(s));
    });
    w.watch(s, c, t, s);
    assert(introspectSources(w).length, 3);
    assert(c.get(), 0);
    s.set(1);
    assert(count, 1);
    t.set(2);
    assert(count, 1);
    assert(w.getPending().length, 1);
    assert(w.getPending()[0] === c);
    assert(c.get(), 3);
    assert(w.getPending().length, 0);
    w.watch();
    t.set(4);
    assert(count, 2);
    w.unwatch(t, c);
    assertThrows(TypeError, () => w.unwatch(s, t));
    assert(hasSources(w));
    w.unwatch(s);
    assert(!hasSources(w));
    assertThrows(TypeError, () => w.watch(s, {}));
    assert(!hasSources(w));
}

{
    const s = new State(0);
    const log = [];
    const a = new Watcher(() => { log.push("a"); throw "one"; });
    const b = new Watcher(() => { log.push("b"); throw "two"; });
    a.watch(s);
    b.watch(s);
    let error;
    try { s.set(1); } catch (e) { error = e; }
    assert(error instanceof AggregateError);
    assert(error.errors.join(), "one,two");
    assert(log.join(), "a,b");
    assert(s.get(), 1);
    a.unwatch(s);
    b.watch();
    try { s.set(2); } catch (e) { error = e; }
    assert(error, "two");
    b.unwatch(s);
}

{
    const a = new State(1), b = new State(2);
    let runs = 0;
    const c = new Computed(function() {
        runs++;
        const n = untrack(() => {
            assert(currentComputed(), null);
            return a.get();
        });
        try { untrack(() => { throw 1; }); } catch {}
        assert(currentComputed() === this);
        return n + b.get();
    });
    assert(c.get(), 3);
    a.set(4);
    assert(c.get(), 3);
    assert(runs, 1);
    b.set(5);
    assert(c.get(), 9);
    assert(introspectSources(c)[0] === b);
    assert(!hasSinks(b));
    assertThrows(TypeError, () => introspectSources(a));
    assertThrows(TypeError, () => introspectSinks({}));
}

{
    const log = [];
    const flag = new State(true);
    const s = new State(1, {
        [watched]() {
            assert(this === s);
            log.push("+");
            assertThrows(TypeError, () => s.get());
        },
        [unwatched]() { log.push("-"); }
    });
    const c = new Computed(() => flag.get() ? s.get() : 0, {
        [watched]() { log.push("c+"); },
        [unwatched]() { log.push("c-"); }
    });
    const w = new Watcher(() => {}), w2 = new Watcher(() => {});
    w.watch(c);
    c.get();
    w2.watch(c);
    assert(introspectSinks(s)[0] === c);
    assert(introspectSinks(c).length, 2);
    s.set(2);
    c.get();
    w.unwatch(c);
    assert(log.join(), "c+,+");
    flag.set(false);
    c.get();
    w2.unwatch(c);
    assert(log.join(), "c+,+,-,c-");
}

{
    const s = new State(0);
    let last = s;
    const chain = [];
    for (let i = 0; i < 10000; i++) {
        const prev = last;
        last = new Computed(() => prev.get() + 1);
        chain.push(last);
        assert(last.get(), i + 1);
    }
    let calls = 0;
    const w = new Watcher(() => calls++);
    w.watch(last);
    s.set(1);
    assert(calls, 1);
    for (const item of chain) item.get();
    assert(last.get(), 10001);
    w.unwatch(last);
    assert(!hasSinks(s));
}

{
    const s = new State(0);
    let calls = 0;
    for (let i = 1; i <= 500; i++) {
        const c = new Computed(() => s.get());
        const w = new Watcher(() => calls++);
        w.watch(c);
        assert(c.get(), i - 1);
        w.unwatch(c);
        s.set(i);
        std.gc();
    }
    assert(calls, 0);
    // A live source keeps the observer alive until explicit unwatch.
    (() => {
        const c = new Computed(() => s.get());
        const w = new Watcher(() => calls++);
        w.watch(c);
        c.get();
    })();
    std.gc();
    s.set(501);
    assert(calls, 1);
    const c = introspectSinks(s)[0];
    introspectSinks(c)[0].unwatch(c);
    assert(!hasSinks(s));
    std.gc();
}

// An independent read can settle a whole checked branch before delivery.
{
    const s = new State(0);
    const parity = new Computed(() => s.get() % 2);
    const a = new Computed(() => parity.get());
    const b = new Computed(() => a.get());
    let calls = 0;
    const w = new Watcher(() => calls++);
    w.watch(b);
    assert(w.getPending()[0] === b);
    assert(b.get(), 0);
    s.set(2);
    w.watch();
    s.set(4);
    assert(calls, 2);
    assert(w.getPending()[0] === b);
    assert(parity.get(), 0);
    assert(w.getPending().length, 0);
    w.unwatch(b);
}

{
    const failure = Error("comparison");
    const s = new State(1, { equals() { throw failure; } });
    const w = new Watcher(() => {});
    w.watch(s);
    s.set(2);
    assert(w.getPending().length, 0);
    for (let i = 0; i < 2; i++) {
        let caught;
        try { s.get(); } catch (e) { caught = e; }
        assert(caught === failure);
    }
    s.set(3);
    assert(s.get(), 3);
    w.unwatch(s);
    const src = new State(1);
    let receiver, tracking, runs = 0;
    const c = new Computed(() => src.get(), {
        equals() {
            receiver = this;
            tracking = currentComputed();
            runs++;
            throw failure;
        }
    });
    assert(c.get(), 1);
    src.set(2);
    for (let i = 0; i < 2; i++) {
        let caught;
        try { c.get(); } catch (e) { caught = e; }
        assert(caught === failure);
    }
    assert(receiver === c && tracking === null);
    assert(runs, 1);
    src.set(3);
    assert(c.get(), 3);
}

// Hook errors must not leave a multi-source watch half processed.
{
    const options = {
        [watched]() { throw 1; },
        [unwatched]() { throw 2; }
    };
    const s = new State(1, options), t = new State(2, options);
    const w = new Watcher(() => {});
    assertThrows(AggregateError, () => w.watch(s, t));
    assert(hasSinks(s) && hasSinks(t));
    assertThrows(AggregateError, () => w.unwatch(s, t));
    assert(!hasSinks(s) && !hasSinks(t));
    assert(s.get(), 1);
}
