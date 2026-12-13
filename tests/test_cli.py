import array
import ctypes
import math
import os
from pathlib import Path
import select
import signal
import subprocess
import sys
import tempfile
import wave


executable = str(Path(sys.argv[1]).resolve())


def run(*args, success=True):
    result = subprocess.run(
        [executable, *map(str, args)], capture_output=True, text=True, timeout=15
    )
    assert (result.returncode == 0) == success, result.stderr
    return result


def test_signals(directory, signum):
    directory.mkdir()
    libc = ctypes.CDLL(None, use_errno=True)
    libc.inotify_init1.argtypes = [ctypes.c_int]
    libc.inotify_add_watch.argtypes = [
        ctypes.c_int, ctypes.c_char_p, ctypes.c_uint32
    ]
    watch = libc.inotify_init1(os.O_CLOEXEC | os.O_NONBLOCK)
    assert watch >= 0
    process = None
    try:
        assert libc.inotify_add_watch(watch, os.fsencode(directory), 0x100) >= 0
        output = directory / "output.wav"
        process = subprocess.Popen(
            [executable, "--file", "/dev/zero", "--wav", str(output)],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        )
        assert select.select([watch], [], [], 10)[0], "WAV output was not opened"
        assert b"output.wav" in os.read(watch, 4096)
        process.send_signal(signum)
        _, stderr = process.communicate(timeout=10)
        assert process.returncode == 128 + signum, stderr
        with wave.open(str(output), "rb") as audio:
            assert audio.getnchannels() == 1
            assert output.stat().st_size == 44 + audio.getnframes() * 2
    finally:
        if process is not None and process.poll() is None:
            process.kill()
            process.communicate()
        os.close(watch)


with tempfile.TemporaryDirectory(prefix="cli-test-", dir=Path.cwd()) as temp:
    directory = Path(temp)
    iq = directory / "tone.iq"
    output = directory / "tone.wav"
    values = array.array("f")
    phase = 0.0
    count = 80003
    for i in range(count):
        phase += 2 * math.pi * 20000 / 800000 * math.sin(2 * math.pi * 1000 * i / 800000)
        values.extend((math.cos(phase), math.sin(phase)))
    iq.write_bytes(values.tobytes())
    run("--file", iq, "--sample-rate", 800000, "--wav", output)
    with wave.open(str(output), "rb") as audio:
        assert audio.getnchannels() == 1
        assert audio.getsampwidth() == 2
        assert audio.getframerate() == 48000
        assert abs(audio.getnframes() - count * 48000 / 800000) < 2
        assert any(audio.readframes(audio.getnframes()))
    run(iq, "--audio", "null", "--deemphasis", 50)
    run("--file", iq, "--audio-rate", 44100, "--wav", output)
    with wave.open(str(output), "rb") as audio:
        assert audio.getframerate() == 44100
        assert abs(audio.getnframes() - count * 44100 / 800000) < 2
    empty = directory / "empty.iq"
    empty.touch()
    run("--file", empty, "--wav", output)
    with wave.open(str(output), "rb") as audio:
        assert audio.getnframes() == 0
    empty.write_bytes(b"x")
    run("--file", empty, "--wav", output, success=False)
    run("--file", directory / "missing.iq", "--wav", output, success=False)
    run("--file", iq, "--wav", directory / "missing" / "out.wav", success=False)
    run("--file", iq, "--sample-rate", 0, success=False)
    run("--file", iq, "--deemphasis", 51, success=False)
    for frequency in ("nan", "inf", "-inf", "0", "-1", "100e6junk"):
        result = run("--hackrf", "--frequency", frequency, success=False)
        assert result.returncode == 2, result.stderr
    for args in (
        (),
        ("--hackrf",),
        ("--file", iq, "--hackrf"),
        ("--file", iq, str(iq)),
        ("--file", iq, "--frequency", "100e6"),
        ("--file", iq, "--wav", output, "--audio", "null"),
        ("--file", iq, "--file", iq),
        ("--file", iq, "--sample-rate", "4294967296"),
        ("--file", iq, "--audio-rate", "-1"),
        ("--file", iq, "--sample-rate", "800000junk"),
        ("--unknown",),
        ("--file",),
    ):
        result = run(*args, success=False)
        assert result.returncode == 2, result.stderr
    run("--file", iq, "--wav", iq, success=False)
    alias = directory / "alias.iq"
    os.link(iq, alias)
    run("--file", iq, "--wav", alias, success=False)
    assert iq.read_bytes() == values.tobytes()
    run("--help")
    test_signals(directory / "sigint", signal.SIGINT)
    test_signals(directory / "sigterm", signal.SIGTERM)

print("CLI tests passed")
