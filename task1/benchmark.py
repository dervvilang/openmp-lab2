"""Измерения в Ubuntu: python3 task1/benchmark.py. Все повторы сохраняются."""
import argparse
import csv
from datetime import datetime, timezone
import hashlib
import io
import json
import os
from pathlib import Path
import platform
import random
import shutil
import subprocess

ROOT = Path(__file__).resolve().parent
parser = argparse.ArgumentParser()
parser.add_argument('--sizes', type=int, nargs='+', default=[100_000, 1_000_000, 10_000_000, 100_000_000])
parser.add_argument('--threads', type=int, nargs='+', default=[1, 2, 4, 6, 8, 12])
parser.add_argument('--repeats', type=int, default=5)
parser.add_argument('--seed', type=int, default=42)
args = parser.parse_args()
if args.repeats < 2 or any(n <= 0 for n in args.sizes) or any(p <= 0 for p in args.threads):
    parser.error('Use repeats >= 2, positive sizes and thread counts')
env = {**os.environ, 'OMP_DYNAMIC': 'FALSE', 'OMP_PLACES': 'cores', 'OMP_PROC_BIND': 'close'}
binary = ROOT / 'build/pi'
result_dir = ROOT / 'results'
result_dir.mkdir(parents=True, exist_ok=True)
# Сохраняем предыдущую серию, прежде чем записывать новую.
if (result_dir / 'raw.csv').exists():
    archive = result_dir / 'history' / datetime.now(timezone.utc).strftime('%Y%m%d_%H%M%S_%f')
    archive.mkdir(parents=True)
    for name in ('raw.csv', 'environment.json', 'summary.csv'):
        if (result_dir / name).exists():
            shutil.copy2(result_dir / name, archive / name)
metadata = {
    'started_utc': datetime.now(timezone.utc).isoformat(),
    'platform': platform.platform(), 'python': platform.python_version(),
    'compiler': subprocess.check_output(['g++', '--version'], text=True).splitlines()[0],
    'cpu': next(line.split(':', 1)[1].strip() for line in Path('/proc/cpuinfo').read_text().splitlines()
                if line.startswith('model name')),
    'visible_logical_cpus': os.cpu_count(),
    'omp_environment': {k: v for k, v in env.items() if k.startswith('OMP_')},
    'settings': vars(args), 'flags': '-O3 -std=c++17 -Wall -Wextra -Wpedantic -fopenmp',
    'binary_sha256': hashlib.sha256(binary.read_bytes()).hexdigest(),
    'source_sha256': hashlib.sha256((ROOT / 'pi.cpp').read_bytes()).hexdigest(),
    'timing': 'Internal wall time: RNG setup + samples + hit count; par includes team entry/exit and reduction.',
    'warmup': 'One separate process per configuration; included in raw.csv, excluded from medians.',
    'ordering': 'Configurations shuffled within each repeat with a fixed ordering seed 2026.'
}
meta_path = result_dir / 'environment.json'
meta_path.write_text(json.dumps(metadata, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
configurations = [('seq', 1)] + [('par', p) for p in args.threads]
order = random.Random(2026)
expected_hits = {}
with (result_dir / 'raw.csv').open('w', newline='', encoding='utf-8') as output:
    writer = None
    for n in args.sizes:
        for repeat in range(args.repeats + 1):
            batch = configurations.copy()
            order.shuffle(batch)
            for mode, p in batch:
                command = [str(binary), mode, str(n), str(args.seed)]
                if mode == 'par':
                    command.append(str(p))
                text = subprocess.check_output(command, env=env, text=True, timeout=300)
                row = next(csv.DictReader(io.StringIO(text)))
                if int(row['threads']) != p:
                    raise RuntimeError(f'Asked for {p} threads, got {row["threads"]}')
                key = (n, mode, p)
                if key in expected_hits and expected_hits[key] != row['hits']:
                    raise RuntimeError(f'Reproducibility failed: {key}')
                expected_hits[key] = row['hits']
                record = {'phase': 'warmup' if repeat == 0 else 'measure', 'repeat': repeat, **row}
                if writer is None:
                    writer = csv.DictWriter(output, fieldnames=list(record))
                    writer.writeheader()
                writer.writerow(record)
                output.flush()
        print(f'N={n}: completed', flush=True)
metadata['finished_utc'] = datetime.now(timezone.utc).isoformat()
meta_path.write_text(json.dumps(metadata, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
print('Saved:', result_dir / 'raw.csv', flush=True)
