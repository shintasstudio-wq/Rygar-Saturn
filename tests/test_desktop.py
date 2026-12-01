"""Exercise the desktop UI's local HTTP boundary without game ROMs."""
import importlib.util,json,os,signal,subprocess,sys,tempfile,threading,unittest
from pathlib import Path
from urllib.request import Request,urlopen
from urllib.error import HTTPError

ROOT=Path(__file__).resolve().parents[1]
class DesktopTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.temp=tempfile.TemporaryDirectory(prefix='rygar-ui-test-')
  os.environ['RYGAR_UI_TOKEN']='test-session-token'
  os.environ['RYGAR_UI_OUTPUT']=cls.temp.name+'/output'
  os.environ['RYGAR_UI_UPLOAD']=cls.temp.name+'/upload'
  spec=importlib.util.spec_from_file_location('desktop_server',ROOT/'desktop/server.py');cls.module=importlib.util.module_from_spec(spec);spec.loader.exec_module(cls.module)
  cls.http=cls.module.ThreadingHTTPServer(('127.0.0.1',0),cls.module.Handler)
  cls.url='http://127.0.0.1:'+str(cls.http.server_port)
  cls.thread=threading.Thread(target=cls.http.serve_forever,daemon=True);cls.thread.start()
 @classmethod
 def tearDownClass(cls):
  cls.http.shutdown();cls.http.server_close();cls.thread.join();cls.temp.cleanup()
 def request(self,path,method='GET',headers=None,data=None):
  try:
   with urlopen(Request(self.url+path,data=data,headers=headers or {},method=method),timeout=5) as r:return r.status,r.read(),dict(r.headers)
  except HTTPError as r:
   with r:return r.code,r.read(),dict(r.headers)
 def test_no_session_no_private_access(self):
  self.assertEqual(self.request('/status')[0],403)
  self.assertEqual(self.request('/download')[0],403)
  self.assertEqual(self.request('/health')[0],200)
 def test_entrypoint_sets_private_cookie(self):
  code,body,headers=self.request('/?token=test-session-token')
  self.assertEqual(code,200);self.assertIn(b'RYGAR SATURN',body)
  self.assertIn('HttpOnly',headers['Set-Cookie']);self.assertIn('SameSite=Strict',headers['Set-Cookie'])
 def test_cross_origin_upload_rejected(self):
  self.assertEqual(self.request('/build','POST',{'Cookie':'rygar_session=test-session-token','Origin':'https://example.invalid'},b'not a rom')[0],403)
  self.assertFalse((Path(self.temp.name)/'upload/rygar.zip').exists())
 def test_declared_oversized_zip_rejected_before_read(self):
  self.assertEqual(self.request('/build','POST',{'Cookie':'rygar_session=test-session-token','Content-Length':str(65*1024*1024)},b'')[0],400)
 def test_cancel_stops_only_its_build_process_group(self):
  p=subprocess.Popen([sys.executable,'-c','import time;time.sleep(60)'],start_new_session=True)
  self.module.PROCESS=p
  try:
   self.assertEqual(self.request('/cancel','POST',{'Cookie':'rygar_session=test-session-token'},b'')[0],200)
   self.assertEqual(p.wait(timeout=5),-signal.SIGTERM)
   self.assertTrue(self.module.CANCEL.is_set())
  finally:
   if p.poll() is None:os.killpg(p.pid,signal.SIGTERM);p.wait()
   self.module.PROCESS=None
if __name__=='__main__':unittest.main()
