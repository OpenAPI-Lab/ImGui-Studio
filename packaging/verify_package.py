import argparse
from configparser import ConfigParser
import hashlib
import os
from pathlib import Path
import plistlib
from shutil import copyfile, which
import subprocess
import tempfile
from zipfile import ZipFile


SOURCE_ROOT = Path(__file__).resolve().parents[1]
ISFS_MIME = "application/vnd.imguistudio.isfs"
ISFS_UTI = "org.imguistudio.isfs"
ISFS_FIXTURE = SOURCE_ROOT / "tests/fixtures/isfs/minimal.isfs"


def run(*args, env=None, cwd=None, capture=False, timeout=30):
    return subprocess.run(
        args, check=True, env=env, cwd=cwd, text=True, timeout=timeout,
        stdout=subprocess.PIPE if capture else None,
    )


def check_sha256(artifact):
    expected = artifact.with_name(artifact.name + ".sha256").read_text().split()[0]
    digest = hashlib.sha256()
    with artifact.open("rb") as source:
        for block in iter(lambda: source.read(65536), b""):
            digest.update(block)
    if digest.hexdigest() != expected.lower():
        raise RuntimeError(f"SHA-256 mismatch for {artifact.name}")


def check_licenses(doc_root, project_notice):
    source_license = SOURCE_ROOT / "LICENSE"
    if (doc_root / project_notice).read_text() != source_license.read_text():
        raise RuntimeError("The packaged project license differs from the repository license.")
    roots = {
        "Dear-ImGui.txt": "licenses/Dear-ImGui.txt",
        "GLFW.md": "licenses/GLFW.md",
        "imgui-knobs.txt": "imgui-knobs/LICENSE",
        "nlohmann-json.txt": "nlohmann/LICENSE.MIT",
        "PicoSHA2.txt": "licenses/PicoSHA2.txt",
        "stb.txt": "licenses/stb.txt",
        "Tabler-Icons.txt": "tabler-icons/LICENSE",
        "Inter-OFL.txt": "inter/OFL.txt",
    }
    for name in ("INDEX.md", "CC-BY-4.0.txt", "Dear-ImGui-OpenGL-loader.txt",
                 "Dear-ImGui-stb.txt", "GLFW-Wayland-Protocols.txt", "ProggyClean.txt"):
        roots[name] = f"licenses/{name}"
    for name in ("tree-sitter", "tree-sitter-c", "tree-sitter-cpp", "tree-sitter-c-sharp",
                 "tree-sitter-java", "tree-sitter-rust", "tree-sitter-python"):
        notice = f"tree-sitter/{name}.txt"
        roots[notice] = notice
    for name, path in roots.items():
        installed = doc_root / "third-party" / name
        source = SOURCE_ROOT / "third_party" / path
        if not installed.is_file() or installed.read_text(encoding="utf-8") != source.read_text(encoding="utf-8"):
            raise RuntimeError(f"Missing or altered dependency notice: {name}.")


def check_no_git_metadata(paths):
    for path in paths:
        if any(part.casefold() == ".git" for part in Path(path).parts):
            raise RuntimeError(f"Package contains Git metadata: {path}")


def check_documentation(doc_root):
    entry_points = (
        "README.md", "README.es.md", "CHANGELOG.md", "CHANGELOG.es.md",
        "docs/images/screenshots/welcome.webp", "docs/images/screenshots/designer.webp",
        "docs/images/screenshots/ide.webp", "docs/images/screenshots/marketplace.webp",
        "CONTRIBUTING.md", "CONTRIBUTING.es.md", "SECURITY.md", "SECURITY.es.md",
        "include/imguistudio/localization/studio_locale_strings.inc", "examples/barra-y-lienzo-libre.json",
        "examples/tarjeta-de-proceso.widget.json", "examples/estado-y-progreso.json",
        "examples/barra-de-titulo.json", "examples/vulkan-imagenes.json",
    )
    files = [SOURCE_ROOT / name for name in entry_points]
    files.extend((SOURCE_ROOT / "docs").rglob("*.md"))
    files.extend(path for path in (SOURCE_ROOT / "examples/title-bar-action").iterdir()
                 if path.suffix in (".md", ".hpp"))
    for source in sorted(files):
        relative = source.relative_to(SOURCE_ROOT)
        installed = doc_root / relative
        if not installed.is_file() or installed.read_bytes() != source.read_bytes():
            raise RuntimeError(f"Packaged documentation is missing or outdated: {relative.as_posix()}")
    print(f"Verified {len(files)} installed documentation and example files.")


