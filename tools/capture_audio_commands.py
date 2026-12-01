#!/usr/bin/env python3
"""Probe isolated Rygar sound commands against the original audio CPU in MAME."""
import argparse,concurrent.futures,hashlib,json,os,subprocess,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def main():
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--commands',nargs='+',type=lambda v:int(v,16),default=list(range(256)));ap.add_argument('--seconds',type=float,default=2);ap.add_argument('--jobs',type=int,default=3);ap.add_argument('--out',type=Path,default=ROOT/'extracted/audio');ap.add_argument('--wav',action='store_true');ap.add_argument('--durations',type=Path);args=ap.parse_args()
 durations=json.loads(args.durations.read_text()) if args.durations else {}
 out=args.out.resolve();out.mkdir(parents=True,exist_ok=True)
 def capture(code):
  if not 0<=code<256:raise ValueError('Command out of range')
  duration=float(durations.get(f'{code:02x}',args.seconds))
  if not 0<duration<=args.seconds:raise ValueError('Invalid command duration')
  event=out/f'command{code:02x}.events'
  with tempfile.TemporaryDirectory(prefix='rygar-audio-') as tmp:
   env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',RYGAR_AUDIO_LOG=str(event),RYGAR_AUDIO_COMMAND=f'{code:02x}',RYGAR_AUDIO_SECONDS=str(duration))
   command=[os.environ.get('RYGAR_MAME','/usr/games/mame'),'rygar','-rompath',str(ROOT),'-video','none','-sound','none','-nothrottle','-noreadconfig','-autoboot_delay','0','-autoboot_script',str(ROOT/'tools/capture_audio.lua'),'-cfg_directory',tmp+'/cfg','-nvram_directory',tmp+'/nvram']
   if args.wav:command+=['-samplerate','44100','-wavwrite',str(out/f'command{code:02x}.wav')]
   with (out/f'command{code:02x}.log').open('w') as log:
    try:subprocess.run(command,cwd=ROOT,env=env,stdout=log,stderr=log,check=True,timeout=600)
    except (subprocess.CalledProcessError,subprocess.TimeoutExpired):
     log.flush();print((out/f'command{code:02x}.log').read_text()[-4000:],flush=True);raise
   print(f'Audio {code:02X} complete',flush=True)
  active=False;reg=0;writes=[];adpcm=[];ack=False
  for line in event.read_text().splitlines():
   t,kind,address,value=line.split();address=int(address,16);value=int(value,16)
   if kind=='COMMAND':active=True;continue
   if not active:continue
   if kind=='ACK':ack=True
   if kind=='ADPCM':adpcm.append([float(t),address,value])
   if kind=='OPL':
    if address==0x8000:reg=value
    else:writes.append([float(t),reg,value])
  return dict(command=code,acknowledged=ack,opl_writes=len(writes),opl_non_timer_writes=sum(reg not in (2,3,4) for _,reg,_ in writes),adpcm_writes=adpcm,event_sha256=hashlib.sha256(event.read_bytes()).hexdigest())
 pool=concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs)
 try:results=list(pool.map(capture,args.commands))
 except BaseException:
  pool.shutdown(wait=False,cancel_futures=True);raise
 else:pool.shutdown(wait=True)
 report=dict(mame=subprocess.check_output([os.environ.get('RYGAR_MAME','/usr/games/mame'),'-version'],text=True).strip(),sound_rom_sha256=hashlib.sha256((ROOT/'extracted/soundcpu.bin').read_bytes()).hexdigest(),adpcm_rom_sha256=hashlib.sha256((ROOT/'extracted/adpcm.bin').read_bytes()).hexdigest(),probe_seconds=args.seconds,per_command_seconds=durations,scope='Each command after reset in isolation; not a claim of validity or in-game classification',commands=results)
 (out/'commands.json').write_text(json.dumps(report,indent=2)+'\n');print('Captured',len(results),'commands;',sum(bool(r['adpcm_writes']) for r in results),'with ADPCM writes',flush=True)
if __name__=='__main__':main()
