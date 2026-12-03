import os
import platform
import re
import shutil
import subprocess

from .android import java_tool, sdk_path
from .core import BuildError, tool
from .roms import load_game


def doctor(args, runner):
    load_game()
    required = ['git', 'cmake', 'ninja']
    required += ['clang-cl', 'lld-link'] if os.name == 'nt' else [runner.env.get('CXX') or ('clang++' if platform.system() == 'Darwin' else 'g++')]
    missing = []
    for name in required:
        location = shutil.which(name, path=runner.env.get('PATH'))
        runner.note(f'{name}: {location or "MISSING"}')
        if not location:
            missing.append(name)
    cmake = shutil.which('cmake', path=runner.env.get('PATH'))
    if cmake and not runner.dry_run:
        result = subprocess.run([cmake, '--version'], capture_output=True, text=True, check=False)
        match = re.search(r'cmake version (\d+)\.(\d+)', result.stdout)
        if not match or tuple(map(int, match.groups())) < (3, 28):
            missing.append('CMake >= 3.28')
    runner.note(f'Python: {platform.python_version()} (minimum 3.12)')
    runner.note(f'Android SDK (optional): {sdk_path(runner, required=False)}')
    if missing:
        raise BuildError('Missing: ' + ', '.join(missing) + '. See scripts/README.md or setup --install --yes.')


def setup(args, runner):
    if not args.install:
        return doctor(args, runner)
    if not args.yes:
        raise BuildError('Explicit system installation requires --install --yes. Review scripts/README.md first.')
    system = platform.system()
    if system == 'Windows':
        for package in ['Git.Git', 'Kitware.CMake', 'Ninja-build.Ninja', 'LLVM.LLVM', 'Microsoft.VisualStudio.2022.BuildTools']:
            command = [tool('winget', runner), 'install', '--id', package, '-e', '--accept-package-agreements', '--accept-source-agreements']
            if package.endswith('BuildTools'):
                command += ['--override', '--passive --wait --add Microsoft.VisualStudio.Workload.VCTools --add Microsoft.VisualStudio.Component.Windows11SDK.26100 --includeRecommended']
            runner.run(command)
        runner.note('Open a new terminal after installation to refresh PATH.')
    elif system == 'Darwin':
        runner.run([tool('brew', runner), 'install', 'cmake', 'ninja', 'git'])
        runner.note('Xcode Command Line Tools are also required: xcode-select --install')
    else:
        raise BuildError('Use nix develop, or your distribution package manager for CMake 3.28+, Ninja, Git, GCC and SDL dependencies. No automatic sudo.')


def setup_android(args, runner):
    data = load_game()
    sdk = sdk_path(runner, args.sdk, required=False)
    java_tool(runner)
    if not args.install:
        runner.note(f'Android SDK: {sdk}; Java 17 and NDK {data["build"]["ndkVersion"]} required.')
        return
    manager = sdk / 'cmdline-tools/latest/bin' / ('sdkmanager.bat' if os.name == 'nt' else 'sdkmanager')
    if not manager.is_file() and not runner.dry_run:
        raise BuildError('Install Android Studio command-line tools into the SDK first. See scripts/README.md.')
    # License acceptance stays interactive: never pipe yes on the user\'s behalf.
    runner.run([manager, f'--sdk_root={sdk}', '--licenses'], interactive=True)
    runner.run([manager, f'--sdk_root={sdk}', 'platform-tools', 'platforms;android-35',
                f'build-tools;{data["build"]["buildToolsVersion"]}', f'ndk;{data["build"]["ndkVersion"]}'], interactive=True)
