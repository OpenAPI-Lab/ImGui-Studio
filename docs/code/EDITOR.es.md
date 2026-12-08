# Arranque, interfaz y lienzo

[English](EDITOR.md)

El host posee GLFW y el contexto ImGui. `StudioApp` coordina el documento y usa al renderer para observar la geometría. El lienzo produce propuestas de edición validadas antes de guardarlas en el historial.

## Contrato de los archivos

| Archivo | Qué hace | Por qué existe y qué conservar |
| --- | --- | --- |
| [studio_wayland_chrome.hpp](../../src/app/studio_wayland_chrome.hpp) | Negocia la decoración Wayland y clasifica las regiones de la ventana. | Delega los gestos a GLFW y conserva los controles nativos cuando el compositor los exige. |
| [studio_editor_appearance.hpp](../../src/editor/studio_editor_appearance.hpp) | Define y aplica las paletas del editor y guarda la selección. | El editor guarda estas opciones en `appearance.json` y el diseño mantiene su propio estilo. |
| [studio_design.hpp](../../src/editor/studio_design.hpp) | Medidas compartidas, tipografía, trazos de iconos y proporción del logo. | Usar en el editor. |
| [studio_glyphs.inc](../../src/editor/studio_glyphs.inc) | Asigna glifos Tabler Outline a los roles semánticos. | Regenera el subconjunto local al modificar la asignación. |
| [studio_editor_layout.hpp](../../src/editor/studio_editor_layout.hpp) | Lee y guarda las medidas y visibilidad de los paneles en `layout.json`. | Usa valores predeterminados para campos ausentes o inválidos y guarda el archivo por reemplazo atómico. |
| [studio_project_file_picker.hpp](../../src/editor/studio_project_file_picker.hpp) | Resuelve la carpeta de inicio del selector. | Studio UI |
| [studio_native_file.hpp](../../src/app/studio_native_file.hpp) | Solicitudes compartidas de apertura, guardado y selección de carpetas. Distingue cancelación e indisponibilidad. | Studio UI |
| [studio_native_file.cpp](../../src/app/studio_native_file.cpp) | Cuadros de selección nativos de Windows con rutas UTF-16 y acceso al sistema de archivos. | Studio UI |
| [studio_native_file_linux.cpp](../../src/app/studio_native_file_linux.cpp) | XDG Desktop Portal FileChooser en Linux y alternativa con un selector del escritorio disponible. | Studio UI |
| [studio_native_file.mm](../../src/app/studio_native_file.mm) | Paneles de AppKit para abrir, guardar y elegir carpetas en macOS. | Studio UI |
| [studio_workspace_files.hpp](../../src/editor/studio_workspace_files.hpp) | Resuelve y lista archivos en la carpeta del proyecto guardado. | Respeta la decisión sobre archivos existentes y omite enlaces. |
| [main.cpp](../../src/app/main.cpp) | Inicializa ventana, Vulkan, ImGui, fuentes y bucle. Implementa las pruebas de arranque y glifos. | Crea y destruye recursos en orden. La prueba de arranque presenta tres fotogramas con la persistencia deshabilitada. |
| [studio_vulkan.hpp](../../src/app/studio_vulkan.hpp) | Define la vida del renderer, el inicio y presentación de fotogramas y la creación y retiro de texturas. | Conservar el contexto ImGui y la ventana GLFW hasta destruir el renderer. |
| [studio_vulkan.cpp](../../src/app/studio_vulkan.cpp) | Carga Vulkan mediante GLFW, elige dispositivo de presentación y administra swapchain, sincronización, descriptores y staging. | Reutiliza cada fotograma tras su fence y cada semáforo de presentación por imagen. Retira texturas al completar los envíos que las usan. |
| [studio_window_chrome.hpp](../../src/app/studio_window_chrome.hpp) | Integración del marco nativo y comandos de ventana. | Procesa las zonas activas de Win32 y despacha las operaciones de los adaptadores de plataforma. |
| [studio_cocoa_chrome.mm](../../src/app/studio_cocoa_chrome.mm) | Cabecera de AppKit. | Reserva el espacio de los botones estándar y entrega el arrastre a NSWindow. |
| [studio_cocoa_documents.mm](../../src/app/studio_cocoa_documents.mm) | Recibe los eventos de apertura de Finder. | Pone la ruta en cola y despierta el editor para respetar la confirmación de cambios pendientes. |
| [studio_x11_chrome.hpp](../../src/app/studio_x11_chrome.hpp) | Gestos de ventana X11. | Comprueba _NET_SUPPORTED antes de delegar el movimiento o el tamaño al gestor de ventanas. |
| [studio_fonts.hpp](../../src/app/studio_fonts.hpp) | `loadStudioFonts` busca fuentes y construye el atlas de la interfaz. | La cobertura depende de los archivos disponibles. Cambia rangos y búsqueda con una prueba de glifos en los seis catálogos. |
| [studio_ui.hpp](../../src/editor/studio_ui.hpp) | Declara `StudioApp`, selección, estado de proyecto, diálogos e historial. | Concentra el estado que sobrevive un fotograma. Mantén los servicios y el documento bajo el dueño adecuado. |
| [studio_ui.cpp](../../src/editor/studio_ui.cpp) | `commitChange`, `undo` y `redo` coordinan diseño y efectos de sesión. Contiene los paneles y acciones. | La confirmación central mantiene versiones, exportación y compilaciones sincronizadas con el documento. |
| [studio_secondary.cpp](../../src/editor/studio_secondary.cpp) | Ventanas secundarias, borrador de Ajustes, avisos y lectura local de créditos y licencias. | Mantiene los cambios sin confirmar en memoria y aplica las preferencias mediante sus servicios existentes. |
| [studio_secondary.hpp](../../src/editor/studio_secondary.hpp) | Superficies, encabezados y acciones gráficas compartidas. | Utiliza las paletas de Studio y los pictogramas de Tabler en todos los temas. |
| [studio_canvas.hpp](../../src/editor/studio_canvas.hpp) | Declara `NativeCanvas` y `CanvasUpdate` para los gestos. | La propuesta comunica selección o edición al editor sin que el gesto posea el archivo del proyecto. |
| [studio_canvas.cpp](../../src/editor/studio_canvas.cpp) | `hitTest` y `process` eligen geometría visible y resuelven arrastre, tamaño y destinos. | Un gesto pendiente anticipa el destino. El documento cambia al confirmar, con un solo paso de deshacer. |
| [studio_preview.hpp](../../src/editor/studio_preview.hpp) | Define `PreviewItem`, `PreviewReport`, estado de ventana y `NativePreview`. | Separa geometría observada, limitaciones y valores transitorios de las propiedades del diseño. |
| [studio_preview.cpp](../../src/editor/studio_preview.cpp) | Dibuja controles nativos y el inspector, registra geometría y restaura estilos personalizados. | La sesión de preview puede editar valores temporales. Los estilos y límites del diseño se aplican localmente para proteger el resto del editor. |

