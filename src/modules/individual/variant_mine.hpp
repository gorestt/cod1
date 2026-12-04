#pragma once
// ============================================================================
// ВАРИАНТ. Система генерации псевдослучайных последовательностей
// с заданными параметрами (Pseudo-Random Sequence Generator, PRSG).
//
// Метод: линейный конгруэнтный генератор (ЛКГ, метод Лемера)
//     x[i+1] = (a * x[i] + c) mod m,   x[0] = seed
// Отображение в заданный диапазон [min_value; max_value]:
//     v[i] = min_value + floor(x[i] * R / m),   R = max_value - min_value + 1
//
// Входные параметры (JSON, все поля обязательны, только целые числа):
//   modulus    (m)  - модуль генератора,          2 <= m <= 4294967296 (2^32)
//   multiplier (a)  - множитель,                  1 <= a < m
//   increment  (c)  - приращение,                 0 <= c < m
//   seed       (x0) - начальное значение (зерно), 0 <= seed < m;
//                     при c = 0 зерно должно быть > 0
//   count      (n)  - длина последовательности,   1 <= n <= 10000
//   min_value, max_value - границы диапазона,     -1e9 <= min < max <= 1e9,
//                     R = max - min + 1 <= m
//   bins       (k)  - число интервалов для критерия хи-квадрат,
//                     2 <= k <= 50, k <= R
//
// Выходные параметры (JSON):
//   sequence            - сгенерированная последовательность
//   mean, variance      - выборочное среднее и дисперсия (0.0001)
//   expected_mean       - (min + max) / 2
//   expected_variance   - (R^2 - 1) / 12 (дискретное равномерное распределение)
//   chi_square          - статистика Пирсона по k интервалам (0.0001)
//   chi_square_critical - критическое значение при alpha = 0.05, df = k - 1
//   uniformity_ok       - true, если chi_square <= chi_square_critical
//   full_period         - выполнены ли условия теоремы Халла-Добелла
//   period              - длина цикла генератора (null, если > 1 000 000)
//
// Контрольный пример:
//   Вход:  m = 16, a = 5, c = 3, seed = 7, n = 8, min = 1, max = 6, k = 6
//   Выход: sequence = [3,1,4,5,4,2,5,6], mean = 3.75, variance = 2.4375,
//          expected_mean = 3.5, expected_variance = 2.9167,
//          chi_square = 1.0, chi_square_critical = 11.0705,
//          uniformity_ok = true, full_period = true, period = 16
//
// ВАЖНО: namespace должен называться TaskVariant - так работает task.hpp.
// Зависимости: только стандартная библиотека C++17.
// ============================================================================

#include <string>
#include <vector>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cstdint>
#include "../../json.hpp"

namespace TaskVariant {

    // ------------------------------------------------------------------------
    // Константы модуля.
    // ------------------------------------------------------------------------
    inline constexpr std::int64_t MAX_MODULUS   = 4294967296LL;  // 2^32
    inline constexpr std::int64_t MAX_COUNT     = 10000;         // длина ответа
    inline constexpr std::int64_t RANGE_LIMIT   = 1000000000LL;  // |min|,|max|
    inline constexpr std::int64_t MAX_BINS      = 50;
    inline constexpr std::int64_t PERIOD_LIMIT  = 1000000;       // шагов поиска
    // Целые до 2^53 представимы в double без потерь.
    inline constexpr double       MAX_EXACT_INT = 9007199254740992.0;

    // Квантили распределения хи-квадрат уровня 0.95 для df = 1..49
    // (alpha = 0.05). Индекс массива = df - 1.
    inline constexpr double CHI2_095[49] = {
        3.8415, 5.9915, 7.8147, 9.4877, 11.0705, 12.5916, 14.0671, 15.5073,
        16.9190, 18.3070, 19.6751, 21.0261, 22.3620, 23.6848, 24.9958,
        26.2962, 27.5871, 28.8693, 30.1435, 31.4104, 32.6706, 33.9244,
        35.1725, 36.4150, 37.6525, 38.8851, 40.1133, 41.3371, 42.5570,
        43.7730, 44.9853, 46.1943, 47.3999, 48.6024, 49.8018, 50.9985,
        52.1923, 53.3835, 54.5722, 55.7585, 56.9424, 58.1240, 59.3035,
        60.4809, 61.6562, 62.8296, 64.0011, 65.1708, 66.3386
    };

