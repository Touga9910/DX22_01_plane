"""Build shipped finisher WAVs from the existing CC0 clack and original layers.

These are production assets, generated offline. Runtime test-tone fallback is
not involved. Only the Python standard library is required to reproduce them.
"""
from array import array
import argparse
import hashlib
import json
import math
from pathlib import Path
import random
import sys
import wave

RATE = 48000
PROJECT = Path(__file__).resolve().parents[1]
SOURCE = PROJECT / 'assets/audio/combat/source/billiard_ball_clack_539854.wav'
RECIPES = (
    ('heavy', .40, .82, 'Low body impact and short explosion tail'),
    ('pierce', .30, .76, 'Fast cutting air and sharp attack'),
    ('reflection', .46, .76, 'Three accelerating billiard ricochets'),
    ('anchor', .48, .80, 'Reverse pull followed by a low locking impact'),
)


def source_samples():
    with wave.open(str(SOURCE), 'rb') as f:
        assert (f.getnchannels(), f.getsampwidth(), f.getframerate()) == (1, 2, RATE)
        values = array('h', f.readframes(f.getnframes()))
    if sys.byteorder != 'little':
        values.byteswap()
    mean = sum(values) / len(values)
    return [(x - mean) / 32768 for x in values]


def make_clip(axis, duration, peak, material):
    out = [0.] * round(duration * RATE)
    rng = random.Random('dx22-finisher-' + axis)

    def grain(at, gain, speed=1., reverse=False, length=.18):
        count = min(round(length * RATE / speed), len(out) - round(at * RATE))
        for n in range(max(0, count)):
            pos = (count - 1 - n if reverse else n) * speed
            i = int(pos)
            if i + 1 >= len(material):
                continue
            sample = material[i] + (material[i + 1] - material[i]) * (pos - i)
            fade = min(1., n / 24., (count - n) / 576.)
            out[round(at * RATE) + n] += sample * gain * fade

    if axis == 'heavy':
        grain(0., .85, .72)
        grain(.035, .28, .50)
    elif axis == 'pierce':
        grain(.018, .90, 1.40)
        grain(.044, .28, 1.75)
    elif axis == 'reflection':
        for at, gain, speed in ((0., .85, 1.), (.065, .65, 1.22), (.12, .48, 1.46)):
            grain(at, gain, speed)
    else:
        grain(0., .45, .9, reverse=True, length=.14)
        grain(.145, .95, .65)

    low_noise = phase = 0.
    for n in range(len(out)):
        t = n / RATE
        noise = rng.uniform(-1., 1.)
        low_noise += .045 * (noise - low_noise)
        if axis == 'heavy':
            phase += 2 * math.pi * (44 + 62 * math.exp(-t * 22)) / RATE
            out[n] += .30 * math.sin(phase) * math.exp(-t * 16)
            out[n] += .45 * low_noise * math.exp(-t * 19)
        elif axis == 'pierce':
            envelope = min(1., t / .012) * math.exp(-t * 32)
            out[n] += .10 * (noise - low_noise) * envelope
            phase += 2 * math.pi * (620 + 1400 * math.exp(-t * 38)) / RATE
            out[n] += .045 * math.sin(phase) * envelope
        elif axis == 'reflection':
            out[n] += .035 * (math.sin(2 * math.pi * 1240 * t) +
                              .45 * math.sin(2 * math.pi * 1860 * t)) * math.exp(-t * 13)
        else:
            pull = max(0., 1 - abs(t - .11) / .10)
            out[n] += .22 * low_noise * pull
            if t >= .145:
                age = t - .145
                phase += 2 * math.pi * (72 + 65 * math.exp(-age * 25)) / RATE
                out[n] += .24 * math.sin(phase) * math.exp(-age * 18)
    mean = sum(out) / len(out)
    out = [(x - mean) * min(1., n / 24., (len(out) - 1 - n) / 960.)
           for n, x in enumerate(out)]
    scale = peak / max(abs(x) for x in out)
    return [x * scale for x in out]


def generate(output):
    output.mkdir(parents=True, exist_ok=True)
    material = source_samples()
    manifest = dict(created_date='2026-12-02', runtime='Shipped PCM WAV; no test-tone fallback',
                    generator='tools/generate_axis_finisher_se.py',
                    source='source/billiard_ball_clack_539854.wav',
                    source_sha256=hashlib.sha256(SOURCE.read_bytes()).hexdigest(),
                    source_author='Za-Games', source_title='billiard ball clack',
                    source_page='https://freesound.org/people/Za-Games/sounds/539854/',
                    source_license='CC0 1.0 Universal',
                    additional_layers='Original deterministic filtered noise, envelopes and resonances',
                    clips=[])
    for axis, duration, peak, purpose in RECIPES:
        values = make_clip(axis, duration, peak, material)
        pcm = array('h', (round(x * 32767) for x in values))
        if sys.byteorder != 'little':
            pcm.byteswap()
        path = output / f'axis_{axis}_finisher.wav'
        with wave.open(str(path), 'wb') as f:
            f.setparams((1, 2, RATE, 0, 'NONE', 'not compressed'))
            f.writeframes(pcm.tobytes())
        manifest['clips'].append(dict(file=path.name, axis=axis, purpose=purpose,
                                     duration_seconds=duration, peak_linear=peak,
                                     sample_rate_hz=RATE, channels=1, bits_per_sample=16,
                                     sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
    (output / 'axis_finisher_manifest.json').write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    return manifest


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--output', type=Path, default=PROJECT / 'assets/audio/combat')
    args = parser.parse_args()
    print(json.dumps(generate(args.output), ensure_ascii=False, indent=2))
