import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from ntrbuild.android import gradle, select_device
from ntrbuild.cli import parser
from ntrbuild.core import REPO, BuildError, Runner, copy_once, safe_destination
from ntrbuild.desktop import package, validate_local_rom
from ntrbuild.roms import find_rom, inspect_rom, load_game, normalize_region

# The game this checkout builds: every name in these tests comes from its scripts/game.json.
GAME = load_game()
P, U = GAME['cli']['prefix'], GAME['cli']['prefix'].upper()
USA, EUR = GAME['regions']['usa']['gameCode'], GAME['regions']['eur']['gameCode']
STEM = GAME['cli']['stem']


class BuildTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix='ntrbuild tests ')
        self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name).resolve()
        self.data=load_game()
        # One variant that takes every ROM of the table: these tests are about ROM selection, not variants.
        self.data['variants']=[{'id':'','label':'','gameFolder':'games/Test','apk':'Test-latest.apk'}]

    def rom(self,name,region='usa',priority=1):
        path=self.root/name
        code=self.data['regions'][region]['gameCode']
        path.write_bytes(b'\0'*12+code.encode()+name.encode())
        digest=hashlib.sha1(path.read_bytes()).hexdigest()
        self.data['roms'][digest]=name
        self.data['romMetadata'][digest]={'region':region,'gameCode':code,'priority':priority}
        return path

    def test_repository_metadata(self):
        self.assertTrue(self.data['roms'])
        self.assertEqual(set(self.data['roms']),set(self.data['romMetadata']))
        self.assertTrue(all(isinstance(label,str) for label in self.data['roms'].values()))

    def test_aliases(self):
        for alias in ['EUR','eu','Europe',EUR.lower()]:
            self.assertEqual(normalize_region(alias,self.data),'eur')
        with self.assertRaises(BuildError):normalize_region('invalid',self.data)

    def test_explicit_rom_and_space_path(self):
        path=self.rom('my dump.nds')
        self.assertEqual(find_rom(path,data=self.data,env={}).path,path)

    def test_explicit_region_conflict_never_falls_back(self):
        path=self.rom('usa.nds')
        self.rom('europe.nds','eur')
        with self.assertRaises(BuildError):find_rom(path,'eur',data=self.data,directories=[self.root],env={})

    def test_missing_explicit_never_falls_back(self):
        self.rom('valid.nds')
        with self.assertRaises(BuildError):find_rom(self.root/'missing.nds',data=self.data,directories=[self.root],env={})

    def test_unknown_digest(self):
        path=self.root/'unknown.nds';path.write_bytes(b'unknown')
        with self.assertRaisesRegex(BuildError,'SHA-1'):inspect_rom(path,self.data)

    def test_deterministic_priority_and_tie(self):
        self.rom('z.nds',priority=5);expected=self.rom('a.NDS',priority=5);self.rom('b.nds',priority=1)
        self.assertEqual(find_rom(data=self.data,directories=[self.root],env={}).path,expected)

    def test_search_is_bounded(self):
        sub=self.root/'sub';sub.mkdir();(sub/'hidden.nds').write_bytes(b'x')
        with self.assertRaises(BuildError):find_rom(data=self.data,directories=[self.root],env={})

    def test_metadata_rejects_missing_entry(self):
        self.data['romMetadata'].pop(next(iter(self.data['roms'])))
        path=self.root/'game.json';path.write_text(json.dumps(self.data))
        with self.assertRaises(BuildError):load_game(path)

    def test_duplicate_json_keys(self):
        path=self.root/'game.json';path.write_text('{"a":1,"a":2}')
        with self.assertRaisesRegex(BuildError,'Duplicate'):load_game(path)

    def test_bad_header(self):
        path=self.rom('bad.nds');digest=hashlib.sha1(path.read_bytes()).hexdigest()
        self.data['romMetadata'][digest]['gameCode']=EUR
        with self.assertRaisesRegex(BuildError,'header'):inspect_rom(path,self.data)

    def test_existing_save_is_unchanged(self):
        source=self.root/'source.sav';source.write_bytes(b'new')
        dest=self.root/'existing.sav';dest.write_bytes(b'progress')
        self.assertFalse(copy_once(source,dest));self.assertEqual(dest.read_bytes(),b'progress')

    def test_save_import(self):
        source=self.root/'source.sav';source.write_bytes(b'progress');dest=self.root/'nested/dest.sav'
        self.assertTrue(copy_once(source,dest));self.assertEqual(dest.read_bytes(),b'progress')

    def test_dry_run_has_no_commands_or_writes(self):
        runner=Runner(True,log_dir=self.root/'logs')
        with patch('subprocess.run') as execute:
            runner.run(['nonexistent','arg with spaces'])
            runner.action('write',lambda:(self.root/'written').write_text('bad'))
            execute.assert_not_called()
        self.assertFalse((self.root/'logs').exists());self.assertFalse((self.root/'written').exists())

    def test_runner_passes_argument_list_without_shell(self):
        runner=Runner(log_dir=self.root/'logs')
        result=subprocess.CompletedProcess([],0,'','')
        with patch('subprocess.run',return_value=result) as execute:
            runner.run(['program','a b;$(command)'])
            self.assertEqual(execute.call_args.args[0],['program','a b;$(command)'])
            self.assertNotIn('shell',execute.call_args.kwargs)

    def test_secret_redaction(self):
        runner=Runner(env={f'{U}_KEY_PASSWORD':'test-secret'})
        self.assertNotIn('test-secret',runner.redact('password=test-secret'))

    def test_single_device(self):
        self.assertEqual(select_device('List of devices attached\nABC\tdevice\n'),'ABC')

    def test_multiple_devices_require_serial(self):
        text='A\tdevice\nB\tdevice\n'
        with self.assertRaises(BuildError):select_device(text)
        self.assertEqual(select_device(text,'B'),'B')

    def test_unauthorized_device_is_rejected(self):
        with self.assertRaises(BuildError):select_device('A\tunauthorized\n','A')

    def test_build_rom_mismatch(self):
        rom=inspect_rom(self.rom('rom.nds'),self.data)
        with self.assertRaises(BuildError):validate_local_rom({'romSha1':'different','romCode':rom.code,'module':'module'},rom)

    def test_public_package_rejects_game_module(self):
        directory=self.root/'build';directory.mkdir()
        (directory/f'{P}-artifacts-Release.json').write_text(json.dumps({'executable':'program','module':'game','romSha1':'derived','romCode':USA.lower()}))
        args=parser().parse_args(['package','--public','--build-dir',str(directory),'--game-dir',str(self.root/'public'),'--dry-run'])
        with self.assertRaises(BuildError):package(args,Runner(True))

    def test_public_destination_must_be_empty(self):
        dest=self.root/'public';dest.mkdir();(dest/'old.nds').write_bytes(b'x')
        args=parser().parse_args(['package','--public','--build-dir',str(self.root/'absent'),'--game-dir',str(dest),'--dry-run'])
        with self.assertRaises(BuildError):package(args,Runner(True))

    def test_source_install_is_rejected(self):
        with self.assertRaises(BuildError):safe_destination(REPO)
        with self.assertRaises(BuildError):safe_destination(REPO/'build/output')

    def test_flags_before_and_after_subcommand(self):
        for argv in [['--dry-run','build','--runtime-only'],['build','--runtime-only','--dry-run'],['android','--dry-run','build','--shell']]:
            self.assertTrue(parser().parse_args(argv).dry_run)

    def test_compile_error_is_not_retried(self):
        runner=Runner(True)
        with patch.object(runner,'run',return_value=subprocess.CompletedProcess([],1,'compile error','')) as execute:
            with self.assertRaises(BuildError):gradle(runner,['java'],self.root)
            self.assertEqual(execute.call_count,1)

    def test_http_429_is_retried(self):
        runner=Runner(True)
        with patch.object(runner,'run',side_effect=[subprocess.CompletedProcess([],1,'status code 429',''),subprocess.CompletedProcess([],0,'','')]) as execute, patch('time.sleep'):
            gradle(runner,['java'],self.root)
            self.assertEqual(execute.call_count,2)


if __name__=='__main__':unittest.main()
