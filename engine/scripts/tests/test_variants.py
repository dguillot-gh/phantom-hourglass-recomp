# Variants (scripts/game.json "variants"): which ROMs a build takes, and the patched builds the CLI makes from the
# player's own dump with a BPS patch, checked by SHA-1. Synthetic ROMs and a synthetic patch: no game data.
import contextlib
import copy
import hashlib
import io
import json
import os
import shutil
import sys
import tempfile
import unittest
import zlib
from pathlib import Path
from unittest.mock import patch

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from ntrbuild import bps, core, roms
from ntrbuild.cli import main
from ntrbuild.core import BuildError
from ntrbuild.roms import find_rom, load_game, select_variant

SCRIPTS = Path(__file__).resolve().parents[1]


def number(n):
    # BPS's variable-length number.
    out = bytearray()
    while True:
        x = n & 0x7F
        n >>= 7
        if n == 0:
            out.append(0x80 | x)
            return bytes(out)
        out.append(x)
        n -= 1


def make_bps(source, target):
    # One TargetRead action: the whole target. Enough to exercise every checksum the applier checks.
    body = b'BPS1' + number(len(source)) + number(len(target)) + number(0)
    body += number(((len(target) - 1) << 2) | 1) + target
    body += zlib.crc32(source).to_bytes(4, 'little') + zlib.crc32(target).to_bytes(4, 'little')
    return body + zlib.crc32(body).to_bytes(4, 'little')


