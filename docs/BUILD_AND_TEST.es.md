# Compilar, probar y empaquetar

[English](BUILD_AND_TEST.md)


## Editor de escritorio

Usa CMake 3.16+, Ninja y un compilador C++20 con soporte para compilar las dependencias C. Ejecuta desde la raíz:

```sh
cmake -S . -B build/editor -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_CORE_TEST=OFF
cmake --build build/editor --target imgui_studio
```

| Host | Herramientas y salida |
| --- | --- |
| Windows | MSYS2 UCRT64 con GCC o terminal de desarrollo de Visual Studio con MSVC. Salida `build/editor/bin/imgui_studio.exe`. |
| Ubuntu/Debian | `build-essential`, `cmake`, `ninja-build`, `pkg-config`, `libgl-dev`, `xorg-dev`, `libwayland-dev`, `wayland-protocols`, `libxkbcommon-dev`, `libdbus-1-dev`. Salida `build/editor/bin/imgui_studio`. |
| macOS | Clang y SDK de las herramientas de línea de comandos de Xcode, CMake y Ninja. Salida configurada `build/editor/bin/ImGui Studio.app`. Prueba en Mac pendiente. |

CMake descarga GLFW, Dear ImGui 1.93.1 y stb mediante archivos con hash fijado. Para reutilizar fuentes locales, indica `FETCHCONTENT_SOURCE_DIR_GLFW`, `FETCHCONTENT_SOURCE_DIR_IMGUI` o `FETCHCONTENT_SOURCE_DIR_STB`. Las rutas locales son entradas del usuario. En Linux instala las bibliotecas gráficas de los backends que habilites. WSL requiere WSLg para la ventana. Las pruebas de C++ generado usan Dear ImGui 1.91.5, la versión fijada por las plantillas de exportación.

Para el selector de archivos de Linux, CMake detecta libdbus del sistema mediante pkg-config. La sesión gráfica proporciona el portal XDG FileChooser. Si no está disponible, Studio puede usar KDialog o Zenity cuando estén instalados. El sistema proporciona estas herramientas de escritorio.

## Renderizador del Studio

Studio usa Vulkan en todas sus plataformas de escritorio. CMake encuentra los encabezados de desarrollo o descarga Vulkan-Headers 1.3.275 con hash fijado. Usa `STUDIO_VULKAN_INCLUDE_DIR` para indicar una carpeta que contenga `vulkan/vulkan.h`. El ejecutable carga Vulkan mediante GLFW y requiere un controlador y un dispositivo capaces de presentar con Vulkan 1.1. En Linux instala `libvulkan1` y un controlador compatible. Las pruebas de proyectos generados con OpenGL conservan sus dependencias de desarrollo. Usa `BUILD_CORE_TEST=OFF` para compilar el editor prescindiendo de esos objetivos.

Para empaquetar en macOS, indica en `STUDIO_MACOS_VULKAN_RUNTIME` una carpeta revisada con `libvulkan.1.dylib`, `libMoltenVK.dylib`, `MoltenVK_icd.json` y los avisos de redistribución en `notices/`. El bundle incorpora esos componentes de ejecución y adapta la ruta del ICD. Comprueba arquitectura, firma, notarización y arranque en macOS antes de distribuir el DMG.

## Opciones

| Opción | Uso |
| --- | --- |
| `BUILD_STUDIO_GUI` | Activa el ejecutable y sus dependencias gráficas. |
| `BUILD_CORE_TEST` | Activa las pruebas del núcleo y las pruebas que admite la configuración actual. |
| `STUDIO_ASSISTANT_NETWORK`, `STUDIO_CATALOG_NETWORK` | Habilitan sus conexiones cuando se encuentra libcurl 7.85+. |
| `STUDIO_ASSISTANT_SECRET_SERVICE` | Habilita el llavero de Linux si encuentra libsecret y el entorno ofrece un servicio de secretos. |
| `STUDIO_PACKAGING` | Activa reglas de instalación, CPack y verificadores. Usa Python 3. |

## Elegir pruebas

```sh
cmake -S . -B build/core -G Ninja -DBUILD_STUDIO_GUI=OFF
cmake --build build/core
ctest --test-dir build/core --output-on-failure
```

