# Primer proyecto y flujo del editor

[English](WORKFLOW.md)


1. Abre el editor y elige **Nuevo proyecto**. Para recorrer un diseño ya guardado, abre [Barra y lienzo libre](../examples/barra-y-lienzo-libre.json).
2. Inserta una ventana y controles desde **Widgets**. En **Jerarquía** puedes elegir el contenedor que los recibe y reorganizar el árbol.
3. Selecciona un nodo y usa el **Inspector** para ajustar las propiedades. Las opciones visibles dependen del tipo. En las ventanas puedes configurar título, menú, controles de ventana y apariencia.
4. En modo diseño, selecciona un widget y pulsa **Supr** para quitarlo. También puedes hacer clic derecho en el widget desde el lienzo o la **Jerarquía** para abrir **Propiedades**, **Duplicar** o **Eliminar**. Usa **Deshacer** si quieres recuperarlo.
5. Usa **Vista previa** para probar clics y valores. El editor guarda valores de diseño y la vista previa mantiene por separado los valores temporales de interacción.
6. Guarda el proyecto como `.isfs`. En **IDE** elige un lenguaje, revisa los archivos y exporta a una carpeta nueva. Abre el README del resultado para compilarlo.
7. Para automatizar ese paso durante el diseño, abre **Run / Build**, elige el destino y configura sus herramientas. Compila y prueba el arranque. Cuando cambias el diseño, vuelve a compilar antes de ejecutar.

**Ubicación del proyecto.** Usa **Examinar** en Nuevo proyecto para elegir una carpeta o escribe su ruta completa. Comprueba el archivo que se mostrará como destino. Si ese archivo ya existe, elige otro nombre o ubicación, o confirma el reemplazo de ese archivo. Abrir proyecto y Guardar como usan el selector del sistema cuando está disponible.

## Configurar un proyecto

Elige **Nuevo proyecto**, escribe un nombre y selecciona una carpeta. Los perfiles de escritorio, teléfono y automóvil fijan las dimensiones iniciales en píxeles. Edita el ancho o el alto para un lienzo personalizado. Puedes empezar con el diseño vacío o añadir una ventana inicial con barra de título y botón de cerrar opcionales. Los perfiles determinan el tamaño. Elige la plataforma aparte al exportar.

Si la carpeta tiene contenido, decide si sus archivos existentes aparecerán en el IDE. Studio crea un diseño `.isfs` en la carpeta elegida. Si ya existe un archivo en esa ruta, elige otro nombre o confirma el reemplazo. **Guardar** usa esa ruta. **Guardar como** en otra carpeta guarda una copia del diseño. Los archivos de trabajo permanecen en su carpeta original.

Para abrir un archivo `.isfs` desde el gestor de archivos, selecciona ImGui Studio en **Abrir con** después de instalarlo con el instalador de Windows o el paquete DEB de Linux. También puedes abrirlo desde una terminal con `imgui_studio --open "Proyecto de ejemplo.isfs"`. Usa la ruta del ejecutable si está fuera de tu PATH. Para abrir un diseño JSON anterior, usa **Abrir proyecto** dentro de Studio.

## Preferencias y ventanas secundarias

Abre **Ajustes** desde Bienvenida o desde el engranaje del editor. La ventana tiene su propio marco y se puede mover o redimensionar mientras el editor queda disponible. En **Apariencia** puedes probar el tema en la ventana principal. **Aplicar** guarda los cambios, **Aceptar** guarda y cierra, y **Cancelar** recupera el tema desde la última aplicación de cambios. **Restaurar valores predeterminados** prepara los valores iniciales para revisión.

En Bienvenida, la campana abre los avisos de la sesión. **Comunidad** reúne recursos reales del proyecto. **Acerca de Studio** muestra la versión, colaboradores y licencias. La distribución preparada permite leer las licencias instaladas sin conexión.

## Archivos del proyecto y vista previa con código

En **IDE**, despliega la carpeta del proyecto para recorrer los archivos y subcarpetas adoptados o añadidos al proyecto. Pasa el puntero por una fila o la pestaña para ver su origen. **Actualizar archivos** vuelve a recorrer la carpeta y recarga el archivo activo después de guardar o descartar las ediciones locales. El botón de copia del explorador copia la ruta relativa. Cierra el explorador con su botón y recupéralo con el icono de carpeta junto al documento. En una ventana estrecha, el icono alterna al explorador y al seleccionar un archivo se vuelve al documento.

