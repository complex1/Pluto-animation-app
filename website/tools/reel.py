"""Render the Pluto reel from five gallery clips and an original synthesized score.

The five cuts line up with the project links in js/core.js. Rebuild after
changing the source films with Python 3 and FFmpeg including libx264.
"""
import math, random, array, wave, subprocess, tempfile
from pathlib import Path

media = Path(__file__).resolve().parents[1] / "media"
rate=44100
s=[0.]*(rate*24)
random.seed(4)
def note(st,midi,length,gain,kind=0):
 freq=2**((midi-69)/12)*440
 a=int(st*rate)
 q=math.tau*freq/rate
 sin=math.sin
 exp=math.exp
 for i in range(min(int(rate*length),len(s)-a)):
  t=i/rate
  phase=q*i
  if kind==1:
   v=(sin(phase)+.44*sin(phase*1.003)+.17*sin(2*phase))*min(t*4,1)*exp(-t*.78)
  elif kind==2:
   v=sin(2*math.pi*(54*t+2.7*(1-exp(-t*35))))*exp(-t*17)
  elif kind==3:
   v=(random.random()-.5)*exp(-t*45)
  else:
   v=(sin(phase)+.25*sin(phase*2.004)*exp(-t*3.6)+.12*sin(phase*3.02)*exp(-t*6)+.12*sin(phase*.5))*exp(-t*2.8)*min(t*120,1)
  s[a+i]+=v*gain*min((length-t)*6,1)
chords=[[50,57,61,66,69],[45,52,59,61,64],[47,54,57,62,66],[43,50,57,59,62]]
melody=[78,76,73,71,74,81,76,78,74,76,73,74]
for k in range(12):
 st=k*2
 c=chords[k%4] if k!=11 else chords[0]
 for pitch in c: note(st,pitch,3.35,.049,1)
 note(st,c[0]-12,1.92,.177,1)
 for j,n in enumerate([0,2,3,4,1,3,2,3]):
  if k==11 and j>2:break
  note(st+j*.25,c[n]+12,1.24,(.084 if j%2==0 else .055))
 for t in ([0,.75,1.5] if k%2==0 else [0,.5]):
  note(st+t,melody[k] if t!=.75 else melody[k]-2,1.8,.123 if t==0 else .063)
 if 0<k<11:
  for t in ([0,.5,1,1.5] if k>=4 else [0,1]):note(st+t,60,.32,.153,2)
  for t in [.25,.75,1.25,1.75]:note(st+t,60,.11,.081,3)
work = tempfile.TemporaryDirectory()
score = str(Path(work.name)/'score.wav')
with wave.open(score,'wb') as out:
 out.setparams((2,2,rate,0,'NONE',''))
 audio=array.array('h')
 for i,v in enumerate(s):
  for delay in (16537,22050):
   sample=v+(.19*s[i-delay] if i>=delay else 0)
   audio.append(int(27800*math.tanh(1.65*sample)*min(1,(24-i/rate)*.85)))
 out.writeframes(audio)
ids=['stride','bloom','alpine-crossing','kingfisher','afterglow']
filters=[f'[{i}:v]scale=1280:720,fps=36,setsar=1,format=yuv420p,setpts=PTS-STARTPTS[v{i}]' for i in range(len(ids))]
filters += [''.join(f'[v{i}]' for i in range(len(ids)))+f'concat=n={len(ids)}:v=1:a=0,fade=t=out:st=23.55:d=0.45[v]']
subprocess.run(['ffmpeg','-loglevel','error','-y',*[a for file in ids for a in ['-i','projects/'+file+'.mp4']],'-i',score,'-filter_complex',';'.join(filters),'-map','[v]','-map','5:a','-c:v','libx264','-crf','18','-preset','fast','-g','72','-c:a','aac','-b:a','160k','-movflags','+faststart','reel.mp4'],check=True,cwd=media)
work.cleanup()
