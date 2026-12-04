import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from ntrbuild.roms import load_game
from ntrbuild.smoke import smoke_test

P = load_game()['cli']['prefix']


class DryRunner:
    dry_run = True

    def __init__(self):
        self.commands = []

    def note(self, message):
        pass

    def action(self, message, function):
        pass

    def run(self, command, **kwargs):
        self.commands.append([str(part) for part in command])


class SmokeRendererTests(unittest.TestCase):
    def test_software_and_gpu_are_selected_explicitly(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / f'.{P}-package.json').touch()
            args = SimpleNamespace(game_dir=str(root), output_dir=str(root / 'output'),
                                   save=None, timeout=120, gles=False, strict_gpu=True)
            runner = DryRunner()
            info = {'executable': 'game', 'module': 'module', 'romCode': 'test'}
            with patch('ntrbuild.smoke.package_info', return_value=info):
                smoke_test(args, runner)
            software, gpu = runner.commands[:2]
            self.assertEqual(software[software.index('--renderer') + 1], 'software')
            self.assertEqual(gpu[gpu.index('--renderer') + 1], 'opengl')
            self.assertEqual(gpu[gpu.index('--scale') + 1], '4')
