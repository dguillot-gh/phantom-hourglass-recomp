"""ROM-free checks of CMake-owned configuration and CLI discovery."""
import copy
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from ntrbuild.core import ENGINE, REPO, BuildError, build_dir
from ntrbuild.roms import load_game

# The game this checkout builds: every name in these tests comes from its scripts/game.json.
GAME = load_game()
P, U = GAME['cli']['prefix'], GAME['cli']['prefix'].upper()
USA, EUR = GAME['regions']['usa']['gameCode'], GAME['regions']['eur']['gameCode']
STEM = GAME['cli']['stem']


@unittest.skipUnless(shutil.which('cmake'), 'CMake required')
class MetadataTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='ntrbuild cmake metadata ')
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name).resolve()
        self.data = copy.deepcopy(load_game())
        self.rom = self.root / 'synthetic.nds'
        self.rom.write_bytes(b'\0' * 12 + EUR.encode() + b'synthetic fixture')
        self.digest = hashlib.sha1(self.rom.read_bytes()).hexdigest()
        self.data['roms'][self.digest] = 'synthetic test only'
        self.data['romMetadata'][self.digest] = {'gameCode': EUR, 'region': 'eur', 'priority': 0}

    def checkout(self, path):
        # A scratch checkout for build_dir: the CLI reads the game's names from its scripts/game.json.
        (path / 'scripts').mkdir(parents=True, exist_ok=True)
        shutil.copy(REPO / 'scripts/game.json', path / 'scripts/game.json')
        return path

    def validate(self, rom=True):
        metadata = self.root / 'game.json'
        metadata.write_text(json.dumps(self.data), encoding='utf-8')
        script = self.root / 'validate.cmake'
        script.write_text('set(NTR_GAME_METADATA_FILE [==['  + metadata.as_posix() + ']==])\n'
                          'include([==[' + (ENGINE / 'cmake/GameMetadata.cmake').as_posix() + ']==])\n'
                          'ntr_validate_rom([==[' + (self.rom.as_posix() if rom else '') + ']==] code digest)\n'
                          'message(STATUS "RESULT:${code}:${digest}:${NTR_SDL_VERSION}")\n')
        return subprocess.run(['cmake', '-P', str(script)], capture_output=True, text=True, check=False)

    def test_cmake_uses_json_rom_and_sdl(self):
        self.data['build']['sdlVersion'] = 'release-1.2.3'
        result = self.validate()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('RESULT:' + EUR.lower() + ':' + self.digest + ':release-1.2.3', result.stdout)

    def rom_config(self, digest, code):
        metadata = self.root / 'game.json'
        metadata.write_text(json.dumps(self.data), encoding='utf-8')
        script = self.root / 'config.cmake'
        script.write_text('set(NTR_GAME_METADATA_FILE [==[' + metadata.as_posix() + ']==])\n'
                          'include([==[' + (ENGINE / 'cmake/GameMetadata.cmake').as_posix() + ']==])\n'
                          f'ntr_rom_config("{digest}" "{code}" config)\n'
                          'message(STATUS "CONFIG:${config}")\n')
        return subprocess.run(['cmake', '-P', str(script)], capture_output=True, text=True, check=False)

    def test_cmake_config_folder_from_json(self):
        # The recompiler's config is the game code, unless romMetadata names another (a revision with moved code).
        code = EUR.lower()
        result = self.rom_config(self.digest, code)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn(f'CONFIG:{code}\n', result.stdout)
        self.data['romMetadata'][self.digest]['config'] = code + '1'
        result = self.rom_config(self.digest, code)
        self.assertIn(f'CONFIG:{code}1\n', result.stdout)
        result = self.rom_config('', '')
        self.assertIn('CONFIG:\n', result.stdout)

    def test_cmake_config_matches_the_python_metadata(self):
        # Every config folder game.json names exists.
        for digest, info in load_game()['romMetadata'].items():
            config = info.get('config', info['gameCode'].lower())
            with self.subTest(digest=digest):
                self.assertTrue((REPO / 'frontend/config' / config).is_dir(), config)

    def test_cmake_accepts_binary_header_after_realistic_title(self):
        self.rom.write_bytes(b'ZELDA TITLE ' + EUR.encode() + bytes(range(256)))
        digest = hashlib.sha1(self.rom.read_bytes()).hexdigest()
        self.data['roms'][digest] = 'synthetic binary header regression'
        self.data['romMetadata'][digest] = {'gameCode': EUR, 'region': 'eur', 'priority': 0}
        result = self.validate()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('RESULT:' + EUR.lower() + ':' + digest, result.stdout)

    def test_cmake_rejects_unknown_hash(self):
        del self.data['roms'][self.digest]
        result = self.validate()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Unsupported ROM', result.stdout + result.stderr)

    def test_cmake_rejects_header_mismatch(self):
        self.data['romMetadata'][self.digest].update(gameCode=USA, region='usa')
        result = self.validate()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('ROM header', result.stdout + result.stderr)

    def test_cmake_rejects_inconsistent_region(self):
        self.data['romMetadata'][self.digest]['region'] = 'usa'
        result = self.validate()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Inconsistent ROM', result.stdout + result.stderr)

    def test_cmake_runtime_default_comes_from_json(self):
        self.data['gameCode'] = EUR
        result = self.validate(rom=False)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn('RESULT:' + EUR.lower() + '::', result.stdout)

    def test_custom_build_directory_is_exported_by_cmake(self):
        source = self.root / 'source'
        source.mkdir()
        directory = self.root / 'nonstandard build location'
        (source / 'CMakeLists.txt').write_text(
            'cmake_minimum_required(VERSION 3.28)\nproject(MetadataFixture NONE)\n'
            'set(NTR_GAME_DIR [==[' + REPO.as_posix() + ']==])\n'
            'include([==[' + (ENGINE / 'cmake/BuildMetadata.cmake').as_posix() + ']==])\n')
        result = subprocess.run(['cmake', '-S', str(source), '-B', str(directory),
                                 f'-D{U}_CLI_PRESET=custom-user-preset'], capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        with patch('ntrbuild.core.REPO', self.checkout(source)):
            self.assertEqual(build_dir(SimpleNamespace(preset='custom-user-preset', build_dir=None)), directory)

    def test_user_preset_inheritance_is_resolved_by_cmake(self):
        source = self.root / 'preset source'
        source.mkdir()
        directory = self.root / 'custom output with spaces'
        (source / 'CMakeLists.txt').write_text(
            'cmake_minimum_required(VERSION 3.28)\nproject(PresetFixture NONE)\n'
            'set(NTR_GAME_DIR [==[' + REPO.as_posix() + ']==])\n'
            'include([==[' + (ENGINE / 'cmake/BuildMetadata.cmake').as_posix() + ']==])\n')
        (source / 'CMakePresets.json').write_text(json.dumps({'version': 6, 'configurePresets': [
            {'name': 'shared', 'hidden': True, 'generator': 'Ninja',
             'binaryDir': '${sourceDir}/unused-default',
             'cacheVariables': {f'{U}_CLI_PRESET': '${presetName}'}}]}))
        (source / 'CMakeUserPresets.json').write_text(json.dumps({'version': 6, 'configurePresets': [
            {'name': 'personal', 'inherits': 'shared', 'binaryDir': directory.as_posix()}]}))
        result = subprocess.run(['cmake', '--preset', 'personal'], cwd=source,
                                capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        with patch('ntrbuild.core.REPO', self.checkout(source)):
            self.assertEqual(build_dir(SimpleNamespace(preset='personal', build_dir=None)), directory)

    def test_missing_preset_metadata_has_actionable_error(self):
        with (patch('ntrbuild.core.REPO', self.checkout(self.root)),
              self.assertRaisesRegex(BuildError, '--build-dir')):
            build_dir(SimpleNamespace(preset='not-configured', build_dir=None))

    def test_unconfigured_preset_dry_run_writes_nothing(self):
        with patch('ntrbuild.core.REPO', self.checkout(self.root)):
            path = build_dir(SimpleNamespace(preset='not-configured', build_dir=None), dry_run=True)
        self.assertIn('CMake resolves', str(path))
        self.assertFalse((self.root / 'build').exists())


if __name__ == '__main__':
    unittest.main()
