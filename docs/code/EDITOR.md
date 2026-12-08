# Startup, editor UI, and canvas

[Español](EDITOR.es.md)

The host owns GLFW and the ImGui context. `StudioApp` coordinates the document and uses renderer observations for geometry. Canvas interactions produce edit proposals that are validated before entering undo history.

## File contracts

| File | What it does | Why it exists and what to preserve |
| --- | --- | --- |
| [studio_wayland_chrome.hpp](../../src/app/studio_wayland_chrome.hpp) | Negotiates Wayland decorations and classifies window hit regions. | Delegates gestures to GLFW and keeps native controls when the compositor requires them. |
| [studio_editor_appearance.hpp](../../src/editor/studio_editor_appearance.hpp) | Defines and applies editor palettes and persists the selection. | The editor stores these preferences in `appearance.json`; project render styles remain independent. |
| [studio_design.hpp](../../src/editor/studio_design.hpp) | Shared metrics, type roles, icon strokes and logo fitting. | Used by the editor shell. |
| [studio_glyphs.inc](../../src/editor/studio_glyphs.inc) | Maps semantic editor roles to Tabler Outline glyphs. | Regenerate the local subset when changing the mapping. |
| [studio_editor_layout.hpp](../../src/editor/studio_editor_layout.hpp) | Reads and writes panel sizes and visibility in `layout.json`. | Fall back for missing or invalid fields and replace the settings file atomically. |
| [studio_project_file_picker.hpp](../../src/editor/studio_project_file_picker.hpp) | Finds the initial home folder for a chooser. | Studio UI |
| [studio_native_file.hpp](../../src/app/studio_native_file.hpp) | Shared open, save and directory requests and the separate cancellation and unavailable outcomes. | Studio UI |
| [studio_native_file.cpp](../../src/app/studio_native_file.cpp) | Windows common item dialogs with UTF-16 paths and filesystem selection. | Studio UI |
| [studio_native_file_linux.cpp](../../src/app/studio_native_file_linux.cpp) | Linux XDG Desktop Portal FileChooser and fallback to an available desktop chooser. | Studio UI |
| [studio_native_file.mm](../../src/app/studio_native_file.mm) | AppKit open, save and directory panels on macOS. | Studio UI |
| [studio_workspace_files.hpp](../../src/editor/studio_workspace_files.hpp) | Resolves and lists files within the saved project folder. | Apply the folder adoption choice and keep links outside the file tree. |
| [main.cpp](../../src/app/main.cpp) | Initializes the window, Vulkan, ImGui, fonts, and frame loop. Implements startup and glyph smoke modes. | Creates and destroys resources in order. Smoke mode presents three frames with persistence disabled. |
| [studio_vulkan.hpp](../../src/app/studio_vulkan.hpp) | Owns the renderer lifetime, begins and presents frames, and accepts or retires image textures. | Keep the ImGui context and GLFW window alive until the renderer has been destroyed. |
| [studio_vulkan.cpp](../../src/app/studio_vulkan.cpp) | Loads Vulkan through GLFW, selects a presenting device and owns the swapchain, frame fences, texture descriptors and staging buffers. | Reuse a frame slot after its fence, and reuse present semaphores by swapchain image. Retire textures after submissions using them complete. |
| [studio_window_chrome.hpp](../../src/app/studio_window_chrome.hpp) | Native frame integration and window commands. | Processes Win32 hit regions and dispatches platform adapter operations. |
| [studio_cocoa_chrome.mm](../../src/app/studio_cocoa_chrome.mm) | AppKit title bar. | Reserves space for standard window buttons and passes dragging to NSWindow. |
| [studio_cocoa_documents.mm](../../src/app/studio_cocoa_documents.mm) | Receives Finder's open-document events. | Queues the path and wakes Studio so it can handle unsaved changes first. |
| [studio_x11_chrome.hpp](../../src/app/studio_x11_chrome.hpp) | X11 window gestures. | Checks _NET_SUPPORTED before delegating movement and resizing to the window manager. |
| [studio_fonts.hpp](../../src/app/studio_fonts.hpp) | `loadStudioFonts` finds fonts and builds the interface atlas. | Coverage depends on available files. Test atlas range or lookup changes against all six catalogs. |
| [studio_ui.hpp](../../src/editor/studio_ui.hpp) | Declares `StudioApp`, selection, project state, dialogs, and history. | Owns state that spans frames. Keep services and document state with their appropriate owner. |
| [studio_ui.cpp](../../src/editor/studio_ui.cpp) | `commitChange`, `undo`, and `redo` coordinate design and session effects. Implements panels and actions. | Centralized commits keep history, exports, and builds in sync with the document. |
| [studio_secondary.cpp](../../src/editor/studio_secondary.cpp) | Secondary windows, Settings draft, notifications, and local credits and licenses. | Holds unconfirmed changes in memory and applies preferences with their existing services. |
| [studio_secondary.hpp](../../src/editor/studio_secondary.hpp) | Shared secondary surfaces, headings, and actions. | Uses Studio palette roles and Tabler glyphs across themes. |
| [studio_canvas.hpp](../../src/editor/studio_canvas.hpp) | Declares `NativeCanvas` and `CanvasUpdate` for gestures. | Proposals communicate a selection or edit to the editor without the gesture owning the project file. |
| [studio_canvas.cpp](../../src/editor/studio_canvas.cpp) | `hitTest` and `process` use visible geometry to resolve drags, resizing, and drop destinations. | An in-progress gesture previews the destination. Commit updates the document in one undo step. |
| [studio_preview.hpp](../../src/editor/studio_preview.hpp) | Defines `PreviewItem`, `PreviewReport`, window state, and `NativePreview`. | Keeps observed geometry, limitations, and transient values separate from design properties. |
| [studio_preview.cpp](../../src/editor/studio_preview.cpp) | Renders controls and inspector properties, records geometry, and restores customized style. | Preview can change transient values. Local styling and design constraints keep the rest of the editor isolated. |

