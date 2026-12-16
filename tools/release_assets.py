"""Compare installer payloads against the build, then export a ZIP and hashes."""
from hashlib import sha256
from os import environ
from pathlib import Path
from re import MULTILINE, search
from subprocess import run
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

BASE = Path(__file__).resolve().parents[1]
OUT = BASE / 'build'
RULE = r'^OutFile "build/(SnipIT-Setup-[0-9.]+-x64\.exe)"$'
match = search(RULE, (BASE / 'installer.nsi').read_text(encoding='utf-8'), flags=MULTILINE)
if not match:
    raise SystemExit('Missing setup output name in installer.nsi.')
setup = OUT / match.group(1)
zip_out = setup.with_suffix('.zip')

with TemporaryDirectory() as work:
    run([environ.get('SEVENZIP', '7z'), 'x', str(setup), '-o' + work], check=True)
    for name in ('SnipIT.exe', 'SnipIT-Upgrade.exe', 'SnipIT-source.zip', 'LICENSE'):
        paths = list(Path(work).rglob(name))
        reference = (BASE if name == 'LICENSE' else OUT) / name
        expected = reference.read_bytes()
        if not paths or any(p.read_bytes() != expected for p in paths):
            raise SystemExit(f'Setup payload does not match the build: {name}')
        print(f'{name}: verified {len(paths)} installer payload copy/copies')

with ZipFile(zip_out, 'w') as release:
    entry = ZipInfo(setup.name)
    entry.create_system = 3
    entry.external_attr = 0o100644 << 16
    release.writestr(entry, setup.read_bytes(), compress_type=ZIP_DEFLATED, compresslevel=9)
with ZipFile(zip_out) as release:
    if release.namelist() != [setup.name] or release.read(setup.name) != setup.read_bytes():
        raise SystemExit('Package ZIP contents do not match setup EXE.')
files = (zip_out, setup)
checksums = ''.join(f'{sha256(f.read_bytes()).hexdigest()}  {f.name}\n' for f in files)
(OUT / 'SHA256SUMS.txt').write_text(checksums, encoding='ascii', newline='\n')
print(checksums, end='')
