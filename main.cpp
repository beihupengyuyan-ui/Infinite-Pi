#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <charconv>
#include <future>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

constexpr std::size_t EXTRA_GUARD_DIGITS = 20;
constexpr long double DIGITS_PER_TERM = 14.181647462725477L;

class BigInt {
public:
    BigInt() = default;

    BigInt(long long value) {
        if (value < 0) {
            negative = true;
            value = -value;
        }
        while (value > 0) {
            digits.push_back(static_cast<int>(value % BASE));
            value /= BASE;
        }
    }

    explicit BigInt(const std::string& value) {
        int pos = 0;
        if (!value.empty() && value[0] == '-') {
            negative = true;
            pos = 1;
        }
        for (int i = static_cast<int>(value.size()); i > pos; i -= BASE_DIGITS) {
            int start = std::max(pos, i - BASE_DIGITS);
            int length = i - start;
            digits.push_back(std::stoi(value.substr(start, length)));
        }
        trim();
    }

    bool is_zero() const {
        return digits.empty();
    }

    std::string to_string() const {
        if (is_zero()) {
            return "0";
        }

        std::ostringstream out;
        if (negative) {
            out << '-';
        }

        out << digits.back();
        for (std::size_t i = digits.size() - 1; i-- > 0;) {
            out << std::setw(BASE_DIGITS) << std::setfill('0') << digits[i];
        }
        return out.str();
    }

    long long to_long_long() const {
        long long result = 0;
        for (std::size_t i = digits.size(); i-- > 0;) {
            result = result * BASE + digits[i];
        }
        return negative ? -result : result;
    }

    BigInt abs() const {
        BigInt result = *this;
        result.negative = false;
        return result;
    }

    BigInt operator-() const {
        BigInt result = *this;
        if (!result.is_zero()) {
            result.negative = !result.negative;
        }
        return result;
    }

    friend bool operator<(const BigInt& lhs, const BigInt& rhs) {
        if (lhs.negative != rhs.negative) {
            return lhs.negative;
        }
        int cmp = compare_abs(lhs, rhs);
        return lhs.negative ? cmp > 0 : cmp < 0;
    }

    friend bool operator==(const BigInt& lhs, const BigInt& rhs) {
        return lhs.negative == rhs.negative && lhs.digits == rhs.digits;
    }

    friend bool operator!=(const BigInt& lhs, const BigInt& rhs) {
        return !(lhs == rhs);
    }

    friend bool operator>(const BigInt& lhs, const BigInt& rhs) {
        return rhs < lhs;
    }

    friend bool operator<=(const BigInt& lhs, const BigInt& rhs) {
        return !(rhs < lhs);
    }

    friend bool operator>=(const BigInt& lhs, const BigInt& rhs) {
        return !(lhs < rhs);
    }

    friend BigInt operator+(const BigInt& lhs, const BigInt& rhs) {
        if (lhs.negative == rhs.negative) {
            BigInt result = add_abs(lhs, rhs);
            result.negative = lhs.negative;
            result.trim();
            return result;
        }

        int cmp = compare_abs(lhs, rhs);
        if (cmp == 0) {
            return BigInt(0);
        }

        BigInt result = cmp > 0 ? subtract_abs(lhs, rhs) : subtract_abs(rhs, lhs);
        result.negative = cmp > 0 ? lhs.negative : rhs.negative;
        result.trim();
        return result;
    }

    friend BigInt operator-(const BigInt& lhs, const BigInt& rhs) {
        return lhs + (-rhs);
    }

    friend BigInt operator*(const BigInt& lhs, const BigInt& rhs) {
        if (lhs.is_zero() || rhs.is_zero()) {
            return BigInt(0);
        }

        BigInt result;
        result.negative = lhs.negative != rhs.negative;
        result.digits.assign(lhs.digits.size() + rhs.digits.size(), 0);

        for (size_t i = 0; i < lhs.digits.size(); ++i) {
            long long carry = 0;
            for (size_t j = 0; j < rhs.digits.size() || carry > 0; ++j) {
                long long current = result.digits[i + j] + carry;
                if (j < rhs.digits.size()) {
                    current += 1LL * lhs.digits[i] * rhs.digits[j];
                }
                result.digits[i + j] = static_cast<int>(current % BASE);
                carry = current / BASE;
            }
        }

        result.trim();
        return result;
    }

