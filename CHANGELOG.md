# Changelog

[Español](CHANGELOG.es.md)

## 2.0.2

- What's New now shows official announcements and recent release news in a carousel.
- Notifications share the announcement catalog and retain read status across sessions and language changes.
- Studio caches announcements for offline reading and keeps the last valid catalog if a refresh fails.
- Marketplace includes an ISEP authoring window for creating and editing extension projects, validating recipes, packaging with Extension Compiler, and sending the result to Marketplace review.
- The source checkout includes an interactive Python menu and CLI for ISEP authoring and packaging. The signed declarative widget workflow was verified on Windows and Ubuntu WSL. [ISEP authoring guide](docs/ISEP-AUTHORING.md)

## 2.0.1

- Add the optional ISEP 1.0 source build, with Extension Compiler and transactional package installation in Marketplace. Compatible native widgets can update in the same session.
- Document the initial action SDK ABI 1.2 and external generator protocol v1. Platform and performance acceptance is still open. [ISEP guide](docs/ISEP.md)

## 2.0.0 Alpha

- Redesigned Welcome, Designer, IDE, and Marketplace with a shared visual system, Inter, Tabler Icons, seven palettes, and six interface languages.
- Studio renders with Vulkan and schedules frames in response to input and visual changes. Desktop C++ exports can target OpenGL or Vulkan.
- New projects use the ISFS 1.0 container. You can still open JSON designs and save an ISFS copy with **Save As**. [Project format and migration](docs/PROJECT_FORMAT.md)
- The Designer supports free placement, alignment, Favorites, and movable, resizable panels. Interactive Preview retains the project design. Desktop C++ preview can include handwritten Dear ImGui code.
- The IDE edits workspace files and shows generated code with offline Tree-sitter highlighting. Semantic highlighting can use an optional external language server configured for a trusted workspace.
- The Marketplace distinguishes directly installable catalog content, downloadable sources for manual integration, and your local library. It supports reviewed project fonts with license notices.
- The Windows setup wizard can upgrade an existing installation and includes offline license notices. The 1.x updater cannot detect the suffixed Alpha tag. Download this release manually when upgrading from 1.0.3. [Installation and update guide](docs/INSTALLATION.md)

The editor requires a Vulkan 1.1 device and presentation support. macOS runtime and DMG validation remain pending. Widget coverage varies by export target. [Capabilities and validation](docs/CAPABILITIES.md)

## 1.0.3 — 2026-12-02

- Resize handles between editor panels appear on hover or drag. Adjacent panels share a continuous background.
- C++ exports require C++20 on desktop, Android, macOS, and iOS. The native backend in C exports and the native title bar bridge in Rust exports also build with C++20.
- The editor builds with C++20, and its window shows the **ImGui Studio** name and a placeholder icon.
- Start screen with a settings bar, an illustration, and a dismissible news card.
- **Studio appearance** keeps the color palettes and removes the panel rounding control.
- English is the default documentation language. Both README editions have a new structure and a screenshot of the editor.

## 1.0.2 — 2026-12-02

- Resizable and collapsible panels, a **Canvas only** mode, and a layout saved across sessions and projects.
- **Delete** removes the design selection. The right-click menu on the canvas and in the hierarchy offers **Properties**, **Duplicate**, and **Delete**.
- **Updates** panel with manual or startup checks, optional pre-releases, and SHA-256 verification of the Windows installer download.
- The Windows installer detects an existing installation and offers to upgrade it in its current directory.

## 1.0.1 — 2026-11-29

- **Open project**, the first save, and **Save project as…** let you browse folders and select a file. Windows uses the system picker when available.
- **Studio appearance** offers six palettes and adjustable editor panel rounding. Studio remembers these settings across sessions.

## 1.0.0 — 2026-11-24

- Native visual editor with a start screen, recent projects, and recovery of unsaved changes.
- Free positioning on the canvas, an editable hierarchy, an inspector, configurable title bars, and preview.
- Built-in widgets, a blank canvas for designing custom widgets, and an extension catalog. The first integrated extension is imgui-knobs.
- English, Spanish, French, Korean, Japanese, and Simplified Chinese interface catalogs, with support for community language packs.
- Desktop export to C++, C, Python, C#, Java, and Rust. Coverage varies by widget, language, and platform.
- C++ Vulkan output for Windows and Linux alongside OpenGL output.
- Optional C++ packs for Android with OpenGL ES and for macOS and iOS with Metal.

### Verification and limitations

- The editor and portable ZIP were tested on Windows. The EXE installation lifecycle was verified in an isolated Wine environment. Authenticode signing and the native Windows elevation prompt remain pending.
- The Ubuntu 24.04 x64 DEB was installed, launched, and removed under WSL with both direct Wayland and XWayland. The Debian 13 x64 DEB was installed and removed with APT and started under virtual X11 in a Debian 13 container.
- The sample APK was built for arm64 and x86-64. Startup, images, touch, rotation, and resume were tested on an x86-64 Android 15 emulator. A physical-device test and on-screen keyboard checks remain pending.
- macOS and iOS project generation was verified on Windows and WSL. Xcode builds, runtime checks, and desktop DMG verification are pending.

See [installers and SHA-256 checksums](docs/INSTALLATION.md).
