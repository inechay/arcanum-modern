"""Verify the writer output of five actual, asset-free Classic window displays."""
import csv
import os
from pathlib import Path
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / 'work.csv'
    subprocess.run([exe, 'work'], check=True, stdout=subprocess.DEVNULL,
                   env={**os.environ, 'ARC_BENCH': '1', 'ARC_BENCH_FILE': str(path)})
    lines = path.read_text().splitlines()
    assert 'valid=0' in lines[0] and 'failed_uploads=00000000000000000001' in lines[0] and lines[-1]=='# end'
    frames = [r for r in csv.DictReader(lines[1:-1]) if int(r['present_id'])]
    assert len(frames)==5
    for i, (row, (w,h,pitch,area,ok)) in enumerate(zip(frames, [
            (6,4,32,24,True), (6,4,32,0,True), (1720,720,6880,0,True),
            (3440,1440,13760,0,True), (3440,1440,13760,0,False)])):
        r = {k:int(v) for k,v in row.items()}
        assert (r['width'],r['height'],r['pitch'])==(w,h,pitch) and r['format']!=0
        assert r['attempt_bytes']==w*h*4 and r['upload_bytes']==(w*h*4 if ok else 0)
        assert r['upload_errors']==int(not ok) and r['success']==1
        assert r['window_rects']==int(bool(area)) and r['window_area']==area
        assert r['world_rects']==0 and r['world_area']==0 and r['present_ns']==r['ns']-r['entry_ns']
        if i:
            assert sum(v for k,v in r.items() if k.endswith('_ns') and k!='entry_ns')==r['ns']-int(frames[i-1]['ns'])
print('PASS: dirty/padded, clean/full 1x and 2x, failed SDL upload, partitioned return intervals')
