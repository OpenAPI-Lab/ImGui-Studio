# Widget library and catalog

[Español](WIDGET_LIBRARY.es.md)


## Custom definitions

1. Open **Widgets → My library → Create widget**. Enter a name and choose **Blank canvas** or a control as the **Starting point**. You can also start from the current selection when that control is supported.
2. Choose **Open designer**. Add controls and test the result in preview. Save to **My library** to return to the project.
3. Select a container in your project. In **Custom widgets**, select your definition and choose **Insert**. To share it, choose **Export widget** and enter a new path.

In **Widgets → My library**, create a definition or select **Add from file**. Import the [process card](../examples/tarjeta-de-proceso.widget.json), insert it twice, and use the inspector to change one instance. Each copy's IDs and properties are saved in the project. Editing a definition affects future insertions.

The importer validates a definition before adding it to the library. Limits in code are 256 entries, 120 bytes for a name, 1,024 nodes per widget, and 16 MiB per definition file. Embedded images travel with the tree. See the [library contract](../include/imguistudio/widgets/studio_widget_library.hpp) when changing import or persistence.

## Browse the Marketplace

Open **Marketplace** from Welcome, the workspace rail, or **Tools → Settings**. The catalog includes **Entire catalog**, **Widgets**, **Extensions**, **Fonts**, **Installed content**, **My library**, and **Updates**. You can browse your library, create widgets, and import files from Welcome. Open a project to insert a widget on the canvas or apply a typeface.

**Catalog sources** controls which entries appear in the catalog and search results. The profile retains your selection. Disabling a source keeps previously installed content. The Dear ImGui community indicator distinguishes a check in progress, a recognized community index, an unusable response, and a connection error. Select **Check connection** to retry. Studio checks the index over HTTPS. The built-in Studio catalog is marked as locally available.

In Designer and IDE, the mode selector keeps the current workspace selected and the rail highlights Marketplace alone. Use the rail to return to tools in that workspace.

**Add content** opens widget or font imports or the community directory. Importing a widget definition adds its composition to My library. ImPlot, imnodes, ImGuiFileDialog, ImGuizmo, and imspinner link to source and license files for manual C++ integration. The imgui-knobs listing installs the pinned revision directly and lists the supported targets.

**Updates** queries upstream revisions for installed content and displays them alongside the revision available in Studio. A different upstream revision needs a compatibility review before Studio can offer it. The imgui-knobs adapter is updated with Studio itself.

### Catalog fonts

**Fonts** offers Inter 4.1 in the Regular style supported by the current rasterizer, and IBM Plex Sans 2.0.0 in Regular, Bold, and Italic. Choose a family and variant and select **Font preview** to see glyphs from the reviewed file. **Install font** downloads and verifies the variant and its legal notice, then saves both to the profile's project font library. The operating system retains its own font library.

Catalog fonts are free and allow commercial use, embedding, and redistribution under their license terms. The cards identify the license and link to upstream. Manage variants under **Installed content**. If Studio offers a newer approved revision, confirming that update keeps the variant reference. Removing a font retains the project reference. The project uses its default font until you reinstall it or choose another variant. Use the font library under **Fonts → Imported fonts** to apply it to a project. The library identifies reviewed downloads separately from manual imports.

### Manage external repositories

In **Catalog sources**, choose **Manage sources**. Paste the HTTPS address of a public GitHub repository, such as `https://github.com/epezent/implot`, then select **Add repository**. Studio keeps the list in your local profile. **Check connection** contacts GitHub on request and reports whether it confirmed that repository. **Open** navigates to the repository in your browser. **Remove repository** removes the reference from your profile and leaves installed content in place. External repositories are saved as references for discovery. Only the curated catalog supplies installable entries.

## Import a project font

1. Open **Marketplace → Fonts → Imported fonts** or **View → Imported fonts**.
2. Select a standalone TrueType file of up to 2 MiB. Add the original license and copyright notices as a UTF-8 text or Markdown file. Check the terms before confirming local use.
3. To make the font eligible for desktop C++ export, confirm that the terms allow commercial use, embedding and redistribution. Leave that option off when the rights are uncertain. The font's embedding flags can also limit it to local use.
4. Import the font, select its row and choose **Use in this project**. Switch to **Default font** to clear the selection.

Designer and Preview use the selected font for project content. Studio, its menus and code editors retain their own typography. If you open the project on another device, import and select the font from that device's library. [Project font references](PROJECT_FORMAT.md#local-project-font)

Desktop C++ exports using OpenGL or Vulkan include eligible fonts and their original notice, `LICENSE.project-font.txt`. The export and build dialogs show when the output will use the default font. Other exporters retain their default font and report the omission. [Export contract](code/EXPORTERS.md)

## Catalog knob

Open **Tools → Settings → Marketplace** and choose **Install** on imgui-knobs. Once installation completes, insert a **Knob** from **Installed extensions**. Set its range and initial value in the inspector and try it in **Preview**. [Widget catalog](WIDGETS.md)

The **Catalog** installs the pinned imgui-knobs revision. The client fetches header, implementation, and license and compares each file with reviewed sources. It writes `extensions/imgui-knobs.json` after validating the download and acquiring a session lock. This enables the knob compiled into the editor. C++ exports include sources and the MIT notice. Targets without knob rendering emit a placeholder and a diagnostic.

Removing the extension hides its palette entry. Nodes already in a project retain their data. Reinstall the extension to restore preview.

## Contribute an extension

Document its origin, revision, license, widget, and affected targets. Review the native adapter, file verification, and export support together. Include a small project and expected diagnostics for partial targets. Use `NativeExtensionCatalogTest` for installation, rejection of changed content, and C++ export.

[Catalog implementation](../src/services/studio_extensions.cpp) · [imgui-knobs revision](../third_party/imgui-knobs/SOURCE.md)
