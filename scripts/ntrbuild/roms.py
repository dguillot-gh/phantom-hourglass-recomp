from __future__ import annotations

import hashlib
import json
import os
import re
from dataclasses import dataclass
from pathlib import Path

from .core import REPO, WORKSPACE, BuildError


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise BuildError(f'Duplicate JSON key: {key}')
        result[key] = value
    return result


def load_game(path=None):
    try:
        data = json.loads(Path(path or REPO / 'scripts/game.json').read_text(encoding='utf-8'), object_pairs_hook=unique_object)
        if data.get('schemaVersion') != 1:
            raise ValueError('unsupported schemaVersion')
        roms, metadata, regions = data['roms'], data['romMetadata'], data['regions']
        if not isinstance(roms, dict) or not roms or set(roms) != set(metadata):
            raise ValueError('roms and romMetadata must have exactly the same SHA-1 keys')
        aliases = set()
        for region, info in regions.items():
            if not re.fullmatch('[a-z]+', region) or not re.fullmatch('[A-Z0-9]{4}', info['gameCode']):
                raise ValueError('invalid region/gameCode')
            for alias in [region, *info['aliases']]:
                if not isinstance(alias, str) or alias.lower() in aliases:
                    raise ValueError('invalid or duplicate region alias')
                aliases.add(alias.lower())
        for digest, label in roms.items():
            item = metadata[digest]
            if not re.fullmatch('[0-9a-f]{40}', digest) or not isinstance(label, str) or not label:
                raise ValueError('invalid ROM digest/description')
            if item['region'] not in regions or item['gameCode'] != regions[item['region']]['gameCode']:
                raise ValueError('inconsistent ROM gameCode/region')
            if type(item['priority']) is not int or item['priority'] < 0:
                raise ValueError('priority must be a nonnegative integer')
        if not re.fullmatch(r'[A-Za-z][A-Za-z0-9_]*(?:\.[A-Za-z][A-Za-z0-9_]*)+', data['package']):
            raise ValueError('invalid Android package')
        cli = data['cli']
        if not re.fullmatch('[a-z][a-z0-9]{1,7}', cli['prefix']):
            raise ValueError('cli.prefix must be 2-8 lowercase letters/digits')
        if not re.fullmatch('[A-Za-z0-9][A-Za-z0-9_-]*', cli['stem']):
            raise ValueError('invalid cli.stem')
        for field in ('romFile', 'saveFile'):
            if not re.fullmatch('[A-Za-z0-9_.-]+', data[field]) or data[field] in ('.', '..'):
                raise ValueError(f'invalid {field}')
        for digest, item in metadata.items():
            # The recompiler's config folder when it is not the game code (frontend/config/<config>).
            if 'config' in item and not re.fullmatch('[a-z0-9]{4,8}', item['config']):
                raise ValueError(f'invalid config for {digest}')
        validate_variants(data)
        return data
    except (OSError, ValueError, TypeError, KeyError, AttributeError) as exc:
        raise BuildError(f'Invalid game metadata: {exc}') from exc


def relative_path(value, what):
    # A path inside the workspace, written with forward slashes: never absolute, never above it.
    if not isinstance(value, str) or not value or value.startswith(('/', '\\')) or ':' in value:
        raise ValueError(f'invalid {what}: {value!r}')
    if '..' in value.replace('\\', '/').split('/'):
        raise ValueError(f'invalid {what}: {value!r}')
    return value


def validate_variants(data):
    # variants: the builds a game offers (Spirit Tracks: D-pad + QoL, D-pad, clean, Europe). Each may name the ROMs that
    # are that build ("roms", SHA-1s from the table) and a patch that makes one of them from another dump ("patch":
    # the patch file, the folders it is looked for in, the dumps it applies to).
    variants = data['variants']
    if not isinstance(variants, list) or not variants:
        raise ValueError('variants must be a non-empty list')
    ids = set()
    for v in variants:
        if not re.fullmatch('[a-z0-9]*', v['id']) or v['id'] in ids:
            raise ValueError(f'invalid or duplicate variant id: {v["id"]!r}')
        ids.add(v['id'])
        relative_path(v['gameFolder'], 'gameFolder')
        if not re.fullmatch(r'[A-Za-z0-9_.-]+-latest\.apk', v['apk']):
            raise ValueError(f'invalid apk name: {v["apk"]!r}')
        roms = v.get('roms')
        if roms is not None and (not roms or any(r not in data['roms'] for r in roms)):
            raise ValueError(f'variant {v["id"]}: roms must be SHA-1s from the roms table')
        patch = v.get('patch')
        if patch is not None:
            if not roms:
                raise ValueError(f'variant {v["id"]}: a patch needs the roms it makes')
            relative_path(patch['file'], 'patch file')
            for d in patch['dirs']:
                relative_path(d, 'patch folder')
            if not patch['from'] or any(r not in data['roms'] or r in roms for r in patch['from']):
                raise ValueError(f'variant {v["id"]}: patch.from must be other dumps from the roms table')


