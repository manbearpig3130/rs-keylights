#!/usr/bin/python3
"""linux-window.py [GUI ARGS...]: the page (rs-keylights gui) in a window of its own on Linux, apart from the
browser, as the Mac's Dock app (tools/dock-app.swift) shows it there. linux-setup.sh --desktop makes the applications
menu entry that starts it.

    python3 tools/linux-window.py [GUI ARGS...]    by default --lan; other arguments replace that
    python3 tools/linux-window.py --check          whether GTK and WebKitGTK are there for it (prints which)

It's run by the system's own python3, not rs-keylights' .venv: GTK's bindings come from the distribution (Arch:
python-gobject webkitgtk-6.0; Fedora: python3-gobject webkitgtk6.0; Debian and Ubuntu: python3-gi gir1.2-webkit-6.0,
or gir1.2-webkit2-4.1 where there's no 6.0). GTK 4 with WebKitGTK 6.0, else GTK 3 with WebKit2GTK 4.1 (or 4.0;
RS_KEYLIGHTS_WINDOW_GTK=3 takes GTK 3's where both are there).

It starts the server (uv run rs-keylights gui --no-browser ARGS, in this checkout; UV names uv if it's not on the
PATH), shows a note until the page answers (the first start reads the songs a while), and shows the page. A server
that already answers on its port, started in a terminal, is shown and left running. What the server says goes to
${XDG_STATE_HOME:-~/.local/state}/rs-keylights/gui.log, and if it stops on an error the window shows its last lines.
Closing the window (or Ctrl+Q) quits, and stops the server it started as Ctrl-C does, giving the Launchkey back.
Starting it again while it runs brings its window forward. It keeps the window's size and zoom (Ctrl +, Ctrl -,
Ctrl 0) in ${XDG_STATE_HOME:-~/.local/state}/rs-keylights/window.json, and the page's own settings (its local
storage) in ${XDG_DATA_HOME:-~/.local/share}/rs-keylights/webkit. Exports save to the Downloads folder, and links to
other sites open in the browser.
"""
from __future__ import annotations

import html
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.request
from pathlib import Path
from typing import Any, Callable, Optional, Sequence

APP_ID = "io.github.rs-keylights.window"  # (the menu entry is APP_ID.desktop, its StartupWMClass APP_ID)
TITLE = "rs-keylights"
REPO = Path(__file__).resolve().parent.parent
ICON = REPO / "tools" / "rs-keylights-icon.png"
DEFAULT_ARGS = ["--lan"]
DEFAULT_PORT = 8040
ZOOMS = [0.5, 0.67, 0.75, 0.8, 0.9, 1.0, 1.1, 1.25, 1.5, 1.75, 2.0]  # (the Mac app's)
DEFAULT_SIZE = (1280, 860)
MIN_SIZE = (480, 360)
STOP_WAIT = 8.0  # seconds the server has to stop after Ctrl-C's signal, before it's killed
TAIL = 6  # lines of the log shown when the server stops on an error
ERROR_LINE = re.compile(r"^(rs-keylights: |error: |[A-Za-z_.]*(Error|Exception)(: |$))")  # (uv's own: error: )
RUN_MARK = "--- "  # the line each start writes in the log before the server's output (as rs-keylights-gui.sh does)


# The parts that need no display (tests/test_linux_window.py)

def xdg(name: str, fallback: str) -> Path:
    """An XDG base folder: the variable only if it's absolute, as the spec has it."""
    value = os.environ.get(name, "")
    return Path(value) if value.startswith("/") else Path.home() / fallback


def state_dir() -> Path:
    return xdg("XDG_STATE_HOME", ".local/state") / "rs-keylights"


def log_path() -> Path:
    return state_dir() / "gui.log"


def pid_path() -> Path:
    return state_dir() / "window.pid"


def settings_path() -> Path:
    return state_dir() / "window.json"


def gui_args(given: Sequence[str]) -> list[str]:
    """The server's arguments: those given, else the Mac app's default (--lan)."""
    return list(given) if given else list(DEFAULT_ARGS)


