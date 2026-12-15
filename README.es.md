# ImGui Studio

**Idioma** · Español

[English](README.md)

## Descripción del proyecto

ImGui Studio es una aplicación de escritorio en C++20 para diseñar interfaces con Dear ImGui. Organiza ventanas y widgets, pruébalos en una vista previa interactiva y usa el IDE para editar archivos del proyecto o revisar código generado. Studio dibuja su propia interfaz con Vulkan. El destino de exportación determina el lenguaje y el backend gráfico disponibles para tu proyecto.

## Estado del proyecto

**2.0.0 Alpha** es una versión preliminar. Las funciones y la apariencia pueden cambiar antes de una versión estable. El editor con Vulkan se ha ejecutado en Windows y en Ubuntu bajo WSL. La ejecución nativa en macOS y la validación del DMG siguen pendientes. [Guía de instalación](docs/INSTALLATION.es.md) · [Historial de cambios](CHANGELOG.es.md) · [Capacidades y validación](docs/CAPABILITIES.es.md)

El árbol de fuentes incluye el flujo opcional de paquetes ISEP 1.0. Su aceptación por plataforma y rendimiento sigue abierta. [Guía y estado de validación de ISEP](docs/ISEP.es.md)

## Vista previa visual y demostración

Estas cuatro capturas muestran ImGui Studio **2.0.0 Alpha** en esta versión preliminar. La interfaz y las funciones están sujetas a cambios.

### Pantalla de bienvenida

![Pantalla de bienvenida con plantillas de proyecto y accesos a la documentación y el Marketplace](docs/images/screenshots/welcome.webp)

### Diseñador

![Diseñador con un monitor de actividad de ejemplo en el lienzo, su biblioteca de widgets, jerarquía y propiedades](docs/images/screenshots/designer.webp)

### IDE

![IDE con los archivos del proyecto y el código C++ generado para el monitor de actividad con resaltado de sintaxis](docs/images/screenshots/ide.webp)

### Marketplace

![Marketplace con catálogo revisado, información de fuentes y licencias y acciones para instalar o bajar el código fuente](docs/images/screenshots/marketplace.webp)

Abre el ejemplo de lienzo libre para explorar la colocación y los controles de ventana, o carga el ejemplo de estado y progreso para probar un interruptor, un indicador de carga y uno circular en **Vista previa**. Ambos ejemplos son editables. [Lienzo libre](examples/barra-y-lienzo-libre.json) · [Estado y progreso](examples/estado-y-progreso.json)

## Funciones principales

- **Bienvenida.** Empieza con un lienzo de escritorio, teléfono o automóvil, elige dimensiones personalizadas o vuelve a abrir un proyecto reciente.
- **Diseñador.** Coloca widgets libremente o en flujo. Selecciona y alinea elementos, organiza la jerarquía, edita propiedades y guarda la distribución de los paneles. Guarda en Favoritos los widgets que más utilizas.
- **Vista previa y proyectos.** Prueba controles sin alterar el diseño guardado. Guarda proyectos nuevos en `.isfs`, abre proyectos JSON anteriores y restaura versiones o copias de recuperación disponibles. [Formato de proyecto](docs/PROJECT_FORMAT.es.md)
- **IDE.** Explora y edita archivos de texto del proyecto, revisa el código generado y usa resaltado sintáctico sin conexión. El resaltado semántico admite servidores de lenguaje configurados por separado para espacios de trabajo de confianza. [Manual del editor](docs/WORKFLOW.es.md)
- **Marketplace.** Explora widgets y fuentes revisados, administra contenido instalado e importa widgets reutilizables y fuentes para tus proyectos. El catálogo indica qué elementos instala Studio y cuáles ofrecen enlaces para integrarlos manualmente. [Biblioteca y catálogo](docs/WIDGET_LIBRARY.es.md)
- **Exportación y compilación.** Genera código para destinos de escritorio compatibles, elige un renderer al exportar C++ y usa los complementos opcionales para móviles y plataformas de Apple. La cobertura de widgets varía según el destino. [Guía de exportación](docs/EXPORTING.es.md)
- **Apariencia e idioma.** Elige entre siete paletas de Studio y seis idiomas integrados. [Localización](docs/LOCALIZATION.es.md)

## Primeros pasos

1. Instala un paquete publicado o compila Studio desde el código fuente. [Guía de instalación](docs/INSTALLATION.es.md)
2. En **Nuevo proyecto**, elige una carpeta y un tamaño de lienzo. Para empezar con un diseño existente, usa **Abrir proyecto**. [Ejemplo de lienzo libre](examples/barra-y-lienzo-libre.json)
3. En el **Diseñador**, añade un widget a una ventana y edita sus propiedades. Cambia a **Vista previa** para probarlo. Guarda el diseño y abre el **IDE** para revisar el código.

## Instalación

Elige un paquete disponible en GitHub Releases y verifica su SHA-256 antes de instalarlo. Ejecuta el EXE en Windows x64 o instala con APT el DEB de tu distribución de Linux. Studio requiere una sesión gráfica, el cargador Vulkan y un dispositivo con un controlador que pueda presentar Vulkan 1.1. Si actualizas desde 1.0.3, descarga el paquete Alpha desde la página de versiones. [Descargas e instalación](docs/INSTALLATION.es.md) · [Configuración de Vulkan](docs/BUILD_AND_TEST.es.md)

## Uso

