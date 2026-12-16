# Privacy

SnipIT is an offline utility. It does not collect telemetry, contact servers,
upload screenshots, require an account, or check for updates over the network.

- Capture starts only on your shortcut or tray command. The frozen screen is
  held temporarily in memory. Canceling discards it.
- A completed snip is copied to your Windows clipboard and saved to
  your chosen folder. If you choose a network folder, it is saved there. Windows clipboard history/sync or your chosen folder's
  sync provider can retain or transfer copies according to your own settings.
- Setup is per Windows user. It stores the chosen save folder and shortcut
  under `HKCU\Software\SnipIT`, and can add an optional Windows sign-in entry
  or desktop shortcut. It also registers a per-user uninstaller.
- Uninstalling removes SnipIT program files and settings, but leaves your
  screenshots untouched. Updates are started manually by running setup.

GitHub hosts the source and downloads separately from the app. A future
SignPath integration would sign build artifacts, not access user screenshots.
See [third-party notices](THIRD_PARTY.md) and the [code signing policy](SIGNING.md).
