"""Сводная таблица и три графика из raw.csv. Нужен matplotlib."""
import csv
import math
import os
from pathlib import Path
import statistics
import sys

ROOT = Path(__file__).resolve().parent
if os.name == 'nt' and (ROOT / '.plot-deps').is_dir():
    sys.path.insert(0, str(ROOT / '.plot-deps'))
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

RESULTS = ROOT / 'results'
PLOTS = ROOT / 'plots'
PLOTS.mkdir(parents=True, exist_ok=True)
with (RESULTS / 'raw.csv').open(encoding='utf-8', newline='') as source:
    rows = [row for row in csv.DictReader(source) if row['phase'] == 'measure']
groups = {}
for row in rows:
    key = (int(row['n']), row['mode'], int(row['threads']))
    groups.setdefault(key, []).append(row)
summary = []
for (n, mode, p), group in sorted(groups.items()):
    times = [float(row['seconds']) for row in group]
    reference = statistics.median(float(row['seconds']) for row in groups[(n, 'seq', 1)])
    median = statistics.median(times)
    summary.append({
        'n': n, 'mode': mode, 'threads': p, 'repeats': len(times),
        'median_seconds': median, 'min_seconds': min(times), 'max_seconds': max(times),
        'speedup': reference / median, 'efficiency': reference / median / p,
        'hits': group[0]['hits'], 'pi': group[0]['pi'], 'abs_error': group[0]['abs_error']
    })
with (RESULTS / 'summary.csv').open('w', encoding='utf-8', newline='') as output:
    writer = csv.DictWriter(output, fieldnames=list(summary[0]))
    writer.writeheader()
    writer.writerows(summary)

sizes = sorted({r['n'] for r in summary})
threads = sorted({r['threads'] for r in summary if r['mode'] == 'par'})
plt.rcParams.update({'font.size': 11, 'axes.spines.top': False, 'axes.spines.right': False})


def draw(ax, metric):
    for n in sizes:
        selected = sorted((r for r in summary if r['n'] == n and r['mode'] == 'par'),
                          key=lambda r: r['threads'])
        x = [r['threads'] for r in selected]
        label = f'N = 10^{round(math.log10(n))}' if n == 10 ** round(math.log10(n)) else f'N = {n}'
        if metric == 'time':
            y = [r['median_seconds'] for r in selected]
            error = [[r['median_seconds'] - r['min_seconds'] for r in selected],
                     [r['max_seconds'] - r['median_seconds'] for r in selected]]
            line = ax.errorbar(x, y, yerr=error, marker='o', capsize=3, label=label)
            sequential = next(r['median_seconds'] for r in summary if r['n'] == n and r['mode'] == 'seq')
            ax.axhline(sequential, color=line[0].get_color(), ls=':', alpha=0.65)
        else:
            ax.plot(x, [r[metric] for r in selected], marker='o', label=label)
    ax.set_xlabel('Число потоков p')
    ax.set_xticks(threads)
    ax.grid(alpha=0.25)
    if metric == 'time':
        ax.set_yscale('log')
        ax.set_ylabel('Время, с (логарифмическая шкала)')
        ax.set_title('Время: медиана и диапазон повторов\nПунктир: последовательное время')
    elif metric == 'speedup':
        ax.plot(threads, threads, color='gray', ls='--', label='Идеальное S = p')
        ax.set_ylabel('Ускорение S = T_seq / T_p')
        ax.set_title('Ускорение относительно seq')
        ax.set_ylim(bottom=0)
    else:
        ax.axhline(1, color='gray', ls='--', label='Идеальное E = 1')
        ax.set_ylabel('Эффективность E = S / p')
        ax.set_title('Эффективность')
        ax.set_ylim(bottom=0)
    ax.legend(fontsize=9)


for metric in ('time', 'speedup', 'efficiency'):
    fig, ax = plt.subplots(figsize=(8, 5.5), layout='constrained')
    draw(ax, metric)
    fig.savefig(PLOTS / f'{metric}.png', dpi=180)
    fig.savefig(PLOTS / f'{metric}.svg')
    plt.close(fig)
fig, axes = plt.subplots(1, 3, figsize=(17, 5), layout='constrained')
for ax, metric in zip(axes, ('time', 'speedup', 'efficiency')):
    draw(ax, metric)
fig.savefig(PLOTS / 'overview.png', dpi=150)
plt.close(fig)
print('Saved:', RESULTS / 'summary.csv')
print('Saved:', PLOTS)
