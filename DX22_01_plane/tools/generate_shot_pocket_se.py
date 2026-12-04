"""Export short cue/fall WAVs from the project's existing CC0 billiard clack.

No download or runtime synthesis is involved. These are processed ball-material
cues, not recordings claimed to be an actual cue strike or pocket recording.
"""
from array import array
import argparse
import hashlib
import json
from pathlib import Path
import sys
import wave

RATE = 48000
PROJECT = Path(__file__).resolve().parents[1]
SOURCE = PROJECT / 'assets/audio/combat/source/billiard_ball_clack_539854.wav'
SOURCE_SHA256 = 'e2e14a8910278f3559d5f0a86d8e098fb8d7c4f78bc7221e9e93d2beaa9064e7'
RECIPES = (
    ('cue_shot', .080, .55, 'Short dry cue strike, scaled by actual launch speed',
     'One 1.12x-speed clack grain, 0.25 ms attack and 10 ms decay fade'),
    ('pocket_drop', .240, .66, 'Physical ball fall for accepted enemy/player pocket feedback',
     'Three muted clack grains at 0/40/115 ms, 0.92/0.58/0.74x speed; '
     'one-pole low-pass coefficients 0.18/0.07/0.12; 12 ms final fade'),
)


def source_samples(source):
    if hashlib.sha256(source.read_bytes()).hexdigest() != SOURCE_SHA256:
        raise ValueError('Billiard source SHA differs from the existing CC0 source manifest')
    with wave.open(str(source), 'rb') as stream:
        if (stream.getnchannels(), stream.getsampwidth(), stream.getframerate()) != (1, 2, RATE):
            raise ValueError('Expected the existing 48 kHz / 16-bit / mono source')
        values = array('h', stream.readframes(stream.getnframes()))
    if sys.byteorder != 'little':
        values.byteswap()
    mean = sum(values) / len(values)
    return [(x - mean) / 32768 for x in values]


def make_clip(name, duration, peak, material):
    out = [0.] * round(duration * RATE)

    def grain(at, gain, speed, duration, low_pass=1.):
        count = min(round(duration * RATE), len(out) - round(at * RATE))
        filtered = 0.
        for index in range(count):
            position = index * speed
            left = int(position)
            if left + 1 >= len(material):
                break
            sample = material[left] + (material[left + 1] - material[left]) * (position - left)
            filtered += low_pass * (sample - filtered)
            fade = min(1., index / 12., (count - 1 - index) / 480.)
            out[round(at * RATE) + index] += filtered * gain * fade

    if name == 'cue_shot':
        grain(0., 1., 1.12, duration)
    else:
        grain(0., .30, .92, .100, .18)
        grain(.040, 1., .58, .180, .07)
        grain(.115, .20, .74, .100, .12)
    mean = sum(out) / len(out)
    fade_count = round((.010 if name == 'cue_shot' else .012) * RATE)
    out = [(value - mean) * min(1., index / 12., (len(out) - 1 - index) / fade_count)
           for index, value in enumerate(out)]
    scale = peak / max(abs(value) for value in out)
    return [value * scale for value in out]


def generate(output, source=SOURCE):
    material = source_samples(source)  # Fail before creating any output for an unknown source.
    output.mkdir(parents=True, exist_ok=True)
    manifest = dict(created_date='2026-12-03',
        runtime='Shipped PCM WAV; no runtime synthesis or test-tone fallback',
        generator='tools/generate_shot_pocket_se.py',
        source='source/billiard_ball_clack_539854.wav', source_sha256=SOURCE_SHA256,
        source_author='Za-Games', source_title='billiard ball clack',
        source_page='https://freesound.org/people/Za-Games/sounds/539854/',
        source_license='CC0 1.0 Universal',
        source_license_url='https://creativecommons.org/publicdomain/zero/1.0/',
        source_origin='Existing public HQ MP3 preview decoded and resampled to PCM; no new download',
        source_preview_sha256='8fba3f6faccc03d06ac6fa7f1a3e496b7dba18468364082526a9b8b52af0950d',
        processing='DC removal, linear time resampling, gain/envelope and optional low-pass only',
        status='Human audition pending; signal and playback diagnostics are not an audition', clips=[])
    for name, duration, peak, purpose, method in RECIPES:
        values = make_clip(name, duration, peak, material)
        pcm = array('h', (round(value * 32767) for value in values))
        if sys.byteorder != 'little':
            pcm.byteswap()
        path = output / (name + '.wav')
        with wave.open(str(path), 'wb') as stream:
            stream.setparams((1, 2, RATE, 0, 'NONE', 'not compressed'))
            stream.writeframes(pcm.tobytes())
        manifest['clips'].append(dict(file=path.name, purpose=purpose, method=method,
            duration_seconds=duration, peak_linear=peak, sample_rate_hz=RATE, channels=1,
            bits_per_sample=16, sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
    (output / 'shot_pocket_manifest.json').write_text(
        json.dumps(manifest, ensure_ascii=True, indent=2) + '\n', encoding='utf-8')
    return manifest


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--output', type=Path, default=PROJECT / 'assets/audio/combat')
    args = parser.parse_args()
    print(json.dumps(generate(args.output), ensure_ascii=True, indent=2))
