import hashlib
import json
import os
import shutil
from pathlib import Path

from .core import (
    ENGINE,
    REPO,
    ROOT,
    BuildError,
    build_dir,
    cmake_version,
    copy_once,
    game_dir,
    host_preset,
    msvc_environment,
    prefix,
    safe_destination,
    tool,
)
from .roms import find_rom


def build(args, runner):
    if args.runtime_only and args.generate_only:
        raise BuildError('--runtime-only and --generate-only cannot be combined.')
    rom = None if args.runtime_only else find_rom(args.rom, args.region, variant=getattr(args, 'variant', None),
                                                  env=runner.env, dry_run=runner.dry_run)
    preset = args.preset or host_preset()
    msvc_environment(runner)
    cmake, _ = cmake_version(runner)
    if not runner.env.get('MELONDS_DIR') and not (ENGINE / 'third_party/melonDS/src/NDS.cpp').is_file():
        runner.run(['git', '-C', ROOT, 'submodule', 'update', '--init', '--depth', '1', '--', 'engine/third_party/melonDS'])
    if args.tests and not args.preset:
        preset += '-tests'
    command = [cmake, '--preset', preset, f'-D{prefix().upper()}_ROM={rom.path if rom else ""}',
               f'-D{prefix().upper()}_CLI_PRESET={preset}']
    if args.tests and args.preset:
        # An explicit custom preset may not have a project-specific -tests variant.
        command.append('-DFFCC_BUILD_TESTS=ON')
    if args.clean:
        command.append('--fresh')
    for variable in ('MELONDS_DIR', 'FETCHCONTENT_SOURCE_DIR_SDL3'):
        if runner.env.get(variable):
            command.append(f'-D{variable}={Path(runner.env[variable]).expanduser().resolve().as_posix()}')
    runner.run(command)
    from types import SimpleNamespace
    directory = build_dir(SimpleNamespace(preset=preset, build_dir=None), dry_run=runner.dry_run)
    build_preset = preset
    if args.generate_only and not args.preset and not args.tests:
        build_preset += '-generate'
    command = [cmake, '--build', '--preset', build_preset, '--parallel', args.jobs]
    if args.generate_only and build_preset == preset:
        command += ['--target', f'{prefix()}_generate']
    runner.run(command)
    if args.tests and not args.generate_only:
        runner.run(['ctest', '--preset', preset])
    if args.gles and not args.generate_only:
        sdl = runner.env.get('FETCHCONTENT_SOURCE_DIR_SDL3') or directory / '_deps/sdl3-src'
        runner.run([cmake, '--preset', 'gles-test', f'-DFETCHCONTENT_SOURCE_DIR_SDL3={sdl}'])
        runner.run([cmake, '--build', '--preset', 'gles-test', '--parallel', args.jobs])
    if args.game_dir and not args.generate_only:
        from copy import copy
        package_args = copy(args)
        package_args.build_dir = str(directory)
        package(package_args, runner, rom)
    return directory


def read_artifacts(directory):
    manifests = list(Path(directory).glob(f'{prefix()}-artifacts-*.json'))
    if len(manifests) != 1:
        raise BuildError(f'Expected one CMake artifact manifest in {directory}; configure first.')
    try:
        data = json.loads(manifests[0].read_text(encoding='utf-8'))
        if not data['executable'] or not all(k in data for k in ('module', 'romSha1', 'romCode')):
            raise ValueError('missing artifact fields')
        return data
    except (OSError, ValueError, KeyError, TypeError) as exc:
        raise BuildError(f'Invalid artifact manifest: {exc}') from exc


def validate_local_rom(artifacts, rom):
    if artifacts['romSha1'] != rom.sha1 or artifacts['romCode'] != rom.code:
        raise BuildError('Selected ROM differs from the configured build. Rebuild with this ROM before packaging.')
    if not artifacts['module']:
        raise BuildError('No game module built; build without --runtime-only first.')


def validate_built_module(artifacts):
    module = Path(artifacts['module'])
    try:
        stamp = json.loads(Path(f'{module}.{prefix()}-build.json').read_text(encoding='utf-8'))
        with module.open('rb') as source:
            digest = hashlib.file_digest(source, 'sha256').hexdigest()
        if (stamp['romSha1'] != artifacts['romSha1'] or
                stamp['romCode'] != artifacts['romCode'] or stamp['moduleSha256'] != digest):
            raise ValueError('module does not match the completed ROM build')
    except (OSError, ValueError, KeyError, TypeError) as exc:
        raise BuildError(f'Unverified or stale game module; rebuild before packaging: {exc}') from exc


