# Third-party licenses / Licencias de terceros

ImGui Studio's own MIT license is one directory above these notices in installed packages. Each item below keeps its own copyright and terms.

El archivo MIT de ImGui Studio se encuentra un directorio por encima de estos avisos en los paquetes instalados. Cada componente conserva su copyright y condiciones.

| Component / Componente | Installed text / Texto instalado |
| --- | --- |
| Dear ImGui 1.93.1 | `Dear-ImGui.txt` · MIT |
| ProggyClean by Tristan Grimmer, built into Dear ImGui | `ProggyClean.txt` · MIT |
| Dear ImGui's stb copies and OpenGL loader | `Dear-ImGui-stb.txt` and `Dear-ImGui-OpenGL-loader.txt` · MIT, public-domain grants and Khronos attribution |
| GLFW 3.4 and its bundled Wayland protocols | `GLFW.md` and `GLFW-Wayland-Protocols.txt` |
| stb image decoder | `stb.txt` · MIT or public-domain grant |
| imgui-knobs | `imgui-knobs.txt` · MIT |
| Tree-sitter C runtime and C, C++, C#, Java, Rust, Python grammars | `tree-sitter/` · separate MIT notices |
| PicoSHA2 (catalog download integrity) | `PicoSHA2.txt` · MIT |
| nlohmann/json | `nlohmann-json.txt` · MIT |
| Tabler Icons Outline | `Tabler-Icons.txt` · MIT |
| Inter-derived Studio Interface and Studio Welcome Display | `Inter-OFL.txt` · SIL OFL 1.1 |
| NSIS installer code, Windows setup only | `NSIS.txt` · zlib license for the configured installer stub and compressor |

## Japanese glyph-range data / Datos de rangos de kanji

Joyo and Jinmeiyo Kanji lists are attributed to the Japanese Agency for Cultural Affairs and the Japanese Ministry of Justice. The editor uses the ranges as encoded by Dear ImGui. Dear ImGui represents the lists as code-point offsets and documents a missing supplementary Joyo code point. These data are licensed under CC BY 4.0. The complete text is in `CC-BY-4.0.txt`. [Joyo Kanji](https://www.bunka.go.jp/kokugo_nihongo/sisaku/joho/joho/kijun/naikaku/kanji/) · [Jinmeiyo Kanji](https://www.moj.go.jp/MINJI/minji86.html) · [Attribution and adaptation in Dear ImGui](https://github.com/ocornut/imgui/blob/v1.93.1/imgui_draw.cpp)

## Windows runtime / Componentes de ejecución de Windows

`Windows-Runtime.json` lists the DLLs actually shipped with this artifact and their notice files. Each component has a separate directory. When included with a package, `Corresponding-Source.txt` identifies the exact companion source asset. LGPL libraries are loaded dynamically. Users may replace them with interface-compatible versions and debug their modifications under the applicable LGPL terms.

`Windows-Runtime.json` enumera las DLL de este artefacto y sus avisos. Cuando el paquete incluye `Corresponding-Source.txt`, este identifica el archivo de fuentes correspondiente. Las bibliotecas LGPL se cargan dinámicamente. Se pueden sustituir por versiones con interfaces compatibles y depurar esas modificaciones conforme a los términos de la LGPL aplicable.

Linux system libraries and system fonts are supplied by the operating system or the user. Their notices belong to the providing packages or operating system.

Las bibliotecas y fuentes del sistema las proporciona el sistema operativo o el usuario. Sus avisos pertenecen a los paquetes o al sistema que los suministra.
