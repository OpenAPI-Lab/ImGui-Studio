"""Off-line signed action and generator fixtures using the existing compilers."""
import json
import os
from pathlib import Path
import secrets
import shutil
import struct
import subprocess
import sys
import tempfile

cli, runner, cc, cxx = [str(Path(argument).resolve()) for argument in sys.argv[1:5]]
source = Path(__file__).resolve().parent
system = "windows" if os.name == "nt" else "linux"
seed = secrets.token_hex(32) + "\n"


def command(*args, sign=False):
    result = subprocess.run(
        [cli, *map(str, args), *(["--sign-stdin"] if sign else [])],
        input=seed if sign else "", capture_output=True, text=True, timeout=45
    )
    if result.returncode:
        raise RuntimeError(result.stderr or result.stdout)
    return json.loads(result.stdout)


def write(path, value):
    path.write_text(json.dumps(value, sort_keys=True, separators=(",", ":")), encoding="utf8")


with tempfile.TemporaryDirectory(prefix="i74-", dir=Path.cwd()) as directory:
    folder = Path(directory)
    compiler = folder / "profile.json"
    write(compiler, {"schemaVersion": 1, "activeProfile": "native", "profiles": [
        {"id": "native", "name": "Native", "settings": {"configuration": "Release", "compiler": cc}}
    ]})
    build_recipe = folder / "build.json"
    write(build_recipe, dict(source="action.c", profile="native", output="module.bin",
                            include=str(source.parent / "include"), os=system, arch="x86-64",
                            runtime="freestanding", sdk="isep-1.0"))
    exe = "generator.exe" if os.name == "nt" else "generator"
    subprocess.run([cxx, "-std=c++20", "-O0", "-I", str(source.parent / "third_party"),
                    str(source / "isep_generator.cpp"), "-o", str(folder / exe)], check=True, timeout=45)
    raw = (source / "fixtures/isep/G0.isep").read_bytes()
    manifest = json.loads(raw[192:192 + struct.unpack_from("<Q", raw, 40)[0]])
    publisher = command("identity-key", sign=True)["developerId"]
    manifest["publisher"]["id"] = publisher
    manifest.update(type="extension", name="Independent action and generator",
                    id="org.example.action-generator", platforms=[system], architectures=["x86-64"],
                    capabilities=[])
    manifest["fileSets"].extend([dict(id="mod", role="module", ranges=[]),
                                 dict(id="program", role="executable", ranges=[])])
    abi = {"major": 1, "minimumMinor": 2}
    manifest["variants"] = [
        dict(id="action", role="studio-module", scope="host", os=system, arch="x86-64",
             runtime="freestanding", abi=abi, fileSetIds=["mod"], entry="module.bin"),
        dict(id="driver", role="tool", scope="execution", os=system, arch="x86-64",
             fileSetIds=["program"], entry=exe)
    ]
    base = manifest["contributions"][0]
    action = dict(base, id="status", type="extension", name="Status action", descriptor="action.json",
                  capabilities=[], variantIds=["action"], activation=dict(mode="sdk-module", reload="deferred"))
    action["requirements"] = dict(base["requirements"], extensionAbi=abi, features=["studio.action.v1"])
    action["permissions"] = [dict(id="native.execute", scope="profile", required=True, purpose="Run action")]
    manifest["contributions"] = [action]
    write(folder / "action.json", dict(label="Status action", adapterId="studio.sdk_action", resources={},
                                       options={"scope":"profile"}))
    paths = [("LICENSE.txt","c"),("logo.png","c"),("empty.bin","a"),("action.json","d"),("module.bin","mod"),(exe,"program")]
    for mode in ["interpreted", "compiled"]:
        name = mode + ".json"
        generator = dict(base, id=mode, type="language", name=mode, descriptor=name,
                         capabilities=[], variantIds=["driver"], activation=dict(mode="external-tool", reload="deferred"))
        generator["requirements"] = dict(base["requirements"], features=["studio.generator.v1"])
        generator["permissions"] = [
            dict(id="project.read", scope="project", required=True, purpose="Generate from the project"),
            dict(id="tool.execute", scope="profile", required=True, purpose="Run the generation driver"),
        ]
        manifest["contributions"].append(generator)
        write(folder / name, dict(label=mode, adapterId="studio.generator_process", resources={"program.driver":exe},
                                   options={"mode":mode,"protocol":1,"versionOutput":"ISEP generator fixture 1"}))
        paths.append((name,"d"))
    shutil.copyfile(source.parent / "LICENSE",folder / "LICENSE.txt")
    (folder / "logo.png").write_bytes(raw[3804:3872])
    (folder / "empty.bin").write_bytes(b"")
    authoring = folder / "recipe.json"
    for revision in ([1] if len(sys.argv) > 5 else [1, 2]):
        binary = folder / "module.bin"
        if binary.exists():
            binary.rename(folder / "first-module.bin")
        (folder / "action.c").write_text(
            '#define ACTION_REVISION "'+str(revision)+'"\n' + (source / "isep_action.c").read_text(), encoding="utf8")
        manifest["provenance"] = command("build",build_recipe,compiler,"--authorize-build")
        manifest["version"] = f"1.{revision - 1}.0"
        write(authoring,dict(manifest=manifest,redistributionReviewed=True,
                             files=[dict(source=name,path=name,group=group) for name,group in paths]))
        package = folder / f"r{revision}.isep"
        command("assemble",authoring,package,sign=True)
        command("verify-all",package)
    if len(sys.argv) > 5 and sys.argv[5] != "--long-paths":
        shutil.copyfile(folder/"r1.isep",Path(sys.argv[5]))
    else:
        mode = "--extensions-long-paths" if "--long-paths" in sys.argv[5:] else "--extensions"
        subprocess.run([runner,mode,str(folder/"r1.isep"),str(folder/"r2.isep"),system],
                       cwd=Path.cwd(), check=True, timeout=45)
