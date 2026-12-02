# ImGui Studio

**Language** · English

[Español](README.es.md)

## Project Overview

ImGui Studio is a native C++20 visual editor and code generator for Dear ImGui. Design windows and controls on a canvas, try their behavior in preview, and export source code to integrate into an application.

## Project Status

Version 1.0.2 has installers for Windows x64, Ubuntu 24.04 x64, and Debian 13 x64. macOS and iOS project generation has been verified. Building and testing with Xcode and verifying the macOS editor package are pending. Widget coverage varies by export target. [Changelog](CHANGELOG.md) · [Capabilities and validation](docs/CAPABILITIES.md)

## Visual Preview and Demonstration

![ImGui Studio editor showing a toggle, loading spinner, and circular progress indicator on the canvas](docs/images/editor-preview.png)

**Development preview · Build 1.0.2.** This screenshot shows ImGui Studio as it appeared in that build. The design and features may change before the final release.

Open the [free canvas sample](examples/barra-y-lienzo-libre.json) to see window title controls, free positioning, and widget sizes in the editor. Open the [status and progress sample](examples/estado-y-progreso.json) to try a toggle, loader, and circular progress indicator in **Preview**.

## Key Features

- Design with a free-positioning canvas, a widget palette, a hierarchy, and a properties inspector.
- Customize window titles, menus, widget colors, and control sizes. Resize or hide editor panels and reuse the saved layout across projects.
- Try controls in an interactive preview. Save designs as JSON, reopen recent projects, and recover unsaved changes when a recovery copy exists.
- Create reusable widgets from a blank canvas, import widget files, and activate extensions from the curated catalog.
- Export desktop projects and use separate export packs for Android, macOS, and iOS.
- Switch the editor language and add community language packs. [Localization](docs/LOCALIZATION.md)

## Getting Started

1. [Install ImGui Studio](docs/INSTALLATION.md) or build it from source.
2. Launch Studio and choose **New project** or open the [free canvas sample](examples/barra-y-lienzo-libre.json).
3. Add or select a widget, edit it in the inspector, and switch to **Preview** to try it.

## Installation

On Windows x64, run the release EXE. On Ubuntu 24.04 or Debian 13 x64, install the matching DEB with APT. The installation guide lists the exact filenames, SHA-256 verification steps, and removal instructions. [Installation guide](docs/INSTALLATION.md)

## Usage

In **Widgets**, insert controls into a window. Organize them in **Hierarchy** and edit their labels, values, size, and position in **Properties inspector**. Use **Preview** to interact with the design and **IDE** to resume editing. Save the editable JSON project from **File**. To generate sources, choose a language in **Generated code**, then export to a new directory. [Editor manual](docs/WORKFLOW.md) · [Widget catalog](docs/WIDGETS.md)

