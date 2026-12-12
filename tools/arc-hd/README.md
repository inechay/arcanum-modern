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

## Offline 2× pilot (Linux/macOS, Python 3.10+, build tree only)
`python3 build/source-plan/arc-hd.py build STORE ROOT MODULE nearest SPEC --owned-local`
requires local-use rights. Use a new private STORE outside ROOT, not a game or package directory.
SPEC is a local JSON array, e.g. `[["strip",[["art/a.art","<sha256>@art/a.art"]]]]`.
Use independent target witnesses as for plan. One group per complete action or static strip;
list adjoining ordinary static members left-to-right. `corners` uses compatible equal-height,
identical-palette strip neighbours; `chart` is restricted to the authored synthetic test.
Pilot limits: 8 groups, 4096 images, 16 MiB decoded per image, 64 MiB total. One worker.
Build resumes completed groups and prints VERSION. Replace build with verify or activate to
recheck exact deterministic bytes and current winners. Only activate commits STORE/active
(JSON [current, previous?]); this does not change game settings. Rollback uses the same arguments
with the prior recipe/spec. To transfer privately, copy VERSION/ and VERSION.json (external
receipt) to a private store with empty .arc-hd-store marker, never copy active; verify on target.
`python3 build/source-plan/arc-hd.py uninstall STORE VERSION` removes only that managed version.
Uninstalling the current version returns to Classic. No game files or results belong in git.
