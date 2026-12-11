"""Synthetic capture protocol and decision-table checks, no game data or clock changes."""
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location("aa", Path(__file__).resolve().parents[2]/"tools/bench/compare.py")
aa = importlib.util.module_from_spec(spec)
spec.loader.exec_module(aa)
NS = aa.NS


class Comparison(unittest.TestCase):
    def test_distribution(self):
        data = aa.metrics([10_000_000]*98+[20_000_000,30_000_000], 100)
        self.assertEqual((data["p50_ms"],data["p95_ms"],data["p99_ms"],data["max_ms"]), (10,10,20,30))
        self.assertEqual((data["missed_slots"],data["late_pct"]), (3,2))
        self.assertAlmostEqual(data["miss_pct"], 300/103)
        for hz, d in [(None,[10]), (100,[1,10_000_000])]:
            self.assertIsNone(aa.metrics(d,hz)["missed_slots"])

    def test_driver(self):
        self.assertEqual(len(aa.PLAN["logical"])*len(aa.PLAN["scenes"]), 15)
        self.assertEqual(len(aa.cues("pan")), 16)
        self.assertEqual(len(aa.cues("roof-hover")), 31)
        self.assertIn(("1:attack",None), aa.cues("combat"))
        route = dict(scene="transition", tolerance_ms=500, expected={k:k for k,_ in aa.cues("transition")})
        stamps = [1,6,7,8,9,10,20]
        obs = [[k,t*NS,k] for (k,_),t in zip(aa.cues("transition"),stamps)]
        self.assertEqual(aa.checkpoints(route, {"observations":obs}, 3)["1:interactive"], 10*NS+3)
        obs[-1][1] -= 1
        with self.assertRaises(ValueError):
            aa.checkpoints(route, {"observations":obs}, 3)

    def test_complete_pairs(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            route = root/"route.json"
            expected = {k:"private target" for k,_ in aa.cues("dialogue")}
            cfg = dict(scene="dialogue",logical="1720x720",entry="short",expected=expected,
                       tolerance_ms=500,fixed_hz=100,settings_sha256="0"*64)
            route.write_text(json.dumps(cfg))
            cols = "ns loop_id present_id path success upload_bytes".split()
            cols += [s+"_ns" for s in "other ui services sim autosave camera iso main_display late world window scroll move upload final present".split()]
            dirs = []
            for n in range(10):
                folder=root/str(n); folder.mkdir(); dirs.append(folder)
                off=100+n; receipt=dict(mode="manual",route=aa.digest(route),binary="1"*64,settings="0"*64,
                    observations=[[k,off+(31+t)*NS,v] for (k,t),v in zip(aa.cues("dialogue"),expected.values())],
                    manifest=aa.digest(aa.MANIFEST))
                (folder/"markers.json").write_text(json.dumps(receipt))
                header=f"# v=2 valid=1 drops=0 failed_presents=0 failed_uploads=0 io_error=0 build=test config=1720x720 flags=0 clock=SDL_GetTicksNS sync_sdl=1 sync_mono={off+1}\n"
                body = ",".join(cols)+"\n"
                for i,(t,path) in enumerate([(0,0),(31,2),(32,2),(33,3),(88,2),(91,2),(92,2)]):
                    body += f"{t*NS},1,{i},{path},{1 if i else -1},"+",".join(["12"]+["0"]*16)+"\n"
                trace=folder/"trace.csv"; trace.write_text(header+body+"# end\n")
            result = aa.compare(route,dirs,2)
            self.assertEqual((result["runs"][0]["n"],result["runs"][0]["p99_ms"]), (2,3000))
            self.assertEqual(result["summary"]["p99_ms"]["max_abs_paired_noise"], 0)
            self.assertNotIn("private target",json.dumps(result))
            with self.assertRaises(ValueError):
                aa.compare(route,dirs[:-1]+dirs[:1],2)
            for bad in [header.replace("drops=0","drops=1")+body+"# end\n", header+body]:
                trace.write_text(bad)
                with self.assertRaises(ValueError):
                    aa.run(folder,route,cfg,2)
            receipt["observations"][0][2]="wrong hit"
            with self.assertRaises(ValueError):
                aa.checkpoints(cfg,receipt,0)


if __name__ == "__main__":
    unittest.main()
