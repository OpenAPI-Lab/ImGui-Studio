# Instalador nativo de ImGui Studio para Linux y macOS

[English](README.md)

El asistente copia un paquete preparado del editor a una carpeta nueva para el usuario actual. Conserva las instalaciones existentes y usa una carpeta temporal en el sistema de archivos de destino para retirar las copias incompletas si se cancela. En Linux también se puede instalar el DEB separado con el gestor de paquetes.

## Ejecutar en Linux

Extrae el archivo completo del instalador y ejecuta `./ImGui\ Studio\ Setup` desde la carpeta extraída. Conserva `SetupAssets` y `Payload` junto al ejecutable. El sistema necesita SDL2 2.0.18 o posterior y una sesión gráfica. En Ubuntu, el paquete de ejecución de SDL2 es `libsdl2-2.0-0`. Si el compositor no ofrece un framebuffer por software mediante SDL2 Wayland, el asistente puede usar su pantalla de compatibilidad X11. El instalador dibuja con la CPU. El editor instalado conserva sus propios requisitos de Vulkan.

## Compilar un instalador nativo

Compila y prepara primero el editor con la [guía de compilación de escritorio](../../../docs/BUILD_AND_TEST.es.md#editor-de-escritorio). En Linux, pasa a `STUDIO_SETUP_PAYLOAD` la raíz del árbol de instalación preparado. En macOS, pasa el `ImGui Studio.app` preparado.

```sh
cmake -S packaging/setup/portable -B build/native-setup -DCMAKE_BUILD_TYPE=Release \
  -DSTUDIO_SETUP_PAYLOAD="/ruta/al/editor/preparado"
cmake --build build/native-setup --config Release
cpack --config build/native-setup/CPackConfig.cmake -C Release
```

Linux usa un paquete de desarrollo de SDL2. macOS usa un SDK de SDL2 que exporte `SDL2::SDL2-static`. Para empaquetar en macOS, define `STUDIO_SETUP_SDL_NOTICE_FILE` con el aviso revisado del SDK exacto que se utilice. CPack crea un TGZ en Linux o un DMG en macOS. Verifica firma, notarización, arranque e instalación en macOS antes de distribuir un DMG. Windows sigue usando el [paquete NSIS](../../../docs/code/DISTRIBUTION.es.md).
