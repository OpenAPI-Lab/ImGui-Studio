# Proyecto, historial y recuperación

[English](PROJECT_FORMAT.md)


## Contrato de archivo

Los proyectos nuevos usan `.isfs`. Studio valida el contenedor y usa su índice para leer el diseño, el catálogo y las imágenes incrustadas. Los archivos de trabajo se referencian de forma relativa a la carpeta del proyecto. Un proyecto con características incompatibles puede abrirse en solo lectura si Studio puede mostrar su diseño con seguridad.

Studio puede seguir abriendo y guardando un proyecto JSON existente. Usa **Guardar proyecto como…** para crear una copia ISFS y trasladar su historial. Guárdala al lado del original cuando tenga archivos de trabajo referenciados por rutas relativas. El JSON original queda disponible.

[Ejemplo de proyecto](../examples/barra-de-titulo.json) · [Validador y serializador](../include/imguistudio/project/studio_serialization.hpp)

### Contenedor ISFS 1.0

Un archivo ISFS empieza con una cabecera de 128 bytes, seguida de los datos de cada sección y un directorio JSON en UTF-8 al final. Los enteros de la cabecera son sin signo y usan orden little-endian. Las posiciones se cuentan en bytes desde el inicio del archivo.

| Posición | Longitud | Campo |
| ---: | ---: | --- |
| 0 | 8 | Firma `49 53 46 53 0D 0A 1A 0A`. |
| 8 | 4 | Versión mayor y menor como dos enteros de 16 bits, `1` y `0`. |
| 12 | 12 | Tamaño de cabecera `128`, indicadores obligatorios `0` y opcionales `0`, de 32 bits cada uno. |
| 24 | 16 | UUID del proyecto en orden de bytes de red. |
| 40 | 16 | Posición y longitud del directorio, de 64 bits cada una. |
| 56 | 8 | Cantidad de entradas y valor reservado `0`, de 32 bits cada uno. |
| 64 | 64 | Dos resúmenes SHA-256 en bytes. El primero cubre el directorio. El segundo cubre la cabecera con los bytes 96–127 puestos a cero. |

El directorio es un arreglo JSON con una entrada por sección. Cada entrada contiene `key`, `schema`, `required`, `codec`, `offset`, `stored`, `raw` y `sha256`. Las claves son únicas y están ordenadas, y los rangos cubren los datos en orden y sin huecos. La Alpha escribe secciones con el códec `0`, donde coinciden la longitud almacenada y la decodificada. El SHA-256 de cada sección se expresa en hexadecimal minúsculo y cubre los bytes almacenados.

`core.meta`, `core.design` y `core.catalog` son obligatorias. El diseño referencia las secciones de cada ventana y las entradas del catálogo por UUID. El catálogo identifica los recursos binarios incrustados por SHA-256. Los archivos del proyecto se resuelven con respecto a su carpeta. El lector comprueba la integridad de la cabecera y el directorio antes de leer las secciones, verifica el SHA-256 de cada sección y rechaza funciones obligatorias desconocidas. Un documento compatible con secciones opcionales desconocidas se abre en modo de solo lectura. [Contratos del lector y el escritor](code/PROJECT.es.md)

## Fuente local del proyecto

La cadena opcional `projectFont` identifica una fuente de la biblioteca local. Admite letras ASCII minúsculas, dígitos y guiones bajos. El JSON, el historial y la recuperación guardan ese identificador. Los proyectos anteriores y los que apuntan a una fuente ausente usan la tipografía predeterminada.

La biblioteca local almacena el archivo, el aviso original y las declaraciones del usuario en un registro CBOR con escritura atómica dentro del directorio de estado de Studio. La importación conserva la tipografía de la interfaz de Studio. Al preparar la exportación se comprueban la declaración del usuario, el aviso y los indicadores de incorporación del archivo TrueType. [Código](../include/imguistudio/project/studio_project_fonts.hpp)

## Tres tipos de persistencia

| Archivo | Qué contiene | Por qué existe |
| --- | --- | --- |
| `proyecto.isfs` | Diseño, recursos incrustados y referencias a archivos de trabajo | Permite compartir y exportar el diseño. |
| `proyecto.isfs.imguistudio/history.json` | Versiones del proyecto | Mantiene hasta 35 snapshots al lado del proyecto. Los proyectos JSON usan una carpeta lateral derivada de su nombre. |
| `recovery/` en el directorio de estado | Checkpoints de sesión, historial y undo/redo | Permite recuperar cambios pendientes tras un cierre interrumpido. |

Al guardar se comprueba si el archivo cambió en disco y se usa reemplazo mediante un archivo temporal. Los locks coordinan sesiones concurrentes. La mera existencia de un `.lock` no indica que un proceso lo mantenga.

**Recuperar copia** abre un documento sin ruta. Usa **Guardar como** para elegir destino. **Descartar** retira la copia confirmada y **Más tarde** la conserva. El último intervalo antes de un checkpoint puede perderse. Las diferencias y los errores del historial se presentan por separado del guardado del proyecto.

## Directorio de estado

Windows usa `%LOCALAPPDATA%/ImGuiStudio`. Linux usa `$XDG_STATE_HOME/ImGuiStudio` o `~/.local/state/ImGuiStudio`. macOS usa `~/Library/Application Support/ImGuiStudio`. Define `IMGUI_STUDIO_STATE_DIR` para aislar una prueba. El directorio contiene también recientes, ajustes de idioma, biblioteca, extensiones y perfiles del editor. Studio guarda la paleta de su interfaz en `appearance.json` y la distribución del editor en `layout.json`. El estilo del diseño se guarda en el JSON del proyecto. [Apariencia de Studio](WORKFLOW.es.md#personalizar-la-apariencia-de-studio) · [Distribución de paneles](WORKFLOW.es.md#ajustar-los-paneles)

## Verificación

`ProjectPersistenceTest` recorre fixtures y escrituras. `DocumentEditingTest` comprueba operaciones válidas e inválidas del árbol. `SessionRecoveryTest` cubre checkpoints, concurrencia y archivos dañados. Consulta el [mapa de pruebas](BUILD_AND_TEST.es.md).

## Ajustes de la carpeta de trabajo

El campo opcional `canvas.freePlacement` del lienzo selecciona la colocación directa al arrastrar. ISFS guarda el perfil de dispositivo y el catálogo de archivos de trabajo. Studio usa la carpeta del archivo de proyecto para resolver las rutas relativas.
