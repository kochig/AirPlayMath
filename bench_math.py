"""Build a test-only frontend and measure the local H.264 path with no screen capture."""
from pathlib import Path
import os, subprocess as sp, sys, shutil
os.chdir(Path(__file__).resolve().parent)
work=Path('build/latency')
work.mkdir(parents=True,exist_ok=True)
sp.run(['ffmpeg.exe','-hide_banner','-loglevel','error','-f','lavfi','-i',
        'testsrc2=size=1920x1080:rate=60','-frames:v','180','-c:v','libx264',
        '-preset','veryfast','-tune','zerolatency','-x264-params','aud=1:keyint=60:bframes=0',
        '-pix_fmt','yuv420p','-b:v','8M','-an','-y',str(work/'1080.h264')],check=True)
sp.run([sys.executable,'build_math.py','--bench'],check=True)
exe=Path('AirPlayMath/BenchVideo.exe')
try:
    for rate in ('30','60'):
        env=dict(os.environ,BENCH_CASE='avdec_h264 thread-type=slice max-threads=4',BENCH_FPS=rate)
        p=sp.run([str(exe),'--self-test'],env=env,stdout=sp.PIPE,timeout=90,check=True)
        print(p.stdout.decode().strip())
        (work/f'latest-{rate}.txt').write_bytes(p.stdout)
finally:
    exe.replace(work/'BenchVideo.exe')