def page_url(args: Sequence[str]) -> str:
    """The page's address on this computer, at the port the arguments give (--port N or --port=N)."""
    port = DEFAULT_PORT
    for i, arg in enumerate(args):
        value = arg[len("--port="):] if arg.startswith("--port=") else args[i + 1] if arg == "--port" and \
            i + 1 < len(args) else None
        if value is not None and value.isdigit():
            port = int(value)
    return f"http://127.0.0.1:{port}/"


def find_uv(env: Optional[dict[str, str]] = None) -> Optional[str]:
    """uv: UV if it's set, else on the PATH, else where its installer puts it (a menu's PATH may not have it)."""
    env = os.environ if env is None else env
    if env.get("UV"):
        return env["UV"]
    found = shutil.which("uv", path=env.get("PATH"))
    if found:
        return found
    home = Path(env.get("HOME") or Path.home())
    for place in (home / ".local/bin/uv", home / ".cargo/bin/uv"):
        if os.access(place, os.X_OK):
            return str(place)
    return None


def server_command(args: Sequence[str], uv: Optional[str], repo: Path = REPO) -> list[str]:
    """How the server's started: uv run, as from a terminal; without uv, .venv's own rs-keylights."""
    if uv:
        return [uv, "run", "rs-keylights", "gui", "--no-browser", *args]
    venv = repo / ".venv" / "bin" / "rs-keylights"
    if os.access(venv, os.X_OK):
        return [str(venv), "gui", "--no-browser", *args]
    raise FileNotFoundError(f"No uv, and no {venv}: run tools/linux-setup.sh first")


def answers(url: str, timeout: float = 2.0) -> bool:
    """Whether anything answers the page's address with HTTP (an error status is an answer too)."""
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))  # (never through a proxy)
    try:
        with opener.open(url, timeout=timeout):
            return True
    except urllib.error.HTTPError:
        return True
    except (OSError, ValueError):
        return False


def this_run(log: str) -> list[str]:
    """The log's lines since the last start's mark (all of it if there's none)."""
    lines = log.splitlines()
    for i in range(len(lines) - 1, -1, -1):
        if lines[i].startswith(RUN_MARK):
            return lines[i + 1:]
    return lines


def stopped_with(log: str, returncode: Optional[int]) -> Optional[str]:
    """What to show when the server's stopped by itself: its last lines if it stopped on an error (an error's line
    among them, or a failing exit status), else None (it just stopped: the window goes too, as the Mac app does)."""
    last = [line for line in this_run(log) if line.strip()][-TAIL:]
    failed = returncode is not None and returncode != 0
    if failed or any(ERROR_LINE.match(line) for line in last):
        shown = "\n".join(last)
        if failed and returncode is not None and returncode < 0:
            name = signal.Signals(-returncode).name if -returncode in signal.valid_signals() else str(-returncode)
            shown = (shown + "\n" if shown else "") + f"(stopped by {name})"
        return shown or f"(it stopped with exit status {returncode}, and said nothing)"
    return None


def read_log(path: Optional[Path] = None, most: int = 64 * 1024) -> str:
    """The log's end (enough for its last start's lines)."""
    path = log_path() if path is None else path
    try:
        with open(path, "rb") as f:
            f.seek(0, os.SEEK_END)
            f.seek(max(0, f.tell() - most))
            return f.read().decode("utf-8", "replace")
    except OSError:
        return ""


def is_server(pid: int) -> bool:
    """Whether the process is an rs-keylights gui (uv run's, or .venv's own)."""
    try:
        words = Path(f"/proc/{pid}/cmdline").read_bytes().split(b"\0")
    except OSError:
        return False
    return any(b"rs-keylights" in word for word in words) and b"gui" in words


def started_at(pid: int) -> Optional[str]:
    """When the process started (in clock ticks since boot): with its pid, it's that process and no later one."""
    try:
        return Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[19]
    except (OSError, IndexError):
        return None


def remember_server(pid: int, path: Optional[Path] = None) -> None:
    path = pid_path() if path is None else path
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(f"{pid} {started_at(pid) or ''}\n")


def adopted(path: Optional[Path] = None) -> Optional[int]:
    """The server this window started before (its process group's leader), if it still runs: a window that went
    without stopping it (killed, or the desktop gone) left it holding the Launchkey."""
    path = pid_path() if path is None else path
    try:
        pid_, start = (path.read_text().split() + [""])[:2]
        pid = int(pid_)
    except (OSError, ValueError):
        return None
    if is_server(pid) and start and started_at(pid) == start:
        return pid
    path.unlink(missing_ok=True)
    return None