## Recorrido de una edición

**Supr** retira la selección de diseño cuando el lienzo, la jerarquía o el inspector tienen el foco y no hay un control activo ni un diálogo abierto. El clic derecho resuelve el destino con `NativeCanvas::hitTest` y selecciona el widget bajo el puntero. **Propiedades** enfoca el inspector. **Eliminar** pasa por `StudioApp::deleteWidgets`, que preserva los contenedores internos de la biblioteca y confirma el borrado como una sola edición que se puede deshacer.

Abre [el ejemplo de lienzo](../../examples/barra-y-lienzo-libre.json) y arrastra un hijo. El renderer publica `PreviewItem`, el lienzo resuelve el objetivo y `StudioApp` confirma el proyecto devuelto. **Esc** cancela antes de confirmar. Ese recorrido permite localizar un fallo de hit testing, validación o persistencia por separado.

La distribución pertenece a `StudioApp`. El espacio disponible limita las dimensiones dibujadas. Las medidas preferidas se conservan al achicar la ventana y se aplican de nuevo cuando hay espacio. Arrastrar el borde entre paneles cambia las medidas y las guarda al soltarlo. La franja vertical dibuja una línea central fina. Las separaciones horizontales dejan ver las guías del fondo. El objeto opcional placements de layout.json guarda la posición y el tamaño de cada panel flotante y su estado plegado. Si falta, se aplica la distribución acoplada predeterminada. El Diseñador añade una sombra a las ventanas que carecen de ella y muestra los tiradores de título y los contornos de selección al pasar el puntero. **Solo lienzo** conserva los paneles marcados para restaurarlos al salir. Las operaciones de distribución conservan el documento y su historial. `SessionRecoveryUiTest` comprueba los separadores y recupera la distribución en otro proyecto.

