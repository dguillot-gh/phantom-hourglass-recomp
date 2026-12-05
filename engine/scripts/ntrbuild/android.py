import os
import re
import shlex
import shutil
import time
import uuid
from pathlib import Path, PurePosixPath

from .core import (
    ENGINE,
    REPO,
    WORKSPACE,
    BuildError,
    build_dir,
    cmake_version,
    env_name,
    game_dir,
    prefix,
    stamp,
    stem,
    tool,
    tools_cache,
    apk_name,
)
from .roms import find_rom, load_game


def sdk_path(runner, explicit=None, required=True):
    candidates = [explicit] if explicit else [runner.env.get('ANDROID_HOME'), runner.env.get('ANDROID_SDK_ROOT'),
        tools_cache(runner.env) / 'android-sdk', Path.home() / 'Library/Android/sdk', Path.home() / 'Android/Sdk']
    if not explicit and runner.env.get('LOCALAPPDATA'):
        candidates.append(Path(runner.env['LOCALAPPDATA']) / 'Android/Sdk')
    for candidate in candidates:
        if candidate and Path(candidate).expanduser().is_dir():
            return Path(candidate).expanduser().resolve()
    if runner.dry_run or not required:
        return Path(explicit).expanduser().resolve() if explicit else tools_cache(runner.env) / 'android-sdk'
    raise BuildError('Android SDK missing. Set ANDROID_HOME or --sdk. See scripts/README.md.')


def java_tool(runner):
    homes = [runner.env.get('JAVA_HOME'), *sorted(tools_cache(runner.env).glob('jdk-17*')),
             '/opt/homebrew/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home']
    for home in homes:
        if home:
            java = Path(home) / 'bin' / ('java.exe' if os.name == 'nt' else 'java')
            if java.is_file():
                runner.env['JAVA_HOME'] = str(home)
                return java
    return tool('java', runner)


def gradle(runner, command, cwd):
    for attempt in range(1, 4):
        result = runner.run(command, cwd=cwd, check=False)
        if result.returncode == 0:
            return
        if '429' not in (result.stdout or '') + (result.stderr or '') or attempt == 3:
            raise BuildError(f'Gradle failed ({result.returncode}); see {runner.log_file}')
        runner.note(f'Maven HTTP 429: retry {attempt}/3 in {attempt * 60}s')
        time.sleep(attempt * 60)


