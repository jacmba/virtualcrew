#!/usr/bin/env python3
r"""Captures the screenshots of the user manual (docs/manual/images/screens/*.png) from the real application.

Standard library only, Windows only. Nothing is shown on the desktop and no simulator is needed: the screenshots come
from the testbench (``virtualcrew-testbench.exe``), which runs the real crew, the real Qt interface and the real web
panel on a simulated aircraft. The script:

1. runs ``virtualcrew-testbench.exe --screenshots <folder>``: with the Qt "offscreen" platform it drives the crew
   (start flight, phases, checklist) and grabs the main window, the settings window and the briefing dialog with
   ``QWidget::grab`` (client area only, volume 0, temporary settings: the settings of the user are not touched);
2. runs ``virtualcrew-testbench.exe --offscreen`` (no window, web panel on port 47821, muted), drives it through its web
   API and captures the web panel, the briefing forms and the toolbar-panel and EFB sizes with a headless Microsoft
   Edge/Chrome through the Chrome DevTools Protocol;
3. asks the installer for its own preview pages (``VirtualCrewSetup.exe /preview=<folder>``, rendered off-screen);
4. stops the processes it started (by process id).

Usage::

    python docs\manual\capture_screenshots.py [--testbench <virtualcrew-testbench.exe>] [--installer <VirtualCrewSetup.exe>]
                                              [--qt-bin <Qt bin folder>] [--browser <msedge.exe>]
                                              [--output docs\manual\images\screens] [--only main,settings,web,installer]
                                              [--installer-options]

``main`` and ``settings`` are the Qt screens (one run of the testbench), ``web`` the web panel, ``installer`` the pages
of the installer. The installer page with the installation options shows paths detected on the machine (user folders),
so it is only captured with ``--installer-options``; check it before committing.

Not captured: the toolbar panel inside MSFS and the EFB inside the simulator (the web panel is shown at the size of
both), and the tray menu (the testbench has no tray icon).
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
DEFAULT_OUTPUT = HERE / "images" / "screens"
DEFAULT_TESTBENCH = ROOT / "build" / "debug" / "app" / "virtualcrew-testbench.exe"
DEFAULT_INSTALLER = ROOT / "build" / "installer" / "VirtualCrewSetup.exe"
DEFAULT_QT_BIN = Path(r"C:\Qt\6.8.1\msvc2022_64\bin")
WEB_PORT = 47821  # web panel of the testbench (the application uses 47820)
WEB = f"http://127.0.0.1:{WEB_PORT}"
GROUPS = ("main", "settings", "web", "installer")
QT_SHOTS = ("main-preflight", "main-checklist", "main-phase", "main-briefing",
            "settings-top", "settings-crew", "settings-buttons", "settings-aircraft", "settings-bottom",
            "settings-aircraft-controls")

APPROACH_VALUES = {  # label (start of it, lower case) -> value typed in the briefing form
    "runway": "27L", "approach": "ILS", "minimums": "200", "landing flaps": "30", "autobrake": "2", "vref": "135",
    "go-around altitude": "3000", "threats": "NONE",
}


class CaptureError(Exception):
    pass


def log(message: str) -> None:
    print(message, flush=True)


class Output:
    """The folder of the PNG files; keeps the list of what was written."""

    def __init__(self, folder: Path):
        self.folder = folder
        self.folder.mkdir(parents=True, exist_ok=True)
        self.written: list[str] = []

    def save(self, name: str, data: bytes) -> None:
        (self.folder / f"{name}.png").write_bytes(data)
        self.written.append(name)
        log(f"  {name}.png ({len(data) // 1024} KB)")


# ------------------------------------------------------------------------------------------------------ processes

def kill_tree(process: subprocess.Popen | None) -> None:
    """Stops a process we started and its children (by process id, never by name)."""
    if process is None or process.poll() is not None:
        return
    subprocess.run(["taskkill", "/F", "/T", "/PID", str(process.pid)], capture_output=True)
    try:
        process.wait(timeout=10)
    except subprocess.TimeoutExpired:
        pass


def testbench_environment(qt_bin: Path) -> dict[str, str]:
    environment = dict(os.environ)
    environment["PATH"] = f"{qt_bin};{environment.get('PATH', '')}"
    return environment


# --------------------------------------------------------------------------------------------------------- web API

def api_get(path: str) -> dict:
    with urllib.request.urlopen(WEB + path, timeout=5) as response:
        return json.loads(response.read().decode("utf-8"))


def api_post(path: str, body: bytes = b"") -> None:
    request = urllib.request.Request(WEB + path, data=body, method="POST",
                                     headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=5) as response:
        response.read()


def status() -> dict:
    return api_get("/api/status")


def wait_status(predicate, what: str, timeout: float = 30.0) -> dict:
    deadline = time.monotonic() + timeout
    last: dict = {}
    error: Exception | None = None
    while time.monotonic() < deadline:
        try:
            last = status()
            if predicate(last):
                return last
        except (urllib.error.URLError, OSError, ValueError, KeyError) as exc:
            error = exc
        time.sleep(0.25)
    detail = (f" Last status: phase={last.get('phase')!r}, next action={last.get('nextAction')!r}."
              if last else f" ({error})")
    raise CaptureError(f"Timed out waiting for {what}.{detail}")


class WebTestbench:
    """The testbench without any window (--offscreen): the crew and its web panel on port 47821, muted."""

    def __init__(self, exe: Path, qt_bin: Path):
        self.exe, self.qt_bin = exe, qt_bin
        self.process: subprocess.Popen | None = None

    def __enter__(self) -> "WebTestbench":
        self.process = subprocess.Popen([str(self.exe), "--offscreen"], env=testbench_environment(self.qt_bin),
                                        cwd=str(self.exe.parent), stdout=subprocess.DEVNULL,
                                        stderr=subprocess.DEVNULL)
        try:
            wait_status(lambda s: s["connection"] == "connected" and s["module"], "the crew to connect")
        except Exception:
            kill_tree(self.process)
            raise
        return self

    def __exit__(self, *_) -> None:
        kill_tree(self.process)
        self.process = None


# --------------------------------------------------------------------------------------------------- DevTools / Edge

class WebSocket:
    """A minimal client of the WebSocket protocol (RFC 6455): text messages only."""

    def __init__(self, url: str):
        assert url.startswith("ws://")
        host_port, _, path = url[5:].partition("/")
        host, _, port = host_port.partition(":")
        self.sock = socket.create_connection((host, int(port)), timeout=30)
        key = base64.b64encode(os.urandom(16)).decode()
        self.sock.sendall((f"GET /{path} HTTP/1.1\r\nHost: {host_port}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                           f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
        response = b""
        while b"\r\n\r\n" not in response:
            part = self.sock.recv(4096)
            if not part:
                raise CaptureError("The browser closed the DevTools connection during the handshake.")
            response += part
        head, _, self.buffer = response.partition(b"\r\n\r\n")
        accept = base64.b64encode(hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest())
        if b" 101 " not in head.split(b"\r\n")[0] or accept not in head:
            raise CaptureError("The DevTools WebSocket handshake failed.")

    def send(self, text: str) -> None:
        payload = text.encode("utf-8")
        header = bytearray([0x81])
        if len(payload) < 126:
            header.append(0x80 | len(payload))
        elif len(payload) < 65536:
            header += bytes([0x80 | 126]) + struct.pack(">H", len(payload))
        else:
            header += bytes([0x80 | 127]) + struct.pack(">Q", len(payload))
        mask = os.urandom(4)
        masked = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        self.sock.sendall(bytes(header) + mask + masked)

    def _read(self, count: int) -> bytes:
        while len(self.buffer) < count:
            part = self.sock.recv(65536)
            if not part:
                raise CaptureError("The browser closed the DevTools connection.")
            self.buffer += part
        data, self.buffer = self.buffer[:count], self.buffer[count:]
        return data

    def receive(self) -> str:
        message = b""
        while True:
            first, second = self._read(2)
            length = second & 0x7F
            if length == 126:
                length = struct.unpack(">H", self._read(2))[0]
            elif length == 127:
                length = struct.unpack(">Q", self._read(8))[0]
            data = self._read(length)  # frames of a server are not masked
            opcode = first & 0x0F
            if opcode == 0x8:
                raise CaptureError("The browser closed the DevTools connection.")
            if opcode in (0x9, 0xA):  # ping, pong
                continue
            message += data
            if first & 0x80:
                return message.decode("utf-8")

    def close(self) -> None:
        try:
            self.sock.close()
        except OSError:
            pass


class Browser:
    """A headless Edge/Chrome with a throw-away profile, driven through the DevTools protocol."""

    def __init__(self, exe: str):
        self.exe = exe
        self.profile = Path(tempfile.mkdtemp(prefix="vcrew-shots-profile-"))
        self.process: subprocess.Popen | None = None
        self.ws: WebSocket | None = None
        self.counter = 0

    def __enter__(self) -> "Browser":
        with socket.socket() as probe:
            probe.bind(("127.0.0.1", 0))
            port = probe.getsockname()[1]
        self.process = subprocess.Popen(
            [self.exe, "--headless=new", "--disable-gpu", "--no-first-run", "--no-default-browser-check",
             "--disable-extensions", "--hide-scrollbars", f"--remote-debugging-port={port}",
             f"--user-data-dir={self.profile}", "--remote-allow-origins=*", "about:blank"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        target = None
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline and target is None:
            try:
                with urllib.request.urlopen(f"http://127.0.0.1:{port}/json/list", timeout=2) as response:
                    pages = [t for t in json.loads(response.read()) if t.get("type") == "page"]
                    target = pages[0]["webSocketDebuggerUrl"] if pages else None
            except (urllib.error.URLError, OSError, ValueError):
                pass
            if target is None:
                time.sleep(0.3)
        if target is None:
            self.__exit__()
            raise CaptureError("The browser did not offer a DevTools page in 30 s.")
        self.ws = WebSocket(target)
        self.call("Page.enable")
        return self

    def __exit__(self, *_) -> None:
        if self.ws:
            self.ws.close()
        kill_tree(self.process)
        for _ in range(10):
            shutil.rmtree(self.profile, ignore_errors=True)
            if not self.profile.exists():
                break
            time.sleep(0.5)

    def call(self, method: str, **params):
        assert self.ws is not None
        self.counter += 1
        number = self.counter
        self.ws.send(json.dumps({"id": number, "method": method, "params": params}))
        while True:
            reply = json.loads(self.ws.receive())
            if reply.get("id") == number:
                if "error" in reply:
                    raise CaptureError(f"DevTools {method}: {reply['error'].get('message')}")
                return reply.get("result", {})

    def evaluate(self, expression: str):
        result = self.call("Runtime.evaluate", expression=expression, returnByValue=True, awaitPromise=True)
        if "exceptionDetails" in result:
            raise CaptureError(f"The page script failed: {result['exceptionDetails'].get('text')}")
        return result.get("result", {}).get("value")

    def open(self, url: str, width: int, height: int, scale: float = 2.0) -> None:
        self.call("Emulation.setDeviceMetricsOverride", width=width, height=height, deviceScaleFactor=scale,
                  mobile=False)
        self.call("Page.navigate", url=url)
        time.sleep(1.5)

    def screenshot(self) -> bytes:
        return base64.b64decode(self.call("Page.captureScreenshot", format="png")["data"])

    def wait_for(self, expression: str, what: str, timeout: float = 10.0) -> None:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if self.evaluate(expression):
                return
            time.sleep(0.2)
        raise CaptureError(f"The web panel did not show {what} in {timeout:.0f} s.")


def find_browser(explicit: str | None) -> str:
    choice = explicit or os.environ.get("VIRTUALCREW_MANUAL_BROWSER")
    if choice:
        path = shutil.which(choice) or choice
        if not os.path.isfile(path):
            raise CaptureError(f"The browser '{choice}' was not found.")
        return path
    for variable in ("ProgramFiles(x86)", "ProgramFiles", "LOCALAPPDATA"):
        base = os.environ.get(variable)
        if not base:
            continue
        for relative in (r"Microsoft\Edge\Application\msedge.exe", r"Google\Chrome\Application\chrome.exe"):
            path = os.path.join(base, relative)
            if os.path.isfile(path):
                return path
    raise CaptureError("No Microsoft Edge or Google Chrome found. Pass --browser <path>.")


# ------------------------------------------------------------------------------------------------------- scenarios

def qt_screens(args: argparse.Namespace, out: Output) -> None:
    """One run of the testbench in screenshot mode: the PNG files of the Qt windows are copied to the output."""
    log("Qt windows (testbench --screenshots, offscreen)")
    folder = Path(tempfile.mkdtemp(prefix="vcrew-qt-shots-"))
    process = None
    try:
        process = subprocess.Popen([str(args.testbench), "--screenshots", str(folder)],
                                   env=testbench_environment(args.qt_bin), cwd=str(args.testbench.parent))
        try:
            code = process.wait(timeout=180)
        except subprocess.TimeoutExpired as error:
            raise CaptureError("The testbench did not finish its screenshots in 180 s.") from error
        result = folder / "result.txt"
        reason = result.read_text(encoding="utf-8").strip() if result.is_file() else "it wrote no result"
        if code != 0 or reason != "ok":
            raise CaptureError(f"The testbench screenshot mode failed (exit code {code}): {reason}")
        for name in QT_SHOTS:
            if name.split("-")[0] not in args.groups:
                continue
            source = folder / f"{name}.png"
            if not source.is_file():
                raise CaptureError(f"The testbench did not write {name}.png.")
            out.save(name, source.read_bytes())
    finally:
        kill_tree(process)
        shutil.rmtree(folder, ignore_errors=True)


def fill_web_form(browser: Browser, values: dict[str, str]) -> None:
    """Types values into the briefing form of the web panel: label (start of it, lower case) -> value."""
    script = """(function (values) {
      var fields = document.querySelectorAll('#bfields .field');
      for (var i = 0; i < fields.length; i++) {
        var label = fields[i].getElementsByTagName('label')[0].textContent.toLowerCase();
        var input = fields[i].querySelector('input');
        if (!input) { continue; }
        for (var key in values) {
          if (label.indexOf(key) === 0) { input.value = values[key]; }
        }
      }
    })(%s)""" % json.dumps(values)
    browser.evaluate(script)


def web_briefing(browser: Browser, values: dict[str, str], name: str, height: int, out: Output) -> None:
    browser.open(WEB + "/", 420, height)
    browser.wait_for("!document.getElementById('brief').classList.contains('hidden')", "the Briefing button")
    browser.evaluate("document.getElementById('brief').click()")
    browser.wait_for("!document.getElementById('briefing').classList.contains('hidden')", "the briefing form")
    time.sleep(0.5)
    fill_web_form(browser, values)
    time.sleep(0.4)
    out.save(name, browser.screenshot())
    browser.evaluate("document.getElementById('bcancel').click()")
    time.sleep(0.5)


def go_to_phase(target: str, limit: int = 20) -> None:
    for _ in range(limit):
        if status()["phase"] == target:
            return
        api_post("/api/phase/next")
        time.sleep(1.0)
    wait_status(lambda s: s["phase"] == target, f"the phase {target}", timeout=5)


def web_screens(args: argparse.Namespace, out: Output) -> None:
    log("Web panel (testbench --offscreen, headless browser)")
    with WebTestbench(args.testbench, args.qt_bin), Browser(find_browser(args.browser)) as browser:
        api_post("/api/start-flight")
        wait_status(lambda s: s["phase"] == "Preflight" and s["flowItem"] and s["preflight"]["remainingS"] < 1795,
                    "the preparation flow")
        time.sleep(6)  # a few lines in the crew log
        wait_status(lambda s: s["flowItem"], "a flow running")
        browser.open(WEB + "/", 420, 760)
        out.save("web-preflight", browser.screenshot())
        # the page inside a frame of the size of the toolbar panel (as MSFS embeds it: it shows the minimize button)
        host = Path(tempfile.mkdtemp(prefix="vcrew-toolbar-host-")) / "host.html"
        host.write_text(f'<body style="margin:0;background:#0b0f14"><iframe src="{WEB}/" '
                        'style="border:0;width:360px;height:640px"></iframe></body>', encoding="utf-8")
        browser.open(host.as_uri(), 360, 640)
        time.sleep(1.5)
        shutil.rmtree(host.parent, ignore_errors=True)
        out.save("web-toolbar", browser.screenshot())
        browser.open(WEB + "/?host=efb", 800, 500)
        out.save("web-efb", browser.screenshot())

        go_to_phase("Before start")
        api_post("/api/primary")
        wait_status(lambda s: s["checklist"]["step"] == "awaitingResponse", "the checklist waiting for the answer")
        time.sleep(1.5)
        browser.open(WEB + "/", 420, 760)
        out.save("web-checklist", browser.screenshot())

        go_to_phase("Cruise")
        wait_status(lambda s: s["briefings"]["available"] == "approach", "the approach briefing")
        web_briefing(browser, APPROACH_VALUES, "web-briefing-approach", 640, out)


def installer_pages(args: argparse.Namespace, out: Output) -> None:
    log("Installer pages (/preview, rendered off-screen)")
    if not args.installer.is_file():
        raise CaptureError(f"The installer was not found: {args.installer}. Build it or pass --installer.")
    folder = Path(tempfile.mkdtemp(prefix="vcrew-installer-preview-"))
    try:
        try:
            result = subprocess.run([str(args.installer), f"/preview={folder}"], capture_output=True, timeout=120)
        except subprocess.TimeoutExpired as error:
            raise CaptureError("The installer preview did not finish in 120 s.") from error
        names = {"1-welcome": "installer-welcome", "3-progress": "installer-progress", "4-finish": "installer-finish"}
        if args.installer_options:
            names["2-options"] = "installer-options"
        for source, target in names.items():
            page = folder / f"{source}-150.png"
            if not page.is_file():
                raise CaptureError(f"The installer did not write {page.name} (exit code {result.returncode}).")
            out.save(target, page.read_bytes())
    finally:
        shutil.rmtree(folder, ignore_errors=True)


def run(args: argparse.Namespace) -> None:
    groups = {g.strip() for g in args.only.split(",") if g.strip()}
    unknown = groups - set(GROUPS)
    if unknown:
        raise CaptureError(f"Unknown group(s) in --only: {', '.join(sorted(unknown))}. Choose from {', '.join(GROUPS)}.")
    args.groups = groups
    if groups & {"main", "settings", "web"}:
        if not args.testbench.is_file():
            raise CaptureError(f"The testbench was not found: {args.testbench}. "
                               r"Build it (powershell scripts\build.ps1 -Preset debug) or pass --testbench.")
        if not args.qt_bin.is_dir():
            raise CaptureError(f"The Qt bin folder was not found: {args.qt_bin}. Pass --qt-bin.")
    out = Output(args.output)
    if groups & {"main", "settings"}:
        qt_screens(args, out)
    if "web" in groups:
        web_screens(args, out)
    if "installer" in groups:
        installer_pages(args, out)
    log(f"{len(out.written)} screenshots written to {args.output}")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Captures the screenshots of the Virtual Crew user manual.")
    parser.add_argument("--testbench", type=Path, default=DEFAULT_TESTBENCH, help="virtualcrew-testbench.exe")
    parser.add_argument("--installer", type=Path, default=DEFAULT_INSTALLER, help="VirtualCrewSetup.exe")
    parser.add_argument("--qt-bin", type=Path, default=DEFAULT_QT_BIN, help="folder with the Qt DLLs")
    parser.add_argument("--browser", help="msedge.exe or chrome.exe (or VIRTUALCREW_MANUAL_BROWSER)")
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT, help="folder of the PNG files")
    parser.add_argument("--only", default=",".join(GROUPS),
                        help=f"comma separated groups to capture: {', '.join(GROUPS)}")
    parser.add_argument("--installer-options", action="store_true",
                        help="also capture the installer options page (it shows folders of this machine)")
    args = parser.parse_args(argv)
    try:
        run(args)
    except CaptureError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
