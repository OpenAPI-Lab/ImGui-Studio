# ISEP 1.0

[Español](ISEP.es.md)

ImGui Studio Extension Package (ISEP) is the `.isep` format for installing reusable content through Marketplace. This source tree provides an opt-in implementation. The format version is independent of Studio's release version. Platform and performance acceptance is still open.

## Install and use a package

1. In an ISEP-enabled build, open **Marketplace** and expand **ISEP**. Enter the local `.isep` path and select **Review local package**.
2. Review the publisher, license, signature, dependencies, selected variants and requested permissions. Approve installation only after confirming the source and publisher.
3. Use the installed contribution in its designated Studio feature. For a widget, open **Designer**, add it from **Widgets**, edit its properties in **Inspector**, and exercise it in **Preview**. Activate native widgets for the current project and session when prompted.
4. Save the project as `.isfs` to retain its package references. Export to C++ when the contribution offers an export adapter. Marketplace provides update, rollback and removal controls. References in use can defer these operations.

Marketplace resolves dependencies and variants before a transaction. If a native widget update can keep both generations active safely, Studio can switch without restarting while preserving project state. Compatibility, active references and trust can delay or block a change.

Packages cover widgets, extensions, fonts, themes, icons, templates, workspaces, backends, languages, targets, SDKs, tools and toolchains. Inspect each contribution's supported role and adapter. Export and use depend on the selected target and available consumer. Archive size limits are 1 GiB (light), 4 GiB (general) and 16 GiB (development). Per-role, extraction and installation budgets also apply.

## Build and author

Use the existing [Studio toolchain](BUILD_AND_TEST.md), CMake 3.18 or later, and matching headers and library for libsodium 1.0.22. Put the exact `zstd-1.6.0.tar.gz` and `double-conversion-3.4.0.tar.gz` inputs in a local directory and point `ISEP_ARCHIVES` there. [CMake records their SHA-256 digests](../cmake/StudioIsep.cmake). PicoSHA2 and nlohmann/json 3.11.3 are already in the source tree. The offline reader works independently of TUF and the editor.

```sh
cmake -S . -B build/isep -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_ISEP=ON -DISEP_ARCHIVES=/path/to/verified-archives
cmake --build build/isep --target imgui_studio extension_compiler
```

Set `ISEP_SODIUM_INCLUDE` and `ISEP_SODIUM_LIBRARY` when CMake cannot find the audited libsodium installation. For a headless build, configure `BUILD_STUDIO_GUI=OFF` and build `extension_compiler` with the available ISEP test targets. For catalog downloads, enable Studio's libcurl support and set up the [separate TUF test helper](../tools/isep-catalog/README.md) with an explicitly approved test root.

For the integrated editor and interactive console workflows, see the [ISEP authoring guide](ISEP-AUTHORING.md).

Extension Compiler accepts a JSON authoring recipe with a package manifest, files and redistribution review. Include the complete applicable license texts and third-party notices. Validate the recipe, assemble the package, then verify the output before sharing. `--sign-stdin` reads a signing seed from standard input. Keep signing material in an approved private store outside the checkout and its logs.

```sh
extension_compiler validate recipe.json
extension_compiler assemble recipe.json example.isep
extension_compiler verify-all example.isep
```

See the [authoring fixture](../tests/verify_extension_compiler.py), the [native SDK and ABI 1.2 action interface](../include/imguistudio/isep/SDK.md), and the [external generator protocol v1](../include/imguistudio/isep/GENERATOR.md).

## Trust and validation status

Signature verification authenticates package bytes. Trust and permission to execute require explicit approval. Native modules and external processes run with the user's privileges. Their interfaces do not provide a general security sandbox. The catalog helper supports test roots and authenticated restrictions. Production catalog roots require separate approval.

| Environment | Evidence |
| --- | --- |
| Windows x86-64, UCRT64 | Verified graphical Marketplace and widget workflows, ISFS, independent C++ output, authenticated catalog updates and revocation. External generators ran from long workspaces that have usable short names. |
| Ubuntu WSL x86-64 | Verified command-line authoring, the reader and store, ELF native modules and catalog integration in headless tests. The ISEP graphical workflow is pending. |
| macOS, physical ARM64, Android | ISEP runtime and graphical validation are pending. |

UNC and volumes without usable Windows short names still need validation. End-to-end acceptance at the maximum package sizes, durable recovery after power loss and performance budgets are pending.
