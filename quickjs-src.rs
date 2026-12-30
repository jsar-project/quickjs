//! Use as a Cargo build dependency to fetch a pinned revision of QuickJS.
//! The embedder selects compiler flags and compiles the C sources once.

/// Directory containing quickjs.h, quickjs.c, dtoa.c, libregexp.c and libunicode.c.
pub const SOURCE_DIR: &str = env!("CARGO_MANIFEST_DIR");
