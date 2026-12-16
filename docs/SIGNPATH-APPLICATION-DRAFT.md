# SignPath Foundation application draft

Fill in the links and actual maintainer handles after making your first
public release. Do not submit a placeholder, or claim that support already
exists.

**Project:** SnipIT

**Description:** SnipIT is an actively maintained MIT-licensed Windows x64
screenshot utility. A user-triggered rectangle capture is copied to the
Windows clipboard and saved as a PNG in the chosen folder. It installs per
user, has a standard uninstaller, and is updated by running a new installer.
The app works offline: no network requests, telemetry, accounts, or uploads.

**Public repository:** [URL]  
**First public release (Windows installer ZIP, currently unsigned):** [URL]  
**Successful GitHub-hosted build run for that release:** [URL]  
**MIT license:** [URL to LICENSE]  
**Code signing policy:** [URL to SIGNING.md]  
**Privacy policy:** [URL to PRIVACY.md]  

**Repository owner and project maintainer:** [GitHub handle or organization]  
**Authors / committers:** [handles or team link]  
**Reviewers of outside contributions:** [handles or team link]  
**Manual release signing approvers:** [handles or team link]  

**Build verification:** The public repository builds its C++/Win32 app and
upgrade helper with MinGW-w64 and packages them using NSIS on a GitHub-hosted
runner. Tests cover rectangle capture geometry, hotkeys, overlay rendering
and upgrade rollback. The build independently extracts the installer,
matches the app/helper/source payloads against the build outputs, and emits
SHA-256 checksums. Request signing only from a reviewed commit through the
trusted GitHub workflow; require manual approval for each release.

**Requested coverage:** the first-party `SnipIT.exe`,
`SnipIT-Upgrade.exe`, and finished setup EXE. The ProductName is
`SnipIT`, with consistent release ProductVersion metadata. Confirm the
approved method for the generated uninstaller with SignPath; do not request
separate signing of upstream NSIS plug-ins.

## Post-acceptance policy text only

Once signing is actually active, add the following statement to your
project/release **Code signing policy** and replace the role placeholders above
with real members or links:

> Free code signing provided by [SignPath.io](https://signpath.io/), certificate by [SignPath Foundation](https://signpath.org/).

Link the public [privacy policy](../PRIVACY.md), enforce MFA, and require
manual approval for every signing release.