El archivo de texto activo tiene numeración de líneas y usa una fuente monoespaciada. Usa **Guardar archivo** o **Ctrl+S** para guardarlo, o **Descartar cambios** para recuperar el texto cargado. Resuelve los cambios pendientes antes de cerrar el documento o elegir otro archivo. El IDE muestra una vista JSON de solo lectura del diseño actual. **Código generado** agrupa la salida del exportador. El menú de copia del documento ofrece su contenido y su ruta relativa según el tipo de archivo.

### Resaltado local del código

El IDE y **Código generado** comparten colores de sintaxis para C, C++, C#, Rust, Java y Python. Los colores se actualizan durante la edición. El explorador y las pestañas comparten los iconos de cada tipo de archivo. La sintaxis funciona sin conexión y sin servidor.

Para añadir resaltado semántico a un archivo de una carpeta de confianza, instala por separado su servidor de lenguaje. Crea un archivo JSON fuera del proyecto con rutas absolutas al ejecutable y a las carpetas autorizadas. Antes de iniciar Studio, define la variable de entorno `IMGUI_STUDIO_LSP_CONFIG` con la ruta absoluta al JSON. Este ejemplo usa clangd en Linux. En Windows, escribe la ruta de clangd.exe con barras diagonales o duplica las barras inversas.

```json
{
  "workspaces": ["/home/example/project"],
  "servers": {
    "cpp": {
      "executable": "/usr/bin/clangd",
      "arguments": ["--background-index=0", "--enable-config=false"]
    }
  }
}
```

Las claves son `c`, `cpp`, `csharp`, `rust`, `java` y `python`. Cada entrada admite `arguments`, `initializationOptions` y `settings`. Studio se comunica con el servidor local mediante entrada y salida estándar. Lo arranca al abrir un archivo de una carpeta autorizada y lo detiene al dejar ese contexto. Los servidores pueden cargar proyectos, ejecutar herramientas o conectar con servicios según su configuración. Habilítalos únicamente para ejecutables y carpetas de confianza. Para usarlos sin conexión, descarga de antemano las dependencias del proyecto y configura los servidores para trabajar sin restauraciones de red. El código generado sin un archivo en disco muestra la sintaxis local.

Elige **Nuevo archivo → Crear código de vista previa** para crear `studio_custom_ui.hpp` en la carpeta del proyecto. Implementa `RenderStudioCustomUI()` con llamadas a Dear ImGui y guarda el archivo. Desde **Vista previa**, usa **Probar con código C++** para compilar y abrir una ventana de escritorio separada. El diseño generado y tu función de C++ se dibujan en el mismo fotograma. Con el diseño vacío, puedes usar la función por sí sola. **Run / Build** muestra los errores de compilación. La exportación C++ de escritorio incluye la cabecera y la llamada a su función. Mantén el código personalizado dentro de esa cabecera para compilar la vista previa y exportarlo.

Para posicionar un widget en un diseño nuevo, arrástralo directamente dentro de su contenedor. Desactiva **Posicion explicita** en **Vista** si prefieres trabajar en flujo. Usa **Jerarquía** para reordenar o mover widgets entre contenedores compatibles. **Mostrar guías** enciende o apaga la cuadrícula y el contorno del lienzo independientemente de **Ajustar a cuadrícula**. Las tablas, pestañas y menús conservan sus propias reglas de disposición.

## Diseñador, Vista previa e IDE

Usa **Diseñador** para ubicar ventanas y widgets. Usa **Vista previa** para interactuar con el diseño y vuelve al **Diseñador** para editarlo. **IDE** abre el explorador y el panel de documento. Allí puedes editar archivos de texto del proyecto y consultar los archivos generados en modo de solo lectura. Elige un lenguaje y, para C++, un renderizador. Pulsa **Copiar** para copiar el texto del archivo seleccionado. Para los recursos binarios, el IDE muestra el tamaño. Exporta para guardar el proyecto completo en disco.

En ventanas amplias, la barra lateral permite cambiar entre **Diseñador**, **IDE** y la Marketplace. La barra de herramientas incluye accesos para abrir y guardar proyectos, ejecutar o compilar y ajustar el zoom. Usa el buscador de **Widgets** para filtrar los controles por nombre.

Para consultar un fragmento mientras diseñas, activa **Vista → Paneles → Panel de código**. El panel y el código generado del IDE muestran números de línea y colores de sintaxis.

