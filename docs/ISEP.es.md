# ISEP 1.0

[English](ISEP.md)

ImGui Studio Extension Package (ISEP) es el formato `.isep` para instalar contenido reutilizable desde Marketplace. Este árbol de fuentes ofrece una implementación que se activa al compilar. La versión del formato es independiente de la versión de Studio. La aceptación por plataforma y rendimiento sigue abierta.

## Instalar y usar un paquete

1. En un build con ISEP, abre **Marketplace** y despliega **ISEP**. Introduce la ruta local del archivo `.isep` y elige **Revisar paquete local**.
2. Revisa el editor del paquete, la licencia, la firma, las dependencias, las variantes seleccionadas y los permisos que solicita. Aprueba la instalación después de confirmar el origen y el editor.
3. Usa la contribución instalada en la función correspondiente de Studio. Para un widget, abre el **Diseñador**, añádelo desde **Widgets**, edita sus propiedades en el **Inspector** y pruébalo en **Vista previa**. Activa los widgets nativos para el proyecto y la sesión actuales cuando Studio lo solicite.
4. Guarda el proyecto como `.isfs` para conservar las referencias a los paquetes. Exporta a C++ cuando la contribución ofrezca un adaptador. Marketplace permite actualizar, volver a la versión anterior y desinstalar. Las referencias en uso pueden aplazar estas operaciones.

Marketplace resuelve dependencias y variantes antes de iniciar la transacción. Cuando una actualización de un widget nativo admite dos generaciones simultáneas de forma segura, Studio puede cambiar de versión sin reiniciar y conservar el estado del proyecto. La compatibilidad, las referencias en uso y la confianza pueden aplazar o bloquear el cambio.

Los paquetes admiten widgets, extensiones, fuentes, temas, iconos, plantillas, espacios de trabajo, backends, lenguajes, SDK, destinos, herramientas y cadenas de herramientas. Comprueba el rol y el adaptador de cada contribución. El uso y la exportación dependen del destino seleccionado y del consumidor disponible. Los límites de archivo son 1 GiB (ligero), 4 GiB (general) y 16 GiB (desarrollo). También se aplican presupuestos por rol, extracción e instalación.

## Compilar y preparar paquetes

Usa las [herramientas de compilación de Studio](BUILD_AND_TEST.es.md), CMake 3.18 o posterior y las cabeceras y la biblioteca correspondientes a libsodium 1.0.22. Guarda los archivos exactos `zstd-1.6.0.tar.gz` y `double-conversion-3.4.0.tar.gz` en un directorio local e indícalo en `ISEP_ARCHIVES`. [CMake registra sus huellas SHA-256](../cmake/StudioIsep.cmake). PicoSHA2 y nlohmann/json 3.11.3 ya están en el árbol de fuentes. El lector sin conexión funciona independientemente de TUF y del editor.

```sh
cmake -S . -B build/isep -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_ISEP=ON -DISEP_ARCHIVES=/ruta/a/archivos-verificados
cmake --build build/isep --target imgui_studio extension_compiler
```

Configura `ISEP_SODIUM_INCLUDE` e `ISEP_SODIUM_LIBRARY` si CMake no encuentra la instalación auditada de libsodium. Para compilar sin interfaz, configura `BUILD_STUDIO_GUI=OFF` y compila `extension_compiler` con las pruebas ISEP disponibles. Para descargar desde catálogos, habilita libcurl en Studio y configura el [auxiliar TUF de ensayo](../tools/isep-catalog/README.md) con una raíz de ensayo aprobada explícitamente.

La [guía de autoría ISEP](ISEP-AUTHORING.es.md) explica cómo crear extensiones en el editor y desde el menú de consola.

Extension Compiler recibe una receta JSON con el manifiesto, los archivos y la revisión de redistribución. Incluye los textos completos de las licencias aplicables y los avisos de terceros. Valida la receta, ensambla el paquete y verifica el resultado antes de compartirlo. `--sign-stdin` lee la semilla de firma desde la entrada estándar. Conserva el material de firma en un almacén privado aprobado fuera del repositorio y sus registros.

```sh
extension_compiler validate recipe.json
extension_compiler assemble recipe.json example.isep
extension_compiler verify-all example.isep
```

Consulta el [ejemplo de autoría](../tests/verify_extension_compiler.py), el [SDK nativo y la interfaz de acciones ABI 1.2](../include/imguistudio/isep/SDK.es.md) y el [protocolo v1 de generadores externos](../include/imguistudio/isep/GENERATOR.es.md).

## Confianza y estado de validación

Verificar la firma autentica los bytes del paquete. La confianza y el permiso de ejecución requieren aprobación explícita. Los módulos nativos y los procesos externos se ejecutan con los privilegios del usuario. Sus interfaces no constituyen un sandbox general de seguridad. El auxiliar de catálogo admite raíces de ensayo y restricciones autenticadas. Las raíces de catálogo de producción requieren aprobación independiente.

| Entorno | Evidencia |
| --- | --- |
| Windows x86-64, UCRT64 | Se verificaron Marketplace y widgets con interfaz gráfica, ISFS, salida C++ independiente, actualización autenticada desde catálogo y revocación. Los generadores externos funcionaron en espacios de trabajo largos con nombres cortos utilizables. |
| Ubuntu WSL x86-64 | Se verificaron autoría por consola, lector, almacén, módulos nativos ELF e integración de catálogo en pruebas sin interfaz. Sigue pendiente el recorrido gráfico de ISEP. |
| macOS, ARM64 físico, Android | Pendiente la validación de ejecución e interfaz de ISEP. |

Queda por validar UNC y los volúmenes Windows sin nombres cortos utilizables. Siguen pendientes la aceptación integral de los tamaños máximos, la recuperación duradera ante cortes eléctricos y los presupuestos de rendimiento.