    // ------------------------------------------------------------------------
    // Структура входных данных. Соответствует полям JSON-запроса.
    // parse_error заполняет parse(); validate() выдает эту ошибку первой.
    // ------------------------------------------------------------------------
    struct Input {
        std::int64_t modulus    = 0;  // m
        std::int64_t multiplier = 0;  // a
        std::int64_t increment  = 0;  // c
        std::int64_t seed       = 0;  // x0
        std::int64_t count      = 0;  // n
        std::int64_t min_value  = 0;
        std::int64_t max_value  = 0;
        std::int64_t bins       = 0;  // k
        std::string  parse_error;     // "" - разбор успешен
    };

    // ------------------------------------------------------------------------
    // Структура выходных данных. Соответствует полям JSON-ответа.
    // ------------------------------------------------------------------------
    struct Output {
        std::vector<std::int64_t> sequence;
        double mean = 0.0;
        double variance = 0.0;
        double expected_mean = 0.0;
        double expected_variance = 0.0;
        double chi_square = 0.0;
        double chi_square_critical = 0.0;
        bool   uniformity_ok = false;
        bool   full_period = false;
        std::int64_t period = -1;     // -1 - цикл длиннее PERIOD_LIMIT
    };

    // ------------------------------------------------------------------------
    // Вспомогательные функции генератора.
    // ------------------------------------------------------------------------
    namespace detail {

        // Один шаг ЛКГ. a, x, c < 2^32, поэтому a*x + c < 2^64 - переполнения
        // беззнакового 64-битного типа нет.
        inline std::uint64_t step(std::uint64_t x, std::uint64_t a,
                                  std::uint64_t c, std::uint64_t m) {
            return (a * x + c) % m;
        }

        inline std::uint64_t gcd(std::uint64_t u, std::uint64_t v) {
            while (v != 0) { std::uint64_t t = u % v; u = v; v = t; }
            return u;
        }

        // Теорема Халла-Добелла: период ЛКГ равен m тогда и только тогда, когда
        //  1) НОД(c, m) = 1;
        //  2) a - 1 делится на каждый простой делитель m;
        //  3) если m кратно 4, то a - 1 кратно 4.
        inline bool hull_dobell(std::uint64_t m, std::uint64_t a, std::uint64_t c) {
            if (m == 1) return true;
            if (gcd(c, m) != 1) return false;
            std::uint64_t rest = m;
            for (std::uint64_t p = 2; p * p <= rest; ++p) {
                if (rest % p == 0) {
                    if ((a - 1) % p != 0) return false;
                    while (rest % p == 0) rest /= p;
                }
            }
            if (rest > 1 && (a - 1) % rest != 0) return false;
            if (m % 4 == 0 && (a - 1) % 4 != 0) return false;
            return true;
        }

        // Длина цикла (алгоритм Брента). Возвращает -1, если цикл
        // не найден за PERIOD_LIMIT шагов.
        inline std::int64_t cycle_length(std::uint64_t x0, std::uint64_t a,
                                         std::uint64_t c, std::uint64_t m) {
            std::int64_t power = 1, lam = 1, steps = 0;
            std::uint64_t tortoise = x0;
            std::uint64_t hare = step(x0, a, c, m);
            while (tortoise != hare) {
                if (power == lam) { tortoise = hare; power *= 2; lam = 0; }
                hare = step(hare, a, c, m);
                ++lam;
                if (++steps > PERIOD_LIMIT) return -1;
            }
            return lam;
        }

        // Число значений t из [0; R), попадающих в интервал b при разбиении
        // на k интервалов по правилу floor(t * k / R).
        inline std::int64_t bin_width(std::int64_t b, std::int64_t k, std::int64_t R) {
            auto ceil_div = [](std::int64_t p, std::int64_t q) { return (p + q - 1) / q; };
            return ceil_div((b + 1) * R, k) - ceil_div(b * R, k);
        }
    }

