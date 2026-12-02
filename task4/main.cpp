#include <iostream>
#include <iomanip>
#include <cmath>
#include <vector>
#include <cstdint>
#include <algorithm>
#include <chrono>
#include <omp.h>
using namespace std;

// параметры европейского call-опциона
double S0 = 100, K = 100, r = 0.05, sigma = 0.2, T = 1;
const double PI = acos(-1.0);

// функция стандартного нормального распределения
double F(double x) {
    return 0.5 * erfc(-x / sqrt(2.0));
}

// аналитическая цена по формуле (9)
double blackScholes() {
    double d1 = (log(S0/K) + (r + sigma*sigma/2)*T)/(sigma*sqrt(T));
    double d2 = d1 - sigma*sqrt(T);
    return S0*F(d1) - K*exp(-r*T)*F(d2);
}

// генератор mcg59: модуль 2^59, множитель 13^13
double mcg59(uint64_t& x) {
    x = (302875106592253ULL * x) & ((1ULL << 59) - 1);
    return x / double(1ULL << 59);
}

struct Pair { double u, v; };

// последовательность соболя в двух измерениях
// числа направлений для второго измерения строим рекуррентно
vector<Pair> generate(int n, bool quasi, uint64_t seed) {
    vector<Pair> points(n);
    uint32_t v1[32], v2[32];
    v2[0] = 1U << 31;
    for (int j = 0; j < 32; ++j) {
        v1[j] = 1U << (31-j);
        if (j > 0) v2[j] = v2[j-1] ^ (v2[j-1] >> 1);
    }
    uint32_t x = 0, y = 0;
    for (int i = 0; i < n; ++i) {
        if (quasi) {
            // выбираем направление по младшему нулевому биту индекса
            unsigned int k = i;
            int j = 0;
            while (k & 1U) { ++j; k >>= 1; }
            x ^= v1[j];
            y ^= v2[j];
            points[i] = {x / 4294967296.0, y / 4294967296.0};
        } else {
            points[i] = {mcg59(seed), mcg59(seed)};
        }
    }
    return points;
}

// цена по формуле (11), генерация выполняется последовательно
double monteCarlo(int n, int p, bool quasi, uint64_t seed) {
    auto points = generate(n, quasi, seed);
    double sum = 0;
    double a = (r - sigma*sigma/2)*T;
    double b = sigma*sqrt(T);

    // каждый поток считает свою часть суммы выплат
    #pragma omp parallel for num_threads(p) reduction(+:sum) schedule(static)
    for (int i = 0; i < n; ++i) {
        // преобразование бокса - мюллера: получаем N(0,1)
        double u = max(points[i].u, 1e-16);
        double z = sqrt(-2*log(u))*cos(2*PI*points[i].v);
        double ST = S0*exp(a + b*z);
        sum += max(ST-K, 0.0);
    }
    // средняя выплата с учетом дисконтирования
    return exp(-r*T)*sum/n;
}

int main(int argc, char* argv[]) {
    // при желании можно передать свои параметры через командную строку
    if (argc != 1 && argc != 6) {
        cerr << "Usage: main.exe [S0 K r sigma T]\n";
        return 1;
    }
    if (argc == 6) {
        try {
            S0 = stod(argv[1]); K = stod(argv[2]); r = stod(argv[3]);
            sigma = stod(argv[4]); T = stod(argv[5]);
        } catch (...) { cerr << "Invalid parameters\n"; return 1; }
    }
    if (!(S0 > 0 && K > 0 && sigma > 0 && T > 0) ||
        !isfinite(S0) || !isfinite(K) || !isfinite(r) || !isfinite(sigma) || !isfinite(T)) {
        cerr << "Invalid parameters\n"; return 1;
    }
    omp_set_dynamic(0);
    double exact = blackScholes();
    cout << fixed << setprecision(9);
    cout << "Black-Scholes: " << exact << '\n';
    cout << "method N p price error time_s speedup efficiency\n";

    for (int method = 0; method < 2; ++method) {
        for (int n : {1024, 4096, 16384, 65536, 262144, 1048576}) {
            double t1 = 0;
            for (int p : {1, 2, 4, 8}) {
                if (p > omp_get_num_procs()) continue;
                double time = 0, price = 0, error = 0;
                // три замера, одинаковые исходные числа для всех p
                for (int k = 0; k < 3; ++k) {
                    auto start = chrono::steady_clock::now();
                    double c = monteCarlo(n, p, method == 1, 12345 + 2000002ULL*k);
                    auto finish = chrono::steady_clock::now();
                    time += chrono::duration<double>(finish-start).count();
                    price += c;
                    error += abs(c-exact);
                }
                time /= 3; price /= 3; error /= 3;
                if (p == 1) t1 = time;
                double s = t1/time;
                cout << (method == 0 ? "MCG59" : "Sobol") << ' '
                     << n << ' ' << p << ' ' << price << ' ' << error << ' '
                     << time << ' ' << s << ' ' << s/p << '\n';
            }
        }
    }
}
