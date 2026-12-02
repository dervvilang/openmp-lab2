"""Серия измерений задачи 3. Сохраняет исходные повторы и сводку."""

import argparse
import csv
import json
import os
from pathlib import Path
from random import Random
from statistics import median
import subprocess

ROOT = Path(__file__).resolve().parent
parser = argparse.ArgumentParser()
parser.add_argument('output', type=Path, nargs='?', default=ROOT / 'results_repeat',
                    help='new directory for the CSV files (default: results_repeat)')
output = parser.parse_args().output
output.mkdir(parents=True, exist_ok=False)

sizes = (66, 130, 258)
threads = (1, 2, 4, 6, 8, 12)
repeats = 5
eps = '0.00001'
max_steps = '100000'
env = dict(os.environ, OMP_THREAD_LIMIT='12', OMP_DYNAMIC='FALSE',
           OMP_PLACES='cores', OMP_PROC_BIND='spread')
metadata = {
    'compiler': subprocess.check_output(['g++', '--version'], text=True).splitlines()[0],
    'flags': '-O3 -std=c++17 -Wall -Wextra -Wpedantic -fopenmp',
    'system': subprocess.check_output(['uname', '-sr'], text=True).strip(),
    'cpu': next(line.split(':', 1)[1].strip() for line in Path('/proc/cpuinfo').read_text().splitlines()
                if line.startswith('model name')),
    'logical_cpus': os.cpu_count(), 'eps': eps, 'c': 0, 'case': 'source', 'max_steps': max_steps,
    'repeats': repeats, 'warmups': 1, 'ordering_seed': 3,
    'openmp': {key: env[key] for key in ('OMP_DYNAMIC', 'OMP_PLACES', 'OMP_PROC_BIND', 'OMP_THREAD_LIMIT')},
}
(output / 'environment.json').write_text(json.dumps(metadata, indent=2) + '\n', encoding='utf-8')

rng = Random(3)
measurements = {}
with (output / 'raw.csv').open('w', newline='', encoding='utf-8') as stream:
    writer = None
    for n in sizes:
        configurations = [('seq', 1, 0)] + [('par', p, 16) for p in threads]
        if n == 258:
            configurations += [('par', p, b) for p in (4, 12) for b in (8, 32, 64)]
        reference = None
        for repeat in range(repeats + 1):
            batch = configurations.copy()
            rng.shuffle(batch)
            for mode, p, block in batch:
                command = [ROOT / 'build/plate', mode, str(n), '0', eps, max_steps, 'source']
                if mode == 'par':
                    command.extend([str(p), str(block)])
                result = subprocess.check_output(command, env=env, text=True, timeout=300)
                row, = csv.DictReader(result.splitlines())
                if int(row['threads']) != p:
                    raise RuntimeError(f'Asked for {p} threads, got {row["threads"]}')
                signature = (row['steps'], row['max_change'], row['max_error'])
                if reference is None:
                    reference = signature
                if signature != reference:
                    raise RuntimeError(f'Different numerical result for N={n}, {mode}, p={p}, block={block}')
                record = {'phase': 'warmup' if repeat == 0 else 'measure', 'repeat': repeat, **row}
                if writer is None:
                    writer = csv.DictWriter(stream, fieldnames=list(record))
                    writer.writeheader()
                writer.writerow(record)
                stream.flush()
                if repeat > 0:
                    measurements.setdefault((n, mode, p, block), []).append(row)
        print(f'N={n}: completed', flush=True)

with (output / 'summary.csv').open('w', newline='', encoding='utf-8') as stream:
    fields = ['n', 'mode', 'threads', 'block_size', 'waves', 'steps', 'max_error', 'repeats',
              'median_seconds', 'min_seconds', 'max_seconds', 'speedup', 'efficiency']
    writer = csv.DictWriter(stream, fieldnames=fields)
    writer.writeheader()
    for (n, mode, p, block), rows in sorted(measurements.items()):
        times = [float(r['seconds']) for r in rows]
        reference = median(float(r['seconds']) for r in measurements[n, 'seq', 1, 0])
        speedup = reference / median(times)
        writer.writerow(dict(n=n, mode=mode, threads=p, block_size=block, waves=rows[0]['waves'],
                             steps=rows[0]['steps'], max_error=rows[0]['max_error'], repeats=len(rows),
                             median_seconds=median(times), min_seconds=min(times), max_seconds=max(times),
                             speedup=speedup, efficiency=speedup / p))