## Trace an edit

Open the [canvas example](../../examples/barra-y-lienzo-libre.json) and drag a child. The renderer publishes `PreviewItem`, the canvas resolves the target, and `StudioApp` commits the resulting project. **Esc** cancels before commit. Trace these steps separately to locate a hit-test, validation, or persistence regression.

**Delete** removes the design selection when the canvas, hierarchy, or inspector has focus and no control or dialog is active. A right-click uses `NativeCanvas::hitTest` to select the widget under the pointer. **Properties** focuses the inspector. **Delete** uses `StudioApp::deleteWidgets`, which preserves the library designer's internal containers and commits the removal as one undoable edit.

The layout belongs to `StudioApp`. Available space limits displayed dimensions. Studio keeps the preferred sizes when the window shrinks and uses them again when there is room. Drag the edge between panels to update the sizes and save them on release. The vertical resize strip draws a fine center line. Horizontal gaps expose the guides on the workspace backdrop. The optional placements object in layout.json stores each panel's floating bounds and folded state. Missing placements use the default docked layout. Only the Designer adds a window shadow when the design has none, and its title grips and selection outlines appear on hover. **Canvas only** keeps the panel selections for when the mode ends. Layout edits leave the project and its undo history intact. `SessionRecoveryUiTest` exercises the dividers and restores the layout in a different project.

## Project setup and workspace IO

`renderNewProject` gathers the destination and design options. `createProjectFromSetup` writes a validated JSON using atomic no-replacement mode and opens it through the regular project loader. `studio_workspace_files.hpp` resolves file paths within the saved project directory, skips links and Studio history directories, and applies the workspace metadata when listing files. The IDE compares a file with the loaded bytes before saving.

The optional desktop C++ preview hook is emitted by `generateCppBundle`. The generated host includes `studio_custom_ui.hpp` and calls `RenderStudioCustomUI()` after rendering the design. The preview action compiles that bundle in Studio's build directory and launches it in a separate process when the build succeeds.

## IDE and Marketplace

`renderDesigner` lays out the canvas and design panels. The IDE calls the desktop bundle exporters and uses their sorted file map to display the selected file. The cached bundle is regenerated after changes to the project, output language, or C++ renderer. File selection changes the IDE view, and **Export** uses the existing destination dialogs.

`renderWidgetStore` opens from **Settings** on the start screen or in a project. It uses the same extension state as the palette. **My library** handles reusable local widget definitions.

The explorer uses `workspaceFiles` for rows. It forms folder segments from their relative paths and keeps the exporter map in a separate group. `openWorkspaceFile` revalidates each path and loads a bounded text buffer. Refresh can reload a clean buffer. While dirty, the current buffer blocks file switches and closing its tab. `saveWorkspaceFile` checks the original bytes before atomically saving. The read-only code view draws a fixed line gutter with syntax colors. Editable files keep Dear ImGui's native text input, keyboard and clipboard behavior and draw a line gutter from that input's actual scroll position.