    // ------------------------------------------------------------------------
    // Основные расчеты.
    // ------------------------------------------------------------------------
    inline Output calculate(const Input& in) {
        Output out{};
        const std::uint64_t m = (std::uint64_t)in.modulus;
        const std::uint64_t a = (std::uint64_t)in.multiplier;
        const std::uint64_t c = (std::uint64_t)in.increment;
        const std::int64_t  R = in.max_value - in.min_value + 1;
        const std::int64_t  n = in.count;
        const std::int64_t  k = in.bins;

        // 1. Генерация и отображение в диапазон [min; max].
        out.sequence.reserve((size_t)n);
        std::uint64_t x = (std::uint64_t)in.seed;
        for (std::int64_t i = 0; i < n; ++i) {
            x = detail::step(x, a, c, m);
            std::int64_t v = in.min_value + (std::int64_t)((x * (std::uint64_t)R) / m);
            out.sequence.push_back(v);
        }

        // 2. Выборочные среднее и дисперсия (смещенная оценка, деление на n).
        double sum = 0.0;
        for (auto v : out.sequence) sum += (double)v;
        out.mean = sum / (double)n;
        double sq = 0.0;
        for (auto v : out.sequence) sq += ((double)v - out.mean) * ((double)v - out.mean);
        out.variance = sq / (double)n;

        // 3. Теоретические характеристики дискретного равномерного закона.
        out.expected_mean = ((double)in.min_value + (double)in.max_value) / 2.0;
        out.expected_variance = ((double)R * (double)R - 1.0) / 12.0;

        // 4. Критерий согласия Пирсона (хи-квадрат) по k интервалам.
        std::vector<std::int64_t> observed((size_t)k, 0);
        for (auto v : out.sequence) {
            std::int64_t b = ((v - in.min_value) * k) / R;
            observed[(size_t)b]++;
        }
        out.chi_square = 0.0;
        for (std::int64_t b = 0; b < k; ++b) {
            double expected = (double)n * (double)detail::bin_width(b, k, R) / (double)R;
            double d = (double)observed[(size_t)b] - expected;
            out.chi_square += d * d / expected;
        }
        out.chi_square_critical = CHI2_095[k - 2];  // df = k - 1, индекс df - 1
        out.uniformity_ok = out.chi_square <= out.chi_square_critical;

        // 5. Период генератора.
        out.full_period = detail::hull_dobell(m, a, c);
        out.period = out.full_period ? in.modulus
                                     : detail::cycle_length((std::uint64_t)in.seed, a, c, m);
        return out;
    }

    // ------------------------------------------------------------------------
    // Проверка входных данных. Возвращает "" если все в порядке,
    // иначе текст ошибки. Все ограничения проверяются ДО расчета.
    // ------------------------------------------------------------------------
    inline std::string validate(const Input& in) {
        // 1. Ошибки разбора JSON (нет поля, не число, не целое)
        if (!in.parse_error.empty())
            return in.parse_error;

        // 2. Параметры генератора
        if (in.modulus < 2 || in.modulus > MAX_MODULUS)
            return "modulus must be in [2, 4294967296]";
        if (in.multiplier < 1 || in.multiplier >= in.modulus)
            return "multiplier must be in [1, modulus - 1]";
        if (in.increment < 0 || in.increment >= in.modulus)
            return "increment must be in [0, modulus - 1]";
        if (in.seed < 0 || in.seed >= in.modulus)
            return "seed must be in [0, modulus - 1]";
        if (in.increment == 0 && in.seed == 0)
            return "seed must be > 0 when increment = 0";

        // 3. Параметры последовательности
        if (in.count < 1 || in.count > MAX_COUNT)
            return "count must be in [1, 10000]";
        if (in.min_value < -RANGE_LIMIT || in.min_value > RANGE_LIMIT)
            return "min_value must be in [-1000000000, 1000000000]";
        if (in.max_value < -RANGE_LIMIT || in.max_value > RANGE_LIMIT)
            return "max_value must be in [-1000000000, 1000000000]";
        if (in.min_value >= in.max_value)
            return "min_value must be < max_value";
        const std::int64_t R = in.max_value - in.min_value + 1;
        if (R > in.modulus)
            return "range (max_value - min_value + 1) must not exceed modulus";

        // 4. Параметры статистической проверки
        if (in.bins < 2 || in.bins > MAX_BINS)
            return "bins must be in [2, 50]";
        if (in.bins > R)
            return "bins must not exceed range (max_value - min_value + 1)";
        return "";
    }

