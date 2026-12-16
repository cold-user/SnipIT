"""Export the reviewed source allowlist, without build files or private data."""
from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parent
ITEMS = (
    '.github/workflows/build.yml', '.gitignore', 'BUILDING.md', 'CHANGELOG.md',
    'LICENSE', 'Makefile', 'PRIVACY.md', 'README.md', 'SIGNING.md', 'THIRD_PARTY.md',
    'docs/GITHUB-RELEASE.md', 'docs/SIGNPATH-APPLICATION-DRAFT.md',
    'hotkey.nsh', 'icon.py', 'installer.nsi', 'source.py', 'tools/release_assets.py',
    'src/app.manifest', 'src/app.rc', 'src/appearance.hpp', 'src/crop.hpp',
    'src/dim_strip.hpp', 'src/hotkey.hpp', 'src/main.cpp', 'src/output.hpp',
    'src/release.hpp', 'src/resources.h', 'src/shade.hpp', 'src/snipit.ico',
    'src/surface.hpp', 'src/tray_menu.hpp', 'src/update_notice.hpp',
    'src/upgrade_tx.hpp', 'src/upgrader.cpp', 'src/upgrader.rc', 'src/visual.hpp',
    'tests/crop.cpp', 'tests/hotkey.cpp', 'tests/performance.cpp',
    'tests/performance.py', 'tests/upgrade-smoke.ps1', 'tests/upgrade.cpp',
    'tests/visual.cpp', 'tests/windows-output.cpp', 'tests/windows-overlay.cpp',
)

def create():
    build = ROOT / 'build'
    build.mkdir(exist_ok=True)
    with ZipFile(build / 'SnipIT-source.zip', 'w') as archive:
        for name in sorted(ITEMS):
            path = ROOT / name
            if path.is_symlink() or not path.is_file():
                raise SystemExit(f'Expected a regular source file: {name}')
            entry = ZipInfo('SnipIT/' + name)
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, path.read_bytes(), compress_type=ZIP_DEFLATED, compresslevel=9)

if __name__ == '__main__':
    create()
