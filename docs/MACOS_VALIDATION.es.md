# Ayuda a validar ImGui Studio en macOS

[English](MACOS_VALIDATION.md)

La ruta Vulkan de ImGui Studio para macOS necesita validación en equipos físicos. Buscamos resultados tanto de Macs con Apple silicon como con Intel. Puedes contribuir con un resultado de prueba o un informe reproducible sin escribir código.

## Compila y ejecuta

1. Sigue la [guía de compilación de escritorio](BUILD_AND_TEST.es.md) en tu Mac. Anota el commit con `git rev-parse --short HEAD`. Usa un cargador Vulkan con MoltenVK según la [configuración del renderizador](BUILD_AND_TEST.es.md).
2. Desde la raíz del repositorio, ejecuta estos comandos en una terminal. El perfil temporal mantiene la prueba separada de tus ajustes habituales de Studio.

   ```sh
   export IMGUI_STUDIO_STATE_DIR="$(mktemp -d "${TMPDIR:-/tmp}/imgui-studio-test.XXXXXX")"
   studio='build/editor/bin/ImGui Studio.app/Contents/MacOS/ImGui Studio'
   "$studio" --smoke-test
   "$studio" --font-smoke-test
   "$studio"
   ```

3. Abre una copia de `examples/estado-y-progreso.json`. Comprueba que el lienzo, los textos y los iconos se dibujen con claridad y que el indicador siga girando en Vista previa. Cambia entre Diseñador, IDE y Vista previa. Minimiza y restaura la app, cambia su tamaño, déjala en reposo un momento y comprueba que vuelva a responder. Si tienes pantallas con escalas distintas, traslada la ventana entre ellas y registra qué sucede con la nitidez, la distribución y la entrada.
4. Si compruebas un DMG compilado desde el mismo commit, repite el arranque desde la aplicación empaquetada y verifica que las licencias de terceros se puedan consultar sin conexión. Registra el resultado de la firma y de Gatekeeper cuando corresponda.
5. Guarda un proyecto `.isfs` con un nombre que contenga espacios y un acento, como `Prueba de café.isfs`. Cierra Studio y abre el archivo en Finder mediante **Abrir con → ImGui Studio**. Comprueba que se cargue. Con Studio abierto, haz un cambio sin guardar e intenta abrir otro archivo `.isfs` desde Finder. Comprueba que **Cancelar** conserva el diseño activo y que al repetir la prueba con **Descartar** se abre el archivo solicitado.

## Reporta el resultado

Abre un issue en GitHub con el commit, la versión de macOS, si tu Mac usa Apple silicon o Intel, la versión de MoltenVK si la conoces y si probaste una compilación local o un DMG. Enumera qué pasó, qué falló y qué quedó sin probar. Si encuentras un fallo, incluye los pasos exactos, lo que viste y la salida relevante de la terminal. Retira rutas personales y datos privados del proyecto de los archivos o capturas que adjuntes.
