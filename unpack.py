import hashlib,pathlib,subprocess
from concurrent.futures import ThreadPoolExecutor
root=pathlib.Path(__file__).resolve().parent
cache=root/'packages'
def extract(line):
    f,h=line.split()
    p=cache/f
    if hashlib.sha256(p.read_bytes()).hexdigest()!=h:raise RuntimeError(f)
    if '-gcc-libs-' in f: return # meta package
    subprocess.run(['tar.exe','-xf',str(p),'-C',str(root),'ucrt64'],check=True)
with ThreadPoolExecutor(4) as pool:
    list(pool.map(extract,(cache/'complete.txt').read_text().splitlines()))
