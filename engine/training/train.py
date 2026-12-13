"""Reproduce Vocum's local spectral mask model. See MODEL.md for build commands."""
import argparse
import ctypes as C
import os
from pathlib import Path
import numpy as np

HOP, BINS, FEATURES = 480, 481, 32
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

def normalized(signal):
    return signal/(np.sqrt(np.mean(signal**2))+1e-8)

def keyboard(rng, count):
    """Press and release impulses excite the switch, keycap, case and desk."""
    result = np.zeros(count)
    resonances = [rng.uniform(75,310), rng.uniform(370,1400), rng.uniform(1600,5800)]
    body = rng.uniform(.15,1.2)
    bright = rng.uniform(.05,1.2)
    interval = rng.uniform(.06,.24)
    key = rng.uniform(0,.14)
    while key*48000 < count:
        pitch = rng.uniform(.76,1.27)
        force = rng.uniform(.35,1.35)
        for release in (False,True):
            if release and rng.random()<.2: break
            start = int(48000*(key + (rng.uniform(.022,.14) if release else 0)))
            n = min(5200,count-start)
            if n<=0: break
            t = np.arange(n)/48000
            attack = rng.normal(size=n)
            edge = attack - rng.uniform(-.4,.95)*np.roll(attack,1)
            click = (bright*edge*np.exp(-t*rng.uniform(220,3000)) +
                     rng.uniform(.06,.35)*attack*np.exp(-t*rng.uniform(65,380)))
            for tone,decay,amp in zip(resonances,(66,130,260),(body,.65,bright)):
                ring = np.sin(2*np.pi*tone*pitch*t+rng.uniform(-3,3))
                click += amp*rng.uniform(.12,.85)*ring*np.exp(-t*decay*rng.uniform(.53,2.2))
            result[start:start+n] += click*force*(rng.uniform(.15,.80) if release else 1)
        key += interval*rng.uniform(.55,1.45)
        if rng.random()<.13: key += rng.uniform(.12,.45)
    return normalized(result)

def appliance(rng, count):
    """Motor, higher blade tones and airflow with independent changes in load."""
    t = np.arange(count)/48000
    f = np.fft.rfftfreq(count,1/48000)
    load = np.sin(2*np.pi*rng.uniform(.2,2.3)*t+rng.uniform(-3,3))
    speed = rng.uniform(85,610)*(1+rng.uniform(.001,.075)*load)
    if rng.random()<.55:
        transition = np.tanh((t-rng.uniform(.2,2.2))*rng.uniform(4,15))
        speed *= 1+rng.uniform(-.16,.16)*transition
    phase = (2*np.pi/48000)*np.cumsum(speed)
    motor = np.zeros(count)
    for harmonic in (1,2,3,4,int(rng.integers(5,10)),int(rng.integers(10,17))):
        motor += rng.uniform(.08,1)*np.sin(harmonic*phase+rng.uniform(-3,3))/harmonic**.6
    tilt = 1/(1+(f/rng.uniform(500,6800))**rng.uniform(1.,2.3))
    band = 1+rng.uniform(0,5)/(1+((f-rng.uniform(250,3800))/rng.uniform(160,1500))**2)
    air = np.fft.irfft(np.fft.rfft(rng.normal(size=count))*tilt*band,n=count)
    mixture = normalized(air)*(1.+rng.uniform(.08,.4)*load)+normalized(motor)*10**rng.uniform(-1.,.46)
    return normalized(mixture)

