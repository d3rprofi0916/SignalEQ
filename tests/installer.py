"""Run the x64 installer in a disposable Wine prefix, never in the user's prefix."""
import argparse
import os
import re
from pathlib import Path
import subprocess
import tempfile
import time

parser = argparse.ArgumentParser()
parser.add_argument('--previous', type=Path, help='Previous SignalEQ installer for an in-place upgrade test')
previous = parser.parse_args().previous
root = Path(__file__).resolve().parents[1]
setup = root / 'build/SignalEQ-Setup-x64.exe'
app = (root / 'SignalEQ.exe').read_bytes()
version_header = (root / 'src/version.h').read_text()
version = '.'.join(re.search(rf'#define SIGNALEQ_{part} (\d+)', version_header)[1]
                   for part in ('MAJOR', 'MINOR', 'PATCH'))
uninstall_key = r'HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\SignalEQ'
run_key = r'HKCU\Software\Microsoft\Windows\CurrentVersion\Run'


def wine(*args, expected=0):
    # Wine background services can inherit pipes long after the child exits.
    with tempfile.TemporaryFile() as output:
        result = subprocess.run(['wine', *args], env=env, stdout=output, timeout=100)
        output.seek(0)
        text = output.read().decode(errors='replace').strip()
    assert result.returncode == expected, (args, result.returncode, text)
    return text


def startup(command):
    wine('reg', 'add', run_key, '/v', 'SignalEQ', '/d', command, '/f')


def uninstall():
    wine(folder / 'Uninstall.exe', '/S')
    # NSIS runs a temporary copy so it can remove its own executable.
    for _ in range(120):
        if not (folder / 'Uninstall.exe').exists():
            break
        time.sleep(.1)
    assert not (folder / 'SignalEQ.exe').exists() and not (folder / 'Uninstall.exe').exists()
    assert not shortcut.exists() and not desktop.exists()
    wine('reg', 'query', uninstall_key, expected=1)
    assert {p.name: p.read_bytes() for p in settings.iterdir()} == original


with tempfile.TemporaryDirectory(prefix='signaleq-test-') as tmp:
    env = dict(os.environ, WINEPREFIX=tmp, WINEDEBUG='-all',
               WINEDLLOVERRIDES='mscoree,mshtml,winemenubuilder.exe=d')
    try:
        subprocess.run(['wineserver', '-p5'], env=env, check=True)
        local = wine('cmd', '/c', 'echo %LOCALAPPDATA%')
        base = Path(tmp, 'drive_c', *local.split('\\')[1:])
        assert base.is_dir()
        folder = base / 'Programs/SignalEQ'
        shortcut = base.parent / 'Roaming/Microsoft/Windows/Start Menu/Programs/SignalEQ.lnk'
        desktop = base.parent.parent / 'Desktop/SignalEQ.lnk'
        assert desktop.resolve().is_relative_to(Path(tmp).resolve())
        settings = base / 'SignalEQ'
        settings.mkdir()
        original = {'profile.speq': b'profile-data', 'language.txt': b'de', 'other': b'keep'}
        for name, content in original.items():
            (settings / name).write_bytes(content)
        other = r'"C:\Portable\SignalEQ.exe" --tray'
        startup(other)
        wine(previous or setup, '/S')
        assert shortcut.exists() and not desktop.exists()
        assert {p.name for p in folder.iterdir()} == {'SignalEQ.exe', 'Uninstall.exe'}
        if previous:
            assert (folder / 'SignalEQ.exe').read_bytes() != app, 'Choose a different application build'
        else:
            assert (folder / 'SignalEQ.exe').read_bytes() == app
        assert 'Uninstall.exe' in wine('reg', 'query', uninstall_key)
        extra = folder / 'keep.bin'
        extra.write_bytes(b'keep')
        if not previous:
            (folder / 'SignalEQ.exe').write_bytes(b'older build')
        tray = f'"{local}\\Programs\\SignalEQ\\SignalEQ.exe" --tray'
        startup(tray)
        wine(setup, '/S')
        assert (folder / 'SignalEQ.exe').read_bytes() == app and shortcut.exists()
        assert {p.name: p.read_bytes() for p in settings.iterdir()} == original
        assert tray in wine('reg', 'query', run_key, '/v', 'SignalEQ')
        assert 'Uninstall.exe' in wine('reg', 'query', uninstall_key)
        assert wine('reg', 'query', uninstall_key, '/v', 'DisplayVersion').endswith(' ' + version)
        # Respect manual changes on silent updates, even without stored flags.
        shortcut.replace(desktop)
        wine(setup, '/S')
        assert desktop.exists() and not shortcut.exists()
        desktop.unlink()
        wine(setup, '/S')
        assert not shortcut.exists() and not desktop.exists()
        startup(other)
        uninstall()
        assert other in wine('reg', 'query', run_key, '/v', 'SignalEQ')
        assert extra.read_bytes() == b'keep'
        wine(setup, '/S', expected=2)  # unrelated directory, no registration
        assert list(folder.iterdir()) == [extra]
        extra.unlink()
        folder.rmdir()
        for option in ('--tray', '--startup'):
            wine(setup, '/S')
            desktop.write_bytes(shortcut.read_bytes())
            wine(setup, '/S')
            assert desktop.exists() and shortcut.exists()
            startup(f'"{local}\\Programs\\SignalEQ\\SignalEQ.exe" {option}')
            uninstall()
            wine('reg', 'query', run_key, '/v', 'SignalEQ', expected=1)
            assert not folder.exists()
    finally:
        subprocess.run(['wineserver', '-w'], env=env, check=True, timeout=60)
    print('Setup OK: install, update, shortcut, uninstall, profile and startup preservation')
