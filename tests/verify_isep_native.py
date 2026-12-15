"""Build C and C++ widgets with the public CLI. Never use a developer's key."""
import json
import os
from pathlib import Path
import secrets
import struct
import subprocess
import sys
import tempfile

cli, runner, cc, cxx = map(Path, sys.argv[1:5])
tests = Path(__file__).resolve().parent
system = "windows" if os.name == "nt" else "linux"
seed = secrets.token_hex(32) + "\n"


def run(*args, sign=False, fail=False):
    cmd = [cli, *args] + (["--sign-stdin"] if sign else [])
    p = subprocess.run(cmd, input=seed if sign else "", text=True, capture_output=True, timeout=100)
    if fail:
        assert p.returncode == 1, p.stdout
        return json.loads(p.stderr)
    assert p.returncode == 0, p.stderr
    return json.loads(p.stdout)


def write(path, value):
    path.write_text(json.dumps(value, sort_keys=True, separators=(",", ":")), encoding="utf8")


def build(folder, lang, variant=""):
    bad = bool(variant and variant != "TEST_MINOR 1")
    src = "widget." + lang
    code = (tests/"isep_reverse.c").read_text()
    (folder/src).write_text(("#define "+variant+"\n" if variant else "") + code)
    profile = folder/"profiles.json"
    compiler = cc if lang == "c" else cxx
    write(profile, dict(schemaVersion=1, activeProfile="native", profiles=[
        dict(id="native", name="Native", settings=dict(configuration="Release", compiler=str(compiler)))]))
    recipe = folder/"build.json"
    write(recipe, dict(source=src, profile="native", output="module.bin", include=str(tests.parent/"include"),
                       os=system, arch="x86-64", runtime="freestanding", sdk="isep-1.0"))
    assert subprocess.run([cli, "build", recipe, profile], capture_output=True).returncode == 2
    assert not (folder/"module.bin").exists()
    report = run("build", recipe, profile, "--authorize-build")
    assert report["inspected"] and not report["executed"]
    raw = (tests/"fixtures/isep/G0.isep").read_bytes()
    m = json.loads(raw[192:192+struct.unpack_from("<Q", raw, 40)[0]])
    m["publisher"]["id"] = run("identity-key", sign=True)["developerId"]
    m.update(name="Reverse slider", description="Independent SDK widget", id="org.example.reverse",
             provenance=report, platforms=[system], architectures=["x86-64"])
    abi = dict(major=1, minimumMinor=0)
    m["fileSets"].append(dict(id="mod", role="module", ranges=[]))
    m["variants"] = [dict(id="desktop", role="studio-module", scope="host", os=system, arch="x86-64",
                          runtime="freestanding", abi=abi, fileSetIds=["mod"], entry="module.bin")]
    c = m["contributions"][0]
    c.update(id="reverse", name="Reverse", activation=dict(mode="sdk-module", reload="deferred"),
             variantIds=["desktop"], capabilities=["widget.design","widget.preview"])
    if variant=="TEST_RELOAD":
        c["activation"].update(reload="generation", stateSchema=1)
    m["capabilities"] = c["capabilities"]
    c["requirements"]["extensionAbi"] = abi
    c["permissions"] = [dict(id=key, purpose="Interactive slider", required=True,
                             scope="project" if key=="native.execute" else "instance")
                        for key in ["native.execute","host.widget.draw","host.widget.input"]]
    d = json.loads(raw[3872:4082])
    d.update(label="Reverse", renderer=dict(kind="sdk", id="isep.reverse_slider"))
    d["export"] = [dict(target="cpp", recipe="isep.reverse_slider", variantIds=[])]
    write(folder/"widget.json", d)
    (folder/"LICENSE.txt").write_bytes(raw[2728:3804])
    (folder/"logo.png").write_bytes(raw[3804:3872])
    large = os.getenv("ISEP_TEST_LARGE_WIDGET") == "1" and variant == "TEST_RELOAD"
    if large:
        import random
        (folder/"empty.bin").write_bytes(random.Random(6).randbytes(17*1024*1024))
    else:
        (folder/"empty.bin").write_bytes(b"")
    files = [dict(source=k, path=k, group=g) for k,g in
             [("LICENSE.txt","c"),("empty.bin","a"),("logo.png","c"),("widget.json","d"),("module.bin","mod")]]
    recipe = folder/"recipe.json"
    write(recipe, dict(manifest=m, files=files, redistributionReviewed=True))
    out = folder/"reverse.isep"
    run("assemble", recipe, out, fail=True)
    result = run("assemble", recipe, out, sign=True)
    assert run("verify-all", out)["signer"]==result["signer"]
    print(lang, result["sha256"], result["bytes"], flush=True)
    if variant=="TEST_RELOAD":
        if large:
            assert out.stat().st_size > 16*1024*1024
            (folder/"empty.bin").write_bytes(b"")
        # A different binary accepts the original capture and emits schema 2.
        (folder/src).write_text("#define TEST_RELOAD\n#define CAPTURE_SCHEMA 2\n"+code)
        build_recipe = folder/"build.json"
        spec = json.loads(build_recipe.read_text())
        spec["output"] = "upgrade.bin"
        write(build_recipe, spec)
        m["provenance"] = run("build", build_recipe, profile, "--authorize-build")
        assert (folder/"upgrade.bin").read_bytes() != (folder/"module.bin").read_bytes()
        files[-1]["source"] = "upgrade.bin"
        c["activation"]["stateSchema"] = 2
        for n in range(1,12):
            m["version"] = f"1.{n}.0"
            write(folder/"upgrade.json",dict(manifest=m,files=files,redistributionReviewed=True))
            run("assemble",folder/"upgrade.json",folder/f"v{n}.isep",sign=True)
        c["activation"]["stateSchema"]=3
        write(folder/"upgrade.json",dict(manifest=m,files=files,redistributionReviewed=True))
        run("assemble",folder/"upgrade.json",folder/"schema.isep",sign=True)
        c["activation"]["stateSchema"] = 2
        m["dependencies"]["packages"] = [dict(id=m["id"],publisherId=m["publisher"]["id"],
            role="design",optional=False,versionRange=dict(min="1.0.0",minInclusive=True))]
        m["id"] = "org.example.consumer"
        write(folder/"consumer.json",dict(manifest=m,files=files,redistributionReviewed=True))
        run("assemble",folder/"consumer.json",folder/"consumer.isep",sign=True)
        if large:
            return
        subprocess.run([runner, out, system],check=True,timeout=100)
        for scenario in ("native", "ok", "candidate", "old", "changed", "old-probe"):
            subprocess.run([runner, out, system, "catalog-" + scenario], check=True, timeout=30)
        for phase in ("observe","publish"):
            assert subprocess.run([runner,out,system,phase],timeout=30).returncode==73
            subprocess.run([runner,out,system,phase,"recover"],check=True,timeout=30)
        return
    if not bad:
        m["version"] = "1.1.0"
        write(folder/"update.json", dict(manifest=m, files=files, redistributionReviewed=True))
        run("assemble", folder/"update.json", folder/"update.isep", sign=True)
    subprocess.run([runner, out, system, "bad" if bad else "good"], check=True, timeout=30)
    if len(sys.argv) > 5:
        return
    (folder/"module.bin").write_bytes(b"bad")
    run("assemble", recipe, folder/"bad.isep", sign=True, fail=True)


if len(sys.argv)>5 and sys.argv[5]=="--reload":
    if len(sys.argv)>6:
        build(Path(sys.argv[6]),"c","TEST_RELOAD")
    else:
        with tempfile.TemporaryDirectory(dir=Path.cwd()) as tmp:
            build(Path(tmp),"c","TEST_RELOAD")
elif len(sys.argv)>5:
    build(Path(sys.argv[5]), "c")
else:
    for language, incompatible in [("c",""),("cpp","TEST_MINOR 1"),("c","TEST_MAJOR 2"),
                                   ("c","TEST_SIZE 24"),("c","TEST_REQUIRED 256"),("c","TEST_DRAW 0")]:
        with tempfile.TemporaryDirectory(dir=Path.cwd()) as tmp:
            build(Path(tmp), language, incompatible)