    friend BigInt operator/(const BigInt& lhs, const BigInt& rhs) {
        return divmod(lhs, rhs).first;
    }

    friend BigInt operator%(const BigInt& lhs, const BigInt& rhs) {
        return divmod(lhs, rhs).second;
    }

    BigInt& operator+=(const BigInt& other) {
        *this = *this + other;
        return *this;
    }

    BigInt& operator-=(const BigInt& other) {
        *this = *this - other;
        return *this;
    }

    BigInt& operator*=(const BigInt& other) {
        *this = *this * other;
        return *this;
    }

    BigInt& operator/=(const BigInt& other) {
        *this = *this / other;
        return *this;
    }

    BigInt operator*(int value) const {
        if (is_zero() || value == 0) {
            return BigInt(0);
        }

        BigInt result;
        long long multiplier = value;
        result.negative = negative;
        if (multiplier < 0) {
            result.negative = !result.negative;
            multiplier = -multiplier;
        }

        long long carry = 0;
        for (int digit : digits) {
            long long current = digit * multiplier + carry;
            result.digits.push_back(static_cast<int>(current % BASE));
            carry = current / BASE;
        }
        while (carry > 0) {
            result.digits.push_back(static_cast<int>(carry % BASE));
            carry /= BASE;
        }

        result.trim();
        return result;
    }

    BigInt operator/(int value) const {
        BigInt result;
        long long divisor = value;
        result.negative = negative;
        if (divisor < 0) {
            result.negative = !result.negative;
            divisor = -divisor;
        }

        long long remainder = 0;
        result.digits.assign(digits.size(), 0);
        for (std::size_t i = digits.size(); i-- > 0;) {
            long long current = digits[i] + remainder * BASE;
            result.digits[i] = static_cast<int>(current / divisor);
            remainder = current % divisor;
        }

        result.trim();
        return result;
    }

    static BigInt pow10(std::size_t exponent) {
        BigInt result;
        result.digits.assign(exponent / BASE_DIGITS, 0);
        int leading = 1;
        for (std::size_t i = 0; i < exponent % BASE_DIGITS; ++i) {
            leading *= 10;
        }
        result.digits.push_back(leading);
        return result;
    }

    static BigInt sqrt(const BigInt& value) {
        if (value.negative) {
            throw std::runtime_error("Cannot take square root of a negative BigInt");
        }
        if (value.is_zero()) {
            return BigInt(0);
        }

        std::size_t decimal_digits = value.to_string().size();
        BigInt x = pow10((decimal_digits + 1) / 2);

        while (true) {
            BigInt next = (x + value / x) / 2;
            if (next >= x) {
                while (x * x > value) {
                    x -= BigInt(1);
                }
                return x;
            }
            x = next;
        }
    }

private:
    static constexpr int BASE = 1000000000;
    static constexpr int BASE_DIGITS = 9;

    std::vector<int> digits;
    bool negative = false;

    void trim() {
        while (!digits.empty() && digits.back() == 0) {
            digits.pop_back();
        }
        if (digits.empty()) {
            negative = false;
        }
    }

    static int compare_abs(const BigInt& lhs, const BigInt& rhs) {
        if (lhs.digits.size() != rhs.digits.size()) {
            return lhs.digits.size() < rhs.digits.size() ? -1 : 1;
        }
        for (std::size_t i = lhs.digits.size(); i-- > 0;) {
            if (lhs.digits[i] != rhs.digits[i]) {
                return lhs.digits[i] < rhs.digits[i] ? -1 : 1;
            }
        }
        return 0;
    }

