"""Stage DuckStation in a fresh test directory using the existing sys-autopilot client.

Run once for each build. A pre-existing directory aborts staging. Only game search
paths, selected presentation settings and playtime are copied. Testing uses new
memory cards, save states, caches, input profiles and achievement configuration.
"""
import argparse
import importlib.util
import json
import posixpath
from pathlib import Path
import re
import tempfile

INSTALLED = "/switch/duckstation"

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path)
    parser.add_argument("nro", type=Path)
    parser.add_argument("run", help="Unique name under /switch/duckstation-nx-test-")
    parser.add_argument("report", type=Path)
    parser.add_argument("--theme", choices=("dark","light","anniversary"),default="dark")
    parser.add_argument("--offline-copy", action="store_true",help="Copy local cached sets and unlock history to the isolated test directory")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-z0-9-]{1,30}", args.run):
        parser.error("Use lowercase letters, digits and hyphens for the run name")
    remote = "/switch/duckstation-nx-test-" + args.run
    spec = importlib.util.spec_from_file_location("nx_autopilot_client", args.client)
    client = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(client)
    api = client.Autopilot()
    status = api.status()
    listing = api.ls("/switch")
    if remote.rsplit("/", 1)[1].casefold() in json.dumps(listing).casefold():
        raise SystemExit("Test directory already exists. Choose a fresh run name.")
    original = api.hash(INSTALLED + "/duckstation.nro")
    allowed = {"GameList": {"Paths", "RecursivePaths", "Files", "ExcludedPaths"},
               "Main": {"SettingsVersion", "ApplyGameSettings", "FullscreenGUISwapConfirmCancel"},
               "BIOS": {"SearchDirectory", "PathNTSCJ", "PathNTSCU", "PathPAL"},
               "CPU": {"ExecutionMode", "FastmemMode"}, "GPU": {"Renderer", "ResolutionScale",
               "PGXPEnable", "TextureFilter", "WidescreenHack"},
               "Display": {"AspectRatio", "CropMode", "Scaling", "Alignment"}}
    config = api.get(INSTALLED + "/settings.ini").decode("utf-8-sig")
    sections = {name: [] for name in allowed}
    section = ""
    for line in config.splitlines():
        clean = line.strip()
        if clean.startswith("[") and clean.endswith("]"):
            section = clean[1:-1]
        elif section in allowed and "=" in line:
            key, value = (part.strip() for part in line.split("=", 1))
            if key in allowed[section]:
                if (section == "GameList" or (section == "BIOS" and key == "SearchDirectory")) and not value.startswith(("/", "sdmc:/")):
                    value = "sdmc:" + posixpath.normpath(posixpath.join(INSTALLED,value))
                sections[section].append(f"{key} = {value}")
    sections["Main"].append("NXTheme = " + str(("dark","light","anniversary").index(args.theme)))
    sections["Main"].append("NXHardwareTest = true")
    if not any(line.startswith("SearchDirectory = ") for line in sections["BIOS"]):
        sections["BIOS"].append("SearchDirectory = sdmc:" + INSTALLED + "/bios")
    sections["Display"].extend(["ShowFPS = true", "ShowSpeed = true"])
    sections["Folders"] = ["Covers = sdmc:" + INSTALLED + "/covers"]
    # Deliberately do not import account data, per-game overrides or save paths.
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        ini = root / "settings.ini"
        ini.write_text("\n\n".join("[" + s + "]\n" + "\n".join(lines)
                                 for s, lines in sections.items()) + "\n", encoding="utf-8")
        api.put(str(ini), remote + "/settings.ini")
        playtime = root / "playtime.dat"
        try:
            data = api.get(INSTALLED + "/playtime.dat")
        except RuntimeError as exc:
            if "404" not in str(exc):
                raise
        else:
            playtime.write_bytes(data)
            api.put(str(playtime), remote + "/playtime.dat")
        if args.offline_copy:
            for folder, suffix in (("games","json"), ("progress","txt"), ("hashes","txt")):
                source = INSTALLED + "/offline-achievements/" + folder
                try:
                    entries = api.ls(source)["entries"]
                except RuntimeError as exc:
                    if "404" in str(exc):
                        continue
                    raise
                for entry in entries:
                    pattern = (r"[0-9a-f]{32}" if folder=="hashes" else r"[0-9]+") + r"\." + suffix
                    if not re.fullmatch(pattern,entry["name"]) or not 0 < entry["size"] <= 8*1024*1024:
                        continue
                    scratch = root / "offline-copy"
                    scratch.write_bytes(api.get(source + "/" + entry["name"]))
                    api.put(str(scratch), remote + "/offline-achievements/" + folder + "/" + entry["name"])
        deployed = api.deploy(str(args.nro), remote + "/duckstation.nro")
    report = {"console": status, "installed_sha256": original, "test_directory": remote,
              "deployment": deployed, "test_config_sha256": api.hash(remote + "/settings.ini"),
              "installed_nro_preserved": api.hash(INSTALLED + "/duckstation.nro") == original}
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(remote, deployed["sha256"])

if __name__ == "__main__":
    main()
