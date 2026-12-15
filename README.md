# ImGui Studio

**Language** · English

[Español](README.es.md)

## Project Overview

ImGui Studio is a C++20 desktop application for designing interfaces with Dear ImGui. Lay out windows and widgets, try them in an interactive preview, and edit project files or inspect generated code in the IDE. Studio renders its own interface with Vulkan. The export target determines the language and graphics backend available for your project.

## Project Status

**2.0.0 Alpha** is a prerelease. Features and appearance may change before a stable version. The editor's Vulkan path has been exercised on Windows and Ubuntu under WSL. Native macOS execution and DMG validation remain pending. [Installation guide](docs/INSTALLATION.md) · [Changelog](CHANGELOG.md) · [Capabilities and validation](docs/CAPABILITIES.md)

The source tree includes the optional ISEP 1.0 package workflow. Its platform and performance acceptance is still open. [ISEP guide and validation status](docs/ISEP.md)

## Visual Preview and Demonstration

These four screenshots show ImGui Studio **2.0.0 Alpha** at the time of this prerelease. The interface and features are subject to change.

### Welcome Screen

![Welcome screen with project templates and shortcuts to documentation and the Marketplace](docs/images/screenshots/welcome.webp)

### Designer

![Designer showing an Activity Monitor example on the canvas with its widgets, hierarchy, and properties](docs/images/screenshots/designer.webp)

### IDE

![IDE showing the project files and syntax-highlighted C++ generated for the Activity Monitor](docs/images/screenshots/ide.webp)

### Marketplace

![Marketplace showing the curated catalog, source and license information, and install or source download actions](docs/images/screenshots/marketplace.webp)

Open the free canvas sample to explore placement and window controls, or load the status and progress sample to try a toggle, spinner, and circular indicator in **Preview**. Both samples are editable. [Free canvas](examples/barra-y-lienzo-libre.json) · [Status and progress](examples/estado-y-progreso.json)

## Key Features

