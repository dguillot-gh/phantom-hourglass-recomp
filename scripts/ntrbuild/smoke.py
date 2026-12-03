import shutil
from pathlib import Path

from .core import REPO, WORKSPACE, BuildError, game_dir, prefix, stamp
from .desktop import package_info

SOFTWARE = ['300 shot 01-logos.png', '900 shot 02-title.png', '960 touch 128,96 6',
    '1000 press Start 6', '1200 shot 03-after-start.png', '1260 press A 6', '1500 shot 04.png',
    '1560 touch 128,120 6', '1800 shot 05.png', '2400 shot 06.png', '2410 savestate 1',
    '2440 touch 128,67 6', '2700 shot 07-moved-on.png', '2710 loadstate 1',
    '2760 shot 08-state-loaded.png', '2900 shot 09-after-load.png', '2960 quit']
GPU = ['600 shot gpu-title-4x.png', '960 touch 128,96 6', '1200 shot gpu-4x.png', '1260 quit']
GLES = ['600 shot gles-title-4x.png', '960 touch 128,96 6', '1500 shot gles-4x.png', '1560 quit']


def smoke_test(args, runner):
    directory = game_dir(args)
    package_file = f'.{prefix()}-package.json'
    if runner.dry_run and not (directory / package_file).is_file():
        runner.note(f'Would read {directory}/{package_file}; run software/GPU/GLES tests on scratch data only.')
        return
    data = package_info(directory)
    if not data['romCode'] or not data['module']:
        raise BuildError('Smoke tests require a local game package.')
    rom = directory / 'rom' / f'{data["romCode"]}.nds'
    module = directory / data['module']
    executable = directory / data['executable']
    output = Path(args.output_dir).expanduser().resolve() if args.output_dir else WORKSPACE / 'logs' / f'test-{stamp()}'
    if output.exists():
        raise BuildError('Smoke test output must be a NEW directory; only scratch data may be used.')
    save = Path(args.save).expanduser().resolve() if args.save else directory / 'data/saves' / f'{data["romCode"]}.sav'
    if args.save and not save.is_file():
        raise BuildError(f'Save not found: {save}')
    def run_case(name, program, script, timeout, gpu=False):
        target = output / name
        def prepare():
            (target / 'data').mkdir(parents=True, exist_ok=False)
            (target / 'input.txt').write_text('\n'.join(script) + '\n', encoding='utf-8')
            if save.is_file():
                shutil.copy2(save, target / 'save.sav')
        runner.action(f'Prepare isolated {name} input/data/save copy: {target}', prepare)
        command = [program, rom, '--module', module, '--data-dir', target / 'data',
                   '--no-settings', '--input-script', target / 'input.txt']
        if save.is_file():
            command += ['--save-file', target / 'save.sav']
        # --no-settings alone does not override the runtime's default renderer. "opengl", not "gpu": every game's
        # program takes it, and "gpu" means the compute renderer in some (its log line differs).
        command += ['--renderer', 'opengl' if gpu else 'software']
        if gpu:
            command += ['--scale', '4']
        result = runner.run(command, cwd=target, timeout=timeout, check=False)
        if runner.dry_run:
            return
        (target / 'stdout.log').write_text(result.stdout, encoding='utf-8')
        (target / 'stderr.log').write_text(result.stderr, encoding='utf-8')
        if result.returncode:
            raise BuildError(f'{name} exited with {result.returncode}; see {target}')
        shots = [line.split(' shot ', 1)[1] for line in script if ' shot ' in line]
        if not all((target / shot).is_file() for shot in shots):
            raise BuildError(f'{name}: not all {len(shots)} screenshots exist; see {target}')
        log = result.stdout + result.stderr
        if not gpu:
            if 'video: software renderer' not in log:
                raise BuildError(f'{name}: software renderer did not start; see {target}')
            if not (target / 'data/states/slot-01.state').is_file() or 'state: Saved to slot 1' not in log or 'state: Loaded slot 1' not in log:
                raise BuildError(f'Save-state round trip failed; see {target}')
        elif 'video: OpenGL renderer' not in log:
            raise BuildError(f'{name}: GPU renderer did not start; see {target}')
        runner.note(f'{name}: PASS ({len(shots)} screenshots)')
    run_case('software', executable, SOFTWARE, args.timeout)
    optional = [('gpu', executable, GPU)]
    gles = REPO / 'build/gles-test/frontend' / executable.name
    if gles.is_file() or args.gles:
        optional.append(('gles', gles, GLES))
    for name, program, script in optional:
        try:
            run_case(name, program, script, min(args.timeout, 120), True)
        except BuildError as exc:
            if args.strict_gpu or (args.gles and name == 'gles'):
                raise
            runner.note(f'WARNING: {exc}')