## Creación del proyecto y archivos de trabajo

`renderNewProject` recoge la carpeta y las opciones de diseño. `createProjectFromSetup` escribe un JSON validado mediante una operación atómica sin reemplazo y lo abre con el cargador habitual. `studio_workspace_files.hpp` resuelve rutas dentro de la carpeta del proyecto, omite enlaces y carpetas del historial de Studio, y aplica las opciones del proyecto al listar archivos. El IDE compara el archivo con el contenido cargado antes de guardar.

`generateCppBundle` añade el punto de integración opcional para C++ de escritorio. El host incluye `studio_custom_ui.hpp` y llama a `RenderStudioCustomUI()` después del diseño. El botón de vista previa compila ese proyecto en el directorio de compilación de Studio y lo abre en un proceso separado cuando termina correctamente.

## IDE y Marketplace

`renderDesigner` distribuye el lienzo y los paneles de diseño. El IDE llama a los exportadores de escritorio y usa su mapa ordenado de archivos para mostrar el seleccionado. El paquete se regenera cuando cambia el proyecto, el lenguaje de salida o el renderizador C++. La selección cambia la vista del IDE y **Exportar** usa los selectores de destino existentes.

`renderWidgetStore` se abre desde **Ajustes** en la pantalla de inicio o dentro de un proyecto. Comparte el estado de las extensiones con la paleta. **Mi biblioteca** gestiona las definiciones de widgets reutilizables.

El explorador obtiene sus filas de `workspaceFiles`. Forma las carpetas a partir de rutas relativas y mantiene separado el mapa del exportador. `openWorkspaceFile` revalida cada ruta y carga un búfer de texto con límite de tamaño. Actualizar puede recargar un búfer limpio. Con cambios pendientes se bloquea el cambio de archivo y el cierre de la pestaña. `saveWorkspaceFile` coteja los bytes originales antes de escribir de forma atómica. El visor en lectura dibuja un margen fijo de números y colores de sintaxis. Los archivos editables conservan la entrada, el teclado y el portapapeles nativos de Dear ImGui y calculan el margen con el desplazamiento real del campo.

## Pantalla de inicio

El [logo interno](../../assets/ImGui_Studio_Logo_Transparent.png) conserva sus proporciones al dibujarse en el editor. Los paquetes de escritorio usan tamaños de sistema derivados del [icono original](../../assets/ImGui_Studio_App_Icon.png).

`renderWelcome` presenta proyectos y novedades en dos columnas y las apila cuando falta ancho. CMake incorpora la [ilustración de inicio](../../assets/welcome.jpg) al ejecutable. `NativeImageCache` la decodifica y reutiliza la textura Vulkan. El anuncio es local y enlaza a GitHub. Para reemplazarlo, actualiza `kWelcomeNewsId` y los textos traducidos de la tarjeta. `welcome_news.json` guarda el identificador descartado.

`renderWelcomeToolbar` coloca los controles junto al encabezado. **Ajustes** abre directamente la ventana nativa independiente. Ahí se administran el idioma, la apariencia y la distribución del editor. **Actualizaciones** abre el panel de versiones. El inicio también ofrece plantillas y accesos a la tienda, la documentación y la información de versión.

## Selector de proyectos

`requestProjectPicker` prepara el modo **Abrir** o **Guardar como**. Empieza en la carpeta del proyecto actual cuando existe. Al abrir desde el inicio usa la carpeta del último reciente si la conoce. Para el primer guardado de una copia recuperada puede usar la carpeta de origen. La carpeta personal es el valor de respaldo.

