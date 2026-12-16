# Publish SnipIT on GitHub

## Repository

Create a repository for SnipIT yourself. Extract the **GitHub source ZIP**
and commit the contents of its `SnipIT/` folder to the repository root.
Keep the hidden `.github/` folder. This is the source tree, including
the MIT license and a GitHub Actions build workflow.

Do not commit the installer EXE, installer ZIP, checksums, `build/`,
certificates/private keys, or the GitHub source ZIP itself to Git.

## First release

1. Let **Actions → Build Windows installer** pass on the source commit.
2. Create release/tag **v1.9.1** for that commit. Use the v1.9.1 entry in
   [CHANGELOG.md](../CHANGELOG.md) and link the
   [Code signing policy](../SIGNING.md). State **unsigned**.
3. Attach **SnipIT-Setup-1.9.1-x64.zip** and **SHA256SUMS.txt** as **Release
   assets**, not Git files. Use the matching, checked release pair; the
   checkout's automatic source archives are separate from the installer.
4. Check the checksums, and smoke-test setup and upgrading on Windows before
   recommending the public download. On Windows:

   ```powershell
   Get-FileHash .\SnipIT-Setup-1.9.1-x64.zip -Algorithm SHA256
   ```

   Compare to the ZIP line in `SHA256SUMS.txt`. The second line is for the
   setup EXE inside the ZIP.

For the free signing option, start with the
[SignPath application draft](SIGNPATH-APPLICATION-DRAFT.md) only after the
repository, first release and a successful build are public. Do not use
signed status language before actual approval and signed output.
