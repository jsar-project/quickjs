# Native signals

Every standard `JS_NewContext` has a writable, configurable, non-enumerable
`globalThis.Signal`. The same example works in a script and an ES module.

```js
const servings = new Signal.State(2);
const flour = new Signal.Computed(() => servings.get() * 100);
servings.set(7);
flour.get(); // 700 on the first read

const binding = Signal.watch(flour, () => console.log(flour.get()));
servings.set(8);
servings.set(9);
Signal.flush(); // logs 900 once
binding.dispose();
```

## Contract

- State reads and writes are synchronous. SameValue (`Object.is`) suppresses
  redundant writes, including NaN to NaN. Opposite signed zeros differ.
- Computations run on demand, synchronously, with no arguments. Their
  successful results are cached. Each evaluation replaces its read set.
  Only synchronous reads count, even if the callback returns a promise.
  Cyclic reads, writes during evaluation and recursive delivery throw
  TypeError. A failed computation retries on the next read. Reads before a
  throw still allow invalidation, and catching a failed child read leaves
  the parent uncached. This includes a caught cyclic read. The back edge
  remains live until reevaluation, so switching branches can notify both
  participants and break the cycle.
- `watch(source, callback)` accepts either class. Keep the returned handle
  alive. Watching performs no read or initial delivery. Read a computed
  once when mounting to discover dependencies. An invalidation means the
  value *may* change. Pull it again to rearm the computed, even if another
  update arrives before rendering. A late subscriber sees the current
  value on read and receives no past invalidations.
- `flush()` delivers one batch for the watcher's realm. Each pending
  subscription gets one zero-argument call. A callback can write, read or
  dispose. Newly queued entries wait for another flush. An exception
  propagates and leaves undelivered entries queued. Order across branches
  is unspecified. `dispose()` is idempotent and cancels pending delivery.
- No setter calls a watcher or queues a job. The host chooses when to flush
  and may defer rendering again. There is no frame scheduler or effect API.

## Embedding and lifetime

The existing C API suffices for observation. Cache the namespace and its
`watch` and `flush` functions with `JS_GetPropertyStr`. Pass the signal and a
`JS_NewCFunction` callback to `JS_Call` on `watch`. Keep its returned JSValue,
call `flush` once at a safe point, and pull with `get` in the callback or
later. On unmount call `dispose` and release the handle with `JS_FreeValue`.
Check exceptions and release all owned values before destroying the runtime.
See `signals()` in [api-test.c](api-test.c) for a working example. A host
can wrap its own data with a finalizer or use function data. Native pointers
must remain valid until delivery is canceled.

An external class can implement the graph, SameValue, marking and disposal
using public APIs. Installing it automatically in standard contexts requires
an initialization hook. This implementation reserves three class IDs,
installs the namespace in `JS_NewContext`, keeps the active computation
and a batch marker on the runtime, and gives each context a pending list.
While linked, the marker blocks nested delivery across contexts. It is
unlinked on both normal return and exceptions. See `signal_realms()` in
[api-test.c](api-test.c) for a shared state with two independent queues.
It leaves the embedder's opaque slots, job queue, raw-context intrinsics,
public ABI, syntax and bytecode format alone.

Consumers own their sources. The collector traces those references, cached
values, callbacks and subscription realms. Reverse links and pending entries
are weak. Finalization unlinks them without running JS, even in cycles.
Invalidation is iterative and skips already dirty nodes. Evaluation reuses
detached edge storage. Duplicate read detection scans the current read set,
so a single very wide computation can take quadratic time to build.
Nested callback evaluation still consumes the normal JS and native stacks.
The 10,000-node regression primes and reads the chain incrementally.

## Reproduction

Measured on Apple M6 arm64, macOS 27.0, Apple Clang 21.0.0 and CMake 4.5,
Release (`-O3 -DNDEBUG`). Run from the repository root. The benchmark
driver uses the platform allocator size API on macOS or Linux.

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

