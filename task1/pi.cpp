#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <omp.h>

using namespace std;

bool inside_circle(double x, double y) {
    return x * x + y * y <= 1.0;
}

uint64_t count_hits_sequential(uint64_t n, uint64_t seed) {
    mt19937_64 generator(seed);  // генератор с начальным значением seed
    // превращает значения генератора в координаты
    uniform_real_distribution<double> coordinate(-1.0, 1.0);
    uint64_t hits = 0;

    for (uint64_t i = 0; i < n; ++i) {
        const double x = coordinate(generator);
        const double y = coordinate(generator);
        if (inside_circle(x, y)) {
            ++hits;
        }
    }
    return hits;
}

// thread_count запрошенный размер команды
// int& связывает параметр с actual_threads в main функция может
// записать туда число потоков которые вошли в команду
uint64_t count_hits_parallel(uint64_t n, uint64_t seed, int thread_count, int& actual_threads) {
    uint64_t hits = 0;  // пока работает исходный поток 

    // parallel собирает одну команду на весь блок; num_threads запрашивает
    // её размер с учётом исходного потока, который тоже входит в команду
    // default(none) требует указать правила доступа к внешним переменным если openMP не определил их заранее
    // shared отмечает общие данные
    #pragma omp parallel num_threads(thread_count) default(none) \
        shared(n, seed, actual_threads) reduction(+:hits)
    {
        // каждый поток получает свой номер в команде 
        const int thread_id = omp_get_thread_num();

        // у каждого потока свои generator и coordinate
        mt19937_64 generator(seed + static_cast<uint64_t>(thread_id));
        uniform_real_distribution<double> coordinate(-1.0, 1.0);

        // только поток 0 записывает размер команды
        if (thread_id == 0) {
            actual_threads = omp_get_num_threads();
        }

        // omp for делит итерации между потоками
        // schedule(static) назначает части цикла заранее
        #pragma omp for schedule(static)
        for (uint64_t i = 0; i < n; ++i) {
            const double x = coordinate(generator);
            const double y = coordinate(generator);
            if (inside_circle(x, y)) {
                ++hits;
            }
        }
    }
    return hits;
}

uint64_t parse_uint64(const string& text) {
    if (text.empty()) {
        throw invalid_argument("Expected an unsigned 64-bit integer");
    }
    
    for (char symbol : text) {
        if (symbol < '0' || symbol > '9') {
            throw invalid_argument("Expected an unsigned 64-bit integer");
        }
    }
    
    return stoull(text);
}

int main(int argc, char* argv[]) {
    if (argc < 2 || (string(argv[1]) != "seq" && string(argv[1]) != "par")) {
        cerr << "Usage:\n  " << argv[0] << " seq <N> <seed>\n  "
                  << argv[0] << " par <N> <seed> <threads>\n";
        return 1;
    }

    try {
        const string mode = argv[1];
        const bool parallel = mode == "par";

        int expected_argc = 4;
        if (parallel) {
            expected_argc = 5;
        }

        // сверяем число аргументов до чтения остальных позиций argv
        if (argc != expected_argc) {
            throw invalid_argument("Wrong number of arguments");
        }
        
        const uint64_t n = parse_uint64(argv[2]);
        const uint64_t seed = parse_uint64(argv[3]);
        if (n == 0) {
            throw invalid_argument("N must be greater than zero");
        }

        int thread_count = 1;  // значение для режима seq
        if (parallel) {
            const uint64_t requested = parse_uint64(argv[4]);
            // число потоков должно быть положительным и помещаться в int
            if (requested == 0 || requested > numeric_limits<int>::max()) {
                throw invalid_argument("threads must be in [1, INT_MAX]");
            }
            thread_count = static_cast<int>(requested);
        }
        int actual_threads = 1;  // пототм в par поток 0 обновит реальный размер команды
        // откл динамическую корректировку числа потоков в OpenMP
        omp_set_dynamic(0);

        // время включает генераторы, генерацию точек и подсчёт
        // для par включает вход/выход из parallel, барьеры и reduction
        const double start = omp_get_wtime();
        
        const uint64_t hits = parallel
            ? count_hits_parallel(n, seed, thread_count, actual_threads)
            : count_hits_sequential(n, seed);
        const double seconds = omp_get_wtime() - start;  // Разность в секундах.

        const double pi = 4.0 * static_cast<double>(hits) / static_cast<double>(n);
        const double error = abs(pi - acos(-1.0));

        cout << "mode,n,seed,requested_threads,threads,hits,pi,abs_error,seconds\n"
                  << setprecision(17)
                  << (parallel ? "par" : "seq") << ',' << n << ',' << seed << ','
                  << thread_count << ',' << actual_threads << ',' << hits << ','
                  << pi << ',' << error << ',' << seconds << '\n';
    } catch (const exception& error) {
        cerr << "Error: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
