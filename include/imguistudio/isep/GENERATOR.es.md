# Protocolo ISEP v1 para generadores externos

[English](GENERATOR.md) · [ABI del SDK](SDK.es.md)

Una contribución firmada `language` usa descriptor v1 `studio.generator_process`, activación `external-tool`, prestación obligatoria `studio.generator.v1` y permisos obligatorios `tool.execute@profile` y `project.read@project`. La variante `tool/execution` coincide con el anfitrión y carece de selector de destino C++ de escritorio. `resources.program` o `resources["program.<variantId>"]` apunta a la entrada ejecutable de la variante. El objeto cerrado `options` tiene `protocol: 1`, `mode: "interpreted" | "compiled"` y `versionOutput`. La primera línea de `--version` debe coincidir exactamente con `versionOutput`.

| Operación | Argumentos y resultado |
|---|---|
| Generar | `--generate <request.json>`. La solicitud privada JCS contiene `protocol`, `mode` y `project`, una proyección del diseño de Studio con `name`, `style`, `canvas` y `nodes` recursivos. Cada campo sigue la representación del [serializador de proyectos de Studio](../project/studio_serialization.hpp). Excluye metadatos opacos, rutas del workspace y referencias a fuentes locales. Este perfil rechaza referencias a widgets ISEP. La respuesta JCS por stdout contiene `protocol: 1`, `entry`, `files` y, en modo compilado, `artifact`. Stdout se reserva para esa respuesta. |
| Exportar | Studio escribe los archivos en una carpeta nueva junto a la identidad del paquete y sus avisos. |
| Build | Studio escribe los archivos en un workspace nuevo. En modo compilado, el driver recibe `--build <entry> <artifact>` en esa carpeta y debe crear el artefacto declarado. En modo interpretado, `entry` queda listo para ejecutar. |
| Run | Tras revalidar confianza, selección y bytes generados, Studio invoca `--run <entry-o-artifact>` en la carpeta de Build. El código de salida cero indica éxito. |

Cada archivo lleva `name` y uno de `text` o `hex` en minúsculas. Los nombres son planos y tienen de 1 a 80 caracteres de `a-z0-9._-`. Se rechazan puntos iniciales o finales, nombres de dispositivo, duplicados y el prefijo reservado `isep-`. `entry` designa un archivo devuelto y `artifact` designa otro nombre válido. El perfil inicial admite 32 archivos y 256 KiB decodificados en conjunto, solicitud de 1 MiB, respuesta de generación de 512 KiB, driver de 16 MiB y artefacto compilado de 16 MiB. Las demás salidas se acotan a 64 KiB. Cada invocación tiene un plazo de 30 s y admite cancelación. El perfil de Studio fija una contribución exacta. Studio mantiene referencias verificadas durante la operación y comprueba revocaciones registradas.

Las ampliaciones futuras deben preservar la negociación de versión y las garantías de compatibilidad de v1. Se rechazan versiones desconocidas y prestaciones obligatorias no soportadas. Los módulos nativos y los procesos externos se ejecutan con los privilegios del usuario. Los límites de interfaz, los argumentos estructurados y los directorios privados no constituyen un sandbox general de seguridad. [Driver de prueba independiente](../../../tests/isep_generator.cpp)
