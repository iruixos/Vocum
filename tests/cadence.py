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
