#!/usr/bin/env python3
"""Local-only UI inside the bundled disposable build appliance."""
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
import hashlib,hmac,json,os,secrets,signal,subprocess,sys,threading,time
from urllib.parse import urlparse,parse_qs

ROOT=Path(__file__).resolve().parent
STATE={'status':'ready','stage':'Elige tu ROM para comenzar.','progress':0,'logs':[],'error':None}
LOCK=threading.Lock();PROCESS=None;CANCEL=threading.Event()
TOKEN=os.environ.get('RYGAR_UI_TOKEN')
if not TOKEN:
 for arg in Path('/proc/cmdline').read_text().split():
  if arg.startswith('rygar.token='):TOKEN=arg.split('=',1)[1]
if not TOKEN:raise SystemExit('Missing per-session token')
OUTPUT=Path(os.environ.get('RYGAR_UI_OUTPUT','/result'))
UPLOAD=Path(os.environ.get('RYGAR_UI_UPLOAD','/upload'))
OUTPUT.mkdir(parents=True,exist_ok=True);UPLOAD.mkdir(parents=True,exist_ok=True)

def build():
 global PROCESS
 try:
  command=[sys.executable,'-u',str(ROOT/'build.py'),str(UPLOAD/'rygar.zip'),'--sdk','/opt/sdk','--mame','/usr/games/mame','--jobs','4','--output',str(OUTPUT)]
  PROCESS=subprocess.Popen(command,cwd=ROOT,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,start_new_session=True)
  if CANCEL.is_set():os.killpg(PROCESS.pid,signal.SIGTERM)
  for line in PROCESS.stdout:
   line=line.rstrip()
   with LOCK:
    STATE['logs'].append(line);STATE['logs']=STATE['logs'][-500:]
    for key,label,value in [('Validated 18 ROMs','ROM correcta. Preparando el código nativo…',8),('Generating native','Generando la lógica del juego…',12),('Rendering audio from ROM: effects','Generando los efectos de sonido…',22),('Rendering audio from ROM: music...','Generando la música…',34),('Rendering audio from ROM: music_long','Generando las pistas largas…',45),('Rendering audio from ROM: music_rest','Completando la música…',57),('effects;','Compilando la versión de Saturn…',70),('rygar_console.elf','Preparando el disco…',88),('Built ','Empaquetando CUE y BIN…',96)]:
     if key in line:STATE.update(stage=label,progress=value)
  code=PROCESS.wait()
  with LOCK:
   if CANCEL.is_set():STATE.update(status='cancelled',stage='Construcción cancelada.',error=None)
   elif code==0 and (OUTPUT/'Rygar-Saturn-Fenrir.zip').is_file():STATE.update(status='done',stage='El port está listo para guardar.',progress=100)
   else:STATE.update(status='error',stage='No se ha podido completar la construcción.',error='\n'.join(STATE['logs'][-30:]))
 except Exception as e:
  with LOCK:STATE.update(status='error',stage='Error al iniciar el constructor.',error=str(e))
 finally:PROCESS=None