### Probar el proyecto en Vista previa

La vista previa dedica su área de trabajo al proyecto y muestra el lienzo a tamaño real. Lo centra en cada eje cuando hay espacio. Usa las barras de desplazamiento para recorrer un lienzo más grande. Puedes probar sus widgets y los controles que hayas habilitado en las propiedades de cada ventana.

**Reiniciar vista previa**, en la barra de herramientas, restaura los valores iniciales, la posición y el tamaño de las ventanas y el origen del desplazamiento. Al volver al **Diseñador** recuperas la distribución de paneles y la selección anterior. Las interacciones de la vista previa conservan el diseño guardado y su historial de deshacer.

## Ajustar los paneles

Arrastra el encabezado de un panel para moverlo de forma independiente. Cuando está flotante, puedes cambiar su tamaño desde los laterales, el borde superior o el inferior. Haz doble clic en el encabezado para devolverlo a su posición predeterminada. En la distribución inicial, arrastra las líneas verticales o el espacio sobre **Jerarquía** y **Código generado** para ajustar los paneles contiguos. El cursor indica el borde activo.

Pulsa la flecha del encabezado para plegar el panel y vuelve a pulsarla para desplegarlo. La **×** cierra el panel. Usa **Vista → Paneles** para volver a abrirlo. Ahí puedes activar **Solo lienzo** y desactivarlo para recuperar la distribución anterior. **Restablecer distribución** recupera los tamaños y paneles iniciales. Studio recuerda la distribución al reiniciar y al crear o abrir otro proyecto.

## Inicio, guardado e historial

La pantalla de inicio reúne las opciones para crear y abrir proyectos, los proyectos recientes y una tarjeta de **Novedades** con un enlace a las publicaciones. En la barra superior, **Ajustes** reúne el idioma y la apariencia, y **Actualizaciones** abre el panel de versiones. Pulsa **Ocultar** para descartar el anuncio también en próximos arranques. En ventanas estrechas, la tarjeta aparece debajo de los proyectos y encima de la ilustración.

| Acción | Qué hace y cuándo usarla |
| --- | --- |
| **Nuevo proyecto** | Abre un diseño nuevo. Si el lienzo está vacío, usa **Editar → Nueva ventana** para crear el contenedor raíz. |
| **Abrir proyecto** | Abre el selector de archivos. Navega hasta el `.isfs` o el `.json` anterior, selecciónalo y pulsa **Abrir**. **Proyectos recientes** abre directamente los diseños de la lista. |
| **Guardar proyecto** / **Guardar proyecto como…** | El primer guardado y **Ctrl+Shift+S** abren un selector de carpeta y nombre. Escribe el nombre del archivo y Studio usa `.isfs` en proyectos nuevos y copias. Confirma si quieres reemplazar otro archivo. **Ctrl+S** guarda directamente cuando el proyecto ya tiene destino. |
| **Guardar versión** | Captura un snapshot en el historial. Para actualizar el archivo principal usa **Guardar proyecto**. |
| **Vista → Historial de versiones** | Muestra los snapshots, sus diferencias y opciones para restaurar o eliminar versiones. Al restaurar, guarda el diseño si quieres aplicar ese estado al archivo de proyecto. |
| **Recuperar sesión anterior** | Cuando hay una copia recuperable, **Recuperar copia** restaura el trabajo como un proyecto sin ruta. Guarda la copia con **Guardar proyecto como…**. **Más tarde** conserva la copia y confirmar **Descartar…** la elimina. |

**Ctrl+O** abre el diálogo de proyecto. Usa **Ctrl+Z** para deshacer y **Ctrl+Y** o **Ctrl+Shift+Z** para rehacer. El [contrato de proyecto](PROJECT_FORMAT.es.md) explica qué se escribe en cada archivo.

### Abrir y guardar con el selector

1. Para cargar un diseño, usa **Abrir proyecto** en el inicio o **Archivo → Abrir proyecto…** (**Ctrl+O**). Entra en la carpeta del diseño, selecciona el archivo y pulsa **Abrir**.
2. Para guardar por primera vez o guardar una copia, elige una carpeta en el selector, escribe el nombre y pulsa **Guardar**. **Guardar proyecto como…** (**Ctrl+Shift+S**) vuelve a mostrar el selector. El primer guardado y **Guardar como** preguntan antes de reemplazar otro archivo.
3. Al cancelar el selector puedes seguir trabajando en el proyecto actual. Si una carga falla, el editor muestra el error y conserva el diseño abierto.

