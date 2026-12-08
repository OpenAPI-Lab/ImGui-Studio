"""Install and verify the legal files for the Windows binary payload."""

import argparse
import hashlib
import json
from pathlib import Path
import shutil
from zipfile import ZipFile


SOURCE_ROOT = Path(__file__).resolve().parents[1]
NOTICE_ROOT = SOURCE_ROOT / "third_party/licenses"
WINDOWS_LEDGER = NOTICE_ROOT / "windows-runtime.json"
SOURCE_MIRROR = "https://repo.msys2.org/mingw/sources/"


def digest(path):
    sha256 = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            sha256.update(block)
    return sha256.hexdigest()


def package_metadata(database, entry):
    path = database / f"{entry['package']}-{entry['version']}"
    fields = dict(field.split("\n", 1) for field in
                  (path / "desc").read_text(encoding="utf-8").strip().split("\n\n"))
    if fields.get("%NAME%") != entry["package"] or fields.get("%VERSION%") != entry["version"]:
        raise RuntimeError(f"Review the MSYS2 licensing record for {entry['package']}.")
    return path


def stage(binary_dir, notices, asset, msys_bin, custom):
    ledger = json.loads(WINDOWS_LEDGER.read_text(encoding="utf-8"))
    dlls = {dll: component for component, entry in ledger.items() for dll in entry["dlls"]}
    staged = []
    for dll in sorted(binary_dir.glob("*.dll")):
        name = dll.name.lower()
        if msys_bin:
            if name not in dlls:
                raise RuntimeError(f"Review the MSYS2 notices and source for the new runtime {name}.")
            component = dlls[name]
            entry = ledger[component]
            package = package_metadata(msys_bin.parents[1] / "var/lib/pacman/local", entry)
            member = f"{msys_bin.parent.name}/bin/{name}"
            if member not in (package / "files").read_text(encoding="utf-8").splitlines():
                raise RuntimeError(f"{entry['package']} does not own {member}.")
            if digest(dll) != digest(msys_bin / name):
                raise RuntimeError(f"The packaged {name} differs from the reviewed MSYS2 installation.")
            origin = SOURCE_ROOT / "third_party/libidn2-notices" if component == "libidn2" else NOTICE_ROOT / "windows" / component
            names = entry["notices"]
        else:
            component = name
            entry = {}
            origin = custom / name if custom else None
            names = sorted(file.relative_to(origin).as_posix() for file in origin.rglob("*")
                           if file.is_file()) if origin else []
            if not names:
                raise RuntimeError(f"Supply reviewed redistribution notices for {name} in STUDIO_WINDOWS_RUNTIME_NOTICES.")
        for filename in names:
            destination = notices / component / filename
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(origin / filename, destination)
        row = {"binary": name, "component": component, "sha256": digest(dll),
               "notices": [f"{component}/{filename}" for filename in names]}
        if "version" in entry:
            row["version"] = entry["version"]
        if "source" in entry:
            row["source"] = entry["source"]
        staged.append(row)
    notices.mkdir(parents=True, exist_ok=True)
    manifest = {"source_asset": asset, "dlls": staged}
    (notices / "Windows-Runtime.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    sources = {row["component"]: row["source"]["file"] for row in staged if "source" in row}
    if sources:
        lines = ["Corresponding sources / Código fuente correspondiente", "",
                 "ImGui Studio Releases: https://github.com/OpenAPI-Lab/ImGui-Studio/releases",
                 f"Look next to this binary release for / Junto al binario de esta versión: {asset}", "",
                 "The packages also come from / Los paquetes también proceden de:"]
        lines.extend(f"{component}: {SOURCE_MIRROR}{filename}" for component, filename in sorted(sources.items()))
        lines.extend(["", "The archive contains the upstream source and MSYS2 recipes and patches.",
                      "El archivo contiene el código original, las recetas de MSYS2 y sus parches.", ""])
        (notices / "Corresponding-Source.txt").write_text("\n".join(lines), encoding="utf-8")


def verify(binary_dir, notices):
    manifest = json.loads((notices / "Windows-Runtime.json").read_text(encoding="utf-8"))
    ledger = json.loads(WINDOWS_LEDGER.read_text(encoding="utf-8"))
    rows = {row["binary"]: row for row in manifest["dlls"]}
    dlls = {dll.name.lower(): dll for dll in binary_dir.glob("*.dll")}
    if rows.keys() != dlls.keys():
        raise RuntimeError("The Windows license index does not match the packaged DLLs.")
    for name, file in dlls.items():
        row = rows[name]
        if digest(file) != row["sha256"] or not row["notices"]:
            raise RuntimeError(f"Incorrect runtime inventory for {name}.")
        entry = ledger.get(row["component"])
        if entry and (row["version"] != entry["version"] or row.get("source") != entry.get("source") or
                      row["notices"] != [f"{row['component']}/{file}" for file in entry["notices"]]):
            raise RuntimeError(f"Incorrect license coverage for {name}.")
        for path in row["notices"]:
            installed = notices / path
            if not installed.is_file() or installed.stat().st_size == 0:
                raise RuntimeError(f"Missing runtime license {path}.")
            if entry:
                origin = SOURCE_ROOT / "third_party/libidn2-notices" if row["component"] == "libidn2" else NOTICE_ROOT / "windows" / row["component"]
                source = origin / Path(path).relative_to(row["component"])
                if digest(installed) != digest(source):
                    raise RuntimeError(f"Modified runtime license {path}.")
    if any("source" in row for row in rows.values()):
        instructions = (notices / "Corresponding-Source.txt").read_text(encoding="utf-8")
        if manifest["source_asset"] not in instructions:
            raise RuntimeError("The package lacks the corresponding source directions.")
    return manifest


def bundle(manifest, cache, output):
    sources = {row["source"]["file"]: row["source"]["sha256"] for row in manifest["dlls"] if "source" in row}
    if not sources:
        raise RuntimeError("The installed runtime inventory has no corresponding sources.")
    for filename, sha256 in sorted(sources.items()):
        if Path(filename).name != filename or not (cache / filename).is_file() or digest(cache / filename) != sha256:
            raise RuntimeError(f"Missing or incorrect corresponding source: {SOURCE_MIRROR}{filename}")
    output.mkdir(parents=True, exist_ok=True)
    package = output / Path(manifest["source_asset"]).name
    with ZipFile(package, "w") as archive:
        for filename in sorted(sources):
            archive.write(cache / filename, filename)
    package.with_suffix(".zip.sha256").write_text(f"{digest(package)}  {package.name}\n", encoding="ascii")
    print(package)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="mode", required=True)
    install = commands.add_parser("stage")
    install.add_argument("--bin", type=Path, required=True)
    install.add_argument("--notices", type=Path, required=True)
    install.add_argument("--asset", required=True)
    install.add_argument("--msys-bin", type=lambda path: Path(path) if path else None)
    install.add_argument("--custom", type=lambda path: Path(path) if path else None)
    source = commands.add_parser("bundle")
    source.add_argument("--manifest", type=Path, required=True)
    source.add_argument("--cache", type=Path, required=True)
    source.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.mode == "stage":
        stage(args.bin, args.notices, args.asset, args.msys_bin, args.custom)
    else:
        bundle(json.loads(args.manifest.read_text(encoding="utf-8")), args.cache, args.output)


if __name__ == "__main__":
    main()
