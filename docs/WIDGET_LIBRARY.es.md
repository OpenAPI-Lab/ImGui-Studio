# Biblioteca de widgets y catálogo

[English](WIDGET_LIBRARY.md)


## Definiciones propias

1. Abre **Widgets → Mi biblioteca → Crear widget**. Escribe el nombre y elige **Lienzo en blanco** o un control como **Punto de partida**. También puedes partir del control seleccionado cuando el editor lo permite.
2. Pulsa **Abrir el diseñador**. Añade controles y prueba el resultado en vista previa. Guarda en **Mi biblioteca** para volver al proyecto.
3. Selecciona un contenedor del proyecto y, en **Widgets propios**, selecciona tu definición y pulsa **Insertar**. Para compartirla, usa **Exportar widget** y elige una ruta nueva.

En **Widgets → Mi biblioteca** crea una definición o abre **Añadir desde archivo**. Importa [Tarjeta de proceso](../examples/tarjeta-de-proceso.widget.json), insértala dos veces y cambia una instancia desde el inspector. Los identificadores y propiedades de cada copia se guardan en el proyecto. Una edición de la definición afecta las próximas inserciones.

El importador valida la definición antes de incorporarla a la biblioteca. Los límites del código son 256 entradas, 120 bytes para el nombre, 1024 nodos por widget y 16 MiB por archivo de definición. Los recursos de imagen embebidos acompañan al árbol. Consulta [el contrato de la biblioteca](../include/imguistudio/widgets/studio_widget_library.hpp) al modificar importación o persistencia.

## Explorar el Marketplace

Abre **Marketplace** desde la portada, la barra lateral o el menú **Herramientas → Ajustes**. Dentro del catálogo puedes consultar **Todo el catálogo**, **Widgets**, **Extensiones**, **Fuentes**, **Contenido instalado**, **Mi biblioteca** y **Actualizaciones**. Puedes usar tu biblioteca, crear widgets e importar archivos desde la portada. Insertar un widget en el lienzo o aplicar una fuente requiere abrir un proyecto.

La sección **Fuentes del catálogo** controla qué entradas aparecen en la búsqueda y las categorías. Tus selecciones se guardan en el perfil. Los elementos instalados se conservan al deshabilitar su fuente. El indicador de la comunidad Dear ImGui distingue una comprobación en curso, un índice comunitario reconocido, una respuesta no utilizable y un error de conexión. Usa **Comprobar conexión** para repetirla. La conexión al índice se verifica por HTTPS. El catálogo integrado de Studio se identifica como disponible localmente.

En el Diseñador y el IDE, el selector de modo sigue mostrando el entorno activo mientras el acceso lateral resalta solo Marketplace. Puedes volver con los iconos laterales de tu entorno.

**Añadir contenido** abre la importación de widgets o fuentes, o el directorio comunitario. Importar una definición de widget incorpora su composición a Mi biblioteca. Las fichas de ImPlot, imnodes, ImGuiFileDialog, ImGuizmo e imspinner enlazan su código y licencia para integración manual en C++. La ficha de imgui-knobs ofrece instalación directa de la revisión fijada y muestra los destinos compatibles.

**Actualizaciones** consulta las revisiones de origen del contenido instalado y muestra junto a ellas la versión disponible en Studio. Cuando la revisión de origen es distinta, es necesaria una comprobación de compatibilidad antes de ofrecerla. El adaptador de imgui-knobs se actualiza junto con Studio.

### Fuentes del catálogo

**Fuentes** ofrece Inter 4.1, con el estilo Normal que admite el rasterizador actual, e IBM Plex Sans 2.0.0 en Normal, Negrita y Cursiva. Elige una familia y variante y pulsa **Muestra tipográfica** para ver los glifos del archivo revisado. **Instalar fuente** descarga la variante y su aviso legal, verifica ambos y los guarda en la biblioteca de proyectos del perfil. El sistema operativo conserva su propia biblioteca tipográfica.

