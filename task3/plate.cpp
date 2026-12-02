#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <omp.h>

using namespace std;

// задаёт прямоугольник в общей сетке
struct Block {
    int row_begin, row_end;
    int col_begin, col_end;
};

struct Result {
    int steps = 0;
    double max_change = 0.0;
    int threads = 1;
};

// u обновляем на месте, h2f только читаем
double update_block(vector<double>& u, const vector<double>& h2f, int n, Block block) {
    double max_change = 0.0;
    for (int row = block.row_begin; row < block.row_end; ++row) {       // сверху вниз
        for (int col = block.col_begin; col < block.col_end; ++col) {   // слева направо
            int i = row * n + col;      // пропуск row целых строк и col эл-тов
            double old_value = u[i];
            // сверху и слева уже новые значения, снизу и справа ещё старые
            u[i] = (u[i - n] + u[i + n] + u[i - 1] + u[i + 1] - h2f[i]) / 4.0;
            
            max_change = max(max_change, abs(u[i] - old_value));
        }
    }
    return max_change;  // по всем узлам этого блока
}

// список волн строим один раз, waves[w] хранит блоки волны w
vector<vector<Block>> make_waves(int n, int block_size) {
    int blocks_per_side = (n - 3) / block_size + 1;
    // для b блоков по стороне сумма их индексов меняется от 0 до 2(b−1)
    vector<vector<Block>> waves(2 * blocks_per_side - 1);

    for (int block_row = 0; block_row < blocks_per_side; ++block_row) {
        for (int block_col = 0; block_col < blocks_per_side; ++block_col) {
            int row = 1 + block_row * block_size;
            int col = 1 + block_col * block_size;
            Block block{row, min(row + block_size, n - 1),
                        col, min(col + block_size, n - 1)};
            // номер волны задаёт сумма номера строки и столбца блока
            waves[block_row + block_col].push_back(block);
        }
    }
    return waves;
}

Result solve_sequential(vector<double>& u, const vector<double>& h2f,
                        int n, double eps, int max_steps) {
    Result result;
    Block interior{1, n - 1, 1, n - 1};
    while (result.steps < max_steps) {
        result.max_change = update_block(u, h2f, n, interior);
        ++result.steps;
        if (result.max_change < eps) {    // самое большое изменение меньше порога
            break;
        }
    }
    return result;
}

Result solve_parallel(vector<double>& u, const vector<double>& h2f,
                      int n, double eps, int max_steps, int threads,
                      const vector<vector<Block>>& waves) {
    Result result;
    double max_change = 0.0;
    bool finished = false;

    // одна команда потоков на все проходы, num_threads задаёт её размер
    // default(none) требует явно указать общие внешние переменные для потоков
    #pragma omp parallel num_threads(threads) default(none) \
        shared(u, h2f, n, eps, max_steps, waves, result, max_change, finished)
    {
        while (true) {
            for (const auto& wave : waves) {
                int count = static_cast<int>(wave.size());  // число блоков в текущей волне
                // omp for делит блоки волны между потоками, schedule(static) делает это заранее
                // reduction собирает личные максимумы потоков в общий максимум за проход
                #pragma omp for schedule(static) reduction(max:max_change)
                for (int i = 0; i < count; ++i) {
                    double block_change = update_block(u, h2f, n, wave[i]);
                    max_change = max(max_change, block_change);
                }  // в конце omp for все ждут завершения волны
            }

            #pragma omp single  // один поток проверяет условие остановки
            {
                ++result.steps;
                result.max_change = max_change;
                // останавливаемся по порогу или когда исчерпан предел проходов
                finished = max_change < eps || result.steps == max_steps;
                if (finished) {
                    result.threads = omp_get_num_threads();  // сколько потоков работало
                }
                max_change = 0.0;
            }
            // в конце single барьер, все потоки видят новое значение finished
            if (finished) {
                break;
            }
        }
    }
    return result;
}

// задаём температуру по краям и заранее считаем h²f для внутренних узлов
void prepare_grid(vector<double>& u, vector<double>& h2f, int n, double c, bool source) {
    double h = 1.0 / (n - 1);  // шаг сетки, между n узлами n минус 1 промежутков
    for (int row = 0; row < n; ++row) {
        for (int col = 0; col < n; ++col) {
            int i = row * n + col;
            if (row == 0 || col == 0 || row == n - 1 || col == n - 1) {
                u[i] = c;
            } else if (source) {
                double x = col * h;
                double y = row * h;
                // берём f для примера с известным точным решением
                double f = -32.0 * (x * (1.0 - x) + y * (1.0 - y));
                h2f[i] = h * h * f;
            }
        }
    }
}

