#!/bin/bash
# Build the app once, then package the identical binary in both formats.
set -euo pipefail
cd "$(dirname "$0")"
bash build.sh
makensis -WX -V2 installer/SignalEQ.nsi
python3 - <<'PY'
from hashlib import sha256
from pathlib import Path
import re
import struct
from zipfile import ZipFile, ZIP_DEFLATED

exe = Path('SignalEQ.exe').read_bytes()
for notice in [Path('LICENSE'), *Path('licenses').glob('*.txt')]:
    assert notice.read_bytes() in exe, notice
target = Path('build/SignalEQ-Windows-x64.zip')
with ZipFile(target, 'w', compression=ZIP_DEFLATED) as archive:
    archive.write('SignalEQ.exe', 'SignalEQ/SignalEQ.exe')
with ZipFile(target) as archive:
    assert archive.testzip() is None
    assert archive.namelist() == ['SignalEQ/SignalEQ.exe']
    assert archive.read('SignalEQ/SignalEQ.exe') == exe
header = Path('src/version.h').read_text()
major, minor, patch = [int(re.search(rf'#define SIGNALEQ_{part} (\d+)', header)[1])
                       for part in ('MAJOR', 'MINOR', 'PATCH')]
version = f'{major}.{minor}.{patch}'
setup = Path('build/SignalEQ-Setup-x64.exe')
# Check the Windows VS_FIXEDFILEINFO signature and both numeric versions.
# The structure revision at offset 4 differs between NSIS and the app.
fixed = struct.pack('<4I', *[major << 16 | minor, patch << 16] * 2)
for binary in (exe, setup.read_bytes()):
    offset = binary.index(struct.pack('<I', 0xFEEF04BD)) + 8
    assert binary[offset:offset+16] == fixed
    assert version.encode('utf-16le') in binary[offset:]

release = Path('build') / f'v{version}'
release.mkdir(exist_ok=True)
checksums = []
for artifact, kind in [(setup, 'Setup-x64.exe'), (target, 'Portable-x64.zip')]:
    name = f'SignalEQ-v{version}-{kind}'
    payload = artifact.read_bytes()
    (release / name).write_bytes(payload)
    checksums.append(f'{sha256(payload).hexdigest()}  {name}\n')
(release / 'SHA256SUMS').write_text(''.join(checksums), encoding='ascii')
print(f'Release files ready in {release}')
PY
