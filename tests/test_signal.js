import * as std from "qjs:std";
import { assert, assertThrows } from "./assert.js";

const { State, Computed, watch, flush } = Signal;

assertThrows(TypeError, () => State(1));
assertThrows(TypeError, () => new Computed(1));
assertThrows(TypeError, () => watch({}, () => {}));
assertThrows(TypeError, () => watch(new State(), null));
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

{
    const flag = new State(true), a = new State(2), b = new State(7);
    let reads = 0, pulls = 0;
    const select = new Computed(() => {
        reads++;
        return flag.get() ? a.get() : b.get();
    });
    const left = new Computed(() => select.get() + 1);
    const right = new Computed(() => select.get() * 2);
    const total = new Computed(() => left.get() + right.get() + left.get());
    const sub = watch(total, () => { pulls++; total.get(); });
    assert(reads, 0);
    assert(total.get(), 10);
    assert(reads, 1);
    flag.set(false);
    b.set(8);
    assert(reads, 1);
    // A direct pull before delivery must not cancel the queued diamond.
    // It also bounds callback nesting on instrumented debug builds.
    assert(select.get(), 8);
    assert(pulls, 0);
    flush();
    assert(pulls, 1);
    assert(total.get(), 34);
    a.set(3);
    flush();
    assert(reads, 2);
    assert(pulls, 1);
    sub.dispose();
}

{
    const servings = new State(2);
    const flour = new Computed(() => servings.get() * 100);
    const seen = [];
    const first = watch(flour, () => seen.push("old"));
    assert(flour.get(), 200);
    servings.set(7);
    const second = watch(flour, () => seen.push(flour.get()));
    assert(flour.get(), 700);
    first.dispose();
    first.dispose();
    flush();
    assert(seen.length, 0);
    servings.set(8);
    servings.set(9);
    assert(seen.length, 0);
    flush();
    assert(seen.join(), "900");
    second.dispose();
    assert(flour.get(), 900);
}

{
    const s = new State(0);
    const bad = new Computed(() => {
        if (!s.get()) throw Error("retry");
        return s.get();
    });
    const outer = new Computed(() => {
        try { return bad.get(); } catch { return -1; }
    });
    assertThrows(Error, () => bad.get());
    assert(outer.get(), -1);
    let count = 0;
    const sub = watch(bad, () => { count++; });
    s.set(4);
    flush();
    assert(count, 1);
    assert(outer.get(), 4);
    sub.dispose();

    const loop = new State(true);
    const a = new Computed(() => loop.get() ? b.get() : s.get());
    const b = new Computed(() => a.get());
    assertThrows(TypeError, () => a.get());
    loop.set(false);
    assert(b.get(), 4);
    assertThrows(TypeError, () => new Computed(() => s.set(99)).get());
    assertThrows(TypeError, () => new Computed(flush).get());
    assert(s.get(), 4);
    s.set(5);
    assert(b.get(), 5);
}

{
    // The failed read is still a dependency, even when the innermost
    // computation catches the cycle and returns a fallback.
    const flag = new State(true);
    const a = new Computed(() => flag.get() ? b.get() : 42);
    let calls = 0, attempts = 0;
    const b = new Computed(() => {
        attempts++;
        try { return a.get(); } catch { return -1; }
    });
    const sub = watch(b, () => calls++);
    for (let i = 1; i <= 10; i++) {
        flag.set(true);
        assert(a.get(), -1);
        const before = attempts;
        assert(a.get(), -1);
        assert(attempts, before + 1);
        flag.set(false);
        std.gc();
        flush();
        flush();
        assert(calls, i);
        assert(b.get(), 42);
        assert(a.get(), 42);
    }
    flag.set(true);
    assert(a.get(), -1);
    flag.set(false);
    sub.dispose();
    std.gc();
    flush();
    assert(calls, 10);
}

{
    const s = new State(0);
    const seen = [];
    const a = watch(s, () => {
        seen.push("a");
        a.dispose();
        b.dispose();
        assertThrows(TypeError, flush);
        std.gc();
        throw Error("stop");
    });
    const b = watch(s, () => seen.push("b"));
    const c = watch(s, () => {
        seen.push(s.get());
        if (s.get() === 1) s.set(2);
    });
    s.set(1);
    assertThrows(Error, flush);
    assert(seen.join(), "a");
    flush();
    assert(seen.join(), "a,1");
    flush();
    assert(seen.join(), "a,1,2");
    c.dispose();
}

{
    // A throwing callback can queue itself again and remove the last
    // observer from the original batch. The marker must still detach.
    const s = new State(0);
    const seen = [];
    const first = watch(s, () => {
        seen.push(s.get());
        if (s.get() === 1) {
            last.dispose();
            s.set(2);
            std.gc();
            assertThrows(TypeError, flush);
            throw Error("retry delivery");
        }
    });
    const last = watch(s, () => seen.push("disposed"));
    s.set(1);
    assertThrows(Error, flush);
    assert(seen.join(), "1");
    flush();
    assert(seen.join(), "1,2");
    first.dispose();
    flush();
}

{
    const s = new State(0);
    let last = s;
    // Build incrementally to exercise iterative invalidation independently
    // of the platform stack limit for nested JS callbacks.
    const chain = [];
    for (let i = 0; i < 10000; i++) {
        const prev = last;
        last = new Computed(() => prev.get() + 1);
        chain.push(last);
        assert(last.get(), i + 1);
    }
    let calls = 0;
    const sub = watch(last, () => calls++);
    s.set(1);
    flush();
    assert(calls, 1);
    for (const item of chain) item.get();
    assert(last.get(), 10001);
    sub.dispose();
}

{
    const s = new State(0);
    let calls = 0;
    for (let i = 1; i <= 500; i++) {
        const c = new Computed(() => { std.gc(); return s.get(); });
        const sub = watch(c, () => calls++);
        assert(c.get(), i - 1);
        s.set(i);
        sub.dispose();
        std.gc();
        flush();
    }
    // The source itself can die before the dependent in cycle collection.
    (() => {
        const source = new State();
        const c = new Computed(() => source.get());
        const sub = watch(c, () => calls++);
        c.get();
        source.set(sub);
    })();
    std.gc();
    flush();
    assert(calls, 0);
    // Discard a cycle with a pending subscription and a still-live source.
    (() => {
        const c = new Computed(() => [c, s.get()]);
        const sub = watch(c, () => { calls++; sub.dispose(); });
        c.get();
        s.set(501);
    })();
    std.gc();
    flush();
    assert(calls, 0);
    assert(s.get(), 501);
}