def group_alive(pgid: int) -> bool:
    try:
        os.killpg(pgid, 0)
        return True
    except ProcessLookupError:
        return False
    except PermissionError:
        return True


def signal_group(pgid: int, sig: int) -> None:
    try:
        os.killpg(pgid, sig)
    except ProcessLookupError:
        pass


def step_zoom(zoom: float, up: bool) -> float:
    """The next zoom up or down the Mac app's steps."""
    if up:
        return next((z for z in ZOOMS if z > zoom + 0.01), zoom)
    return next((z for z in reversed(ZOOMS) if z < zoom - 0.01), zoom)


def load_settings(path: Optional[Path] = None) -> dict[str, Any]:
    path = settings_path() if path is None else path
    try:
        settings = json.loads(path.read_text())
    except (OSError, ValueError):
        return {}
    return settings if isinstance(settings, dict) else {}


def save_settings(settings: dict[str, Any], path: Optional[Path] = None) -> None:
    path = settings_path() if path is None else path
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_suffix(".tmp")
    temporary.write_text(json.dumps(settings, indent=1) + "\n")
    temporary.replace(path)


def unique_path(folder: Path, name: str) -> Path:
    """Where a download's saved: its own name in the folder, or with " 2", " 3"... if that's taken."""
    name = Path(name).name or "download"
    to = folder / name
    stem, ext = Path(name).stem, Path(name).suffix
    n = 2
    while to.exists():
        to = folder / f"{stem} {n}{ext}"
        n += 1
    return to


def same_site(url: str, page: str) -> bool:
    """The server's own pages (and the window's own notes): anything else opens in the browser."""
    from urllib.parse import urlsplit
    to, home = urlsplit(url), urlsplit(page)
    if to.scheme not in ("http", "https"):
        return True
    return (to.hostname, to.port) == (home.hostname, home.port)


def note_page(body: str) -> str:
    return ("<!doctype html><meta charset='utf-8'><meta name='color-scheme' content='light dark'>"
            "<style>html { height: 100%; display: grid; place-items: center; font: 15px system-ui, sans-serif; "
            "color: #888; text-align: center } pre { text-align: left; font-size: 13px; white-space: pre-wrap; "
            "max-width: 90vw; color: CanvasText } h1 { font-size: 17px; color: CanvasText }</style>" + body)


WAITING = note_page("<p>Starting rs-keylights&hellip;<br>Its first start reads the songs, which takes a while "
                    "longer.</p>")


def failed_page(title: str, said: str) -> str:
    return note_page(f"<div><h1>{html.escape(title)}</h1><pre>{html.escape(said)}</pre>"
                     f"<p>Its whole log: {html.escape(str(log_path()))}</p></div>")


def load_toolkit() -> tuple[Any, Any, Any, Any, int]:
    """GTK and WebKit: GTK 4 with WebKitGTK 6.0, else GTK 3 with WebKit2GTK 4.1 or 4.0. (Gtk, Gdk, WebKit, GLib,
    GTK's major version); ImportError or ValueError if neither's there."""
    import gi
    pairs = [("4.0", "6.0", "WebKit"), ("3.0", "4.1", "WebKit2"), ("3.0", "4.0", "WebKit2")]
    if os.environ.get("RS_KEYLIGHTS_WINDOW_GTK") == "3":  # (GTK 3's route, where GTK 4's is there too: to try it)
        pairs = pairs[1:]
    for gtk, webkit, name in pairs:
        try:  # (WebKit's first: a version of GTK required can't be taken back for the next)
            gi.require_version(name, webkit)
            gi.require_version("Gtk", gtk)
            gi.require_version("Gdk", gtk)
        except ValueError:
            continue
        from gi.repository import GLib
        GLib.set_prgname(APP_ID)  # (X11's WM_CLASS, the menu entry's StartupWMClass: before GDK 3's import starts it)
        from gi.repository import Gdk, Gtk
        if gtk == "3.0":
            Gdk.set_program_class(APP_ID)  # (else GDK 3's is the name with a capital: Io.github.…)
        web = __import__("gi.repository." + name, fromlist=[name])
        return Gtk, Gdk, web, GLib, int(gtk[0])
    raise ValueError("neither GTK 4 with WebKitGTK 6.0 nor GTK 3 with WebKit2GTK 4.1 is installed")


