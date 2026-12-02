# Задача 1. Вычисление числа π методом Монте-Карло
Отчёт с графиками — task1-report.pdf. Исходный код — pi.cpp.

Команды выполняются из папки task1 в Ubuntu с g++ и Python 3.

## Сборка

```bash
mkdir -p build
g++ -O3 -std=c++17 -Wall -Wextra -Wpedantic -fopenmp pi.cpp -o build/pi
```

## Примеры запуска с миллионом точек и начальным значением генератора 42

```bash
./build/pi seq 1000000 42
./build/pi par 1000000 42 4
```

## Проверка корректности

```bash
python3 check_task1.py
```

## Повторение экспериментов

```bash
python3 benchmark.py
```

## Обработка данных и построение графиков (требуется matplotlib)

```bash
python3 -m pip install -r requirements-plots.txt
python3 plot_results.py
```

В results/raw.csv сохранены все запуски. Строки warmup относятся к прогреву, measure — к измерениям. Файл summary.csv содержит медианы и рассчитанные показатели. Условия исходной серии приведены в environment.json. Графики находятся в plots.
