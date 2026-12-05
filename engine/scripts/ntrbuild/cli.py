import argparse
import os
import sys

from .core import BuildError, Runner, env_name, game, prefix


def positive(value):
    number = int(value)
    if number <= 0:
        raise argparse.ArgumentTypeError('must be positive')
    return number


def variant_option(p):
    # --variant only for games that have named variants (Spirit Tracks: qol, dpad, clean, eur).
    ids = [v['id'] for v in game()['variants'] if v['id']]
    if ids:
        p.add_argument('--variant', choices=ids,
                       help=f'which build: {", ".join(ids)} (or {env_name("VARIANT")}; default: the best your ROMs allow)')


def parser():
    top = argparse.ArgumentParser(description=f"{game()['name']}: CMake + Python 3.12+ build tools")
    top.add_argument('--dry-run', action='store_true', help='no external commands, downloads or writes')
    commands = top.add_subparsers(dest='command', required=True)
    def common(p, rom=False, native=False, game=False):
        p.add_argument('--dry-run', action='store_true', default=argparse.SUPPRESS)
        if rom:
            p.add_argument('--rom', help=f'explicit ROM path (or {env_name("ROM")})')
            p.add_argument('--region', help=f'region/alias from game.json (or {env_name("REGION")})')
            variant_option(p)
        if native:
            p.add_argument('--preset', help='OS-specific CMake preset (automatic by default)')
            p.add_argument('--build-dir', help='configured build directory (package/Android only)')
        if game:
            p.add_argument('--game-dir', help=f'game folder (or {env_name("GAME_DIR")})')
            p.add_argument('--save', help='explicit save import; existing saves are NEVER replaced')
    def android_options(p):
        for name in ('sdk','sdl-source','generated-dir','apk-dir','device-clang','cmake-version'):
            p.add_argument('--' + name)
        p.add_argument('--gradle-property', action='append', default=[], metavar='NAME=VALUE')
        p.add_argument('--ci-properties', action='store_true', help=f'read {env_name("GRADLE_ARGS")} from CI environment')
    p = commands.add_parser('doctor', help='read-only prerequisite checks'); common(p)
    p = commands.add_parser('setup', help='check or explicitly install desktop tools'); common(p)
    p.add_argument('--install', action='store_true'); p.add_argument('--yes', action='store_true')
    p = commands.add_parser('build', help='CMake configure/build, optionally install a game folder')
    common(p, rom=True, native=True, game=True)
    p.add_argument('--jobs','-j',type=positive,default=os.cpu_count() or 1)
    p.add_argument('--clean',action='store_true',help='fresh CMake configure, not recursive deletion')
    for name in ('tests','gles','runtime-only','generate-only'):
        p.add_argument('--' + name,action='store_true')
    p = commands.add_parser('package',help='install Runtime/LocalGame components'); common(p,rom=True,native=True,game=True)
    p.add_argument('--public',action='store_true',help='runtime-only build into an EMPTY folder; no ROM/module')
    p = commands.add_parser('play',help='launch packaged game'); common(p,game=True)
    p.add_argument('game_args',nargs=argparse.REMAINDER)
    p = commands.add_parser('smoke-test',help='screenshots and save-state round trip on scratch copies'); common(p,game=True)
    p.add_argument('--output-dir'); p.add_argument('--timeout',type=positive,default=180)
    p.add_argument('--gles',action='store_true'); p.add_argument('--strict-gpu',action='store_true')
    p = commands.add_parser('android',help='SDK setup, APK build, device installation')
    p.add_argument('--dry-run',action='store_true',default=argparse.SUPPRESS)
    sub=p.add_subparsers(dest='android_command',required=True)
    p=sub.add_parser('setup');common(p);p.add_argument('--sdk');p.add_argument('--install',action='store_true')
    p=sub.add_parser('build');common(p,native=True);android_options(p);p.add_argument('--shell',action='store_true')
    variant_option(p)
    p=sub.add_parser('install');common(p,rom=True,game=True)
    for name in ('sdk','serial','apk','package'):
        p.add_argument('--'+name)
    p.add_argument('--no-game',action='store_true',help='APK only, no ROM/save transfer')
    p=commands.add_parser('device-llvm',help='build Android on-device LLVM with CMake');common(p)
    p.add_argument('out');p.add_argument('--work');p.add_argument('--jobs','-j',type=positive,default=os.cpu_count() or 1)
    p.add_argument('--sha256',help='optional official LLVM archive SHA-256')
    p=commands.add_parser('ci',help='private ROM-containing Android build; upload is explicit')
    common(p,rom=True,native=True,game=True);android_options(p)
    p.add_argument('--jobs','-j',type=positive,default=os.cpu_count() or 1)
    p.add_argument('--clean',action='store_true');p.add_argument('--rom-source',default=os.environ.get(env_name('ROM_SOURCE')))
    p.add_argument('--release-repo');p.add_argument('--sha',default='');p.add_argument('--keep',type=positive,default=5)
    p.add_argument('--prune',action='store_true',help=f'explicitly remove older {prefix()}-* releases beyond --keep')
    return top


def main(argv=None):
    args=parser().parse_args(argv)
    runner=Runner(args.dry_run)
    try:
        from . import android, ci, desktop, device, setup, smoke
        actions={'doctor':setup.doctor,'setup':setup.setup,'build':desktop.build,'package':desktop.package,
                 'play':desktop.play,'smoke-test':smoke.smoke_test,'device-llvm':device.build_device_llvm,'ci':ci.ci_build}
        if args.command=='build' and args.build_dir:
            raise BuildError('--build-dir is for package/Android; build uses --preset.')
        action=({'setup':setup.setup_android,'build':android.build_android,'install':android.install_android}[args.android_command]
                if args.command=='android' else actions[args.command])
        action(args,runner)
        return 0
    except (BuildError,OSError,ValueError) as exc:
        print('ERROR: '+runner.redact(str(exc)),file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        return 130
