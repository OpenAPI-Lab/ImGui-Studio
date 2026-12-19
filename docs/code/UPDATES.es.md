# Actualizaciones del editor

[English](UPDATES.md)

| Archivo | Qué hace | Qué debe preservar un cambio |
| --- | --- | --- |
| [studio_updates.hpp](../../src/services/studio_updates.hpp) | Define las preferencias, los metadatos y los estados del panel. | Mantener un trabajo de red a la vez y permitir cancelarlo. |
| [studio_updates.cpp](../../src/services/studio_updates.cpp) | Selecciona la versión, verifica los bytes y guarda la descarga. | Exigir una versión posterior y un EXE con nombre, arquitectura, tamaño y SHA-256 correctos. |
| [studio_update_panel.cpp](../../src/editor/studio_update_panel.cpp) | Muestra los ajustes, el resultado, las notas y las acciones. | La descarga requiere un clic. El usuario abre el instalador desde el Explorador. |
| [studio_upgrade.nsh](../../packaging/studio_upgrade.nsh) | Detecta el EXE ya instalado, compara su versión y conserva su carpeta. | Mantener el flujo de CPack para instalaciones nuevas y detener degradaciones o archivos en uso. |
| [verify_updates.cpp](../../tests/verify_updates.cpp) | Prueba canales, orden numérico, etiquetas y selección del instalador. | Incluir casos de rechazo al cambiar el formato de versiones o archivos. |

## Consulta

`StudioApp` carga `updates.json` desde su carpeta de estado. La búsqueda al iniciar y la inclusión de preliminares están desactivadas inicialmente. Si una consulta de inicio encuentra una versión, Studio abre el panel. `StudioUpdates::poll` recibe el resultado en el hilo gráfico y el cierre pide cancelar el trabajo pendiente.

El servicio lee hasta 30 publicaciones públicas y compara los tres números de las etiquetas `vX.Y.Z`. Ignora borradores, etiquetas antiguas sin números y versiones iguales o anteriores. Muestra las notas como texto. `STUDIO_UPDATE_NETWORK=OFF` desactiva las consultas. [API de GitHub Releases](https://docs.github.com/en/rest/releases/releases#list-releases)

## Descarga e instalación

En Windows, la descarga requiere que coincidan la versión y arquitectura del EXE y que GitHub publique su SHA-256. El transporte usa HTTPS y limita redirecciones y tamaño. Tras la verificación, el archivo se guarda en una carpeta única bajo `updates/` con la marca de zona de Internet. Linux y macOS enlazan a la publicación para elegir el paquete a mano.

El instalador consulta la entrada de registro que usan los instaladores publicados de Windows y lee la versión del EXE instalado. Ofrece actualizar una versión anterior o reinstalar la misma versión en la carpeta registrada. El instalador mantiene las preferencias y los proyectos en sus ubicaciones de usuario. CPack genera la lista de archivos y el desinstalador.

## Cómo contribuir

Ejecuta `StudioUpdatesTest` si modificas la selección de versiones. Para validar el instalador, parte de la versión anterior en un entorno aislado y comprueba una carpeta personalizada, una preferencia de usuario y el arranque posterior. La instalación automática queda pendiente de firma Authenticode, verificación de la identidad del firmante y validación del ciclo en Windows. [Guía de compilación](../BUILD_AND_TEST.es.md)


## ISEP y anuncios oficiales

| Archivo | Responsabilidad |
| --- | --- |
| [src/services/studio_news.cpp](../../src/services/studio_news.cpp) | Catálogo de anuncios y estado de lectura. |
| [src/services/studio_news.hpp](../../src/services/studio_news.hpp) | Catálogo de anuncios y estado de lectura. |
