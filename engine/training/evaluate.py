"""Evaluate the production DSP/CPU reference with held-out ALSA speaker-test speech."""
import argparse
from pathlib import Path
import subprocess
import numpy as np

HOP = 480
def filter_audio(binary, audio, strength=1):
    padded = np.pad(audio,(0,HOP+(-len(audio))%HOP)).astype('<f4')
    result = subprocess.run([binary,str(strength)],input=padded.tobytes(),stdout=subprocess.PIPE,check=True)
    return np.frombuffer(result.stdout,'<f4')[HOP:HOP+len(audio)].astype('d')

def energy(signal):
    return np.mean(signal*signal)+1e-16

def score(target, estimate):
    # Scale-invariant signal-to-distortion ratio.
    reference = target*(np.dot(estimate,target)/np.dot(target,target))
    return 10*np.log10(energy(reference)/energy(estimate-reference))

def fixture(rng, kind, n):
    t=np.arange(n)/48000
    source=rng.normal(size=n)
    f=np.fft.rfftfreq(n,1/48000)
    if kind=="fan":
        source=np.fft.irfft(np.fft.rfft(source)/(1+(f/750)**2),n=n)
        source+=.09*np.sin(2*np.pi*123*t)+.035*np.sin(2*np.pi*246*t)
    elif kind=="typing":
        source*=.012
        start=0
        while start<n:
            start+=int(rng.uniform(.075,.24)*48000)
            stop=min(start+3700,n)
            if start>=stop: break
            u=t[start:stop]-t[start]
            source[start:stop]+=np.exp(-u*115)*(rng.normal(size=len(u))+.9*np.sin(2*np.pi*713*u))
    elif kind=="hum":
        source=.04*source+np.sin(2*np.pi*60*t)+.35*np.sin(2*np.pi*180*t)+.14*np.sin(2*np.pi*300*t)
    return source/np.sqrt(energy(source))

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('binary',type=Path)
    ap.add_argument('--clips',type=Path,default=Path('/usr/share/sounds/alsa'))
    args=ap.parse_args()
    rng=np.random.default_rng(7331)
    paths=sorted(p for p in args.clips.glob('*.wav') if p.name!='Noise.wav')
    if not paths: raise SystemExit("ALSA speaker-test recordings not found")
    results={name:[] for name in ['fan','hiss','hum','typing']}
    clean_scores=[]
    bypass_delta=[]
    noise_reduction={kind:[] for kind in results}
    for p in paths:
        decoded=subprocess.check_output(['ffmpeg','-v','error','-i',str(p),'-f','f32le','-ac','1','-ar','48000','-'])
        clean=np.pad(np.frombuffer(decoded,'<f4'),(12000,12000)).astype('d')
        clean *= .075/np.sqrt(energy(clean))
        # Restrict SI-SDR to hops with speech above -35 dB relative to peak hop energy.
        hop_power=np.mean(np.pad(clean,(0,(-len(clean))%HOP)).reshape(-1,HOP)**2,axis=1)
        active=np.repeat(hop_power>hop_power.max()*10**(-35/10),HOP)[:len(clean)]
        clean_scores.append(score(clean[active],filter_audio(args.binary,clean)[active]))
        bypass_delta.append(np.max(np.abs(filter_audio(args.binary,clean,0)-clean)))
        for kind in results:
            noise=fixture(rng,kind,len(clean))
            for snr in (-5,0,5,10):
                level=noise*np.sqrt(energy(clean[active])/energy(noise[active]))*10**(-snr/20)
                mixed=clean+level
                output=filter_audio(args.binary,mixed)
                results[kind].append(score(clean[active],output[active])-score(clean[active],mixed[active]))
            unwanted=filter_audio(args.binary,noise*.032)
            noise_reduction[kind].append(10*np.log10(energy(noise[24000:]*.032)/energy(unwanted[24000:])))
    print(len(paths),"held-out recordings; mean active-speech SI-SDR improvement and noise-only attenuation (dB)")
    for k in results: print(k,round(np.mean(results[k]),2),round(np.mean(noise_reduction[k]),2))
    print("Clean speech SI-SDR:",round(np.mean(clean_scores),2),"dB")
    print("Strength zero maximum absolute sample error:",max(bypass_delta))

if __name__ == '__main__': main()