`renderProjectFilePicker` usa `GetOpenFileNameW` o `GetSaveFileNameW` si hay una ventana activa de Windows. El selector integrado usa `ProjectFileBrowser` para enumerar una carpeta y añade `.json` al guardar un nombre sin extensión. Abrir pasa la ruta a `openProject`, que carga y valida antes de reemplazar el diseño. Guardar pasa la ruta a `saveProjectTo`, que conserva la comprobación de cambios externos cuando se guarda sobre el archivo actual. Un resultado inválido deja la selección abierta con su error. Cancelar deja intacto el proyecto actual.

## Preferencias visuales

`EditorAppearance` guarda el identificador de la paleta en `appearance.json`, dentro del [directorio de estado](../PROJECT_FORMAT.es.md#directorio-de-estado). Si una preferencia es inválida, se usa su valor predeterminado. `applyEditorAppearance` configura las superficies de la aplicación y el viewport toma el color de fondo de la paleta. Durante el dibujo del proyecto, el canvas conserva y restaura ese estilo para aplicar las propiedades del diseño en su propio ámbito.

## Espacio de trabajo de Vista previa

`StudioApp::renderPreviewWorkspace()` reserva el área de trabajo compartida para `##PreviewCanvas`. Su recorrido de desplazamiento utiliza las dimensiones del lienzo del proyecto. `renderCenterCanvas()` calcula el origen a partir del rectángulo visible y el desplazamiento nativo para usar coordenadas a escala 1:1. El mismo recorte delimita el dibujo y la interacción dentro de la vista previa. Los paneles conservan su distribución para la próxima vuelta al Diseñador.

`resetPreview()` copia el estado de diseño en memoria y reinicia el estado temporal de widgets y ventanas que mantiene `NativePreview`. La barra de herramientas también ofrece la vista previa combinada si el proyecto contiene `studio_custom_ui.hpp`. Esta acción compila un proyecto nativo para ejecutar juntos el diseño generado y el código personalizado en una ventana aparte. La vista previa interna permanece operativa.

## Verificación

Usa `NativeCanvasEditingTest`, `NativeWidgetPreviewTest`, `NativeImagePreviewTest` y `SessionRecoveryUiTest`. La prueba de interfaz comprueba el selector integrado, archivos con acentos, rechazos de JSON inválido, cancelación y persistencia de apariencia. Para verificar el selector del sistema, abre y guarda desde una ventana normal en Windows. Si cambia la geometría, repite una prueba manual con clipping, zoom y una ventana superpuesta. [Lienzo](../CANVAS.es.md)


## Código e iconos de archivo

| Archivo | Responsabilidad |
| --- | --- |
| [studio_code.hpp](../../src/editor/studio_code.hpp) | Modelo de documentos UTF-8, roles y rangos del resaltado. |
| [studio_code.cpp](../../src/editor/studio_code.cpp) | Actualiza el árbol de cada documento en segundo plano. Descarta análisis de revisiones obsoletas y usa la consulta de la zona visible. |
| [studio_semantic.hpp](../../src/editor/studio_semantic.hpp) | Interfaz del análisis de símbolos local y conversión de posiciones. |
| [studio_semantic.cpp](../../src/editor/studio_semantic.cpp) | LSP por stdio sobre espacios de trabajo autorizados. Combina únicamente tokens de la revisión vigente. |
| [studio_file_kind.hpp](../../src/editor/studio_file_kind.hpp) | Asocia extensiones y nombres a idiomas e iconos compartidos por filas y pestañas. |
| [StudioSyntax.cmake](../../cmake/StudioSyntax.cmake) | Fija y verifica los siete archivos fuente MIT. Compila solo el runtime y los parsers que usa el editor. |
| [studio_syntax_queries.hpp.in](../../packaging/studio_syntax_queries.hpp.in) | Incorpora las consultas de resaltado al binario a partir de fuentes verificadas. |
| [verify_code.cpp](../../tests/verify_code.cpp) | Cubierta de gramáticas, invalidación al editar y offsets Unicode. |

El editor de código aplica el color a los glifos que dibuja el campo multilínea de Dear ImGui. La pasada de color sigue el cálculo de posiciones de la fuente, incluido el ancho cero de los retornos de carro. El búfer conserva los finales de línea originales al copiar y guardar.
