# Model, serialization, and persistence

[Español](PROJECT.es.md)

`StudioProject` is the shared model used by the editor and exporters. JSON interpretation, tree edits, file replacement, and history each return their own result so callers can handle each failure at the right boundary.

## File contracts

| File | What it does | Why it exists and what to preserve |
| --- | --- | --- |
| [studio_types.hpp](../../include/imguistudio/project/studio_types.hpp) | Defines `StudioProject`, `ImGuiNode`, `WidgetProps`, and `canAcceptChild`. | It owns hierarchy rules. A moved node keeps its ID and retains source data for serialization. |
| [studio_widget_registry.inc](../../include/imguistudio/project/studio_widget_registry.inc) | The `STUDIO_WIDGET` macro defines the enum, JSON ID, and container flag. | The shared registry prevents divergent mappings. Preserve persistent IDs and existing enum order. |
| [studio_serialization.hpp](../../include/imguistudio/project/studio_serialization.hpp) | `parseProject` bounds input, `projectFromJson` validates it, and `projectToJson` rebuilds the file. | An unknown type is preserved with a warning. Duplicate IDs, invalid hierarchy, and size limits produce errors. Comparison is semantic. |
| [studio_document_edit.hpp](../../include/imguistudio/project/studio_document_edit.hpp) | Plans insertion and movement, applies position and size, and returns `DocumentEditResult`. | The candidate is validated before commit. An invalid edit preserves the input and an identical result creates no undo entry. |
| [studio_project_io.hpp](../../include/imguistudio/project/studio_project_io.hpp) | `readTextFile` bounds reads and `writeTextFileAtomically` writes and replaces through an adjacent temporary file. | The temporary file is written and flushed before replacement. Session code owns history and conflict detection. |
| [isfs_reader.hpp](../../include/imguistudio/project/isfs_reader.hpp) | Exposes the index, metadata, and validation results. | Opening reads the header and directory only. |
| [isfs_reader.cpp](../../src/project/isfs_reader.cpp) | Reads a regular file revision and verifies ranges and digests. | Returns verified small sections and streams large resources during validation. |
| [isfs_writer.hpp](../../include/imguistudio/project/isfs_writer.hpp) | Defines how to create, update, or replace an ISFS project. | Updates require the opened revision. Replacements require a confirmed revision. |
| [isfs_writer.cpp](../../src/project/isfs_writer.cpp) | Writes a temporary file, validates it, and publishes it. | Distinguishes write failure from a synchronization failure after publication. |
| [isfs_write_detail.hpp](../../src/project/isfs_write_detail.hpp) | Connects the writer to the opened revision reader. | Verified copies only flow to a transaction's temporary file. |
| [isfs_migration.hpp](../../include/imguistudio/project/isfs_migration.hpp) | Exposes the pre-migration inventory. | The caller selects discovered files to adopt. |
| [isfs_migration.cpp](../../src/project/isfs_migration.cpp) | Converts the design, separates images, and records relative references. | Reconstructs the JSON data to verify the result before publishing the file. |
| [isfs_studio.hpp](../../include/imguistudio/project/isfs_studio.hpp) | Adapts native and legacy files to the editor model. | Retains the open revision for conflict checks and keeps stable identities when saving. |
| [isfs_model.cpp](../../src/project/isfs_model.cpp) | Checks JSON limits, schemas, and internal references. | Reuses Designer rules. |
| [isfs_detail.hpp](../../src/project/isfs_detail.hpp) | Shares parsing helpers between the two modules. | Keeps JSON and implementation rules out of the public API. |
| [studio_project_fonts.hpp](../../include/imguistudio/project/studio_project_fonts.hpp) | Validates TrueType records and preserves user license notices. | Keeps fonts independent of the project JSON and Studio typography. |
| [studio_utf8_path.hpp](../../include/imguistudio/project/studio_utf8_path.hpp) | Converts between C++20 filesystem paths and UTF-8 text for the UI, JSON, and processes. | Preserve the bytes and allow generic separators when consumers require them. |
| [studio_snapshots.hpp](../../include/imguistudio/project/studio_snapshots.hpp) | `SnapshotManager` captures and compares designs, limits retention, and returns a copy on restore. | Versions live outside the main file. Restoring can retain the state being left behind. |
| [studio_session_store.hpp](../../include/imguistudio/project/studio_session_store.hpp) | `SessionFileLease`, `ProjectHistoryFile`, and `RecoverySession` coordinate revisions, locks, and checkpoints. | The revision is checked under the lock. Failed recovery and future formats require preserving data and surfacing the error. |

## Contract example

`moveDocumentNode(project, "job_progress", "status_window", 0)` proposes moving an existing node to the first gap in a container. Use the returned project only when the result contains one. A result without a project or `error` means no edit was applied. See the [editing fixture](../../tests/verify_document_edit.cpp) for accepted and rejected inputs.

### C++ example

Pass `examples/estado-y-progreso.json` as the argument. The example compares the proposed tree with the original and leaves the file untouched.

```cpp
#include "imguistudio/project/studio_document_edit.hpp"
#include "imguistudio/project/studio_project_io.hpp"
#include <cassert>

int main(int argc, char** argv) {
    using namespace ImGuiStudio;
    if (argc != 2) return 2;
    const auto loaded = loadProjectFile(std::filesystem::u8path(argv[1]));
    if (!loaded) return 1;

    const auto result = moveDocumentNode(*loaded.project, "job_progress",
                                         "status_window", 0);
    if (!result || !result.error.empty()) return 1;
    const auto* window = findNodeById(result.project->nodes, "status_window");
    assert(window && window->children.front().id == "job_progress");
    assert(loaded.project->nodes.front().children.front().id == "auto_toggle");
}
```

## Verification

Run `CoreAndCodegenTest`, `ProjectPersistenceTest`, `DocumentEditingTest`, and `SessionRecoveryTest`. For format changes, include an older design and check that unknown data survives the round trip. [Project format](../PROJECT_FORMAT.md) · [Recovery](../RECOVERY.md)

## Project fonts

`projectFont` refers to the local library. `saveProjectFont()` validates the TrueType header and table bounds and saves bytes, the exact legal text, and declarations as one immutable CBOR record. `loadProjectFont()` validates the ID and record before it reads the selected asset. The editor resolves a font when the project reference changes. Loading a project cannot provide its own font bytes. The atlas change occurs between Dear ImGui frames and affects the project font role. [Project fonts](../../include/imguistudio/project/studio_project_fonts.hpp)