cc -O3 -DNDEBUG -I. tests/bench_signal.c build/libqjs.a -lm -o build/bench_signal
build/bench_signal
```

Both implementations run in the same executable in fresh runtimes with
a 4 MiB stack limit. The [JS reference](tests/bench_signal.js) uses
SameValue, dynamic read sets, weak reverse links, lazy dirty propagation,
batched notifications and disposal. Dead weak entries are pruned on use.
Each implementation warms up for 100 iterations. The driver checks matching
checksums and the JS workload checks delivery counts. Results are medians
of five process CPU samples (`clock()`), in ns per operation. Graph setup,
explicit GC, rendering and host I/O are outside the timed loops.

| Operation | Iterations/sample | JS ns | Native ns | Native JS→C / C→JS |
| --- | ---: | ---: | ---: | ---: |
| State read | 1,000,000 | 30.9 | 14.4 | 1 / 0 |
| Changed state write | 1,000,000 | 51.0 | 15.6 | 1 / 0 |
| Write, flush and pull 100 dependents | 1,000 | 75,212 | 4,969 | 202 / 200 |
| Write and pull a 100-node chain | 1,000 | 51,786 | 4,747 | 102 / 100 |
| Write, flush and pull one of 10,000 bindings | 50,000 | 1,305.9 | 76.7 | 4 / 2 |

Crossings are **estimates** from the call graph per operation, counting
signal methods and callback entries. The JS implementation has zero at this
API boundary. These counts exclude engine internals such as Set, WeakRef,
Object.is and iterators, the driver's one C→JS call per sample and a final
checksum read per write sample. This comparison measures one JS design.
Its Set and iterator allocations matter, and a specialized JS graph could
perform differently. No inference about frame time follows from these data.

Measured graph setup deltas from `JS_ComputeMemoryUsage` after GC, in bytes.
Pairs are **JS / native**. Total includes allocator rounding and all engine
allocations. JS object and property storage is the `obj_size + prop_size`
subset. The last column **estimates** private native signal storage using
Clang record layouts (88 bytes per node or subscription, 48 per edge)
and graph counts. It is already included in total. The reference has no
private signal structs, though its ordinary JS built-ins use native memory.

| Case | Total | JS objects and properties | Native payload |
| --- | ---: | ---: | ---: |
| Read | 2,512 / 704 | 1,312 / 416 | 88 |
| Write | 2,560 / 752 | 1,312 / 416 | 88 |
| Fan-out | 176,288 / 92,224 | 98,368 / 42,416 | 27,288 |
| Chain | 114,208 / 44,336 | 65,152 / 21,424 | 13,688 |
| Sparse | 19,881,040 / 11,078,064 | 11,682,160 / 5,200,712 | 3,600,000 |

Measured malloc, calloc and realloc calls via `JS_NewRuntime2`. Setup
includes the case factory. Run counts cover all five samples together.
The counters cover the QuickJS allocator, excluding stack storage.

| Case | Setup JS / native | Run JS / native |
| --- | ---: | ---: |
| Read | 93 / 15 | 0 / 0 |
| Write | 94 / 16 | 0 / 0 |
| Fan-out | 4,936 / 1,846 | 5,700,000 / 0 |
| Chain | 3,407 / 924 | 5,035,000 / 0 |
| Sparse | 550,133 / 210,052 | 7,250,000 / 0 |

### Cost even when unused

Build both revisions with the same Release command above and run
`wc -c build/qjs`, `strip -o build/qjs.stripped build/qjs`,
`wc -c build/qjs.stripped` and `build/qjs -qd`. Compared with
`ab7d98b127bde421692b83f2252300721c297abe`, the CLI grew from 1,124,176
to 1,141,456 bytes (+17,280). Stripped size grew from 1,055,888 to
1,072,432 bytes (+16,544). Mach-O alignment affects this delta.
The idle CLI's reported allocation grew from 100,592 to 102,240 bytes
(+1,648 and 25 additional live blocks). The runtime structure grew
from 528 to 552 bytes, including the batch marker. This fits in the
same allocator size class here. The benchmark excludes the fixed
startup cost for both implementations.
