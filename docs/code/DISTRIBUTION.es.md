# Código de compilación y empaquetado

[English](DISTRIBUTION.md)

CMake conecta fuentes, dependencias y pruebas. CPack añade los archivos de distribución. Las comprobaciones de cada plataforma verifican artefactos desde su destino final.

## Contrato de los archivos

| Archivo | Qué hace | Por qué existe y qué conservar |
| --- | --- | --- |
| [StudioWaylandGlfw.cmake](../../cmake/StudioWaylandGlfw.cmake) | Prepara GLFW para Wayland en el árbol de compilación. | Verifica el archivo y el parche, comprueba los archivos modificados y reutiliza la revisión validada. |
| [CMakeLists.txt](../../CMakeLists.txt) | Declara el requisito de CMake y el punto de entrada. | Hace que el repositorio pueda configurarse desde su raíz. |
| [StudioVersion.cmake](../../cmake/StudioVersion.cmake) | Declara la versión numérica de Studio y el identificador de versión preliminar. | El editor y los instaladores usan la versión completa. Los metadatos DEB usan una virgulilla antes del sufijo para que APT ordene la versión preliminar debajo de la estable. |
| [ImGuiStudio.cmake](../../cmake/ImGuiStudio.cmake) | Registra objetivos, dependencias fijadas, complementos y CTest. | La opción sin GUI mantiene el núcleo independiente de la pila gráfica. |
| [StudioPackaging.cmake](../../packaging/StudioPackaging.cmake) | Instala ejecutable, licencias, guías y recursos. Define generadores CPack. | Declara bibliotecas GLFW cargadas en ejecución para que el DEB pueda resolverlas. |
| [make_icons.py](../../packaging/make_icons.py) | Prepara los archivos PNG, ICO e ICNS del logo con los nombres del paquete. | La compilación usa los recursos aprobados sin herramientas de imagen adicionales. |
| [imgui-studio.desktop](../../packaging/imgui-studio.desktop) | Declara la entrada de menú de Linux. | El comando y el icono deben coincidir con los nombres instalados. |
| [imgui-studio-isfs.xml](../../packaging/imgui-studio-isfs.xml) | Declara el tipo MIME de ISFS con extensión y firma binaria. | El paquete instala la definición sin modificar las preferencias del escritorio. |
| [studio_macos_info.plist.in](../../packaging/studio_macos_info.plist.in) | Declara el tipo de documento de macOS y su icono. | Launch Services puede ofrecer Studio como editor de `.isfs`. |
| [studio_file_associations.nsh](../../packaging/studio_file_associations.nsh) | Registra la opción Abrir con de Windows y el comando Unicode. | La desinstalación comprueba la propiedad de la asociación antes de retirarla. |
| [studio_setup_ui.nsh](../../packaging/studio_setup_ui.nsh) | Muestra la licencia MIT y los avisos incluidos sin conexión, aplica la selección de componentes y muestra el resultado de la instalación. | Inter se registra para el proceso del asistente. Las opciones controlan los archivos y accesos que se instalan. NSIS sigue gestionando el progreso. |
| [CMakeLists.txt del instalador](../../packaging/setup/CMakeLists.txt) y [prepare.cmake.in](../../packaging/setup/prepare.cmake.in) | Compilan la biblioteca de presentación con Visual Studio C++ x86 cuando CPack genera el instalador NSIS. | La biblioteca usa la arquitectura del proceso NSIS incluso cuando el editor se compila con otra arquitectura o compilador. El ZIP prescinde de esta biblioteca. |
| [setup_window.cpp](../../packaging/setup/setup_window.cpp) | Define el marco y la distribución del asistente y dibuja los botones y casillas existentes. | NSIS conserva las acciones, la validación de la ruta, el progreso y los errores. La presentación permanece cargada mientras sus funciones estén activas. |
| [setup_paint.hpp](../../packaging/setup/setup_paint.hpp) y [setup_paint.cpp](../../packaging/setup/setup_paint.cpp) | Definen la geometría, los colores y el dibujo por software del instalador. | Usan GDI y GDI+ de Windows. Los requisitos del asistente son independientes de la pila gráfica y tipográfica del editor. |
| [setup/style.hpp](../../packaging/setup/style.hpp) | Comparte dimensiones, colores y orden de páginas entre los instaladores gráficos. | Mantener la composición aprobada al ajustar un instalador. |
| [ready_badge.hpp](../../packaging/setup/ready_badge.hpp) | Genera el mismo indicador de finalización suavizado para ambas interfaces de instalación a la resolución del framebuffer. | El indicador se dibuja sobre la superficie compartida. Ambas interfaces copian sus píxeles a resolución completa. |
| [portable/CMakeLists.txt](../../packaging/setup/portable/CMakeLists.txt) y [setup_main.cpp](../../packaging/setup/portable/setup_main.cpp) | Compilan y dibujan las seis pantallas nativas de Linux y macOS con el renderizador por software de SDL2. | SDL2 pertenece al asistente. El editor conserva Vulkan y sus formatos de distribución independientes. |
| [setup_files.hpp](../../packaging/setup/portable/setup_files.hpp) y [setup_files.cpp](../../packaging/setup/portable/setup_files.cpp) | Inspeccionan el árbol preparado, copian a una carpeta provisional y confirman la instalación en un destino nuevo. | El sistema rechaza las colisiones concurrentes sin sustituir el destino existente. Cancelar antes de confirmar retira la carpeta provisional. |
| [make_setup_art.ps1](../../packaging/make_setup_art.ps1) | Genera el panel lateral con el logotipo oficial y los encabezados con iconos del mapa compartido de Tabler. | Los BMP se escriben bajo el directorio de compilación. Se conservan los bytes y las proporciones del logotipo original. |
| [verify_package.py](../../packaging/verify_package.py) | Comprueba sumas, carga instalada y arranque del ZIP o DEB. | Compara la documentación con su fuente. El DEB se instala y retira bajo una raíz aislada. |
| [windows_runtime_licenses.py](../../packaging/windows_runtime_licenses.py) | Instala y verifica avisos para cada DLL y crea el archivo fuente complementario. | Una DLL desconocida o una versión no revisada detiene el empaquetado. |
| [verify_windows_installer.ps1](../../packaging/verify_windows_installer.ps1) | Verifica preflight y, en modo completo, instalación, accesos, registro y retirada. | El preflight detecta conflictos antes de tocar una instalación. El ciclo real necesita el entorno adecuado. |
| [studio_status_source.hpp.in](../../packaging/studio_status_source.hpp.in) | Incrusta la implementación de los controles de estado. | El exportador puede copiar el helper sin depender de archivos del editor en ejecución. |
| [studio_knobs_sources.hpp.in](../../packaging/studio_knobs_sources.hpp.in) | Incrusta cabecera, implementación y licencia fijadas de la perilla. | Las comprobaciones del catálogo y las exportaciones usan la revisión revisada. |
| [studio_vulkan_source.hpp.in](../../packaging/studio_vulkan_source.hpp.in) | Incrusta el host Vulkan y su adaptador de imágenes. | Los proyectos emitidos pueden construirse de forma independiente. |
| [check_docs.py](../../tools/check_docs.py) | Comprueba enlaces, traducciones e inventario de código. | Detecta rutas movidas y archivos con documentación ausente en CI. |
| [checks.yml](../../.github/workflows/checks.yml) | Ejecuta el verificador del repositorio y pruebas centrales. | Las contribuciones se verifican sin una sesión gráfica. |
| [desktop.yml](../../.github/workflows/desktop.yml) | Compila el editor gráfico para un host elegido. | Permite verificar configuración de plataforma de forma controlada. |
| [apple-exports.yml](../../.github/workflows/apple-exports.yml) | Compila proyectos exportados macOS e iOS con Xcode. | Comprueba la aplicación que genera Studio y su bundle. |
| [macos-package.yml](../../.github/workflows/macos-package.yml) | Genera y comprueba el DMG del editor para Intel y Apple Silicon. | Comprueba el contenido real de la imagen mediante montaje y validación del bundle. |

