import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { WASI } from 'node:wasi';

// The host only supplies offsets for known instants. QuickJS resolves local dates.
const module = await WebAssembly.compile(await readFile(process.argv[2]));
const helpers = `
    function check(ms, expected) {
        const actual = new Date(ms).toISOString();
        if (actual !== expected)
            throw new Error(actual + " != " + expected);
    }
`;

async function run(zone, code) {
    process.env.TZ = zone;
    const wasi = new WASI({ version: 'preview1', args: ['wasm-date', helpers + code] });
    const instance = await WebAssembly.instantiate(module, {
        wasi_snapshot_preview1: wasi.wasiImport,
        env: {
            rquickjs_browser_date_now_us: () => BigInt(Date.now()) * 1000n,
            rquickjs_browser_hrtime_ns: () => process.hrtime.bigint(),
            browser_offset_seconds: (_, seconds) => -60 * new Date(Number(seconds) * 1000).getTimezoneOffset(),
        },
    });
    assert.equal(wasi.start(instance), 0, zone);
}

await run('America/New_York', `
    // Valid times just after the spring and fall transitions.
    check(+new Date(2026, 2, 8, 3, 30, 0, 123), "2026-03-08T07:30:00.123Z");
    check(Date.parse("2026-11-01T02:30:00"), "2026-11-01T07:30:00.000Z");
    // Move through the gap and choose the earlier instant in the overlap.
    check(Date.parse("2026-03-08T02:30:00"), "2026-03-08T07:30:00.000Z");
    check(new Date(2026, 10, 1).setHours(1, 30), "2026-11-01T05:30:00.000Z");
    // Explicit offsets and UTC fields bypass local conversion.
    check(Date.parse("2026-11-01T01:30:00-05:00"), "2026-11-01T06:30:00.000Z");
    check(Date.UTC(2026, 2, 8, 3, 30), "2026-03-08T03:30:00.000Z");
    if (new Date("2026-03-08T06:59:59Z").getHours() !== 1 ||
        new Date("2026-03-08T07:00:00Z").getHours() !== 3)
        throw new Error("wrong local hour across spring transition");
`);

await run('Australia/Lord_Howe', `
    check(Date.parse("2026-10-04T02:15:00"), "2026-10-03T15:45:00.000Z");
    check(Date.parse("2026-04-05T01:45:00"), "2026-04-04T14:45:00.000Z");
`);

await run('Pacific/Apia', `
    check(Date.parse("2011-12-30T12:30:00"), "2011-12-30T22:30:00.000Z");
`);

await run('Asia/Shanghai', `
    check(new Date(2026, 0, 1), "2025-12-31T16:00:00.000Z");
`);
