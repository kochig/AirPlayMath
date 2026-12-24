"""Download-only build SDK cache for AirPlayMath, no installer or system changes."""
import concurrent.futures as cf
import hashlib, pathlib, os, subprocess, re
base = pathlib.Path(__file__).resolve().parent
cache = base / "packages"
cache.mkdir(exist_ok=True)
os.chdir(cache)
mirrors = ['https://repo.msys2.org/mingw/ucrt64/', 'https://mirror.msys2.org/mingw/ucrt64/']
def get(name,sha=None,urls=None):
    if not re.fullmatch(r'[\w.~+-]+',name):
        raise ValueError(name)
    dest = pathlib.Path(name)
    if dest.exists() and sha and hashlib.sha256(dest.read_bytes()).hexdigest()==sha:
        return
    for url in urls or [m+name for m in mirrors]:
        tmp = name+'.part'
        rc = subprocess.call(['curl.exe','--proto','=https','--proto-redir','=https','-fsSL','--connect-timeout','20','--retry','2','-o',tmp,url])
        if rc==0 and (not sha or hashlib.sha256(pathlib.Path(tmp).read_bytes()).hexdigest()==sha):
            os.replace(tmp,dest)
            print('OK',name,flush=True)
            return
    raise RuntimeError('Download failed: '+name)
get('ucrt64.db')
raw = subprocess.check_output(['tar.exe','-xOf','ucrt64.db','*/desc']).decode('utf8')
db={}
for item in raw.split('%FILENAME%\n')[1:]:
    f=item.splitlines()[0]
    db[item.split('%NAME%\n')[1].splitlines()[0]]=(f,item.split('%SHA256SUM%\n')[1].splitlines()[0])
names='gcc gcc-libs binutils crt headers winpthreads libwinpthread gmp mpfr mpc isl zlib zstd libiconv gettext-runtime libintl libtre lz4 libxml2 libffi libunistring pcre2 bzip2 xz glib2 libplist gstreamer gst-plugins-base openssl qt6-base libb2 double-conversion icu md4c libpng freetype harfbuzz brotli graphite2'.split()
files=[db['mingw-w64-ucrt-x86_64-'+n] for n in names if 'mingw-w64-ucrt-x86_64-'+n in db]
if len(files)<22: raise RuntimeError('Incomplete MSYS2 index')
with cf.ThreadPoolExecutor(5) as pool:
    jobs=[pool.submit(get,f,h) for f,h in files]
    jobs.append(pool.submit(get,'dns_sd.h',None,['https://raw.githubusercontent.com/apple-oss-distributions/mDNSResponder/rel/mDNSResponder-2881/mDNSShared/dns_sd.h','https://raw.githubusercontent.com/apple-oss-distributions/mDNSResponder/main/mDNSShared/dns_sd.h']))
    for job in jobs: job.result()
pathlib.Path('complete.txt').write_text(''.join(f+' '+h+'\n' for f,h in files))
print('READY')
