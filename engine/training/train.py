"""Reproduce Vocum's local spectral mask model. See MODEL.md for build commands."""
import argparse
import ctypes as C
import os
from pathlib import Path
import numpy as np

HOP, BINS, FEATURES = 480, 481, 16
VOICES = ["en", "en-us", "en-gb-scotland", "en-gb-x-rp", "en-GB-x-gbclan", "en-029"]
VARIANTS = ["", "+m1", "+m2", "+m3", "+m4", "+f1", "+f2", "+f3", "+f4", "+f5"]
SENTENCES = [
    "The quick brown fox jumped over the garden fence.",
    "Can you hear me clearly on the call this afternoon?",
    "A soft breeze moved the branches outside my window.",
    "Please place the small yellow box behind the bookshelf.",
    "Seven trains crossed the river before sunrise.",
    "Let us discuss our plans for tomorrow at half past nine.",
    "Fresh coffee and tea are waiting in the kitchen.",
    "The microphone picks up quiet whispers and laughter.",
    "I wrote a short message while waiting for the bus.",
    "Switch off the lights when you leave the room.",
    "We picked a different hotel near the market square.",
    "Blue skies slowly filled with heavy summer clouds.",
]

class Speech:
    def __init__(self, library, data):
        self.lib = C.CDLL(library)
        self.rate = self.lib.espeak_Initialize(2, 0, os.fsencode(data) if data else None, 0)
        if self.rate <= 0:
            raise RuntimeError("Unable to load the eSpeak NG voice data")
        # eSpeak initially seeds its speech noise from the clock. Replay the original training seed.
        self.lib.espeak_ng_SetRandSeed.argtypes = [C.c_long]
        self.lib.espeak_ng_SetRandSeed.restype = C.c_int
        if self.lib.espeak_ng_SetRandSeed(1796352787) != 0:
            raise RuntimeError("Unable to set the eSpeak NG training seed")
        self.chunks = []
        callback = C.CFUNCTYPE(C.c_int, C.POINTER(C.c_short), C.c_int, C.c_void_p)
        def collect(samples, count, events):
            if samples and count:
                self.chunks.append(np.ctypeslib.as_array(samples, shape=(count,)).copy())
            return 0
        self.callback = callback(collect)
        self.lib.espeak_SetSynthCallback(self.callback)

    def generate(self, rng):
        voice = rng.choice(VOICES) + rng.choice(VARIANTS)
        if self.lib.espeak_SetVoiceByName(voice.encode()) != 0:
            raise RuntimeError(f"Missing eSpeak voice {voice}")
        self.lib.espeak_SetParameter(1, int(rng.integers(125, 220)), 0)
        self.lib.espeak_SetParameter(3, int(rng.integers(20, 85)), 0)
        text = rng.choice(SENTENCES).encode()
        self.chunks.clear()
        if self.lib.espeak_Synth(text, len(text)+1, 0, 1, 0, 1, None, None) != 0:
            raise RuntimeError("eSpeak synthesis failed")
        signal = np.concatenate(self.chunks).astype('f') / 32768
        signal = np.interp(np.arange(0,len(signal)-1,self.rate/48000), np.arange(len(signal)), signal)
        # Add high-frequency aspiration keyed to fricatives; TTS has a lower
        # native Nyquist limit than the 48 kHz microphones targeted at runtime.
        energy = np.sqrt(np.convolve(np.diff(signal,prepend=0)**2, np.ones(240)/240,mode='same'))
        excitation = rng.normal(size=len(signal))
        signal += rng.uniform(0,.45)*energy*np.diff(excitation,prepend=0)
        if rng.random()<.65:
            for _ in range(4):
                shift = int(rng.integers(160,2600))
                signal[shift:] += rng.uniform(-.18,.18)*signal[:-shift]
        return np.pad(signal, (int(rng.uniform(0, .7)*48000), int(rng.uniform(.2, .8)*48000)))

def noise(rng, count):
    t = np.arange(count)/48000
    result = np.zeros(count)
    families = rng.choice(4,size=int(rng.integers(1,5)), replace=False)
    for family in families:
        if family == 0:  # broadband noise with random spectral tilt
            f = np.fft.rfftfreq(count,1/48000)
            white = rng.normal(size=count)
            source = np.fft.irfft(np.fft.rfft(white)*(np.maximum(40,f)/1000)**rng.uniform(-1.1,.4),n=count)
        elif family == 1:  # motor hum and its harmonics
            frequency = rng.uniform(45,260)
            source = np.zeros(count)
            for harmonic in range(1,int(rng.integers(4,22))):
                source += np.sin(2*np.pi*frequency*harmonic*t+rng.uniform(-3,3))/harmonic**.8
        elif family == 2:  # bursts of resonant mechanical clicks
            source = np.zeros(count)
            for _ in range(int(count/48000*rng.uniform(2,12))):
                start = int(rng.integers(count))
                n = min(int(rng.integers(200,4000)),count-start)
                u = np.arange(n)/48000
                source[start:start+n] += np.exp(-u*rng.uniform(65,500)) * (
                    rng.normal(0,.6,n) + np.sin(2*np.pi*rng.uniform(130,1800)*u))
        else:  # band-limited steady air noise
            f = np.fft.rfftfreq(count,1/48000)
            shape = 1/(1+(f/rng.uniform(300,2800))**2)
            source = np.fft.irfft(np.fft.rfft(rng.normal(size=count))*shape,n=count)
        envelope = .75 + .25*np.sin(2*np.pi*rng.uniform(.15,2.5)*t+rng.uniform(0,6))
        result += source/(np.sqrt(np.mean(source**2))+1e-8)*envelope*rng.uniform(.3,1)
    return result/(np.sqrt(np.mean(result**2))+1e-8)

