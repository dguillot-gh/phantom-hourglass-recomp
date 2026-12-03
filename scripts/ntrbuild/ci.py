import json
import shutil

from .android import build_android
from .core import WORKSPACE, BuildError, game, prefix, stamp, tool
from .desktop import build
from .roms import find_rom


def ci_build(args, runner):
    if shutil.disk_usage(WORKSPACE).free < 8 * 1024**3:
        raise BuildError('Private Android builds require at least 8 GiB free disk space.')
    if not args.rom and args.rom_source:
        args.rom = str(find_rom(region=args.region, variant=getattr(args, 'variant', None), directories=[args.rom_source],
                                env=runner.env, dry_run=runner.dry_run).path)
    args.runtime_only, args.generate_only, args.tests, args.gles = False, True, False, False
    build(args, runner)
    args.shell = False
    apk = build_android(args, runner)
    if not args.release_repo:
        return
    gh = tool('gh', runner)
    if runner.dry_run:
        runner.note(f'Would verify {args.release_repo} is PRIVATE before uploading any game data.')
    else:
        info = json.loads(runner.run([gh, 'repo', 'view', args.release_repo, '--json', 'isPrivate']).stdout)
        if info.get('isPrivate') is not True:
            raise BuildError('Refusing to upload a ROM-containing APK to a public repository.')
    tag = f'{prefix()}-{stamp()}-{args.sha[:7] if args.sha else "manual"}'
    runner.run([gh,'release','create',tag,apk,'--repo',args.release_repo,'--title',f"{game()['name']} {tag}",
                '--notes','Private build from your own ROM. Contains game data: do not redistribute.'])
    if args.prune:
        result = runner.run([gh,'release','list','--repo',args.release_repo,'--limit','200','--json','tagName,createdAt'])
        releases = [] if runner.dry_run else json.loads(result.stdout)
        releases = sorted((r for r in releases if r['tagName'].startswith(f'{prefix()}-')), key=lambda r:r['createdAt'], reverse=True)
        for release in releases[args.keep:]:
            runner.run([gh,'release','delete',release['tagName'],'--repo',args.release_repo,'--cleanup-tag','--yes'])
