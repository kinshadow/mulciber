"""Loads the libraries beside this file. Not for plugins."""

import ctypes
import os
import pathlib
import sys


def load(name: str) -> ctypes.CDLL:
    here = pathlib.Path(__file__).resolve().parent
    if sys.platform == "win32":
        # The app's folder has the C++ runtime that the libraries need.
        os.add_dll_directory(str(pathlib.Path(sys.prefix).parent))
        file = f"{name}.dll"
    else:
        file = f"{name}.dylib" if sys.platform == "darwin" else f"{name}.so"
    return ctypes.CDLL(str(here / file))
