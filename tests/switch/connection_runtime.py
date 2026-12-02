"""Exercise the NRO's controller transitions with simulated libnx HID and OSD sinks."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("build", type=Path)
parser.add_argument("--harness", type=Path, default=Path("tools"))
parser.add_argument("--original", action="store_true")
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()
sys.path.insert(0, str(args.harness.resolve()))
from switch_arm64_harness import Image

def test(players, docked):
    im = Image(args.build)
    active = set(range(players)) if docked else {32, *range(players - 1)}
    # Startup raises events for every numbered HID slot, including empty ones.
    pending = [8]
    notices, cleared, motors = [], [], []
    heap = [im.arena + 0x10000]
    im.uc.mem_map(heap[0], 0x100000)
    def allocate():
        p = heap[0]
        heap[0] += (im.x(0) + 15) & ~15
        im.ret(p)
    def notice(kind):
        length, addr = struct.unpack("<QQ", im.uc.mem_read(im.x(0), 16))
        notices.append((kind, bytes(im.uc.mem_read(addr, length)).decode()))
        im.ret()
    def sample():
        ok = im.x(0) in active
        if ok:
            im.uc.mem_write(im.x(1), struct.pack("<QQiiiiII", 1, 1, 10000, 0, 0, 0, 1, 0))
        im.ret(int(ok))
    def style_event():
        raised = pending[0] > 0
        if raised: pending[0] -= 1
        im.ret(0 if raised else 1)
    def clear():
        key = im.x(0)
        cleared.append(((key >> 4) & 255, (key >> 12) & 7, im.x(1)))
        im.ret()
    for name in ("malloc", "_Znwm"): im.stub(name, allocate)
    for name in ("free", "_ZdlPv", "_ZdlPvm", "_ZN13SwitchStartup5Stage", "_ZN13SwitchStartup6Detail",
                 "padConfigureInput", "hidSetNpadJoyHoldType", "hidAcquireNpadStyleSetUpdateEventHandle",
                 "hidInitializeVibrationDevices", "_ZN12ImGuiManager24ProcessGenericInputEvent"):
        if name in im.symbols or any(s.startswith(name) for s in im.symbols): im.stub(name)
    im.stub("eventWait", style_event)
    im.stub("hidSendVibrationValue", lambda: (motors.append(True), im.ret()))
    im.stub("_ZN12InputManager24ClearBindStateFromSource", clear)
    im.stub("_ZN4Host22OnInputDeviceConnected", lambda: notice("connected"))
    im.stub("_ZN4Host25OnInputDeviceDisconnected", lambda: notice("disconnected"))
    im.stub("appletGetOperationMode", lambda: im.ret(int(docked)))
    im.stub("hidGetNpadStyleSet", lambda: im.ret(1 if im.x(0) in active else 0))
    for name in ("FullKey","JoyDual","JoyLeft","JoyRight","Handheld","SystemExt","Gc"):
        im.stub("hidGetNpadStates"+name, sample)
    im.call("_ZN17SwitchInputSourceC1Ev", im.arena)
    im.call("_ZN17SwitchInputSource10Initialize", im.arena, 0, 0)
    def poll(n=1):
        for _ in range(n):
            im.call("_ZN17SwitchInputSource15RefreshTopologyEv", im.arena)
    poll(4)
    startup = notices.copy()
    if args.original:
        assert any(k == "disconnected" for k, _ in startup), startup
        return {"players": players, "docked": docked, "startup_notifications": startup}
    assert not startup, startup
    styles = [im.call("_ZN17SwitchInputSource13PhysicalStyleEj", i) for i in range(8)]
    assert sum(bool(style) for style in styles) == players, styles
    pending[0] = 24
    poll(5)
    assert not notices, notices
    # Keep the handheld player in place where possible and release the last pad.
    # A one-player handheld detach also changes the primary native ID.
    removed = players-1 if docked else (players-2 if players>1 else 32)
    active.remove(removed)
    cleared.clear()
    motors.clear()
    poll(5)
    slot = players - 1
    assert (slot,0,1) in cleared and (slot,1,1) in cleared, cleared
    assert motors, "Disconnect did not stop the previous vibration handles"
    assert notices == [("disconnected",f"P{slot}")], notices
    poll(5)
    assert len(notices) == 1
    active.add(removed)
    poll(5)
    assert notices == [("disconnected",f"P{slot}"),("connected",f"P{slot}")], notices
    return {"players":players,"docked":docked,"startup_notifications":startup,"edges":notices,
            "indicator_styles":styles,"buttons_and_axes_cleared":True,"vibration_stop_observed":True}

rows = [test(n, docked) for docked in (False,True) for n in range(1,5)]
out = {"scope":"Production AArch64 RefreshTopology and ReleaseState. Synthetic HID and binding/OSD sinks.",
       "sha256": hashlib.sha256((args.build / "duckstation.nro").read_bytes()).hexdigest(), "cases": rows}
args.output.write_text(json.dumps(out, indent=2) + "\n")
print(len(rows), "cases", "baseline reproduced" if args.original else "passed")
