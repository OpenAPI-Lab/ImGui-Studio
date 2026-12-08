# Install ImGui Studio

[Español](INSTALLATION.es.md)

## Choose a download

Choose the asset for your system and architecture from the **Assets** section of **ImGui Studio 2.0.0 Alpha**. Use the corresponding `.sha256` file to verify the download. On Linux, choose the DEB for your distribution if it is listed. [GitHub Releases](https://github.com/OpenAPI-Lab/ImGui-Studio/releases)

| System | Alpha asset |
| --- | --- |
| Windows x64 | `ImGuiStudio-2.0.0-alpha-Windows-AMD64.exe` |
| Linux x64 | Distribution-specific DEB labeled `2.0.0~alpha` |

The Windows installer is unsigned. Building and verifying the macOS editor DMG is still pending. To build from source, follow the [build guide](BUILD_AND_TEST.md).

## Windows

Open the EXE and follow the setup wizard. Launch **ImGui Studio** from the Start menu. To uninstall it, use **Installed apps** in Windows Settings or the Start menu's uninstall shortcut.

In PowerShell, compute the checksum and compare it with the first value in the `.sha256` file:

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\ImGuiStudio-2.0.0-alpha-Windows-AMD64.exe'
```

## Check for updates

If you are running 1.0.3, download the Alpha from GitHub Releases and close Studio before starting the installer. The 1.x updater only understands numeric version tags.

In builds with this feature, open **Updates** from the start screen or **View → Updates**. Select **Check for updates** to compare your installed version with the release on GitHub. You can enable **Check on startup** or **Include pre-releases**.

On Windows, **Download installer** verifies the SHA-256. Save your work, close Studio, and run the EXE from the folder shown by **Open folder**. The wizard offers to upgrade the existing installation in its current directory. On Linux and macOS, open the GitHub release to choose a package.

## Ubuntu and Debian

Open a terminal in your downloads directory. Set `package` to the name of the DEB you downloaded, then verify and install it with APT.

```sh
package='imgui-studio_2.0.0~alpha_ubuntu24.04_amd64.deb'
sha256sum -c "$package.sha256" && sudo apt install "./$package"
```

APT resolves the package's declared libraries. Open **ImGui Studio** from the applications menu or run `imgui_studio` from a graphical session. The package supports Wayland and X11. On WSL, use WSLg. To remove it, run `sudo apt remove imgui-studio`.

## Open your first project

On the start screen, choose **New project**, **Open project**, or a recent project. The recovery prompt appears when a recoverable copy from an earlier session exists. Use the [first-project guide](WORKFLOW.md) to edit, preview, and export a design.

The Android, macOS, and iOS C++ export packs are separate downloads. They generate projects for those platforms from the desktop editor. [Export guide](EXPORTING.md#optional-destinations)

## Third-party licenses

In an installed or portable Windows package, open `share/doc/ImGuiStudioNative/third-party/INDEX.md`. Ubuntu and Debian packages install the notices under `/usr/share/doc/imgui-studio/third-party`. In a macOS package, look in `ImGui Studio.app/Contents/Resources/third-party`. The files are available offline. The project's MIT notice is stored separately in the parent directory.

A Windows release that includes `Corresponding-Source.txt` lists the matching source ZIP alongside the binary in GitHub Releases. For sources and redistributor instructions, see the [distribution guide](code/DISTRIBUTION.md).
