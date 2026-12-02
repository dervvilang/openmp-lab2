"""Проверки программы plate. Запускать в Ubuntu после сборки."""

import csv
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

PLATE = Path(__file__).resolve().parent / 'build/plate'


def run(directory, mode, n, c, eps, limit, case, *parallel_args, expected_code=0):
    grid_file = directory / 'grid.csv'
    args = [mode, n, c, eps, limit, case, *parallel_args, grid_file]
    result = subprocess.run([PLATE, *map(str, args)], capture_output=True,
                            text=True, timeout=30)
    assert result.returncode == expected_code, (args, result.stderr)
    row, = csv.DictReader(result.stdout.splitlines())
    with grid_file.open(newline='') as stream:
        grid = [[float(value) for value in line] for line in csv.reader(stream)]
    assert len(grid) == n and all(len(line) == n for line in grid)
    assert all(grid[i][0] == grid[i][-1] == grid[0][i] == grid[-1][i] == c for i in range(n))
    assert int(row['converged']) == (expected_code == 0)
    assert int(row['steps']) <= limit
    return row, grid


with TemporaryDirectory() as name:
    directory = Path(name)
    expected = [[20, 20, 20, 20], [20, 10, 12.5, 20],
                [20, 12.5, 16.25, 20], [20, 20, 20, 20]]
    for mode, args in [('seq', ()), ('par', (4, 1))]:
        row, grid = run(directory, mode, 4, 20, 0.001, 1, 'zero', *args, expected_code=2)
        assert grid == expected and float(row['max_change']) == 16.25
    print('PASS: exactly the expected first sweep and unchanged boundaries')

    row, grid = run(directory, 'seq', 9, 20, 1e-11, 10000, 'zero')
    assert max(abs(value - 20) for line in grid for value in line) < 1e-9
    print('PASS: zero source converges to the constant boundary temperature')

    n, c = 19, -3
    seq, reference = run(directory, 'seq', n, c, 1e-11, 10000, 'source')
    for i, line in enumerate(reference):
        y = i / (n - 1)
        for j, value in enumerate(line):
            x = j / (n - 1)
            exact = c + 16 * x * (1 - x) * y * (1 - y)
            assert abs(value - exact) < 1e-9

    for threads, block_size, waves in [(1, 4, 9), (4, 4, 9), (4, 17, 1), (12, 2, 17)]:
        par, grid = run(directory, 'par', n, c, 1e-11, 10000, 'source', threads, block_size)
        assert grid == reference
        assert int(par['threads']) == threads and int(par['waves']) == waves
        assert par['steps'] == seq['steps'] and par['max_change'] == seq['max_change']
    print('PASS: analytic solution, partial blocks, single block and identical seq/par grids')

for args in [('seq', '2', '20', '0.001', '100', 'zero'),
             ('seq', '10', '20', 'nan', '100', 'zero'),
             ('par', '10', '20', '0.001', '100', 'source', '4', '9')]:
    result = subprocess.run([PLATE, *args], capture_output=True, timeout=5)
    assert result.returncode == 1
print('PASS: invalid arguments are rejected')
