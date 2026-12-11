# Install and update Mikai Ja Nai

[Documentation](README.md) · [User guide](user-guide.md) · [Release status](release-status.md) · [Troubleshooting](troubleshooting.md)

Start on [Latest stable release](https://github.com/smyhlin/Mikai-Ja-Nai/releases/latest). Download the package for your platform and the `SHA256SUMS` file from that release. The examples below use [v0.2.4.2](https://github.com/smyhlin/Mikai-Ja-Nai/releases/tag/v0.2.4.2). Substitute the exact filenames when following these steps for another version.

## Choose a package

| Choose | Download asset | Use it when |
| --- | --- | --- |
| Windows x64 setup | `mikai-<version>-windows-x64-setup.exe` | You want a per-user installation and Start Menu entry. |
| Windows x64 portable | `mikai-<version>-windows-x64-portable.zip` | You want a self-contained folder you can choose and move. |
| Linux x86_64 AppImage | `mikai-<version>-x86_64.AppImage` | You want to run a single download on a compatible host. |
| Linux x86_64 tarball | `mikai-<version>-linux-x86_64.tar.gz` | You want to unpack an application folder and launch its `bin/mikai` entry point. |

The Windows release manifest is package evidence. Arch and Debian recipes are available for users building packages from source. Use your package manager for those installations. [Distribution packaging](releasing.md#distribution-packages-arch-debian)

The published Windows and Linux builds are unsigned. The release checksum checks the download against the published bytes. Obtain both files from the same [GitHub release](https://github.com/smyhlin/Mikai-Ja-Nai/releases).

## Windows x64

1. Save the setup EXE or portable ZIP beside `SHA256SUMS`. In PowerShell, compute the hash for the file you chose. Compare it with that filename's entry in `SHA256SUMS`.

   ```powershell
   Get-FileHash -Algorithm SHA256 -LiteralPath ".\mikai-0.2.4.2-windows-x64-portable.zip"
   Select-String -SimpleMatch "mikai-0.2.4.2-windows-x64-portable.zip" .\SHA256SUMS
   ```

2. For **setup**, run the verified EXE and complete the per-user installer. Launch **Mikai Ja Nai** from the Start Menu. Setup can update or repair a registered installation for the current Windows user.
3. For **portable**, extract the entire ZIP into a writable folder. Open the extracted package folder and run `mikai.exe` inside it. Keep the DLLs, Qt plugins and other companion files beside the executable.

For a clean manual upgrade of a portable copy, close Mikai Ja Nai, extract the new package into a separate folder and identify its build before migrating any files. Preserve the old folder and any executable-adjacent `.env` or `native/` data while you verify the new copy. If you registered startup or file integrations, see [moving a portable copy](settings-guide.md#windows-and-linux-system-integrations).

If Windows v0.2.4.1 fails with `pthread_cond_timedwait64` missing from `libwinpthread-1.dll`, use v0.2.4.2 or newer. The hotfix contains a matching MinGW runtime. Keep package files together when upgrading. [Windows hotfix](https://github.com/smyhlin/Mikai-Ja-Nai/releases/tag/v0.2.4.2)

## Linux x86_64

Run the checksum check from the directory containing the download. Confirm the selected file reports `OK`.

```sh
sha256sum --ignore-missing -c SHA256SUMS
```

**AppImage.** Make it executable, then run it.

```sh
chmod u+x ./mikai-0.2.4.2-x86_64.AppImage
./mikai-0.2.4.2-x86_64.AppImage
```

If the host cannot mount the AppImage through FUSE, try its extraction mode. It needs writable temporary space.

```sh
APPIMAGE_EXTRACT_AND_RUN=1 ./mikai-0.2.4.2-x86_64.AppImage
```

**Tarball.** Extract the full directory and start the packaged entry point.

```sh
tar -xzf mikai-0.2.4.2-linux-x86_64.tar.gz
./mikai-0.2.4.2-linux-x86_64/bin/mikai
```

Keep the package tree intact. The v0.2.4.2 tarball deploys Qt 6.12 and a private libmpv under `bin/mpv/`. Its `VERSION` file records runtime details. Packages still depend on a compatible system loader, graphics driver and audio session. [Linux runtime requirements](building.md#platforms-and-prerequisites)

## First launch and updates

- Start with **Open video → Video file…** to test playback with a local file. You can decline optional component setup and use **Original**.
- Use the app or archive entry point with `--version` to identify the build. This command reports the version, revision and build time without opening a window.
- **Check for updates** in the main window checks the selected channel. Review **Settings → Application → Access → Updates** for automatic checks and downloads. Keep **Stable** for published releases. [Update settings](settings-guide.md#playback-and-updates)
- Let your package manager update system-managed installations. For portable copies, preserve any executable-adjacent models, configuration or credentials before changing the installation. [Local storage](settings-guide.md#settings-identity-files-and-logs)

## Stable builds and source builds

Published binaries stay as they were built, even when the source tree moves ahead (the current verification tree is at `0.2.5`). The newer updater and release-preparation workflow in [PR #357](https://github.com/smyhlin/Mikai-Ja-Nai/pull/357) have their own verification record. They are not changes to the packages already attached to v0.2.4.2. [Release and source status](release-status.md)

If a new installation fails to launch, see [Troubleshooting](troubleshooting.md#installation-and-startup). To configure Qt and compile this checkout, see [Building from source](building.md).
