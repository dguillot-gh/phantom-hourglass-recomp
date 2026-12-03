#!/usr/bin/env python3
# Cross-platform entry point: standard library only, Python 3.12+.
import sys

if sys.version_info < (3, 12):
    raise SystemExit('Python 3.12 or newer is required.')
sys.dont_write_bytecode = True
from phbuild.cli import main

if __name__ == '__main__':
    raise SystemExit(main())
