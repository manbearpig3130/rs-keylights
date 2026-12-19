import importlib.util
import signal
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

import pytest

WINDOW_SCRIPT = Path(__file__).resolve().parent.parent / "tools" / "linux-window.py"
spec = importlib.util.spec_from_file_location("linux_window", WINDOW_SCRIPT)
assert spec is not None and spec.loader is not None
window = importlib.util.module_from_spec(spec)
spec.loader.exec_module(window)  # (GTK's imported only as the window starts: none of this needs a display)
PROC = Path("/proc/self/stat").exists()


def test_the_server_gets_the_mac_apps_arguments_unless_others_are_given():
    assert window.gui_args([]) == ["--lan"]
    assert window.gui_args(["--port", "8041"]) == ["--port", "8041"]


def test_the_page_is_at_the_port_the_arguments_give():
    assert window.page_url(["--lan"]) == "http://127.0.0.1:8040/"
    assert window.page_url(["--lan", "--port", "8041"]) == "http://127.0.0.1:8041/"
    assert window.page_url(["--port=8042", "--trace", "t.jsonl"]) == "http://127.0.0.1:8042/"
    assert window.page_url(["--port"]) == "http://127.0.0.1:8040/"


def test_the_server_is_started_with_uv_run_else_the_venvs_own(tmp_path):
    assert window.server_command(["--lan"], "/usr/bin/uv", tmp_path) == [
        "/usr/bin/uv", "run", "rs-keylights", "gui", "--no-browser", "--lan"]
    with pytest.raises(FileNotFoundError, match="linux-setup.sh"):
        window.server_command(["--lan"], None, tmp_path)
    venv = tmp_path / ".venv" / "bin" / "rs-keylights"
    venv.parent.mkdir(parents=True)
    venv.write_text("#!/bin/sh\n")
    venv.chmod(0o755)
    assert window.server_command(["--lan"], None, tmp_path) == [str(venv), "gui", "--no-browser", "--lan"]


def test_uv_is_found_where_a_menus_path_may_not_have_it(tmp_path):
    assert window.find_uv({"UV": "/opt/uv", "PATH": "", "HOME": str(tmp_path)}) == "/opt/uv"
    assert window.find_uv({"PATH": str(tmp_path / "none"), "HOME": str(tmp_path)}) is None
    uv = tmp_path / ".local" / "bin" / "uv"
    uv.parent.mkdir(parents=True)
    uv.write_text("#!/bin/sh\n")
    uv.chmod(0o755)
    assert window.find_uv({"PATH": str(tmp_path / "none"), "HOME": str(tmp_path)}) == str(uv)
    assert window.find_uv({"PATH": str(uv.parent), "HOME": "/nowhere"}) == str(uv)


def test_xdg_folders_are_taken_only_when_absolute(monkeypatch, tmp_path):
    monkeypatch.setenv("HOME", str(tmp_path))
    monkeypatch.setenv("XDG_STATE_HOME", "relative")
    assert window.log_path() == tmp_path / ".local/state/rs-keylights/gui.log"
    monkeypatch.setenv("XDG_STATE_HOME", str(tmp_path / "state"))
    assert window.log_path() == tmp_path / "state/rs-keylights/gui.log"


LOG = """--- Fri 18 Dec 2026: uv run rs-keylights gui --no-browser --lan
rs-keylights: an earlier start's error
--- Sat 19 Dec 2026: uv run rs-keylights gui --no-browser --lan
"""


def test_a_server_stopped_on_an_error_shows_its_last_lines():
    said = LOG + "Indexing songs\n" + "".join(f"line {n}\n" for n in range(8)) + \
        "Traceback (most recent call last):\n  File x\nOSError: Port 8040 is in use\n"
    shown = window.stopped_with(said, 1)
    assert shown is not None and shown.splitlines() == [
        "line 5", "line 6", "line 7", "Traceback (most recent call last):", "  File x", "OSError: Port 8040 is in use"]
    shown = window.stopped_with(LOG + "rs-keylights: No Rocksmith songs in /x\n", 1)
    assert shown == "rs-keylights: No Rocksmith songs in /x"
    assert window.stopped_with(LOG + "error: Failed to spawn: `rs-keylights`\n", 2) == \
        "error: Failed to spawn: `rs-keylights`"


def test_a_server_that_just_stopped_closes_the_window():
    assert window.stopped_with(LOG + "8319 arrangements. Ctrl-C stops.\n", 0) is None
    assert window.stopped_with(LOG, None) is None  # (not this window's: no exit status; the earlier error's not this run's)


