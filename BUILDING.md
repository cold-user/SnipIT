# Build and test

On Debian 13 or matching Linux environment with GNU Make, Python 3, MinGW-w64
and NSIS 3.11 (including the amd64 Unicode stubs):

```sh
sudo apt-get install make g++ g++-mingw-w64-x86-64 nsis python3 7zip
make release
```

The build cross-compiles the app, upgrade helper, and Windows smoke tests.
It packages the installer, independently compares the payloads with the build
files, and produces `build/SnipIT-Setup-1.9.1-x64.zip` and
`build/SHA256SUMS.txt`. Build outputs stay under `build/`. The GitHub Actions
workflow runs the same recipe on a hosted runner with Debian 13. Run `make test` for platform-independent
rectangle, dimming, outline, glass optics, contrast, spring and shortcut-setting tests. The icon is checked in; only regenerating it needs
Pillow (`python3 icon.py`). After extracting a source ZIP, copy the contents of
the SnipIT directory, including .github, into the root of your GitHub repo.
The workflow uploads an unsigned CI artifact. It does not publish releases.
See [GitHub release instructions](docs/GITHUB-RELEASE.md). The recipe is
repeatable; it does not promise byte-identical builds across different
compiler, compression-tool, or package versions.

To compare this release against locally extracted SnipIT 1.6.0 source,
run `make benchmark BASELINE=/path/to/extracted/SnipIT-1.6.0/SnipIT`.
This compares pixels and CPU time for the crop, fallback clipboard bitmap,
and glass at 100% and 200% scaling. It does not measure Windows UI latency.

When publishing a new version, keep the versions in `src/release.hpp`,
`src/app.rc`, `src/app.manifest` and `installer.nsi` in sync and edit the
short update text in `src/release.hpp`.

## Windows release checks

In a disposable Windows user account, you can run
`tests/upgrade-smoke.ps1 -OldInstaller <old.exe> -NewInstaller <new.exe>`
to verify one-click replacement while the app runs, automatic tray restart,
and settings/screenshots preservation. Add `-VerifyRollback` to hold the
old executable open during an initial upgrade attempt and check restoration.
Also try running setup with a visible in-progress selection, and with an
existing installation that is not running. The update must not open the
capture overlay or launch the full app if it was closed. With notifications
on, confirm a single version/changelog notification on a successful upgrade,
including from a closed app. Confirm that installing that version again,
a fresh install and the locked-file failure do not send an update notice.
Check that Windows can dismiss the banner automatically.
Run `make windows-test` to build the standalone smoke tests. On Windows,
`build/windows-output-test.exe` checks PNG and disk output in a temporary
folder, and `build/windows-overlay-test.exe` checks actual opaque GDI blits
and exact selection colors in two memory device contexts.

Use a disposable Windows account for a first install. Verify startup/shortcut
options and a non-default folder containing spaces. Check the default on a
clean install. Then reinstall with a non-default shortcut and verify the
tray label, capture with the new shortcut only, and the same shortcut after
restarting and on the next reinstall. With another app reserving the shortcut,
confirm the installer warns, the tray remains usable, and **Retry shortcut**
works once the other app releases it. From the tray, change the shortcut
without reinstalling and verify that a conflict or Cancel keeps the old
shortcut active. Right-click the tray icon at different screen edges and at
different scaling levels, and verify all actions, arrow-key navigation,
mnemonics, and dismissal. Open the overlay over a high-contrast
desktop and drag in both directions. Draw a thin rectangle and a rectangle
that crosses monitors at different scaling levels. Check the instruction badge
on a secondary display. Check that the card is readable over a bright desktop.
Repeat with Windows transparency effects and animation effects each disabled,
and with a contrast theme active. Check that the entire outside area darkens as soon
as a drag starts. The white frame and dimming must stay outside the rectangle, and neither should appear in the PNG or clipboard image. Check that
Esc and a click without dragging create no files and preserve the clipboard.
Check sign-in startup after restarting.
Try changing to an unwritable folder and confirm the old folder remains.
Test an unavailable output directory and confirm paste still works. Check that
a failed save leaves no partial .png file. Exit via
the tray, uninstall, and confirm the saved images remain.
