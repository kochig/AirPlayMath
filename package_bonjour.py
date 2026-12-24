"""Include the upstream x64 Bonjour files. Never execute or install a service."""
import hashlib
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parent
FILES = {
    'dnssd.dll': 'ee2a2a464c6e0ae5c2d2954bc934399b135f670e4eea0830e885502d7b90e847',
    'mDNSResponder.exe': '7012a818c69dc05cb72e5dcf365d9718345394ea108fb2543dac955dbcddd9c2',
}


def package_bonjour():
    source = ROOT / 'AirPlay-Windows-x64-portable'
    app = ROOT / 'AirPlayMath'
    folder = app / 'Bonjour'
    for name, expected in FILES.items():
        if hashlib.sha256((source / name).read_bytes()).hexdigest() != expected:
            raise RuntimeError(f'Unexpected Bonjour build. Review source and licenses for {name}.')
    folder.mkdir(parents=True, exist_ok=True)
    for name in FILES:
        target = (app if name == 'dnssd.dll' else folder) / name
        shutil.copyfile(source / name, target)
        if hashlib.sha256(target.read_bytes()).hexdigest() != FILES[name]:
            raise RuntimeError(f'Copy verification failed for {name}')
    shutil.copyfile(ROOT / 'packages/Bonjour-NOTICES.txt', folder / 'NOTICES.txt')
    shutil.copyfile(app / 'licenses/msys2/qt6-base/Apache-2.0.txt', folder / 'Apache-2.0.txt')
    (folder / 'README.txt').write_text("""Bonjour для Windows x64

Чтобы начать показ, запустите AirPlayMath.exe в основной папке.
Оставьте dnssd.dll рядом с программой. Если системная служба Bonjour
не запущена, AirPlayMath использует встроенное обнаружение в локальной сети.

mDNSResponder.exe — дополнительный компонент службы Bonjour для Windows.
Запускать его вручную для обычной работы не требуется. AirPlayMath не
устанавливает эту службу и не заменяет существующую.

Оба файла взяты из комплекта AirPlay-Windows x64 portable.
https://github.com/Thomas-lab17/AirPlay-Windows

Исходный проект Apple mDNSResponder
https://github.com/apple-oss-distributions/mDNSResponder/tree/rel/mDNSResponder-2881

Сведения о сборке и изменениях проекта AirPlay-Windows находятся
в исходниках AirPlayMath в файлах source/scripts/build-bonjour.ps1
и source/mdnsresponder-patches/2881.patch. Тексты лицензий и уведомления
приведены в NOTICES.txt и Apache-2.0.txt.
""", encoding='utf-8-sig')
    print('Bonjour files verified. No service changes.')


if __name__ == '__main__':
    package_bonjour()
