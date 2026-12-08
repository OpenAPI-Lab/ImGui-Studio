# First project and editor workflow

[Español](WORKFLOW.es.md)


1. Open the editor and select **New project**. To explore a saved design, open the [title bar and free canvas example](../examples/barra-y-lienzo-libre.json).
2. Insert a window and controls from **Widgets**. Use **Hierarchy** to choose their container and reorganize the tree.
3. Select a node and change its properties in the **Inspector**. Available options depend on the type. Windows expose their title, menu, title controls, and appearance.
4. In Design mode, select a widget and press **Delete** to remove it. You can also right-click a widget on the canvas or in **Hierarchy** to open **Properties**, **Duplicate**, or **Delete**. Use **Undo** to restore it.
5. Use **Preview** to try clicks and values. The editor stores design values and keeps transient preview interactions separate.
6. Save the project as `.isfs`. In **IDE**, select a language, inspect the generated files, and export to a new directory. Open the generated README for build instructions.
7. To build during design, open **Run / Build**, choose the destination, and configure its tools. Build and run the startup check. Rebuild after changing the design.

**Project location.** Use **Browse** in New Project to select a folder or enter its full path. Check the displayed project filename before creating it. If that file already exists, choose a different name or location, or confirm replacing that specific file. Open Project and Save As use the platform chooser when available.

## Set up a project

Choose **New project**, name it, and select a folder. The Desktop, Phone, and Vehicle presets set the initial pixel dimensions. Edit either dimension for a custom canvas. You can start with an empty design or add an initial window. Its title bar and close button are optional. The device presets set the layout size. Pick your platform separately when exporting.

If the folder has contents, choose whether to list its existing files in the IDE. Studio creates an `.isfs` design in the selected folder. If a file already exists at that path, choose another name or confirm the replacement. **Save** then uses that path. **Save As** in a different folder saves a copy of the design. Workspace files remain in their original folder.

To open an `.isfs` file from your file manager, select ImGui Studio under **Open with** after installing the Windows setup or Linux DEB package. You can also open it from a terminal with `imgui_studio --open "Example project.isfs"`, using the executable path if it is outside your PATH. Use **Open Project** inside Studio to open an older JSON design.

## Preferences and secondary windows

Choose **Settings** on Welcome or use the editor’s gear. Move or resize the Settings window while you continue working in the editor. Preview palette changes in **Appearance**. **Apply** saves changes, **OK** saves and closes, and **Cancel** returns to the last applied palette. **Restore defaults** prepares the initial values for review.

On Welcome, the bell opens session notifications. **Community** collects project resources. **About Studio** shows version information, contributors, and licenses. Installed distributions offer offline access to their license texts.

## Workspace files and custom preview

In **IDE**, expand the project folder to browse the adopted or explicitly tracked files and their subfolders. Hover over a row or the document tab to see its origin. **Refresh files** rescans the folder and reloads the active workspace file after saving or discarding local edits. Use the explorer's copy button to copy the selected relative path. The close button hides the explorer. The folder button beside the document brings it back. On a narrow window, the folder button switches to the explorer and selecting a file returns to the document.

The active workspace text file has line numbers and a monospaced editor. Use **Save file** or **Ctrl+S** to save it, or **Discard changes** to restore the loaded text. Resolve unsaved changes before closing the document or choosing a different file. The IDE shows a read-only JSON view of the current design. **Generated code** lists the output from the selected exporter. The document's copy menu offers its content and relative path where applicable.

### Local code highlighting

The IDE and **Generated code** share syntax colors for C, C++, C#, Rust, Java, and Python. Colors update as you edit. The explorer and tabs use the same file type icons. Syntax highlighting works offline and without a language server.

To enable semantic highlighting for source files in a trusted workspace, install the language server separately. Create a JSON configuration outside the project with absolute executable and workspace paths. Set the `IMGUI_STUDIO_LSP_CONFIG` environment variable to its absolute path before launching Studio. This example uses clangd on Linux. On Windows, use the path to clangd.exe and write paths with forward slashes or escape each backslash.

