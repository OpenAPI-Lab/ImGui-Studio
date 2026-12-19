#!/usr/bin/env python3
"""Prepare and package extensions with the existing ISEP Extension Compiler."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys


CATEGORIES = ("widget", "extension", "font", "theme", "icon", "template", "workspace",
              "backend", "language", "target", "sdk", "tool", "toolchain")
ROLES = ("common", "asset", "source", "header", "module", "library", "runtime", "executable")


def compiler_path(explicit):
    if explicit:
        path = explicit.resolve()
        if path.is_file():
            return str(path)
        raise ValueError(f"Extension Compiler was not found at {path}.")
    for name in ("extension_compiler.exe", "extension_compiler") if os.name == "nt" else ("extension_compiler",):
        sibling = Path(__file__).resolve().with_name(name)
        if sibling.is_file():
            return str(sibling)
        found = shutil.which(name)
        if found:
            return found
    raise ValueError("Extension Compiler was not found. Add it to PATH or pass --compiler before the command.")


def invoke(exe, args, seed=None):
    argv = [exe, *map(str, args)]
    if seed is None:
        result = subprocess.run(argv, stdin=subprocess.DEVNULL, capture_output=True, check=False)
    else:
        with seed.open("rb") as stream:
            data = stream.read(67)
        if not re.fullmatch(rb"[0-9a-fA-F]{64}(?:\r?\n)?", data):
            raise ValueError("The private seed file must contain one 64-digit hexadecimal Ed25519 seed.")
        result = subprocess.run(argv + ["--sign-stdin"], input=data[:64] + b"\n",
                                capture_output=True, check=False)
    if result.returncode:
        message = result.stderr.decode("utf-8", "replace").strip()
        try:
            detail = json.loads(message)
            message = ": ".join(str(detail[key]) for key in ("code", "cause") if key in detail) or message
        except (ValueError, TypeError):
            pass
        raise ValueError(f"{args[0]} failed (exit {result.returncode}): {message or 'No diagnostic was returned.'}")
    return json.loads(result.stdout)


def relative(root, value):
    path = value if value.is_absolute() else root / value
    try:
        return path.resolve(strict=True).relative_to(root).as_posix()
    except ValueError:
        raise ValueError(f"Source must be inside the recipe directory: {value}") from None


def same_input(path, seed):
    return path.resolve() == seed.resolve() or (path.exists() and path.samefile(seed))


def starter_slider(name):
    return {
        "label": name, "propertySchemaVersion": 1,
        "renderer": {"kind": "builtin", "id": "imgui.slider_float"},
        "properties": [{"id": "value", "label": "Value", "type": "number",
                        "default": 0.5, "minimum": 0, "maximum": 1}],
        "export": [{"target": "cpp", "recipe": "imgui.slider_float", "variantIds": []}],
    }


def write_new(path, document):
    data = json.dumps(document, ensure_ascii=False, indent=2) + "\n"
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        stream.write(data)


def version_range(value):
    return json.loads(value) if value.startswith("{") else value


def init(args):
    root = args.recipe.parent.resolve(strict=True)
    recipe_path = root / args.recipe.name
    if recipe_path.exists() or recipe_path.is_symlink():
        raise ValueError(f"Recipe already exists: {recipe_path}. Edit it directly or choose another path.")
    publisher = args.publisher_id
    if args.seed_file:
        publisher = invoke(compiler_path(args.compiler), ["identity-key"], args.seed_file)["developerId"]
    if not re.fullmatch(r"dev-[0-9a-f]{64}", publisher):
        raise ValueError("Use a publisher ID returned by Extension Compiler identity-key.")
    if args.starter_slider and args.category != "widget":
        raise ValueError("--starter-slider applies only to the widget category.")
    files, roles = {}, set()

    def assign(value, role, *, planned=False):
        path = value.as_posix() if planned else relative(root, value)
        if not planned and not (root / path).is_file():
            raise ValueError(f"Expected a file: {value}")
        if args.seed_file and same_input(root / path, args.seed_file):
            raise ValueError("A signing seed cannot be included in the package.")
        if path in files and files[path]["group"] != role:
            raise ValueError(f"Give each source one role. Conflicting roles for {path}.")
        files[path] = {"path": path, "source": path, "group": role}
        roles.add(role)
        return path

    logo = assign(args.logo, "common")
    licenses = [assign(path, "common") for path in args.license_file]
    notices = [assign(path, "common") for path in args.notice]
    for role, path in args.file:
        if role not in ROLES:
            raise ValueError(f"Unknown file role {role}. Choose from {', '.join(ROLES)}.")
        assign(Path(path), role)
    starter = Path("slider.isep-widget.json")
    descriptor = assign(starter if args.starter_slider else args.descriptor, "descriptor",
                        planned=args.starter_slider)
    requirements = {"studio": version_range(args.studio), "features": [], "platforms": args.platform or ["any"],
                    "architectures": args.architecture or ["any"]}
    dependencies = {"external": [], "packages": [
        {"publisherId": issuer, "id": package, "versionRange": version_range(versions),
         "role": role, "optional": False}
        for issuer, package, versions, role in args.require_package
    ]}
    mode = args.activation or ("host-recipe" if args.category == "widget" else "data")
    if mode == "sdk-module":
        if args.abi is None:
            raise ValueError("--abi MAJOR MINOR is required for sdk-module activation.")
        requirements["extensionAbi"] = {"major": args.abi[0], "minimumMinor": args.abi[1]}
    capabilities = args.capability or (["widget.design"] if args.starter_slider else [])
    contribution = {
        "id": args.component, "version": args.version, "type": args.category, "name": args.name,
        "descriptor": descriptor, "descriptorVersion": 1, "capabilities": capabilities,
        "requirements": requirements, "dependencies": {"external": [], "packages": []},
        "permissions": [], "fileSetIds": sorted(roles - {"common"}), "variantIds": [],
        "activation": {"mode": mode, "reload": args.reload}, "optional": False,
    }
    recipe = {"redistributionReviewed": args.reviewed, "files": list(files.values()), "manifest": {
        "format": {"name": "isep", "major": 1, "minor": 0, "requiredFeatures": []},
        "id": args.id, "version": args.version, "name": args.name, "description": args.description,
        "authors": [{"name": name} for name in args.author],
        "publisher": {"id": publisher, "name": args.publisher},
        "license": {"expression": args.license, "texts": licenses, "notices": notices},
        "logo": logo, "thirdParty": [], "type": args.category, "capabilities": capabilities,
        "contributions": [contribution], "compatibility": {"studio": requirements["studio"], "requiredFeatures": []},
        "platforms": requirements["platforms"], "architectures": requirements["architectures"],
        "dependencies": dependencies, "permissions": [], "variants": [],
        "fileSets": [{"id": role, "role": role, "ranges": []} for role in sorted(roles)],
        "integrity": {"algorithm": "sha256", "indexSha256": "0" * 64},
    }}
    if args.starter_slider:
        if (root / starter) == recipe_path:
            raise ValueError("Choose a recipe name different from the starter descriptor.")
        # The fixed starter has ASCII keys and fixed numeric literals. Existing
        # descriptors are preserved byte for byte and checked by the compiler.
        starter_bytes = json.dumps(starter_slider(args.name), ensure_ascii=False,
                                   sort_keys=True, separators=(",", ":")).encode("utf-8")
        with (root / starter).open("xb") as stream:
            stream.write(starter_bytes)
    write_new(recipe_path, recipe)
    print(f"Recipe created: {recipe_path}")
    if not args.reviewed:
        print("Review redistribution rights, third-party licenses and notices, then set redistributionReviewed to true.")


def run_cli(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", type=Path, help="Extension Compiler executable. Defaults to a sibling or PATH.")
    sub = parser.add_subparsers(dest="action", required=True)
    create = sub.add_parser("init", help="Create a recipe from a compatible descriptor or scaffold a new slider widget.")
    create.add_argument("recipe", type=Path, help="New recipe. Relative inputs are based on this file's directory.")
    for field in ("id", "name", "description", "version", "publisher", "license", "studio"):
        create.add_argument("--" + field, required=True)
    create.add_argument("--author", action="append", required=True, help="Original project author. Repeat as needed.")
    create.add_argument("--license-file", type=Path, action="append", required=True)
    create.add_argument("--notice", type=Path, action="append", default=[])
    create.add_argument("--logo", type=Path, required=True)
    identity = create.add_mutually_exclusive_group(required=True)
    identity.add_argument("--publisher-id")
    identity.add_argument("--seed-file", type=Path, help="Private file for deriving the public publisher ID.")
    source = create.add_mutually_exclusive_group(required=True)
    source.add_argument("--descriptor", type=Path, help="Existing descriptor in the format expected by the ISEP consumer.")
    source.add_argument("--starter-slider", action="store_true")
    create.add_argument("--category", choices=CATEGORIES, default="widget")
    create.add_argument("--component", default="main")
    create.add_argument("--capability", action="append")
    create.add_argument("--platform", action="append")
    create.add_argument("--architecture", action="append")
    create.add_argument("--file", nargs=2, action="append", default=[], metavar=("ROLE", "PATH"))
    create.add_argument("--require-package", nargs=4, action="append", default=[],
                        metavar=("PUBLISHER_ID", "PACKAGE_ID", "RANGE", "ROLE"))
    create.add_argument("--activation", choices=("data", "host-recipe", "sdk-module", "build-input", "external-tool"))
    create.add_argument("--reload", choices=("immediate", "generation", "deferred", "next-start", "restart"),
                        default="immediate")
    create.add_argument("--abi", nargs=2, type=int, metavar=("MAJOR", "MINOR"))
    create.add_argument("--reviewed", action="store_true", help="Confirm that the redistribution review is complete.")
    for action in ("validate", "pack"):
        command = sub.add_parser(action, help="Validate a compiler recipe." if action == "validate"
                                 else "Validate, assemble and verify a package.")
        command.add_argument("recipe", type=Path)
        if action == "pack":
            command.add_argument("output", type=Path)
        signature = command.add_mutually_exclusive_group(required=True)
        signature.add_argument("--seed-file", type=Path, help="64 hexadecimal digits, fed to the compiler on stdin.")
        signature.add_argument("--unsigned", action="store_true", help="Only where the compiler permits unsigned content.")
        command.add_argument("--development", action="store_true", help="Use the compiler's development profile.")
    verify = sub.add_parser("verify", help="Verify all members of an existing package.")
    verify.add_argument("package", type=Path)
    verify.add_argument("--development", action="store_true")
    build = sub.add_parser("build", help="Build native inputs with an explicit compiler recipe and tool profiles.")
    build.add_argument("recipe", type=Path)
    build.add_argument("profiles", type=Path)
    build.add_argument("--authorize-build", required=True, action="store_true",
                       help="Authorize the tools invoked by the native build recipe.")
    args = parser.parse_args(argv)
    try:
        if args.action == "init":
            init(args)
            return 0
        if args.action == "pack":
            if args.output.suffix.lower() != ".isep":
                raise ValueError("The output filename must use the .isep extension.")
            if args.output.exists() or args.output.is_symlink():
                raise ValueError(f"Output already exists: {args.output}. Choose another filename.")
        exe = compiler_path(args.compiler)
        if args.action == "build":
            print(json.dumps(invoke(exe, ["build", args.recipe, args.profiles, "--authorize-build"]),
                             ensure_ascii=False))
            return 0
        flags = ["--development"] if args.development else []
        if args.action == "verify":
            print(json.dumps(invoke(exe, ["verify-all", args.package, *flags]), ensure_ascii=False))
            return 0
        if args.seed_file:
            with args.recipe.open(encoding="utf-8") as stream:
                recipe = json.load(stream)
            inputs = [item["source"] for item in recipe.get("files", [])]
            if recipe.get("base"):
                inputs.append(recipe["base"])
            if any(same_input(args.recipe.resolve().parent / item, args.seed_file)
                   for item in inputs):
                raise ValueError("A signing seed cannot be a package input.")
        validated = invoke(exe, ["validate", args.recipe, *flags], args.seed_file)
        if args.action == "validate":
            print(json.dumps(validated, ensure_ascii=False))
        else:
            built = invoke(exe, ["assemble", args.recipe, args.output, *flags], args.seed_file)
            verified = invoke(exe, ["verify-all", args.output, *flags])
            if not verified.get("verified") or built.get("sha256") != validated.get("sha256"):
                raise ValueError(f"Verification did not match validation. Do not distribute {args.output}.")
            print(f"Verified: {args.output}\nSHA-256: {built['sha256']}")
        return 0
    except (OSError, ValueError, KeyError, TypeError) as error:
        print(f"ISEP: {error}", file=sys.stderr)
        return 1


class Back(Exception):
    pass


def ask(label, default="", required=False):
    while True:
        answer = input(f"  {label}" + (f" [{default}]" if default else "") + " > ").strip()
        if answer.casefold() == ":back":
            raise Back()
        if answer or default or not required:
            return answer or default
        print("  Enter a value, or type :back.")


def ask_choice(label, options, default=0):
    for i, option in enumerate(options, 1):
        print(f"  {i:2}. {option}")
    while True:
        value = ask(label, str(default) if default else "", required=True)
        if value.isascii() and value.isdigit() and 1 <= int(value) <= len(options):
            return options[int(value)-1]
        print("  Choose a listed number.")


def ask_path(label, default="", required=True):
    value = ask(label, default, required)
    return str(Path(value.strip('"')).expanduser()) if value else ""


def signing():
    seed = ask_path("Private seed file (Enter for an unsigned operation)", required=False)
    return ["--seed-file", seed] if seed else ["--unsigned"]


def compiler_option():
    path = ask_path("Extension Compiler executable (Enter to use PATH)", required=False)
    return ["--compiler", path] if path else []


def recipe_wizard(convert):
    print("  Paths for the logo, licenses and descriptor are relative to the recipe folder.")
    recipe = ask_path("New recipe file", "recipe.json")
    if convert:
        category = ask_choice("Category", CATEGORIES, 1)
        source = ["--descriptor", ask_path("Existing ISEP descriptor file")]
    else:
        print("  The starter creates a declarative slider widget. To use a custom descriptor choose Convert.")
        category, source = "widget", ["--starter-slider"]
    options = ["init", recipe, "--category", category, *source]
    for key, label, default in (
        ("id", "Package ID (reverse DNS, e.g. org.example.slider)", ""),
        ("name", "Name", ""), ("version", "Package version", "1.0.0"),
        ("description", "Description", ""), ("author", "Original author", ""),
        ("publisher", "Publisher name", ""), ("license", "License expression (e.g. MIT)", ""),
        ("studio", "Compatible Studio version (for example 2.0.2) or ISEP range object", ""),
    ):
        options += [f"--{key}", ask(label, default, required=True)]
    for key, label, default in (("logo", "Logo file", "logo.png"),
                                ("license-file", "Complete license file", "LICENSE.txt")):
        options += [f"--{key}", ask_path(label, default)]
    seed = ask_path("Private seed file (Enter to provide a public publisher ID)", required=False)
    options += ["--seed-file", seed] if seed else [
        "--publisher-id", ask("Publisher ID (dev- followed by 64 hex digits)", required=True)]
    for key, label in (("author", "Additional author"), ("license-file", "Additional license file"),
                       ("notice", "Attribution or notice file"), ("capability", "Capability")):
        while value := ask(label + " (Enter when done)"):
            options += [f"--{key}", value.strip('"') if key in ("license-file", "notice") else value]
    while path := ask_path("Additional resource (Enter when done)", required=False):
        options += ["--file", ask_choice("File role", ROLES, 2), path]
    if ask("Have you completed the redistribution and attribution review? (yes/no)", "no").lower() == "yes":
        options += ["--reviewed"]
    return options


def manage_recipe():
    path = Path(ask_path("Open recipe", "recipe.json")).resolve()
    with path.open(encoding="utf-8") as stream:
        manifest = json.load(stream)["manifest"]
    print(f"  {manifest['name']} {manifest['version']} | {manifest['id']} | {manifest['type']}")
    print(f"  Recipe: {path}\n  Project folder: {path.parent}")
    print("  Edit the recipe or its files in a text editor. No files were changed.")
    operation = ask_choice("Action", ("Validate recipe", "Pack recipe", "Return to menu"), 3)
    if operation == "Return to menu":
        return []
    args = ["validate" if operation == "Validate recipe" else "pack", str(path)]
    if args[0] == "pack":
        args += [ask_path("Output package", str(path.with_suffix(".isep")))]
    return args + signing()


def menu():
    choices = ("Create a starter extension", "Convert an existing project with an ISEP descriptor",
               "Open or manage an existing recipe", "Validate a recipe or verify a package",
               "Build native inputs or package an extension", "Help")
    while True:
        try:
            print("\n  IMGUI STUDIO | ISEP AUTHORING\n")
            for i, item in enumerate(choices, 1):
                print(f"  {i:2}. {item}")
            print("\n   0. Exit\n")
            choice = ask("Select an option", required=True)
            if choice == "0":
                return 0
            if choice in ("1", "2"):
                args = recipe_wizard(choice == "2")
            elif choice == "3":
                args = manage_recipe()
            elif choice == "4":
                kind = ask_choice("Input", ("Recipe", "Package"), 1)
                args = ["verify", ask_path("Package file")] if kind == "Package" else [
                    "validate", ask_path("Recipe file", "recipe.json"), *signing()]
            elif choice == "5":
                kind = ask_choice("Operation", ("Package inputs", "Build native inputs"), 1)
                if kind == "Build native inputs":
                    recipe = ask_path("Native build recipe")
                    profiles = ask_path("Build profiles file")
                    if ask("Build tasks execute tools with your privileges. Type BUILD to authorize") != "BUILD":
                        raise Back()
                    args = ["build", recipe, profiles, "--authorize-build"]
                else:
                    recipe = ask_path("Recipe file", "recipe.json")
                    args = ["pack", recipe, ask_path("Output package", str(Path(recipe).with_suffix(".isep"))), *signing()]
            elif choice == "6":
                print("  Create or convert first, then review every license and file in the recipe.\n"
                      "  Validate the recipe and pack it. In Marketplace, review the package before installing.\n"
                      "  A private seed file contains 64 hexadecimal digits. Type :back to cancel a prompt.\n")
                try:
                    run_cli(["--help"])
                except SystemExit:
                    pass
                continue
            else:
                print("  Choose a listed option.")
                continue
            if args:
                run_cli([*compiler_option(), *args])
        except (Back, KeyboardInterrupt):
            print("\n  Cancelled. Returning to the menu.")
        except (OSError, ValueError, KeyError, TypeError) as error:
            print(f"\n  ISEP: {error}", file=sys.stderr)
        except SystemExit:
            print("  Check the input and try again.")
        except EOFError:
            return 0


if __name__ == "__main__":
    try:
        sys.exit(run_cli(sys.argv[1:]) if len(sys.argv)>1 else menu())
    except KeyboardInterrupt:
        sys.exit(130)
