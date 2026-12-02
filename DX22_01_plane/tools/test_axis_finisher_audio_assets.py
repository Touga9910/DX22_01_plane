"""Validate shipped assets and reproducibility without starting the game."""
from array import array
import hashlib
import json
import math
from pathlib import Path
import tempfile
import unittest
import wave

from generate_axis_finisher_se import PROJECT, RECIPES, generate


class AxisFinisherAssetsTests(unittest.TestCase):
    def test_formal_wavs_have_distinct_bounded_non_silent_pcm(self):
        folder = PROJECT / 'assets/audio/combat'
        manifest = json.loads((folder / 'axis_finisher_manifest.json').read_text(encoding='utf-8'))
        hashes = set()
        for clip in manifest['clips']:
            path = folder / clip['file']
            hashes.add(hashlib.sha256(path.read_bytes()).hexdigest())
            self.assertEqual(clip['sha256'], hashlib.sha256(path.read_bytes()).hexdigest())
            with wave.open(str(path), 'rb') as f:
                self.assertEqual((f.getnchannels(), f.getsampwidth(), f.getframerate()), (1, 2, 48000))
                samples = array('h', f.readframes(f.getnframes()))
            self.assertAlmostEqual(len(samples) / 48000, clip['duration_seconds'])
            self.assertGreater(max(abs(x) for x in samples), 20000)
            self.assertLessEqual(max(abs(x) for x in samples), round(.83 * 32767))
            rms = math.sqrt(sum((x / 32768) ** 2 for x in samples) / len(samples))
            self.assertGreater(rms, .01)
            self.assertEqual(samples[0], 0)
            self.assertEqual(samples[-1], 0)
        self.assertEqual(len(hashes), len(RECIPES))

    def test_offline_generator_reproduces_shipped_wavs(self):
        folder = PROJECT / 'assets/audio/combat'
        with tempfile.TemporaryDirectory(prefix='dx22-axis-se-') as temporary:
            output = Path(temporary)
            manifest = generate(output)
            for clip in manifest['clips']:
                self.assertEqual((output / clip['file']).read_bytes(), (folder / clip['file']).read_bytes())


if __name__ == '__main__':
    unittest.main()