## Verificación

Ejecuta `python tools/check_docs.py` y la [prueba del paquete](../BUILD_AND_TEST.es.md#distribución) del host. Si cambias un área de instalación, comprueba su contenido en el artefacto generado y que el editor arranque desde él. [Flujos de GitHub](../CI.es.md)

## Código fuente correspondiente para Windows

El registro de MSYS2 fija la revisión y los avisos de cada DLL. Usa la misma cadena revisada al preparar el instalador y la distribución portátil. Lee `Windows-Runtime.json` de una instalación provisional o del ZIP. Sus entradas de fuentes indican qué archivos exactos hay que recuperar de MSYS2 y sus sumas SHA-256. El ZIP contiene los archivos de código original, parches y recetas de MSYS2.

```powershell
python packaging/windows_runtime_licenses.py bundle --manifest ruta/a/Windows-Runtime.json --cache ruta/a/fuentes-msys2 --output build/package/packages
```

Publica el ZIP complementario y su suma junto a ambos binarios de Windows. Mantén disponible el código correspondiente mientras ofrezcas el binario. El instalador y el ZIP portátil incluyen los textos y las indicaciones. Si otra cadena de Windows incluye DLL, configura `STUDIO_WINDOWS_RUNTIME_NOTICES` con una carpeta de avisos revisados por cada DLL, nombrada con el nombre de archivo de esa DLL. Quien distribuya esa compilación debe verificar las condiciones y proporcionar las fuentes cuando corresponda. [Inventario de licencias](../../third_party/README.md)