[File picker](docs/WORKFLOW.md#open-and-save-with-the-file-picker) · [Editor appearance](docs/WORKFLOW.md#customize-studio-appearance)

## Building from Source

Use CMake 3.16 or later, Ninja, and a C++20 compiler. The first configure
fetches GLFW, Dear ImGui, and stb from hash-pinned archives.

- On Windows, use GCC in MSYS2 UCRT64 or MSVC in a Visual Studio developer shell. Keep CMake, Ninja, and the compiler on the PATH.
- On Ubuntu or Debian, install `build-essential`, `cmake`, `ninja-build`, `pkg-config`, `libgl-dev`, `xorg-dev`, `libwayland-dev`, `wayland-protocols`, and `libxkbcommon-dev`.
- On macOS, use Clang and the macOS SDK from Xcode Command Line Tools, plus CMake and Ninja.

Install the libcurl 7.85+ development libraries to enable catalog downloads and assistant connections.

```sh
cmake -S . -B build/native -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/native --target imgui_studio
```

The executable is in `build/native/bin`. Use `imgui_studio.exe` on Windows, `imgui_studio` on Linux, or open the configured `ImGui Studio.app` on macOS. The editor requires a graphical session. On WSL, use WSLg. See the [changelog](CHANGELOG.md) for platform verification.

## Exports and Packages

- Desktop targets include C++, C, Python, C#, Java, and Rust. C++ exports require C++20 and offer OpenGL and Vulkan templates for Windows and Linux.
- Android, macOS, and iOS have optional C++20 export packs with their own build instructions.
- See the [export guide](docs/EXPORTING.md) for integrating generated code and the [build guide](docs/BUILD_AND_TEST.md) for packaging.

## Repository Layout

| Directory | Purpose |
| --- | --- |
| `src/app/` and `src/editor/` | Startup, editor UI, canvas, and preview. |
| `src/widgets/` and `src/services/` | Charts, images, catalog, and assistant connections. |
| `include/imguistudio/` | Internal headers grouped by project, widgets, localization, export, build, and services. |
| `templates/` | Standalone exports and platform-specific packs. |
| `tests/` and `examples/` | Automated checks, fixtures, and sample projects. |
| `cmake/` and `packaging/` | Build configuration, distribution, and installer verification. |
| `docs/` | Guides and reference material. |
| `third_party/` | Vendored sources and notices. |
| `tools/` | Repository maintenance tools. |

The [source map](docs/SOURCE_MAP.md) shows where to change each feature.

## Documentation

| Guide | What it explains |
| --- | --- |
| [Install ImGui Studio](docs/INSTALLATION.md) | Which file to choose and how to verify, install, or remove it. |
| [Build, test, and package](docs/BUILD_AND_TEST.md) | Dependencies, CMake flags, test selection, and distribution. |
| [Editor manual](docs/WORKFLOW.md) | Start screen, panels, editing, preview, saving, running, and examples. |
| [Canvas and layout](docs/CANVAS.md) | Flow, free positioning, gestures, tree rules, and tests. |
| [Title bars and actions](docs/TITLE_BAR.md) | Embedded controls, menus, and event handling in the host. |
| [Saving and recovery](docs/RECOVERY.md) | Snapshots, restoring, recovery, and save conflicts. |
| [Build diagnostics](docs/BUILD_DIAGNOSTICS.md) | Build phases, widget navigation, and what to report. |
| [Widget catalog](docs/WIDGETS.md) | What each registered control does and when to use it. |
| [Capabilities](docs/CAPABILITIES.md) | Available features, verified platforms, and limitations. |
| [Architecture](docs/ARCHITECTURE.md) and [source map](docs/SOURCE_MAP.md) | What each part does, why the layers are split, and where to make changes. |
| [How the code works](docs/code/README.md) | File contracts, examples, and tests that preserve each behavior. |
| [Project format](docs/PROJECT_FORMAT.md) | JSON, history, concurrency, and recovery. |
| [Export and integration](docs/EXPORTING.md) | Generated code, toolchains, and optional platform templates. |
| [Vulkan](docs/VULKAN.md) | Dependencies, image exports, and presentation tests. |
| [Android](docs/ANDROID.md) | Pack setup, APK builds, and emulator checks. |
| [macOS and iOS](docs/APPLE_EXPORTS.md) | Metal packs, Xcode, and simulator builds. |
| [Run / Build and diagnostics](docs/RUN_BUILD.md) | Profiles, build lifecycle, and widget diagnostics. |
| [Widget library and catalog](docs/WIDGET_LIBRARY.md) | Instances, storage, and extension verification. |
| [Assistant and providers](docs/ASSISTANT.md) | Connections, credentials, and proposal application. |
| [Reproducible validation](docs/VALIDATION.md) | Test commands and what to include in reports. |
| [GitHub checks](docs/CI.md) | What CI checks and how to reproduce those checks locally. |
| [Extending the editor](docs/EXTENDING.md) and [localization](docs/LOCALIZATION.md) | How to add a widget, exporter, or translation. |
| [Technical reference](docs/REFERENCE.md) | Detailed editor behavior, diagnostics, providers, and runtime checks. |

## Contributing

Read the contribution guide, then use the source map to locate the relevant component. Include a small sample project and steps to reproduce behavior changes. Run the relevant tests and update both language versions when changing user-facing documentation. Use the security policy for sensitive reports. [Contribution guide](CONTRIBUTING.md) · [Source map](docs/SOURCE_MAP.md) · [Security policy](SECURITY.md)

## License

ImGui Studio is distributed under the MIT License. Dependencies retain their own licenses and notices. [MIT License](LICENSE) · [Third-party notices](third_party/README.md)
