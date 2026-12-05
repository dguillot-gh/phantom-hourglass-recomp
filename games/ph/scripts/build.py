#!/usr/bin/env python3
# Phantom Tracks: the build CLI (engine/scripts/build.py) for Phantom Hourglass, the game this folder holds (scripts/game.json).
import os
import runpy
import sys
from pathlib import Path

GAME = Path(__file__).resolve().parents[1]
ENGINE_SCRIPTS = GAME.parents[1] / 'engine' / 'scripts'
os.environ['NTR_GAME_DIR'] = str(GAME)
sys.path.insert(0, str(ENGINE_SCRIPTS))
runpy.run_path(str(ENGINE_SCRIPTS / 'build.py'), run_name='__main__')
