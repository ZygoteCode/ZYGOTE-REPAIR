"""Training belongs to the hours in which nobody uses the computer.

away()     True when nobody touched mouse or keyboard for some minutes, nothing runs in full screen, and the graphics card is free
touched()  True when somebody is back (cheap: asked before every step)

Files in ML/runs: `stop` ends everything at the next step; `always` lets the training run beside the user."""
from __future__ import annotations

import os
import ctypes
import subprocess
import sys
import time
from pathlib import Path

RUNS = Path(os.environ.get("ZYREPAIR_LAB", Path(__file__).resolve().parents[1])) / "runs"
WAIT = 180.0  # seconds without input after which training may begin
PAUSED = 75   # exit code of a run that made room for the user


class _Last(ctypes.Structure):
    _fields_ = [("size", ctypes.c_uint), ("time", ctypes.c_uint)]


def idle() -> float:
    """Seconds since the last input of the user."""
    if sys.platform != "win32":
        return 1e9
    last = _Last(ctypes.sizeof(_Last), 0)
    ctypes.windll.user32.GetLastInputInfo(ctypes.byref(last))
    return ((ctypes.windll.kernel32.GetTickCount() - last.time) & 0xFFFFFFFF) / 1000.0


def full_screen() -> bool:
    """A film, a game or a presentation fills the screen."""
    if sys.platform != "win32":
        return False
    state = ctypes.c_int(0)
    ctypes.windll.shell32.SHQueryUserNotificationState(ctypes.byref(state))
    return state.value in (2, 3, 4)


def busy() -> bool:
    """Somebody else works on the graphics card."""
    try:
        r = subprocess.run(["nvidia-smi", "--query-gpu=utilization.gpu", "--format=csv,noheader,nounits"], capture_output=True, text=True, timeout=10, creationflags=0x08000000 if sys.platform == "win32" else 0)
        return float(r.stdout.split()[0]) > 40
    except Exception:
        return False


def free(megabytes: float = 1500) -> bool:
    """No other training holds the memory of the graphics card."""
    try:
        r = subprocess.run(["nvidia-smi", "--query-gpu=memory.used", "--format=csv,noheader,nounits"], capture_output=True, text=True, timeout=10, creationflags=0x08000000 if sys.platform == "win32" else 0)
        return float(r.stdout.split()[0]) < megabytes
    except Exception:
        return True


def always() -> bool:
    return (RUNS / "always").exists()


def stopped() -> bool:
    return (RUNS / "stop").exists()


def away() -> bool:
    return always() or (idle() > WAIT and not full_screen() and not busy())


def touched() -> bool:
    return not always() and (idle() < 1.5 or full_screen())


def wait(say=print) -> bool:
    """Returns when the computer is free; False when everything is to end."""
    said = False
    while not away():
        if stopped():
            return False
        if not said:
            say(time.strftime("%H:%M"), "waiting: the computer is in use", flush=True)
            said = True
        time.sleep(5)
    return not stopped()