Las familias admitidas son gratuitas y permiten uso comercial, incorporación y redistribución bajo sus condiciones de licencia. Las fichas muestran la licencia y los enlaces al origen. Usa **Contenido instalado** para gestionar las variantes. Si Studio ofrece una revisión aprobada posterior, conserva la referencia de la variante al confirmar la actualización. Retirar una fuente deja la referencia en el proyecto. La fuente predeterminada se usa hasta volver a instalar o elegir otra variante. La aplicación al proyecto se hace desde la biblioteca de fuentes, accesible en **Fuentes → Fuentes importadas**, donde las descargas revisadas se distinguen de las importaciones manuales.

### Administrar repositorios externos

En **Fuentes del catálogo**, selecciona **Administrar fuentes**. Pega la dirección HTTPS de un repositorio público de GitHub, como `https://github.com/epezent/implot`, y pulsa **Añadir repositorio**. Studio guarda la lista en tu perfil local. **Comprobar conexión** consulta GitHub a petición y muestra si confirmó el repositorio. **Abrir** lleva al repositorio en tu navegador. **Quitar repositorio** elimina la referencia del perfil y conserva el contenido instalado. Los repositorios externos se guardan como referencias para descubrir contenido. Las entradas instalables se ofrecen a través del catálogo revisado.

## Importar una fuente de proyecto

1. Abre **Marketplace → Fuentes → Fuentes importadas** o **Vista → Fuentes importadas**.
2. Elige un archivo TrueType individual de hasta 2 MiB. Añade la licencia original y los avisos de copyright en un archivo de texto o Markdown UTF-8. Revisa las condiciones antes de confirmar el uso local.
3. Si quieres incluirla en una exportación C++ de escritorio, confirma que las condiciones permiten el uso comercial, la incorporación y la redistribución. Deja la opción desmarcada si los permisos no están claros. Los indicadores de incorporación del archivo también pueden limitarlo al uso local.
4. Importa la fuente, selecciónala en la lista y pulsa **Usar en el proyecto**. Usa **Fuente predeterminada** para quitar la selección.

Diseñador y Vista previa usan la fuente para el contenido del proyecto. Studio, sus menús y los editores de código mantienen su tipografía. Si abres el proyecto en otro equipo, puedes importar y seleccionar la fuente en la biblioteca de ese equipo. [Referencias a fuentes de proyecto](PROJECT_FORMAT.es.md#fuente-local-del-proyecto)

La exportación C++ de escritorio con OpenGL o Vulkan incluye las fuentes elegibles y su aviso original, `LICENSE.project-font.txt`. Los cuadros de exportación y compilación avisan cuando la salida usa la fuente predeterminada. Los otros exportadores conservan su fuente y registran la omisión. [Contrato de exportación](code/EXPORTERS.es.md)

## Perilla del catálogo

Abre **Herramientas → Ajustes → Marketplace** y usa **Instalar** en la ficha de imgui-knobs. Cuando concluya, inserta **Perilla** desde **Extensiones instaladas**. Configura su rango y valor inicial en el inspector y pruébala en **Vista previa**. [Catálogo de widgets](WIDGETS.es.md)

**Catálogo** instala la revisión fijada de imgui-knobs. El cliente obtiene cabecera, implementación y licencia y compara cada archivo con las fuentes revisadas. Solo escribe `extensions/imgui-knobs.json` después de validar la descarga y adquirir el lock de la sesión. Esta confirmación deja disponible la perilla integrada en el editor. C++ incorpora las fuentes y el aviso MIT en la exportación. Los destinos sin render de perilla emiten un marcador y un aviso.

Al retirar la extensión deja de aparecer en la paleta. Un nodo que ya está en un proyecto conserva sus datos. Instala la extensión otra vez para recuperar su vista previa.

## Aportar una extensión

Documenta el origen, revisión, licencia, widget que habilita y destinos afectados. El adaptador nativo, la validación de archivos y el soporte de exportación se revisan en conjunto. Incluye un proyecto pequeño y los avisos que se esperan en destinos parciales. Usa `NativeExtensionCatalogTest` para comprobar instalación, rechazo de contenido alterado y exportación C++.

[Implementación del catálogo](../src/services/studio_extensions.cpp) · [Revisión de imgui-knobs](../third_party/imgui-knobs/SOURCE.md)