class Variants(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix='ntrbuild variants ')
        self.addCleanup(temp.cleanup)
        self.workspace = Path(temp.name).resolve()
        game = load_game(core.REPO / 'scripts/game.json')
        (self.workspace / 'repo/scripts').mkdir(parents=True)
        shutil.copy(core.REPO / 'scripts/game.json', self.workspace / 'repo/scripts/game.json')
        for module in (core, roms):
            for target, value in (('WORKSPACE', self.workspace), ('REPO', self.workspace / 'repo')):
                p = patch.object(module, target, value)
                p.start()
                self.addCleanup(p.stop)
        self.code = game['regions']['usa']['gameCode'].encode()
        self.clean = b'\0' * 12 + self.code + b'clean synthetic rom' * 8
        self.patched = b'\0' * 12 + self.code + b'patched synthetic rom' * 8
        self.other = b'\0' * 12 + self.code + b'another build' * 8
        self.clean_sha, self.patched_sha, self.other_sha = (hashlib.sha1(b).hexdigest() for b in (self.clean, self.patched, self.other))
        self.data = copy.deepcopy(game)
        self.data['roms'] = {self.clean_sha: 'clean', self.patched_sha: 'patched', self.other_sha: 'other'}
        self.data['romMetadata'] = {
            self.clean_sha: {'gameCode': self.code.decode(), 'region': 'usa', 'priority': 4},
            self.patched_sha: {'gameCode': self.code.decode(), 'region': 'usa', 'priority': 3},
            self.other_sha: {'gameCode': self.code.decode(), 'region': 'usa', 'priority': 2},
        }
        self.data['variants'] = [
            {'id': 'patched', 'label': 'Patched', 'gameFolder': 'games/Patched', 'apk': 'Patched-latest.apk',
             'roms': [self.patched_sha],
             'patch': {'file': 'sub/test.bps', 'dirs': ['roms/patches/test'], 'from': [self.clean_sha]}},
            {'id': 'clean', 'label': 'Clean', 'gameFolder': 'games/Clean', 'apk': 'Clean-latest.apk',
             'roms': [self.clean_sha]},
        ]
        self.roms = self.workspace / 'roms'
        self.roms.mkdir()

    def put_patch(self, source=None, target=None):
        path = self.workspace / 'roms/patches/test/sub/test.bps'
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(make_bps(source or self.clean, target or self.patched))
        return path

    def find(self, variant=None, **kwargs):
        with contextlib.redirect_stdout(io.StringIO()):
            return find_rom(variant=variant, data=self.data, directories=[self.roms], env={}, **kwargs)

    def test_this_repositorys_variants_validate(self):
        data = load_game(core.REPO / 'scripts/game.json')
        self.assertTrue(data['variants'])
        self.assertEqual(select_variant(data, None, {}), data['variants'][0])

    def test_first_variant_is_the_default_and_env_selects(self):
        self.assertEqual(select_variant(self.data, None, {})['id'], 'patched')
        p = self.data['cli']['prefix'].upper()
        self.assertEqual(select_variant(self.data, None, {f'{p}_VARIANT': 'CLEAN'})['id'], 'clean')
        with self.assertRaisesRegex(BuildError, 'Unknown variant'):
            select_variant(self.data, 'nope', {})

    def test_variant_takes_only_its_roms(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        (self.roms / 'other.nds').write_bytes(self.other)
        self.assertEqual(self.find('clean').sha1, self.clean_sha)
        with self.assertRaises(BuildError):
            self.find('clean', explicit=str(self.roms / 'other.nds'))

    def test_patched_dump_found_is_used_as_is(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        (self.roms / 'patched.nds').write_bytes(self.patched)
        rom = self.find('patched')
        self.assertEqual((rom.sha1, rom.path), (self.patched_sha, self.roms / 'patched.nds'))

    def test_patch_made_from_the_clean_dump(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        self.put_patch()
        rom = self.find('patched')
        self.assertEqual(rom.sha1, self.patched_sha)
        self.assertEqual(rom.path.parent, roms.patched_dir(self.data))
        self.assertTrue(rom.path.is_relative_to(self.workspace / 'work'))
        self.assertEqual(rom.path.read_bytes(), self.patched)
        self.assertEqual((self.roms / 'clean.nds').read_bytes(), self.clean)  # (the player's dump is never changed)
        # Next time the patched ROM is found in the work folder, no patching.
        with patch.object(bps, 'apply', side_effect=AssertionError('patched again')):
            self.assertEqual(find_rom(variant='patched', data=self.data, env={}).sha1, self.patched_sha)

    def test_explicit_clean_rom_is_patched(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        self.put_patch()
        self.assertEqual(self.find('patched', explicit=str(self.roms / 'clean.nds')).sha1, self.patched_sha)

    def test_patch_missing(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        with self.assertRaisesRegex(BuildError, 'not found'):
            self.find('patched')

    def test_dry_run_writes_nothing(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        self.put_patch()
        rom = self.find('patched', dry_run=True)
        self.assertEqual(rom.sha1, self.patched_sha)
        self.assertFalse((self.workspace / 'work').exists())

    def test_patch_for_another_rom_is_refused(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        self.put_patch(source=self.other)
        with self.assertRaisesRegex(BuildError, 'does not apply'):
            self.find('patched')
        self.assertFalse(roms.patched_dir(self.data).joinpath(f"{self.data['cli']['stem']}-patched.nds").exists())

    def test_patch_making_an_unknown_rom_is_refused(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        self.put_patch(target=self.patched + b'!')
        with self.assertRaisesRegex(BuildError, 'unknown ROM'):
            self.find('patched')
        self.assertFalse(roms.patched_dir(self.data).exists() and any(roms.patched_dir(self.data).iterdir()))

    # No --variant: the best build the player's ROMs allow, so a plain dump is all a player needs.

    def test_default_build_from_a_plain_dump(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rom = find_rom(data=self.data, directories=[self.roms], env={})
        self.assertEqual(rom.sha1, self.clean_sha)
        self.assertIn('Building the Clean build', out.getvalue())
        self.assertIn('Patched: Patch sub/test.bps not found', out.getvalue())
        self.assertFalse((self.workspace / 'work').exists())

    def test_default_build_patches_when_the_patch_is_there(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        self.put_patch()
        self.assertEqual(self.find().sha1, self.patched_sha)

    def test_default_build_prefers_a_patched_dump(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        (self.roms / 'patched.nds').write_bytes(self.patched)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(find_rom(data=self.data, directories=[self.roms], env={}).sha1, self.patched_sha)
        self.assertEqual(out.getvalue(), '')

    def test_default_build_with_an_explicit_plain_dump(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        self.assertEqual(self.find(explicit=str(self.roms / 'clean.nds')).sha1, self.clean_sha)

    def test_default_build_falls_back_past_a_broken_patch(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        self.put_patch(source=self.other)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(find_rom(data=self.data, directories=[self.roms], env={}).sha1, self.clean_sha)
        self.assertIn('does not apply', out.getvalue())

    def test_default_build_without_any_rom(self):
        with self.assertRaisesRegex(BuildError, 'No ROM found: put your dump'):
            self.find()
        (self.roms / 'other.nds').write_bytes(self.other)
        with self.assertRaisesRegex(BuildError, 'No build can be made'):
            self.find()

    def test_requested_variant_never_falls_back(self):
        (self.roms / 'clean.nds').write_bytes(self.clean)
        with self.assertRaisesRegex(BuildError, 'not found'):
            self.find('patched')
        p = self.data['cli']['prefix'].upper()
        with self.assertRaisesRegex(BuildError, 'not found'), contextlib.redirect_stdout(io.StringIO()):
            find_rom(data=self.data, directories=[self.roms], env={f'{p}_VARIANT': 'patched'})

    def test_default_apk_and_folder(self):
        args = type('A', (), {'variant': None, 'game_dir': None})()
        p = self.data['cli']['prefix'].upper()
        with patch.dict('os.environ', {}, clear=False):
            os.environ.pop(f'{p}_VARIANT', None)
            self.assertEqual(core.apk_name(args), f"{self.data['cli']['stem']}-latest.apk")
            self.assertEqual(core.game_dir(args), self.workspace / load_game(core.REPO / 'scripts/game.json')['variants'][0]['gameFolder'])
        args.variant = load_game(core.REPO / 'scripts/game.json')['variants'][-1]['id'] or None
        if args.variant:
            self.assertEqual(core.apk_name(args), load_game(core.REPO / 'scripts/game.json')['variants'][-1]['apk'])

    def test_invalid_variants_rejected(self):
        bad = [
            lambda v: v[0].update(id='Bad Id'),
            lambda v: v[1].update(id='patched'),
            lambda v: v[0].update(gameFolder='../outside'),
            lambda v: v[0].update(gameFolder='C:/games'),
            lambda v: v[0].update(apk='x.apk'),
            lambda v: v[0].update(roms=['0' * 40]),
            lambda v: v[0]['patch'].update(file='/abs.bps'),
            lambda v: v[0]['patch'].update(dirs=['..']),
            lambda v: v[0]['patch'].update(**{'from': [self.patched_sha]}),
            lambda v: v[1].update(patch={'file': 'x.bps', 'dirs': [], 'from': [self.other_sha]}, roms=None),
            lambda v: v.clear(),
        ]
        for n, change in enumerate(bad):
            data = copy.deepcopy(self.data)
            change(data['variants'])
            path = self.workspace / f'bad{n}.json'
            path.write_text(json.dumps(data), encoding='utf-8')
            with self.subTest(case=n), self.assertRaisesRegex(BuildError, 'Invalid game metadata'):
                load_game(path)

    def test_invalid_config_rejected(self):
        data = copy.deepcopy(self.data)
        data['romMetadata'][self.clean_sha]['config'] = '../x'
        path = self.workspace / 'bad.json'
        path.write_text(json.dumps(data), encoding='utf-8')
        with self.assertRaisesRegex(BuildError, 'invalid config'):
            load_game(path)


class VariantOption(unittest.TestCase):
    """--variant on the commands, for a game with named variants."""

    def test_cli(self):
        data = load_game()
        ids = [v['id'] for v in data['variants'] if v['id']]
        if not ids:
            self.skipTest('this game has one build')
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out), self.assertRaises(SystemExit):
            main(['build', '--variant', 'not-a-variant'])
        self.assertIn('invalid choice', out.getvalue())
        for command in (['build'], ['package'], ['android', 'build']):
            out = io.StringIO()
            with contextlib.redirect_stdout(out), self.assertRaises(SystemExit):
                main([*command, '--help'])
            with self.subTest(command=command):
                self.assertIn('--variant', out.getvalue())


if __name__ == '__main__':
    unittest.main()