| Área | Qué puedes hacer |
| --- | --- |
| **Diseñador** | Inserta controles desde **Widgets**, organízalos en **Jerarquía** y ajusta sus etiquetas, valores, tamaños y posiciones en el inspector. |
| **Vista previa** | Prueba el proyecto a su tamaño de diseño y restablece los valores interactivos cuando lo necesites. |
| **IDE** | Edita archivos asociados al proyecto, elige un destino de exportación y revisa los archivos generados. Exporta a una carpeta y sigue las instrucciones de compilación que se incluyen. |
| **Marketplace** | Encuentra contenido revisado, consulta su licencia y administra widgets y fuentes para tus proyectos. |

Usa **Archivo → Guardar** para actualizar el proyecto. Abre un diseño JSON anterior y usa **Guardar como** para crear una copia en ISFS. [Manual del editor](docs/WORKFLOW.es.md) · [Catálogo de widgets](docs/WIDGETS.es.md) · [Guardado y recuperación](docs/RECOVERY.es.md)

## Compilar desde el código fuente

Usa CMake 3.16 o posterior, Ninja y un compilador C++20. La primera configuración descarga GLFW, Dear ImGui y stb con hashes fijados. CMake obtiene también los encabezados Vulkan fijados si no están disponibles localmente.

- **Windows** — usa MSYS2 UCRT64 con GCC o una terminal de desarrollo de
  Visual Studio con MSVC. CMake, Ninja y el compilador deben estar en el PATH.
- **Ubuntu o Debian** — usa GCC e instala el entorno Vulkan, los paquetes de desarrollo de escritorio y el soporte opcional del selector que indica la guía de compilación.
- **macOS** — usa Clang y el SDK de macOS de las herramientas de línea de
  comandos de Xcode. Instala también CMake y Ninja.

Para activar las descargas del catálogo y las conexiones del asistente,
instala las bibliotecas de desarrollo de libcurl 7.85 o posterior.

Desde la raíz, ejecuta:

```sh
cmake -S . -B build/editor -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_CORE_TEST=OFF
cmake --build build/editor --target imgui_studio
```

| Sistema | Salida con Ninja |
| --- | --- |
| Windows | `build/editor/bin/imgui_studio.exe` |
| Linux | `build/editor/bin/imgui_studio` |
| macOS | `build/editor/bin/ImGui Studio.app` |

En WSL, usa WSLg para compilar y ejecutar el editor. [Dependencias y pruebas](docs/BUILD_AND_TEST.es.md)

## Exportación y paquetes

- Las salidas de escritorio incluyen C++, C, Python, C#, Java y Rust. Las
  plantillas de OpenGL y Vulkan para Windows y Linux requieren C++20.
- Android, macOS e iOS tienen complementos C++20 opcionales, con instrucciones
  de compilación en cada plantilla.
- El informe de generación enumera los widgets incompatibles y las salidas parciales del destino elegido. [Guía de exportación](docs/EXPORTING.es.md) · [Empaquetado y verificación](docs/BUILD_AND_TEST.es.md)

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
| [Ayudar a validar macOS](docs/MACOS_VALIDATION.es.md) | Cómo compilar, ejecutar y reportar resultados desde un Mac. |
| [Comprobaciones de GitHub](docs/CI.es.md) | Qué revisa la integración continua y cómo repetir las comprobaciones. |
| [Ampliar el editor](docs/EXTENDING.es.md) | Cómo añadir un widget, un exportador o una traducción. |
| [Referencia técnica](docs/REFERENCE.es.md) | Detalles de controles, diagnósticos, pruebas y requisitos. |

## Cómo contribuir

Lee la guía de contribución y usa el mapa de fuentes para ubicar el componente correspondiente. Incluye un proyecto de ejemplo pequeño y pasos para reproducir cambios de comportamiento. Ejecuta las pruebas pertinentes y actualiza ambas versiones cuando cambie la documentación de usuario. Usa la política de seguridad para informes sensibles. [Guía de contribución](CONTRIBUTING.es.md) · [Mapa de fuentes](docs/SOURCE_MAP.es.md) · [Política de seguridad](SECURITY.es.md)

## Contribuidores

IronBoy-Tech aportó ideas y sugerencias de diseño y usabilidad, probó el funcionamiento de la aplicación, revisó y validó visualmente la interfaz e identificó problemas durante el uso. [Categorías de contribución](CONTRIBUTING.es.md#categorías-de-contribución)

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

El fundador concibió ImGui Studio y dirige sus requisitos, el diseño y la aceptación del producto. OpenAI Codex asistió en la mayor parte de la implementación del código. ChatGPT ayudó a desarrollar conceptos de interfaz, investigar alternativas y comunicar requisitos.

Agradecemos a Omar Cornut, a la comunidad de Dear ImGui y a quienes mantienen las bibliotecas y los recursos que utiliza ImGui Studio. [Dear ImGui](https://github.com/ocornut/imgui) · [Avisos de terceros](third_party/README.md)

## Apoya el proyecto

Soy el fundador y primer contribuidor de ImGui Studio. Como desarrollador independiente, inicié este proyecto con el sueño de convertir mis ideas en herramientas de código abierto al alcance de todos. Ver cómo otros desarrolladores crean sus propios proyectos con ImGui Studio me anima a seguir adelante.

Si quieres ayudarme a seguir trabajando en ImGui Studio o a desarrollar proyectos similares, puedes apoyarme en [Ko-fi](https://ko-fi.com/dummytitan). Las donaciones son completamente voluntarias. Puedes usar el software, acceder a todas sus funciones y participar en la comunidad sin hacer una donación.

Gracias por probar ImGui Studio, compartir tus ideas y ayudarme a mantener vivo ese sueño.

## Licencia

ImGui Studio se distribuye bajo la licencia MIT. Las dependencias conservan sus licencias y avisos. [Licencia MIT](LICENSE) · [Avisos de terceros](third_party/README.md)
