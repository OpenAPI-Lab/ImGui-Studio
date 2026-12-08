# Native ImGui Studio Setup for Linux and macOS

[Español](README.es.md)

This installer copies a prepared editor package into a new folder for the current user. It preserves any existing installation and uses a temporary directory on the destination filesystem to remove incomplete copies on cancellation. Linux users can still install the separate DEB through their distribution's package manager.

## Run on Linux

Extract the entire native Setup archive and run `./ImGui\ Studio\ Setup` from the extracted folder. Keep `SetupAssets` and `Payload` beside the executable. The target system needs SDL2 2.0.18 or later and a graphical session. On Ubuntu, the SDL2 runtime package is `libsdl2-2.0-0`. If the compositor cannot provide a software framebuffer through SDL2 Wayland, the installer can use its X11 compatibility display. The Setup program renders on the CPU. The installed Studio editor has its own Vulkan requirements.

## Build a native Setup package

Build and stage the editor first using the [desktop build guide](../../../docs/BUILD_AND_TEST.md#desktop-editor). On Linux, pass the root of that staged install tree to `STUDIO_SETUP_PAYLOAD`. On macOS, pass the staged `ImGui Studio.app`.

```sh
cmake -S packaging/setup/portable -B build/native-setup -DCMAKE_BUILD_TYPE=Release \
  -DSTUDIO_SETUP_PAYLOAD="/path/to/staged/editor"
cmake --build build/native-setup --config Release
cpack --config build/native-setup/CPackConfig.cmake -C Release
```

The Linux build uses an SDL2 development package. The macOS build uses an SDL2 SDK that exports `SDL2::SDL2-static`. For macOS packaging, set `STUDIO_SETUP_SDL_NOTICE_FILE` to the reviewed notice for that exact SDL2 SDK. CPack makes a Linux TGZ or a macOS DMG. Validate signing, notarization, launch and install on macOS before distributing a DMG. Windows continues to use the [NSIS package](../../../docs/code/DISTRIBUTION.md).