def package(args, runner, selected_rom=None):
    directory = build_dir(args, dry_run=runner.dry_run)
    destination = safe_destination(game_dir(args))
    public = getattr(args, 'public', False) or getattr(args, 'runtime_only', False)
    rom = None if public else selected_rom or find_rom(args.rom, args.region, variant=getattr(args, 'variant', None),
                                                       env=runner.env, dry_run=runner.dry_run)
    artifacts = read_artifacts(directory) if list(directory.glob(f'{prefix()}-artifacts-*.json')) else None
    if artifacts is None and not runner.dry_run:
        raise BuildError(f'Build first: no artifact manifest in {directory}')
    if artifacts:
        if public and (artifacts['romSha1'] or artifacts['module']):
            raise BuildError('Public package requires a --runtime-only build without ROM-derived code.')
        if rom:
            validate_local_rom(artifacts, rom)
        for key in ('executable', 'module'):
            if artifacts[key] and not Path(artifacts[key]).is_file() and not runner.dry_run:
                raise BuildError(f'Missing built artifact: {artifacts[key]}')
    if public and destination.exists() and any(destination.iterdir()):
        raise BuildError('Public package destination must be empty: exclude old ROMs, modules and saves.')
    if artifacts and rom and not runner.dry_run:
        validate_built_module(artifacts)
    if getattr(args, 'save', None) and not Path(args.save).expanduser().is_file():
        raise BuildError(f'Save not found: {args.save}')
    cmake = tool('cmake', runner)
    runner.run([cmake, '--install', directory, '--prefix', destination, '--component', 'Runtime'])
    if not public:
        runner.run([cmake, '--install', directory, '--prefix', destination, '--component', 'LocalGame'])
    def finish():
        destination.mkdir(parents=True, exist_ok=True)
        executable = Path(artifacts['executable']).name
        module = Path(artifacts['module']).name if artifacts['module'] else ''
        if rom:
            (destination / 'rom').mkdir(exist_ok=True)
            (destination / 'data/saves').mkdir(parents=True, exist_ok=True)
            target = destination / 'rom' / f'{rom.code}.nds'
            if target.resolve() != rom.path:
                shutil.copy2(rom.path, target)
            if getattr(args, 'save', None):
                copy_once(Path(args.save).expanduser(), destination / 'data/saves' / f'{rom.code}.sav')
        (destination / 'portable.txt').write_text('Keep settings and saves beside the game.\n', encoding='utf-8')
        info = {'executable': executable, 'module': module, 'romCode': rom.code if rom else '',
                'romSha1': rom.sha1 if rom else '', 'public': public}
        (destination / f'.{prefix()}-package.json').write_text(json.dumps(info, indent=2) + '\n', encoding='utf-8')
        launcher = ('#!/usr/bin/env python3\nimport subprocess\nimport sys\nfrom pathlib import Path\n'
                    'root = Path(__file__).resolve().parent\n' + f'command = [str(root / {executable!r})]\n')
        if rom:
            launcher += f'command += [str(root / "rom" / {str(rom.code + ".nds")!r})]\n'
        launcher += 'raise SystemExit(subprocess.call(command + sys.argv[1:], cwd=root))\n'
        (destination / 'play.py').write_text(launcher, encoding='utf-8')
        if os.name == 'nt':
            cmd = '@echo off\ncd /d "%~dp0"\n' + f'"%~dp0{executable}" '
            cmd += f'"%~dp0rom\\{rom.code}.nds" ' if rom else ''
            (destination / 'PLAY.cmd').write_text(cmd + '%*\n', encoding='utf-8')
    runner.action(f'Prepare {"public runtime-only" if public else "local game"} folder {destination}; preserve saves/settings', finish)
    return destination


def package_info(directory):
    try:
        data = json.loads((Path(directory) / f'.{prefix()}-package.json').read_text(encoding='utf-8'))
        for key in ('executable', 'module'):
            name = data[key]
            if not isinstance(name, str) or (name and (Path(name).name != name or '/' in name or '\\' in name or name in ('.', '..'))):
                raise ValueError('unsafe artifact name')
        if data['romCode'] and not __import__('re').fullmatch('[a-z0-9]{4}', data['romCode']):
            raise ValueError('invalid ROM code')
        return data
    except (OSError, ValueError, TypeError, KeyError) as exc:
        raise BuildError(f'Not a CLI-created package: {directory}: {exc}') from exc


def play(args, runner):
    directory = game_dir(args)
    info = package_info(directory)
    command = [directory / info['executable']]
    if info['romCode']:
        command.append(directory / 'rom' / f'{info["romCode"]}.nds')
    rest = args.game_args
    runner.run(command + (rest[1:] if rest[:1] == ['--'] else rest), cwd=directory, interactive=True)
