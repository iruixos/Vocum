"""Fast checks of the delayed dry path and suppression between utterances."""
from argparse import ArgumentParser
from pathlib import Path
import numpy as np
from evaluate import HOP, energy, filter_audio, fixture

def check(binary):
    rng = np.random.default_rng(1741)
    # Start and stop mid-hop, with both impulses and wideband material.
    audio = rng.normal(0, .08, 48000+75)
    audio[[0, HOP-1, HOP, -1]] = [1., -.6, .7, -1.]
    dry = filter_audio(binary, audio, 0)
    np.testing.assert_allclose(dry, audio, atol=1e-6, rtol=0)
    wet = filter_audio(binary, audio, 1)
    np.testing.assert_allclose(filter_audio(binary, audio, .85), .15*dry+.85*wet, atol=1e-6, rtol=0)
    silence = np.zeros(10*HOP)
    np.testing.assert_array_equal(filter_audio(binary, silence), silence)
    # Faulty capture samples must not contaminate the following audio.
    audio[:3] = [np.nan, np.inf, -np.inf]
    np.testing.assert_array_equal(filter_audio(binary, audio), filter_audio(binary, np.nan_to_num(audio, posinf=0, neginf=0)))
    print("PASS bypass, delay, blend, silence and non-finite samples")
    for kind in ('typing','keycaps','vacuum','combined'):
        # Test quiet starts and a large level change. Include the first
        # click and the motor onset in the measurement.
        noise = fixture(rng, kind, 48000*4)
        noise[:96000] *= .009
        noise[96000:] *= .046
        source = np.concatenate([np.zeros(48000),noise,silence])
        levels = []
        for strength in (.85,1.):
            output = filter_audio(binary, source, strength)
            levels.append(10*np.log10(energy(source)/energy(output)))
        print(f"{kind} attenuation at 85% and 100%: {levels[0]:.2f} and {levels[1]:.2f} dB")
        if levels[0]<6 or levels[1]<levels[0]:
            raise RuntimeError(f"Insufficient suppression for {kind}")

if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    check(parser.parse_args().binary.resolve())
