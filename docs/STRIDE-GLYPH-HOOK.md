# Prince of Stride (PCSG00491) experimental Glyph CALL — Beta 10

Based on main 4b5dcd9 (Beta 9). Only the built-in fallback for the
verified PCSG00491 01.01 main-module NID 207BF219 is specialized.
Native sites and explicitly selected custom rules retain priority.
The existing memcpy import returns to caller offset 0x1247F, not an
instruction-hook address. The special route installs only that import.

V5–V7 isolated diagnostics established the LE16 glyph sequence,
per-dialogue copy and 260-byte records. Five consecutive dialogue
pages were visually verified on hardware, including multiline and
formatting, with no crash during that short test. V7 used offset 18
for text; FFFE separates lines, FF4D skips one argument, FF4C closes
the format span and FFFB terminates the record. These are candidate
grammar rules, not a complete VM specification. The charset is
generated from JIS X 0208 codec ranges, not proprietary game assets;
3523 entries are mapped, with unverified trailing slots excluded.

Release integration copies only the latest bounded record under a
nonblocking lock in the callback. The existing local worker decodes
it and performs its normal exact/normalized/layout lookup, coalescing
rapid changes and rejecting stale queries. No new file format, broker
API, renderer, network request, diagnostic UI or test dialogue is
shipped. A rejected record invalidates pending old-line lookups.
As with generic CALL fallback, fuzzy matching is disabled; an existing
subtitle may remain displayed on an unrecognized record. Unrecognized
controls and records, speaker names and unverified glyphs are not
silently guessed. Manager lists this title as a candidate.

Host ASan/UBSan tests: identity mismatch, UTF-8 decoding, formatting,
newline, synthetic SQLite compact-layout lookup, miss, CJK render,
unknown controls, bounds and latest-only capture passed; existing
hybrid regression passed. VitaSDK ARM release build passed with prior
linker warnings. VPK VTTR00001 APP_VER 01.14, CRC and embedded payload
verification passed; broker, hook archive and icon bytes equal Beta 9.
Two dummy desktop pairing outputs exactly matched VitaSDK FSELF.
VPK SHA256 a6d54ab2bd72f6073e31f20bde217fcc2a64be9405e87cbdab89a276352a5c89.
The integrated release itself still needs actual PSV DB hit/miss,
subtitle display, named/voiced dialogue, choice and skip/long-session
validation. No index rebuild is needed. Do not load the old title
diagnostic plugin alongside the new release.
