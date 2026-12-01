#!/usr/bin/env python3
"""Publish verified desktop artifacts from temporary Git blobs in GitHub Actions.

The large files are not added to the source tree or its clone history. This
helper runs only on the maintainer's release runner, never in the application.
"""
import argparse,base64,hashlib,http.client,json,os,re,tempfile,time
from pathlib import Path
from urllib.request import Request,urlopen
from urllib.error import HTTPError
from urllib.parse import urlparse,quote


def main():
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--manifest',type=Path,required=True);ap.add_argument('--publish',action='store_true');a=ap.parse_args()
 token=os.environ['GITHUB_TOKEN'];repo=os.environ['GITHUB_REPOSITORY'];commit=os.environ['GITHUB_SHA']
 if not re.fullmatch(r'[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+',repo):raise SystemExit('Invalid repository')
 base='https://api.github.com/repos/'+repo
 headers={'Authorization':'Bearer '+token,'Accept':'application/vnd.github+json','X-GitHub-Api-Version':'2022-11-28','User-Agent':'Rygar-Saturn-Release'}
 def api(path,method='GET',body=None):
  data=None if body is None else json.dumps(body).encode()
  with urlopen(Request(base+path,data=data,headers=headers,method=method),timeout=120) as r:return json.load(r)
 manifest=json.loads(a.manifest.read_text())
 if not manifest.get('ready'):raise SystemExit('Artifact staging is not complete')
 tag=manifest['version']
 if tag!='RC1':raise SystemExit('Unexpected release version')
 releases=api('/releases?per_page=100');release=next((x for x in releases if x['tag_name']==tag),None)
 if release is None:release=api('/releases','POST',{'tag_name':tag,'target_commitish':commit,'name':manifest['title'],'body':manifest['notes'],'draft':True,'prerelease':True})
 elif not release['draft']:
  # Existing published releases are not silently replaced or retagged.
  print('Release already published:',release['html_url']);return
 with tempfile.TemporaryDirectory(prefix='rygar-release-') as td:
  for asset in manifest['assets']:
   name=asset['name']
   if Path(name).name!=name or not name.startswith('Rygar-Saturn-') and name!='SHA256SUMS.txt':raise SystemExit('Invalid asset name')
   existing=next((x for x in release.get('assets',[]) if x['name']==name),None)
   if existing and existing.get('size')==asset['bytes'] and existing.get('digest')=='sha256:'+asset['sha256']:
    print('Already verified:',name);continue
   if existing:raise SystemExit('A different release asset already exists: '+name)
   target=Path(td)/name;sha256=hashlib.sha256();size=0
   with target.open('wb') as f:
    for chunk in asset['chunks']:
     sha=chunk['sha']
     if not re.fullmatch(r'[0-9a-f]{40}',sha):raise SystemExit('Invalid blob SHA')
     blob=api('/git/blobs/'+sha)
     if blob.get('encoding')!='base64':raise SystemExit('Unsupported blob encoding')
     payload=base64.b64decode(blob['content']);expected=hashlib.sha1(b'blob '+str(len(payload)).encode()+b'\0'+payload).hexdigest()
     if expected!=sha or len(payload)!=chunk['bytes']:raise SystemExit('Artifact chunk integrity error')
     f.write(payload);sha256.update(payload);size+=len(payload)
   if size!=asset['bytes'] or sha256.hexdigest()!=asset['sha256']:raise SystemExit('Full artifact integrity error: '+name)
   # Stream the file to GitHub's documented upload endpoint, not into memory.
   url=urlparse(release['upload_url'].split('{',1)[0]+'?name='+quote(name,safe=''))
   if url.scheme!='https' or url.hostname!='uploads.github.com':raise SystemExit('Unexpected upload destination')
   conn=http.client.HTTPSConnection(url.hostname,timeout=600)
   conn.putrequest('POST',url.path+'?'+url.query)
   for k,v in headers.items():conn.putheader(k,v)
   conn.putheader('Content-Type','application/octet-stream');conn.putheader('Content-Length',str(size));conn.endheaders()
   with target.open('rb') as f:
    while payload:=f.read(1024*1024):conn.send(payload)
   response=conn.getresponse();result=json.loads(response.read());conn.close()
   if response.status!=201:raise SystemExit('Asset upload failed: '+str(response.status))
   if result.get('size')!=size:raise SystemExit('Uploaded size mismatch')
   print('Uploaded and verified:',name,asset['sha256'],flush=True)
  release=api('/releases/'+str(release['id']))
  names={x['name'] for x in release['assets']}
  if names!={x['name'] for x in manifest['assets']}:raise SystemExit('Release asset set differs from manifest')
  changes={'name':manifest['title'],'body':manifest['notes'],'target_commitish':commit}
  if a.publish:changes['draft']=False
  release=api('/releases/'+str(release['id']),'PATCH',changes)
  print(('Published: ' if a.publish else 'Draft ready: ')+release['html_url'])
if __name__=='__main__':main()