INSTALL_HINT = ("GTK and WebKitGTK for the system's python3 are needed for rs-keylights' window. Arch: sudo pacman -S "
                "python-gobject webkitgtk-6.0; Fedora: sudo dnf install python3-gobject webkitgtk6.0; Debian and "
                "Ubuntu: sudo apt install python3-gi gir1.2-webkit-6.0 (or gir1.2-webkit2-4.1)")


# The window

def run(given: Sequence[str]) -> int:
    if Path("/proc/driver/nvidia/version").exists():
        # (NVIDIA's own driver: WebKitGTK's DMA-BUF renderer gives it a blank window on many setups)
        os.environ.setdefault("WEBKIT_DISABLE_DMABUF_RENDERER", "1")
    try:
        Gtk, Gdk, WebKit, GLib, major = load_toolkit()
    except (ImportError, ValueError) as exc:
        print(f"linux-window.py: {exc}. {INSTALL_HINT}", file=sys.stderr)
        return 1
    from gi.repository import Gio

    GLib.set_application_name(TITLE)
    gtk4 = major == 4
    args = gui_args(given)
    url = page_url(args)

    class Window:
        def __init__(self, app: Any) -> None:
            self.app = app
            self.settings = load_settings()
            self.ours: Optional[int] = None  # the server's process group, while this window's is the one running
            self.process: Optional[subprocess.Popen[bytes]] = None  # (the server, when this window started it)
            self.loaded = False  # the page asked for (not a note)
            self.probing = False
            self.stopping = False
            self.again = False  # started again while stopping: a new window once this one's server has stopped
            self.failed = False  # an error shown: the window stays till it's closed
            self.downloads: dict[Any, Path] = {}
            self.make()

        # The window and the page

        def make(self) -> None:
            data = xdg("XDG_DATA_HOME", ".local/share") / "rs-keylights" / "webkit"
            cache = xdg("XDG_CACHE_HOME", ".cache") / "rs-keylights" / "webkit"
            if gtk4:
                session = WebKit.NetworkSession.new(str(data), str(cache))
                web = WebKit.WebView(network_session=session)
                session.connect("download-started", self.download_started)
            else:
                manager = WebKit.WebsiteDataManager(base_data_directory=str(data), base_cache_directory=str(cache))
                context = WebKit.WebContext.new_with_website_data_manager(manager)
                web = WebKit.WebView.new_with_context(context)
                context.connect("download-started", self.download_started)
            self.web = web
            prefs = web.get_settings()
            prefs.set_enable_developer_extras(True)  # (Inspect Element, in the page's right-click menu)
            prefs.set_javascript_can_access_clipboard(True)  # (the phone link's Copy)
            prefs.set_enable_fullscreen(True)  # (the page's full screen)
            prefs.set_media_playback_requires_user_gesture(False)
            zoom = self.settings.get("zoom")
            if isinstance(zoom, (int, float)) and ZOOMS[0] <= zoom <= ZOOMS[-1]:
                web.set_zoom_level(float(zoom))
            web.connect("decide-policy", self.decide_policy)
            web.connect("create", self.create)
            web.connect("load-failed", self.load_failed)
            web.connect("web-process-terminated", self.web_process_terminated)
            web.connect("permission-request", self.permission_request)

            window = Gtk.ApplicationWindow(application=self.app, title=TITLE)
            self.window = window
            width, height = self.settings.get("size") or DEFAULT_SIZE
            window.set_default_size(max(int(width), MIN_SIZE[0]), max(int(height), MIN_SIZE[1]))
            window.set_size_request(*MIN_SIZE)
            if gtk4:
                theme = Gtk.IconTheme.get_for_display(Gdk.Display.get_default())
                theme.add_search_path(str(ICON.parent))
                window.set_icon_name(ICON.stem)
                window.set_child(web)
                window.connect("close-request", lambda *_: self.close_request())
            else:
                try:
                    window.set_icon_from_file(str(ICON))
                except GLib.Error:
                    pass
                window.add(web)
                window.connect("delete-event", lambda *_: self.close_request())
            if self.settings.get("maximized"):
                window.maximize()
            for name, keys, do in (
                ("zoom-in", ["<Control>plus", "<Control>equal", "<Control>KP_Add"], lambda: self.zoom(True)),
                ("zoom-out", ["<Control>minus", "<Control>KP_Subtract"], lambda: self.zoom(False)),
                ("zoom-reset", ["<Control>0", "<Control>KP_0"], lambda: self.zoom(None)),
                ("reload", ["<Control>r", "F5"], self.reload),
                ("fullscreen", ["F11"], self.toggle_fullscreen),
                ("close", ["<Control>w", "<Control>q"], self.close_request),
            ):
                action = Gio.SimpleAction.new(name, None)
                action.connect("activate", lambda _action, _param, do=do: do())
                window.add_action(action)
                self.app.set_accels_for_action("win." + name, keys)
            self.waiting()
            if gtk4:
                window.present()
            else:
                window.show_all()

        def waiting(self) -> None:
            self.loaded = False
            self.web.load_html(WAITING, None)

        def fail(self, title: str, said: str) -> None:
            self.failed = True
            self.loaded = False
            self.web.load_html(failed_page(title, said), None)
            self.window.present()

        def zoom(self, up: Optional[bool]) -> None:
            to = 1.0 if up is None else step_zoom(self.web.get_zoom_level(), up)
            self.web.set_zoom_level(to)
            self.settings["zoom"] = to
            save_settings(self.settings)

        def reload(self) -> None:
            if self.loaded:
                self.web.reload()

        def fullscreened(self) -> bool:
            if gtk4:
                return bool(self.window.is_fullscreen())
            surface = self.window.get_window()
            return bool(surface and surface.get_state() & Gdk.WindowState.FULLSCREEN)

        def toggle_fullscreen(self) -> None:
            if self.fullscreened():
                self.window.unfullscreen()
            else:
                self.window.fullscreen()

        def remember_size(self) -> None:
            maximized = bool(self.window.is_maximized())
            self.settings["maximized"] = maximized
            if not maximized and not self.fullscreened():
                size = self.window.get_default_size() if gtk4 else self.window.get_size()
                width, height = (size[0], size[1]) if isinstance(size, tuple) else (size.width, size.height)
                if width > 0 and height > 0:
                    self.settings["size"] = [width, height]
            save_settings(self.settings)

        # The page's requests

        def decide_policy(self, _web: Any, decision: Any, kind: Any) -> bool:
            types = WebKit.PolicyDecisionType
            if kind in (types.NAVIGATION_ACTION, types.NEW_WINDOW_ACTION):
                action = decision.get_navigation_action()
                to = action.get_request().get_uri()
                if not same_site(to, url):
                    if kind == types.NEW_WINDOW_ACTION or \
                            action.get_navigation_type() == WebKit.NavigationType.LINK_CLICKED:
                        decision.ignore()
                        self.open_outside(to)
                        return True
                elif kind == types.NEW_WINDOW_ACTION:  # (a link to a new window of the page's own: here)
                    decision.ignore()
                    self.web.load_uri(to)
                    return True
                return False
            if kind == types.RESPONSE:
                response = decision.get_response()
                headers = response.get_http_headers()
                disposition = (headers.get_one("Content-Disposition") or "") if headers is not None else ""
                if disposition.lower().startswith("attachment") or not decision.is_mime_type_supported():
                    decision.download()
                    return True
            return False

        def create(self, _web: Any, action: Any) -> None:
            to = action.get_request().get_uri()
            if same_site(to, url):
                self.web.load_uri(to)
            else:
                self.open_outside(to)
            return None

        def open_outside(self, to: str) -> None:
            try:
                Gio.AppInfo.launch_default_for_uri(to, None)
            except GLib.Error as exc:
                print(f"linux-window.py: couldn't open {to}: {exc.message}", file=sys.stderr)

        def permission_request(self, _web: Any, request: Any) -> bool:
            # (the page's own: the clipboard, and media and their devices should it ask; nothing else)
            allowed = tuple(getattr(WebKit, name) for name in (
                "ClipboardPermissionRequest", "UserMediaPermissionRequest", "DeviceInfoPermissionRequest")
                if hasattr(WebKit, name))
            if isinstance(request, allowed) and self.loaded:
                request.allow()
            else:
                request.deny()
            return True

        def load_failed(self, _web: Any, _event: Any, failing: str, error: Any) -> bool:
            # The server gone while the page shows (restarted in a terminal, say): the note again till it answers.
            # (A download's navigation ends with WebKit's own error, and a cancelled one with its own: not these.)
            cancelled = error.matches(WebKit.NetworkError.quark(), WebKit.NetworkError.CANCELLED)
            policy = error.matches(WebKit.PolicyError.quark(),
                                   WebKit.PolicyError.FRAME_LOAD_INTERRUPTED_BY_POLICY_CHANGE)
            if not self.loaded or cancelled or policy or not same_site(failing, url):
                return False
            self.waiting()
            return True

        def web_process_terminated(self, _web: Any, _reason: Any) -> None:
            if self.loaded:
                self.web.reload()
            elif not self.failed:
                self.waiting()

        # Downloads, to the Downloads folder

        def download_started(self, _owner: Any, download: Any) -> None:
            download.connect("decide-destination", self.decide_destination)
            download.connect("finished", self.download_finished)
            download.connect("failed", self.download_failed)

        def decide_destination(self, download: Any, suggested: str) -> bool:
            folder = GLib.get_user_special_dir(GLib.UserDirectory.DIRECTORY_DOWNLOAD)
            folder = Path(folder) if folder else Path.home() / "Downloads"
            folder.mkdir(parents=True, exist_ok=True)
            to = unique_path(folder, suggested)
            self.downloads[download] = to
            download.set_destination(str(to) if gtk4 else to.as_uri())
            return True

        def download_finished(self, download: Any) -> None:
            to = self.downloads.pop(download, None)
            if to is not None and to.exists():
                self.notify(f"Saved {to.name} in {to.parent}")

        def download_failed(self, download: Any, error: Any) -> None:
            to = self.downloads.pop(download, None)
            if not error.matches(WebKit.DownloadError.quark(), WebKit.DownloadError.CANCELLED_BY_USER):
                self.notify(f"Couldn't save {to.name if to else 'the download'}: {error.message}")

        def notify(self, text: str) -> None:
            note = Gio.Notification.new(TITLE)
            note.set_body(text)
            self.app.send_notification(None, note)

        # The server

        def start(self) -> None:
            pid = adopted()
            if pid is not None:  # (one this window started before, left running)
                self.ours = pid
                self.tick_soon()
                return
            threading.Thread(target=self.start_unless_answered, daemon=True).start()

        def start_unless_answered(self) -> None:
            elsewhere = answers(url)
            GLib.idle_add(self.started if elsewhere else self.launch)

        def launch(self) -> bool:
            try:
                command = server_command(args, find_uv())
                log = log_path()
                log.parent.mkdir(parents=True, exist_ok=True)
                with open(log, "ab") as out:
                    out.write(f"{RUN_MARK}{time.strftime('%c')}: {' '.join(command)}\n".encode())
                    out.flush()
                    env = dict(os.environ, PYTHONUNBUFFERED="1")
                    env.pop("WEBKIT_DISABLE_DMABUF_RENDERER", None)
                    # (a process group of its own, uv's and the server's, for Ctrl-C's signal to reach both)
                    self.process = subprocess.Popen(command, cwd=REPO, stdin=subprocess.DEVNULL, stdout=out,
                                                    stderr=subprocess.STDOUT, env=env, start_new_session=True)
            except OSError as exc:
                self.fail("rs-keylights didn't start", str(exc))
                return False
            self.ours = self.process.pid
            remember_server(self.process.pid)
            self.started()
            return False

        def started(self) -> bool:
            self.tick_soon()
            return False

        def tick_soon(self) -> None:
            GLib.timeout_add(500, self.tick)

        def tick(self) -> bool:
            """Every half second: the page asked for once the server answers, and whether the server still runs."""
            if self.stopping:
                return False
            if self.ours is not None and not self.running():
                self.ours = None
                pid_path().unlink(missing_ok=True)
                said = stopped_with(read_log(), self.process.returncode if self.process else None)
                if said is None:
                    self.quit()
                else:
                    self.fail("rs-keylights stopped", said)
                return False
            if not self.loaded and not self.probing and not self.failed:
                self.probing = True
                threading.Thread(target=self.probe, daemon=True).start()
            return True

        def running(self) -> bool:
            if self.process is not None:
                return self.process.poll() is None
            return self.ours is not None and is_server(self.ours)

        def probe(self) -> None:
            answered = answers(url)
            GLib.idle_add(self.probed, answered)

        def probed(self, answered: bool) -> bool:
            self.probing = False
            if answered and not self.loaded and not self.failed and not self.stopping:
                self.loaded = True
                self.web.load_uri(url)
            return False

        # Quitting

        def close_request(self) -> bool:
            if not self.stopping:
                self.remember_size()
                self.quit()
            return True  # (the window goes as the app quits)

        def quit(self) -> None:
            """Stops the server this window started as Ctrl-C does (killed if it hasn't stopped in STOP_WAIT s),
            then quits. A server it didn't start is left running."""
            if self.stopping:
                return
            self.stopping = True
            self.window.set_visible(False)
            pgid = self.ours
            if pgid is None:
                self.app.quit()
                return
            self.app.hold()
            signal_group(pgid, signal.SIGINT)
            deadline = time.monotonic() + STOP_WAIT

            def wait() -> bool:
                if self.process is not None:
                    self.process.poll()  # (reaped: else its zombie keeps the group)
                if group_alive(pgid) and time.monotonic() < deadline:
                    return True
                if group_alive(pgid):
                    print(f"linux-window.py: the server didn't stop in {STOP_WAIT:g} s: killed", file=sys.stderr)
                    signal_group(pgid, signal.SIGKILL)
                    if self.process is not None:
                        self.process.wait(timeout=STOP_WAIT)
                pid_path().unlink(missing_ok=True)
                self.app.release()
                self.app.quit()
                return False

            GLib.timeout_add(100, wait)

    flags = getattr(Gio.ApplicationFlags, "DEFAULT_FLAGS", Gio.ApplicationFlags.FLAGS_NONE)
    app = Gtk.Application(application_id=APP_ID, flags=flags)
    windows: list[Window] = []

    def activate(_app: Any) -> None:
        if windows and windows[0].stopping:  # (started again as it quits: a new one once the Launchkey's free)
            windows[0].again = True
            return
        if windows:  # (started again: this one's brought forward)
            windows[0].window.present()
            return
        window = Window(app)
        windows.append(window)
        window.start()

    def stop(*_: Any) -> bool:  # (kill, logging out, Ctrl-C in its terminal: as closing the window)
        if windows:
            windows[0].close_request()
        else:
            app.quit()
        return True

    app.connect("activate", activate)
    try:  # (GLibUnix's, where GLib's own is deprecated: PyGObject 3.52 on)
        import gi
        gi.require_version("GLibUnix", "2.0")
        from gi.repository import GLibUnix
        add_signal: Callable[..., Any] = GLibUnix.signal_add
    except (ImportError, ValueError):
        add_signal = GLib.unix_signal_add
    for sig in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
        add_signal(GLib.PRIORITY_DEFAULT, sig, stop)
    status = app.run([sys.argv[0]])  # (the arguments are the server's, not GTK's)
    if windows and windows[0].again:  # (this process's hold on APP_ID goes with its bus connection, closed on exec)
        os.execv(sys.executable, [sys.executable, str(Path(__file__).resolve()), *given])
    return status


def check() -> int:
    try:
        Gtk, _Gdk, WebKit, _GLib, major = load_toolkit()
    except (ImportError, ValueError) as exc:
        print(f"no: {exc}", file=sys.stderr)
        return 1
    import gi
    name = "WebKitGTK 6.0" if major == 4 else f"WebKit2GTK {gi.get_required_version('WebKit2')}"
    print(f"GTK {major} with {name}")
    return 0


if __name__ == "__main__":
    if sys.argv[1:] == ["--check"]:
        sys.exit(check())
    sys.exit(run(sys.argv[1:]))
