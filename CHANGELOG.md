# Changelog

## 1.9.1

- A successful upgrade to a newer version shows a quiet Windows notification
  with the version and what's new. No notification on fresh installation,
  failure, or reinstalling the same version.
- Existing one-click updates continue to preserve the capture folder, hotkey,
  startup preference and screenshots.
- Added GitHub release tooling and product/version metadata to the upgrade
  helper. This build remains unsigned.

## 1.9.0

- Updates replace a matching per-user installation in place. Setup asks the
  running copy to close and starts it again only if it was open.

## Earlier

- Rectangle captures save a PNG and copy the image to the clipboard.
- Custom global capture shortcut, configurable capture folder, Liquid Glass
  overlay and tray menu, and Windows accessibility fallbacks.
