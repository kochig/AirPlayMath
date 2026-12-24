"""Bundle the native slice of each reachable Qt, AirPlay and GStreamer library."""
import os, platform, hashlib, subprocess, shutil, sys
from pathlib import Path

def run(*args):
    subprocess.run(args, check=True)

def read(*args):
    return subprocess.check_output(args, text=True)

sdk = Path('build/sdk').resolve()
qt = sdk / 'qt'
gst = sdk / 'gst'
openssl = Path(sys.argv[1])
app = Path('build/native/AirPlayMath.app').resolve()
contents = app / 'Contents'
binary = contents / 'MacOS/AirPlayMath'
res = contents / 'Resources'
fw = contents / 'Frameworks'
plugins = contents / 'PlugIns'
licenses = res / 'licenses'
arch = platform.machine()
for folder in (fw, plugins, res, licenses):
    folder.mkdir(exist_ok=True, parents=True)
(res/'qt.conf').write_text('[Paths]\nPlugins = PlugIns\n')
shutil.copytree('macos/resources',res/'resources',dirs_exist_ok=True)
shutil.copyfile('LICENSE',licenses/'GPL-3.txt')
shutil.copyfile('macos/README.md',res/'README.md')
for src in ('source/libuxplay/lib/llhttp/LICENSE-MIT','source/libuxplay/lib/playfair/LICENSE.md',
            'source/docs/LICENSE.rtf','macos/Components.md'):
    shutil.copyfile(src,licenses/Path(src).name)
for folder in [gst/'share/licenses', gst/'share/doc', sdk/'libplist-2.9.0', openssl, qt/'licenses']:
    if not folder.is_dir(): continue
    for f in folder.rglob('*'):
        if (f.is_file() and f.stat().st_size < 2000000 and
            f.name.upper().startswith(('COPYING','LICENSE','NOTICE','COPYRIGHT','LGPL','GPL'))):
            out = licenses/folder.name/f.relative_to(folder)
            out.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(f,out)

iconset = Path('build/AirPlayMath.iconset')
iconset.mkdir(exist_ok=True)
for size in (16,32,128,256,512):
    for scale in (1,2):
        name = f"icon_{size}x{size}" + ('@2x' if scale==2 else '') + '.png'
        run('sips','-z',str(size*scale),str(size*scale),'macos/mark.png','--out',iconset/name)
run('iconutil','-c','icns',iconset,'-o',res/'AirPlayMath.icns')

roots = [qt/'lib', sdk/'plist/lib', openssl/'lib', gst/'lib']
def resolve(ref, src):
    if ref.startswith(('/System/Library/', '/usr/lib/')): return None
    if '.framework/' in ref:
        # Qt binaries use @rpath/QtCore.framework/Versions/A/QtCore.
        tail = ref.split('.framework/')[0].split('/')[-1]+'.framework/'+ref.split('.framework/')[1]
        q = qt/'lib'/tail
        if q.is_file(): return q
    name = Path(ref).name
    candidates = [Path(ref.replace('@loader_path',str(src.parent))), src.parent/name]
    candidates += [d/name for d in roots]
    for f in candidates:
        if f.is_file(): return f
    raise RuntimeError(f'Unresolved library {ref} from {src}')

def destination(f):
    if '.framework/' not in str(f): return fw/f.name
    return fw/f.relative_to(qt/'lib')

def signed(f):
    # Re-sign after lipo/install_name_tool, inside out. No Developer ID is used.
    run('codesign','--force','--sign','-','--timestamp=none',f)

seen = {}
def install(src, dest):
    if dest in seen:
        if src.resolve()!=seen[dest]: raise RuntimeError(f'Library name collision: {dest}')
        return
    seen[dest] = src.resolve()
    dest.parent.mkdir(parents=True,exist_ok=True)
    if src != dest:
        slices = read('lipo','-archs',src).split()
        if arch not in slices: raise RuntimeError(f'{src}: missing {arch}')
        if len(slices)>1: run('lipo',src,'-thin',arch,'-output',dest)
        else: shutil.copyfile(src,dest)
        dest.chmod(0o755)
    if '.framework/' in str(dest):
        version = dest.parent
        frame = version.parent.parent
        shutil.copytree(src.parent/'Resources', version/'Resources',dirs_exist_ok=True)
        for link,target in [(frame/'Versions/Current',version.name),
                            (frame/'Resources','Versions/Current/Resources'),
                            (frame/dest.name,'Versions/Current/'+dest.name)]:
            if not link.is_symlink(): link.symlink_to(target)
    ids = read('otool','-D',dest).splitlines()[1:] if dest!=binary else []
    ident = ids[0].strip() if ids else None
    changes = []
    if ident and fw in dest.parents:
        changes += ['-id','@rpath/'+str(dest.relative_to(fw))]
    for line in read('otool','-L',dest).splitlines()[1:]:
        ref = line.strip().split(' (compatibility version')[0]
        if ref==ident: continue
        dep = resolve(ref,src)
        if not dep: continue
        target = destination(dep)
        install(dep,target)
        new = '@rpath/'+str(target.relative_to(fw))
        if new!=ref: changes += ['-change',ref,new]
    lines=read('otool','-l',dest).splitlines()
    for i,line in enumerate(lines):
        if line.strip()=='cmd LC_RPATH':
            old=lines[i+2].strip().split(' (offset')[0][5:]
            if old.startswith('/') and not old.startswith(('/System/','/usr/lib/')):
                changes+=['-delete_rpath',old]
    if changes:
        run('install_name_tool',*changes,dest)

install(binary,binary)
for kind, name in [('platforms','libqcocoa.dylib'),('styles','libqmacstyle.dylib')]:
    src=qt/'plugins'/kind/name
    if kind=='styles' and not src.exists(): continue
    install(src,plugins/kind/name)
required = 'app coreelements libav playback typefindfunctions videoparsersbad videoconvertscale audioconvert audioresample volume level autodetect osxaudio'.split()
for key in required + ['audioparsers','rawparse','videofilter','audiofx']:
    src = gst/'lib/gstreamer-1.0'/f'libgst{key}.dylib'
    if key not in required and not src.is_file(): continue
    install(src,plugins/'gstreamer-1.0'/src.name)
for f in seen:
    for line in read('otool','-L',f).splitlines()[1:]:
        dep = line.strip().split(' (compatibility version')[0]
        if dep.startswith(('/usr/lib/','/System/Library/')): continue
        if dep.startswith('@rpath/') and (fw/dep[7:]).is_file(): continue
        if f!=binary and dep in read('otool','-D',f).splitlines()[1:]: continue
        raise RuntimeError(f'Unbundled dependency: {f} -> {dep}')
    if f!=binary and '.framework/' not in str(f): signed(f)
for frame in fw.glob('*.framework'): signed(frame)
signed(app)
run('codesign','--verify','--deep','--strict','--verbose=2',app)
print('Verified',len(seen),'Mach-O binaries for',arch)
