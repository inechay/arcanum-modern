"""Actual TIG repository order, entirely synthetic member bytes."""
from pathlib import Path
import os, subprocess, sys, tempfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from test_worlded import archive

probe=str(Path(sys.argv[1]).resolve())
with tempfile.TemporaryDirectory() as tmp:
    os.chdir(tmp)
    for repo in ('base','patch'): Path(repo,'art').mkdir(parents=True)
    def run(want,*roots,swap=False):
        p=subprocess.check_output([probe,*roots],env=dict(os.environ,**({'HD_TEST_SWAP_FILE':'1'} if swap else {})))
        assert p==want,(want,p)
    stem=Path('base/art/unit.art'); stem.write_bytes(b'a')
    run(b'a','base'); Path('base/art/UNIT.ART').write_bytes(b'b'); run(b'-','base')
    Path('patch/art/unit.art').write_bytes(b'c'); run(b'c','base','patch')
    Path('base/art/UNIT.ART').unlink(); Path('new').write_bytes(b'd'); run(b'-','base',swap=True)
    entry=('art/unit.art',b'e',True); dat=Path('a.dat')
    dat.write_bytes(archive([entry])); run(b'e','base','a.dat'); run(b'c','a.dat','patch')
    dat.write_bytes(archive([entry,('ART/UNIT.ART',b'f',False)])); run(b'-','base','a.dat')
print('PASS: source stamps, changed file, loose/DAT ambiguity and cross-repository priority')