    static BigInt add_abs(const BigInt& lhs, const BigInt& rhs) {
        BigInt result;
        long long carry = 0;
        size_t size = std::max(lhs.digits.size(), rhs.digits.size());
        for (size_t i = 0; i < size || carry > 0; ++i) {
            long long current = carry;
            if (i < lhs.digits.size()) {
                current += lhs.digits[i];
            }
            if (i < rhs.digits.size()) {
                current += rhs.digits[i];
            }
            result.digits.push_back(static_cast<int>(current % BASE));
            carry = current / BASE;
        }
        return result;
    }

    static BigInt subtract_abs(const BigInt& lhs, const BigInt& rhs) {
        BigInt result;
        long long carry = 0;
        for (size_t i = 0; i < lhs.digits.size(); ++i) {
            long long current = lhs.digits[i] - carry - (i < rhs.digits.size() ? rhs.digits[i] : 0);
            if (current < 0) {
                current += BASE;
                carry = 1;
            } else {
                carry = 0;
            }
            result.digits.push_back(static_cast<int>(current));
        }
        result.trim();
        return result;
    }

    static std::pair<BigInt, BigInt> divmod(const BigInt& lhs, const BigInt& rhs) {
        if (rhs.is_zero()) {
            throw std::runtime_error("Division by zero");
        }

        BigInt a = lhs.abs();
        BigInt b = rhs.abs();
        if (compare_abs(a, b) < 0) {
            return {BigInt(0), lhs};
        }

        int norm = BASE / (b.digits.back() + 1);
        a = a * norm;
        b = b * norm;

        BigInt quotient;
        BigInt remainder;
        quotient.digits.assign(a.digits.size(), 0);

        for (std::size_t i = a.digits.size(); i-- > 0;) {
            remainder.digits.insert(remainder.digits.begin(), a.digits[i]);
            remainder.trim();

            long long s1 = remainder.digits.size() <= b.digits.size() ? 0 : remainder.digits[b.digits.size()];
            long long s2 = remainder.digits.size() < b.digits.size() ? 0 : remainder.digits[b.digits.size() - 1];
            long long estimate = (BASE * s1 + s2) / b.digits.back();
            estimate = std::min<long long>(estimate, BASE - 1);

            BigInt product = b * static_cast<int>(estimate);
            while (remainder < product) {
                --estimate;
                product -= b;
            }

            remainder -= product;
            quotient.digits[i] = static_cast<int>(estimate);
        }

        quotient.negative = lhs.negative != rhs.negative;
        remainder.negative = lhs.negative;

        quotient.trim();
        remainder.trim();
        remainder = remainder / norm;
        return {quotient, remainder};
    }
};

class BigFloat {
public:
    BigFloat() = default;

    explicit BigFloat(const BigInt& scaled_value) : scaled_value(scaled_value) {}

    static void set_scale(std::size_t decimal_places) {
        scale = decimal_places;
        scale_factor = BigInt::pow10(scale);
    }

    static BigFloat from_integer(long long value) {
        return BigFloat(BigInt(value) * scale_factor);
    }

    static BigFloat from_scaled(const BigInt& value) {
        return BigFloat(value);
    }

    static BigFloat sqrt(const BigFloat& value) {
        return BigFloat(BigInt::sqrt(value.scaled_value * scale_factor));
    }

    std::string to_string(std::size_t decimal_places) const {
        std::string raw = scaled_value.abs().to_string();
        if (raw.size() <= scale) {
            raw.insert(raw.begin(), scale - raw.size() + 1, '0');
        }

        std::string integer_part = raw.substr(0, raw.size() - scale);
        std::string fractional_part = raw.substr(raw.size() - scale);

        if (decimal_places < fractional_part.size()) {
            fractional_part.resize(decimal_places);
        } else {
            fractional_part.append(decimal_places - fractional_part.size(), '0');
        }

        std::string sign = scaled_value < BigInt(0) ? "-" : "";
        return decimal_places == 0
               ? sign + integer_part
               : sign + integer_part + "." + fractional_part;
    }

    double to_double() const {
        std::string value = to_string(20);
        return std::stod(value);
    }

    const BigInt& raw() const {
        return scaled_value;
    }

private:
    BigInt scaled_value;
    static inline std::size_t scale = 0;
    static inline BigInt scale_factor = BigInt(1);
};

