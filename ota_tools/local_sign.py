import ctypes as c, os, re, secrets, subprocess, sys
from pathlib import Path
class Blob(c.Structure):
    _fields_=[('size',c.c_uint32),('data',c.c_void_p)]
def dpapi(data,init):
    buf=c.create_string_buffer(data)
    src=Blob(len(data),c.addressof(buf)); dst=Blob()
    fn=c.windll.crypt32.CryptProtectData if init else c.windll.crypt32.CryptUnprotectData
    if not fn(c.byref(src),None,None,None,None,1,c.byref(dst)): raise c.WinError()
    try: return c.string_at(dst.data,dst.size)
    finally: c.windll.kernel32.LocalFree(c.c_void_p(dst.data))
base=Path.home()/'LCARS47-private-backup'
key=base/'lcars47-ota.pem'; pwd=key.with_suffix('.dpapi')
tool=Path(__file__).with_name('ota47_tool.py'); header=tool.parent.parent/'WaveshareDeskBot/OtaPublic.h'
if sys.argv[1:]==['init']:
    if key.exists() or header.exists(): raise SystemExit('Already initialized')
    with pwd.open('xb') as f: f.write(dpapi(secrets.token_urlsafe(36).encode(),True))
    args=['genkey','--private',key,'--header',header,'--running-version','1']
elif len(sys.argv)==3:
    match=re.search(r'define\s+OTA47_RUNNING_VERSION\s+(\d+)',header.read_text())
    if not match: raise SystemExit('Missing version')
    version=match[1]
    args=['sign','--key',key,'--version',version,'--in',sys.argv[1],'--out',sys.argv[2]]
else: raise SystemExit('init OR image.bin output.ota47')
subprocess.run([sys.executable,tool,*args,'--pass-env','OTA47_PASS'],env=dict(os.environ,OTA47_PASS=dpapi(pwd.read_bytes(),False).decode()),check=True)
