"""Synthetic noise sources for the Temporal training set."""
import numpy as np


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
