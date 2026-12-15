"""Exercise the public CLI with authored inputs and the independent stage 1 fixtures."""
import hashlib
import json
import pathlib
import struct
import subprocess
import sys
import tempfile

EXE, FIXTURES = map(pathlib.Path, sys.argv[1:])
SEED = hashlib.sha256(b"ISEP compiler acceptance test only").hexdigest() + "\n"
NEXT_SEED = hashlib.sha256(b"ISEP compiler rotated acceptance test only").hexdigest() + "\n"


def cli(*args, seed=None, error=None):
    result = subprocess.run([str(EXE), *map(str, args)], input=seed, text=True,
                            encoding="utf-8", capture_output=True, check=False)
    if error is not None:
        assert result.returncode == 1, (args, result.returncode, result.stderr)
        assert json.loads(result.stderr)["code"] == error, result.stderr
        return None
    assert result.returncode == 0, (args, result.stderr)
    return json.loads(result.stdout)


def put_json(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False), encoding="utf-8")


def manifest(data):
    return json.loads(data[192:192 + struct.unpack_from("<Q", data, 40)[0]])


def requirement(publisher, package, version, **other):
    return {"publisherId": publisher, "id": package, "versionRange": version,
            "role": "design", "optional": False, **other}


def candidate(file, info, **other):
    return {"file": file.name, "manifestSha256": info["manifestSha256"],
            "origin": "test", "channel": "stable", **other}


