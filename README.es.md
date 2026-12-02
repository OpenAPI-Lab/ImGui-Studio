# ImGui Studio

**Idioma** · Español

[English](README.md)

## Descripción del proyecto

ImGui Studio es un editor visual y generador de código nativo en C++20 para Dear ImGui. Diseña ventanas y controles en un lienzo, prueba su comportamiento en la vista previa y exporta el código fuente para integrarlo en una aplicación.

## Estado del proyecto

La versión 1.0.2 tiene instaladores para Windows x64, Ubuntu 24.04 x64 y Debian 13 x64. Se verificó la generación de proyectos para macOS e iOS. Quedan pendientes la compilación y las pruebas con Xcode y la verificación del paquete del editor para macOS. La compatibilidad de los widgets varía por destino de exportación. [Historial de cambios](CHANGELOG.es.md) · [Capacidades y validación](docs/CAPABILITIES.es.md)

## Vista previa visual y demostración

![Editor de ImGui Studio con un interruptor, un indicador de carga y un indicador de progreso circular en el lienzo](docs/images/editor-preview.png)

**Vista previa de desarrollo · Compilación 1.0.2.** Esta captura muestra el estado de ImGui Studio en esa compilación. El diseño y las funciones pueden cambiar antes de la versión final.

Abre el [ejemplo de lienzo libre](examples/barra-y-lienzo-libre.json) para explorar los controles de la barra de título, la colocación libre y el tamaño de los widgets en el editor. Abre el [ejemplo de estado y progreso](examples/estado-y-progreso.json) para probar un interruptor, un indicador de carga y uno de progreso circular en **Vista previa**.

## Funciones principales

- Diseña con un lienzo de posición libre, una paleta de widgets, una jerarquía y un inspector de propiedades.
- Personaliza títulos de ventana, menús, colores y tamaños. Redimensiona u oculta paneles del editor y reutiliza la distribución guardada entre proyectos.
- Prueba los controles en una vista previa interactiva. Guarda diseños en JSON, abre proyectos recientes y recupera cambios sin guardar cuando exista una copia de recuperación.
- Crea widgets reutilizables desde un lienzo en blanco, importa archivos de widgets y activa extensiones del catálogo.
- Exporta proyectos de escritorio y usa complementos de exportación para Android, macOS e iOS.
- Cambia el idioma del editor y añade paquetes comunitarios. [Localización](docs/LOCALIZATION.es.md)

## Primeros pasos

1. [Instala ImGui Studio](docs/INSTALLATION.es.md) o compílalo desde el código fuente.
2. Abre Studio y selecciona **Nuevo proyecto** o abre el [ejemplo de lienzo libre](examples/barra-y-lienzo-libre.json).
3. Añade o selecciona un widget, edítalo en el inspector y cambia a **Vista previa** para probarlo.

## Instalación

En Windows x64 ejecuta el EXE de la versión. En Ubuntu 24.04 o Debian 13 x64 instala con APT el DEB para tu distribución. La guía incluye los nombres de los archivos, los pasos para verificar el SHA-256 y las instrucciones de desinstalación. [Guía de instalación](docs/INSTALLATION.es.md)

## Uso

En **Widgets**, inserta controles en una ventana. Organízalos en **Jerarquía** y edita sus etiquetas, valores, tamaños y posiciones en el inspector de propiedades. Usa **Vista previa** para interactuar con el diseño e **IDE** para volver a editarlo. Guarda el proyecto editable en JSON desde **Archivo**. Para generar código fuente, elige un lenguaje en **Código generado** y exporta a una carpeta nueva. [Manual del editor](docs/WORKFLOW.es.md) · [Catálogo de widgets](docs/WIDGETS.es.md)

