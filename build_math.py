"""Local x64 UCRT build from the checked-out sources. No Windows installations."""
from pathlib import Path
import subprocess as sp, concurrent.futures, os, sys, shutil
root=Path(__file__).resolve().parent
os.chdir(root)
build=root/'build'
build.mkdir(exist_ok=True)
sdk=root/'ucrt64'
out=root/'AirPlayMath'
bench='--bench' in sys.argv
dist=root/'AirPlay-Windows-x64-portable'
os.environ.update(TEMP=str(build),TMP=str(build),TMPDIR=str(build),PATH=f"{sdk}/bin;{dist};"+os.environ['PATH'])
ux=Path('source/libuxplay')
inc=['source/src',ux,ux/'lib/playfair',ux/'lib/llhttp','packages',sdk/'include/gstreamer-1.0',sdk/'include/glib-2.0',sdk/'lib/glib-2.0/include']
flags='-O2 -DAIRPLAY_MATH -DNOHOLD -DPLIST_210 -DPLIST_230 -DOPENSSL_API_COMPAT=0x10101000L -D_WIN32_WINNT=0x0A00 -DNDEBUG'.split()+['-I'+str(p) for p in inc]
qt=['-I'+str(sdk/'include/qt6'/d) for d in ('','QtCore','QtGui','QtWidgets')]
def compile_obj(f):
    instrument=bench and f.name=='math.cpp'
    obj=build/(f.name+('.bench.o' if instrument else '.o'))
    dep=[f,Path('source/src/math_video.h')]
    if f.name in ('uxplay.cpp','dns_sd.c','mdnsd.c'):
        dep.extend([Path('source/src/math_lan.h'),ux/'lib/mdnsd/mdnsd.h'])
    if f.name=='math.cpp':
        dep.extend(Path('source/src')/name for name in ('math_test.inc','math_panel.h','math_style.h'))
    if instrument: dep.append(Path('source/src/math_bench.inc'))
    if obj.exists() and obj.stat().st_mtime>max(x.stat().st_mtime for x in dep) and '--clean' not in sys.argv: return obj
    if f.suffix=='.c':
        cmd=['gcc','-std=gnu11','-DSTANDALONE','-DTARGET_POSIX','-D_REENTRANT','-D_FILE_OFFSET_BITS=64']
    else:
        cmd=['g++','-std=gnu++17']+qt
        if instrument: cmd.append('-DMATH_BENCH')
    rc=sp.run(cmd+flags+['-c',str(f),'-o',str(obj)],stdout=sp.PIPE,stderr=sp.STDOUT)
    (build/(f.name+'.log')).write_bytes(rc.stdout)
    if rc.returncode: print('ERROR',f,rc.returncode,flush=True);return None
    return obj
files=[p for d in ['lib','lib/llhttp','lib/playfair','lib/dns_sd','renderers'] for p in (ux/d).glob('*.c') if p.name in ['video_renderer.c','audio_renderer.c','mux_renderer.c'] or d!='renderers']+[ux/'uxplay.cpp']+list(Path('source/src').glob('math*.cpp'))
files.append(ux/'lib/mdnsd/mdnsd.c')
with concurrent.futures.ThreadPoolExecutor(5) as pool:
    objs=list(pool.map(compile_obj,files))
if None in objs: sys.exit(1)
print('Built',len(objs),'objects')
if '--objects' in sys.argv: sys.exit(0)
sp.run(['windres','math.rc','-O','coff','-o',str(sdk/'lib/default-manifest.o')],cwd='source/src',check=True)
libs='Qt6Widgets Qt6Gui Qt6Core gstapp-1.0 gstvideo-1.0 gstbase-1.0 gstreamer-1.0 gobject-2.0 glib-2.0 plist-2.0 crypto wsock32 iphlpapi ws2_32 pthread user32'.split()
out.mkdir(exist_ok=True)
sp.run(['g++','-mwindows','-s','-o',str(out/('BenchVideo.exe' if bench else 'AirPlayMath.exe'))]+[str(o) for o in objs]+['-l'+l for l in libs],check=True)