def interference_for(rng, count, i):
    # Include isolated events in quiet rooms as well as events over a running motor.
    mode = i%8
    if mode==6:
        # Power-supply hum, including weak or absent even harmonics.
        t = np.arange(count)/48000
        phase = (2*np.pi*rng.uniform(43,76))*t
        result = np.sin(phase)
        for multiple in range(2,int(rng.integers(3,12))):
            result += rng.uniform(.02,.88)*np.sin(multiple*phase+rng.uniform(0,6))/multiple**.5
        return normalized(result+rng.normal(size=count)*10**rng.uniform(-2.8,-.75))
    if mode<2 or mode==7: return noise(rng,count)
    result = keyboard(rng,count) if mode<4 else appliance(rng,count)
    if mode==3:
        result += appliance(rng,count)*rng.uniform(.3,2)
    if mode==5:
        result += noise(rng,count)*rng.uniform(.15,.8)
    if rng.random()<.32:
        # Include onset after a quiet interval, rather than always starting with noise.
        start = int(rng.uniform(.15,.95)*48000)
        ramp = np.clip((np.arange(count)-start)/rng.uniform(300,9000),0,1)
        result *= ramp
    if rng.random()<.7:
        for _ in range(3):
            delay = int(rng.integers(70,2200))
            result[delay:] += rng.uniform(-.28,.28)*result[:-delay]
    result += rng.normal(size=count)*10**rng.uniform(-3,-1.1)
    return normalized(result)

class Frontend:
    ptr = np.ctypeslib.ndpointer(np.float32,flags="C_CONTIGUOUS")
    def __init__(self, path):
        self.lib = C.CDLL(str(path.resolve()))
        if self.lib.feature_count()!=FEATURES:
            raise RuntimeError("Rebuild the training feature extractor")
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
        interference = interference_for(rng,len(clean),i)
        interference *= np.sqrt(np.mean(clean**2))*10**(-rng.uniform(-8,28)/20)
        if i%13 == 0: clean *= 0
        if i%11 == 1: interference *= .001
        # Vary the spectral tilt of the voice independently of the surroundings.
        f = np.fft.rfftfreq(len(clean),1/48000)
        colour = (np.maximum(f,160)/1000)**rng.uniform(-.36,.38)
        clean = np.fft.irfft(np.fft.rfft(clean)*colour,n=len(clean))
        # Simulate microphone roll-off on the complete mixture.
        if rng.random()<.5:
            shape = 1/(1+(f/rng.uniform(4200,17000))**rng.uniform(1,5))
            clean = np.fft.irfft(np.fft.rfft(clean)*shape,n=len(clean))
            interference = np.fft.irfft(np.fft.rfft(interference)*shape,n=len(clean))
        observations, mixture = frontend.extract(clean+interference)
        _, target = frontend.extract(clean)
        _, unwanted = frontend.extract(interference)
        mask = target/(target+unwanted+1e-9)
        frames = np.arange(len(mixture))[:,None]
        columns = np.column_stack([rng.integers(lo,hi,(len(frames),n))
                                    for lo,hi,n in [(0,40,18),(40,160,15),(160,481,10)]])
        # Add the strongest bin in each of ten 800 Hz bands. These
        # examples include resonances that uniform bin sampling can miss.
        loud = np.argmax(mixture[:,:160].reshape(len(mixture),10,16),axis=-1)
        columns = np.column_stack([columns,loud+16*np.arange(10)])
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
    for step in range(1,14601):
        indices = rng.integers(len(x),size=768)
        a = x[indices]
        h = np.maximum(0,a@weights[0]+biases[0])
        j = np.maximum(0,h@weights[1]+biases[1])
        p = sigmoid(j@weights[2]+biases[2])
        # Penalize errors in speech-dominated bins more heavily.
        truth = y[indices]
        dz = (p-truth)*(1+.38*truth)/len(indices)
        dj = (dz@weights[2].T)*(j>0)
        dh = (dj@weights[1].T)*(h>0)
        gradients = [a.T@dh,h.T@dj,j.T@dz,dh.sum(0),dj.sum(0),dz.sum(0)]
        rate = .0018 * (1 if step<9600 else .35)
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
    x,y = dataset(Frontend(args.frontend),Speech(args.espeak,args.voice_data),rng,456)
    print(f"Training on {len(x):,} spectral observations",flush=True)
    weights,biases = train(x,y,rng)
    export(weights,biases,args.out)
