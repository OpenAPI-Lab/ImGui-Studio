# Build, test, and package

[Español](BUILD_AND_TEST.es.md)


## Desktop editor

Use CMake 3.16+, Ninja, and a C++20 toolchain that can also build the C dependencies. Run from the repository root:

```sh
cmake -S . -B build/editor -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_CORE_TEST=OFF
cmake --build build/editor --target imgui_studio
```

| Host | Tools and output |
| --- | --- |
| Windows | MSYS2 UCRT64 with GCC or a Visual Studio developer shell with MSVC. Output is `build/editor/bin/imgui_studio.exe`. |
| Ubuntu/Debian | `build-essential`, `cmake`, `ninja-build`, `pkg-config`, `libgl-dev`, `xorg-dev`, `libwayland-dev`, `wayland-protocols`, `libxkbcommon-dev`, `libdbus-1-dev`. Output is `build/editor/bin/imgui_studio`. |
| macOS | Clang and the macOS SDK from Xcode Command Line Tools, CMake, and Ninja. Configured output is `build/editor/bin/ImGui Studio.app`. Mac validation is pending. |

CMake fetches GLFW, Dear ImGui 1.93.1, and stb from hash-pinned archives. Generated C++ tests use Dear ImGui 1.91.5, the version pinned by the export templates. To reuse local sources, set `FETCHCONTENT_SOURCE_DIR_GLFW`, `FETCHCONTENT_SOURCE_DIR_IMGUI`, or `FETCHCONTENT_SOURCE_DIR_STB`. Local paths are user-supplied inputs. On Linux, install graphics development libraries for the enabled backends. WSL uses WSLg for the application window.

For the Linux file chooser, CMake detects the system libdbus through pkg-config. The desktop session provides the XDG FileChooser portal. If unavailable, Studio can use an installed KDialog or Zenity. These desktop tools are supplied by the operating system.

## Studio renderer

Studio uses Vulkan on every supported desktop platform. CMake finds the Vulkan development headers or fetches the hash-pinned Vulkan-Headers 1.3.275 archive. Set `STUDIO_VULKAN_INCLUDE_DIR` to a path containing `vulkan/vulkan.h` to supply your own headers. The executable loads the runtime through GLFW and requires a driver and a device that can present Vulkan 1.1. On Linux, install `libvulkan1` and a compatible Vulkan driver. The separate generated OpenGL tests still depend on OpenGL development files. Configure with `BUILD_CORE_TEST=OFF` to build the editor without those targets.

For macOS packaging, set `STUDIO_MACOS_VULKAN_RUNTIME` to a reviewed directory containing `libvulkan.1.dylib`, `libMoltenVK.dylib`, `MoltenVK_icd.json` and redistribution notices under `notices/`. The bundle stages just those runtime components and adjusts the ICD library path. Verify architecture, signing, notarization and launch on macOS before distributing the DMG.

## Options

| Option | Purpose |
| --- | --- |
| `BUILD_STUDIO_GUI` | Enables the executable and its graphics dependencies. |
| `BUILD_CORE_TEST` | Enables core tests and other tests supported by the build configuration. |
| `STUDIO_ASSISTANT_NETWORK`, `STUDIO_CATALOG_NETWORK` | Enable the respective connectivity features when libcurl 7.85+ is available. |
| `STUDIO_ASSISTANT_SECRET_SERVICE` | Enables Linux credential storage when libsecret and a session secret service are available. |
| `STUDIO_PACKAGING` | Enables install rules, CPack, and verifiers. Uses Python 3. |

## Choose tests

```sh
cmake -S . -B build/core -G Ninja -DBUILD_STUDIO_GUI=OFF
cmake --build build/core
ctest --test-dir build/core --output-on-failure
```

The core tests run without a display. For GUI builds, run `ctest --test-dir build/editor -N` to discover registered tests. Configure another directory with `BUILD_CORE_TEST=ON` if you started with the Release command. `--smoke-test` presents three frames and `--font-smoke-test` checks interface glyphs. Run `imgui_studio --settings-smoke-test` on a graphics session to exercise the native Settings window. It presents Settings, requests a resize and verifies that the framebuffer changes, then closes Settings and presents three frames in the editor. The test uses in-memory preferences.

| Area | Representative tests |
| --- | --- |
| Save, history, and tree edits | `ProjectPersistenceTest`, `SessionRecoveryTest`, `DocumentEditingTest`. |
| Standalone ISFS reading, writing, and migration | `IsfsReaderTest`, `IsfsWriterTest`, `IsfsMigrationTest`. |
| Canvas, images, and recovery UI | `NativeCanvasEditingTest`, `NativeImagePreviewTest`, `SessionRecoveryUiTest`. |
| Export | `CppExportGenerationTest`, `AndroidCppExportGenerationTest`, `AppleCppExportGenerationTest`. Optional runtime checks require their respective toolchains. |
| Services | `NativeExtensionCatalogTest`, `AssistantApiTest`, and `AssistantLoopbackTest` when enabled. |
| Packages | `WindowsZipPackageTest` or `LinuxDebPackageTest`, depending on host and tools. |

## Distribution

Configure a separate build with `-DSTUDIO_PACKAGING=ON`, build `imgui_studio`, and run `cpack --config build/package/CPackConfig.cmake -C Release` if you configured in `build/package`. The [desktop packaging reference](REFERENCE.md#desktop-packages) lists the generators, build dependencies, and artifact verification commands. To install a release, see [Install ImGui Studio](INSTALLATION.md).

### Wayland window integration on Linux

The editor applies the versioned [GLFW 3.4 patch](../third_party/glfw-wayland/) automatically when building with Wayland. Git is required for the initial patch application. CMake verifies the archive, the patch and the modified files with SHA-256 and reuses the verified tree inside the build directory. For a local tarball, set `-DSTUDIO_GLFW_ARCHIVE=/path/to/glfw-3.4.tar.gz`. A Linux build with `-DGLFW_BUILD_WAYLAND=OFF` or `-DSTUDIO_WAYLAND_CHROME=OFF` uses the regular GLFW dependency. `FETCHCONTENT_SOURCE_DIR_GLFW` applies to that regular dependency.

The editor requests client-side decorations through xdg-shell. When the compositor requires server-side decoration, its controls remain available. The welcome screen uses GLFW's normal xdg-shell decorations. The patch keeps pointer serials in the GLFW event handler and delegates moving and resizing to the compositor.

With `BUILD_CORE_TEST=ON`, run `ctest --test-dir build/editor -R 'WaylandPatchIntegrity|WaylandChromeGeometry' --output-on-failure`. To exercise decoration negotiation against an actual display, configure `STUDIO_TEST_WAYLAND_LIVE=ON`, build `verify_wayland_chrome`, and run `ctest --test-dir build/editor -R 'WaylandChromeLive|WaylandBridgeX11Isolation' --output-on-failure` in a session with the corresponding display servers. [Patch license](../third_party/glfw-wayland/LICENSE.md)

To update the bridge, pin the new upstream archive and assign a new patch revision. Record the new patch and changed-file hashes in [the manifest](../third_party/glfw-wayland/manifest.cmake), then run the integrity and native checks. When GLFW exposes equivalent APIs, the editor adapter can switch to them and CMake can return to the ordinary dependency path.