## Start screen

The [internal logo](../../assets/ImGui_Studio_Logo_Transparent.png) keeps its aspect ratio in the editor. Desktop packages use platform sizes derived from the [original app icon](../../assets/ImGui_Studio_App_Icon.png).

`renderWelcome` displays projects and news side by side and stacks them when there is less space. CMake embeds the [welcome illustration](../../assets/welcome.jpg) in the executable. `NativeImageCache` decodes it and reuses the Vulkan texture. The announcement is local and links to GitHub. When replacing it, update `kWelcomeNewsId` and the translated card text. `welcome_news.json` stores the dismissed identifier.

`renderWelcomeToolbar` places the controls beside the heading. **Settings** opens the independent native preferences window directly. Language, theme and editor layout use that window. **Updates** opens the release panel. The start screen also offers project presets and shortcuts for the store, documentation and version information.

## Project file picker

`requestProjectPicker` prepares **Open** or **Save As**. It starts in the current project's folder when available. Opening from the start screen uses the most recent project's folder if known. The first save of a recovered copy can use the original folder. The home directory is the fallback.

`renderProjectFilePicker` calls `GetOpenFileNameW` or `GetSaveFileNameW` when a Windows window is active. The built-in picker uses `ProjectFileBrowser` to list a folder and appends `.json` when saving a filename without an extension. Open passes the path to `openProject`, which loads and validates the file before replacing the design. Save passes the path to `saveProjectTo`, which keeps the external-change check when saving over the current file. An invalid result leaves the selection open and displays its error. Cancellation leaves the current project intact.

## Appearance preferences

`EditorAppearance` stores the palette identifier in `appearance.json` in the [state directory](../PROJECT_FORMAT.md#state-directory). An invalid preference falls back to its default. `applyEditorAppearance` configures application surfaces and the viewport takes its background from the palette. While drawing the project, the canvas saves and restores that style so design properties apply in their own scope.

## Preview workspace

`StudioApp::renderPreviewWorkspace()` reserves the shared work area for `##PreviewCanvas`. Its scroll extent comes from the project's canvas dimensions. `renderCenterCanvas()` computes the project origin from the visible rectangle and native scroll offset so windows use 1:1 coordinates. The same clip constrains rendering and input inside the preview. Editor panels retain their layout for the next visit to Designer.

`resetPreview()` copies the current design in memory and clears the runtime widget and window state held by `NativePreview`. The toolbar also exposes the existing combined preview when the project has `studio_custom_ui.hpp`. This action starts a native build so generated and custom code can run in a separate window. The embedded preview remains usable throughout.

## Verification

Use `NativeCanvasEditingTest`, `NativeWidgetPreviewTest`, `NativeImagePreviewTest`, and `SessionRecoveryUiTest`. The UI test covers the built-in picker, filenames with accents, rejected JSON, cancellation, and appearance persistence. To check the system picker, open and save from a normal window on Windows. For geometry changes, repeat a manual check with clipping, zoom, and overlapping windows. [Canvas](../CANVAS.md)


## Code and file icons

| File | Responsibility |
| --- | --- |
| [studio_code.hpp](../../src/editor/studio_code.hpp) | UTF-8 document snapshots, highlight roles and spans. |
| [studio_code.cpp](../../src/editor/studio_code.cpp) | Updates the document tree on a worker. Drops old revisions and queries the visible range. |
| [studio_semantic.hpp](../../src/editor/studio_semantic.hpp) | Interface for local symbol analysis and position conversion. |
| [studio_semantic.cpp](../../src/editor/studio_semantic.cpp) | LSP over stdio for explicitly trusted workspaces. Publishes tokens for the current revision. |
| [studio_file_kind.hpp](../../src/editor/studio_file_kind.hpp) | Maps extensions and filenames to languages and icons shared by rows and tabs. |
| [StudioSyntax.cmake](../../cmake/StudioSyntax.cmake) | Pins and verifies seven MIT source archives. Compiles only the editor runtime and parsers. |
| [studio_syntax_queries.hpp.in](../../packaging/studio_syntax_queries.hpp.in) | Embeds highlight queries from verified sources. |
| [verify_code.cpp](../../tests/verify_code.cpp) | Coverage for grammars, edit invalidation, and Unicode offsets. |

The editable code view applies color to the glyph quads produced by Dear ImGui's multiline text input. The color pass follows the font renderer's layout, including the zero width of carriage returns. The workspace buffer retains its original line-ending bytes for copying and saving.