def main(directory):
    g0 = (FIXTURES / "G0.isep").read_bytes()
    model = manifest(g0)
    independent = ["G0", "G1", "G2", "G3", "G4", "G5", "G6", "G7"]
    for name in independent:
        assert cli("verify-all", FIXTURES / f"{name}.isep")["verified"]
    cli("verify-all", FIXTURES / "G8.isep", error="Revoked")

    # Data comes from independent fixtures. Extra text tests actual compression and opaque data.
    files = [("LICENSE.txt", 2728, 3804, "c"), ("empty.bin", 3804, 3804, "a"),
             ("logo.png", 3804, 3872, "c"), ("widget.json", 3872, 4082, "d")]
    assignments = []
    for name, first, last, group in files:
        (directory / name).write_bytes(g0[first:last])
        assignments.append({"path": name, "source": name, "group": group})
    text = b"".join(hashlib.sha256(str(i).encode()).hexdigest().encode() * 3 for i in range(400))
    (directory / "notes.txt").write_bytes(text)
    assignments.append({"path": "notes.txt", "source": "notes.txt", "group": "c"})
    publisher = cli("identity-key", "--sign-stdin", seed=SEED)["developerId"]
    model["publisher"]["id"] = publisher
    model["extensions"] = {"org.example.badge": {"color": "azul", "list": [2, 1]}}
    model["contributions"][0]["extensions"] = {"org.example.badge": "component"}
    model["contributions"][0]["capabilities"] = ["widget.design", "widget.preview"]
    model["variants"] = [{"id": "portable", "role": "data", "scope": "host",
                          "arch": "any", "os": "any", "fileSetIds": ["a"]}]
    model["contributions"][0]["variantIds"] = ["portable"]
    recipe = {"redistributionReviewed": True, "files": assignments, "manifest": model}
    recipe_path = directory / "recipe.json"

    def build(filename, error=None, seed=SEED):
        dest = directory / filename
        put_json(recipe_path, recipe)
        args = ["assemble", recipe_path, dest]
        if seed is not None:
            args.append("--sign-stdin")
        return dest, cli(*args, seed=seed, error=error)

    first, a = build("a.isep")
    recipe["files"].reverse()
    model["contributions"][0]["capabilities"].reverse()
    second, b = build("b.isep")
    assert first.read_bytes() == second.read_bytes()
    assert a == b and a["sha256"] == hashlib.sha256(first.read_bytes()).hexdigest()
    print("reproducible SHA-256", a["sha256"])
    packed = first.read_bytes()
    index_offset = struct.unpack_from("<Q", packed, 48)[0]
    assert 1 in [struct.unpack_from("<H", packed, index_offset + i * 112 + 12)[0]
                 for i in range(a["entries"])]
    assert cli("verify-all", first)["signer"] == publisher[4:]
    assert cli("validate", recipe_path, "--sign-stdin", seed=SEED) == a
    build("a.isep", error="IoFailure")
    assert first.read_bytes() == packed
    contaminated = directory / "corrupt.isep"
    modified = bytearray(packed)
    logo_offset = struct.unpack_from("<Q", packed, index_offset + 2 * 112 + 16)[0]
    modified[logo_offset] ^= 1
    contaminated.write_bytes(modified)
    cli("verify-all", contaminated, error="IntegrityFailure")

    recipe["base"] = first.name
    model["version"] = "1.0.1"
    edition, edition_info = build("edition.isep")
    assert a["sha256"] != edition_info["sha256"]
    assert manifest(edition.read_bytes())["extensions"] == model["extensions"]
    old = model.pop("extensions")
    invalid, _ = build("lost.isep", error="InvalidManifest")
    assert not invalid.exists()
    model["extensions"] = old
    build("unsigned.isep", error="InvalidManifest", seed=None)
    del recipe["base"]
    model["invented"] = 1
    build("unknown.isep", error="InvalidManifest")
    del model["invented"]
    license_assignment = next(item for item in assignments if item["path"] == "LICENSE.txt")
    license_assignment["source"] = "../LICENSE.txt"
    build("outside.isep", error="UnsafePath")
    license_assignment["source"] = "LICENSE.txt"

    # Generate a rotation proof with the CLI and verify the reissued artifact in the reader.
    incoming = cli("identity-key", "--sign-stdin", seed=NEXT_SEED)
    body = {"developerId": publisher, "sequence": 1, "previousHash": "0" * 64,
            "action": "rotate-root", "publicKey": incoming["publicKey"], "packageIds": []}
    proof_path = directory / "body.json"
    put_json(proof_path, body)
    model["publisher"]["proofs"] = [cli("identity-record", proof_path, "--sign-stdin",
                                        seed=SEED + NEXT_SEED)]
    recipe["base"] = edition.name
    model["version"] = "1.0.2"
    rotated, rotated_info = build("rotated.isep", seed=NEXT_SEED)
    assert cli("verify-all", rotated)["signer"] == rotated_info["signer"] == incoming["developerId"][4:]
    del model["publisher"]["proofs"]
    del recipe["base"]

    # Backtrack from the largest version. Its missing transitive dependency causes fallback.
    model["id"] = "org.example.leaf"
    model["version"] = "1.0.0"
    leaf, li = build("leaf.isep")
    model["id"] = "org.example.middle"
    model["dependencies"]["packages"] = [requirement(publisher, "org.example.leaf", "1.0.0")]
    medium, mi = build("middle.isep")
    model["version"] = "2.0.0"
    model["dependencies"]["packages"][0]["id"] = "org.example.missing"
    bad_choice, bi = build("middle-2.isep")
    model["id"] = "org.example.top"
    interval = {"min": "1.0.0", "minInclusive": True}
    model["dependencies"]["packages"] = [requirement(publisher, "org.example.middle", interval)]
    request = {"studio": "2.0.0-alpha", "os": "windows", "arch": "x86-64", "channels": ["stable"],
               "packages": [candidate(x, y) for x, y in [(leaf, li), (medium, mi), (bad_choice, bi)]]}
    recipe["resolution"] = request
    top, ti = build("top.isep")
    assert {p["version"] for p in ti["lock"]["packages"] if p["id"] == "org.example.middle"} == {"1.0.0"}
    assert next(c for k, c in ti["lock"]["contributions"].items() if k.endswith("top#demo"))[
        "variants"]["design"] == ["portable"]
    recipe["lock"] = ti["lock"]
    same, si = build("top-repeated.isep")
    assert same.read_bytes() == top.read_bytes() and ti == si
    del recipe["lock"]
    del recipe["resolution"]

    request["packages"].append(candidate(top, ti))
    request["roots"] = [requirement(publisher, "org.example.top", "2.0.0")]
    request_path = directory / "resolve.json"
    put_json(request_path, request)
    plan = cli("resolve", request_path)
    assert len(plan["packages"]) == 3
    request["pins"] = [{"publisherId": publisher, "id": "org.example.middle",
                        "manifestSha256": bi["manifestSha256"]}]
    put_json(request_path, request)
    cli("resolve", request_path, error="DependencyConflict")
    del request["pins"]

    # Missing capability on an optional contribution only blocks a plan that requires it.
    model["id"], model["version"] = "org.example.optional", "1.0.0"
    model["dependencies"]["packages"] = []
    component = model["contributions"][0]
    component["optional"] = True
    component["requirements"]["features"] = ["feature.missing"]
    optional, oi = build("optional.isep")
    request["packages"] = [candidate(optional, oi)]
    request["roots"] = [requirement(publisher, model["id"], model["version"])]
    put_json(request_path, request)
    assert cli("resolve", request_path)["packages"]
    request["roots"][0]["contributionId"] = "demo"
    put_json(request_path, request)
    cli("resolve", request_path, error="UnsupportedVariant")
    optional_dependency = requirement(publisher, model["id"], model["version"], contributionId="demo")
    component["optional"] = False
    component["requirements"]["features"] = []
    model["id"] = "org.example.bridge"
    model["dependencies"]["packages"] = [optional_dependency]
    bridge, bridge_info = build("bridge.isep")
    model["id"] = "org.example.root"
    model["dependencies"]["packages"] = [requirement(publisher, "org.example.bridge", "1.0.0")]
    root, root_info = build("root.isep")
    request["packages"] += [candidate(bridge, bridge_info), candidate(root, root_info)]
    request["roots"] = [requirement(publisher, model["id"], model["version"])]
    put_json(request_path, request)
    cli("resolve", request_path, error="UnsupportedVariant")
    request["features"] = ["feature.missing"]
    put_json(request_path, request)
    assert len(cli("resolve", request_path)["packages"]) == 3

    model["id"] = "org.example.cycle-a"
    model["dependencies"]["packages"] = [requirement(publisher, "org.example.cycle-b", "1.0.0")]
    ca, cai = build("cycle-a.isep")
    model["id"] = "org.example.cycle-b"
    model["dependencies"]["packages"] = [requirement(publisher, "org.example.cycle-a", "1.0.0")]
    cb, cbi = build("cycle-b.isep")
    request["packages"] = [candidate(ca, cai), candidate(cb, cbi)]
    request["roots"] = [requirement(publisher, model["id"], model["version"])]
    put_json(request_path, request)
    cli("resolve", request_path, error="DependencyConflict")
    request["packages"][0]["manifestSha256"] = "0" * 64
    put_json(request_path, request)
    cli("resolve", request_path, error="IntegrityFailure")

    model["dependencies"]["packages"] = []
    model["dependencies"]["external"] = [{"id": "sample", "requirement": "1.0", "role": "design",
                                           "supply": "user-managed"}]
    model["permissions"] = [{"id": "project.read", "purpose": "Read approved project data",
                              "scope": "project", "required": True}]
    package, info = build("external.isep")
    request["packages"] = [candidate(package, info)]
    put_json(request_path, request)
    cli("resolve", request_path, error="PermissionDenied")
    request["permissions"] = ["project.read@project"]
    put_json(request_path, request)
    cli("resolve", request_path, error="MissingExternal")
    request["external"] = {"sample": "1.0"}
    put_json(request_path, request)
    assert cli("resolve", request_path)["packages"]
    assert not list(directory.glob("*.isep-work"))


with tempfile.TemporaryDirectory(prefix="extension-compiler-", dir=pathlib.Path.cwd()) as temp:
    main(pathlib.Path(temp))