```json
{
  "workspaces": ["/home/example/project"],
  "servers": {
    "cpp": {
      "executable": "/usr/bin/clangd",
      "arguments": ["--background-index=0", "--enable-config=false"]
    }
  }
}
```

The language IDs are `c`, `cpp`, `csharp`, `rust`, `java`, and `python`. Each server accepts `arguments`, `initializationOptions`, and `settings`. Studio communicates with a local server over standard input and output. It starts the server for an open source file in a trusted folder and stops it when you leave that context. A language server can load projects, run tools, or contact online services depending on its own configuration. Enable it only for workspaces and executables you trust. For offline use, cache the dependencies locally and configure the server to avoid network access or restores. Generated code without a backing source file uses local syntax highlighting.

Choose **New file → Create preview code** to create `studio_custom_ui.hpp` in the project folder. Implement `RenderStudioCustomUI()` with Dear ImGui calls and save the file. In **Preview**, choose **Preview with C++ code** to compile and open a separate desktop preview window. The generated design and your C++ function render in the same frame. A project with an empty design can use the function on its own. Compilation diagnostics appear in **Run / Build**. The desktop C++ export includes the header and the call to its function. Keep linked custom code self-contained in this header for the generated preview and export.

In a new design, drag a widget directly to position it within its container. Disable **Free position** from **View** to work in flow layout. The **Hierarchy** still lets you reorder or move an item to another compatible container. **Show guides** toggles the grid and canvas outline independently of **Snap to grid**. Tables, tabs, and menus still follow their container's layout rules.

## Designer, Preview, and IDE

Use **Designer** to lay out windows and widgets. Use **Preview** to interact with the design, then **Designer** to resume editing. **IDE** opens the file explorer and document pane. Edit project text files there and inspect the generated desktop project in a read-only view. Choose a language and, for C++, a renderer. Use **Copy** to copy the selected text file. For binary resources, the IDE shows the file size. Export to save a complete project to disk.

On wide windows, the left rail switches between **Designer**, **IDE**, and the Marketplace. The toolbar provides shortcuts for opening and saving projects, Run / Build, and canvas zoom. Search the **Widgets** panel to filter controls by name.

To view a code snippet while designing, enable **View → Panels → Code panel**. Both the code panel and the IDE's generated text show line numbers and syntax colors.

### Try the project in Preview

The preview gives the project its own workspace and renders its canvas at actual size. The canvas centers on each axis when it fits. Use its scrollbars to reach parts of a larger canvas. Click the project's controls or use the window actions enabled in its properties.

**Reset preview** on the toolbar restores the starting widget values and window geometry and returns the scrollbars to their origin. Switch to **Designer** to resume with your previous panel layout and selection. Preview interactions leave the saved design and its undo history intact.

## Adjust the panels

Drag a panel by its heading to move it independently. Once floating, resize it from the sides or the top and bottom. Double-click the heading to return it to its default position. In the default layout, drag the vertical lines or the gaps above **Hierarchy** and **Generated code** to adjust the adjacent panels. The resize cursor marks the active edge.

Select the arrow in a panel heading to fold it to its header, and select it again to expand it. The **×** closes the panel. Use **View → Panels** to reopen it. Enable **Canvas only** there and turn it off to get your previous layout back. **Reset layout** restores the original sizes and panels. Studio remembers your layout across restarts and when you create or open a different project.

## Start screen, saving, and history

The start screen groups actions for creating and opening projects, recent projects, and a **What’s new** card that links to releases. In the top bar, **Settings** provides language and appearance controls, and **Updates** opens the release panel. Select **Dismiss** to hide the announcement on future launches. In narrower windows, the card appears below the projects and above the illustration.