// максимальная разница с точным решением по всей сетке
double max_error(const vector<double>& u, int n, double c, bool source) {
    double error = 0.0;
    for (int row = 0; row < n; ++row) {
        for (int col = 0; col < n; ++col) {
            double exact = c;
            bool interior = row > 0 && row < n - 1 && col > 0 && col < n - 1;
            if (source && interior) {
                double x = static_cast<double>(col) / (n - 1);
                double y = static_cast<double>(row) / (n - 1);
                exact += 16.0 * x * (1.0 - x) * y * (1.0 - y);
            }
            error = max(error, abs(u[row * n + col] - exact));
        }
    }
    return error;
}

// записываем итоговую сетку в csv
void save_grid(const vector<double>& u, int n, const string& path) {
    ofstream output(path);
    output << setprecision(17);
    for (int row = 0; row < n; ++row) {
        for (int col = 0; col < n; ++col) {
            if (col > 0) {
                output << ',';
            }
            output << u[row * n + col];
        }
        output << '\n';
    }
    output.close();
    if (!output) {
        throw runtime_error("Could not save grid: " + path);
    }
}

int read_int(const string& text, int low, int high) {
    size_t end;
    int value = stoi(text, &end);
    if (end != text.size() || value < low || value > high) {
        throw invalid_argument("Integer outside the allowed range: " + text);
    }
    return value;
}

double read_double(const string& text) {
    size_t end;
    double value = stod(text, &end);
    if (end != text.size() || !isfinite(value)) {
        throw invalid_argument("Expected a finite number: " + text);
    }
    return value;
}

int main(int argc, char* argv[]) {
    string mode;
    if (argc > 1) {
        mode = argv[1];
    }
    bool parallel = mode == "par";
    int required_args = 7;
    if (parallel) {
        required_args = 9;
    }
    // последним аргументом можно передать имя файла для сетки
    if ((mode != "seq" && mode != "par") || argc < required_args || argc > required_args + 1) {
        cerr << "Usage:\n  plate seq N c eps max_steps zero|source [grid.csv]\n"
             << "  plate par N c eps max_steps zero|source threads block_size [grid.csv]\n";
        return 1;
    }

    try {
        int n = read_int(argv[2], 3, 4096);
        double c = read_double(argv[3]);
        double eps = read_double(argv[4]);
        int max_steps = read_int(argv[5], 1, 10000000);
        string example = argv[6];
        if (eps <= 0.0 || abs(c) > 1e9 || (example != "zero" && example != "source")) {
            throw invalid_argument("Expected eps > 0, |c| <= 1e9 and case zero or source");
        }

        int threads = 1;
        int block_size = 0;
        vector<vector<Block>> waves;
        if (parallel) {
            threads = read_int(argv[7], 1, 256);
            block_size = read_int(argv[8], 1, n - 2);
            waves = make_waves(n, block_size);
            omp_set_dynamic(0);  // отключаем динамическое изменение числа потоков
        }

        vector<double> u(n * n, 0.0);
        vector<double> h2f(n * n, 0.0);
        bool source = example == "source";
        prepare_grid(u, h2f, n, c, source);

        Result result;
        double start = omp_get_wtime(); // замеряем только решение, без подготовки, проверки и записи
        if (parallel) {
            result = solve_parallel(u, h2f, n, eps, max_steps, threads, waves);
        } else {
            result = solve_sequential(u, h2f, n, eps, max_steps);
        }
        double seconds = omp_get_wtime() - start;

        if (argc > required_args) {
            save_grid(u, n, argv[required_args]);
        }
        bool converged = result.max_change < eps;
        // выводим результат и время в csv для скрипта замеров
        cout << "mode,n,c,eps,case,threads,block_size,waves,steps,converged,max_change,max_error,seconds\n"
             << setprecision(17) << mode << ',' << n << ',' << c << ',' << eps << ','
             << example << ',' << result.threads << ',' << block_size << ',' << waves.size()
             << ',' << result.steps << ',' << converged << ',' << result.max_change << ','
             << max_error(u, n, c, source) << ',' << seconds << '\n';
        if (!converged) {
            cerr << "Iteration limit reached before convergence\n";
            return 2;  // дошли до предела проходов, порог ещё не достигнут
        }
    } catch (const exception& error) {
        cerr << "Error: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
