import importlib.util
import json
import os
from pathlib import Path
import tempfile
import time
import unittest

spec = importlib.util.spec_from_file_location("exporter", Path(__file__).with_name("gt3-exporter.py"))
exporter = importlib.util.module_from_spec(spec)
spec.loader.exec_module(exporter)


class ExporterTest(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.path = Path(self.directory.name) / "snapshot.json"
        self.snapshot = {key: 0 for key in (*exporter.COUNTERS, *exporter.GAUGES)}
        self.snapshot.update(version=1, pid=os.getpid(), frame_seconds=0.1, frame_samples=4,
                             frame_buckets=[0, 1, 2, 3, 4, 4, 4], frames=5)

    def save(self):
        self.path.write_text(json.dumps(self.snapshot))

    def test_live_counter_histogram_and_process(self):
        self.save()
        result = exporter.render(self.path)
        self.assertIn("gt3_game_up 1", result)
        self.assertIn("gt3_frames_total 5", result)
        self.assertIn('gt3_frame_seconds_bucket{le="+Inf"} 4', result)
        self.assertIn("gt3_frame_seconds_count 4", result)
        self.assertIn("gt3_process_cpu_seconds_total", result)

    def test_stale_snapshot_drops_series(self):
        self.save()
        result = exporter.render(self.path, now=time.time() + 6)
        self.assertIn("gt3_game_up 0", result)
        self.assertNotIn("gt3_frames_total", result)

    def test_missing_and_partial_snapshot(self):
        self.assertIn("gt3_game_up 0", exporter.render(self.path))
        self.path.write_text('{"version":')
        self.assertIn("gt3_game_up 0", exporter.render(self.path))

    def test_invalid_values_and_histogram(self):
        for field, value in (("frames", float("nan")), ("pid", -1),
                             ("frame_buckets", [4, 3, 2, 1, 0, 0, 0])):
            with self.subTest(field=field):
                original = self.snapshot[field]
                self.snapshot[field] = value
                self.save()
                self.assertIn("gt3_game_up 0", exporter.render(self.path))
                self.snapshot[field] = original

    def test_dead_process_drops_series(self):
        self.snapshot["pid"] = 2147483647
        self.save()
        self.assertIn("gt3_game_up 0", exporter.render(self.path))


if __name__ == "__main__":
    unittest.main()
