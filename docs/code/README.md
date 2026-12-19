# How the code works

[Español](README.es.md)

Use this index to find what a file does, why it has a separate role, and what a contribution must preserve. Each chapter links to the code, describes its contract, and identifies concrete tests. The [source map](../SOURCE_MAP.md) provides a quick file lookup.

| Chapter | Where to start |
| --- | --- |
| [Model, serialization, and persistence](PROJECT.md) | JSON, tree validation, movement, saves, history, and recovery. |
| [Startup, editor UI, and canvas](EDITOR.md) | Graphics loop, editor state, selection, and preview rendering. |
| [Widgets and resources](WIDGET_RENDER.md) | Texture cache, charts, fields, library, and shared drawing. |
| [Localization](LOCALIZATION.md) | Stable keys, fonts, and translation catalogs. |
| [Build engine](BUILD.md) | Profiles, processes, export attempts, and diagnostics. |
| [Assistant and extensions](SERVICES.md) | Providers, secrets, extension catalog, and proposals. |
| [Editor updates](UPDATES.md) | Release checks, download verification, and Windows updates. |
| [Generators and bundles](EXPORTERS.md) | How a design becomes source files and resources. |
| [Emitted helpers](EMITTED_CONTROLS.md) | Widget support code in target languages. |
| [Hosts and templates](RUNTIMES.md) | Windows, input, textures, and lifecycles in Vulkan, Android, and Apple targets. |
| [Build and packaging](DISTRIBUTION.md) | CMake, CI, CPack, and artifact verification. |
| [Tests and fixtures](TESTS.md) | What each test verifies and why it exists. |

Follow the [contribution guide](../../CONTRIBUTING.md) for your first change. The [circular progress walkthrough](../EXTENDING.md#example-code-walkthrough) traces a property from serialization to emitted code.


[ISEP and official announcements](ISEP.md)