[Selector de archivos](docs/WORKFLOW.es.md#abrir-y-guardar-con-el-selector) · [Apariencia del editor](docs/WORKFLOW.es.md#personalizar-la-apariencia-de-studio)

## Compilar desde el código fuente

Usa CMake 3.16 o posterior, Ninja y un compilador C++20. La primera
configuración descarga GLFW, Dear ImGui y stb con hashes fijados.

- **Windows** — usa MSYS2 UCRT64 con GCC o una terminal de desarrollo de
  Visual Studio con MSVC. CMake, Ninja y el compilador deben estar en el PATH.
- **Ubuntu/Debian** — instala `build-essential`, `cmake`, `ninja-build`,
  `pkg-config`, `libgl-dev`, `xorg-dev`, `libwayland-dev`,
  `wayland-protocols` y `libxkbcommon-dev`.
- **macOS** — usa Clang y el SDK de macOS de las herramientas de línea de
  comandos de Xcode. Instala también CMake y Ninja.

Para activar las descargas del catálogo y las conexiones del asistente,
instala las bibliotecas de desarrollo de libcurl 7.85 o posterior.

Desde la raíz, ejecuta:

```sh
cmake -S . -B build/native -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/native --target imgui_studio
```

| Sistema | Salida con Ninja |
| --- | --- |
| Windows | `build/native/bin/imgui_studio.exe` |
| Linux | `build/native/bin/imgui_studio` |
| macOS | `build/native/bin/ImGui Studio.app` |

El editor se ejecuta en una sesión gráfica. En WSL usa WSLg.

## Exportación y paquetes

- Las salidas de escritorio incluyen C++, C, Python, C#, Java y Rust. Las
  plantillas de OpenGL y Vulkan para Windows y Linux requieren C++20.
- Android, macOS e iOS tienen complementos C++20 opcionales, con instrucciones
  de compilación en cada plantilla.
- Consulta la [guía de exportación](docs/EXPORTING.es.md) para integrar el código
  y la [guía de compilación](docs/BUILD_AND_TEST.es.md) para generar ZIP, EXE y DEB.

## Estructura del repositorio

| Ruta | Contenido |
| --- | --- |
| `src/app/` y `src/editor/` | Arranque, interfaz, lienzo y vista previa. |
| `src/widgets/` y `src/services/` | Gráficos, imágenes, catálogo y conexiones del asistente. |
| `include/imguistudio/` | Cabeceras internas agrupadas por proyecto, widgets, localización, exportación, compilación y servicios. |
| `templates/` | Plantillas de exportación y complementos por plataforma |
| `tests/` y `examples/` | Pruebas, proyectos de muestra y fixtures |
| `cmake/` y `packaging/` | Configuración de compilación, distribución y verificación de instaladores |
| `docs/` | Guías en español e inglés y referencia técnica |
| `third_party/` | Fuentes de terceros y avisos de licencia |
| `tools/` | Herramientas de mantenimiento del repositorio. |

El [mapa de fuentes](docs/SOURCE_MAP.es.md) indica dónde cambiar cada función.

Los [cambios de la versión](CHANGELOG.es.md) incluyen las plataformas verificadas
y los límites conocidos. La [cobertura de idiomas](docs/LOCALIZATION.es.md)
describe los idiomas integrados y los paquetes comunitarios.

## Documentación

| Guía | Qué explica |
| --- | --- |
| [Instalar ImGui Studio](docs/INSTALLATION.es.md) | Qué archivo elegir, cómo comprobar su suma y cómo instalarlo o retirarlo. |
| [Manual del editor](docs/WORKFLOW.es.md) | Inicio, paneles, edición, vista previa, guardado, ejecución y ejemplos. |
| [Lienzo y disposición](docs/CANVAS.es.md) | Flujo, posición libre, gestos, reglas del árbol y pruebas. |
| [Barras de título y acciones](docs/TITLE_BAR.es.md) | Controles integrados, menús y manejo de eventos en el host. |
| [Guardado y recuperación](docs/RECOVERY.es.md) | Versiones, restauración, recuperación y conflictos de guardado. |
| [Diagnósticos de compilación](docs/BUILD_DIAGNOSTICS.es.md) | Fases, navegación al widget y datos para reportar un fallo. |
| [Catálogo de widgets](docs/WIDGETS.es.md) | Qué hace cada control del registro y cuándo utilizarlo. |
| [Compilar, probar y empaquetar](docs/BUILD_AND_TEST.es.md) | Dependencias, opciones CMake y pruebas por área. |
| [Capacidades](docs/CAPABILITIES.es.md) | Funciones disponibles, plataformas verificadas y pendientes. |
| [Arquitectura](docs/ARCHITECTURE.es.md) y [mapa de fuentes](docs/SOURCE_MAP.es.md) | Qué hace cada parte, por qué existe y dónde modificarla. |
| [Cómo funciona el código](docs/code/README.es.md) | Contratos por archivo, ejemplos y pruebas que protegen cada comportamiento. |
| [Formato de proyecto](docs/PROJECT_FORMAT.es.md) | JSON, historial, concurrencia y recuperación. |
| [Exportación e integración](docs/EXPORTING.es.md) | Código generado, herramientas y complementos por destino. |
| [Vulkan](docs/VULKAN.es.md) | Dependencias, exportación de imágenes y pruebas de presentación. |
| [Android](docs/ANDROID.es.md) | Preparación del complemento, APK y comprobaciones en emulador. |
| [macOS e iOS](docs/APPLE_EXPORTS.es.md) | Complementos Metal, Xcode y compilación para simulador. |
| [Run / Build y diagnósticos](docs/RUN_BUILD.es.md) | Perfiles, ciclo de compilación y errores por widget. |
| [Biblioteca y catálogo](docs/WIDGET_LIBRARY.es.md) | Instancias, almacenamiento y validación de extensiones. |
| [Asistente y proveedores](docs/ASSISTANT.es.md) | Conexión, credenciales y aplicación de propuestas. |
| [Validación reproducible](docs/VALIDATION.es.md) | Comandos de pruebas y datos que debe incluir un reporte. |
| [Comprobaciones de GitHub](docs/CI.es.md) | Qué revisa la integración continua y cómo repetir las comprobaciones. |
| [Ampliar el editor](docs/EXTENDING.es.md) | Cómo añadir un widget, un exportador o una traducción. |
| [Referencia técnica](docs/REFERENCE.es.md) | Detalles de controles, diagnósticos, pruebas y requisitos. |

## Cómo contribuir

Lee la guía de contribución y usa el mapa de fuentes para ubicar el componente correspondiente. Incluye un proyecto de ejemplo pequeño y pasos para reproducir cambios de comportamiento. Ejecuta las pruebas pertinentes y actualiza ambas versiones cuando cambie la documentación de usuario. Usa la política de seguridad para informes sensibles. [Guía de contribución](CONTRIBUTING.es.md) · [Mapa de fuentes](docs/SOURCE_MAP.es.md) · [Política de seguridad](SECURITY.es.md)

## Licencia

ImGui Studio se distribuye bajo la licencia MIT. Las dependencias conservan sus licencias y avisos. [Licencia MIT](LICENSE) · [Avisos de terceros](third_party/README.md)
