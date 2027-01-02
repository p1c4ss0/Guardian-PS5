"""Mac simulator. Change a fabricated catalog without requesting a scan."""
from pathlib import Path
import tempfile
import time

import test_220 as t


def wait_for(condition):
    start = time.monotonic()
    while time.monotonic() - start < 16:
        state = t.parent.request("child/0/state")
        if condition(state):
            print("Change observed after %.1fs" % (time.monotonic() - start))
            return state
        time.sleep(.4)
    raise AssertionError("No automatic catalog change")


def check():
    parent = t.parent
    parent.request("pair")
    parent.request("profiles", t.proc.stdout.readline().strip())
    parent.request("setup/0/1/330", t.PIN)
    base = parent.request("state")
    assert base["version"] == "2.3.2"
    # Set a timed default on the first child. A new sibling defaults to blocked.
    rules = 'rules/{}/45/60/b{}/0' + '/-2'*7 + '/0/1'
    first = parent.request(rules.format(base["rev"], "21"))
    (t.folder/"third").touch()
    parent.request(f'child/0/add/{first["rev"]}/33')
    for path in ("appmeta/PPSA43210", "appmeta/PPSA45678", "catalog", "missing"):
        (t.folder/path).mkdir(parents=True)
    meta = t.folder/"appmeta/PPSA43210/param.json"
    meta.write_text('{"titleName":"Example"}')
    registered = t.folder/"catalog/PPSA43210"
    missing = t.folder/"missing/PPSA43210"
    registered.touch()
    installed = wait_for(lambda s: "Example" in s["names"])
    assert installed["allow"] == "211" and installed["categories"] == "010"
    assert parent.request("child/1/state")["allow"] == "000"
    assert installed["zone"] == 330 and installed["wd"] == 45
    parent.request(rules.format(first["rev"], "21"), status=409)
    saved = parent.request(rules.format(installed["rev"], "212"))
    ledger = t.folder/"test-v2.bin"
    stamp = ledger.stat().st_mtime_ns
    # Unknown registration must neither add a partial install nor hide a
    # known app. Let a whole period pass with no dashboard requests.
    registered.unlink()
    time.sleep(13)
    steady = parent.request("state")
    assert steady["rev"] == saved["rev"] and steady["categories"] == "010"
    assert ledger.stat().st_mtime_ns == stamp
    missing.touch()
    gone = wait_for(lambda s: s["categories"] == "016")
    assert gone["allow"] == "212" and gone["rev"] != saved["rev"]
    meta.write_text('{"titleName":"Example Reinstalled"}')
    missing.unlink()
    registered.touch()
    restored = wait_for(lambda s: "Example Reinstalled" in s["names"])
    assert restored["categories"] == "010" and restored["allow"] == "212"
    assert parent.request("child/1/state")["allow"] == "000"
    assert restored["used"] == saved["used"] and ledger.stat().st_mtime_ns == stamp
    print("Automatic install, per-child defaults, partial install, unavailable catalog, "
          "removal, reinstall, stale saves and no idle writes passed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        t.folder = Path(tmp)
        (t.folder/"home").touch()
        t.parent = t.Browser()
        t.start()
        try:
            check()
            t.halt()
        finally:
            if t.proc.poll() is None:
                t.proc.terminate()
                t.proc.wait()