struct BSResult {
    BigInt P;
    BigInt Q;
    BigInt T;
};

const BigInt C3_OVER_24("10939058860032000");
std::atomic<std::size_t> async_tasks_created{0};

BSResult binary_split(std::size_t a, std::size_t b) {
    if (b - a == 1) {
        if (a == 0) {
            return {BigInt(1), BigInt(1), BigInt(13591409)};
        }

        BigInt k(std::to_string(a));
        BigInt P = (k * 6 - BigInt(5)) * (k * 2 - BigInt(1)) * (k * 6 - BigInt(1));
        BigInt Q = k * k * k * C3_OVER_24;
        BigInt T = P * (BigInt(13591409) + BigInt(545140134) * k);

        if (a % 2 == 1) {
            T = -T;
        }

        return {P, Q, T};
    }

    std::size_t m = a + (b - a) / 2;
    BSResult left = binary_split(a, m);
    BSResult right = binary_split(m, b);

    return {
            left.P * right.P,
            left.Q * right.Q,
            left.T * right.Q + left.P * right.T
    };
}

BSResult binary_split_parallel(
        std::size_t a,
        std::size_t b,
        unsigned int worker_budget
) {
    if (worker_budget <= 1 || b - a <= 1) {
        return binary_split(a, b);
    }

    std::size_t m = a + (b - a) / 2;
    unsigned int left_workers = worker_budget / 2;
    unsigned int right_workers = worker_budget - left_workers;
    async_tasks_created++;

    auto left_future = std::async(
            std::launch::async,
            binary_split_parallel,
            a,
            m,
            left_workers
    );

    BSResult right = binary_split_parallel(m, b, right_workers);
    BSResult left = left_future.get();

    return {
            left.P * right.P,
            left.Q * right.Q,
            left.T * right.Q + left.P * right.T
    };
}

unsigned int get_default_thread_count() {
    unsigned int threads = std::thread::hardware_concurrency();
    if (threads == 0) {
        threads = 4;
    }
    return threads;
}

BigFloat finish_chudnovsky_pi(const BSResult& result, std::size_t precision) {
    if (precision > std::numeric_limits<std::size_t>::max() / 2) {
        throw std::overflow_error("Requested precision is too large for this platform");
    }
    BigInt sqrt10005 = BigInt::sqrt(BigInt(10005) * BigInt::pow10(2 * precision));
    BigInt pi_scaled = BigInt(426880) * sqrt10005 * result.Q / result.T;
    return BigFloat::from_scaled(pi_scaled);
}

BigFloat compute_pi_by_terms(std::size_t terms, std::size_t precision, unsigned int threads) {
    BSResult result = threads <= 1
                      ? binary_split(0, terms)
                      : binary_split_parallel(0, terms, threads);
    return finish_chudnovsky_pi(result, precision);
}

std::size_t working_precision(std::size_t digits) {
    if (digits > std::numeric_limits<std::size_t>::max() - EXTRA_GUARD_DIGITS) {
        throw std::overflow_error("Requested precision is too large for this platform");
    }
    std::size_t precision = digits + EXTRA_GUARD_DIGITS;
    if (precision > std::numeric_limits<std::size_t>::max() / 2) {
        throw std::overflow_error("Requested precision is too large for this platform");
    }
    return precision;
}

std::size_t estimate_terms_for_digits(std::size_t digits) {
    long double estimate = std::ceil((static_cast<long double>(digits) + 10.0L) / DIGITS_PER_TERM);
    if (estimate > static_cast<long double>(std::numeric_limits<std::size_t>::max())) {
        throw std::overflow_error("Requested term count is too large for this platform");
    }
    return std::max<std::size_t>(1, static_cast<std::size_t>(estimate));
}