El núcleo funciona sin pantalla. Con GUI, usa `ctest --test-dir build/editor -N` para enumerar las pruebas que se habilitaron en ese build. Configura otro directorio con `BUILD_CORE_TEST=ON` si partiste del comando de Release. `--smoke-test` presenta tres fotogramas y `--font-smoke-test` comprueba glifos de interfaz. Ejecuta `imgui_studio --settings-smoke-test` en una sesión gráfica para comprobar la ventana nativa de Ajustes. La prueba presenta Ajustes, solicita un cambio de tamaño y comprueba que cambia el framebuffer. Después cierra Ajustes y presenta tres fotogramas del editor. Usa preferencias en memoria.

| Área | Pruebas de referencia |
| --- | --- |
| Guardado, historial y árbol | `ProjectPersistenceTest`, `SessionRecoveryTest`, `DocumentEditingTest`. |
| Lectura, escritura y migración independientes de ISFS | `IsfsReaderTest`, `IsfsWriterTest`, `IsfsMigrationTest`. |
| Lienzo, imágenes y recuperación visual | `NativeCanvasEditingTest`, `NativeImagePreviewTest`, `SessionRecoveryUiTest`. |
| Exportación | `CppExportGenerationTest`, `AndroidCppExportGenerationTest`, `AppleCppExportGenerationTest`. Los runtimes opcionales requieren sus propios toolchains. |
| Servicios | `NativeExtensionCatalogTest`, `AssistantApiTest` y `AssistantLoopbackTest` cuando está habilitada. |
| Paquetes | `WindowsZipPackageTest` o `LinuxDebPackageTest` según host y herramientas. |

## Distribución

Configura otro build con `-DSTUDIO_PACKAGING=ON`, compila `imgui_studio` y ejecuta `cpack --config build/package/CPackConfig.cmake -C Release` si configuraste en `build/package`. La [referencia de empaquetado](REFERENCE.es.md#paquetes-de-escritorio) detalla los generadores, las dependencias y las comprobaciones de los artefactos. Para instalar una versión, consulta [Instalar ImGui Studio](INSTALLATION.es.md).

### Integración de ventana Wayland en Linux

El editor aplica automáticamente el [parche versionado de GLFW 3.4](../third_party/glfw-wayland/) cuando se compila con Wayland. La primera aplicación del parche requiere Git. CMake verifica el archivo comprimido, el parche y los archivos modificados con SHA-256 y reutiliza el árbol preparado dentro del directorio de compilación. Para usar un archivo local, configura `-DSTUDIO_GLFW_ARCHIVE=/ruta/a/glfw-3.4.tar.gz`. Una compilación Linux con `-DGLFW_BUILD_WAYLAND=OFF` o `-DSTUDIO_WAYLAND_CHROME=OFF` usa la dependencia GLFW habitual. `FETCHCONTENT_SOURCE_DIR_GLFW` corresponde a esa dependencia habitual.

El editor solicita decoración del cliente por xdg-shell. Si el compositor exige su decoración, sus controles siguen disponibles. La bienvenida usa la decoración habitual de GLFW para xdg-shell. El parche utiliza el serial del puntero dentro del evento de GLFW y delega el arrastre y el redimensionamiento al compositor.

Con `BUILD_CORE_TEST=ON`, ejecuta `ctest --test-dir build/editor -R 'WaylandPatchIntegrity|WaylandChromeGeometry' --output-on-failure`. Para comprobar la negociación con una sesión gráfica, configura `STUDIO_TEST_WAYLAND_LIVE=ON`, compila `verify_wayland_chrome` y ejecuta `ctest --test-dir build/editor -R 'WaylandChromeLive|WaylandBridgeX11Isolation' --output-on-failure` con los servidores gráficos correspondientes. [Licencia del parche](../third_party/glfw-wayland/LICENSE.md)

Para actualizar el puente, fija el nuevo archivo de GLFW y asigna otra revisión al parche. Registra el hash del parche y los de sus archivos modificados en [el manifiesto](../third_party/glfw-wayland/manifest.cmake). Después ejecuta las pruebas de integridad y las nativas. Si GLFW incorpora una API equivalente, el adaptador del editor podrá usarla y CMake podrá volver a la dependencia habitual.
