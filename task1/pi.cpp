#include <cmath>       // abs и acos: модуль и арккосинус.
#include <cstdint>     // uint64_t: 64-битное целое без знака.
#include <iomanip>     // setprecision: точность вывода дробных чисел.
#include <iostream>    // cout и cerr: вывод результата и сообщений об ошибках.
#include <limits>      // numeric_limits: например, максимальное значение int.
#include <random>      // Генератор случайных чисел и равномерное распределение.
#include <stdexcept>   // invalid_argument и exception: работа с ошибками.
#include <string>      // string и stoull: строки и преобразование текста в число.

#include <omp.h>       // Функции OpenMP: таймер, номер потока, размер команды.

using namespace std;  // Позволяет писать string, cout и другие имена без std::.

// Эту функцию вызывают оба способа подсчёта для каждой новой точки.
bool inside_circle(double x, double y) {
    // x² + y² — квадрат расстояния до центра (0, 0). Радиус равен 1.
    // Знак <= включает границу круга. Результат проверки — true или false.
    return x * x + y * y <= 1.0;
}

// Сюда main переходит при запуске в режиме seq.
uint64_t count_hits_sequential(uint64_t n, uint64_t seed) {
    mt19937_64 generator(seed);  // Один генератор с начальным значением seed.
    // Распределение превращает значения генератора в координаты из [-1, 1).
    uniform_real_distribution<double> coordinate(-1.0, 1.0);
    uint64_t hits = 0;  // Сначала ещё ни одна точка не проверена.

    // i принимает значения от 0 до n - 1, поэтому цикл обработает n точек.
    for (uint64_t i = 0; i < n; ++i) {
        const double x = coordinate(generator);  // Первая координата точки.
        const double y = coordinate(generator);  // Вторая координата той же точки.
        if (inside_circle(x, y)) {               // Переходим в inside_circle.
            ++hits;                              // При true прибавляем одно попадание.
        }
    }
    return hits;  // Возвращаемся в main с общим числом попаданий.
}

// Сюда main переходит в режиме par. thread_count — запрошенный размер команды.
// int& связывает параметр со счётчиком actual_threads в main: функция может
// записать туда число потоков, которые действительно вошли в команду.
uint64_t count_hits_parallel(uint64_t n, uint64_t seed,
                                 int thread_count, int& actual_threads) {
    uint64_t hits = 0;  // Пока работает исходный поток. Здесь будет общий итог.

    // Схема parallel + for + reduction опирается на семинар 6, страницы 1-6.
    // parallel собирает одну команду на весь блок. num_threads запрашивает
    // её размер с учётом исходного потока, который тоже входит в команду.
    // default(none) требует указать правила доступа к внешним переменным,
    // если OpenMP не определил их заранее. shared отмечает общие данные.
    // reduction(+:hits) даёт каждому личный счётчик с начальным нулём
    // и складывает частные счётчики в исходный hits при завершении области.
    // Обратная косая черта продолжает директиву на следующей строке.
    #pragma omp parallel num_threads(thread_count) default(none) \
        shared(n, seed, actual_threads) reduction(+:hits)
    {
        // В блок входит каждый участник. При трёх потоках номера будут 0, 1 и 2.
        const int thread_id = omp_get_thread_num();

        // У каждого потока свои generator и coordinate. Номер потока
        // переводим в тип seed и прибавляем: при seed = 42 получим 42, 43, 44.
        // При изменении числа потоков набор случайных точек может измениться.
        mt19937_64 generator(seed + static_cast<uint64_t>(thread_id));
        uniform_real_distribution<double> coordinate(-1.0, 1.0);

        // Только поток 0 записывает размер команды. Остальные пропускают if
        // и идут дальше без общего ожидания. Читаем результат после области.
        if (thread_id == 0) {
            actual_threads = omp_get_num_threads();
        }

        // omp for делит итерации между уже собранными потоками.
        // schedule(static) назначает части цикла заранее. В примере n = 12
        // на трёх потоках в нашей среде каждый обработает по четыре точки.
        #pragma omp for schedule(static)
        for (uint64_t i = 0; i < n; ++i) {
            // i — номер итерации. Координаты даёт личный генератор потока.
            const double x = coordinate(generator);
            const double y = coordinate(generator);
            if (inside_circle(x, y)) {
                ++hits;  // Увеличиваем личный счётчик. Ожидания на точке нет.
            }
        }
        // В конце omp for есть неявный барьер: потоки ждут завершения цикла.
    }
    // После выхода из parallel общий hits готов. Если частные счётчики
    // были 3, 4 и 2, то итог равен 9. Дальше работает исходный поток.
    return hits;  // Возвращаемся в main с итогом.
}

