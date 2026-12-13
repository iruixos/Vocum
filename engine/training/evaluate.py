"""Evaluate the production DSP/CPU reference with held-out ALSA speaker-test speech."""
import argparse
from pathlib import Path
import subprocess
import numpy as np

HOP = 480
def filter_audio(binary, audio, strength=1):
    padded = np.pad(audio,(0,HOP+(-len(audio))%HOP)).astype('<f4')
    result = subprocess.run([binary,str(strength)],input=padded.tobytes(),stdout=subprocess.PIPE,check=True)
    output=np.frombuffer(result.stdout,'<f4')
    if len(output)!=len(padded) or not np.isfinite(output).all():
        raise RuntimeError("Reference output has missing or non-finite samples")
    return output[HOP:HOP+len(audio)].astype('d')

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
    elif kind=="keycaps":
        # A different keyboard from the training generator. Irregular accented
        # strikes, key return, a damped desk resonance and quiet background.
        source*=.004
        for point in np.cumsum(rng.uniform(.056,.19,int(n/2400)+1)):
            if point>=t[-1]: break
            tone=rng.choice([418,533,881,1247])
            for offset,gain in [(0.,1.),(.042,.45)]:
                start=int((point+offset)*48000)
                if start>=n: break
                u=np.arange(min(n-start,4200))/48000
                crack=np.diff(rng.normal(size=len(u)),prepend=0)*np.exp(-u*1100)
                ring=np.sin(2*np.pi*tone*u)*np.exp(-u*103)
                thud=np.sin(2*np.pi*167*u)*np.exp(-u*58)
                source[start:start+len(u)]+=gain*rng.uniform(.5,1.3)*(crack+.44*ring+.19*thud)
    elif kind=="vacuum":
        # Suction and motor whine with periodic load changes and a slow pass.
        rotor=362+17*np.sin(2*np.pi*.82*t)+13*np.sin(2*np.pi*1.6*t)
        phase=np.cumsum(rotor)*(2*np.pi/48000)
        wind=np.fft.irfft(np.fft.rfft(source)/(1+(f/3100)**1.5),n=n)
        motor=.27*np.sin(phase)+.14*np.sin(2*phase)+.12*np.sin(7*phase)+.06*np.sin(13*phase)
        source=(wind+motor)*(.75-.32*np.cos(2*np.pi*.57*t))
    elif kind=="combined":
        source=fixture(rng,"vacuum",n)+.8*fixture(rng,"keycaps",n)
    elif kind=="hum":
        source=.04*source+np.sin(2*np.pi*60*t)+.35*np.sin(2*np.pi*180*t)+.14*np.sin(2*np.pi*300*t)
    return source/np.sqrt(energy(source))

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('binary',type=Path)
    ap.add_argument('--clips',type=Path,default=Path('/usr/share/sounds/alsa'))
    ap.add_argument('--strength',type=float,default=1.,help='filter strength from 0 to 1')
    args=ap.parse_args()
    if not 0 <= args.strength <= 1: ap.error('strength must be between 0 and 1')
    args.binary=args.binary.resolve()
    rng=np.random.default_rng(7331)
    extra=np.random.default_rng(27314)  # Keep the original four conditions identical.
    paths=sorted(p for p in args.clips.glob('*.wav') if p.name!='Noise.wav')
    if not paths: raise SystemExit("ALSA speaker-test recordings not found")
    results={name:[] for name in ['fan','hiss','hum','typing','keycaps','vacuum','combined']}
    clean_scores=[]
    clean_levels=[]
    bypass_delta=[]
    noise_reduction={kind:[] for kind in results}
    for p in paths:
        decoded=subprocess.check_output(['ffmpeg','-v','error','-i',str(p),'-f','f32le','-ac','1','-ar','48000','-'])
        clean=np.pad(np.frombuffer(decoded,'<f4'),(12000,12000)).astype('d')
        clean *= .075/np.sqrt(energy(clean))
        # Restrict SI-SDR to hops with speech above -35 dB relative to peak hop energy.
        hop_power=np.mean(np.pad(clean,(0,(-len(clean))%HOP)).reshape(-1,HOP)**2,axis=1)
        active=np.repeat(hop_power>hop_power.max()*10**(-35/10),HOP)[:len(clean)]
        filtered=filter_audio(args.binary,clean,args.strength)
        clean_scores.append(score(clean[active],filtered[active]))
        clean_levels.append(10*np.log10(energy(filtered[active])/energy(clean[active])))
        bypass_delta.append(np.max(np.abs(filter_audio(args.binary,clean,0)-clean)))
        for kind in results:
            generator=extra if kind in ('keycaps','vacuum','combined') else rng
            noise=fixture(generator,kind,len(clean))
            for snr in (-5,0,5,10):
                level=noise*np.sqrt(energy(clean[active])/energy(noise[active]))*10**(-snr/20)
                mixed=clean+level
                output=filter_audio(args.binary,mixed,args.strength)
                results[kind].append(score(clean[active],output[active])-score(clean[active],mixed[active]))
            unwanted=filter_audio(args.binary,noise*.032,args.strength)
            noise_reduction[kind].append(10*np.log10(energy(noise[24000:]*.032)/energy(unwanted[24000:])))
    print(len(paths),"held-out recordings; mean active-speech SI-SDR improvement and noise-only attenuation (dB)")
    for k in results: print(k,round(np.mean(results[k]),2),round(np.mean(noise_reduction[k]),2))
    print("Clean speech SI-SDR:",round(np.mean(clean_scores),2),"dB")
    print("Clean speech level change:",round(np.mean(clean_levels),2),"dB")
    print("Strength zero maximum absolute sample error:",max(bypass_delta))
    if max(bypass_delta)>1e-6:
        raise RuntimeError("Zero suppression changed the input after delay compensation")

if __name__ == '__main__': main()