Windows usa el selector del sistema cuando está disponible. En el selector integrado, pulsa una carpeta para entrar, **Subir un nivel** para ir a la carpeta superior o **Carpeta personal** para volver a tu carpeta de usuario. Para abrir, se muestran archivos `.isfs` y `.json`. Usa **Guardar proyecto como…** para convertir un proyecto JSON y conservar el original. Si tiene archivos de trabajo con rutas relativas, guarda la copia en la misma carpeta.

## Qué hace cada panel

| Panel o control | Para qué sirve |
| --- | --- |
| **Widgets** | Busca el tipo de control en la paleta. Selecciona primero una ventana o un contenedor compatible y pulsa un widget para insertarlo. También puedes arrastrarlo directamente a un destino. |
| **Jerarquía** | Muestra el árbol completo, incluidos nodos que quedan fuera del área visible. Selecciona, reordena con **Subir/Bajar** o arrastra a otro contenedor compatible. |
| **Lienzo** | Diseña con las ventanas y controles nativos. El **Diseñador** usa el clic para seleccionar. **Vista previa** permite interactuar con los controles. |
| **Inspector de Propiedades** | Ajusta etiqueta, variable, ID ImGui, visibilidad, tamaño y posición cuando el tipo lo permite. También edita valores iniciales, opciones, colores y propiedades específicas. **Duplicar** copia el nodo y **Eliminar** lo retira. |
| **Código generado** | Muestra la salida del lenguaje seleccionado. **Copiar** copia lo que ves y **Exportar** genera un proyecto con los archivos necesarios para compilarlo. |
| **Run / Build** | Usa las herramientas del perfil para generar y probar una versión del diseño. **Probar arranque** ejecuta la comprobación del host generado cuando está disponible. |
| **Vista → Asistente IA** | Abre el selector de proveedores, modelo y conexión. Puedes revisar una propuesta antes de aplicarla como edición. [Configuración y datos que se envían](ASSISTANT.es.md) |
| **Vista → Idioma** | Cambia el idioma de la interfaz. La selección se guarda para el siguiente arranque. [Idiomas y paquetes comunitarios](LOCALIZATION.es.md) |
| **Vista → Apariencia de Studio** | Cambia la paleta del editor. También está en **Ajustes** en la pantalla de inicio. La elección se recuerda al volver a abrir Studio y el diseño conserva sus propios colores. |

## Practicar con un diseño

Si quieres profundizar en un paso, consulta [Lienzo y disposición](CANVAS.es.md), [Barras de título](TITLE_BAR.es.md), [Guardado y recuperación](RECOVERY.es.md) o [Diagnósticos de compilación](BUILD_DIAGNOSTICS.es.md).

