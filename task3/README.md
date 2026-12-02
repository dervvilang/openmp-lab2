# Задача 3. Стационарная температура пластины

Отчёт с графиками находится в [task3-report.pdf](task3-report.pdf). Исходный код находится в [plate.cpp](plate.cpp).

Команды выполняются из папки `task3` в Ubuntu с g++ и Python 3.

## Сборка

```bash
mkdir -p build
g++ -O3 -std=c++17 -Wall -Wextra -Wpedantic -fopenmp plate.cpp -o build/plate
```

## Примеры запуска

```bash
./build/plate seq 19 20 0.00000001 10000 source
./build/plate par 19 20 0.00000001 10000 source 4 4
```

После режима идут размер сетки с краями, температура краёв, порог
изменения, предел проходов и пример (`zero` без источника или `source`
с источником). В режиме `par` дополнительно задаются число потоков и
сторона блока. Последним аргументом можно указать файл для сохранения
сетки, например `grid.csv`.

## Проверка корректности

```bash
python3 check_task3.py
```

## Повторение экспериментов

```bash
python3 benchmark.py
```

Новая серия сохраняется в `results_repeat/`. Для следующих запусков
укажи другую папку, например `python3 benchmark.py results_repeat_2`.
В `results/` лежат исходные замеры, сводка и параметры первой серии.

## Построение графиков

```bash
python3 -m pip install -r requirements-plots.txt
python3 plot_results.py
```

Эта команда строит графики исходной серии в `plots/`. Для новой серии
можно запустить `python3 plot_results.py results_repeat/summary.csv plots_repeat`.