class Handler(BaseHTTPRequestHandler):
 def log_message(self,*a):pass
 def auth(self):
  cookie=self.headers.get('Cookie','')
  return any(hmac.compare_digest(x.strip(),'rygar_session='+TOKEN) for x in cookie.split(';'))
 def send(self,code,body,kind='application/json',headers=()):
  if isinstance(body,dict):body=json.dumps(body).encode()
  elif isinstance(body,str):body=body.encode()
  self.send_response(code);self.send_header('Content-Type',kind);self.send_header('Content-Length',str(len(body)));self.send_header('Cache-Control','no-store');self.send_header('X-Content-Type-Options','nosniff');self.send_header('Referrer-Policy','no-referrer')
  for k,v in headers:self.send_header(k,v)
  self.end_headers();self.wfile.write(body)
 def do_GET(self):
  parsed=urlparse(self.path)
  if parsed.path=='/health':return self.send(200,{'ready':True,'version':'RC1'})
  if parsed.path=='/' and hmac.compare_digest(parse_qs(parsed.query).get('token',[''])[0],TOKEN):
   return self.send(200,(ROOT/'index.html').read_bytes(),'text/html; charset=utf-8',[('Set-Cookie','rygar_session='+TOKEN+'; HttpOnly; SameSite=Strict; Path=/')])
  if not self.auth():return self.send(403,{'error':'Sesión no válida. Abre el programa de nuevo.'})
  if parsed.path=='/':return self.send(200,(ROOT/'index.html').read_bytes(),'text/html; charset=utf-8')
  if parsed.path=='/status':
   with LOCK: snapshot=dict(STATE)
   snapshot['logs']=list(snapshot['logs'])
   if snapshot['status']=='building':
    paths=sorted((ROOT/'extracted/audio').glob('*/command*.log'),key=lambda p:p.stat().st_mtime,reverse=True)[:2]
    for p in paths:
     text=p.read_text(errors='replace')[-2000:]
     if text.strip():snapshot['logs'].append(p.name+': '+text)
   return self.send(200,snapshot)
  if parsed.path=='/download':
   with LOCK:ready=STATE['status']=='done'
   if not ready:return self.send(409,{'error':'El resultado todavía no está listo.'})
   p=OUTPUT/'Rygar-Saturn-Fenrir.zip';self.send_response(200);self.send_header('Content-Type','application/zip');self.send_header('Content-Length',str(p.stat().st_size));self.send_header('Content-Disposition','attachment; filename="Rygar-Saturn-RC1-Fenrir.zip"');self.send_header('Cache-Control','no-store');self.end_headers()
   with p.open('rb') as f:
    while chunk:=f.read(1024*1024):self.wfile.write(chunk)
   return
  self.send(404,{'error':'Not found'})
 def do_POST(self):
  # The host QEMU forward only listens on 127.0.0.1. Reject cross-origin
  # browser requests as well, even if a hostile site guesses the local port.
  if not self.auth():return self.send(403,{'error':'Sesión no válida.'})
  if self.headers.get('Origin') not in (None,'http://'+self.headers.get('Host','')):return self.send(403,{'error':'Origen no válido.'})
  if self.path=='/cancel':
   CANCEL.set()
   if PROCESS is not None:
    try:os.killpg(PROCESS.pid,signal.SIGTERM)
    except ProcessLookupError:pass
   return self.send(200,{'cancelled':True})
  if self.path=='/exit':
   with LOCK:
    if STATE['status']=='building':return self.send(409,{'error':'Espera a que termine la construcción.'})
   self.send(200,{'closed':True});threading.Thread(target=self.server.shutdown,daemon=True).start();return
  if self.path!='/build':return self.send(404,{'error':'Not found'})
  try:length=int(self.headers.get('Content-Length','0'))
  except ValueError:return self.send(400,{'error':'Tamaño no válido.'})
  if not 0<length<=64*1024*1024:return self.send(400,{'error':'Selecciona el ZIP original de Rygar (máximo 64 MB).'})
  with LOCK:
   if STATE['status']=='building':return self.send(409,{'error':'Ya hay una construcción en curso.'})
   CANCEL.clear()
   STATE.update(status='building',stage='Comprobando las ROM…',progress=3,logs=[],error=None)
  # A fixed private filename; uploaded archive member paths are never extracted.
  remaining=length
  with (UPLOAD/'rygar.zip').open('wb') as f:
   while remaining:
    chunk=self.rfile.read(min(remaining,1024*1024))
    if not chunk:
     with LOCK:STATE.update(status='error',error='La transferencia se ha interrumpido.')
     return
    f.write(chunk);remaining-=len(chunk)
  threading.Thread(target=build,daemon=True).start();self.send(202,{'started':True})

if __name__=='__main__':
 port=int(os.environ.get('RYGAR_UI_PORT','8080'));host=os.environ.get('RYGAR_UI_HOST','0.0.0.0')
 print('RYGAR_UI_READY',flush=True)
 ThreadingHTTPServer((host,port),Handler).serve_forever()