| Action | What it does and when to use it |
| --- | --- |
| **New project** | Starts a new design. If the canvas is empty, use **Edit → New window** to create the root container. |
| **Open project** | Opens the file picker. Navigate to the `.isfs` or legacy `.json` file, select it, and choose **Open**. **Recent projects** opens designs directly from the list. |
| **Save project** / **Save project as…** | The first save and **Ctrl+Shift+S** open a folder and filename picker. Enter a filename, and the editor uses `.isfs` for new projects and saved copies. Confirm before replacing another file. **Ctrl+S** saves directly after the project has a destination. |
| **Save snapshot** | Stores a version in history. Use **Save project** to update the main file. |
| **View → Version history** | Shows snapshots, their differences, and controls to restore or delete a version. After restoring, save the design to apply that state to the project file. |
| **Recover previous session** | When a recovery copy exists, **Recover copy** opens it as a new unsaved project. Use **Save project as…** to save it. **Later** keeps the copy. Confirming **Discard…** deletes it. |

**Ctrl+O** opens the project dialog. Use **Ctrl+Z** to undo and **Ctrl+Y** or **Ctrl+Shift+Z** to redo. The [project contract](PROJECT_FORMAT.md) describes what each file contains.

### Open and save with the file picker

1. To load a design, choose **Open project** on the start screen or **File → Open project…** (**Ctrl+O**). Browse to the design's folder, select the file, and choose **Open**.
2. To save for the first time or make a copy, choose a folder in the picker, enter the filename, and select **Save**. **Save project as…** (**Ctrl+Shift+S**) opens the picker again. The first save and Save As ask before replacing another file.
3. Cancel the picker to keep working on your current project. If loading fails, the editor reports the error and keeps the current design open.

Windows uses the system picker when available. In the built-in picker, click a folder to enter it, choose **Up one level** to go to its parent, or select **Home folder** to return to your home directory. Open mode lists `.isfs` and `.json` files. Use **Save project as…** to convert a legacy project while keeping the original. If it has relative workspace files, save the copy in the same folder.

## What each panel does

| Panel or control | Purpose |
| --- | --- |
| **Widgets** | Browse controls in the palette. Select a compatible container or window and click a widget to insert it. You can also drag a widget onto its destination. |
| **Hierarchy** | Shows the full tree, including nodes outside the visible canvas. Select a node, use **Move up/Move down**, or drag it to a compatible container. |
| **Canvas** | Design with native windows and controls. Click to select in **Designer** mode and switch to **Preview** to interact with the controls. |
| **Properties inspector** | Set label, variable, ImGui ID, visibility, size, and position where supported. It also edits initial values, choices, colors, and widget-specific settings. **Duplicate** copies the node and **Delete** removes it. |
| **Generated code** | Shows output for the selected language. **Copy** copies what you see and **Export** writes a project with the files needed to build it. |
| **Run / Build** | Uses tools configured in the profile to generate and test a build of the design. **Test startup** exercises the generated host where supported. |
| **View → AI assistant** | Opens provider, model, and connection controls. Review a proposal before applying it as an edit. [Configuration and data sent](ASSISTANT.md) |
| **View → Language** | Changes the editor language and saves the selection for the next launch. [Languages and community packs](LOCALIZATION.md) |
| **View → Studio appearance** | Changes the editor palette. It is also available under **Settings** on the start screen. Studio remembers your selection and the design keeps its own colors. |

## Practice with a design

For a closer look at a step, see [Canvas and layout](CANVAS.md), [Title bars](TITLE_BAR.md), [Saving and recovery](RECOVERY.md), or [Build diagnostics](BUILD_DIAGNOSTICS.md).

