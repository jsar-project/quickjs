# ⚡️ QuickJS - A mighty JavaScript engine

## Overview

QuickJS is a small and embeddable JavaScript engine. It aims to support the latest
[ECMAScript] specification.

This project is a _fork_ of the [original QuickJS project] by Fabrice Bellard and Charlie Gordon, after it went dormant, with the intent of reigniting its development.

## Getting started

Head over to the [project website] for instructions on how to get started and more
documentation.

## Signals

Standard contexts expose `Signal.State`, `Signal.Computed` and
`Signal.subtle.Watcher` in scripts and modules. This experimental API
tracks the TC39 Stage 1 draft. See [Native signals](SIGNALS.md) for
compatibility notes, host scheduling, cleanup and benchmark results.

## Runtime host hooks

An embedder can override the wall clock for `Date`, the monotonic clock for
`performance`, or the local time zone independently on each runtime. Install
the hooks before creating contexts so the performance clock keeps the same origin.

```c
JSHostHooks hooks = { 0 };
hooks.timezone_offset_seconds = my_offset_at;
JS_SetHostHooks(rt, &hooks, opaque);
```

The runtime copies the table and borrows `opaque`. Omitted hooks use platform
defaults. Pass `NULL` for the table to restore all defaults.

`my_offset_at(opaque, unix_seconds)` returns seconds east of UTC at that instant.
QuickJS chooses the earlier instant for a repeated time and advances skipped
times by the size of the gap. See the [Wasm embedder](tests/wasm-date.c) and
[JavaScript host](tests/wasm-date.mjs) for an example using the host's `Date`.

## Zephyr

QuickJS can use Zephyr's libc and native synchronization primitives, including 64-bit Atomics on
targets without lock-free 64-bit instructions. The [Zephyr example](examples/zephyr/README.md)
builds and runs the engine directly on the `mps2/an385` QEMU board.

## Authors

[@bnoordhuis], [@saghul], and many more [contributors].

[ECMAScript]: https://tc39.es/ecma262/
[original QuickJS project]: https://bellard.org/quickjs
[@bnoordhuis]: https://github.com/bnoordhuis
[@saghul]: https://github.com/saghul
[contributors]: https://github.com/quickjs-ng/quickjs/graphs/contributors
[project website]: https://quickjs-ng.github.io/quickjs/
