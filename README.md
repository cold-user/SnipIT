# SnipIT

A lightweight, open-source snipping tool for Windows 10 (version 1607 or later)
and Windows 11, x64. No accounts, telemetry, runtime downloads, or admin access.

## Install

Download the Windows x64 installer ZIP from this repository's GitHub Releases
page. Extract it and run `SnipIT-Setup-1.9.1-x64.exe`. The current release is
unsigned; see the [code signing policy](SIGNING.md).

On first install, choose a shortcut, where to save screenshots and whether
SnipIT should start at sign-in. The defaults are **Ctrl+Shift+Z** and
**Pictures → SnipIT**.

## Use

- Press your shortcut or click the tray icon. Drag a rectangle, then release
  to copy the image and save a PNG. **Esc** cancels.
- The clear selection preserves the original colors. The dimmed area, frame
  and Liquid Glass overlay never appear in the capture.
- Right-click the tray icon to change the shortcut or folder, toggle sign-in
  startup, or exit. The UI respects Windows contrast, animation and
  transparency settings.

## Update or uninstall

Run a newer installer over a matching per-user SnipIT installation. It
closes and restarts SnipIT if it was running, without asking you to pick your
settings again. The update preserves existing screenshots. A successful
upgrade to a newer version sends a brief Windows notification with what's
new, subject to your Windows notification settings.

To remove SnipIT, exit it and use **Windows Settings → Apps**. Uninstalling
does not delete your screenshots.

## Project

[Release notes](CHANGELOG.md) · [Build and test](BUILDING.md) ·
[Privacy](PRIVACY.md) · [Code signing policy](SIGNING.md) · [MIT license](LICENSE)

SnipIT works locally. Windows clipboard history or a synced folder can retain
copies if you choose to use those Windows features.
