#!/usr/bin/env python3
"""Tries the app in iPad simulators, and takes pictures of what it shows.

It starts without a game, brings one over from a folder, starts Fallout, and
goes from the main menu to the first map. Simulators do not have Pencil, so this
is done with the keyboard. What Pencil does is covered by the other tests.

    python3 tests/try_in_simulator.py fallout2-ce.app "Fallout 2" pictures

Needs a Mac with Xcode, an app built for the simulator, a stand-in for the games
(see stand_in_game.py), and Pillow. With --print the pictures are also written
to the output, for those who can see nothing but that.
"""

import argparse
import base64
import glob
import io
import json
import os
import re
import subprocess
import sys
import time

from PIL import Image

APP = "io.github.mateolutze.fallout2-ce-ipad"

failures = 0


def check(condition, what):
    global failures
    failures += not condition
    print("%s  %s" % ("ok    " if condition else "FAILED", what), flush=True)
    return condition


def run(*command, timeout=120, env=None):
    """Runs a command that may take too long, and returns what it says."""
    try:
        result = subprocess.run(command, timeout=timeout, env={**os.environ, **(env or {})}, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return result.returncode, result.stdout.decode("utf-8", "replace").strip()
    except subprocess.TimeoutExpired:
        return -1, "took longer than %d seconds: %s" % (timeout, " ".join(command))


def wait_for(condition, timeout):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if condition():
            return True
        time.sleep(1)
    return False


def find_ipad(size):
    """The most recent iPad Pro of this size."""
    _, output = run("xcrun", "simctl", "list", "devices", "available", "--json")
    found = []
    for runtime, devices in json.loads(output[output.index("{") :])["devices"].items():
        for device in devices:
            match = re.match(r"iPad Pro %d-inch \(M(\d+)\)" % size, device["name"])
            if match:
                version = [int(part) for part in re.findall(r"\d+", runtime)]
                found.append((version, int(match.group(1)), device["name"], device["udid"]))
    if not found:
        return None, None
    version, _, name, udid = max(found)
    return "%s, iPadOS %s" % (name, ".".join(map(str, version))), udid


class Simulator:
    def __init__(self, size, pictures, print_pictures):
        self.size = size
        self.pictures = pictures
        self.print_pictures = print_pictures
        self.process = None
        self.log = os.path.join(pictures, "%d-output.txt" % size)

    def boot(self):
        self.name, self.udid = find_ipad(self.size)
        if not check(self.udid is not None, "there is a simulator of an iPad Pro with %d inches" % self.size):
            return False
        print("%s (%s)" % (self.name, self.udid), flush=True)
        run("xcrun", "simctl", "boot", self.udid)
        code, output = run("xcrun", "simctl", "bootstatus", self.udid, "-b", timeout=900)
        # The window of the simulator is what gets the keys.
        run("open", "-a", "Simulator", "--args", "-CurrentDeviceUDID", self.udid)
        time.sleep(10)
        return check(code == 0, "the simulator starts" + ("" if code == 0 else ": " + output[-300:]))

    def install(self, app):
        code, output = run("xcrun", "simctl", "install", self.udid, app, timeout=300)
        return check(code == 0, "the app installs" + ("" if code == 0 else ": " + output[-500:]))

    def documents(self):
        _, output = run("xcrun", "simctl", "get_app_container", self.udid, APP, "data")
        return os.path.join(output.splitlines()[-1], "Documents")

    def launch(self, **variables):
        self.quit()
        env = {**os.environ, **{"SIMCTL_CHILD_" + name: value for name, value in variables.items()}}
        self.output = open(self.log, "ab")
        self.output.write(("\n--- started with %s\n" % variables).encode())
        self.output.flush()
        self.process = subprocess.Popen(["xcrun", "simctl", "launch", "--console-pty", "--terminate-running-process", self.udid, APP], env=env, stdin=subprocess.DEVNULL, stdout=self.output, stderr=subprocess.STDOUT)

    def is_running(self):
        # It is attached to the app for as long as that runs.
        return self.process is not None and self.process.poll() is None

    def quit(self):
        if self.process is not None:
            run("xcrun", "simctl", "terminate", self.udid, APP)
            try:
                self.process.wait(30)
            except subprocess.TimeoutExpired:
                self.process.kill()
            self.output.close()
            self.process = None

    def press(self, key):
        """Presses a key: a letter, or a number for one that has none."""
        action = "key code %d" % key if isinstance(key, int) else 'keystroke "%s"' % key
        code, output = run("osascript", "-e", 'tell application "Simulator" to activate', "-e", "delay 0.5", "-e", 'tell application "System Events" to ' + action)
        if code != 0:
            print("could not press %s: %s" % (key, output[-300:]), flush=True)

    def shoot(self, name):
        path = os.path.join(self.pictures, "%d-%s.png" % (self.size, name))
        code, output = run("xcrun", "simctl", "io", self.udid, "screenshot", path)
        if not check(code == 0 and os.path.exists(path), "a picture of: " + name):
            print(output[-300:])
            return None
        image = Image.open(path).convert("RGB")
        if image.height > image.width:
            # Taken as if the iPad was held upright.
            image = image.rotate(90, expand=True)
            image.save(path)
        print("       %d x %d pixels, %d colors" % (*image.size, len(image.quantize(256).getcolors())), flush=True)
        if self.print_pictures:
            small = image.resize((image.width * 900 // image.width, image.height * 900 // image.width), Image.LANCZOS)
            data = io.BytesIO()
            small.save(data, "JPEG", quality=60)
            print("picture %d-%s" % (self.size, name))
            print(base64.b64encode(data.getvalue()).decode())
            print("end of picture", flush=True)
        return image


def is_plain(image):
    """Tells if there is nothing to see."""
    return image is None or len(image.quantize(64).getcolors()) < 4


def try_ipad(simulator, app, game):
    if not simulator.boot() or not simulator.install(app):
        return

    # Without a game.
    simulator.launch()
    time.sleep(12)
    check(not is_plain(simulator.shoot("start")), "the start screen shows something")
    check(simulator.is_running(), "the app waits for a game")

    # Bringing it over.
    simulator.launch(FALLOUT_IMPORT=os.path.abspath(game))
    documents = simulator.documents()

    def count():
        return sum(len(names) for _, _, names in os.walk(documents))

    last = [0, time.monotonic()]

    def finished():
        now = count()
        if now != last[0]:
            last[:] = [now, time.monotonic()]
        return now > 0 and time.monotonic() - last[1] > 8

    wait_for(finished, 300)
    print("       %d files, %s" % (count(), sorted(os.listdir(documents))), flush=True)
    check(os.path.exists(os.path.join(documents, "fallout1in2", "mods", "fo1_base", "color.pal")), "the first Fallout is copied")
    check(os.path.exists(os.path.join(documents, "master.dat")), "Fallout 2 is copied")
    simulator.shoot("copied")
    check(simulator.is_running(), "the app is still there")

    # Playing.
    simulator.launch(FALLOUT_PLAY="1")
    time.sleep(25)
    check(not is_plain(simulator.shoot("welcome")), "the game shows something")
    check(simulator.is_running(), "the game runs")
    simulator.press(36)  # Return, for DONE
    time.sleep(3)
    simulator.shoot("menu")
    simulator.press("n")  # New game
    time.sleep(5)
    simulator.shoot("character")
    simulator.press("t")  # Take
    time.sleep(12)
    simulator.shoot("world")
    simulator.press("i")  # Inventory
    time.sleep(3)
    simulator.shoot("inventory")
    check(simulator.is_running(), "the game still runs")

    folder = os.path.join(documents, "fallout1in2")
    for name in ("debug.log", "fallout2.cfg"):
        path = os.path.join(folder, name)
        if os.path.exists(path):
            with open(path, "rb") as file:
                text = file.read().decode("latin-1")
            with open(os.path.join(simulator.pictures, "%d-%s.txt" % (simulator.size, name)), "w") as file:
                file.write(text)
            if name == "fallout2.cfg":
                text = "\n".join(re.findall(r"(?ms)^\[(?:ipad|pencil|screen)\].*?(?=^\[|\Z)", text))
            print("--- %s\n%s" % (name, text[-3500:]), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("app")
    parser.add_argument("game", help="a Fallout 2 folder")
    parser.add_argument("pictures", help="where to put the pictures")
    parser.add_argument("--print", action="store_true", dest="print_pictures")
    arguments = parser.parse_args()

    os.makedirs(arguments.pictures, exist_ok=True)
    reports = os.path.expanduser("~/Library/Logs/DiagnosticReports/fallout2-ce*")
    old_reports = set(glob.glob(reports))

    for size in (11, 13):
        print("\n=== %d inches" % size, flush=True)
        simulator = Simulator(size, arguments.pictures, arguments.print_pictures)
        try:
            try_ipad(simulator, arguments.app, arguments.game)
        except Exception as error:  # Go on with the other one.
            check(False, "%s: %s" % (type(error).__name__, error))
        finally:
            simulator.quit()
            if os.path.exists(simulator.log):
                with open(simulator.log, "rb") as file:
                    print("--- output\n%s" % file.read().decode("utf-8", "replace")[-3000:], flush=True)
            if getattr(simulator, "udid", None):
                run("xcrun", "simctl", "shutdown", simulator.udid)

    for path in sorted(set(glob.glob(reports)) - old_reports):
        with open(path, errors="replace") as file:
            text = file.read()
        check(False, "the app crashed: %s\n%s" % (os.path.basename(path), text[:6000]))

    print("\n%d failures" % failures)
    sys.exit(failures != 0)


if __name__ == "__main__":
    main()
