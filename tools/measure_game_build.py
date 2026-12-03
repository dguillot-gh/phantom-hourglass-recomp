# macOS/Ninja generated-module baseline. Requires <prefix>_generate completed first (prefix: scripts/game.json).
# Outputs contain ROM-derived objects/modules: keep under ignored build/, never upload.
import argparse
import concurrent.futures as cf
import json
import os
import platform
import re
import shlex
import subprocess
import sys
import time
from pathlib import Path

repo = Path(__file__).resolve().parent.parent
P = json.loads((repo / 'scripts/game.json').read_text(encoding='utf-8'))['cli']['prefix']
GAME = f'{P}_game'
parser = argparse.ArgumentParser(description=f'macOS fresh-object {GAME} baseline; NOT a full first build')
parser.add_argument('--build-dir', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--jobs', type=int, default=4)
args = parser.parse_args()
build, out = args.build_dir.resolve(), args.output.resolve()
if sys.platform != 'darwin' or args.jobs < 1 or not (build / 'build.ninja').is_file():
    parser.error('Requires macOS, positive jobs, existing generated Ninja game build')
if (repo / 'build') not in out.parents or out.exists():
    parser.error('--output must be a NEW directory under ignored build/; ROM-derived outputs must stay local')
out.mkdir(parents=True, exist_ok=False)
env = dict(os.environ, CCACHE_DISABLE='1', SCCACHE_DISABLE='1')
def run(cmd, **kw):
    return subprocess.run(cmd, check=True, env=env, **kw)
commands = run(['ninja', '-C', str(build), '-t', 'commands', GAME], capture_output=True, text=True).stdout.splitlines()
compiles = []
objects = {}
for line in commands:
    if f'{GAME}.dir' not in line or ' -c ' not in line:
        continue
    args = shlex.split(line)
    old = args[args.index('-o') + 1]
    obj = out / (Path(old).name)
    objects[old] = str(obj)
    for option, value in [('-o',str(obj)),('-MF',str(obj)+'.d'),('-MT',str(obj))]:
        args[args.index(option)+1] = value
    assert args[0] == '/usr/bin/cc', args[0]
    compiles.append(args)
assert len(compiles) == 65, len(compiles)
link_line = next(x for x in commands if ' -bundle ' in x and f'{GAME}.dir' in x)
link = shlex.split(link_line.split(' && ')[1])
link[link.index('-o')+1] = str(out / f'lib{GAME}.dylib')
link = [objects.get(arg,arg) for arg in link]
started = time.monotonic()
def compile_one(item):
    i,args = item
    logfile = out / (f'compile-{i:02d}.log')
    statfile = out / (f'compile-{i:02d}.time')
    with logfile.open('w') as log:
        run(['/usr/bin/time','-lp','-o',str(statfile),*args],cwd=build,stdout=log,stderr=subprocess.STDOUT,timeout=240)
    return statfile
with cf.ThreadPoolExecutor(max_workers=args.jobs) as executor:
    statfiles = list(executor.map(compile_one,enumerate(compiles)))
compile_seconds = time.monotonic()-started
link_start=time.monotonic()
with (out/'link.log').open('w') as log:
    run(['/usr/bin/time','-lp','-o',str(out/'link.time'),*link],cwd=build,stdout=log,stderr=subprocess.STDOUT,timeout=120)
link_seconds=time.monotonic()-link_start
max_rss = max(int(re.search(r'(\d+)\s+maximum resident set size',p.read_text())[1]) for p in statfiles)
metadata = {
 'kind':'cold generated-module objects, existing generated sources and dependencies; not a full first build',
 'source_commit':run(['git','rev-parse','HEAD'],capture_output=True,text=True).stdout.strip(),
 'host':run(['sysctl','-n','machdep.cpu.brand_string'],capture_output=True,text=True).stdout.strip(),
 'memory_bytes':int(run(['sysctl','-n','hw.memsize'],capture_output=True,text=True).stdout),
 'os':platform.platform(), 'compiler':run(['/usr/bin/cc','--version'],capture_output=True,text=True).stdout.splitlines()[0],
 'cmake':run(['cmake','--version'],capture_output=True,text=True).stdout.splitlines()[0],
 'jobs':args.jobs,'compiler_cache':'disabled; direct /usr/bin/cc','unity':False,'generated_c_files':65,
 'generated_c_bytes':sum(p.stat().st_size for p in (build/'recomp_generated').glob('*.c')),
 'compile_seconds':compile_seconds,'link_seconds':link_seconds,'compile_and_link_seconds':time.monotonic()-started,
 'largest_single_compile_maxrss_bytes':max_rss,
 'memory_limitation':'maximum of individual time -l values, NOT summed concurrent process RSS or physical memory',
 'runs':1,'rom_region':f'see locally configured {P.upper()}_ROM',
 'limitations':['Existing OS filesystem cache; no downloads, configuration, code generation, runtime or dependency compilation.',
 'Single-run baseline; no Unity comparison or speedup claim; Host does not validate lower-memory systems.']}
(out/'result.json').write_text(json.dumps(metadata,indent=2)+'\n')
print(json.dumps(metadata,indent=2))
