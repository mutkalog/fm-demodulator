import fcntl
import os
from pathlib import Path
import pty
import select
import signal
import struct
import subprocess
import sys
import tempfile
import termios
import time
import wave


command = [sys.argv[1], "--tui", "--file", "/dev/zero"]


def resize(fd, rows, cols):
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))


def wait_for(fd, *markers):
    deadline = time.monotonic() + 5
    data = bytearray()
    while not all(marker in data for marker in markers):
        timeout = max(0, deadline - time.monotonic())
        assert select.select([fd], [], [], timeout)[0], data[-1000:]
        data.extend(os.read(fd, 8192))
    return data


def test_backend_diagnostics():
    master, slave = pty.openpty()
    try:
        resize(slave, 24, 80)
        with subprocess.Popen(
            [*command, "--audio", "fm_missing_pcm"],
            stdin=slave, stdout=slave, stderr=slave,
            env={**os.environ, "TERM": "xterm-256color",
                 "ALSA_CONFIG_PATH": "/dev/null"},
        ) as process:
            try:
                data = wait_for(master, b"ALSA:", b"fm_missing_pcm", b"\x1b[?1049l")
                assert process.wait(timeout=5) == 1
            finally:
                if process.poll() is None:
                    process.kill()
        assert data.index(b"\x1b[?1049l") < data.index(b"fm_missing_pcm")
    finally:
        os.close(master)
        os.close(slave)


def test_terminal(output, interrupt):
    master, slave = pty.openpty()
    try:
        original = termios.tcgetattr(slave)
        resize(slave, 8, 40)
        with subprocess.Popen(
            [*command, "--wav", output],
            stdin=slave, stdout=slave, stderr=slave,
            env={**os.environ, "TERM": "xterm-256color", "LC_ALL": "C.UTF-8"},
        ) as process:
            try:
                wait_for(master, b"Resize")
                resize(slave, 24, 80)
                process.send_signal(signal.SIGWINCH)
                wait_for(master, b"FM Receiver", b"+400.0 kHz", "▀".encode(),
                         b"PCM", b"running")
                if interrupt:
                    process.send_signal(signal.SIGINT)
                else:
                    os.write(master, b"q")
                assert process.wait(timeout=5) == (130 if interrupt else 0)
            finally:
                if process.poll() is None:
                    process.kill()
        assert termios.tcgetattr(slave) == original
        with wave.open(str(output), "rb") as audio:
            assert output.stat().st_size == 44 + audio.getnframes() * 2
    finally:
        os.close(master)
        os.close(slave)


with tempfile.TemporaryDirectory(dir=Path.cwd()) as temp:
    output = Path(temp) / "test.wav"
    result = subprocess.run(
        [*command, "--wav", output], capture_output=True, timeout=5
    )
    assert result.returncode == 1 and b"terminal" in result.stderr
    assert not output.exists()
    test_backend_diagnostics()
    test_terminal(output, interrupt=False)
    test_terminal(output, interrupt=True)
