# Project, history, and recovery

[Español](PROJECT_FORMAT.es.md)


## File contract

New projects use `.isfs`. Studio validates the container and uses its index to read the design, catalog, and embedded images. Workspace sources remain relative to the project folder. Projects with unsupported features may open in read-only mode when Studio can show their design safely.

Studio can still open and save an existing JSON project. Use **Save project as…** to create an ISFS copy and carry over its history. Place the copy beside the original when it references files relative to the project folder. The original JSON remains available.

[Example project](../examples/barra-de-titulo.json) · [Validator and serializer](../include/imguistudio/project/studio_serialization.hpp)

### ISFS 1.0 container

An ISFS file starts with a 128-byte header. Section payloads follow it and a UTF-8 JSON directory ends the file. Header integers are unsigned little-endian. Offsets are absolute byte positions from the start of the file.

| Offset | Length | Field |
| ---: | ---: | --- |
| 0 | 8 | Signature `49 53 46 53 0D 0A 1A 0A`. |
| 8 | 4 | Major and minor version as two 16-bit integers, `1` and `0`. |
| 12 | 12 | Header size `128`, required flags `0`, and optional flags `0`, each 32 bits. |
| 24 | 16 | Project UUID in network byte order. |
| 40 | 16 | Directory offset and length, each 64 bits. |
| 56 | 8 | Entry count and reserved value `0`, each 32 bits. |
| 64 | 64 | Two raw SHA-256 digests. The first covers the directory bytes. The second covers the header with bytes 96–127 cleared. |

The directory is a JSON array with one entry per section. Each entry contains `key`, `schema`, `required`, `codec`, `offset`, `stored`, `raw`, and `sha256`. Keys are unique and sorted, and the ranges cover the payload in order without gaps. The Alpha writes codec `0` sections, where stored and decoded lengths match. The section digest is lowercase hexadecimal and covers the stored bytes.

`core.meta`, `core.design`, and `core.catalog` are required. The design references window sections and catalog entries by UUID. The catalog identifies embedded binary assets by SHA-256. Workspace source files are resolved relative to the project folder. The reader checks header and directory integrity before reading sections, verifies section digests, and rejects unknown required features. A compatible document with unknown optional sections opens read-only. [Reader and writer contracts](code/PROJECT.md)

## Local project font

An optional `projectFont` string identifies a font in the current user's local library. The ID contains lowercase ASCII letters, digits and underscores. Project JSON, history and recovery store the ID and never embed the font or the absolute import path. Older projects use the default font. A missing library entry also uses the default.

The local library stores the font bytes, the original notice and the user's declarations in one atomically written CBOR record under the Studio state directory. Font imports do not change the Studio UI typeface. Export checks the user declaration, notice and TrueType embedding flags when preparing a distributable font. [Source](../include/imguistudio/project/studio_project_fonts.hpp)

## Three persistence layers

| File | What it holds | Why it exists |
| --- | --- | --- |
| `project.isfs` | Design, embedded assets and workspace file references | Makes the design shareable and exportable. |
| `project.isfs.imguistudio/history.json` | Project versions | Keeps up to 35 snapshots beside the project. Legacy JSON projects use a sidecar named for the JSON file. |
| `recovery/` in the state directory | Session checkpoints, history, and undo/redo | Recovers pending changes after an interrupted session. |

Saving checks for external changes and uses temporary-file replacement. Locks coordinate concurrent sessions. A `.lock` file's existence alone does not identify an active owner.

**Recover copy** opens a document without an assigned path. Choose a destination with **Save As**. **Discard** removes the confirmed copy and **Later** keeps it. Changes since the most recent checkpoint may be lost. History conflicts and failures are reported separately from project saves.

## State directory

Windows uses `%LOCALAPPDATA%/ImGuiStudio`. Linux uses `$XDG_STATE_HOME/ImGuiStudio` or `~/.local/state/ImGuiStudio`. macOS uses `~/Library/Application Support/ImGuiStudio`. Set `IMGUI_STUDIO_STATE_DIR` to isolate a test. This directory also holds recent projects, language settings, the library, extensions, and build profiles. Studio stores its interface palette in `appearance.json` and the editor layout in `layout.json`. Design styling stays in the project JSON. [Studio appearance](WORKFLOW.md#customize-studio-appearance) · [Panel layout](WORKFLOW.md#adjust-the-panels)

## Verification

`ProjectPersistenceTest` exercises fixtures and writes. `DocumentEditingTest` covers valid and invalid tree operations. `SessionRecoveryTest` covers checkpoints, concurrency, and corrupt files. See the [test map](BUILD_AND_TEST.md).

## Workspace settings

The optional canvas field `canvas.freePlacement` selects direct positioning for visual drags. ISFS stores the device preset and the catalog of workspace files. Studio uses the project file's containing folder to resolve relative paths.
