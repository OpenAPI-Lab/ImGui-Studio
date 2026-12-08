# Help validate ImGui Studio on macOS

[Español](MACOS_VALIDATION.es.md)

ImGui Studio's macOS Vulkan path needs validation on real hardware. Reports from Apple silicon and Intel Macs are welcome. You can contribute a test result or a reproducible bug report without writing code.

## Build and run

1. Follow the [desktop build guide](BUILD_AND_TEST.md#desktop-editor) on your Mac. Record the commit you tested with `git rev-parse --short HEAD`. Use a Vulkan loader with MoltenVK as described in the [renderer setup](BUILD_AND_TEST.md#studio-renderer).
2. From the repository root, run these commands in a terminal. The temporary profile keeps the test separate from your normal Studio settings.

   ```sh
   export IMGUI_STUDIO_STATE_DIR="$(mktemp -d "${TMPDIR:-/tmp}/imgui-studio-test.XXXXXX")"
   studio='build/editor/bin/ImGui Studio.app/Contents/MacOS/ImGui Studio'
   "$studio" --smoke-test
   "$studio" --font-smoke-test
   "$studio"
   ```

3. Open a copy of `examples/estado-y-progreso.json`. Check that the canvas, text and icons draw clearly and that the spinner keeps moving in Preview. Switch between Designer, IDE, and Preview. Minimize and restore the app, resize it, leave it idle briefly, and confirm it responds again. If you have displays with different scaling, move the window between them and report what happens to sharpness, layout and input.
4. If you are validating a DMG built from the same commit, repeat the launch from the packaged app and check that the third-party licenses open offline. Record the package's signature and Gatekeeper result if applicable.
5. Save a project as `.isfs` using a name containing both spaces and an accent, such as `Café test.isfs`. Quit Studio and open that file in Finder with **Open With → ImGui Studio**. Confirm it loads. With Studio already running, make an unsaved change and request opening a different `.isfs` file from Finder. Confirm **Cancel** preserves the current design and a second attempt with **Discard** opens the requested file.

## Report your result

Open a GitHub issue with the commit, macOS version, Apple silicon or Intel, MoltenVK version if known, and whether you tested a source build or DMG. List what passed, failed, or could not be tested. For failures, include the exact steps, what you saw, and the relevant terminal output. Remove personal paths and private project data from any files or screenshots you attach.
