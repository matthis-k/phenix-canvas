#!/usr/bin/env python3
"""Exercise the platform's document picker and compare every table in the published backup."""
import json
import re
import sqlite3
import subprocess
import sys
import tempfile
import time
from pathlib import Path
import xml.etree.ElementTree as ET


def adb(*args):
    return subprocess.check_output(["adb", *args])


def tap_control(matches):
    for _ in range(12):
        adb("shell", "uiautomator", "dump", "/sdcard/canvas-picker.xml")
        nodes = ET.fromstring(adb("exec-out", "cat", "/sdcard/canvas-picker.xml")).iter("node")
        for node in nodes:
            if node.get("package", "").endswith(".documentsui") and matches(node):
                coords = re.findall(r"\d+", node.get("bounds", ""))
                if len(coords) == 4:
                    left, top, right, bottom = map(int, coords)
                    if right > left and bottom > top:
                        adb("shell", "input", "tap", str((left+right)//2), str((top+bottom)//2))
                        return
        time.sleep(0.25)
    raise RuntimeError("The Android document picker did not expose the requested control")


def rows(path):
    with sqlite3.connect(path.as_uri() + "?mode=ro", uri=True) as db:
        assert db.execute("PRAGMA integrity_check").fetchall() == [("ok",)]
        assert not db.execute("PRAGMA foreign_key_check").fetchall()
        names = [name for (name,) in db.execute(
            "SELECT name FROM sqlite_schema WHERE type='table' AND name NOT LIKE 'sqlite_%'")]
        return {name: sorted(db.execute('SELECT * FROM "' + name.replace('"', '""') + '"'), key=repr)
                for name in names}


def verify(package, notebook, page_size):
    name = f"canvas-qa-{page_size}.canvas"
    tap_control(lambda n: n.get("class") == "android.widget.EditText")
    adb("shell", "input", "keycombination", "KEYCODE_CTRL_LEFT", "KEYCODE_A")
    adb("shell", "input", "text", name)
    tap_control(lambda n: any(n.get(key, "").casefold() == "save" for key in ("content-desc", "text"))
                or n.get("resource-id", "").endswith("/button_save"))
    with tempfile.TemporaryDirectory() as tmp:
        source, copy = (Path(tmp) / s for s in ("source.canvas", "copy.canvas"))
        for _ in range(30):
            # DocumentsUI uses the emulator's primary shared storage. Its last
            # directory varies between system images, so resolve the chosen name.
            paths = adb("shell", "find", "/sdcard/", "-type", "f", "-name", name).decode().splitlines()
            if len(paths) == 1:
                copy.write_bytes(adb("exec-out", "cat", paths[0]))
                if copy.stat().st_size:
                    source.write_bytes(adb("exec-out", "run-as", package, "cat", notebook))
                    try:
                        expected, actual = rows(source), rows(copy)
                    except (sqlite3.DatabaseError, AssertionError):
                        time.sleep(0.5)
                        continue
                    assert len(expected["notebook_page"]) >= 2, "Fixture must include an inactive page"
                    active = expected["notebook"][0][1]
                    assert any(page_id != active and len(json.loads(payload)["objects"]) >= 2
                               for page_id, _, payload in expected["notebook_page"]), "Missing inactive ink and graphite"
                    assert actual == expected, "The provider copy differs from the open notebook"
                    print(f"Android {page_size}-byte pages: reopened editable backup, "
                          f"{len(actual['notebook_page'])} pages, {len(actual)} tables identical")
                    return
            time.sleep(0.5)
    raise RuntimeError("The document provider did not publish a readable backup")


if __name__ == "__main__":
    verify(*sys.argv[1:])
