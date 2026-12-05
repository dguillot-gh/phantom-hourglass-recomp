from __future__ import annotations

import hashlib
import json
import os
import platform
import re
import shlex
import shutil
import subprocess
import uuid
from datetime import UTC, datetime
from pathlib import Path

# Phantom Tracks: the engine (engine/: this CLI, tools, third_party, cmake) and the game being built (games/<game>/:
# scripts/game.json, CMakePresets.json, android/, build/). The game's own scripts/build.py sets NTR_GAME_DIR.
ENGINE = Path(__file__).resolve().parents[2]
ROOT = ENGINE.parent  # the repository


def _game_dir():
    if os.environ.get('NTR_GAME_DIR'):
        return Path(os.environ['NTR_GAME_DIR']).resolve()
    here = Path.cwd().resolve()
    for path in (here, *here.parents):
        if (path / 'scripts/game.json').is_file() and path.parent == ROOT / 'games':
            return path
    raise SystemExit('Which game? Run games/<game>/scripts/build.py, or set NTR_GAME_DIR to a games/<game> folder.')


REPO = _game_dir()  # the game's folder
WORKSPACE = ROOT.parent  # the folder around the repository: ROMs, logs, game folders, APKs


class BuildError(Exception):
    pass


def game():
    # The game this checkout builds: scripts/game.json, validated.
    from .roms import load_game
    return load_game(REPO / 'scripts/game.json')


def prefix(data=None):
    return (data or game())['cli']['prefix']


def env_name(name, data=None):
    # PH_ROM, ST_ROM, ...
    return f'{prefix(data).upper()}_{name}'


def stem(data=None):
    return (data or game())['cli']['stem']


def stamp():
    return datetime.now(UTC).strftime('%Y%m%d-%H%M%S-%f')


class Runner:
    # Construction, --help and dry runs perform no writes or external commands.
    def __init__(self, dry_run=False, env=None, log_dir=None):
        self.dry_run = dry_run
        self.env = dict(os.environ if env is None else env)
        self.log_dir = Path(log_dir or WORKSPACE / 'logs')
        self.log_file = None

    def redact(self, text):
        for name, value in self.env.items():
            if value and any(word in name.upper() for word in ('PASSWORD', 'TOKEN', 'SECRET')):
                text = text.replace(value, '<redacted>')
        return re.sub(r'(?i)(password=)[^\s]+', r'\1<redacted>', text)

    def note(self, message):
        print(('[dry-run] ' if self.dry_run else '') + self.redact(str(message)), flush=True)

    def action(self, message, function):
        self.note(message)
        if not self.dry_run:
            return function()

    def run(self, argv, *, cwd=REPO, check=True, timeout=None, interactive=False):
        argv = [str(value) for value in argv]
        display = self.redact(shlex.join(argv))
        self.note(f'{display} (cwd: {cwd})')
        if self.dry_run:
            return subprocess.CompletedProcess(argv, 0, '', '')
        self.log_dir.mkdir(parents=True, exist_ok=True)
        if self.log_file is None:
            self.log_file = self.log_dir / f'build-{stamp()}-{uuid.uuid4().hex[:6]}.log'
        try:
            result = subprocess.run(argv, cwd=cwd, env=self.env, capture_output=not interactive,
                                    text=True, errors='replace', timeout=timeout, check=False)
        except subprocess.TimeoutExpired as exc:
            raise BuildError(f'Timed out after {timeout}s: {display}; see {self.log_file}') from exc
        except OSError as exc:
            raise BuildError(f'Cannot execute {argv[0]}: {exc}') from exc
        output = self.redact((result.stdout or '') + (result.stderr or ''))
        if output:
            print(output, end='' if output.endswith('\n') else '\n', flush=True)
        with self.log_file.open('a', encoding='utf-8') as log:
            log.write(f'$ {display}\n{output}\n[exit {result.returncode}]\n')
        if check and result.returncode:
            raise BuildError(f'Command failed ({result.returncode}): {display}; see {self.log_file}')
        return result


def host_preset():
    try:
        return {'Windows': 'windows-release', 'Darwin': 'macos-release', 'Linux': 'linux-release'}[platform.system()]
    except KeyError as exc:
        raise BuildError(f'Unsupported host: {platform.system()}') from exc