def select_variant(data, wanted=None, env=None):
    env = os.environ if env is None else env
    wanted = wanted or env.get(f"{data['cli']['prefix'].upper()}_VARIANT")
    if not wanted:
        return data['variants'][0]
    for variant in data['variants']:
        if variant['id'] == wanted.lower():
            return variant
    names = ', '.join(v['id'] for v in data['variants'] if v['id']) or '(none)'
    raise BuildError(f'Unknown variant: {wanted!r}; choose {names}')


def normalize_region(value, data):
    if not value or value.lower() == 'auto':
        return None
    for region, info in data['regions'].items():
        if value.lower() in [region, *[alias.lower() for alias in info['aliases']]]:
            return region
    raise BuildError(f'Unknown region: {value!r}; choose {", ".join(data["regions"])}')


def sha1(path):
    with Path(path).open('rb') as source:
        return hashlib.file_digest(source, 'sha1').hexdigest()


@dataclass(frozen=True)
class Rom:
    path: Path
    sha1: str
    label: str
    code: str
    region: str
    priority: int


def inspect_rom(path, data, region=None, allowed=None):
    path = Path(path).expanduser().resolve()
    if not path.is_file():
        raise BuildError(f'ROM not found: {path}')
    digest = sha1(path)
    if digest not in data['roms']:
        raise BuildError(f'Unsupported ROM: {path} (SHA-1 {digest})')
    if allowed is not None and digest not in allowed:
        raise BuildError(f'{path} is {data["roms"][digest]}, not one this build takes')
    info = data['romMetadata'][digest]
    if region and info['region'] != region:
        raise BuildError(f'Explicit ROM region {info["region"]} differs from requested {region}: {path}')
    with path.open('rb') as source:
        source.seek(12)
        code = source.read(4).decode('ascii', errors='replace')
    if code != info['gameCode']:
        raise BuildError(f'ROM header {code!r} differs from metadata {info["gameCode"]}')
    return Rom(path, digest, data['roms'][digest], code.lower(), info['region'], info['priority'])


def search_dirs(data, env):
    name = f"{data['cli']['prefix'].upper()}_ROMS_DIR"
    if env.get(name):
        return [Path(p).expanduser() for p in env[name].split(os.pathsep) if p]
    result = [WORKSPACE, REPO / 'roms', *[WORKSPACE / p for p in data['romDirs']], patched_dir(data)]
    if os.name != 'nt':
        result.append(Path('/roms'))
    return result


def patched_dir(data):
    # Patched ROMs the CLI makes from the player's own dump: in the workspace, never in the repository.
    return WORKSPACE / 'work' / f"{data['cli']['prefix']}-roms"


def candidates_in(dirs):
    found = set()
    for directory in dirs:
        if directory.is_dir():
            found.update(p.resolve() for p in directory.iterdir() if p.is_file() and p.suffix.lower() == '.nds')
    return sorted(found, key=lambda p: p.as_posix())


def best(paths, data, region, allowed):
    found, rejected = [], []
    for path in paths:
        try:
            found.append(inspect_rom(path, data, region, allowed))
        except (BuildError, OSError) as exc:
            rejected.append(str(exc))
    return (min(found, key=lambda rom: (-rom.priority, rom.path.as_posix())) if found else None), rejected


