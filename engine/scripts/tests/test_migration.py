# Guard the Python/CMake migration against stale entry points.
import re
import sys
import unittest
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from ntrbuild.core import ENGINE, REPO

ROOT = REPO  # the game's folder (its docs, scripts, android/, frontend/); the engine's files are under ENGINE

class MigrationTests(unittest.TestCase):
    def test_no_project_shell_build_scripts(self):
        paths = [*ROOT.joinpath('scripts').glob('*.ps1'),
                 *ROOT.joinpath('scripts').glob('*.sh'),
                 *ENGINE.joinpath('scripts').glob('*.ps1'), *ENGINE.joinpath('scripts').glob('*.sh'),
                 *ENGINE.joinpath('tools/ondevice').glob('*.sh')]
        self.assertEqual(paths, [])

    def test_no_obsolete_entry_point_references(self):
        # The files that tell people (or other tools) how to build: whichever of them this repository has.
        paths = [ROOT / name for name in ('README.md', 'NOTICE.md', 'TESTING.md', 'flake.nix')]
        paths += list(ROOT.glob('*-PORT.md'))
        paths += list(ROOT.joinpath('docs').glob('*.md'))
        paths += list(ROOT.joinpath('scripts').glob('*.md'))
        paths += list(ENGINE.parent.joinpath('.github/workflows').glob('*.yml'))
        paths += [ROOT / name for name in ('android/.gitignore', 'android/build.gradle',
                  'android/app/build.gradle', 'frontend/src/main.cpp')]
        paths += [ENGINE / name for name in ('frontend/src/game_module.cpp', 'tools/ondevice/fetch_termux_clang.py',
                  'android/build.gradle', 'android/app-common.gradle',
                  'android/src/main/java/com/ntrrecomp/engine/GameOptimizer.java')]
        paths = [path for path in paths if path.is_file()]
        self.assertIn(ROOT / 'README.md', paths)
        obsolete = re.compile(r'[\w-]+\.(?:ps1|sh)\b', re.IGNORECASE)
        for path in paths:
            with self.subTest(path=str(path.relative_to(ENGINE.parent))):
                self.assertIsNone(obsolete.search(path.read_text(encoding='utf-8')))

if __name__ == '__main__':
    unittest.main()
