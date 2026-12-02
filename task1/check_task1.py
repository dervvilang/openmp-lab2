"""Проверка задачи 1 от запуска программы до разбора её результата. Только Python 3."""
import csv
import io
import math
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent
BINARY = ROOT / 'build/pi'
ENV = {**os.environ, 'OMP_DYNAMIC': 'FALSE', 'OMP_THREAD_LIMIT': '12',
       'OMP_PLACES': 'cores', 'OMP_PROC_BIND': 'close'}


def run(mode, n, seed=42, threads=1, env=ENV):
    args = [str(BINARY), mode, str(n), str(seed)]
    if mode == 'par':
        args.append(str(threads))
    completed = subprocess.run(args, env=env, text=True, capture_output=True,
                               check=True, timeout=30)
    rows = list(csv.DictReader(io.StringIO(completed.stdout)))
    assert len(rows) == 1
    row = rows[0]
    hits = int(row['hits'])
    assert int(row['n']) == n and int(row['seed']) == seed
    assert row['mode'] == mode
    assert int(row['requested_threads']) == threads
    assert 0 <= hits <= n
    assert float(row['pi']) == 4.0 * hits / n
    assert math.isclose(float(row['abs_error']), abs(float(row['pi']) - math.pi), abs_tol=1e-14)
    assert math.isfinite(float(row['seconds'])) and float(row['seconds']) > 0
    return row


# Геометрия проверяется на заданных точках, без участия генератора.
with tempfile.TemporaryDirectory() as directory:
    test = Path(directory) / 'geometry.cpp'
    test.write_text('''#define main pi_cli_main
#include "pi.cpp"
#undef main
#include <cassert>
int main() {
    assert(inside_circle(0, 0));
    assert(inside_circle(0.5, -0.5));
    assert(inside_circle(1, 0));
    assert(inside_circle(0, -1));
    assert(!inside_circle(0.9, 0.9));
    assert(!inside_circle(-1, -1));
}
''', encoding='utf-8')
    executable = Path(directory) / 'geometry'
    subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Wpedantic', '-fopenmp',
                    '-I', str(ROOT), str(test), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
print('PASS: six known geometric cases')

assert int(run('seq', 1_000_000)['hits']) == 785437
for n in (1, 2, 17, 100_003):
    sequential = run('seq', n)
    assert run('par', n, threads=1)['hits'] == sequential['hits']
    for p in (2, 3, 4, 6, 8, 12):
        first = run('par', n, threads=p)
        assert int(first['threads']) == p
        assert run('par', n, threads=p)['hits'] == first['hits']
print('PASS: sequential/par(1); small N; remainder; more threads than points; repeatability')

# При N, кратном p, каждый поток static получает одинаковое число точек.
# Последовательно воспроизводим каждый личный генератор и суммируем счётчики.
for p in (2, 3, 4, 6, 8, 12):
    expected = sum(int(run('seq', 1000, 42 + t)['hits']) for t in range(p))
    assert int(run('par', 1000 * p, threads=p)['hits']) == expected
print('PASS: parallel count equals independently run per-thread counts')

limited = run('par', 1000, threads=4, env={**ENV, 'OMP_THREAD_LIMIT': '2'})
assert int(limited['threads']) == 2
print('PASS: actual team size is reported when the runtime limits it')

sigma = 4 * math.sqrt((math.pi / 4) * (1 - math.pi / 4) / 1_000_000)
for seed in (0, 42, 2026):
    for mode, p in (('seq', 1), ('par', 4), ('par', 12)):
        row = run(mode, 1_000_000, seed, p)
        assert abs(float(row['pi']) - math.pi) < 6 * sigma
print('PASS: statistical sanity for three seeds (not proof of RNG quality)')

invalid = [[], ['bad', '10', '42'], ['seq'], ['seq', '0', '42'],
           ['seq', '-1', '42'], ['seq', '1.5', '42'], ['seq', '12x', '42'],
           ['seq', '18446744073709551616', '42'], ['seq', '1', '-1'],
           ['seq', '1', '42', '2'], ['par', '10', '42'],
           ['par', '10', '42', '0'], ['par', '10', '42', '-1'],
           ['par', '10', '42', '2147483648']]
for args in invalid:
    completed = subprocess.run([str(BINARY), *args], capture_output=True, timeout=10)
    assert completed.returncode != 0 and completed.stderr
print('PASS: fourteen invalid command lines')
print('ALL TASK 1 CHECKS PASSED')
