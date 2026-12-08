# Dependencias incluidas / Vendored dependencies

[Español](#español) · [English](#english)

[Installed notice index / Índice instalado](licenses/INDEX.md) · [Pinned Windows runtime ledger / Registro de DLL de Windows](licenses/windows-runtime.json)

[Dear ImGui](licenses/Dear-ImGui.txt) · [GLFW](licenses/GLFW.md) · [stb](licenses/stb.txt) · [ProggyClean](licenses/ProggyClean.txt) · [NSIS](licenses/NSIS.txt)

## Español

| Dependencia | Uso y licencia |
| --- | --- |
| Vulkan-Headers 1.3.275 | Encabezados de compilación que CMake obtiene con hash fijado cuando no encuentra encabezados locales. No se instalan con Studio. [Origen y licencias Apache 2.0 y MIT](https://github.com/KhronosGroup/Vulkan-Headers/blob/v1.3.275/LICENSE.md) |
| JSON for Modern C++ 3.11.3 | El encabezado `nlohmann/json.hpp` permite guardar proyectos y ejecutar pruebas del núcleo sin un gestor de paquetes. [Fuente](https://github.com/nlohmann/json/tree/v3.11.3) · [MIT](nlohmann/LICENSE.MIT) |
| imgui-knobs | La implementación incluida se usa en la vista previa de las perillas y en exportaciones C++ compatibles. [Licencia MIT](imgui-knobs/LICENSE) |
| GNU libidn2 | El paquete Windows de MSYS2 UCRT64 incluye la DLL como dependencia de libcurl. [Procedencia y avisos](libidn2-notices/README.md#español) |
| Tabler Icons 3.55.0 | El editor incorpora un subconjunto Outline. Los paquetes de Studio conservan el aviso original. [Procedencia](tabler-icons/README.md) · [MIT](tabler-icons/LICENSE) |
| Inter 4.1 | Subconjuntos para la interfaz y el título de bienvenida. Las fuentes derivadas conservan el aviso OFL original. [Procedencia](inter/README.md) · [SIL OFL 1.1](inter/OFL.txt) |

## English

| Dependency | Purpose and license |
| --- | --- |
| Vulkan-Headers 1.3.275 | Build headers fetched by CMake with a pinned archive hash when local headers are unavailable. Studio does not install these headers. [Source and Apache 2.0 and MIT licenses](https://github.com/KhronosGroup/Vulkan-Headers/blob/v1.3.275/LICENSE.md) |
| JSON for Modern C++ 3.11.3 | The `nlohmann/json.hpp` header supports project persistence and core tests without a package manager. [Source](https://github.com/nlohmann/json/tree/v3.11.3) · [MIT](nlohmann/LICENSE.MIT) |
| imgui-knobs | The vendored implementation is used for knob previews and compatible C++ exports. [MIT license](imgui-knobs/LICENSE) |
| GNU libidn2 | The MSYS2 UCRT64 Windows package includes its DLL as a libcurl dependency. [Provenance and notices](libidn2-notices/README.md#english) |
| Tabler Icons 3.55.0 | The editor embeds an Outline subset. Studio packages retain the upstream notice. [Provenance](tabler-icons/README.md) · [MIT](tabler-icons/LICENSE) |
| Inter 4.1 | Subsets for the interface and Welcome headline. The derived fonts retain the upstream OFL notice. [Provenance](inter/README.md) · [SIL OFL 1.1](inter/OFL.txt) |

### SHA-256 de nlohmann/json.hpp / SHA-256 for nlohmann/json.hpp

`9bea4c8066ef4a1c206b2be5a36302f8926f7fdc6087af5d20b417d0cf103ea6`

The native editor includes the [Tree-sitter C runtime and six grammars](tree-sitter/README.md) for local syntax highlighting. Their MIT notices ship with the editor. The optional semantic servers are managed externally and are independent of generated projects.
- [PicoSHA2](https://github.com/okdshin/PicoSHA2/tree/161cb3fc4170fa7a3eca9e582cebd27cc4d1fe29) checks SHA-256 for Marketplace font and notice downloads. The pinned header is vendored with its [MIT license](picosha2/LICENSE). Installations include the [PicoSHA2 notice](licenses/PicoSHA2.txt).
