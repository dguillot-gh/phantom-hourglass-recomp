# The build CLI names no game: everything game-specific comes from scripts/game.json (item 1.4 of docs/ENGINE-PLAN.md).
# Checked two ways: no game's names in the CLI's code, and the CLI driven by Spirit Tracks' game.json.
import contextlib
import hashlib
import io
import json
import re
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from ntrbuild import core
from ntrbuild.cli import main, parser
from ntrbuild.core import BuildError
from ntrbuild.roms import find_rom, load_game

SCRIPTS = Path(__file__).resolve().parents[1]
ST_JSON = SCRIPTS / 'tests/fixtures/st-game.json'


def code_without_comments(path):
    return '\n'.join(line.split('#', 1)[0] for line in path.read_text(encoding='utf-8').splitlines())


class NoGameInCode(unittest.TestCase):
    def test_no_game_names_in_the_cli(self):
        names = []
        for data in (load_game(SCRIPTS / 'game.json'), load_game(ST_JSON)):
            p = data['cli']['prefix']
            names += [data['name'], data['cli']['stem'], data['package'], data['romFile'],
                      # PH_ROM, ph_generate, ph-artifacts, .ph-package, -PphShell, 'ph'
                      rf'\b{p.upper()}_', rf'\b{p}[_-]', rf'\.{p}-', rf'-P{p}[A-Z]', rf"['\"]{p}['\"]"]
        pattern = re.compile('|'.join(n if '\\' in n else re.escape(n) for n in names))
        for path in sorted((SCRIPTS / 'ntrbuild').glob('*.py')):
            with self.subTest(path=path.name):
                self.assertEqual(pattern.findall(code_without_comments(path)), [])

    def test_entry_points(self):
        self.assertIn('ntrbuild.cli', (SCRIPTS / 'build.py').read_text(encoding='utf-8'))
        self.assertIn("'build.py'", (SCRIPTS / 'ph.py').read_text(encoding='utf-8'))


class SpiritTracksGameJson(unittest.TestCase):
    """The same CLI with ST's game.json in a scratch checkout: every name follows its cli section."""

    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix='ntrbuild st ')
        self.addCleanup(temp.cleanup)
        self.workspace = Path(temp.name).resolve()
        self.repo = self.workspace / 'st-recomp'
        (self.repo / 'scripts').mkdir(parents=True)
        shutil.copy(ST_JSON, self.repo / 'scripts/game.json')
        from ntrbuild import android, ci, desktop, roms, smoke
        for module in (core, android, ci, desktop, roms, smoke):
            for target, value in (('REPO', self.repo), ('WORKSPACE', self.workspace)):
                if hasattr(module, target):
                    p = patch.object(module, target, value)
                    p.start()
                    self.addCleanup(p.stop)
        self.data = core.game()

    def run_cli(self, *argv, env=None):
        out = io.StringIO()
        with patch.dict('os.environ', env or {}, clear=False), contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            code = main(list(argv))
        return code, out.getvalue()

    def test_metadata(self):
        self.assertEqual(self.data['name'], 'Spirit Tracks')
        self.assertEqual(core.prefix(), 'st')
        self.assertEqual(core.env_name('ROM'), 'ST_ROM')
        self.assertEqual(core.game_dir(type('A', (), {'game_dir': None})()), self.workspace / 'games/SpiritTracks')
        self.assertEqual(len(self.data['roms']), 10)

    def test_help_names_st(self):
        text = parser().format_help()
        self.assertIn('Spirit Tracks', text)
        build_help = parser()._subparsers._group_actions[0].choices['build'].format_help()
        self.assertIn('ST_ROM', build_help)
        self.assertNotIn('PH_', build_help)

    def test_env_rom_uses_st_prefix(self):
        rom = self.workspace / 'test.nds'
        rom.write_bytes(b'\0' * 12 + b'BKIE' + b'test rom')
        digest = hashlib.sha1(rom.read_bytes()).hexdigest()
        self.data['roms'][digest] = 'test'
        self.data['romMetadata'][digest] = {'gameCode': 'BKIE', 'region': 'usa', 'priority': 1}
        self.assertEqual(find_rom(data=self.data, env={'ST_ROM': str(rom)}, directories=[]).sha1, digest)
        with self.assertRaises(BuildError):
            find_rom(data=self.data, env={'PH_ROM': str(rom)}, directories=[])
        self.assertEqual(find_rom(data=self.data, env={'ST_ROMS_DIR': str(self.workspace)}).path, rom)

    def test_desktop_build_passes_st_cmake_names(self):
        code, out = self.run_cli('--dry-run', 'build', '--runtime-only')
        self.assertEqual(code, 0, out)
        self.assertIn('-DST_ROM=', out)
        self.assertIn('-DST_CLI_PRESET=', out)
        self.assertNotIn('PH_', out)

    def test_android_shell_build_uses_st_gradle_names(self):
        code, out = self.run_cli('--dry-run', 'android', 'build', '--shell')
        self.assertEqual(code, 0, out)
        for prop in ('-PstShell', '-PstCmakeVersion=', '-PstGeneratedDir=', '-PstSdlSource='):
            self.assertIn(prop, out)
        self.assertNotRegex(out, r'-Pph[A-Z]')

    def apk_name(self):
        from ntrbuild.android import build_android
        args = parser().parse_args(['android', 'build', '--shell'])
        with contextlib.redirect_stdout(io.StringIO()):
            return build_android(args, core.Runner(True)).name

    def test_android_apk_name(self):
        self.assertEqual(self.apk_name(), 'SpiritTracks-shell-latest.apk')

    def test_bad_prefix_rejected(self):
        data = json.loads(ST_JSON.read_text(encoding='utf-8'))
        for bad in ('ST', 's', 'st-x', 'toolongprefix'):
            data['cli']['prefix'] = bad
            path = self.workspace / 'bad.json'
            path.write_text(json.dumps(data), encoding='utf-8')
            with self.subTest(prefix=bad), self.assertRaisesRegex(BuildError, 'cli.prefix'):
                load_game(path)


if __name__ == '__main__':
    unittest.main()
