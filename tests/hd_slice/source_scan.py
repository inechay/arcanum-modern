"""One disposable family: actual TIG mounts/header vs the offline WorldEd planner."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from test_worlded import archive

planner, probe = map(lambda arg: str(Path(arg).resolve()), sys.argv[1:])
key = 'art/unit.art'
sha = lambda b: hashlib.sha256(b).hexdigest()

def art(rotations, value, action=-1, slots=(0, 1, 2, 3), broken=False):
    flags = 1 if rotations == 1 else 0
    data = struct.pack('<3I4IiI', flags, 12, 8, *(p in slots for p in range(4)), action, 2)
    run = bytes([0x83, value]) if broken else bytes([4, value])
    data += bytes(32) + struct.pack('<8I', *([2 * len(run)] * 8)) + bytes(32)
    cells = [(r, f) for r in range(rotations) for f in range(2)]
    return (data + bytes(1024 * len(slots)) +
            b''.join(struct.pack('<3I4i', 2, 2, len(run), -3-r, 7, f, -4) for r, f in cells) +
            run * len(cells))

with tempfile.TemporaryDirectory(prefix='arc-hd-synthetic-') as tmp:
    root = Path(tmp)
    (root/'synthetic-726-only').write_bytes(b'7')
    def dat(path, data):
        path = root/path
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(archive([(r'art\unit.art', data, True)]))

    def cmd(mode, *entries, ok=True):
        p = subprocess.run([planner, mode, root, 'Arcanum', 'unit-pilot', *entries],
                           capture_output=True, text=True, timeout=10)
        if ok:
            assert p.returncode == 0, p.stderr
            return json.loads(p.stdout)
        assert p.returncode and not p.stdout, (p.returncode, p.stdout, p.stderr)
        return p.stderr

    def winner(data, rotations, action, palettes, origin):
        native = subprocess.run([probe], cwd=root, text=True, capture_output=True, timeout=10)
        assert native.returncode == 0, native.stderr
        receipt, native_action = native.stdout.split()
        digest, winner_path = receipt.split('@', 1)
        assert winner_path == origin
        assert (digest, int(native_action)) == (sha(data), action)
        plan = cmd('plan', r'ART\Unit.Art', receipt)
        assert plan['runtime_verified'] and plan['family'] == 'unit-pilot'
        (r,) = plan['resources']
        assert (r['art_path'], r['path_sha256'], r['source_sha256'], r['source_kind']) == (key, sha(key.encode()), digest, 'loose' if origin.endswith('.art') else 'archive')
        assert r['source_location'] == origin
        assert (r['action_frame'], r['fps'], r['rotations'], r['frames_per_rotation'], r['palettes']) == (action, 12, rotations, 2, palettes)
        assert r['frames'] == [dict(rotation=d, frame=f, logical_size=[2,2], anchor=[-3-d,7], offset=[f,-4])
                               for d in range(rotations) for f in range(2)]
        return receipt

    one, eight = art(1, 1, 1, (0, 3)), art(8, 2)
    dat('tig.dat', one)
    dat('arcanum1.dat', one)
    dat('modules/Arcanum.dat', one)
    dat('modules/Arcanum.patch2', eight)
    path = root/'modules/Arcanum/art/unit.art'
    path.parent.mkdir(parents=True)
    old = winner(eight, 8, -1, [0,1,2,3], 'modules/Arcanum.patch2')
    loose = art(1, 3, 1, (0, 3))
    path.write_bytes(eight)  # Identical member bytes, legitimately winning loose layer.
    winner(eight, 8, -1, [0,1,2,3], 'modules/Arcanum/art/unit.art')
    assert 'Runtime winner mismatch' in cmd('plan', key, old, ok=False)
    path.write_bytes(loose)
    winner(loose, 1, 1, [0,3], 'modules/Arcanum/art/unit.art')
    assert 'Runtime winner mismatch' in cmd('plan', key, old, ok=False)
    assert not cmd('scan', key)['runtime_verified']
    alias = path.with_name('Unit.art')
    alias.write_bytes(loose)
    observed = subprocess.check_output([probe], cwd=root, text=True).split()[0]
    assert 'Ambiguous' in cmd('plan', key, observed, ok=False)
    path.unlink()  # A single different spelling in a higher layer remains valid.
    winner(loose, 1, 1, [0,3], 'modules/Arcanum/art/Unit.art')
    alias.rename(path)
    path.write_bytes(art(1, 1, broken=True))
    assert 'truncated binary' in cmd('plan', key, subprocess.check_output([probe], cwd=root, text=True).split()[0], ok=False).lower()
    path.unlink()
    winner(eight, 8, -1, [0,1,2,3], 'modules/Arcanum.patch2')
    # TIG ignores patch numbers beyond its limit; WorldEd indexes them. No fallback.
    for inactive in (eight, loose):  # Equal bytes first; then change ONLY the inactive patch.
        dat('modules/Arcanum.patch10', inactive)
        assert subprocess.check_output([probe], cwd=root, text=True).split()[0] == old
        assert 'Runtime winner mismatch' in cmd('plan', key, old, ok=False)
    (root/'modules/Arcanum.patch10').unlink()
    # Real manual-UAP hotfix precedence: incomplete activation ignored, complete wins.
    dat('Arcanum5.dat', one)
    hot = 'modern-ui/uap-hotfix/en/active/'
    dat(hot+'Arcanum8.dat', loose)
    dat(hot+'Arcanum.PATCH8', loose)
    winner(eight, 8, -1, [0,1,2,3], 'modules/Arcanum.patch2')
    (root/hot/'ready').write_bytes(b'1.1.0-en-1\n')
    active = winner(loose, 1, 1, [0,3], hot+'Arcanum.PATCH8')
    sibling = path.with_name('a.art')
    sibling.write_bytes(one)
    other = subprocess.check_output([probe, 'art/a.art'], cwd=root, text=True).split()[0]
    both = cmd('plan', key, active, 'art/a.art', other)
    assert [r['art_path'] for r in both['resources']] == ['art/a.art', key]
    assert 'mismatch' in cmd('plan', 'art/a.art', other, key, old, ok=False)
    assert 'Duplicate' in cmd('plan', key, old, r'ART\UNIT.ART', old, ok=False)
    cmd('plan', '../unit.art', old, ok=False)
    cmd('plan', key, sha(eight), ok=False)  # Bare bytes are not a mount witness.
    cmd('plan', key, ok=False)
print('PASS: independent TIG winners/header, changed/unsupported overlays, family fail-closed, RLE, palettes and stored geometry')