// main вызывает эту функцию для N, seed и запрошенного числа потоков.
// const string& даёт доступ к строке для чтения, без изменения её символов.
uint64_t parse_uint64(const string& text) {
    if (text.empty()) {  // Пустая строка не содержит числа.
        // throw прерывает работу функции и передаёт ошибку в catch в main.
        throw invalid_argument("Expected an unsigned 64-bit integer");
    }
    // Берём каждый символ по очереди. В "12" это сначала '1', затем '2'.
    for (char symbol : text) {
        // Символ за пределами '0'…'9' отклоняем. Например, 'x' в "12x".
        if (symbol < '0' || symbol > '9') {
            throw invalid_argument("Expected an unsigned 64-bit integer");
        }
    }
    // stoull превращает текст "12" в число 12. Слишком большое число
    // приводит к исключению, которое обработает catch в main.
    return stoull(text);
}

// ВЫПОЛНЕНИЕ НАЧИНАЕТСЯ ЗДЕСЬ.
// Для ./build/pi par 12 42 3 получаем argc = 5. В argv лежит текст:
// argv[0] — имя программы, argv[1] — "par", дальше "12", "42" и "3".
int main(int argc, char* argv[]) {
    // Если argc < 2, правая часть || пропускается и argv[1] не читается.
    // Если режим есть, && проверяет, что он отличается и от seq, и от par.
    if (argc < 2 || (string(argv[1]) != "seq" && string(argv[1]) != "par")) {
        // cerr печатает подсказку в поток ошибок. \n переносит строку,
        // а argv[0] подставляет имя запущенной программы.
        cerr << "Usage:\n  " << argv[0] << " seq <N> <seed>\n  "
                  << argv[0] << " par <N> <seed> <threads>\n";
        return 1;  // Завершаем программу с кодом ошибки.
    }

    try {
        // Исключения из этого блока и вызванных из него функций ловит catch.
        const string mode = argv[1];          // В примере mode равно "par".
        const bool parallel = mode == "par";  // == сравнивает. Здесь true.

        int expected_argc = 4;  // Имя программы, режим, N, seed.
        if (parallel) {
            expected_argc = 5;  // Ещё один аргумент — число потоков.
        }

        // Сверяем число аргументов до чтения остальных позиций argv.
        if (argc != expected_argc) {
            throw invalid_argument("Wrong number of arguments");
        }
        // Два раза заходим в parse_uint64 и возвращаемся с числами.
        const uint64_t n = parse_uint64(argv[2]);     // n = 12.
        const uint64_t seed = parse_uint64(argv[3]);  // seed = 42.
        if (n == 0) {
            // Текст "0" корректен, но в формуле оценки делим на n.
            throw invalid_argument("N must be greater than zero");
        }

        int thread_count = 1;  // Значение для режима seq.
        if (parallel) {
            const uint64_t requested = parse_uint64(argv[4]);  // Читаем 3 для par.
            // Число потоков должно быть положительным и помещаться в int.
            if (requested == 0 || requested > numeric_limits<int>::max()) {
                throw invalid_argument("threads must be in [1, INT_MAX]");
            }
            thread_count = static_cast<int>(requested);  // Переводим проверенное число в int.
        }
        int actual_threads = 1;  // В par поток 0 обновит фактический размер команды.
        // Отключаем динамическую корректировку числа потоков в OpenMP.
        // Ограничения среды всё ещё могут повлиять на размер команды.
        omp_set_dynamic(0);

        // Время включает генераторы, генерацию точек и подсчёт.
        // Для par также включает вход/выход из parallel, барьеры и reduction.
        const double start = omp_get_wtime();
        // ? : выбирает одну ветку. В примере переходим в count_hits_parallel.
        // Когда выбранная функция вернёт число попаданий, запишем его в hits.
        const uint64_t hits = parallel
            ? count_hits_parallel(n, seed, thread_count, actual_threads)
            : count_hits_sequential(n, seed);
        const double seconds = omp_get_wtime() - start;  // Разность в секундах.

        // Умножаем площадь квадрата (4) на долю попаданий. static_cast<double>
        // представляет целые счётчики как числа с дробной частью для формулы.
        const double pi = 4.0 * static_cast<double>(hits) / static_cast<double>(n);
        const double error = abs(pi - acos(-1.0));  // Модуль отклонения от эталонного π.

        // Сначала заголовок CSV, затем строка значений в том же порядке.
        // << добавляет очередной элемент, ',' разделяет столбцы.
        // setprecision(17) задаёт до 17 значащих цифр при выводе дробных чисел.
        cout << "mode,n,seed,requested_threads,threads,hits,pi,abs_error,seconds\n"
                  << setprecision(17)
                  << (parallel ? "par" : "seq") << ',' << n << ',' << seed << ','
                  << thread_count << ',' << actual_threads << ',' << hits << ','
                  << pi << ',' << error << ',' << seconds << '\n';
    } catch (const exception& error) {
        // Здесь error — объект исключения. Одноимённая погрешность была внутри try.
        cerr << "Error: " << error.what() << '\n';  // what() даёт текст ошибки.
        return 1;  // Завершаем программу с кодом ошибки.
    }
    return 0;  // Расчёт и вывод прошли успешно.
}
