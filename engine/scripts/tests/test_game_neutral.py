# The build CLI names no game: everything game-specific comes from scripts/game.json (items 1.4 and 1.5 of the engine
# plan). Checked two ways: no game's names in the CLI's code, and the same CLI driven by the OTHER game's game.json
# (Phantom Tracks: both games' scripts/game.json are in games/; the one being built is core.REPO's).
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
FIXTURES = sorted(core.ROOT.glob('games/*/scripts/game.json'))
THIS = load_game(core.REPO / 'scripts/game.json')
OTHER_JSON = next(f for f in FIXTURES if load_game(f)['cli']['prefix'] != THIS['cli']['prefix'])


def code_without_comments(path):
    return '\n'.join(line.split('#', 1)[0] for line in path.read_text(encoding='utf-8').splitlines())


class NoGameInCode(unittest.TestCase):
    def test_fixtures(self):
        # Both games, one of them the game being built.
        self.assertEqual(len(FIXTURES), 2)
        self.assertIn(core.REPO / 'scripts/game.json', [path.resolve() for path in FIXTURES])

    def test_no_game_names_in_the_cli(self):
        names = []
        for path in FIXTURES:
            data = load_game(path)
            p = data['cli']['prefix']
            names += [data['name'], data['cli']['stem'], data['package'], data['romFile'],
                      # PH_ROM, ph_generate, ph-artifacts, .ph-package, -PphShell, 'ph'
                      rf'\b{p.upper()}_', rf'\b{p}[_-]', rf'\.{p}-', rf'-P{p}[A-Z]', rf"['\"]{p}['\"]"]
        pattern = re.compile('|'.join(n if '\\' in n else re.escape(n) for n in names))
        for path in sorted((SCRIPTS / 'ntrbuild').glob('*.py')):
            with self.subTest(path=path.name):
                self.assertEqual(pattern.findall(code_without_comments(path)), [])

    def test_no_game_names_in_android_engine(self):
        java_dir = core.ENGINE / 'android/src/main/java/com/ntrrecomp/engine'
        self.assertTrue(java_dir.is_dir())
        forbidden = re.compile(
            r'Phantom\s*Hourglass|Spirit\s*Tracks|com\.phrecomp|com\.strecomp|'
            r'\bazee\b|\bbkie\b|libph_game|libst_game|\bphbuild\b|\bstbuild\b|'
            r'ph_pad|st_pad|PhInput|StInput|PhMenu|StMenu|PhAchievements',
            re.IGNORECASE,
        )
        for path in sorted(java_dir.glob('*.java')):
            text = path.read_text(encoding='utf-8')
            text = re.sub(r'/\*.*?\*/', '', text, flags=re.DOTALL)
            text = re.sub(r'//.*', '', text)
            with self.subTest(path=path.name):
                self.assertEqual(forbidden.findall(text), [])

    def test_entry_points(self):
        self.assertIn('ntrbuild.cli', (SCRIPTS / 'build.py').read_text(encoding='utf-8'))
        # (An old per-game name, scripts/<prefix>.py, may stay as an alias of build.py.)
        alias = core.REPO / 'scripts' / f"{THIS['cli']['prefix']}.py"
        if alias.is_file():
            self.assertIn("'build.py'", alias.read_text(encoding='utf-8'))