class Frontend:
    ptr = np.ctypeslib.ndpointer(np.float32,flags="C_CONTIGUOUS")
    def __init__(self, path):
        self.lib = C.CDLL(str(path.resolve()))
        self.lib.new_spectrum.restype = C.c_void_p
        self.lib.delete_spectrum.argtypes = [C.c_void_p]
        self.lib.extract.argtypes = [C.c_void_p, self.ptr, self.ptr, self.ptr]

    def extract(self, signal):
        stream = self.lib.new_spectrum()
        count = len(signal)//HOP
        obs = np.empty((count,BINS,FEATURES),dtype='f')
        power = np.empty((count,BINS),dtype='f')
        signal = np.ascontiguousarray(signal,'f')
        try:
            for i in range(count):
                self.lib.extract(stream,signal[i*HOP:(i+1)*HOP],obs[i],power[i])
        finally:
            self.lib.delete_spectrum(stream)
        return obs, power

def dataset(frontend, speech, rng, count):
    xs, ys = [], []
    for i in range(count):
        clean = speech.generate(rng)
        clean *= 10**rng.uniform(-2,-.9)/(np.sqrt(np.mean(clean**2))+1e-8)
        interference = noise(rng,len(clean))
        interference *= np.sqrt(np.mean(clean**2))*10**(-rng.uniform(-10,28)/20)
        if i%14 == 0: clean *= 0
        if i%17 == 1: interference *= .001
        observations, mixture = frontend.extract(clean+interference)
        _, target = frontend.extract(clean)
        _, unwanted = frontend.extract(interference)
        mask = target/(target+unwanted+1e-9)
        frames = np.arange(len(mixture))[:,None]
        columns = np.column_stack([rng.integers(lo,hi,(len(frames),n))
                                    for lo,hi,n in [(0,40,18),(40,160,15),(160,481,10)]])
        xs.append(observations[frames,columns].reshape(-1,FEATURES))
        ys.append(mask[frames,columns].reshape(-1,1))
    return np.concatenate(xs),np.concatenate(ys)

def sigmoid(z):
    return 1/(1+np.exp(-np.clip(z,-25,25)))

def train(x, y, rng):
    sizes = [FEATURES,32,16,1]
    weights = [rng.normal(0,(2/a)**.5,(a,b)).astype('f') for a,b in zip(sizes,sizes[1:])]
    biases = [np.zeros(b,dtype='f') for b in sizes[1:]]
    params = weights+biases
    m,v = [[np.zeros_like(p) for p in params] for _ in range(2)]
    for step in range(1,5501):
        indices = rng.integers(len(x),size=768)
        a = x[indices]
        h = np.maximum(0,a@weights[0]+biases[0])
        j = np.maximum(0,h@weights[1]+biases[1])
        p = sigmoid(j@weights[2]+biases[2])
        dz = (p-y[indices])/len(indices)
        dj = (dz@weights[2].T)*(j>0)
        dh = (dj@weights[1].T)*(h>0)
        gradients = [a.T@dh,h.T@dj,j.T@dz,dh.sum(0),dj.sum(0),dz.sum(0)]
        rate = .0018 * (1 if step<3300 else .35)
        for k,(param,grad) in enumerate(zip(params,gradients)):
            m[k] = .9*m[k]+.1*grad
            v[k] = .999*v[k]+.001*grad*grad
            param -= rate*(m[k]/(1-.9**step))/(np.sqrt(v[k]/(1-.999**step))+1e-8)
    return weights,biases

def export(weights,biases,destination):
    with destination.open('w') as file:
        file.write("// Generated by engine/training/train.py. Output-major layout.\n")
        for layer,(w,b) in enumerate(zip(weights,biases),1):
            values = np.column_stack([w.T,b])
            file.write(f"static NN_CONSTANT const float layer{layer}[{values.shape[0]}][{values.shape[1]}] = {{\n")
            for row in values:
                file.write("    {"+", ".join(f"{v:.9e}f" for v in row)+"},\n")
            file.write("};\n")

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--frontend",type=Path,required=True)
    ap.add_argument("--espeak",default="libespeak-ng.so.1")
    ap.add_argument("--voice-data",help="directory containing espeak-ng-data")
    ap.add_argument("--out",type=Path,required=True)
    args = ap.parse_args()
    rng = np.random.default_rng(0x564F4355)
    x,y = dataset(Frontend(args.frontend),Speech(args.espeak,args.voice_data),rng,140)
    print(f"Training on {len(x):,} spectral observations",flush=True)
    weights,biases = train(x,y,rng)
    export(weights,biases,args.out)
