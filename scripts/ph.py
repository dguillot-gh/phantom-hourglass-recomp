#!/usr/bin/env python3
# Old name of scripts/build.py, kept so existing commands and notes still work.
import runpy
from pathlib import Path

runpy.run_path(str(Path(__file__).with_name('build.py')), run_name='__main__')