- **Welcome.** Start with a desktop, phone, or vehicle canvas preset, choose custom dimensions, or reopen a recent project.
- **Designer.** Arrange widgets freely or in flow layout. Select and align elements, organize the hierarchy, edit properties, and save a workspace layout. Keep commonly used widgets in Favorites.
- **Preview and projects.** Exercise controls without changing the saved design. Save new projects as `.isfs`, open legacy JSON projects, and restore versions or available recovery copies. [Project format](docs/PROJECT_FORMAT.md)
- **IDE.** Browse and edit project text files, inspect generated sources, and use offline syntax highlighting. Semantic highlighting can use a separately configured language server for a trusted workspace. [Editor workflow](docs/WORKFLOW.md#workspace-files-and-custom-preview)
- **Marketplace.** Browse reviewed widgets and fonts, manage installed content, and import reusable widgets and project fonts. Catalog entries identify whether Studio can install an item or provides links for manual integration. [Widget library and catalog](docs/WIDGET_LIBRARY.md)
- **Export and build.** Generate source for supported desktop targets, choose a renderer for C++ exports, and use the optional mobile and Apple export packs. Widget coverage varies by target. [Export guide](docs/EXPORTING.md)
- **Appearance and language.** Choose from seven Studio palettes and six built-in interface languages. [Localization](docs/LOCALIZATION.md)

## Getting Started

1. Install a published package or build Studio from source. [Installation guide](docs/INSTALLATION.md)
2. In **New project**, choose a project folder and canvas size. To start with an existing design, use **Open Project**. [Free canvas sample](examples/barra-y-lienzo-libre.json)
3. In **Designer**, add a widget to a window and edit its properties. Switch to **Preview** to try it. Save the design and open **IDE** to inspect the code.

## Installation

Choose an available package from GitHub Releases and verify its SHA-256 before installation. Run the EXE on Windows x64 or install the DEB that matches your Linux distribution using APT. Studio needs a graphical session, a Vulkan loader, and a device and driver that can present Vulkan 1.1. If you are upgrading from 1.0.3, download the Alpha package from the releases page. [Downloads and installation](docs/INSTALLATION.md) · [Vulkan setup](docs/BUILD_AND_TEST.md#studio-renderer)

## Usage

| Workspace | What to do there |
| --- | --- |
| **Designer** | Insert controls from **Widgets**, organize them in **Hierarchy**, and adjust labels, values, size, and position in the inspector. |
| **Preview** | Try the project at its design size and reset interactive values when needed. |
| **IDE** | Edit files tracked in the project workspace, choose an export target, and inspect the generated files. Export to a directory and follow the generated build instructions. |
| **Marketplace** | Find curated content, check its license, and manage widgets and project fonts. |

Use **File → Save** to update a project. Open an older JSON design and use **Save As** to create an ISFS copy. [Editor manual](docs/WORKFLOW.md) · [Widget catalog](docs/WIDGETS.md) · [Saving and recovery](docs/RECOVERY.md)

## Building from Source

Use CMake 3.16 or later, Ninja, and a C++20 toolchain. The first configure step retrieves hash-pinned sources for GLFW, Dear ImGui, and stb. CMake retrieves pinned Vulkan headers when they are unavailable locally.

- On Windows, use GCC in MSYS2 UCRT64 or MSVC in a Visual Studio developer shell. Keep CMake, Ninja, and the compiler on the PATH.
- On Ubuntu or Debian, use GCC and install the Vulkan runtime, desktop development packages, and optional file picker support listed in the build guide.
- On macOS, use Clang and the macOS SDK from Xcode Command Line Tools, plus CMake and Ninja.

Install the libcurl 7.85+ development libraries to enable catalog downloads and assistant connections.

```sh
cmake -S . -B build/editor -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_CORE_TEST=OFF
cmake --build build/editor --target imgui_studio
```

Find the result in `build/editor/bin`. The output is `imgui_studio.exe` on Windows, `imgui_studio` on Linux, or the configured `ImGui Studio.app` on macOS. Use WSLg when building and running on WSL. [Build dependencies and test targets](docs/BUILD_AND_TEST.md)

## Exports and Packages

- Desktop targets include C++, C, Python, C#, Java, and Rust. C++ exports require C++20 and offer OpenGL and Vulkan templates for Windows and Linux.
- Android, macOS, and iOS have optional C++20 export packs with their own build instructions.
- The generated report lists any unsupported widgets and partial output for the chosen target. [Export guide](docs/EXPORTING.md) · [Packaging and verification](docs/BUILD_AND_TEST.md)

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
| [Help validate macOS](docs/MACOS_VALIDATION.md) | Build, run, and report results from a Mac. |
| [GitHub checks](docs/CI.md) | What CI checks and how to reproduce those checks locally. |
| [Extending the editor](docs/EXTENDING.md) and [localization](docs/LOCALIZATION.md) | How to add a widget, exporter, or translation. |
| [Technical reference](docs/REFERENCE.md) | Detailed editor behavior, diagnostics, providers, and runtime checks. |

## Contributing

Read the contribution guide, then use the source map to locate the relevant component. Include a small sample project and steps to reproduce behavior changes. Run the relevant tests and update both language versions when changing user-facing documentation. Use the security policy for sensitive reports. [Contribution guide](CONTRIBUTING.md) · [Source map](docs/SOURCE_MAP.md) · [Security policy](SECURITY.md)

## Contributors

IronBoy-Tech contributed ideas and suggestions for design and usability, tested the application, reviewed and validated the interface visually, and identified issues during use. [Contribution categories](CONTRIBUTING.md#contribution-categories)

<!-- ALL-CONTRIBUTORS-LIST:START - Do not remove or modify this section -->
<!-- prettier-ignore-start -->
<!-- markdownlint-disable -->
<table>
  <tbody>
    <tr>
      <td align="center" valign="top" width="14.28%"><a href="https://github.com/IronBoy-Tech"><b>IronBoy-Tech</b></a><br /><a href="https://github.com/OpenAPI-Lab/ImGui-Studio/blob/main/CONTRIBUTING.md#contribution-categories" title="Ideas and suggestions">🤔</a> <a href="https://github.com/OpenAPI-Lab/ImGui-Studio/blob/main/CONTRIBUTING.md#contribution-categories" title="Functional testing">⚠️</a> <a href="https://github.com/OpenAPI-Lab/ImGui-Studio/blob/main/CONTRIBUTING.md#contribution-categories" title="Visual interface review">👀</a></td>
    </tr>
  </tbody>
</table>

<!-- markdownlint-restore -->
<!-- prettier-ignore-end -->

<!-- ALL-CONTRIBUTORS-LIST:END -->

The project founder conceived ImGui Studio and leads its requirements, design direction, and acceptance. OpenAI Codex assisted with most of the source implementation. ChatGPT helped develop interface concepts, research options, and communicate requirements.

We thank Omar Cornut, the Dear ImGui community, and the maintainers of the libraries and resources used by ImGui Studio. [Dear ImGui](https://github.com/ocornut/imgui) · [Third-party notices](third_party/README.md)

## Support the Project

I’m the founder and first contributor to ImGui Studio. I started this project as an independent developer with a dream of turning my ideas into open-source tools that anyone can use. Seeing other developers build something of their own with ImGui Studio is what keeps me going.

If you’d like to help me keep working on ImGui Studio or develop similar projects, you can support me on [Ko-fi](https://ko-fi.com/dummytitan). Donations are entirely voluntary. You can use the software, access every feature, and participate in the community without donating.

Thank you for trying ImGui Studio, sharing your ideas, and helping me keep that dream alive.

## License

ImGui Studio is distributed under the MIT License. Dependencies retain their own licenses and notices. [MIT License](LICENSE) · [Third-party notices](third_party/README.md)