def build_dir(args, *, dry_run=False):
    if getattr(args, 'build_dir', None):
        return Path(args.build_dir).expanduser().resolve()
    preset = args.preset or host_preset()
    key = hashlib.sha256(preset.encode('utf-8')).hexdigest()
    metadata = REPO / 'build' / f'.{prefix()}-presets' / f'{key}.json'
    if not metadata.is_file() and dry_run:
        # Display-only placeholder: never pretend a user preset uses a guessed path.
        return REPO / 'build' / f'[CMake resolves {key[:12]}]'
    try:
        data = json.loads(metadata.read_text(encoding='utf-8'))
        if data['preset'] != preset or not isinstance(data['binaryDir'], str):
            raise ValueError('invalid preset identity or binaryDir')
        directory = Path(data['binaryDir'])
        if not directory.is_absolute():
            raise ValueError('binaryDir must be absolute')
        if not (directory / 'CMakeCache.txt').is_file():
            raise ValueError('configured build no longer exists')
        return directory.resolve()
    except (OSError, ValueError, KeyError, TypeError) as exc:
        raise BuildError(f'No usable CMake build metadata for preset {preset!r}; '
                         'configure with scripts/build.py build first, or specify --build-dir.') from exc


def variant(args=None):
    # The variant chosen with --variant (or PREFIX_VARIANT), else the game's first.
    from .roms import select_variant
    return select_variant(game(), getattr(args, 'variant', None))


def apk_name(args=None):
    # A build chosen with --variant has its own APK name; the default build (the best one the player's ROMs allow)
    # is <stem>-latest.apk.
    if getattr(args, 'variant', None) or os.environ.get(env_name('VARIANT')):
        return variant(args)['apk']
    return f'{stem()}-latest.apk'


def game_dir(args):
    return Path(getattr(args, 'game_dir', None) or os.environ.get(env_name('GAME_DIR')) or
                WORKSPACE / variant(args)['gameFolder']).expanduser().resolve()


def tools_cache(env):
    if env.get(env_name('TOOLS_CACHE')):
        return Path(env[env_name('TOOLS_CACHE')]).expanduser().resolve()
    shared = WORKSPACE.parent / 'recomp-backups/tools-cache'
    return shared if shared.is_dir() else WORKSPACE / 'tools-cache'


def tool(name, runner):
    found = shutil.which(name, path=runner.env.get('PATH'))
    if found or runner.dry_run:
        return found or name
    raise BuildError(f'{name} not found on PATH. Run: python scripts/build.py doctor')


def cmake_version(runner):
    cmake = tool('cmake', runner)
    if runner.dry_run:
        return cmake, '3.28.0'
    result = runner.run([cmake, '--version'])
    match = re.search(r'cmake version (\d+)\.(\d+)\.(\d+)', result.stdout)
    if not match or tuple(map(int, match.groups())) < (3, 28, 0):
        raise BuildError('CMake 3.28+ is required.')
    return cmake, '.'.join(match.groups())


def msvc_environment(runner):
    if os.name != 'nt' or runner.env.get('VSCMD_VER'):
        return
    if runner.dry_run:
        runner.note('Load Visual Studio C++/Windows SDK environment via vcvars64.bat')
        return
    vswhere = Path(runner.env.get('ProgramFiles(x86)', r'C:\Program Files (x86)')) / 'Microsoft Visual Studio/Installer/vswhere.exe'
    if not vswhere.is_file():
        raise BuildError('Visual Studio C++ Build Tools missing. Run setup --install --yes.')
    install = runner.run([vswhere, '-latest', '-products', '*', '-requires',
                          'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath']).stdout.strip()
    vcvars = Path(install) / 'VC/Auxiliary/Build/vcvars64.bat'
    if not install or not vcvars.is_file():
        raise BuildError('Visual Studio C++ workload missing.')
    result = runner.run(['cmd.exe', '/d', '/c', f'call "{vcvars}" >nul && set'])
    for line in result.stdout.splitlines():
        key, sep, value = line.partition('=')
        if sep and key:
            runner.env['PATH' if key.upper() == 'PATH' else key] = value


def copy_once(source, destination):
    # Exclusive create also protects a save created concurrently by the game.
    destination = Path(destination)
    destination.parent.mkdir(parents=True, exist_ok=True)
    try:
        with Path(source).open('rb') as src, destination.open('xb') as dst:
            shutil.copyfileobj(src, dst)
    except FileExistsError:
        return False
    return True


def safe_destination(path):
    path = Path(path).resolve()
    if REPO.is_relative_to(path) or ROOT.is_relative_to(path) or path.is_relative_to(REPO / 'build'):
        raise BuildError(f'Refusing to install over source/build/workspace: {path}')
    return path
