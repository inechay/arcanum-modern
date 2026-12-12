# arc-hd: offline source planning
Build with `cmake -S tools/worlded -B build/source-plan && cmake --build build/source-plan --target arc-hd`.
No game, GUI, network or new library is needed. The tool reads explicit family members in place through
WorldEd; it never extracts files, writes to an install, creates images or changes game settings.

`arc-hd scan ROOT MODULE FAMILY ART [ART...]` prints **unverified** metadata only.
`arc-hd plan ROOT MODULE FAMILY ART SHA256@ORIGIN [ART SHA256@ORIGIN...]` requires an independent observation
of each canonical path: exact uncompressed byte hash and winning archive or loose file (install-relative,
case-preserving). Ambiguous sibling names or redirected components refuse the family.
Do not use the scanner's own output as its witness. A missing witness, disagreement or malformed member
rejects the entire family with no output. No automatic alternate-source lookup. The cross-machine
identity is the canonical path plus the bytes' SHA-256, not an absolute filename.
Both commands return one JSON object. The stored frame table applies to every listed palette slot;
no mirrored directions, interpolated frames, palette colours or pixels are emitted. This is a local
plan, not a v1 pack manifest. Limit: 64 selected members, 32768 stored frames and 64 Mi indexed samples
per invocation. `tests/hd_slice/source_scan.py` creates all of its own assets; its TIG probe runs
only inside the generated fixture. Never use that test mount harness on a player's installation.
