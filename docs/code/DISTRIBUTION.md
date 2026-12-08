# Build and packaging code

[Español](DISTRIBUTION.es.md)

CMake wires sources, dependencies, and tests together. CPack adds distribution files. Platform verifiers exercise artifacts from their installed locations.

## File contracts

| File | What it does | Why it exists and what to preserve |
| --- | --- | --- |
| [StudioWaylandGlfw.cmake](../../cmake/StudioWaylandGlfw.cmake) | Prepares GLFW for Wayland under the build tree. | Verifies the tarball and patch, checks modified files, and reuses the verified revision. |
| [CMakeLists.txt](../../CMakeLists.txt) | Declares the CMake requirement and project entry point. | Makes the repository configurable from its root. |
| [StudioVersion.cmake](../../cmake/StudioVersion.cmake) | Declares Studio's numeric version and prerelease identifier. | The editor and installers use the full version. DEB metadata uses a tilde before the suffix so APT orders the prerelease below the stable version. |
| [ImGuiStudio.cmake](../../cmake/ImGuiStudio.cmake) | Registers targets, pinned dependencies, packs, and CTest. | The GUI-off configuration keeps core independent of graphics dependencies. |
| [StudioPackaging.cmake](../../packaging/StudioPackaging.cmake) | Installs the executable, licenses, guides, and resources and configures CPack. | Declares runtime-loaded GLFW libraries so the DEB can resolve them. |
| [make_icons.py](../../packaging/make_icons.py) | Stages the PNG, ICO and ICNS logo files under the package filenames. | The build uses the approved assets without image tooling during configuration. |
| [imgui-studio.desktop](../../packaging/imgui-studio.desktop) | Declares the Linux application menu entry. | The command and icon must match the installed names. |
| [imgui-studio-isfs.xml](../../packaging/imgui-studio-isfs.xml) | Declares the ISFS MIME type by extension and binary signature. | The package installs the definition without changing desktop preferences. |
| [studio_macos_info.plist.in](../../packaging/studio_macos_info.plist.in) | Declares the macOS document type and icon. | Launch Services can offer Studio as an editor for `.isfs`. |
| [studio_file_associations.nsh](../../packaging/studio_file_associations.nsh) | Registers the Windows Open with option and Unicode command. | Uninstallation checks ownership before removing the association. |
| [studio_setup_ui.nsh](../../packaging/studio_setup_ui.nsh) | Displays the MIT text and bundled licenses offline, applies component choices, and shows the installation result. | Inter is registered for the Setup process. Optional selections control the installed payload and shortcuts. NSIS still handles installation progress. |
| [setup CMakeLists.txt](../../packaging/setup/CMakeLists.txt) and [prepare.cmake.in](../../packaging/setup/prepare.cmake.in) | Build the presentation DLL with Visual Studio C++ x86 when CPack generates an NSIS installer. | The DLL matches the NSIS process architecture even if the editor uses a different architecture or toolchain. ZIP builds do not build or include the DLL. |
| [setup_window.cpp](../../packaging/setup/setup_window.cpp) | Defines the wizard frame and page layout, and draws the existing buttons and checkboxes. | NSIS retains the actions, path validation, progress, and errors. The presentation stays loaded while the wizard callbacks are active. |
| [setup_paint.hpp](../../packaging/setup/setup_paint.hpp) and [setup_paint.cpp](../../packaging/setup/setup_paint.cpp) | Define the installer geometry, color roles and software painting of the interface. | Draw with Windows GDI and GDI+. The graphics stack and fonts used by the editor are separate from the installer's requirements. |
| [setup/style.hpp](../../packaging/setup/style.hpp) | Shares dimensions, colors and page order across the setup presenters. | Keep the installers aligned when adjusting the approved composition. |
| [ready_badge.hpp](../../packaging/setup/ready_badge.hpp) | Produces the same antialiased completion badge for both setup frontends at the current framebuffer size. | The badge is drawn on the shared setup surface. Both frontends copy its pixels at full resolution. |
| [portable/CMakeLists.txt](../../packaging/setup/portable/CMakeLists.txt) and [setup_main.cpp](../../packaging/setup/portable/setup_main.cpp) | Build and render the six pages of the native Linux and macOS setup using the SDL2 software renderer. | SDL2 belongs to Setup. The editor still has its own Vulkan backend and separate package formats. |
| [setup_files.hpp](../../packaging/setup/portable/setup_files.hpp) and [setup_files.cpp](../../packaging/setup/portable/setup_files.cpp) | Inspect the prepared payload, copy to a private staging directory, and commit to a new destination. | The operating system rejects a concurrent destination collision without replacing the existing directory. Cancellation before the commit discards the staging directory. |
| [make_setup_art.ps1](../../packaging/make_setup_art.ps1) | Builds the side panel from the official logo and the page headers from the shared Tabler glyph map. | The generated bitmaps live in the build tree. The source logo retains its proportions and original bytes. |
| [verify_package.py](../../packaging/verify_package.py) | Checks contents, checksums, and packaged ZIP or DEB startup. | Compares packaged documentation to source. The DEB is installed and removed under an isolated root. |
| [windows_runtime_licenses.py](../../packaging/windows_runtime_licenses.py) | Stages and verifies each DLL notice and creates the companion source archive. | An unknown DLL or unreviewed revision stops packaging. |
| [verify_windows_installer.ps1](../../packaging/verify_windows_installer.ps1) | Verifies preflight and, in full mode, installation, shortcuts, registry, and removal. | Preflight detects conflicts before touching an installation. The full cycle needs the appropriate environment. |
| [studio_status_source.hpp.in](../../packaging/studio_status_source.hpp.in) | Embeds the implementation of status widgets. | Export can copy the helper without relying on editor source files at runtime. |
| [studio_knobs_sources.hpp.in](../../packaging/studio_knobs_sources.hpp.in) | Embeds the pinned knob header, implementation, and license. | Catalog checks and generated exports use the reviewed revision. |
| [studio_vulkan_source.hpp.in](../../packaging/studio_vulkan_source.hpp.in) | Embeds the Vulkan host and image adapter. | Emitted projects can build independently. |
| [check_docs.py](../../tools/check_docs.py) | Checks links, language pairs, and source inventory. | Detects moved paths and missing documentation in CI. |
| [checks.yml](../../.github/workflows/checks.yml) | Runs repository verification and core tests. | Contributions can be checked without a graphics session. |
| [desktop.yml](../../.github/workflows/desktop.yml) | Builds the graphical editor on a selected host. | Provides a controlled check of platform build configuration. |
| [apple-exports.yml](../../.github/workflows/apple-exports.yml) | Builds macOS and iOS exports with Xcode. | Checks the application Studio generates and its bundle. |
| [macos-package.yml](../../.github/workflows/macos-package.yml) | Builds and verifies the Intel and Apple Silicon editor DMGs. | Checks actual disk image contents by mounting it and validating the bundle. |

## Verification

Run `python tools/check_docs.py` and the appropriate host [package test](../BUILD_AND_TEST.md#distribution). When changing an install layout, inspect the generated artifact and confirm the editor can launch from it. [GitHub workflows](../CI.md)

## Windows corresponding source

The MSYS2 ledger pins the package revision and notice files for each DLL. Build installers and portable ZIPs with the same reviewed toolchain. Read `Windows-Runtime.json` from a staged installation or the ZIP. Its source entries identify which exact archives to retrieve from MSYS2 and give their SHA-256 values. The ZIP contains the upstream source archives together with MSYS2 patches and recipes.

```powershell
python packaging/windows_runtime_licenses.py bundle --manifest path/to/Windows-Runtime.json --cache path/to/msys2-sources --output build/package/packages
```

Publish the companion ZIP and its checksum beside both Windows binaries on the release page. Keep the source available for as long as you offer the binary. The installer and portable ZIP include the notice texts and directions. Where an alternate Windows toolchain bundles DLLs, set `STUDIO_WINDOWS_RUNTIME_NOTICES` to a directory containing a folder named for each DLL and its reviewed notices. The distributor of that build is responsible for applicable runtime terms and any required source delivery. [License inventory](../../third_party/README.md)
