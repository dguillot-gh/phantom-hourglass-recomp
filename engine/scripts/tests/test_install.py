# ROM-free integration tests of the real CMake install rules and CLI packaging.
import ast
import hashlib
import io
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from ntrbuild.cli import parser
from ntrbuild.core import ENGINE, REPO, BuildError, Runner
from ntrbuild.desktop import package, read_artifacts, validate_built_module
from ntrbuild.roms import Rom, load_game

# The game this checkout builds: every name in these tests comes from its scripts/game.json.
GAME = load_game()
P, U = GAME['cli']['prefix'], GAME['cli']['prefix'].upper()
USA, EUR = GAME['regions']['usa']['gameCode'], GAME['regions']['eur']['gameCode']
STEM = GAME['cli']['stem']


@unittest.skipUnless(shutil.which('cmake') and shutil.which('ninja'), 'CMake and Ninja required')
class InstallTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='ntrbuild install integration ')
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name).resolve()
        self.source = self.root / 'source with spaces'
        self.source.mkdir()
        self.build = self.root / 'build with spaces'
        for name in ('README.md', 'LICENSE', 'NOTICE.md'):
            (self.source / name).write_text(name, encoding='utf-8')
        (self.source / 'main.c').write_text('int main(void) { return 0; }')
        (self.source / 'module.c').write_text('int example(void) { return 1; }')
        (self.source / 'CMakeLists.txt').write_text(
            'cmake_minimum_required(VERSION 3.28)\nproject(InstallFixture C)\n'
            f'add_executable({STEM} main.c)\nset({U}_CONFIG_CODE "")\nset({U}_ROM_CODE "")\n'
            f'if({U}_ROM)\n  add_library({P}_game MODULE module.c)\n'
            f'  set({U}_CONFIG_CODE {USA.lower()})\n  set({U}_ROM_CODE {USA.lower()})\nendif()\n'
            + 'set(NTR_GAME_DIR "' + REPO.as_posix() + '")\n'
            + 'include("' + (ENGINE / 'cmake/InstallGame.cmake').as_posix() + '")\n')
        self.rom_path = self.root / 'synthetic.nds'
        self.rom_path.write_bytes(b'synthetic test data; not a game')
        self.digest = hashlib.sha1(self.rom_path.read_bytes()).hexdigest()
        self.rom = Rom(self.rom_path, self.digest, 'synthetic', USA.lower(), 'usa', 1)

    def command(self, *argv):
        result = subprocess.run([str(a) for a in argv], check=False, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def configure(self, local=False):
        self.command('cmake', '-S', self.source, '-B', self.build, '-G', 'Ninja',
                     '-DCMAKE_BUILD_TYPE=Release', f'-D{U}_ROM=' + (str(self.rom_path) if local else ''))

    def make(self):
        self.command('cmake', '--build', self.build, '--parallel', '2')

    def install(self, public=False):
        destination = self.root / ('public package' if public else 'local package')
        argv = ['package', '--build-dir', str(self.build), '--game-dir', str(destination)]
        if public:
            argv += ['--public']
        args = parser().parse_args(argv)
        with patch('ntrbuild.desktop.find_rom', return_value=self.rom), redirect_stdout(io.StringIO()):
            package(args, Runner(log_dir=self.root / 'logs'))
        return destination

    def test_public_runtime_install_and_launcher(self):
        self.configure()
        self.make()
        destination = self.install(public=True)
        info = json.loads((destination / f'.{P}-package.json').read_text())
        self.assertTrue(info['public'])
        self.assertFalse(info['module'])
        self.assertFalse((destination / 'rom').exists())
        for name in ('README.md', 'LICENSE', 'NOTICE.md', 'play.py'):
            self.assertTrue((destination / name).is_file())
        launcher = (destination / 'play.py').read_text(encoding='utf-8')
        self.assertGreater(len(launcher.splitlines()), 5)
        parsed = ast.parse(launcher)
        self.assertTrue(any(isinstance(node, ast.Raise) for node in parsed.body))
        self.assertIn('subprocess.call', launcher)
        self.assertTrue((destination / 'portable.txt').read_text().endswith(chr(10)))
        self.command(sys.executable, destination / 'play.py')

    def test_local_install_preserves_saves_and_settings(self):
        self.configure(local=True)
        self.make()
        artifacts = read_artifacts(self.build)
        validate_built_module(artifacts)
        destination = self.install()
        save = destination / f'data/saves/{USA.lower()}.sav'
        save.write_bytes(b'keep progress')
        settings = destination / 'data/settings.ini'
        settings.write_text('keep settings')
        self.install()
        self.assertEqual(save.read_bytes(), b'keep progress')
        self.assertEqual(settings.read_text(), 'keep settings')
        self.assertEqual((destination / f'rom/{USA.lower()}.nds').read_bytes(), self.rom_path.read_bytes())
        self.assertTrue((destination / Path(artifacts['module']).name).is_file())

    def test_configure_cannot_verify_old_module(self):
        self.configure(local=True)
        self.make()
        self.rom_path.write_bytes(b'a different synthetic ROM')
        self.configure(local=True)
        with self.assertRaises(BuildError):
            validate_built_module(read_artifacts(self.build))

    def test_modified_module_is_rejected(self):
        self.configure(local=True)
        self.make()
        artifacts = read_artifacts(self.build)
        with Path(artifacts['module']).open('ab') as module:
            module.write(b'modified')
        with self.assertRaises(BuildError):
            validate_built_module(artifacts)

    def direct_install(self, component='LocalGame'):
        return subprocess.run(['cmake', '--install', str(self.build), '--prefix',
                               str(self.root / 'direct package'), '--component', component],
                              capture_output=True, text=True, check=False)

    def test_direct_local_install_accepts_verified_module(self):
        self.configure(local=True)
        self.make()
        result = self.direct_install()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_direct_local_install_rejects_modified_module(self):
        self.configure(local=True)
        self.make()
        module = Path(read_artifacts(self.build)['module'])
        with module.open('ab') as output:
            output.write(b'modified')
        result = self.direct_install()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('stale game module', result.stdout + result.stderr)
        self.assertFalse((self.root / 'direct package' / module.name).exists())

    def test_direct_local_install_rejects_changed_rom_without_configure(self):
        self.configure(local=True)
        self.make()
        self.rom_path.write_bytes(b'changed since build')
        self.assertNotEqual(self.direct_install().returncode, 0)

    def test_direct_local_install_rejects_missing_stamp(self):
        self.configure(local=True)
        self.make()
        module = Path(read_artifacts(self.build)['module'])
        Path(f'{module}.{P}-build.json').unlink()
        self.assertNotEqual(self.direct_install().returncode, 0)

    def test_direct_local_install_rejects_reconfigured_old_module(self):
        self.configure(local=True)
        self.make()
        self.rom_path.write_bytes(b'changed before configure')
        self.configure(local=True)
        self.assertNotEqual(self.direct_install().returncode, 0)

if __name__ == '__main__':
    unittest.main()