double run_single_computation(std::size_t digits, std::size_t terms, unsigned int threads) {
    async_tasks_created = 0;
    std::size_t precision = working_precision(digits);
    BigFloat::set_scale(precision);

    auto start = std::chrono::steady_clock::now();

    BigFloat pi = compute_pi_by_terms(terms, precision, threads);
    BigFloat sqrt_pi = BigFloat::sqrt(pi);

    auto end = std::chrono::steady_clock::now();
    std::chrono::duration<double> elapsed = end - start;

    std::cout << "\nComputed pi:\n";
    std::cout << pi.to_string(digits) << "\n";

    std::cout << "\nComputed sqrt(pi):\n";
    std::cout << sqrt_pi.to_string(digits) << "\n";

    std::cout << "\nDigits requested: " << digits << "\n";
    std::cout << "Terms used: " << terms << "\n";

    if (threads > 1) {
        std::cout << "Mode: Parallel binary splitting\n";
        std::cout << "Worker limit: " << threads << "\n";
        std::cout << "Async tasks created: " << async_tasks_created.load() << "\n";
    } else {
        std::cout << "Mode: Sequential binary splitting\n";
    }

    std::cout << "Numeric backend: custom BigInt + custom BigFloat\n";
    std::cout << "Runtime: " << std::fixed << std::setprecision(6)
              << elapsed.count() << " seconds\n";

    return elapsed.count();
}

double measure_once(std::size_t digits, std::size_t terms, unsigned int threads) {
    async_tasks_created = 0;
    std::size_t precision = working_precision(digits);
    BigFloat::set_scale(precision);
    auto start = std::chrono::steady_clock::now();

    BigFloat pi = compute_pi_by_terms(terms, precision, threads);

    auto end = std::chrono::steady_clock::now();

    volatile double check = pi.to_double();
    (void) check;

    std::chrono::duration<double> elapsed = end - start;
    return elapsed.count();
}

