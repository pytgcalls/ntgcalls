import argparse
import fcntl
import json
import os
import re
import resource
import shutil
import statistics
import subprocess
import sys
import time
from pathlib import Path

import banner

HERE = Path(__file__).resolve().parent
README = HERE.parent / 'README.md'
RESULTS = HERE / 'results.json'
CACHE = Path.home() / '.cache' / 'ntgcalls-benchmarks'
RUNS = CACHE / 'runs.jsonl'
MADELINE_SESSION = CACHE / 'madeline' / 'bench.madeline'
DEFAULT_ENV = Path.home() / '.config' / 'ntgbench.env'
REQUIRED_KEYS = ('TG_API_ID', 'TG_API_HASH', 'TG_SESSION', 'TG_CHATS')
CONTAINER_KEYS = ('TG_API_ID', 'TG_API_HASH', 'TG_SESSION')
CONTAINER_NAME = 'ntgcalls-benchmark'
SOURCE_SECONDS = 300
DECODE_SECONDS = 40
RUN_TIMEOUT = 280
EXIT_TIMEOUT = 15
MAX_FAILURES = 3
MEASURE_SECONDS = 40
RUN_SECONDS = 110
SHORT_PAUSE = 90
LONG_PAUSE = 200
RAW_AUDIO = ['-f', 's16le', '-ar', '48000', '-ac', '2']
STATE = re.compile(r'connection state .* chat (-?\d+) is now (\w+)')
FORMATS = {'pcm': 'wav', 'opus': 'ogg'}
TABLE = re.compile(
    r'(<!-- benchmark:start -->\n).*?(<!-- benchmark:end -->)', re.DOTALL
)


def read_env(path):
    if not path.exists():
        raise SystemExit(f'{path} is missing, see benchmarks/README.md')
    env = {}
    for line in path.read_text(encoding='utf-8').splitlines():
        key, separator, value = line.partition('=')
        if separator and not key.startswith('#'):
            env[key.strip()] = value.strip().strip('\'"')
    missing = [key for key in REQUIRED_KEYS if not env.get(key)]
    if missing:
        raise SystemExit(f'{path} needs {", ".join(missing)}')
    return env


def container_tool():
    if shutil.which('podman'):
        return [
            'podman',
            f'--root={CACHE / "containers"}',
            f'--runroot=/run/user/{os.getuid()}/{CONTAINER_NAME}',
        ]
    if shutil.which('docker'):
        return ['docker']
    raise SystemExit('Podman or Docker is needed')


def ffmpeg(*arguments):
    subprocess.run(['ffmpeg', '-v', 'error', '-y', *arguments], check=True)


def prepare_source(source):
    names = [CACHE / f'input.{suffix}' for suffix in ('raw', 'wav', 'ogg')]
    if source is None:
        if all(name.exists() for name in names):
            return
        raise SystemExit('Use --source with an audio file the first time')
    length = ['-t', str(SOURCE_SECONDS)]
    ffmpeg(
        '-stream_loop',
        '-1',
        '-i',
        source,
        *length,
        '-vn',
        *RAW_AUDIO,
        names[0],
    )
    ffmpeg(*RAW_AUDIO, '-i', names[0], names[1])
    ffmpeg('-i', names[1], '-c:a', 'libopus', '-b:a', '128k', names[2])


def build_images(tool, engines):
    for engine in engines:
        recipe = HERE / 'containers' / f'{engine}.Containerfile'
        if recipe.exists():
            print(f'Preparing {engine}', flush=True)
            subprocess.run(
                [
                    *tool,
                    'build',
                    '-q',
                    '-t',
                    image(engine),
                    '-f',
                    recipe,
                    HERE,
                ],
                check=True,
                stdout=subprocess.DEVNULL,
            )


def image(engine):
    return f'{CONTAINER_NAME}-{engine}'


def container_command(tool, engine, *options):
    command = [*tool, 'run', '--rm', '--name', CONTAINER_NAME]
    command += ['--network', 'host', '--security-opt', 'label=disable']
    for key in CONTAINER_KEYS:
        command += ['-e', key]
    command += ['-v', f'{HERE}:/bench', '-v', f'{CACHE}:/data:ro']
    if engine == 'madeline':
        command += ['--user', '0', '-v', f'{CACHE / "madeline"}:/work']
    return [*command, *options, image(engine)]


def engine_command(tool, engine, source, chats):
    if engine == 'ntgcalls':
        script = HERE / 'ntgcalls_bench.py'
        return [sys.executable, script, CACHE / f'input.{source}', *chats]
    suffix = 'raw' if engine == 'tgcalls' else source
    command = container_command(tool, engine)
    command += [f'/data/input.{suffix}', *chats]
    if engine == 'madeline':
        command += ['--session', 'bench', '--workdir', '/work']
    return command


def login_madeline(tool, env, chat):
    if MADELINE_SESSION.exists():
        return
    print('MadelineProto needs to log in once', flush=True)
    command = container_command(tool, 'madeline', '-it')
    command += ['/data/input.ogg', chat, '--seconds', '1']
    command += ['--session', 'bench', '--workdir', '/work']
    subprocess.run(command, env=env, check=True)