def make_patched(base, variant, data, dry_run=False):
    """The variant's ROM made from the player's dump with the variant's patch, checked by SHA-1."""
    from . import bps
    patch = variant['patch']
    places = [WORKSPACE / d for d in patch['dirs']] + [WORKSPACE / 'roms', WORKSPACE]
    patch_file = next((d / patch['file'] for d in places if (d / patch['file']).is_file()), None)
    out = patched_dir(data) / f"{data['cli']['stem']}-{variant['id']}.nds"
    expected = variant['roms']
    if patch_file is None:
        raise BuildError(f"Patch {patch['file']} not found in {', '.join(str(d) for d in places)}: "
                         'unzip it there, or choose another variant.')
    if dry_run:
        print(f'[dry-run] Patch {base.path} with {patch_file} -> {out}', flush=True)
        digest = expected[0]
        info = data['romMetadata'][digest]
        return Rom(out, digest, data['roms'][digest], info['gameCode'].lower(), info['region'], info['priority'])
    try:
        result = bps.apply(base.path.read_bytes(), patch_file.read_bytes())
    except bps.BpsError as exc:
        raise BuildError(f'Patch {patch_file} does not apply to {base.path}: {exc}') from exc
    if hashlib.sha1(result).hexdigest() not in expected:
        raise BuildError(f'Patching {base.path} with {patch_file} made an unknown ROM: not the {variant["label"]} build.')
    out.parent.mkdir(parents=True, exist_ok=True)
    temp = out.with_suffix('.tmp')
    temp.write_bytes(result)
    temp.replace(out)
    print(f'Patched {base.path} with {patch_file} -> {out}', flush=True)
    return inspect_rom(out, data, None, set(expected))


def rom_for_variant(chosen, explicit, paths, data, wanted, dry_run):
    allowed = set(chosen.get('roms') or data['roms'])
    bases = set(chosen['patch']['from']) if chosen.get('patch') else set()
    if explicit:
        rom = inspect_rom(explicit, data, wanted, allowed | bases)
        return rom if rom.sha1 in allowed else make_patched(rom, chosen, data, dry_run)
    rom, rejected = best(paths, data, wanted, allowed)
    if rom:
        return rom
    if bases:
        base, more = best(paths, data, wanted, bases)
        if base:
            return make_patched(base, chosen, data, dry_run)
        rejected += more
    detail = '; '.join(rejected[:3]) or 'no .nds files in configured directories'
    which = f' for {chosen["label"]}' if chosen['label'] else ''
    raise BuildError(f'No supported ROM{which} found. Pass --rom PATH. {detail}')


def find_rom(explicit=None, region=None, *, variant=None, data=None, directories=None, env=None, dry_run=False):
    """The ROM to build. With a variant (--variant or PREFIX_VARIANT), only that build's ROMs, patching the player's
    dump when the variant has a patch. Without one, the best build the player's ROMs allow: the variants in their
    game.json order, so a plain dump is enough (the patched builds are made when their patch is there)."""
    data = load_game() if data is None else data
    env = os.environ if env is None else env
    upper = data['cli']['prefix'].upper()
    wanted = normalize_region(region or env.get(f'{upper}_REGION'), data)
    requested = variant or env.get(f'{upper}_VARIANT')
    explicit = explicit or env.get(f'{upper}_ROM')
    dirs = search_dirs(data, env) if directories is None else [Path(p) for p in directories]
    paths = [] if explicit else candidates_in(dirs)
    if requested:
        return rom_for_variant(select_variant(data, requested, env), explicit, paths, data, wanted, dry_run)
    skipped = []
    for chosen in data['variants']:
        try:
            rom = rom_for_variant(chosen, explicit, paths, data, wanted, dry_run)
        except BuildError as exc:
            skipped.append((chosen, exc))
            continue
        if skipped:
            # What the player could add for the builds before this one (a patch, another dump), said once.
            reasons = '; '.join(f"{v['label']}: {exc}" for v, exc in skipped)
            print(f"Building the {chosen['label']} build from {rom.path}. Not built: {reasons}", flush=True)
        return rom
    if len(skipped) == 1:
        raise skipped[0][1]
    if not explicit and not paths:
        raise BuildError('No ROM found: put your dump (.nds) in one of ' + ', '.join(str(d) for d in dirs) +
                         ', or pass --rom PATH.')
    reasons = '; '.join(f"{v['label']}: {exc}" for v, exc in skipped)
    raise BuildError(f'No build can be made from your ROM files. Pass --rom PATH. ({reasons})')