def start_editor(executable, env=None, *, document=None):
    args = ["--smoke-test"]
    if document is not None:
        args.extend(("--open", str(document)))
    result = run(str(executable), *args, env=env, cwd=executable.parent, capture=True)
    print(result.stdout, end="")
    if "Native GLFW/Vulkan startup and three presented editor frames" not in result.stdout:
        raise RuntimeError("The packaged editor did not report a successful graphical smoke test.")
    if document is not None and "Opened the launch document" not in result.stdout:
        raise RuntimeError("The packaged editor did not open the document passed at startup.")


def check_macos_document_types(info_plist):
    with info_plist.open("rb") as source:
        plist = plistlib.load(source)
    document, = plist["CFBundleDocumentTypes"]
    types = {item["UTTypeIdentifier"]: item for item in plist["UTExportedTypeDeclarations"]}
    tags = types[ISFS_UTI]["UTTypeTagSpecification"]
    if (document["CFBundleTypeRole"] != "Editor" or document["LSHandlerRank"] != "Alternate"
            or document["LSItemContentTypes"] != [ISFS_UTI]
            or tags["public.filename-extension"] != ["isfs"] or tags["public.mime-type"] != ISFS_MIME):
        raise RuntimeError("The macOS bundle does not declare ISFS as a document type.")
    icon = info_plist.parent / "Resources" / document["CFBundleTypeIconFile"]
    if not icon.is_file():
        raise RuntimeError("The macOS document icon is missing.")


def check_windows_gui(executable):
    # The Subsystem field has the same offset in PE32 and PE32+.
    with executable.open("rb") as image:
        if image.read(2) != b"MZ":
            raise RuntimeError("Expected a Windows executable.")
        image.seek(0x3C)
        pe_offset = int.from_bytes(image.read(4), "little")
        image.seek(pe_offset)
        if image.read(4) != b"PE\0\0":
            raise RuntimeError("Invalid PE header.")
        image.seek(pe_offset + 24 + 68)
        if int.from_bytes(image.read(2), "little") != 2:
            raise RuntimeError("The editor must use the Windows GUI subsystem.")


def verify_zip(artifact, workspace):
    stage = workspace / "zip"
    stage.mkdir()
    with ZipFile(artifact) as archive:
        check_no_git_metadata(archive.namelist())
        archive.extractall(stage)
    candidates = list(stage.rglob("imgui_studio.exe"))
    if len(candidates) != 1:
        raise RuntimeError("Expected one Windows editor executable.")
    executable = candidates[0]
    doc_root = executable.parent.parent / "share/doc/ImGuiStudioNative"
    check_licenses(doc_root, "LICENSE.txt")
    check_documentation(doc_root)
    from windows_runtime_licenses import verify as verify_windows_runtime
    verify_windows_runtime(executable.parent, doc_root / "third-party")
    if (doc_root / "third-party/NSIS.txt").read_bytes() != (SOURCE_ROOT / "third_party/licenses/NSIS.txt").read_bytes():
        raise RuntimeError("Incorrect NSIS installer notice.")
    check_windows_gui(executable)
    windows_dlls = {"kernel32.dll", "user32.dll", "opengl32.dll", "advapi32.dll", "shell32.dll", "bcrypt.dll"}
    if any(dll.name.lower() in windows_dlls for dll in executable.parent.glob("*.dll")):
        raise RuntimeError("The archive includes Windows system DLLs.")
    env = os.environ.copy()
    system_root = Path(os.environ["SystemRoot"])
    env["PATH"] = os.pathsep.join(map(str, (system_root / "System32", system_root)))
    document = workspace / "Proyecto café.ISFS"
    copyfile(ISFS_FIXTURE, document)
    start_editor(executable, env=env, document=document)


def check_linux_association(desktop, definition, workspace):
    entries = ConfigParser(interpolation=None)
    entries.read(desktop, encoding="utf-8")
    entry = entries["Desktop Entry"]
    if entry["Exec"] != "imgui_studio %f" or ISFS_MIME not in entry["MimeType"].split(";"):
        raise RuntimeError("The desktop entry cannot open ISFS document arguments.")

    # Use native shared-mime-info tools against a scratch database, never the
    # installed user's XDG preferences.
    data = workspace / "xdg"
    definitions = data / "mime/packages"
    definitions.mkdir(parents=True)
    copyfile(definition, definitions / definition.name)
    validator = which("desktop-file-validate")
    if validator:
        run(validator, str(desktop))
    run("update-mime-database", str(data / "mime"))
    env = os.environ.copy()
    env["XDG_DATA_HOME"] = str(data)
    env["XDG_DATA_DIRS"] = str(data)
    named = workspace / "Proyecto café.ISFS"
    magic = workspace / "project-by-signature"
    copyfile(ISFS_FIXTURE, named)
    copyfile(ISFS_FIXTURE, magic)
    for test in (named, magic):
        details = run("gio", "info", "-a", "standard::content-type", str(test), env=env, capture=True).stdout
        if f"standard::content-type: {ISFS_MIME}" not in details:
            raise RuntimeError(f"Linux MIME detection failed for {test.name}.")
    return named