1. Crea una ventana y selecciónala en la jerarquía. Inserta un texto y un botón. En el inspector, cambia las etiquetas a **Estado del sistema** y **Actualizar**.
2. Con el botón seleccionado, arrástralo sobre el lienzo para cambiar su orden. Usa **Alt+arrastrar** para cambiarlo a posición libre. Arrastra el tirador de tamaño o ajusta **Ancho** y **Alto** en el inspector cuando estén disponibles. **Vista → Ajustar a cuadrícula** alinea los gestos a pasos de 8.
3. Usa **Ctrl+clic** para añadir o quitar elementos de la selección. Si los controles comparten contenedor, arrastra la selección para agrupar el movimiento. En el lienzo, mantén el botón central para desplazar la vista y usa **Ctrl+rueda** para el zoom. **Inicio** restablece la vista. **Esc** cancela el gesto de arrastre en curso.
4. Selecciona la ventana. En **Barra de título** elige mostrar el título, el plegado y los botones de ventana. Para un menú incrustado, agrega un menú como hijo de la ventana y selecciona **Borde de Menú → Barra de título**. Los tiradores laterales del título ajustan su ancho. Usa el ejemplo [Barra de título](../examples/barra-de-titulo.json) para ver una configuración completa.
5. Selecciona un control y revisa **Colores del widget**. Al habilitar un color propio se sobrescribe su color heredado. Selecciona una ventana para configurar su apariencia. El alcance de las propiedades depende del control y el exportador. [Referencia de controles](REFERENCE.es.md#controles-nativos-alcance-de-la-tercera-entrega)
6. Inserta una casilla, elige su **Valor inicial** y cambia a **Vista previa**. Pruébala con el ratón. **Reiniciar vista previa** recupera el estado inicial y **Diseñador** vuelve a la edición. Cambiar una casilla en la vista previa no cambia el valor inicial del diseño.
7. Guarda el proyecto como `.isfs`. En **IDE**, elige C++ y **Exportar CMake…**. Indica una carpeta nueva cuyo directorio padre exista. Lee el README generado y `codegen_report.txt` para ver los pasos de compilación y los límites del destino. Conecta la acción de **Actualizar** en la aplicación que hospeda el código. [Ejemplo de acción en C++](../examples/title-bar-action/README.es.md)

## Personalizar la apariencia de Studio

1. Elige **Ajustes → Apariencia de Studio** en el inicio o abre **Vista → Apariencia de Studio** desde el editor.
2. En **Paleta del editor**, selecciona **Studio** (predeterminado), **Midnight**, **Graphite**, **Ocean**, **Forest**, **Plum** o el tema claro **Porcelain**.

La paleta se aplica a la interfaz de Studio y se conserva entre sesiones. Para cambiar los colores de una ventana o de un control del proyecto, selecciónalo en el lienzo y usa el **Inspector de Propiedades**.

## Qué camino usar al terminar el diseño

| Quiero… | Qué opción usar |
| --- | --- |
| Conservar un diseño editable | **Archivo → Guardar proyecto**. |
| Probar los valores y la distribución | **Vista previa**. Trabaja dentro de ImGui Studio. |
| Integrar código en otra aplicación | **IDE → Exportar**. Para C++, el modo `.hpp` muestra el encabezado y `Render()` la sección de render; la exportación completa añade el host. |
| Abrir una aplicación independiente | **Proyecto nativo → Ejecutar / Compilar…**. Selecciona el destino y el directorio de trabajo, busca las herramientas y pulsa **Build**. Usa **Run** al finalizar. Vuelve a compilar si cambias el diseño o la configuración usada. |
| Generar para Android, macOS o iOS | En **IDE** selecciona C++ y usa el complemento del destino. [Destinos opcionales](EXPORTING.es.md#destinos-opcionales) |

## Qué ejemplo abrir

| Archivo | Qué probar |
| --- | --- |
| [barra-de-titulo.json](../examples/barra-de-titulo.json) | Menú, botones y personalización del título. |
| [barra-y-lienzo-libre.json](../examples/barra-y-lienzo-libre.json) | Posición, tamaño y jerarquía de controles. |
| [estado-y-progreso.json](../examples/estado-y-progreso.json) | Interruptor, indicador de carga y progreso circular. |
| [vulkan-imagenes.json](../examples/vulkan-imagenes.json) | Casilla y recursos PNG/JPEG en exportación C++. |
| [tarjeta-de-proceso.widget.json](../examples/tarjeta-de-proceso.widget.json) | Importación en **Widgets → Mi biblioteca → Añadir desde archivo**. |

## Biblioteca

**Crear widget** abre un borrador independiente. El lienzo en blanco admite guardar varios elementos agrupados. **Insertar** crea una copia con identificadores propios, por lo que editar la definición afecta las próximas inserciones. El **Catálogo** activa extensiones verificadas de la selección del editor. [Crear, importar e instalar widgets](WIDGET_LIBRARY.es.md)

## Si algo no aparece o no funciona

| Situación | Qué revisar |
| --- | --- |
| Un widget no entra o no se ve | Selecciona una ventana o contenedor compatible. Búscalo en **Jerarquía** y revisa su visibilidad, posición, tamaño y si el padre lo recorta. |
| Una casilla no cambia al pulsarla | Activa **Vista previa** para probar el clic. Para cambiar el estado con el que empieza, vuelve al **Diseñador** y edita su valor inicial. |
| Desaparecieron el menú o los botones del título | Comprueba que la ventana muestre el título y que los controles estén debajo de esa ventana en la jerarquía. |
| **Run** está deshabilitado | Revisa si **Build** terminó y si cambió el diseño, destino o configuración. Compila de nuevo con el perfil actual. [Diagnósticos de Run / Build](RUN_BUILD.es.md) |
| Un control aparece como marcador en el resultado | Abre `codegen_report.txt` y busca el ID del nodo. Compara la cobertura del lenguaje con la función que intentas usar. [Capacidades](CAPABILITIES.es.md) |