def test_a_failing_exit_shows_what_it_said_and_how_it_stopped():
    assert window.stopped_with(LOG + "Reading the songs\n", -signal.SIGKILL) == "Reading the songs\n(stopped by SIGKILL)"
    assert window.stopped_with(LOG, 3) == "(it stopped with exit status 3, and said nothing)"


def test_the_log_is_read_from_its_end(tmp_path):
    log = tmp_path / "gui.log"
    log.write_text("x" * 100_000 + "\n" + LOG + "the end\n")
    said = window.read_log(log)
    assert len(said) <= 64 * 1024 and window.this_run(said) == ["the end"]
    assert window.read_log(tmp_path / "none") == ""


class Missing(BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(404)
        self.end_headers()

    def log_message(self, *_args):
        pass


def test_a_server_answers_with_any_status_and_a_closed_port_doesnt():
    server = ThreadingHTTPServer(("127.0.0.1", 0), Missing)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    port = server.server_address[1]
    try:
        assert window.answers(f"http://127.0.0.1:{port}/")
    finally:
        server.shutdown()
        server.server_close()
    assert not window.answers(f"http://127.0.0.1:{port}/", timeout=1)


def sleeper(*words):  # (a process with rs-keylights gui in its command, or not, that stops on SIGINT)
    code = "import signal, sys, time\nsignal.signal(signal.SIGINT, lambda *_: sys.exit(0))\ntime.sleep(30)"
    return subprocess.Popen([sys.executable, "-c", code, *words], start_new_session=True)


@pytest.mark.skipif(not PROC, reason="the window's server is found in /proc (Linux)")
def test_a_server_this_window_started_before_is_adopted_and_no_other(tmp_path):
    pidfile = tmp_path / "window.pid"
    ours, other = sleeper("rs-keylights", "gui"), sleeper("something", "else")
    try:
        time.sleep(0.2)
        window.remember_server(ours.pid, pidfile)
        assert window.adopted(pidfile) == ours.pid
        pidfile.write_text(f"{ours.pid} 1\n")  # (that pid, but a process started at another time)
        assert window.adopted(pidfile) is None and not pidfile.exists()
        window.remember_server(other.pid, pidfile)
        assert window.adopted(pidfile) is None
        assert window.adopted(tmp_path / "none") is None
    finally:
        for process in (ours, other):
            process.kill()
            process.wait()


def test_the_servers_process_group_is_stopped_as_ctrl_c_does():
    process = sleeper("rs-keylights", "gui")
    time.sleep(0.3)
    assert window.group_alive(process.pid)
    window.signal_group(process.pid, signal.SIGINT)
    assert process.wait(timeout=5) == 0
    assert not window.group_alive(process.pid)
    window.signal_group(process.pid, signal.SIGINT)  # (gone: nothing to do)


def test_zoom_steps_are_the_mac_apps():
    assert window.step_zoom(1.0, True) == 1.1
    assert window.step_zoom(1.0, False) == 0.9
    assert window.step_zoom(2.0, True) == 2.0
    assert window.step_zoom(0.5, False) == 0.5
    assert window.step_zoom(1.17, True) == 1.25


def test_the_windows_settings_are_kept(tmp_path):
    path = tmp_path / "state" / "window.json"
    assert window.load_settings(path) == {}
    window.save_settings({"zoom": 1.25, "size": [1000, 700], "maximized": False}, path)
    assert window.load_settings(path) == {"zoom": 1.25, "size": [1000, 700], "maximized": False}
    path.write_text("[1, 2]")
    assert window.load_settings(path) == {}


def test_a_download_takes_a_free_name_in_the_folder(tmp_path):
    assert window.unique_path(tmp_path, "Song.mid") == tmp_path / "Song.mid"
    (tmp_path / "Song.mid").write_text("")
    (tmp_path / "Song 2.mid").write_text("")
    assert window.unique_path(tmp_path, "Song.mid") == tmp_path / "Song 3.mid"
    assert window.unique_path(tmp_path, "../../x/Song.wav") == tmp_path / "Song.wav"
    assert window.unique_path(tmp_path, "") == tmp_path / "download"


def test_only_the_servers_own_pages_show_in_the_window():
    page = "http://127.0.0.1:8040/"
    assert window.same_site("http://127.0.0.1:8040/api/state", page)
    assert window.same_site("about:blank", page) and window.same_site("blob:http://127.0.0.1:8040/x", page)
    assert not window.same_site("http://127.0.0.1:8042/", page)
    assert not window.same_site("https://github.com/x", page)


def test_the_error_shown_is_the_logs_text_not_markup():
    shown = window.failed_page("rs-keylights stopped", "<script>alert(1)</script>")
    assert "<script>alert" not in shown and "&lt;script&gt;" in shown