1. Create a window and select it in the hierarchy. Insert a text control and a button, then set their labels to **System status** and **Refresh** in the inspector.
2. Select and drag the button on the canvas to reorder it. Use **Alt+drag** for free positioning. Drag the resize handle or set **Width** and **Height** in the inspector when available. **View → Snap to grid** snaps gestures to 8-pixel steps.
3. Use **Ctrl+click** to toggle items in the selection. If the controls share a container, drag the selection to move them together. Hold the middle mouse button to pan and use **Ctrl+wheel** to zoom. **Home** resets the view. **Esc** cancels the current drag.
4. Select the window. Under **Title bar**, choose whether to show the title, collapse options, and window buttons. To embed a menu, add a menu as a child of the window and set **Menu bar placement → Title bar**. Drag the side handles of the title bar to adjust its width. Open the [title bar example](../examples/barra-de-titulo.json) to see a complete setup.
5. Select a control and open **Widget colors**. Enabling a custom color overrides the inherited color. Select a window to edit its appearance. Available properties vary by control and exporter. [Widget reference](REFERENCE.md#widget-properties-and-runtime-behavior)
6. Insert a checkbox, set its **Initial value**, and switch to **Preview**. Toggle the checkbox and then select **Reset preview** to restore the initial state. **Designer** returns to design mode. Interacting with a checkbox in preview leaves its design value intact.
7. Save the project as `.isfs`. In **IDE**, choose C++ and **Export CMake…**. Choose a new directory under an existing parent. Read the generated README and `codegen_report.txt` for build steps and target limitations. Connect the **Refresh** action in the application hosting the generated code. [C++ action example](../examples/title-bar-action/README.md)

## Customize Studio appearance

1. Choose **Settings → Studio appearance** on the start screen or open **View → Studio appearance** from the editor.
2. Under **Editor palette**, choose **Studio** (default), **Midnight**, **Graphite**, **Ocean**, **Forest**, **Plum**, or the light **Porcelain** theme.

The palette applies to the Studio interface and is saved across sessions. To change the colors of a window or widget in your project, select it on the canvas and use the **Properties inspector**.

## Choose the output

| Goal | Action |
| --- | --- |
| Keep an editable design | **File → Save project**. |
| Try control values and placement | **Preview**. It runs inside ImGui Studio. |
| Integrate code into another application | **IDE → Export**. For C++, `.hpp` shows the header, `Render()` shows the rendering portion, and the full export includes a host. |
| Launch a separate application | **Native project → Run / Build…**. Select a target and working directory, detect the tools, then select **Build**. Use **Run** once it succeeds. Rebuild when the design or its build settings change. |
| Generate an Android, macOS, or iOS project | Select C++ in **IDE** and use the appropriate export pack. [Optional targets](EXPORTING.md#optional-destinations) |

## Example projects

| File | What to try |
| --- | --- |
| [barra-de-titulo.json](../examples/barra-de-titulo.json) | Menus, buttons, and title appearance. |
| [barra-y-lienzo-libre.json](../examples/barra-y-lienzo-libre.json) | Control positions, sizes, and hierarchy. |
| [estado-y-progreso.json](../examples/estado-y-progreso.json) | Toggle, loading spinner, and circular progress. |
| [vulkan-imagenes.json](../examples/vulkan-imagenes.json) | Checkbox and PNG/JPEG resources in C++ exports. |
| [tarjeta-de-proceso.widget.json](../examples/tarjeta-de-proceso.widget.json) | Import through **Widgets → My library → Add from file**. |

## Library

**Create widget** opens an independent draft. A blank canvas can save several controls as a group. **Insert** creates a copy with its own identifiers, so editing the definition affects future insertions. **Tools → Settings → Marketplace** activates verified extensions from the editor's curated selection. [Create, import, and install widgets](WIDGET_LIBRARY.md)

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| A widget cannot be inserted or is missing | Select a compatible window or container. Find the widget in **Hierarchy** and check visibility, position, size, and clipping by its parent. |
| A checkbox does not change when clicked | Switch to **Preview** to try it. To change its starting state, return to **Designer** and edit the initial value. |
| Title buttons or the menu disappeared | Check that the window shows its title and that the controls appear under that window in the hierarchy. |
| **Run** is disabled | Check whether **Build** succeeded and whether the design, target, or settings changed. Build again with the current profile. [Run / Build diagnostics](RUN_BUILD.md) |
| A control appears as a placeholder in the export | Open `codegen_report.txt` and find the node ID. Check whether the selected language supports the feature. [Capabilities](CAPABILITIES.md) |