def build_android(args, runner):
    data = load_game()
    sdk = sdk_path(runner, args.sdk)
    ndk = sdk / 'ndk' / data['build']['ndkVersion']
    if not ndk.is_dir() and not runner.dry_run:
        raise BuildError(f'NDK missing: {ndk}. Run android setup --install.')
    java = java_tool(runner)
    if args.cmake_version:
        version = args.cmake_version
        cmake = sdk / 'cmake' / version / 'bin' / ('cmake.exe' if os.name == 'nt' else 'cmake')
        ninja = cmake.parent / ('ninja.exe' if os.name == 'nt' else 'ninja')
    else:
        cmake, version = cmake_version(runner)
        ninja = tool('ninja', runner)
    try:
        native = build_dir(args, dry_run=runner.dry_run)
    except BuildError:
        if not args.shell or args.build_dir:
            raise
        # Shell APKs need neither generated game code nor a configured desktop build.
        native = REPO / 'build/android-shell-host'
    generated = Path(args.generated_dir).expanduser().resolve() if args.generated_dir else native / 'recomp_generated'
    if not args.shell and not (generated / 'func_table.c').is_file() and not runner.dry_run:
        raise BuildError('Missing generated C: run build --generate-only, or use android build --shell.')
    source = args.sdl_source or runner.env.get('FETCHCONTENT_SOURCE_DIR_SDL3')
    sdl = Path(source).expanduser().resolve() if source else native / '_deps/sdl3-src'
    if not (sdl / 'android-project/app/src/main/java/org/libsdl/app/SDLActivity.java').is_file():
        if source and not runner.dry_run:
            raise BuildError(f'SDL Java sources missing in supplied source: {sdl}')
        if not source:
            sdl = REPO / 'build/deps/sdl3-src'
            if not (sdl / 'CMakeLists.txt').is_file():
                runner.run(['git', 'clone', '--depth', '1', '--branch', data['build']['sdlVersion'],
                            'https://github.com/libsdl-org/SDL.git', sdl])
    android = REPO / 'android'
    def prepare():
        legacy = android / 'app/src/main/java/org/libsdl'
        if legacy.exists():
            shutil.rmtree(legacy)
        dest = ENGINE / 'android/src/main/java/org/libsdl/app'
        sources = sorted((sdl / 'android-project/app/src/main/java/org/libsdl/app').glob('*.java'))
        if not sources:
            raise BuildError(f'SDL Java sources missing: {sdl}')
        dest.mkdir(parents=True, exist_ok=True)
        for path in sources:
            shutil.copy2(path, dest / path.name)
        props = android / 'local.properties'
        old = props.read_text(encoding='utf-8').splitlines() if props.exists() else []
        old = [line for line in old if not line.startswith(('sdk.dir=', 'cmake.dir='))]
        old += [f'sdk.dir={sdk.as_posix()}', f'cmake.dir={Path(cmake).resolve().parent.parent.as_posix()}']
        props.write_text('\n'.join(old) + '\n', encoding='utf-8')
    runner.action('Copy matching SDL Java and update Android local.properties (preserve unrelated properties)', prepare)
    runner.env['ANDROID_HOME'] = str(sdk)
    runner.env.setdefault('GRADLE_USER_HOME', str(tools_cache(runner.env) / 'gradle'))
    wrapper = android / 'gradle/wrapper/gradle-wrapper.jar'
    base = [java, '-classpath', wrapper, 'org.gradle.wrapper.GradleWrapperMain', '--no-daemon', '-p', android]
    p = prefix()  # Gradle properties of the game's build.gradle: phShell, stShell, ...
    properties = [f'-P{p}CmakeVersion={version}', f'-P{p}Ninja={Path(ninja).as_posix()}',
                  f'-P{p}GeneratedDir={generated.as_posix()}', f'-P{p}SdlSource={sdl.as_posix()}']
    if args.shell:
        properties.append(f'-P{p}Shell')
    elif not runner.dry_run:
        from .desktop import read_artifacts
        artifacts = read_artifacts(native)
        if artifacts['romSha1']:
            properties += [f'-P{p}RomSha1={artifacts["romSha1"]}', f'-P{p}RomVariant={data["roms"][artifacts["romSha1"]]}']
    if args.device_clang:
        properties.append(f'-P{p}DeviceClang={Path(args.device_clang).resolve().as_posix()}')
    for value in args.gradle_property:
        if 'password' in value.lower() or '=' not in value:
            raise BuildError('--gradle-property expects NAME=VALUE; pass signing passwords via environment.')
        properties.append('-P' + value)
    if args.ci_properties:
        properties += shlex.split(runner.env.get(env_name('GRADLE_ARGS'), ''))
    key = runner.env.get(env_name('KEYSTORE'))
    cached_key = tools_cache(runner.env) / 'debug.keystore'
    if not key and cached_key.is_file():
        key = str(cached_key)
        runner.env.setdefault(env_name('KEYSTORE_PASSWORD'), 'android')
        runner.env.setdefault(env_name('KEY_ALIAS'), 'androiddebugkey')
        runner.env.setdefault(env_name('KEY_PASSWORD'), 'android')
    if key:
        properties.append(f'-P{p}Keystore={Path(key).resolve().as_posix()}')
    for source_name, prop in [(env_name('KEYSTORE_PASSWORD'), f'{p}KeystorePassword'), (env_name('KEY_ALIAS'), f'{p}KeyAlias'),
                              (env_name('KEY_PASSWORD'), f'{p}KeyPassword')]:
        if runner.env.get(source_name):
            runner.env[f'ORG_GRADLE_PROJECT_{prop}'] = runner.env[source_name]
        elif key and not runner.dry_run:
            raise BuildError(f'{source_name} is required with {env_name("KEYSTORE")}.')
    patched = native / 'third_party/melonds_patched/OpenGL_shaders'
    shaders = sorted((ndk / 'shader-tools').glob('**/glslc*')) if ndk.is_dir() else []
    if patched.is_dir() and shaders:
        import sys
        result = runner.run([sys.executable, ENGINE / 'tools/check_gles_shaders.py', cmake, shaders[0], patched], check=False)
        if result.returncode:
            runner.note('WARNING: GLES shader validation failed; software rendering remains available.')
    gradle(runner, base + ['help'] + properties, android)
    gradle(runner, base + [':app:assembleDebug'] + properties, android)
    apk = android / 'app/build/outputs/apk/debug/app-debug.apk'
    output = Path(args.apk_dir).expanduser().resolve() if args.apk_dir else WORKSPACE / 'apks'
    # The shell APK is the same for every variant; a private game APK is named by its variant (game.json "apk").
    name = f'{stem()}-shell' if args.shell else apk_name(args).removesuffix('-latest.apk')
    def collect():
        if not apk.is_file():
            raise BuildError(f'Gradle completed without {apk}')
        output.mkdir(parents=True, exist_ok=True)
        shutil.copy2(apk, output / f'{name}-{stamp()}.apk')
        shutil.copy2(apk, output / f'{name}-latest.apk')
    runner.action(f'Collect {"public shell" if args.shell else "private game-containing"} APK in {output}', collect)
    return output / f'{name}-latest.apk'


