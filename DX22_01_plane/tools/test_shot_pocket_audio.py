from array import array
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
import wave

from generate_shot_pocket_se import generate, SOURCE, SOURCE_SHA256

ASSETS = Path(__file__).resolve().parents[1] / 'assets/audio/combat'


def read_pcm(path):
    with wave.open(str(path), 'rb') as stream:
        if (stream.getnchannels(), stream.getsampwidth(), stream.getframerate()) != (1, 2, 48000):
            raise AssertionError('Expected 48 kHz / 16-bit / mono PCM')
        pcm = array('h', stream.readframes(stream.getnframes()))
    if sys.byteorder != 'little':
        pcm.byteswap()
    return [value / 32768 for value in pcm]


class ShotPocketAudioTests(unittest.TestCase):
    def test_exports_match_shipped_assets_and_repeat_exactly(self):
        with tempfile.TemporaryDirectory(prefix='caromino_shot_pocket_') as directory:
            root = Path(directory)
            first = generate(root)
            before = {clip['file']: (root / clip['file']).read_bytes() for clip in first['clips']}
            second = generate(root)
            self.assertEqual(first, second)
            for name, data in before.items():
                self.assertEqual(data, (root / name).read_bytes())
                self.assertEqual(data, (ASSETS / name).read_bytes())
            self.assertNotEqual(before['cue_shot.wav'], before['pocket_drop.wav'])

    def test_brief_cues_have_headroom_clean_ends_and_different_envelopes(self):
        clips = {}
        for name, duration, peak in (('cue_shot.wav', .080, .55), ('pocket_drop.wav', .240, .66)):
            values = clips[name] = read_pcm(ASSETS / name)
            self.assertEqual(len(values), round(duration * 48000))
            self.assertAlmostEqual(max(abs(x) for x in values), peak, delta=.001)
            self.assertEqual(values[0], 0.)
            self.assertEqual(values[-1], 0.)
            self.assertLess(abs(sum(values) / len(values)), .002)
            self.assertGreater(sum(x*x for x in values), .01)
        cue, pocket = clips['cue_shot.wav'], clips['pocket_drop.wav']
        center = lambda xs: sum(i*x*x for i,x in enumerate(xs)) / sum(x*x for x in xs) / 48000
        self.assertGreater(center(pocket), center(cue) + .020)
        high_frequency = lambda xs: sum((b-a)**2 for a,b in zip(xs,xs[1:])) / sum(x*x for x in xs)
        self.assertLess(high_frequency(pocket), high_frequency(cue))
        self.assertLess(max(range(len(cue)), key=lambda i: abs(cue[i])) / 48000, .010)

    def test_manifest_preserves_recording_source_and_processing(self):
        manifest = json.loads((ASSETS / 'shot_pocket_manifest.json').read_text(encoding='utf-8'))
        self.assertEqual(hashlib.sha256(SOURCE.read_bytes()).hexdigest(), SOURCE_SHA256)
        self.assertEqual(manifest['source_sha256'], SOURCE_SHA256)
        self.assertEqual(manifest['source_author'], 'Za-Games')
        self.assertEqual(manifest['source_license'], 'CC0 1.0 Universal')
        self.assertIn('MP3 preview', manifest['source_origin'])
        self.assertIn('audition pending', manifest['status'])
        for clip in manifest['clips']:
            self.assertEqual(hashlib.sha256((ASSETS / clip['file']).read_bytes()).hexdigest(), clip['sha256'])
            self.assertTrue(clip['method'])

    def test_unknown_source_is_rejected_without_export(self):
        with tempfile.TemporaryDirectory(prefix='caromino_shot_pocket_bad_') as directory:
            root = Path(directory)
            altered = root / 'altered.wav'
            data = bytearray(SOURCE.read_bytes())
            data[-10] ^= 1
            altered.write_bytes(data)
            output = root / 'rejected'
            with self.assertRaises(ValueError):
                generate(output, altered)
            self.assertFalse(output.exists())


if __name__ == '__main__':
    unittest.main()
