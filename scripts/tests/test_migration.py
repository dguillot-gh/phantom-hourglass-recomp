# Guard the Python/CMake migration against stale entry points.
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

class MigrationTests(unittest.TestCase):
    def test_no_project_shell_build_scripts(self):
        paths = [*ROOT.joinpath('scripts').glob('*.ps1'),
                 *ROOT.joinpath('scripts').glob('*.sh'),
                 *ROOT.joinpath('tools/ondevice').glob('*.sh')]
        self.assertEqual(paths, [])

    def test_no_obsolete_entry_point_references(self):
        # The files that tell people (or other tools) how to build: whichever of them this repository has.
        paths = [ROOT / name for name in ('README.md', 'NOTICE.md', 'TESTING.md', 'flake.nix')]
        paths += list(ROOT.glob('*-PORT.md'))
        paths += list(ROOT.joinpath('docs').glob('*.md'))
        paths += list(ROOT.joinpath('scripts').glob('*.md'))
        paths += list(ROOT.joinpath('.github/workflows').glob('*.yml'))
        paths += [ROOT / name for name in ('android/.gitignore', 'android/build.gradle',
                  'android/app/build.gradle', 'frontend/src/game_module.cpp', 'frontend/src/main.cpp',
                  'tools/ondevice/fetch_termux_clang.py')]
        paths += list(ROOT.joinpath('android/app/src/main/java').glob('**/GameOptimizer.java'))
        paths = [path for path in paths if path.is_file()]
        self.assertIn(ROOT / 'README.md', paths)
        obsolete = re.compile(r'[\w-]+\.(?:ps1|sh)\b', re.IGNORECASE)
        for path in paths:
            with self.subTest(path=str(path.relative_to(ROOT))):
                self.assertIsNone(obsolete.search(path.read_text(encoding='utf-8')))

if __name__ == '__main__':
    unittest.main()
