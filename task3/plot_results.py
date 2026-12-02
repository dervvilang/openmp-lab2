"""Графики производительности из сводки задачи 3. Нужен matplotlib."""

import argparse
import csv
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent
if sys.platform == 'win32' and (ROOT / '.plot-deps').is_dir():
    sys.path.insert(0, str(ROOT / '.plot-deps'))
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

parser = argparse.ArgumentParser()
parser.add_argument('summary', type=Path, nargs='?', default=ROOT / 'results/summary.csv')
parser.add_argument('output', type=Path, nargs='?', default=ROOT / 'plots')
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)

with args.summary.open(newline='', encoding='utf-8') as stream:
    rows = list(csv.DictReader(stream))
sizes = sorted({int(row['n']) for row in rows})
selected = [row for row in rows if row['block_size'] == '16']
threads = sorted({int(row['threads']) for row in selected})

fig, axes = plt.subplots(1, 3, figsize=(15, 4.5), layout='constrained')
for n in sizes:
    series = sorted((row for row in selected if int(row['n']) == n),
                    key=lambda row: int(row['threads']))
    x = [int(row['threads']) for row in series]
    times = [float(row['median_seconds']) for row in series]
    below = [t - float(row['min_seconds']) for t, row in zip(times, series)]
    above = [float(row['max_seconds']) - t for t, row in zip(times, series)]
    label = f'{n} × {n}'
    line = axes[0].errorbar(x, times, yerr=[below, above], marker='o', capsize=3, label=label)
    seq_time = next(float(row['median_seconds']) for row in rows
                    if int(row['n']) == n and row['mode'] == 'seq')
    color = line[0].get_color()
    axes[0].axhline(seq_time, color=color, linestyle=':', alpha=0.65)
    axes[1].plot(x, [float(row['speedup']) for row in series], 'o-', color=color, label=label)
    axes[2].plot(x, [float(row['efficiency']) for row in series], 'o-', color=color, label=label)

axes[0].set_yscale('log')
axes[0].set_title('Время и разброс повторов')
axes[0].set_ylabel('Секунды (лог. шкала)')
axes[1].axhline(1, color='gray', linestyle=':', label='Без ускорения')
axes[1].set_title('Ускорение')
axes[1].set_ylabel('Tпосл / Tпар')
axes[2].axhline(1, color='gray', linestyle=':', label='Идеальная эффективность')
axes[2].set_title('Эффективность')
axes[2].set_ylabel('Ускорение / число потоков')
for ax in axes:
    ax.set_xticks(threads)
    ax.set_xlabel('Число потоков')
    ax.grid(alpha=0.25)
    ax.legend(fontsize=9)
fig.suptitle('Гаусс–Зейдель, блок 16 × 16. Пунктир показывает последовательное время.')
fig.savefig(args.output / 'overview.png', dpi=150)
fig.savefig(args.output / 'overview.svg')
plt.close(fig)

fig, ax = plt.subplots(figsize=(6.6, 4.4), layout='constrained')
for p in (4, 12):
    series = sorted((row for row in rows if int(row['n']) == max(sizes) and int(row['threads']) == p),
                    key=lambda row: int(row['block_size']))
    x = [int(row['block_size']) for row in series]
    times = [float(row['median_seconds']) for row in series]
    below = [t - float(row['min_seconds']) for t, row in zip(times, series)]
    above = [float(row['max_seconds']) - t for t, row in zip(times, series)]
    label = '4 потока' if p == 4 else '12 потоков'
    ax.errorbar(x, times, yerr=[below, above], marker='o', capsize=3, label=label)
ax.set_xticks(x)
ax.set_xlabel('Сторона блока, узлы')
ax.set_ylabel('Время, с')
ax.set_title(f'Размер блока и время на сетке {max(sizes)} × {max(sizes)}')
ax.grid(alpha=0.25)
ax.legend()
fig.savefig(args.output / 'block_size.png', dpi=150)
fig.savefig(args.output / 'block_size.svg')
plt.close(fig)