double measure_median(
        std::size_t digits,
        std::size_t terms,
        unsigned int threads,
        unsigned int repetitions,
        std::size_t& tasks
) {
    std::vector<double> samples;
    samples.reserve(repetitions);
    for (unsigned int i = 0; i < repetitions; ++i) {
        samples.push_back(measure_once(digits, terms, threads));
    }
    tasks = async_tasks_created.load();
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

void run_basic_benchmark() {
    const std::vector<std::size_t> test_digits = {50, 100, 250, 500, 1000};
    constexpr unsigned int repetitions = 5;

    std::cout << "\nPerformance benchmark for custom BigInt/BigFloat implementation\n";
    std::cout << "Each result is the median of " << repetitions << " runs.\n\n";
    std::cout << std::left
              << std::setw(12) << "Digits"
              << std::setw(12) << "Terms"
              << std::setw(22) << "Time"
              << "\n";
    std::cout << std::string(46, '-') << "\n";

    for (std::size_t digits : test_digits) {
        std::size_t terms = estimate_terms_for_digits(digits);
        std::size_t tasks = 0;
        double time = measure_median(digits, terms, 1, repetitions, tasks);

        std::cout << std::left
                  << std::setw(12) << digits
                  << std::setw(12) << terms
                  << std::setw(22) << std::fixed << std::setprecision(6) << time
                  << "\n";
    }
}

void run_parallel_benchmark(std::size_t digits = 1000, unsigned int repetitions = 7) {
    const std::vector<unsigned int> thread_counts = {1, 2, 4, 8, 16};
    const std::size_t terms = estimate_terms_for_digits(digits);
    unsigned int hardware_threads = get_default_thread_count();

    std::cout << "\nAdvanced benchmark: parallel binary-splitting scalability\n";
    std::cout << "Digits: " << digits << ", terms: " << terms << "\n";
    std::cout << "Hardware threads detected: " << hardware_threads << "\n";
    std::cout << "Statistic: median of " << repetitions << " runs per configuration\n";
#ifndef NDEBUG
    std::cout << "WARNING: this is a Debug build; use Release results in the report.\n";
#endif
    std::cout << "\n" << std::left
              << std::setw(12) << "Threads"
              << std::setw(14) << "AsyncTasks"
              << std::setw(18) << "Median(s)"
              << std::setw(14) << "Speedup"
              << std::setw(14) << "Efficiency(%)"
              << "\n";
    std::cout << std::string(72, '-') << "\n";

    double baseline = 0.0;
    double best_speedup = 0.0;
    unsigned int best_threads = 1;
    double last_efficiency = 1.0;

    for (unsigned int threads : thread_counts) {
        std::size_t tasks = 0;
        double elapsed = measure_median(digits, terms, threads, repetitions, tasks);
        if (threads == 1) {
            baseline = elapsed;
        }
        double speedup = baseline / elapsed;
        double efficiency = speedup / static_cast<double>(threads);
        if (speedup > best_speedup) {
            best_speedup = speedup;
            best_threads = threads;
        }
        last_efficiency = efficiency;

        std::cout << std::left
                  << std::setw(12) << threads
                  << std::setw(14) << tasks
                  << std::setw(18) << std::fixed << std::setprecision(6) << elapsed
                  << std::setw(14) << std::setprecision(3) << speedup
                  << std::setw(14) << std::setprecision(1) << efficiency * 100.0
                  << "\n";
    }

    std::cout << "\nMeasured analysis:\n";
    if (best_speedup <= 1.0) {
        std::cout << "- No tested parallel configuration beat one thread for this input.\n";
        std::cout << "- Task creation and synchronization cost dominate the small binary-splitting workload.\n";
    } else {
        std::cout << "- Best measured speedup: " << std::fixed << std::setprecision(3)
                  << best_speedup << "x at " << best_threads << " threads.\n";
    }
    std::cout << "- Efficiency at 16 threads: " << std::fixed << std::setprecision(1)
              << last_efficiency * 100.0 << "%. Falling efficiency shows limited scalability.\n";
    std::cout << "- Limits include async launch/synchronization, allocation, memory traffic, and serial final division.\n";
    if (hardware_threads < 16) {
        std::cout << "- The 16-thread case oversubscribes this " << hardware_threads
                  << "-thread machine, so scheduler overhead may increase.\n";
    }
}

bool parse_size_token(const std::string& token, std::size_t& value, bool allow_zero) {
    if (token.empty() || token.front() == '-') {
        return false;
    }
    const char* begin = token.data();
    const char* end = begin + token.size();
    auto result = std::from_chars(begin, end, value);
    return result.ec == std::errc{} && result.ptr == end && (allow_zero || value != 0);
}

bool read_size(const std::string& prompt, std::size_t& value, bool allow_zero) {
    std::cout << prompt;
    std::string token;
    return static_cast<bool>(std::cin >> token) && parse_size_token(token, value, allow_zero);
}

unsigned int checked_thread_count(std::size_t value) {
    if (value == 0 || value > std::numeric_limits<unsigned int>::max()) {
        throw std::invalid_argument("Thread count must be a positive integer");
    }
    return static_cast<unsigned int>(value);
}

void print_usage(const char* program) {
    std::cout << "Usage:\n"
              << "  " << program << " --compute DIGITS [THREADS]\n"
              << "  " << program << " --pi DIGITS [THREADS]\n"
              << "  " << program << " --benchmark-run DIGITS [THREADS]\n"
              << "  " << program << " --scalability [DIGITS] [REPETITIONS]\n";
}

int run_command_line(int argc, char* argv[]) {
    std::string command = argv[1];
    if (command == "--help") {
        print_usage(argv[0]);
        return 0;
    }
    if (command == "--scalability") {
        std::size_t digits = 1000;
        std::size_t repetitions = 7;
        if (argc >= 3 && !parse_size_token(argv[2], digits, true)) {
            throw std::invalid_argument("DIGITS must be a non-negative integer");
        }
        if (argc >= 4 && !parse_size_token(argv[3], repetitions, false)) {
            throw std::invalid_argument("REPETITIONS must be a positive integer");
        }
        if (argc > 4 || repetitions > std::numeric_limits<unsigned int>::max()) {
            throw std::invalid_argument("Invalid scalability arguments");
        }
        run_parallel_benchmark(digits, static_cast<unsigned int>(repetitions));
        return 0;
    }
    if (command != "--compute" && command != "--pi" && command != "--benchmark-run") {
        print_usage(argv[0]);
        return 1;
    }
    if (argc < 3 || argc > 4) {
        throw std::invalid_argument("This command requires DIGITS and optionally THREADS");
    }

    std::size_t digits = 0;
    std::size_t thread_value = 1;
    if (!parse_size_token(argv[2], digits, true)) {
        throw std::invalid_argument("DIGITS must be a non-negative integer");
    }
    if (argc == 4 && !parse_size_token(argv[3], thread_value, false)) {
        throw std::invalid_argument("THREADS must be a positive integer");
    }
    unsigned int threads = checked_thread_count(thread_value);
    std::size_t terms = estimate_terms_for_digits(digits);

    if (command == "--compute") {
        run_single_computation(digits, terms, threads);
    } else if (command == "--pi") {
        std::size_t precision = working_precision(digits);
        BigFloat::set_scale(precision);
        BigFloat pi = compute_pi_by_terms(terms, precision, threads);
        std::cout << pi.to_string(digits) << "\n";
    } else {
        volatile double check = measure_once(digits, terms, threads);
        (void) check;
    }
    return 0;
}

int run_interactive() {
    std::cout << "Infinite Pi - Chudnovsky Algorithm with Custom BigInt/BigFloat\n";
    std::cout << "Choose mode:\n";
    std::cout << "1. Input number of terms k\n";
    std::cout << "2. Input number of decimal digits\n";
    std::cout << "3. Run basic performance benchmark\n";
    std::cout << "4. Run advanced parallel benchmark\n";
    std::cout << "5. Run all tests\n";
    std::cout << "Mode: ";

    std::size_t mode;
    if (!read_size("", mode, false)) {
        std::cout << "Invalid input.\n";
        return 1;
    }

    if (mode == 1) {
        std::size_t terms;
        std::size_t digits;
        if (!read_size("Enter number of terms k: ", terms, false)) {
            std::cout << "Invalid number of terms.\n";
            return 1;
        }
        if (!read_size("How many decimal places do you want to print? ", digits, true)) {
            std::cout << "Invalid digit request.\n";
            return 1;
        }
        if (static_cast<long double>(terms) * DIGITS_PER_TERM
            < static_cast<long double>(digits)) {
            std::cout << "Warning: this term count may not provide all requested digits correctly.\n";
        }
        run_single_computation(digits, terms, 1);
    } else if (mode == 2) {
        std::size_t digits;
        if (!read_size("Enter number of decimal digits: ", digits, true)) {
            std::cout << "Invalid digit request.\n";
            return 1;
        }
        std::size_t terms = estimate_terms_for_digits(digits);
        unsigned int threads = get_default_thread_count();
        std::cout << "Estimated terms needed: " << terms << "\n";
        run_single_computation(digits, terms, threads);
    } else if (mode == 3) {
        run_basic_benchmark();
    } else if (mode == 4) {
        run_parallel_benchmark(1000, 7);
    } else if (mode == 5) {
        std::cout << "\n========== Mode 1 Example: Basic Task ==========\n";
        run_single_computation(50, 4, 1);

        std::cout << "\n========== Mode 2 Example: Digit Estimation ==========\n";
        {
            std::size_t digits = 500;
            std::size_t terms = estimate_terms_for_digits(digits);
            std::cout << "Estimated terms needed: " << terms << "\n";
            run_single_computation(digits, terms, get_default_thread_count());
        }

        std::cout << "\n========== Mode 3: Basic Performance Benchmark ==========\n";
        run_basic_benchmark();

        std::cout << "\n========== Mode 4: Advanced Parallel Benchmark ==========\n";
        run_parallel_benchmark(1000, 7);
    } else {
        std::cout << "Invalid mode.\n";
        return 1;
    }

    return 0;
}

int main(int argc, char* argv[]) {
    try {
        return argc > 1 ? run_command_line(argc, argv) : run_interactive();
    } catch (const std::bad_alloc&) {
        std::cerr << "Error: not enough memory for the requested precision.\n";
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << "\n";
    }
    return 1;
}
