"""Bounded native Windows UI checks against isolated local C++ fixtures."""
import json
import argparse
import os
from pathlib import Path
import socket
import subprocess
import time
from concurrent.futures import ThreadPoolExecutor

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "artifacts" / "rule-scenes"
ENV = os.environ.copy()
QT = ROOT / ".deps/Qt/6.8.3/msvc2022_64"
FFMPEG = next((ROOT / ".deps/ffmpeg").glob("*/bin"))
ENV["PATH"] = str(QT / "bin") + os.pathsep + str(FFMPEG) + os.pathsep + ENV["PATH"]
ENV["QT_PLUGIN_PATH"] = str(QT / "plugins")
ENV.pop("QT_QPA_PLATFORM", None)
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--build-directory", default="build")
parser.add_argument("--scene", help="Run only the named scene")
parser.add_argument("--jobs", type=int, default=3)
parser.add_argument("--repeat", type=int, default=1, help="Repeat the selected scenes sequentially")
ARGS = parser.parse_args()
BIN = ROOT / ARGS.build_directory / "bin/Release"
SCENES = [
    ("infantry", "normal", "rmul3v3", 3, 2800, dict(control=True, exchange17=True, performance=False)),
    ("heavy", "normal", "rmul3v3", 1, 2800, dict(control=True, exchange42=True, exchange17=False)),
    ("sentry", "normal", "rmul3v3", 7, 2800, dict(control=False, exchange17=False, performance=False)),
    ("duel", "normal", "rmul1v1", 103, 2800, dict(control=True, exchange17=False, performance=False)),
    ("prepare", "prepare", "rmul3v3", 3, 2800, dict(control=True, performance=True, exchange17=False)),
    ("countdown", "countdown", "rmul3v3", 3, 2800, dict(control=False, performance=False)),
    ("countdown-end", "countdown", "rmul3v3", 3, 7200, dict(control=True, performance=False)),
    ("yellow", "yellow", "rmul3v3", 3, 2800, dict(control=False, local_mask=True)),
    ("yellow-end", "yellow", "rmul3v3", 3, 7800, dict(control=True, local_mask=False)),
    ("red", "red", "rmul3v3", 3, 2800, dict(control=False, local_mask=True)),
    ("overheat", "overheat", "rmul3v3", 3, 2800, dict(control=False, local_mask=True)),
    ("overheat-end", "overheat", "rmul3v3", 3, 10800, dict(control=True, local_mask=False)),
    ("offline", "offline", "rmul3v3", 3, 2800, dict(control=False)),
    ("respawn", "respawn", "rmul3v3", 3, 2800, dict(control=False)),
    ("respawn-end", "respawn", "rmul3v3", 3, 7200, dict(control=True)),
]


def free_port(kind):
    with socket.socket(socket.AF_INET, kind) as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def verify(scene):
    name, scenario, competition, robot, duration, expected = scene
    port, udp = free_port(socket.SOCK_STREAM), free_port(socket.SOCK_DGRAM)
    config = OUT / (name + "-config.json")
    report_path = OUT / (name + ".json")
    config.write_text(json.dumps(dict(mode="local", competition=competition, penalty_handling="local",
                                     mqtt_host="127.0.0.1", mqtt_port=port, udp_bind="127.0.0.1",
                                     udp_port=udp, robot_id=robot)), encoding="utf-8")
    with (OUT / (name + "-simulator.log")).open("w", encoding="utf-8") as log:
        server = subprocess.Popen([str(BIN / "rm_simulator.exe"), "--port", str(port), "--udp-port", str(udp),
                                   "--competition", competition, "--scenario", scenario,
                                   "--video", str(ROOT / "tools/simulator/test.hevc")],
                                  cwd=ROOT, env=ENV, creationflags=subprocess.CREATE_NO_WINDOW,
                                  stdout=log, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 5
            while True:
                try:
                    with socket.create_connection(("127.0.0.1", port), timeout=0.1):
                        break
                except OSError:
                    if server.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError(name + ": simulator did not start")
                    time.sleep(0.05)
            with (OUT / (name + "-terminal.log")).open("w", encoding="utf-8") as app_log:
                subprocess.run([str(BIN / "RMCustomTerminal.exe"), "--hidden", "--connect", "--config", str(config),
                                "--quit-after-ms", str(duration), "--report", str(report_path),
                                "--screenshot", str(OUT / (name + ".png"))],
                               cwd=ROOT, env=ENV, creationflags=subprocess.CREATE_NO_WINDOW,
                               stdout=app_log, stderr=subprocess.STDOUT, timeout=duration / 1000 + 15, check=True)
            report = json.loads(report_path.read_text(encoding="utf-8"))
            assert report["mqtt_ready"], name + ": MQTT not ready"
            assert report["states"]["GameStatus"]["fresh"], name + ": stale game"
            assert report["video"]["decoded"] > 0, name + ": no decoded video"
            if name == "overheat-end":
                assert report["video"]["state"] == "图传在线", name + ": video did not recover"
            for key, value in expected.items():
                assert report["access"][key] == value, (name, key, report["access"])
            fields = lambda topic: report["states"][topic]["fields"]
            static = fields("RobotStaticStatus")
            if name == "infantry":
                assert (static["max_health"], static["max_heat"], static["max_power"], static["heat_cooldown_rate"]) == (350, 88, 75, 24)
            if name == "heavy":
                assert (static["max_health"], static["max_heat"], static["max_power"]) == (100, 0, 50)
                assert fields("RobotDynamicStatus")["current_heat"] == 0
            if name == "duel":
                assert (static["max_health"], static["max_heat"], static["max_power"], static["heat_cooldown_rate"]) == (200, 80, 120, 12)
            if name == "respawn-end":
                assert fields("RobotDynamicStatus")["current_health"] == 70
            result = dict(name=name, passed=True, access=report["access"], decoded=report["video"]["decoded"])
            print(name + ": PASS", flush=True)
            return result
        finally:
            server.terminate()
            try:
                server.wait(timeout=5)
            except subprocess.TimeoutExpired:
                server.kill()
                server.wait(timeout=5)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    scenes = [s for s in SCENES if not ARGS.scene or s[0] == ARGS.scene]
    if not scenes:
        parser.error("Unknown scene: " + ARGS.scene)
    results = []
    for _ in range(ARGS.repeat):
        with ThreadPoolExecutor(max_workers=ARGS.jobs) as pool:
            results.extend(pool.map(verify, scenes))
    (OUT / "summary.json").write_text(json.dumps(results, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"{len(results)} scenes passed. Reports and screenshots: {OUT}")
