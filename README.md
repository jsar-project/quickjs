# ⚡️ QuickJS - A mighty JavaScript engine

## Overview

QuickJS is a small and embeddable JavaScript engine. It aims to support the latest
[ECMAScript] specification.

This project is a _fork_ of the [original QuickJS project] by Fabrice Bellard and Charlie Gordon, after it went dormant, with the intent of reigniting its development.

## Getting started

Head over to the [project website] for instructions on how to get started and more
documentation.

## Freestanding WebAssembly

When building with `RQUICKJS_WASM_FREESTANDING`, provide the following
`env` imports in the host. Existing hosts need to add `rquickjs_browser_local_to_utc`
alongside the two clock imports when upgrading.

```js
const env = {
    rquickjs_browser_date_now_us: () => BigInt(Date.now()) * 1000n,
    rquickjs_browser_hrtime_ns: () => BigInt(Math.floor(performance.now() * 1e6)),
    rquickjs_browser_local_to_utc: ms => new Date(1970, 0, 1, 0, 0, 0, ms).getTime(),
};
```

The conversion takes the number of milliseconds from local midnight on
January 1, 1970 computed by ECMAScript `MakeDate` and returns UTC milliseconds.
Both values use `f64`. Passing the count as a calendar field lets the host
resolve skipped and repeated local times. For the reverse conversion,
`localtime_r` supplies the offset at a known instant in `tm_gmtoff`.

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
