"""Inventory DuckStation installations and deploy only to the dedicated development folder."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path, PureWindowsPath
import tempfile
import time
from urllib.error import URLError

ORIGINAL = "duckstation"
DEVELOPMENT = "duckstation-nx"
BINARY = "/switch/duckstation-nx/duckstation.nro"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read_retry(method, path):
    for attempt in range(5):
        try:
            return method(path)
        except (URLError, ConnectionError, TimeoutError) as exc:
            if attempt == 4:
                raise IOError("Could not read " + path) from exc
            time.sleep(2 ** attempt)


def seed(api, archive, source):
    """Seed once from archived test data. Preserve conflicting test saves by origin."""
    manifest = json.loads((archive / "inventory.json").read_text(encoding="utf-8"))
    if not source.startswith("duckstation-nx-test-") or source not in manifest:
        raise ValueError("Select an archived development test installation")
    if any(e["name"].casefold() == DEVELOPMENT for e in api.ls("/switch")["entries"]):
        existing = dict(inventory(api, DEVELOPMENT))
    else:
        existing = {}
    destinations = {}
    def add(folder, rel, destination):
        sha = manifest[folder][rel]
        obj = archive / "objects" / sha
        data = obj.read_bytes()
        if digest(data) != sha:
            raise IOError("Invalid backup for " + rel)
        if rel == "settings.ini":
            # Seed only from an isolated QA configuration, so original account
            # details and writable save locations never enter the test install.
            data = data.replace(b"/switch/duckstation/", b"/switch/duckstation-nx/")
            data = data.replace(("/switch/" + folder + "/").encode(), b"/switch/duckstation-nx/")
        sha = digest(data)
        remote = "/switch/" + DEVELOPMENT + "/" + destination
        if destination in destinations:
            return destinations[destination] == sha
        if destination in existing:
            destinations[destination] = api.hash(remote)
            return destinations[destination] == sha
        with tempfile.NamedTemporaryFile(delete=False) as out:
            path = Path(out.name)
            out.write(data)
        try:
            api.deploy(str(path), remote)
        finally:
            path.unlink(missing_ok=True)
        destinations[destination] = sha
        return True

    for rel in manifest[ORIGINAL]:
        if rel.partition("/")[0] in {"covers", "bios"}:
            add(ORIGINAL, rel, rel)
    # Selected QA settings take priority. Other unique game data remains available
    # in the normal folders where possible, with conflicts kept separately.
    for folder in [source] + sorted(k for k in manifest if k.startswith("duckstation-nx-test-") and k != source):
        for rel in manifest[folder]:
            top = rel.partition("/")[0]
            if rel in {"settings.ini", "playtime.dat"} or top in {
                    "memcards", "savestates", "covers", "bios", "cheats", "screenshots",
                    "gamesettings", "inputprofiles", "shaders", "textures", "offline-achievements"}:
                if not add(folder, rel, rel):
                    if not add(folder, rel, "imported-test-data/" + folder + "/" + rel):
                        raise RuntimeError("Existing migration conflict: " + folder + "/" + rel)
    print("Verified development data files:", len(destinations), flush=True)


def inventory(api, folder, relative=""):
    base = "/switch/" + folder
    for entry in read_retry(api.ls, base + ("/" + relative if relative else ""))["entries"]:
        name = entry["name"]
        if (name in (".", "..") or not name or any(c in name for c in '/\\:\0') or
                PureWindowsPath(name).is_reserved() or name.endswith((".", " "))):
            raise ValueError("Unsupported SD filename in " + base)
        path = relative + "/" + name if relative else name
        if entry["type"] == "dir":
            yield from inventory(api, folder, path)
        elif entry["type"] == "file":
            yield path, entry["size"]
        else:
            raise ValueError("Unrecognized directory entry in " + base)


def snapshot(api, root):
    folders = [e["name"] for e in api.ls("/switch")["entries"] if e["type"] == "dir" and
               (e["name"] in (ORIGINAL, DEVELOPMENT) or e["name"].startswith("duckstation-nx-test-"))]
    objects = root / "objects"
    objects.mkdir(parents=True, exist_ok=True)
    manifest = {}
    for folder in sorted(folders, key=lambda name: (name == ORIGINAL, name)):
        if folder == DEVELOPMENT:
            continue
        if folder == ORIGINAL:
            # Original stays installed. Only the shared starting assets and
            # original executable are needed for this migration.
            files = {"duckstation.nro": next(e["size"] for e in api.ls("/switch/" + ORIGINAL)["entries"]
                                               if e["name"] == "duckstation.nro")}
            for directory in ("bios", "covers"):
                files.update(inventory(api, folder, directory))
        else:
            files = dict(inventory(api, folder))
        print(folder, len(files), "files,", sum(files.values()), "bytes", flush=True)
        checkpoint = root / (folder + ".json")
        entries = {}
        for rel, size in files.items():
            remote = "/switch/" + folder + "/" + rel
            sha = read_retry(api.hash, remote)
            if len(sha) != 64 or any(c not in "0123456789abcdef" for c in sha):
                raise ValueError("Invalid checksum")
            obj = objects / sha
            if not obj.exists() or digest(obj.read_bytes()) != sha:
                data = read_retry(api.get, remote)
                if len(data) != size or digest(data) != sha:
                    raise ValueError("File changed during backup: " + remote)
                part = obj.with_suffix(".part")
                part.write_bytes(data)
                part.replace(obj)
            entries[rel] = sha
        manifest[folder] = entries
        checkpoint.write_text(json.dumps(entries, indent=2), encoding="utf-8")
    (root / "inventory.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")


def deploy(api, root, nro):
    image = nro.read_bytes()
    if image[16:20] != b"NRO0":
        raise ValueError("Expected a Switch NRO")
    root.mkdir(parents=True, exist_ok=True)
    entries = api.ls("/switch")["entries"]
    prior = None
    if any(e["name"].casefold() == DEVELOPMENT for e in entries):
        if any(e["name"].casefold() == "duckstation.nro" for e in api.ls("/switch/" + DEVELOPMENT)["entries"]):
            prior = api.get(BINARY)
            checksum = api.hash(BINARY)
            if digest(prior) != checksum:
                raise RuntimeError("Existing executable changed during backup")
            backup = root / (checksum + ".nro")
            backup.write_bytes(prior)
            if digest(backup.read_bytes()) != checksum:
                raise IOError("Rollback backup verification failed")
    if prior != image:
        try:
            api.deploy(str(nro), BINARY)
        except Exception:
            if prior is not None:
                api.deploy(str(backup), BINARY)
            raise
    if api.hash(BINARY) != digest(image):
        raise IOError("Final development executable verification failed")
    print(BINARY, digest(image))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("client", type=Path)
    p.add_argument("archive", type=Path)
    cmd = p.add_subparsers(dest="operation", required=True)
    cmd.add_parser("snapshot")
    bootstrap = cmd.add_parser("seed")
    bootstrap.add_argument("source", help="Archived test folder used for starting settings")
    update = cmd.add_parser("deploy")
    update.add_argument("nro", type=Path)
    update.add_argument("--launcher-verified", required=True, action="store_true",
                        help="Confirm current OLED capture shows hbmenu with DuckStation closed")
    args = p.parse_args()
    spec = importlib.util.spec_from_file_location("nx_autopilot_client", args.client)
    client = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(client)
    api = client.Autopilot()
    api.status()
    if args.operation == "snapshot":
        snapshot(api, args.archive)
    elif args.operation == "seed":
        seed(api, args.archive, args.source)
    else:
        deploy(api, args.archive, args.nro)


if __name__ == "__main__":
    main()
