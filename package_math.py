from pathlib import Path
import os,shutil,subprocess
root=Path(__file__).resolve().parent
os.chdir(root)
out=root/'AirPlayMath'
out.mkdir(exist_ok=True)
shutil.copy2(root/'source/docs/AirPlayMath.txt',out/'README.txt')
dist=root/'AirPlay-Windows-x64-portable'
sdk=root/'ucrt64'
for folder in ['etc','lib','libexec','share']:
    shutil.copytree(dist/folder,out/folder,dirs_exist_ok=True)
for path in dist.glob('*.dll'):
    if not path.name.lower().startswith(('qt6','libicu')):
        shutil.copy2(path,out)
for name in 'libcrypto-4-x64 libz-1 libicudt79 libicuin79 libicuuc79 Qt6Core Qt6Gui Qt6Widgets'.split():
    shutil.copy2(sdk/'bin'/(name+'.dll'),out)
for plugin in ['platforms/qwindows.dll','platforms/qoffscreen.dll']:
    (out/plugin).parent.mkdir(exist_ok=True)
    shutil.copy2(sdk/'share/qt6/plugins'/plugin,out/plugin)
(out/'resources').mkdir(exist_ok=True)
shutil.copy2(root/'source/src/airplaymath.ico',out/'resources/icon.ico')
(out/'licenses').mkdir(exist_ok=True)
for license in ['source/libuxplay/LICENSE','source/libuxplay/lib/llhttp/LICENSE-MIT','source/libuxplay/lib/playfair/LICENSE.md',dist/'LICENSE.rtf']:
    shutil.copy2(license,out/'licenses')
shutil.copytree(sdk/'share/licenses',out/'licenses/msys2',dirs_exist_ok=True)
from package_bonjour import package_bonjour
package_bonjour()
for color,size in [('blue','640x360'),('red','360x640'),('green','960x540')]:
    subprocess.run(['ffmpeg.exe','-hide_banner','-loglevel','error','-y','-f','lavfi','-i','color='+color+':size='+size,'-frames:v','1','-c:v','libx264','-preset','ultrafast','-tune','zerolatency','-f','h264',str(out/'resources'/(color+'.h264'))],check=True)
