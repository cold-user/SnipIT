# Code signing policy

**Current status: unsigned.** SnipIT has not received a SignPath signing
approval or code-signing certificate. Do not describe the current release as
signed or as provided by SignPath. See the [privacy policy](PRIVACY.md).

## Initial release and application

1. Publish the project source under MIT and a first public release in the
   form you want signed (the Windows x64 setup package). Clearly mark the
   release as unsigned.
2. Run the checked-in build workflow, retain the successful run URL and
   select trusted project authors, reviewers and signing approvers. Enable
   MFA on both GitHub and SignPath for all members.
3. Review the [SignPath Foundation terms](https://signpath.org/terms) and
   submit the [application](https://signpath.org/apply) yourself. The
   [application draft](docs/SIGNPATH-APPLICATION-DRAFT.md) has fields to fill
   in. Acceptance is not guaranteed.

## Only after acceptance

- Configure SignPath's [trusted GitHub build origin](https://docs.signpath.io/trusted-build-systems/github)
  for this repository and its GitHub-hosted CI. Check out the reviewed tag
  or commit. Keep credentials in protected CI secrets and out of the repo.
  Disallow signing of unreviewed PRs; require the program's manual release
  approval and a documented maintainer review of the source and build.
- Maintain an active public policy here and link it on the project home and
  release/download pages. Once there is active signing, publish the
  SignPath-required attribution and actual roles. See the draft for the
  exact attribution line and fields to fill.
- Set PE metadata restrictions in SignPath. The app, upgrade helper and
  setup use the product name `SnipIT` and the same release ProductVersion.
  Upstream NSIS plug-ins aren't standalone SnipIT signing inputs.

### Signing stages

1. The trusted build runs `make test app build/SnipIT-Upgrade.exe`. Upload
   the two first-party PE files as CI artifacts. Configure SignPath to sign
   those exact files, with product/version checks and timestamping.
2. Place the returned signed `SnipIT.exe` and `SnipIT-Upgrade.exe` at their
   usual `build/` paths and run `make package` from the same commit.
   This packages the signed inputs without recompiling them. Do **not**
   rerun `make setup` with unsigned outputs after that.
3. Submit the finished setup EXE as a separate CI artifact for approved
   signing. Keep the approved origin tied to the same build and commit.
   Do not assume signing setup signs the embedded files. The NSIS-generated
   uninstaller is a separate PE; confirm its signing requirements and
   supported build flow with SignPath before claiming coverage for it.
4. Save the returned signed setup at the normal `build/` path and run
   `python3 tools/release_assets.py` to verify embedded payloads and generate
   a ZIP and fresh hashes. Do not rerun installer packaging after setup is
   signed.

On Windows, verify each signed file you intend to distribute:

```powershell
signtool verify /pa /v .\SnipIT-Setup-1.9.1-x64.exe
signtool verify /pa /v .\SnipIT.exe
signtool verify /pa /v .\SnipIT-Upgrade.exe
```

Check signer, trust chain and timestamp. Publish the verified signed download
and its **new** checksum, not the original unsigned artifact or checksum.
Signing identifies the publisher; it does not guarantee that all Windows or
browser reputation warnings will disappear.
