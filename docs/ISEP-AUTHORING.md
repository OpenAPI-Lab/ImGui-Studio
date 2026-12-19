# Create an ISEP package

[Español](ISEP-AUTHORING.es.md)

Run `python tools/isep_package.py` without arguments to open the console menu. On Windows you can also double-click it if `.py` is associated with a console-enabled Python installation. Enter `:back` at any prompt to cancel.

In an ISEP-enabled editor, open **Marketplace → ISEP Extension Authoring**. Select a directory, a logo, a license and a private seed file outside the project. Get the public publisher ID and create a recipe. Use the file editor to adjust the recipe or descriptor, including dependencies and requirements. Save changes before validating or packaging. For other extension types, configure their consumer adapter and resources. Send the generated package to Marketplace and review and approve the plan before installing.

Use Python 3.8 or later and put **Extension Compiler** on `PATH` or pass its path with `--compiler`. ImGui Studio is needed for editor integration testing. You can build the compiler independently with `BUILD_STUDIO_GUI=OFF`. [Build options](ISEP.md)

## A quick demo

Place the full text of your license in `LICENSE.txt` and your own logo in `logo.png`. Keep third-party notices and attribution. Replace the sample identity, name, license and paths with your project's own values. Use an existing private signing file with a 64-digit hexadecimal Ed25519 seed and keep it outside the project. Keep the publisher identity for updates and use separate test keys for demos.

From the checkout, run each command on a single line. The `demo` project directory must already exist. Content paths such as `LICENSE.txt` and `logo.png` are relative to that directory.

```text
python tools/isep_package.py init demo/recipe.json --starter-slider --id org.example.slider --name "Demo Slider" --description "A starter slider" --version 1.0.0 --author "Demo Author" --publisher "Demo Publisher" --license MIT --license-file LICENSE.txt --logo logo.png --studio 2.0.1 --seed-file PRIVATE_SEED
python tools/isep_package.py pack demo/recipe.json demo/slider.isep --seed-file PRIVATE_SEED
```

Review the recipe between the two steps. Add applicable third-party licenses and attribution, then confirm your redistribution review with `"redistributionReviewed": true`. If you already completed the review, you can pass `--reviewed` to `init`. Open **Marketplace → ISEP**, review the local file, inspect identity and notices, approve its fingerprint and install the widget.

## Adapt an existing project

Use `--descriptor file.json` in place of `--starter-slider` when you have a descriptor for the target ISEP consumer. Choose `--category` and `--capability`, explicitly select required files with `--file ROLE PATH` and declare package dependencies with `--require-package`. Preserve original authors and notices even if you are the publisher. For multiple contributions, native variants, external dependencies, permissions and detailed third-party attribution, edit the corresponding fields in the same compiler recipe. The script packages selected files. Adapting code, binaries or descriptors to an ISEP contract requires the relevant SDK and consumer.

Run `python tools/isep_package.py --help`, `init --help` or `pack --help`. Use `validate` to check a recipe without delivering a package. `pack` validates the recipe, assembles the package and verifies its members. Use `--unsigned` explicitly for content the compiler allows without signing. Marketplace still applies its trust, compatibility and category-specific checks.
