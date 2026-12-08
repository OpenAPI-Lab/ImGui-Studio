# Código de las pruebas y los fixtures

[English](TESTS.md)

Cada ejecutable, script o proyecto generado verifica un contrato distinto. Los casos de `tests/fixtures/` mantienen entradas representativas del formato y sus revisiones. Los proyectos de `examples/` se usan para verificar un recorrido desde la UI.

## Contrato de los archivos

| Archivo | Qué hace | Por qué existe y qué conservar |
| --- | --- | --- |
| [verify_wayland_chrome.cpp](../../tests/verify_wayland_chrome.cpp) | Verifica regiones de interacción, negociación de decoración y aislamiento en X11. | Las pruebas en vivo usan los servidores gráficos disponibles. |
| [verify_wayland_patch.cmake](../../tests/verify_wayland_patch.cmake) | Verifica la preparación, reutilización y rechazo de entradas modificadas. | Prepara árboles independientes y comprueba los hashes registrados. |
| [verify_core.cpp](../../tests/verify_core.cpp) | Ejercita tipos y rutas básicas del generador sin GUI. | Fija las reglas que debe conservar una compilación mínima. |
| [verify_persistence.cpp](../../tests/verify_persistence.cpp) | Abre fixtures, guarda diseños y compara los datos recuperados. | Comprueba compatibilidad y campos desconocidos al cambiar JSON. |
| [verify_isfs.cpp](../../tests/verify_isfs.cpp) | Verifica la lectura de ISFS con un archivo de referencia y casos inválidos. | Comprueba rangos, integridad, compatibilidad, recursos y referencias. |
| [verify_sessions.cpp](../../tests/verify_sessions.cpp) | Ejecuta escenarios de revisión, locks y recuperación con procesos auxiliares. | La concurrencia y el fin abrupto requieren procesos reales. |
| [verify_document_edit.cpp](../../tests/verify_document_edit.cpp) | Comprueba planes de movimiento, restricciones y resultados del árbol. | Aísla reglas del modelo de eventos gráficos. |
| [verify_canvas.cpp](../../tests/verify_canvas.cpp) | Alimenta eventos Dear ImGui y comprueba gestos de diseño, menús contextuales y Supr. | Verifica el destino, la protección al editar texto y que el borrado se pueda deshacer. |
| [verify_preview.cpp](../../tests/verify_preview.cpp) | Prueba render, entrada, geometría y recursos en preview. | Comprueba que un gesto temporal no modifique el modelo. |
| [verify_session_ui.cpp](../../tests/verify_session_ui.cpp) | Prueba recuperación y preferencias del editor con estado aislado. | Comprueba que los separadores, tamaños mínimos y paneles visibles se recuperen al abrir otro proyecto. |
| [studio_pointer_test.hpp](../../tests/studio_pointer_test.hpp) | Localiza el rectángulo real de un control y envía movimiento, pulsación y liberación del puntero. | Las pruebas confirman el control alcanzado y verifican posiciones, preferencias o estados dibujados. |
| [verify_codegen.cpp](../../tests/verify_codegen.cpp) | Produce fixtures de exportación y comprueba contenido y preservación. | El código generado sirve de entrada para las pruebas de compilación y runtime. |
| [studio_chrome_interactions.hpp](../../tests/studio_chrome_interactions.hpp) | Añade gestos y aserciones de ventana a casos emitidos. | Permite comprobar acciones más allá de compilar el código fuente. |
| [verify_status_widgets.cpp](../../tests/verify_status_widgets.cpp) | Verifica estado y empaquetado del helper de los widgets de estado. | El helper aparece solo en diseños que lo usan. |
| [verify_extensions.cpp](../../tests/verify_extensions.cpp) | Comprueba instalación, biblioteca y resultados de exportar extensiones. | Asegura que contenido alterado no active una extensión. |
| [verify_process.cpp](../../tests/verify_process.cpp) | Prueba argumentos, salida, EOF y cancelación de procesos. | Los casos cruzan el límite del proceso y cubren reglas de cada host. |
| [verify_build.cpp](../../tests/verify_build.cpp) | Conduce builds y arranques con el controlador real. | Prueba que el resultado corresponde al diseño y que el fallo se puede diagnosticar. |
| [verify_build_profiles.cpp](../../tests/verify_build_profiles.cpp) | Comprueba perfiles persistentes, revisiones y adjuntos al proyecto. | Permite cambiar configuración sin perder formatos o datos de otras sesiones. |
| [verify_build_diagnostics.cpp](../../tests/verify_build_diagnostics.cpp) | Prueba formatos de compilador, fragmentos y selección por rangos. | Un cambio de parser debe conservar texto y asociación dentro de los límites. |
| [verify_assistant.cpp](../../tests/verify_assistant.cpp) | Comprueba contratos de petición y validez de propuestas. | El código puede verificarse con entradas locales sin proveedores reales. |
| [verify_assistant_http.py](../../tests/verify_assistant_http.py) | Sirve respuestas locales para formatos de red del asistente. | El test verifica lo enviado y la interpretación sin credenciales reales. |
| [verify_python_export.py](../../tests/verify_python_export.py) | Ejercita artefactos Python con las herramientas configuradas. | Comprueba la salida en su intérprete y binding. |
| [verify_android_export.cmake](../../tests/verify_android_export.cmake) | Genera un proyecto desde el pack Android y revisa sus archivos. | Comprueba el ensamblado independientemente de instalar el APK. |
| [verify_apple_export.cmake](../../tests/verify_apple_export.cmake) | Genera macOS/iOS y puede compilar ambos con Xcode. | Separa validación de archivo de validación con SDK. |
| [verify_c_export.cmake](../../tests/verify_c_export.cmake) | Configura, compila y ejecuta casos C11 con cimgui. | Verifica que el puente C++ permita un host e interfaz C. |
| [verify_csharp_export.cmake](../../tests/verify_csharp_export.cmake) | Compila proyectos .NET y usa el modo de prueba emitido. | El runtime verifica código y estado que el generador por sí solo no puede ejecutar. |
| [verify_java_export.cmake](../../tests/verify_java_export.cmake) | Compila y arranca Java con JDK y bindings configurados. | Comprueba recursos, ejecución y compatibilidad real del destino. |
| [verify_rust_export.cmake](../../tests/verify_rust_export.cmake) | Compila proyectos Cargo y ejecuta su prueba de arranque. | Verifica el código Rust y los puentes nativos que el proyecto necesita. |
| [verify_vulkan_export.cmake](../../tests/verify_vulkan_export.cmake) | Construye y ejecuta el fixture de Vulkan. | Comprueba configuración, presentación e imágenes con un backend real. |

## Cómo elegir una prueba

Empieza con el caso más próximo a la edición. Un cambio en JSON necesita un fixture anterior y uno rechazado. Un cambio de render requiere un contexto Dear ImGui y, si afecta código emitido, una ejecución del destino. Un cambio de instalación requiere el archivo CPack real. Reproduce los comandos desde los CTest documentados y registra qué SDK se usó. [Guía de validación](../VALIDATION.es.md) · [Procedencia de fixtures](../../tests/fixtures/manifest.json)

