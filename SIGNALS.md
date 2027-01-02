# Native signals

Standard `JS_NewContext` contexts install a writable, configurable,
non-enumerable `globalThis.Signal` for scripts and ES modules. The
[original request](https://github.com/jsar-project/quickjs/issues/9)
specified a provisional prototype. The API here targets the TC39
[Stage 1 proposal][stage] at [9124ed9][api]. It is experimental and can
change. The proposal README contains a typed sketch and provisional
algorithms. Its introduction and TC39's list identify Stage 1 despite
older Stage 0 text and the metadata in [spec.emu][emu]. There is no
finished ECMAScript specification for Signals.

## Late attachment and host scheduling

```js
const servings = new Signal.State(2);
const flour = new Signal.Computed(() => servings.get() * 100);
servings.set(7);

// Mount a late binding. Only the host performs rendering.
let scheduled = false;
const binding = new Signal.subtle.Watcher(() => { scheduled = true; });
binding.watch(flour);
console.log(flour.get()); // 700 on the first read

servings.set(8);
servings.set(9);

// At a host safe point, after set has returned
if (scheduled) {
    scheduled = false;
    let value;
    try {
        value = flour.get();
    } finally {
        binding.watch(); // rearm even if the pull throws
    }
    console.log(value); // 900
}

// Unmount, cancel host work and keep the page's state
binding.unwatch(flour);
scheduled = false;
```

A host such as Ink can enqueue one binding per notification. If scheduled
work might outlive a binding, cancel it or check a live token on delivery.
When several bindings share a computed, another reader can make it clean
before delivery. Pull the known binding on notification if it must update
even in this case. A watcher over many independent computeds can use
`getPending()` to select only those that still need evaluation.

**Migration from the unpublished prototype (0de6ab2).** Replace
`Signal.watch` with `new Signal.subtle.Watcher(notify)` and `watch(source)`.
Move reads and rendering out of the callback. The host owns its work queue.
There is no `Signal.flush()` or subscription handle. Call
`unwatch(source)` once on teardown in place of `dispose()`.

## Compatibility checklist

- `new Signal.State(value, options?)` supports synchronous `get()` and
  `set(value)`. Both classes default to SameValue (`Object.is`). Two NaNs
  compare equal and opposite signed zeros differ. An optional
  `equals(oldValue, newValue)` receives the signal as `this`, as in the
  [typed API][api]. An equal comparison retains the old value and identity.
  The prose also mentions passing the signal as a parameter.
- `new Signal.Computed(callback, options?)` lazily calls the callback with
  the computed as `this`. Each evaluation records an ordered set of
  synchronous reads and drops obsolete branches. Pulling a possibly stale
  result checks its sources. Unchanged intermediate results can spare
  downstream calls. A callback exception is cached and rethrown by identity
  until invalidated. Comparator failures are also saved for reads per the
  [value algorithm][value]. A new write can recover a failed state.
- Recursive computed reads throw TypeError. We record even the failing
  dependency before throwing, so a caught cycle can recover on a branch
  change. This deliberately changes the order of the first two steps of
  [Computed.get][get]. Writes during evaluation are allowed. Keep formulas
  pure to avoid order-dependent results. Recursive writes from a state's
  own comparator are rejected.
- `new Signal.subtle.Watcher(notify)` accepts a callback with the watcher
  as `this`. `watch(...signals)` adds distinct sources in order and arms
  notification without reading. `watch()` rearms. `unwatch(...signals)`
  removes sources and rejects an unwatched argument. A changed write marks
  the graph first, then synchronously invokes armed watchers in depth-first
  order before `set` returns. Each watcher fires once until rearmed. All
  callbacks run even on error. The write stands and `set` throws the single
  error or an AggregateError for multiple errors, following [State.set][set].
- `getPending()` lists directly watched dirty or checked computeds, including
  never-evaluated ones. Watching a raw state can trigger notification but
  does not add it to this list. The [Watcher algorithm][watch] mentions a
  pending computed state. Only watchers have that state, so we use checked
  as implied by the API sketch and computed state machine.
- Under `Signal.subtle`, `currentComputed()` returns the active computed or
  null. `untrack(fn)` disables tracking for the call and restores the prior
  computation on return or throw. `introspectSources` and `hasSources`
  accept a computed or watcher. `introspectSinks` and `hasSinks` accept a
  state or computed and expose only live consumers.
- Symbol-keyed options `[Signal.subtle.watched]` and
  `[Signal.subtle.unwatched]` run with the signal as `this` on first and
  last live observation, including transitive changes. This follows the
  typed API where the watch steps are ambiguous. During notification and
  lifecycle hooks, reading, writing, watching and unwatching throw even
  under `untrack`. Hook errors propagate after relinking. A multi-source
  operation finishes processing hooks and combines errors. Hook errors
  during computation can become cached failures. The draft leaves their
  treatment open.
- No AsyncContext snapshots, effect scheduler, UI dependency, syntax or
  bytecode changes. The polyfill's extra type guards are outside the sketch.
  Exact ordering of lifecycle hooks on complex graph changes and reads of
  graph metadata mid-evaluation may differ from a literal unlink/relink.
  Stable edges are reused. Dirty computations can skip obsolete inputs
  when the callback chooses a different branch.

### Differential checks

[Common tests](tests/test_signal_contract.js) run unchanged against both
implementations. [Engine tests](tests/test_signal.js) cover the native
choices above. The [reference polyfill][poly] is an experiment. We tested
the published `signal-polyfill@0.2.3` distribution separately.

| Probe | Prototype 0de6ab2 | Native now | JS 0.2.3 |
| --- | --- | --- | --- |
| Parity input 1 → 3, downstream calls including mount | 2 | 1 | 1 |
| Throwing computation, calls across two reads | 2 | 1 | 1 |
| Notify relative to return from set | later at flush | before, frozen | before, frozen |
| Computed writes a separate state | TypeError | allowed | allowed |
| Outside currentComputed | absent | null | undefined |
| Two throwing observers | flush stops at first | both, AggregateError | first only |
| State equals throws | option ignored | get throws | set throws, old value retained |
| Unwatch a different state | absent | TypeError | ignored |
| Caught cycle then branch switch, notifications and two values | 1, 42, 42 | 1, 42, 42 | 0, -1, 42 |

## Embedding and lifetime

See `signals()` and `signal_realms()` in [api-test.c](api-test.c). Use
`JS_CallConstructor` with a `JS_NewCFunction` notification callback.
Keep the watcher, source and any cached methods alive. Use `JS_Call` with
the watcher as receiver for `watch`, `getPending` and `unwatch`. Let the
callback mark pending host work. Pull values and rearm outside notification.
Check exceptions, cancel host work on unmount and release owned values with
`JS_FreeValue`. Keep native callback data valid until detached.

The public C API suffices for observation and cleanup. The engine installs
three native classes in standard contexts and stores the two hook symbols
per context. Tracking and frozen state are per runtime, including when
contexts share signals. Separate runtimes are isolated. No host opaque
slots, public ABI changes, raw-context installation or engine jobs are
required.

A consumer retains its sources. Reverse links retain consumers only on
paths to a watcher. Explicitly unwatch even if the last external watcher
handle is going away. The collector traces these live edges, stored values,
errors and callbacks. Unreachable cycles can be collected without invoking
JS from finalizers. Topology changes check upstream reachability so even a
cycle loses its strong reverse links on last unwatch.

Invalidation walks reachable links iteratively, including weak links to
unobserved computeds and already dirty paths that might have rearmed
watchers. This can make writes costly even without live observers. Duplicate
detection scans the source list, so building a very wide read or watch set
can take quadratic time. Nested evaluations use the ordinary stack limit.
The 10,000-node regression primes and reads the chain incrementally.

[stage]: https://github.com/tc39/proposals/blob/442c38c9d02aafadd1e2cb43416c777427adf121/stage-1-proposals.md#L91
[api]: https://github.com/tc39/proposal-signals/blob/9124ed91b24bb02ff7408b2fcf5abb6e18b095d7/README.md#L210-L309
[emu]: https://github.com/tc39/proposal-signals/blob/9124ed91b24bb02ff7408b2fcf5abb6e18b095d7/spec.emu
[set]: https://github.com/tc39/proposal-signals/blob/9124ed91b24bb02ff7408b2fcf5abb6e18b095d7/README.md#L478-L496
[get]: https://github.com/tc39/proposal-signals/blob/9124ed91b24bb02ff7408b2fcf5abb6e18b095d7/README.md#L549-L559
[watch]: https://github.com/tc39/proposal-signals/blob/9124ed91b24bb02ff7408b2fcf5abb6e18b095d7/README.md#L604-L632
[value]: https://github.com/tc39/proposal-signals/blob/9124ed91b24bb02ff7408b2fcf5abb6e18b095d7/README.md#L645-L668
[poly]: https://github.com/proposal-signals/signal-polyfill/blob/958ad56b92e321b84673a42c3d16109f72209017/src/wrapper.ts

## Reproduction

Measured on Apple M6 arm64, macOS 27.0, Apple Clang 21.0.0, CMake 4.5.1
and Ninja, Release (`-O3 -DNDEBUG`). Run from the repository root.
The standalone benchmark driver uses the allocator size API on macOS
or Linux. npm is only needed to obtain the optional comparison package.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j6
make test
build/api-test
build/lre-test
git submodule update --init --checkout --depth 1 test262
make test262

cmake -S . -B build/asan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DQJS_ENABLE_ASAN=ON -DQJS_ENABLE_UBSAN=ON
cmake --build build/asan -j6
build/asan/api-test
build/asan/run-test262 -c tests.conf
build/asan/run-test262 -m -c test262.conf -a

mkdir -p build/signal-reference
(cd build/signal-reference && npm pack signal-polyfill@0.2.3 --ignore-scripts \
  && tar -xzf signal-polyfill-0.2.3.tgz)
ref=build/signal-reference/package/dist/index.js
cat "$ref" tests/test_signal_contract.js > build/contract.mjs
build/qjs tests/test_signal_contract.js
build/qjs build/contract.mjs
cc -O3 -DNDEBUG -I. tests/bench_signal.c build/libqjs.a -lm -o build/bench_signal
build/bench_signal "$ref"
```

Release and sanitizer runs passed the 61 local tests (6 exclusions) and
API tests. Test262 at `d5e73fc` reported the same 97 known errors in 80,017
tests as master `ab7d98b`, with 4,963 excluded and 6,282 skipped.
This checks for regressions in existing features. Signals coverage comes
from the JS and C tests above.

### Graph performance

The [driver](tests/bench_signal.c) evaluates a single [workload](tests/bench_signal.js)
in fresh runtimes in the same executable. In the JS run the distribution's
module-local `Signal` shadows the native global. A 4 MiB runtime stack
allows 100 nested computations in both implementations. Each case warms
up for 100 iterations. The harness checks matching checksums and the
workload checks notification and pending counts.

Medians of five process CPU samples (`clock()`), in ns per operation.
Setup, explicit GC, rendering and external I/O are excluded. Fan-out and
sparse cases include JS array enqueue, drain, `getPending()`, pull and
rearm for one watcher per affected binding. Each binding has a computed
depending on a state. The fan shares a single state. The chain pulls
directly without a watcher. The harness measures no frame or DOM work.

| Operation | Iterations/sample | JS ns | Native ns | Native JS→C / C→JS |
| --- | ---: | ---: | ---: | ---: |
| State read | 1,000,000 | 91.5 | 14.8 | 1 / 0 |
| Changed write | 1,000,000 | 177.8 | 17.0 | 1 / 0 |
| Update 100 dependents | 1,000 | 196,726 | 18,059 | 401 / 200 |
| Update a chain of 100 | 1,000 | 58,445 | 3,096 | 102 / 100 |
| Update one of 10,000 bindings | 50,000 | 2,455.6 | 211.3 | 5 / 2 |

Crossings are **estimates** from method and callback counts. Each sparse
update calls `set`, `getPending`, two getters and `watch`, and invokes
notify and compute. The polyfill has zero crossings at this API boundary.
Counts omit built-ins, the driver's one C→JS call per sample and the final
checksum read per write sample. Other JS designs can perform differently.

Measured graph setup deltas from `JS_ComputeMemoryUsage` after GC, in
bytes. Pairs are **JS / native**. Total includes allocator rounding.
JS object and property storage is the `obj_size + prop_size` subset.
The last column **estimates** private native payload within that total
using Clang record layouts (168 bytes per node or watcher, 64 per edge).
For example, the sparse case has 30,000 nodes and 20,000 edges. The JS
version has no private signal structs. Its built-ins use native storage.

| Case | Total | JS objects and properties | Native payload |
| --- | ---: | ---: | ---: |
| Read | 1,232 / 544 | 448 / 208 | 168 |
| Write | 1,280 / 592 | 448 / 208 | 168 |
| Fan-out | 195,168 / 95,504 | 152,776 / 32,120 | 46,568 |
| Chain | 94,608 / 55,376 | 75,752 / 21,216 | 23,368 |
| Sparse | 27,239,264 / 12,358,048 | 22,720,816 / 4,160,816 | 6,320,000 |

Measured malloc, calloc and realloc calls via `JS_NewRuntime2`. Setup
includes the case factory. Run counts cover all five samples together.
Counters cover the QuickJS allocator, excluding stack storage.

| Case | Setup JS / native | Run JS / native |
| --- | ---: | ---: |
| Read | 30 / 9 | 0 / 0 |
| Write | 31 / 10 | 0 / 0 |
| Fan-out | 7,902 / 1,348 | 14,520,000 / 1,500,000 |
| Chain | 3,835 / 918 | 0 / 0 |
| Sparse | 1,150,052 / 160,054 | 8,250,000 / 750,000 |

The proposal-style queue and pending arrays cost three allocator calls
per notified native binding here. The earlier flush benchmark allocated
nothing in its timed loops. Its host protocol and JS comparison were
different, so those timings are not directly comparable. Neither graph
measurement includes the fixed startup cost or polyfill compilation.

### Cost even when unused

Build the CLI twice with the Release settings above. For the baseline,
extract `git archive ab7d98b127bde421692b83f2252300721c297abe` into a
separate directory and build there. Compare `wc -c build/qjs`,
`strip -o build/qjs.stripped build/qjs`, `wc -c build/qjs.stripped`
and `build/qjs -qd`. On this machine the CLI grew from 1,124,176 to
1,141,520 bytes (+17,344). Stripped size grew from 1,055,888 to
1,072,440 bytes (+16,552). Mach-O alignment affects this delta.
Idle CLI allocation grew from 100,592 to 103,440 bytes (+2,848 and 42
more live blocks). Runtime and context structures grew from 528 to 544
and 584 to 592 bytes respectively.
