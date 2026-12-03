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
        return data
    except (OSError, ValueError, TypeError, KeyError, AttributeError) as exc:
        raise BuildError(f'Invalid game metadata: {exc}') from exc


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


def inspect_rom(path, data, region=None):
    path = Path(path).expanduser().resolve()
    if not path.is_file():
        raise BuildError(f'ROM not found: {path}')
    digest = sha1(path)
    if digest not in data['roms']:
        raise BuildError(f'Unsupported ROM: {path} (SHA-1 {digest})')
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
    result = [WORKSPACE, REPO / 'roms', *[WORKSPACE / p for p in data['romDirs']]]
    if os.name != 'nt':
        result.append(Path('/roms'))
    return result


def find_rom(explicit=None, region=None, *, data=None, directories=None, env=None):
    data = load_game() if data is None else data
    env = os.environ if env is None else env
    upper = data['cli']['prefix'].upper()
    wanted = normalize_region(region or env.get(f'{upper}_REGION'), data)
    explicit = explicit or env.get(f'{upper}_ROM')
    if explicit:
        return inspect_rom(explicit, data, wanted)
    dirs = search_dirs(data, env) if directories is None else [Path(p) for p in directories]
    candidates = set()
    for directory in dirs:
        if directory.is_dir():
            candidates.update(p.resolve() for p in directory.iterdir() if p.is_file() and p.suffix.lower() == '.nds')
    found, rejected = [], []
    for path in sorted(candidates, key=lambda p: p.as_posix()):
        try:
            found.append(inspect_rom(path, data, wanted))
        except (BuildError, OSError) as exc:
            rejected.append(str(exc))
    if not found:
        detail = '; '.join(rejected[:3]) or 'no .nds files in configured directories'
        raise BuildError(f'No supported ROM found. Pass --rom PATH. {detail}')
    return min(found, key=lambda rom: (-rom.priority, rom.path.as_posix()))