def select_device(output, requested=None):
    devices = {}
    for line in output.splitlines():
        fields = line.split()
        if len(fields) >= 2 and fields[1] in ('device', 'unauthorized', 'offline'):
            devices[fields[0]] = fields[1]
    if requested:
        if devices.get(requested) != 'device':
            raise BuildError(f'Device absent/offline/unauthorized: {requested}; devices: {devices}')
        return requested
    ready = [key for key, state in devices.items() if state == 'device']
    if len(ready) != 1:
        raise BuildError(f'Expected one authorized device; pass --serial. Devices: {devices}')
    return ready[0]


def install_android(args, runner):
    data = load_game()
    package = args.package or data['package']
    if not re.fullmatch(r'[A-Za-z][A-Za-z0-9_]*(?:\.[A-Za-z][A-Za-z0-9_]*)+', package):
        raise BuildError('Invalid Android package.')
    sdk = sdk_path(runner, args.sdk, required=False)
    adb = sdk / 'platform-tools' / ('adb.exe' if os.name == 'nt' else 'adb')
    if not adb.is_file():
        adb = tool('adb', runner)
    rom = None if args.no_game else find_rom(args.rom, args.region, variant=getattr(args, 'variant', None),
                                             env=runner.env, dry_run=runner.dry_run)
    apk = Path(args.apk).expanduser().resolve() if args.apk else WORKSPACE / 'apks' / apk_name(args)
    if not apk.is_file() and not runner.dry_run:
        raise BuildError(f'APK missing: {apk}')
    save = None
    if rom:
        save = Path(args.save).expanduser().resolve() if args.save else game_dir(args) / 'data/saves' / f'{rom.code}.sav'
        if args.save and not save.is_file():
            raise BuildError(f'Save missing: {save}')
    requested = args.serial or runner.env.get('ANDROID_SERIAL')
    serial = (requested or '<selected-device>') if runner.dry_run else select_device(runner.run([adb, 'devices']).stdout, requested)
    def call(command, **kwargs):
        return runner.run([adb, '-s', serial, *command], **kwargs)
    def in_app(command):
        return call(['shell', f'run-as {shlex.quote(package)} sh -c {shlex.quote(command)}'])
    def exists(path):
        result = in_app(f'if [ -f {shlex.quote(path)} ]; then echo PRESENT; else echo ABSENT; fi')
        if runner.dry_run:
            return False
        answer = result.stdout.strip()
        if answer not in ('PRESENT', 'ABSENT'):
            raise BuildError('Cannot safely determine whether app data exists; refusing to overwrite.')
        return answer == 'PRESENT'
    def push(source, destination, exclusive=False):
        temp = f'/data/local/tmp/{prefix()}-' + uuid.uuid4().hex + '.bin'
        call(['push', source, temp])
        try:
            # noclobber makes the save write exclusive even if the game creates it concurrently.
            command = f'mkdir -p {shlex.quote(str(PurePosixPath(destination).parent))} && '
            command += ('set -C; ' if exclusive else '') + f'cat > {shlex.quote(destination)}'
            call(['shell', f'cat {shlex.quote(temp)} | run-as {shlex.quote(package)} sh -c {shlex.quote(command)}'])
        finally:
            call(['shell', 'rm', '-f', temp], check=False)
    call(['install', '-r', apk])
    call(['shell', 'am', 'force-stop', package])
    if rom:
        target = f'files/rom/{data["romFile"]}'
        same = exists(target) and in_app(f'sha1sum {shlex.quote(target)}').stdout.split()[0].lower() == rom.sha1
        if not same:
            push(rom.path, target)
        if save.is_file():
            target_save = f'files/saves/{data["saveFile"]}'
            if exists(target_save):
                runner.note('Existing phone save preserved.')
            else:
                push(save, target_save, exclusive=True)
    call(['shell', 'am', 'start', '-n', f'{package}/.LauncherActivity'])
