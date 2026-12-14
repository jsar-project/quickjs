import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { WASI } from 'node:wasi';

// WASI supplies the CLI, while the host resolves local dates as in a browser.
process.env.TZ = 'America/New_York';
const code = `
    function check(ms, expected) {
        const actual = new Date(ms).toISOString();
        if (actual !== expected)
            throw new Error(actual + " != " + expected);
    }
    // Valid times just after the spring and fall transitions.
    check(+new Date(2026, 2, 8, 3, 30, 0, 123), "2026-03-08T07:30:00.123Z");
    check(Date.parse("2026-11-01T02:30:00"), "2026-11-01T07:30:00.000Z");
    // Move through the gap and choose the earlier instant in the overlap.
    check(Date.parse("2026-03-08T02:30:00"), "2026-03-08T07:30:00.000Z");
    check(new Date(2026, 10, 1).setHours(1, 30), "2026-11-01T05:30:00.000Z");
    // Explicit offsets and UTC fields bypass local conversion.
    check(Date.parse("2026-11-01T01:30:00-05:00"), "2026-11-01T06:30:00.000Z");
    check(Date.UTC(2026, 2, 8, 3, 30), "2026-03-08T03:30:00.000Z");
`;
const wasi = new WASI({ version: 'preview1', args: ['qjs', '-e', code] });
const { instance } = await WebAssembly.instantiate(await readFile(process.argv[2]), {
    wasi_snapshot_preview1: wasi.wasiImport,
    env: {
        rquickjs_browser_date_now_us: () => BigInt(Date.now()) * 1000n,
        rquickjs_browser_hrtime_ns: () => process.hrtime.bigint(),
        rquickjs_browser_local_to_utc: ms => new Date(1970, 0, 1, 0, 0, 0, ms).getTime(),
    },
});
assert.equal(wasi.start(instance), 0);
