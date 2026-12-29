"""Cadence parity, live framing and speech controls. Uses synthetic data only."""
from pathlib import Path
import os
import subprocess
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'engine/training'))
from check_filter import check, check_input, check_mute

build = Path(sys.argv[1]).resolve()
# ONNX Runtime reference points for GigaEdge quality48 from CADENCE.md,
# produced with the original 32/16 ms configuration and the cut disabled.
i = np.arange(768*20)
x = ((i*811 % 65536)-32768)//20 + ((i*271 % 65536)-32768)//8
x[:768*3] //= 10
x[8*768:11*768] = 0
x[12*768:] *= 2
raw = (x.astype('f')/32768).tobytes()
samples = subprocess.check_output([build/'upstream-reference', '1', '--original'], input=raw)
out = np.frombuffer(samples, '<f4').reshape(20, 768)
np.testing.assert_array_equal(out[[0, 9, 10, 11]], 0)
actual = out[[1,2,4,6,7,8,12,13,14,19]][:,[0,138,422,719]]
expected = [
    [-.00305366, .00073621, .00022807, .00039610],
    [-.00046159, .00020981, .00020046, -.00059951],
    [.00007997, -.01178192, -.01265250, -.00028261],
    [.01985937, -.00764403, .01909869, .04350208],
    [-.08301248, .03004410, .01569727, -.03858775],
    [-.02752070, .01697265, .08575264, -.06477254],
    [.01238008, -.00293171, .00517542, .01085632],
    [-.02984781, .01094796, .00728433, -.00657386],
    [-.00279373, .00544282, -.01428442, -.00497621],
    [-.02209211, .01589655, .00210261, -.01366122],
]
np.testing.assert_allclose(actual, expected, atol=1.e-5, rtol=0)
print('PASS quality48 synthetic reference points against original ONNX',
      'max error', np.max(np.abs(actual-expected)))

cadence = build/'cadence-reference'
check_input(cadence)
check_mute(cadence)
check(cadence)
rng = np.random.default_rng(73)
blocks = rng.normal(0, .05, (160,480)).astype('<f4')
blocks[::8] = 0
blocks[3:6] *= 64
blocks[60:80] *= 1.e-24
playback = np.roll(blocks, 14, axis=0).copy()
for strength in (0, 50, 85, 100):
    audio = blocks.tobytes()
    base = np.frombuffer(subprocess.check_output([cadence, str(strength/100)], input=audio),'f').reshape(-1,480)
    for echo in [False, True]:
        command = [build/'call-reference','cadence',str(strength)]
        if echo:
            command.append('echo')
            audio = np.column_stack((blocks,playback)).tobytes()
        data = subprocess.check_output(command, input=audio, env=dict(os.environ, CUDA_VISIBLE_DEVICES=''))
        rows = np.frombuffer(data,'f').reshape(len(blocks),1927)
        assert np.isfinite(rows).all() and abs(rows[:,960:1920]).max() < .881
        if not echo:
            np.testing.assert_allclose(rows[:,:480],base,atol=1.e-6,rtol=0)
            muted = np.roll((blocks==0).all(axis=1),1)
            muted[0] = True
            np.testing.assert_array_equal(rows[muted,:1920],0)
            if strength == 0:
                np.testing.assert_allclose(rows[1:,:480],blocks[:-1].clip(-2,2),atol=1.e-6,rtol=0)
print('PASS 480-sample delay, CPU path, gain, gates, exact mute, echo, overload and tiny inputs')


def fan_noise():
    # Four seconds of low turbulent pressure, motor noise and broadband hiss.
    # Use independent bands so the power can move across the low FFT bins.
    rng = np.random.default_rng(258)
    size = 4 * 48000
    hz = np.fft.rfftfreq(size, 1 / 48000)

    def band(cutoff):
        bins = rng.normal(size=len(hz)) + 1j * rng.normal(size=len(hz))
        bins *= np.minimum(hz / 2.5, 1.) / np.sqrt(1 + (hz / cutoff)**6)
        samples = np.fft.irfft(bins)
        return samples / np.sqrt(np.mean(samples**2))

    wind = band(26) + .38 * band(115) + .38 * .28 * band(192)
    wind *= 10**(-38/20) / np.sqrt(np.mean(wind**2))
    hiss = band(5200) + .4 * rng.normal(size=size) + .9 * band(520)
    return (wind + hiss * 10**(-61/20)).astype('<f4')


def check_air(samples, strength):
    wind = np.pad(samples, (0, 480))
    data = subprocess.check_output([build/'call-reference', 'cadence', str(strength), 'low-cut'],
                                   input=wind.tobytes(), env=dict(os.environ, CUDA_VISIBLE_DEVICES=''))
    rows = np.frombuffer(data, '<f4').reshape(len(wind)//480, 1927)[1:]
    assert np.isfinite(rows).all() and np.max(abs(rows[:, 960:1440])) > .001
    np.testing.assert_array_equal(rows[:, 480:960], 0)    # Automatic
    np.testing.assert_array_equal(rows[:, 1440:1920], 0)  # Automatic with gain
    np.testing.assert_array_equal(rows[:, 1921], 0)       # No hidden gate openings


fan = fan_noise()
breaths = fan.copy()
for i in range(3):
    # Short, diffuse bursts of air across the upper part of the spectrum.
    n = 9600
    hz = np.fft.rfftfreq(n, 1/48000)
    rng = np.random.default_rng(500 + i)
    shape = np.sqrt((1 + (3000/(1+hz))**4) * (1 + (hz/7500)**6))
    pulse = np.fft.irfft(np.fft.rfft(rng.normal(size=n)) / shape)
    start = (30 + 120*i)*480
    breaths[start:start+n] += .006*np.sin(np.pi*np.arange(n)/n)*pulse
for strength in (85, 100):
    check_air(fan, strength)
    check_air(breaths, strength)
print('PASS mixed fan and isolated breath noise stay silent at 85% and 100% with rumble reduction')