    // ------------------------------------------------------------------------
    // Разбор JSON-тела запроса в Input.
    // Для каждого ключа: находим "ключ", затем ':' и читаем число строго по
    // правилам JSON. Строки, true/false/null, дробные значения - ошибка.
    // ------------------------------------------------------------------------
    namespace detail {
        enum class Read { Ok, Missing, NotNumber, NotInteger };

        inline Read read_int(const std::string& body, const std::string& key,
                             std::int64_t& value) {
            const std::string quoted = "\"" + key + "\"";
            size_t p = body.find(quoted);
            if (p == std::string::npos) return Read::Missing;
            p += quoted.size();
            while (p < body.size() && std::isspace((unsigned char)body[p])) ++p;
            if (p >= body.size() || body[p] != ':') return Read::Missing;
            ++p;
            while (p < body.size() && std::isspace((unsigned char)body[p])) ++p;
            if (p >= body.size()) return Read::NotNumber;

            char ch = body[p];
            if (!(ch == '-' || (ch >= '0' && ch <= '9'))) return Read::NotNumber;

            const char* begin = body.c_str() + p;
            char* end = nullptr;
            double v = std::strtod(begin, &end);
            if (end == begin || !std::isfinite(v)) return Read::NotNumber;

            size_t q = p + (size_t)(end - begin);
            while (q < body.size() && std::isspace((unsigned char)body[q])) ++q;
            if (q < body.size() && body[q] != ',' && body[q] != '}') return Read::NotNumber;

            // Значение должно быть целым и точно представимым
            if (std::floor(v) != v || std::fabs(v) > MAX_EXACT_INT) return Read::NotInteger;
            value = (std::int64_t)v;
            return Read::Ok;
        }
    }

    inline Input parse(const std::string& body) {
        Input in{};

        size_t first = body.find_first_not_of(" \t\r\n");
        size_t last  = body.find_last_not_of(" \t\r\n");
        if (first == std::string::npos || body[first] != '{' || body[last] != '}') {
            in.parse_error = "request body must be a JSON object";
            return in;
        }

        auto take = [&](const std::string& key, std::int64_t& dst) {
            if (!in.parse_error.empty()) return;
            auto r = detail::read_int(body, key, dst);
            if (r == detail::Read::Missing)    in.parse_error = "missing field: " + key;
            if (r == detail::Read::NotNumber)  in.parse_error = key + " must be a number";
            if (r == detail::Read::NotInteger) in.parse_error = key + " must be an integer";
        };

        take("modulus",    in.modulus);
        take("multiplier", in.multiplier);
        take("increment",  in.increment);
        take("seed",       in.seed);
        take("count",      in.count);
        take("min_value",  in.min_value);
        take("max_value",  in.max_value);
        take("bins",       in.bins);
        return in;
    }

    // ------------------------------------------------------------------------
    // Формирование JSON-ответа из Output.
    // ------------------------------------------------------------------------
    inline std::string fixed4(double v) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.4f", v);
        return std::string(buf);
    }

    inline std::string to_json(const Output& out) {
        std::string seq = "[";
        for (size_t i = 0; i < out.sequence.size(); ++i) {
            if (i) seq += ',';
            seq += std::to_string(out.sequence[i]);
        }
        seq += "]";

        JObj o;
        o.raw("sequence", seq);
        o.raw("mean", fixed4(out.mean));
        o.raw("variance", fixed4(out.variance));
        o.raw("expected_mean", fixed4(out.expected_mean));
        o.raw("expected_variance", fixed4(out.expected_variance));
        o.raw("chi_square", fixed4(out.chi_square));
        o.raw("chi_square_critical", fixed4(out.chi_square_critical));
        o.raw("uniformity_ok", out.uniformity_ok ? "true" : "false");
        o.raw("full_period", out.full_period ? "true" : "false");
        if (out.period > 0) o.int_("period", out.period);
        else                o.null_("period");
        return o.str();
    }

} // namespace TaskVariant
