#!/usr/bin/env python3
# The build CLI: cross-platform, standard library only, Python 3.12+. The game it builds is scripts/game.json.
import sys

if sys.version_info < (3, 12):
    raise SystemExit('Python 3.12 or newer is required.')
sys.dont_write_bytecode = True
from ntrbuild.cli import main

if __name__ == '__main__':
    raise SystemExit(main())