class OtherGameJson(unittest.TestCase):
    """The same CLI with the other game's game.json in a scratch checkout: every name follows its cli section."""

    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix='ntrbuild other ')
        self.addCleanup(temp.cleanup)
        self.workspace = Path(temp.name).resolve()
        self.repo = self.workspace / 'other-recomp'
        (self.repo / 'scripts').mkdir(parents=True)
        shutil.copy(OTHER_JSON, self.repo / 'scripts/game.json')
        from ntrbuild import android, ci, desktop, roms, smoke
        for module in (core, android, ci, desktop, roms, smoke):
            for target, value in (('REPO', self.repo), ('WORKSPACE', self.workspace)):
                if hasattr(module, target):
                    p = patch.object(module, target, value)
                    p.start()
                    self.addCleanup(p.stop)
        self.data = core.game()
        self.p = self.data['cli']['prefix']
        self.U = self.p.upper()
        self.mine = THIS['cli']['prefix']

    def run_cli(self, *argv, env=None):
        out = io.StringIO()
        with patch.dict('os.environ', env or {}, clear=False), contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            code = main(list(argv))
        return code, out.getvalue()

    def test_metadata(self):
        self.assertNotEqual(self.data['name'], THIS['name'])
        self.assertEqual(core.prefix(), self.p)
        self.assertEqual(core.env_name('ROM'), f'{self.U}_ROM')
        first = self.data['variants'][0]['gameFolder']
        self.assertEqual(core.game_dir(type('A', (), {'game_dir': None, 'variant': None})()), self.workspace / first)

    def test_help_names_the_game(self):
        text = parser().format_help()
        self.assertIn(self.data['name'], text)
        build_help = parser()._subparsers._group_actions[0].choices['build'].format_help()
        self.assertIn(f'{self.U}_ROM', build_help)
        self.assertNotIn(f'{self.mine.upper()}_', build_help)

    def test_env_rom_uses_its_prefix(self):
        usa = self.data['regions']['usa']['gameCode']
        rom = self.workspace / 'test.nds'
        rom.write_bytes(b'\0' * 12 + usa.encode() + b'test rom')
        digest = hashlib.sha1(rom.read_bytes()).hexdigest()
        self.data['roms'][digest] = 'test'
        self.data['romMetadata'][digest] = {'gameCode': usa, 'region': 'usa', 'priority': 1}
        self.data['variants'] = [{'id': '', 'label': '', 'gameFolder': 'games/Test', 'apk': 'Test-latest.apk'}]
        self.assertEqual(find_rom(data=self.data, env={f'{self.U}_ROM': str(rom)}, directories=[]).sha1, digest)
        with self.assertRaises(BuildError):
            find_rom(data=self.data, env={f'{self.mine.upper()}_ROM': str(rom)}, directories=[])
        self.assertEqual(find_rom(data=self.data, env={f'{self.U}_ROMS_DIR': str(self.workspace)}).path, rom)

    def test_desktop_build_passes_its_cmake_names(self):
        code, out = self.run_cli('--dry-run', 'build', '--runtime-only')
        self.assertEqual(code, 0, out)
        self.assertIn(f'-D{self.U}_ROM=', out)
        self.assertIn(f'-D{self.U}_CLI_PRESET=', out)
        self.assertNotIn(f'{self.mine.upper()}_', out)

    def test_android_shell_build_uses_its_gradle_names(self):
        code, out = self.run_cli('--dry-run', 'android', 'build', '--shell')
        self.assertEqual(code, 0, out)
        for prop in ('Shell', 'CmakeVersion=', 'GeneratedDir=', 'SdlSource='):
            self.assertIn(f'-P{self.p}{prop}', out)
        self.assertNotRegex(out, rf'-P{self.mine}[A-Z]')

    def test_android_apk_name(self):
        from ntrbuild.android import build_android
        args = parser().parse_args(['android', 'build', '--shell'])
        with contextlib.redirect_stdout(io.StringIO()):
            name = build_android(args, core.Runner(True)).name
        self.assertEqual(name, f"{self.data['cli']['stem']}-shell-latest.apk")

    def test_bad_prefix_rejected(self):
        data = json.loads(OTHER_JSON.read_text(encoding='utf-8'))
        for bad in (self.U, 's', f'{self.p}-x', 'toolongprefix'):
            data['cli']['prefix'] = bad
            path = self.workspace / 'bad.json'
            path.write_text(json.dumps(data), encoding='utf-8')
            with self.subTest(prefix=bad), self.assertRaisesRegex(BuildError, 'cli.prefix'):
                load_game(path)


if __name__ == '__main__':
    unittest.main()
