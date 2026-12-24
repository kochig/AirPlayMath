"""Copy the finished portable folder and verify it. No unrelated files are overwritten."""
from pathlib import Path
import shutil,hashlib
source=Path(__file__).resolve().parent/'AirPlayMath'
dest=Path(r'C:\AirPlayMath')
def digest(p):
    with p.open('rb') as f: return hashlib.file_digest(f,'sha256').digest()
def main():
    if dest.is_symlink() or dest.is_junction() or dest.resolve()!=dest:
        raise RuntimeError('Destination is a link')
    dest.mkdir(exist_ok=True)
    files=[f for f in source.rglob('*') if f.is_file() and f.name not in ('registry.bin','windows.ini')]
    exe=source/'AirPlayMath.exe'
    files.remove(exe)
    files.append(exe)
    for f in files:
        target=dest/f.relative_to(source)
        if target.resolve()!=target: raise RuntimeError('Link: '+str(target))
        if target.exists() and digest(target)!=digest(f):
            raise FileExistsError('Different file already exists: '+str(target))
    for f in files:
        target=dest/f.relative_to(source)
        if not target.exists():
            target.parent.mkdir(parents=True,exist_ok=True)
            with f.open('rb') as src,target.open('xb') as dst:
                shutil.copyfileobj(src,dst)
        if digest(target)!=digest(f): raise RuntimeError('Copy failed: '+str(target))
    print('OK',len(files),'files verified.',dest/'AirPlayMath.exe')
if __name__=='__main__':main()
