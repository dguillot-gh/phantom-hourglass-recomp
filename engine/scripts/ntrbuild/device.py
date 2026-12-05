import hashlib
import os
import platform
import re
import shutil
import tarfile
import urllib.request
from pathlib import Path

from .android import sdk_path
from .core import ENGINE, REPO, BuildError
from .roms import load_game


def build_device_llvm(args, runner):
    data = load_game()['build']
    version = data['llvmVersion']
    if not re.fullmatch(r'\d+\.\d+\.\d+', version):
        raise BuildError('Invalid LLVM version in JSON.')
    work = Path(args.work or runner.env.get('WORK') or REPO / 'build/device-llvm').expanduser().resolve()
    out = Path(args.out).expanduser().resolve()
    ndk = Path(runner.env['ANDROID_NDK']).expanduser().resolve() if runner.env.get('ANDROID_NDK') else sdk_path(runner) / 'ndk' / data['ndkVersion']
    source = work / f'llvm-project-{version}.src'
    if not (source / 'llvm/CMakeLists.txt').is_file():
        def download():
            work.mkdir(parents=True, exist_ok=True)
            archive = work / 'llvm.tar.xz'
            url = f'https://github.com/llvm/llvm-project/releases/download/llvmorg-{version}/llvm-project-{version}.src.tar.xz'
            with urllib.request.urlopen(url, timeout=120) as response, archive.open('wb') as output:
                shutil.copyfileobj(response, output)
            if args.sha256:
                with archive.open('rb') as file:
                    if hashlib.file_digest(file, 'sha256').hexdigest() != args.sha256.lower():
                        raise BuildError('LLVM archive SHA-256 mismatch.')
            with tarfile.open(archive) as tar:
                prefix = f'llvm-project-{version}.src/'
                parts = ('llvm/', 'clang/', 'lld/', 'cmake/', 'third-party/', 'libunwind/include/')
                members = [m for m in tar.getmembers() if m.name.startswith(tuple(prefix + part for part in parts))]
                tar.extractall(work, members=members, filter='data')
            archive.unlink()
        runner.action(f'Download official LLVM {version} and safely extract sources', download)
    common = ['-G', 'Ninja', '-C', ENGINE / 'cmake/cache/DeviceLLVMCommon.cmake']
    native = work / 'native'
    cross = work / 'android'
    suffix = '.exe' if os.name == 'nt' else ''
    if not (native / 'bin' / f'clang-tblgen{suffix}').is_file():
        runner.run(['cmake', '-S', source / 'llvm', '-B', native, *common, '-DLLVM_ENABLE_PROJECTS=clang'])
        runner.run(['cmake','--build',native,'--parallel',args.jobs,'--target','llvm-tblgen','llvm-min-tblgen','clang-tblgen'])
    runner.run(['cmake','-S',source / 'llvm','-B',cross,'-G','Ninja',
        '-C',ENGINE / 'cmake/cache/DeviceLLVMAndroid.cmake',
        f'-DCMAKE_TOOLCHAIN_FILE={ndk}/build/cmake/android.toolchain.cmake',
        f'-DLLVM_NATIVE_TOOL_DIR={native}/bin',
        f'-DLLVM_TABLEGEN={native}/bin/llvm-tblgen{suffix}',
        f'-DCLANG_TABLEGEN={native}/bin/clang-tblgen{suffix}'])
    runner.run(['cmake','--build',cross,'--parallel',args.jobs,'--target','llvm-driver'])
    def collect():
        out.mkdir(parents=True, exist_ok=True)
        shutil.copy2(cross / 'bin/llvm', out / 'llvm')
        (out / 'VERSION.txt').write_text(f'LLVM {version}, AArch64, built by scripts/build.py device-llvm\n', encoding='utf-8')
    runner.action(f'Collect LLVM in {out}', collect)
    tag = {'Linux':'linux-x86_64','Darwin':'darwin-x86_64','Windows':'windows-x86_64'}[platform.system()]
    runner.run([ndk / f'toolchains/llvm/prebuilt/{tag}/bin/llvm-strip{suffix}', out / 'llvm'])