def verify_deb(artifact, workspace, dpkg, dpkg_deb, fakeroot, require_libsecret):
    package = run(dpkg_deb, "-f", str(artifact), "Package", capture=True).stdout.strip()
    if package != "imgui-studio":
        raise RuntimeError(f"Unexpected Debian package: {package}")
    if require_libsecret:
        depends = run(dpkg_deb, "-f", str(artifact), "Depends", capture=True).stdout.strip()
        if "libsecret-1-0 (>= 0.19.1)" not in map(str.strip, depends.split(",")):
            raise RuntimeError("The DEB with Secret Service support must depend on libsecret-1-0 (>= 0.19.1).")
    control = workspace / "control"
    run(dpkg_deb, "-e", str(artifact), str(control))
    for script in ("preinst", "postinst", "prerm", "postrm", "config", "triggers"):
        if (control / script).exists():
            raise RuntimeError(f"The isolated package test cannot run maintainer scripts: {script}")
    root = workspace / "deb"
    database = root / "var/lib/dpkg"
    database.mkdir(parents=True)
    options = (
        fakeroot, dpkg, f"--root={root}", f"--admindir={database}",
        f"--log={workspace / 'dpkg.log'}", "--force-not-root", "--no-triggers",
    )
    run(*options, "--force-depends", "--install", str(artifact))
    payload = (
        root / "usr/bin/imgui_studio",
        root / "usr/share/applications/imgui-studio.desktop",
        root / "usr/share/icons/hicolor/256x256/apps/imgui-studio.png",
        root / "usr/share/mime/packages/imgui-studio-isfs.xml",
        root / "usr/share/icons/hicolor/256x256/mimetypes/application-vnd.imguistudio.isfs.png",
    )
    if not all(file.is_file() for file in payload):
        raise RuntimeError("The installed package is missing application files.")
    check_no_git_metadata(path.relative_to(root) for path in root.rglob("*"))
    doc_root = root / "usr/share/doc/imgui-studio"
    check_licenses(doc_root, "copyright")
    check_documentation(doc_root)
    document = check_linux_association(payload[1], payload[3], workspace)
    start_editor(payload[0], document=document)
    run(*options, "--remove", package)
    if any(file.exists() for file in payload):
        raise RuntimeError("The package did not remove all application files.")
    if doc_root.exists() and any(path.is_file() for path in doc_root.rglob("*")):
        raise RuntimeError("The package did not remove all documentation files.")


def main():
    parser = argparse.ArgumentParser()
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--build", type=Path)
    source.add_argument("--artifact", type=Path, help="Verify an existing package and its .sha256 file.")
    parser.add_argument("--cpack")
    parser.add_argument("--config", default="")
    parser.add_argument("--format", choices=("ZIP", "DEB"), required=True)
    parser.add_argument("--dpkg")
    parser.add_argument("--dpkg-deb")
    parser.add_argument("--fakeroot")
    parser.add_argument("--require-libsecret", action="store_true", help="Check the DEB dependency for Secret Service.")
    args = parser.parse_args()
    extension = f".{args.format.lower()}"
    if args.build and not args.cpack:
        parser.error("--build requires --cpack.")
    if args.format == "DEB" and not all((args.dpkg, args.dpkg_deb, args.fakeroot)):
        parser.error("DEB verification requires --dpkg, --dpkg-deb and --fakeroot.")
    if args.require_libsecret and args.format != "DEB":
        parser.error("--require-libsecret requires --format DEB.")

    artifact = args.artifact.resolve() if args.artifact else None
    if artifact and (not artifact.is_file() or artifact.suffix.lower() != extension):
        parser.error(f"--artifact must name an existing {extension} file.")
    workspace_parent = artifact.parent if artifact else args.build.resolve()
    with tempfile.TemporaryDirectory(prefix="package-test-", dir=workspace_parent) as path:
        workspace = Path(path)
        if artifact is None:
            command = [args.cpack, "--config", str(workspace_parent / "CPackConfig.cmake"),
                       "-G", args.format, "-B", str(workspace)]
            if args.config:
                command.extend(("-C", args.config))
            run(*command, timeout=90)
            artifacts = list(workspace.glob(f"*{extension}"))
            if len(artifacts) != 1:
                raise RuntimeError(f"Expected one {args.format} artifact, found {len(artifacts)}.")
            artifact = artifacts[0]
        check_sha256(artifact)
        if args.format == "ZIP":
            verify_zip(artifact, workspace)
        else:
            verify_deb(artifact, workspace, args.dpkg, args.dpkg_deb, args.fakeroot, args.require_libsecret)


if __name__ == "__main__":
    main()