def execute(tool, engine, command, env):
    log = CACHE / f'{engine}.log'
    changes = 0
    changed = time.monotonic()
    finished = []
    stable = False
    with log.open('w', encoding='utf-8') as output:
        process = subprocess.Popen(
            command, env=env, stdout=output, stderr=subprocess.STDOUT
        )
        try:
            deadline = time.monotonic() + RUN_TIMEOUT
            while process.poll() is None and time.monotonic() < deadline:
                time.sleep(1)
                if finished:
                    continue
                running, *finished = split_output(read_log(log))
                states = STATE.findall(running)
                if len(states) != changes:
                    changes = len(states)
                    changed = time.monotonic()
                if finished:
                    deadline = time.monotonic() + EXIT_TIMEOUT
                    stable = time.monotonic() - changed > MEASURE_SECONDS
        finally:
            if process.poll() is None:
                process.terminate()
            if engine != 'ntgcalls':
                subprocess.run(
                    [*tool, 'rm', '-f', CONTAINER_NAME],
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
            process.wait()
    return read_log(log), stable


def split_output(output):
    return re.split(r'^(?=calls=)', output, maxsplit=1, flags=re.MULTILINE)


def read_log(path):
    return path.read_text(encoding='utf-8', errors='replace')


def parse_output(engine, output, stable, calls):
    found = re.search(r'^calls=.*$', output, re.MULTILINE)
    if not found:
        return None
    fields = dict(re.findall(r'(\w+)=(-?[\d.]+)', found[0]))
    if engine == 'madeline':
        states = dict(STATE.findall(split_output(output)[0]))
        connected = list(states.values()).count('connected')
        if not stable or connected != calls:
            return None
    elif int(fields.get('connected', calls)) != calls:
        return None
    return {
        'cpu': float(fields['cpu']) + float(fields.get('ffmpeg_cpu', 0)),
        'memory': float(fields['rss_delta']),
    }


def failure_reason(output):
    lines = [line.strip() for line in output.splitlines() if line.strip()]
    return lines[-1][:160] if lines else 'no output'


def load_runs(cells, resume):
    if not RUNS.exists():
        return []
    runs = [json.loads(line) for line in RUNS.read_text().splitlines()]
    return [run for run in runs if resume or tuple(run['cell']) not in cells]


def save_runs(store, runs):
    store.write_text(''.join(json.dumps(run) + '\n' for run in runs))


def matching(runs, cell):
    return [run for run in runs if tuple(run['cell']) == cell]


def is_pending(runs, cell, wanted):
    done = matching(runs, cell)
    valid = sum(run['cpu'] is not None for run in done)
    return valid < wanted and len(done) - valid < MAX_FAILURES


def row_name(scenario):
    return f'{scenario["calls"]}-{scenario["source"]}'


def list_cells(engines, scenarios):
    return [
        (engine, scenario['calls'], scenario['source'])
        for scenario in scenarios
        for engine in engines
        if (engine, scenario['source']) != ('tgcalls', 'opus')
    ]


def pause_after(calls):
    return SHORT_PAUSE if calls == 1 else LONG_PAUSE


def choose_chats(chats, calls, turn):
    half = len(chats) // 2
    if turn % 2 and half >= calls:
        return chats[half : half + calls]
    return chats[:calls]


def measure_cells(tool, env, chats, cells, wanted, runs, store=None):
    turn = len(runs)
    while pending := [c for c in cells if is_pending(runs, c, wanted)]:
        for cell in pending:
            engine, calls, source = cell
            selected = choose_chats(chats, calls, turn)
            command = engine_command(tool, engine, FORMATS[source], selected)
            output, stable = execute(tool, engine, command, env)
            result = parse_output(engine, output, stable, calls)
            run = {'cell': cell, **(result or {'cpu': None, 'memory': None})}
            runs.append(run)
            turn += 1
            if store:
                save_runs(store, runs)
            outcome = (
                f'{result["cpu"]:.2f}% CPU, {result["memory"]:.1f} MiB'
                if result
                else f'failed: {failure_reason(output)}'
            )
            print(
                f'{time.strftime("%H:%M:%S")} {engine} {calls} {source}: '
                f'{outcome}',
                flush=True,
            )
            if any(is_pending(runs, c, wanted) for c in cells):
                time.sleep(pause_after(calls))


def measure_decoding():
    before = resource.getrusage(resource.RUSAGE_CHILDREN)
    start = time.monotonic()
    length = ['-t', str(DECODE_SECONDS)]
    ffmpeg('-re', '-i', CACHE / 'input.ogg', *length, *RAW_AUDIO, '/dev/null')
    after = resource.getrusage(resource.RUSAGE_CHILDREN)
    spent = after.ru_utime + after.ru_stime - before.ru_utime - before.ru_stime
    return spent / (time.monotonic() - start) * 100


def median_cpu(runs, cell):
    values = [r['cpu'] for r in matching(runs, cell) if r['cpu'] is not None]
    return statistics.median(values) if values else None


def is_measured(runs, engine, scenario):
    source = 'pcm' if engine == 'tgcalls' else scenario['source']
    return bool(matching(runs, (engine, scenario['calls'], source)))


def cell_value(runs, engine, scenario, decoding):
    calls = scenario['calls']
    if (engine, scenario['source']) != ('tgcalls', 'opus'):
        value = median_cpu(runs, (engine, calls, scenario['source']))
    else:
        value = median_cpu(runs, (engine, calls, 'pcm'))
        value = None if value is None else value + calls * decoding
    return None if value is None else round(value, 2)


def format_ratio(value, base):
    ratio = value / base
    return f'{ratio:.{0 if ratio >= 10 else 1}f}×'


def table_cell(value, base, is_base):
    if value is None:
        return 'not measured'
    share = banner.format_share(value)
    if is_base:
        return f'**{share}**'
    return share if base is None else f'{share} ({format_ratio(value, base)})'


def render_table(data):
    names = [
        f'[{engine["name"]}]({engine["url"]})'
        if 'url' in engine
        else engine['name']
        for engine in data['engines']
    ]
    rows = [
        ['Calls', 'Source', *names],
        [':-----:', ':-------', *[':------:'] * len(names)],
    ]
    for scenario in data['scenarios']:
        base = scenario['values'][0]
        cells = [
            table_cell(value, base, index == 0)
            for index, value in enumerate(scenario['values'])
        ]
        source = {'pcm': 'PCM', 'opus': 'Opus'}[scenario['source']]
        rows.append([str(scenario['calls']), source, *cells])
    return ''.join(f'| {" | ".join(row)} |\n' for row in rows)


def write_results(data):
    RESULTS.write_text(
        json.dumps(data, indent=2, ensure_ascii=False) + '\n', encoding='utf-8'
    )
    banner.save(data)
    readme = README.read_text(encoding='utf-8')
    updated, replaced = TABLE.subn(
        lambda found: found[1] + render_table(data) + found[2], readme
    )
    if not replaced:
        raise SystemExit('The benchmark markers are missing in README.md')
    README.write_text(updated, encoding='utf-8')


def parse_arguments(identifiers, rows):
    parser = argparse.ArgumentParser(
        description='Measure every engine and update the README and banner'
    )
    parser.add_argument('--source', help='audio file, needed the first time')
    parser.add_argument('--env', type=Path, default=DEFAULT_ENV)
    parser.add_argument(
        '--engines', nargs='+', choices=identifiers, default=identifiers
    )
    parser.add_argument('--rows', nargs='+', choices=rows, default=rows)
    parser.add_argument('--runs', type=int, default=3)
    parser.add_argument(
        '--resume', action='store_true', help='keep the runs already done'
    )
    parser.add_argument(
        '--quick',
        action='store_true',
        help='one call per engine, without saving the results',
    )
    return parser.parse_args()


def main():
    data = json.loads(RESULTS.read_text(encoding='utf-8'))
    args = parse_arguments(
        [engine['id'] for engine in data['engines']],
        [row_name(scenario) for scenario in data['scenarios']],
    )
    env = read_env(args.env)
    chats = env['TG_CHATS'].replace(',', ' ').split()
    scenarios = [s for s in data['scenarios'] if row_name(s) in args.rows]
    scenarios = scenarios[:1] if args.quick else scenarios
    needed = max(scenario['calls'] for scenario in scenarios)
    if len(chats) < needed:
        raise SystemExit(f'TG_CHATS needs at least {needed} chats')
    (CACHE / 'madeline').mkdir(parents=True, exist_ok=True)
    CACHE.chmod(0o700)
    lock = (CACHE / 'lock').open('w')
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        raise SystemExit('Another benchmark is running') from None
    prepare_source(args.source)
    tool = container_tool()
    process_env = {**os.environ, **env}
    build_images(tool, args.engines)
    if 'madeline' in args.engines:
        login_madeline(tool, process_env, chats[0])
    wanted = 1 if args.quick else args.runs
    cells = list_cells(args.engines, scenarios)
    seconds = wanted * sum(RUN_SECONDS + pause_after(c[1]) for c in cells)
    print(f'About {seconds // 60} minutes if no call fails', flush=True)
    if args.quick:
        measure_cells(tool, process_env, chats, cells, wanted, [])
        return
    runs = load_runs(cells, args.resume)
    measure_cells(tool, process_env, chats, cells, wanted, runs, RUNS)
    decoding = measure_decoding() if 'tgcalls' in args.engines else 0
    for scenario in scenarios:
        for index, engine in enumerate(data['engines']):
            identifier = engine['id']
            if identifier in args.engines and is_measured(
                runs, identifier, scenario
            ):
                scenario['values'][index] = cell_value(
                    runs, identifier, scenario, decoding
                )
    write_results(data)
    print(render_table(data))


if __name__ == '__main__':
    main()
