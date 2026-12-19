# Cambios

[English](CHANGELOG.md)

## 2.0.2

- Novedades muestra anuncios oficiales y noticias de versiones recientes en un carrusel.
- Notificaciones comparte el catálogo de anuncios y conserva el estado de lectura entre sesiones y al cambiar de idioma.
- Studio guarda anuncios para consultarlos sin conexión y conserva el último catálogo válido si falla la actualización.
- Marketplace incluye una ventana de autoría ISEP para crear y editar proyectos de extensión, validar recetas, empaquetar con Extension Compiler y enviar el resultado a revisión.
- El código fuente incluye un menú interactivo y una CLI en Python para autoría y empaquetado ISEP. El recorrido con widgets declarativos firmados se verificó en Windows y Ubuntu WSL. [Guía de autoría ISEP](docs/ISEP-AUTHORING.es.md)

## 2.0.1

- Se incorpora la compilación opcional de ISEP 1.0 desde fuentes, con Extension Compiler e instalación transaccional de paquetes desde Marketplace. Los widgets nativos compatibles pueden actualizarse durante la misma sesión.
- Se documentan la ABI inicial 1.2 de acciones SDK y el protocolo v1 de generadores externos. La aceptación por plataforma y rendimiento sigue abierta. [Guía de ISEP](docs/ISEP.es.md)

## 2.0.0 Alpha

- Bienvenida, Diseñador, IDE y Marketplace rediseñados con un sistema visual compartido, Inter, Tabler Icons, siete paletas y seis idiomas de interfaz.
- Studio dibuja con Vulkan y programa fotogramas en respuesta a la entrada y a cambios visuales. Las exportaciones C++ de escritorio permiten elegir OpenGL o Vulkan.
- Los proyectos nuevos usan el contenedor ISFS 1.0. Puedes seguir abriendo diseños JSON y guardar una copia en ISFS con **Guardar como**. [Formato y migración](docs/PROJECT_FORMAT.es.md)
- El Diseñador admite colocación libre, alineación, Favoritos y paneles móviles y redimensionables. La vista previa interactiva conserva el diseño del proyecto. La vista previa C++ de escritorio puede incluir código Dear ImGui escrito a mano.
- El IDE edita archivos del proyecto y muestra el código generado con resaltado de Tree-sitter sin conexión. El resaltado semántico admite un servidor de lenguaje externo configurado para un espacio de trabajo de confianza.
- El Marketplace distingue el contenido de instalación directa, las descargas de código para integración manual y la biblioteca local. Ofrece fuentes de proyecto revisadas con sus avisos de licencia.
- El asistente de Windows puede actualizar una instalación existente e incluye avisos legales sin conexión. El actualizador de 1.x no reconoce la etiqueta con sufijo Alpha. Descarga esta versión manualmente si actualizas desde 1.0.3. [Guía de instalación y actualización](docs/INSTALLATION.es.md)

El editor requiere un dispositivo Vulkan 1.1 con soporte de presentación. La ejecución y validación del DMG en macOS siguen pendientes. La cobertura de widgets varía según el destino de exportación. [Capacidades y validación](docs/CAPABILITIES.es.md)

## 1.0.3 — 2026-12-02

- Los controles de tamaño entre paneles aparecen al pasar el cursor o al arrastrar. Los paneles contiguos comparten un fondo continuo.
- Las exportaciones C++ requieren C++20 en escritorio, Android, macOS e iOS. El backend nativo de las exportaciones C y el puente nativo de la barra de título de las exportaciones Rust también se compilan con C++20.
- El editor se compila con C++20 y la ventana muestra el nombre **ImGui Studio** con un icono provisional.
- Pantalla de inicio con barra de ajustes, ilustración y una tarjeta de novedades que se puede ocultar.
- **Apariencia de Studio** conserva las paletas y retira el ajuste de redondeo de paneles.
- El inglés es el idioma principal de la documentación. Los dos README tienen una estructura nueva y una captura del editor.

## 1.0.2 — 2026-12-02

- Paneles ajustables y minimizables, modo **Solo lienzo** y distribución guardada entre sesiones y proyectos.
- **Supr** elimina la selección en modo diseño. El menú de clic derecho en el lienzo y la jerarquía ofrece **Propiedades**, **Duplicar** y **Eliminar**.
- Panel **Actualizaciones** con consulta manual o al iniciar, canal preliminar opcional y descarga del instalador de Windows con verificación SHA-256.
- El instalador de Windows detecta una instalación previa y ofrece actualizarla en su carpeta.

## 1.0.1 — 2026-11-29

- **Abrir proyecto**, el primer guardado y **Guardar proyecto como…** permiten navegar por carpetas y elegir el archivo. En Windows se usa el selector del sistema cuando está disponible.
- **Apariencia de Studio** ofrece seis paletas y redondeo ajustable para los paneles del editor. Los ajustes se recuerdan entre sesiones.

## 1.0.0 — 2026-11-24

- Editor visual nativo con pantalla de inicio, proyectos recientes y recuperación
  de cambios sin guardar.
- Lienzo con colocación libre, jerarquía editable, inspector, personalización
  de la barra de título y vista previa.
- Biblioteca con widgets incluidos, creación desde un lienzo en blanco y
  catálogo de extensiones. El primer complemento integrado es imgui-knobs.
- Interfaz en inglés, español, francés, coreano, japonés y chino simplificado,
  con soporte para paquetes de idioma comunitarios.
- Exportación de escritorio a C++, C, Python, C#, Java y Rust. La cobertura
  varía por widget, lenguaje y plataforma.
- Salida Vulkan para C++ en Windows y Linux, además de la salida OpenGL.
- Complementos opcionales C++ para Android con OpenGL ES y para macOS e
  iOS con Metal.

### Verificación y límites

- El editor y el ZIP portátil se probaron en Windows. El ciclo del instalador
  EXE se verificó con Wine en un entorno aislado. La firma Authenticode y el
  aviso de elevación en Windows nativo quedan pendientes.
- El DEB de Ubuntu 24.04 x64 se instaló, arrancó y retiró bajo WSL tanto con
  Wayland directo como con XWayland. El DEB de Debian 13 x64 se instaló y
  retiró con APT y arrancó con X11 virtual en un contenedor Debian 13.
- El APK de ejemplo se compiló para arm64 y x86-64. El arranque, las imágenes,
  el toque, la rotación y la reanudación se probaron en un emulador Android 15
  x86-64. Quedan pendientes el teclado en pantalla y la prueba en un teléfono.
- La generación de los proyectos de macOS e iOS se comprobó en Windows y WSL.
  Su compilación y ejecución con Xcode, y la prueba del DMG, siguen pendientes.

Consulta los [instaladores y las sumas SHA-256](docs/INSTALLATION.es.md).
