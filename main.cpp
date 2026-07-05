#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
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

constexpr int MAX_PRECISION = 1100;
constexpr int EXTRA_GUARD_DIGITS = 20;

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
        for (int i = static_cast<int>(digits.size()) - 2; i >= 0; --i) {
            out << std::setw(BASE_DIGITS) << std::setfill('0') << digits[i];
        }
        return out.str();
    }

    long long to_long_long() const {
        long long result = 0;
        for (int i = static_cast<int>(digits.size()) - 1; i >= 0; --i) {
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
        for (int i = static_cast<int>(digits.size()) - 1; i >= 0; --i) {
            long long current = digits[i] + remainder * BASE;
            result.digits[i] = static_cast<int>(current / divisor);
            remainder = current % divisor;
        }

        result.trim();
        return result;
    }

    static BigInt pow10(unsigned int exponent) {
        BigInt result(1);
        for (unsigned int i = 0; i < exponent / BASE_DIGITS; ++i) {
            result.digits.insert(result.digits.begin(), 0);
        }
        unsigned int rest = exponent % BASE_DIGITS;
        for (unsigned int i = 0; i < rest; ++i) {
            result = result * 10;
        }
        result.trim();
        return result;
    }

    static BigInt sqrt(const BigInt& value) {
        if (value.negative) {
            throw std::runtime_error("Cannot take square root of a negative BigInt");
        }
        if (value.is_zero()) {
            return BigInt(0);
        }

        unsigned int decimal_digits = static_cast<unsigned int>(value.to_string().size());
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
        for (int i = static_cast<int>(lhs.digits.size()) - 1; i >= 0; --i) {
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

        for (int i = static_cast<int>(a.digits.size()) - 1; i >= 0; --i) {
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

    static void set_scale(unsigned int decimal_places) {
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

    std::string to_string(unsigned int decimal_places) const {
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
        return sign + integer_part + "." + fractional_part;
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
    static inline unsigned int scale = 0;
    static inline BigInt scale_factor = BigInt(1);
};

struct BSResult {
    BigInt P;
    BigInt Q;
    BigInt T;
};

const BigInt C3_OVER_24("10939058860032000");
std::atomic<unsigned int> async_tasks_created{0};

BSResult binary_split(unsigned int a, unsigned int b) {
    if (b - a == 1) {
        if (a == 0) {
            return {BigInt(1), BigInt(1), BigInt(13591409)};
        }

        BigInt k(static_cast<long long>(a));
        BigInt P = (k * 6 - BigInt(5)) * (k * 2 - BigInt(1)) * (k * 6 - BigInt(1));
        BigInt Q = k * k * k * C3_OVER_24;
        BigInt T = P * (BigInt(13591409) + BigInt(545140134) * k);

        if (a % 2 == 1) {
            T = -T;
        }

        return {P, Q, T};
    }

    unsigned int m = (a + b) / 2;
    BSResult left = binary_split(a, m);
    BSResult right = binary_split(m, b);

    return {
            left.P * right.P,
            left.Q * right.Q,
            left.T * right.Q + left.P * right.T
    };
}

BSResult binary_split_parallel(
        unsigned int a,
        unsigned int b,
        unsigned int depth,
        unsigned int max_depth,
        unsigned int sequential_threshold
) {
    if (b - a <= sequential_threshold || depth >= max_depth) {
        return binary_split(a, b);
    }

    unsigned int m = (a + b) / 2;
    async_tasks_created++;

    auto left_future = std::async(
            std::launch::async,
            binary_split_parallel,
            a,
            m,
            depth + 1,
            max_depth,
            sequential_threshold
    );

    BSResult right = binary_split_parallel(m, b, depth + 1, max_depth, sequential_threshold);
    BSResult left = left_future.get();

    return {
            left.P * right.P,
            left.Q * right.Q,
            left.T * right.Q + left.P * right.T
    };
}

unsigned int get_default_parallel_depth() {
    unsigned int threads = std::thread::hardware_concurrency();
    if (threads == 0) {
        threads = 4;
    }

    unsigned int depth = 0;
    unsigned int tasks = 1;
    while (tasks * 2 <= threads) {
        tasks *= 2;
        depth++;
    }

    return std::max(1u, depth);
}

BigFloat finish_chudnovsky_pi(const BSResult& result) {
    BigInt sqrt10005 = BigInt::sqrt(BigInt(10005) * BigInt::pow10(2 * MAX_PRECISION));
    BigInt pi_scaled = BigInt(426880) * sqrt10005 * result.Q / result.T;
    return BigFloat::from_scaled(pi_scaled);
}

BigFloat compute_pi_by_terms_sequential(unsigned int terms) {
    return finish_chudnovsky_pi(binary_split(0, terms));
}

BigFloat compute_pi_by_terms_parallel(unsigned int terms) {
    unsigned int max_depth = get_default_parallel_depth();
    unsigned int sequential_threshold = 8;

    BSResult result = binary_split_parallel(0, terms, 0, max_depth, sequential_threshold);
    return finish_chudnovsky_pi(result);
}

unsigned int estimate_terms_for_digits(unsigned int digits) {
    const double digits_per_term = 14.181647462725477;
    return static_cast<unsigned int>(std::ceil((digits + 10) / digits_per_term));
}

bool is_digit_request_valid(unsigned int digits) {
    return digits + EXTRA_GUARD_DIGITS < MAX_PRECISION;
}

double run_single_computation(unsigned int digits, unsigned int terms, bool use_parallel) {
    async_tasks_created = 0;
    BigFloat::set_scale(MAX_PRECISION);

    auto start = std::chrono::high_resolution_clock::now();

    BigFloat pi = use_parallel
                  ? compute_pi_by_terms_parallel(terms)
                  : compute_pi_by_terms_sequential(terms);
    BigFloat sqrt_pi = BigFloat::sqrt(pi);

    auto end = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double> elapsed = end - start;

    std::cout << "\nComputed pi:\n";
    std::cout << pi.to_string(digits) << "\n";

    std::cout << "\nComputed sqrt(pi):\n";
    std::cout << sqrt_pi.to_string(digits) << "\n";

    std::cout << "\nDigits requested: " << digits << "\n";
    std::cout << "Terms used: " << terms << "\n";

    if (use_parallel) {
        std::cout << "Mode: Parallel binary splitting\n";
        std::cout << "Async tasks created: " << async_tasks_created.load() << "\n";
    } else {
        std::cout << "Mode: Sequential binary splitting\n";
    }

    std::cout << "Numeric backend: custom BigInt + custom BigFloat\n";
    std::cout << "Runtime: " << std::fixed << std::setprecision(6)
              << elapsed.count() << " seconds\n";

    return elapsed.count();
}

double measure_sequential(unsigned int terms) {
    BigFloat::set_scale(MAX_PRECISION);
    auto start = std::chrono::high_resolution_clock::now();

    BigFloat pi = compute_pi_by_terms_sequential(terms);
    BigFloat sqrt_pi = BigFloat::sqrt(pi);

    auto end = std::chrono::high_resolution_clock::now();

    volatile double check = pi.to_double() + sqrt_pi.to_double();
    (void) check;

    std::chrono::duration<double> elapsed = end - start;
    return elapsed.count();
}

double measure_parallel(unsigned int terms) {
    async_tasks_created = 0;
    BigFloat::set_scale(MAX_PRECISION);
    auto start = std::chrono::high_resolution_clock::now();

    BigFloat pi = compute_pi_by_terms_parallel(terms);
    BigFloat sqrt_pi = BigFloat::sqrt(pi);

    auto end = std::chrono::high_resolution_clock::now();

    volatile double check = pi.to_double() + sqrt_pi.to_double();
    (void) check;

    std::chrono::duration<double> elapsed = end - start;
    return elapsed.count();
}

void run_basic_benchmark() {
    std::vector<unsigned int> test_digits = {50, 100, 250, 500, 1000};

    std::cout << "\nPerformance benchmark for custom BigInt/BigFloat implementation\n\n";
    std::cout << std::left
              << std::setw(12) << "Digits"
              << std::setw(12) << "Terms"
              << std::setw(22) << "Time"
              << "\n";
    std::cout << std::string(46, '-') << "\n";

    for (unsigned int digits : test_digits) {
        if (!is_digit_request_valid(digits)) {
            std::cout << std::left
                      << std::setw(12) << digits
                      << std::setw(12) << "N/A"
                      << std::setw(22) << "Too high"
                      << "\n";
            continue;
        }

        unsigned int terms = estimate_terms_for_digits(digits);
        double time = measure_sequential(terms);

        std::cout << std::left
                  << std::setw(12) << digits
                  << std::setw(12) << terms
                  << std::setw(22) << std::fixed << std::setprecision(6) << time
                  << "\n";
    }
}

void run_parallel_benchmark() {
    std::vector<unsigned int> test_digits = {100, 250, 500, 1000};

    unsigned int hardware_threads = std::thread::hardware_concurrency();
    unsigned int parallel_depth = get_default_parallel_depth();

    std::cout << "\nAdvanced benchmark: sequential vs parallel binary splitting\n";
    std::cout << "Hardware threads detected: " << hardware_threads << "\n";
    std::cout << "Parallel recursion depth: " << parallel_depth << "\n\n";
    std::cout << std::left
              << std::setw(12) << "Digits"
              << std::setw(12) << "Terms"
              << std::setw(18) << "Sequential"
              << std::setw(18) << "Parallel"
              << std::setw(14) << "AsyncTasks"
              << std::setw(12) << "Speedup"
              << "\n";
    std::cout << std::string(86, '-') << "\n";

    for (unsigned int digits : test_digits) {
        if (!is_digit_request_valid(digits)) {
            std::cout << std::left
                      << std::setw(12) << digits
                      << std::setw(12) << "N/A"
                      << std::setw(18) << "Too high"
                      << std::setw(18) << "Too high"
                      << std::setw(14) << "N/A"
                      << std::setw(12) << "N/A"
                      << "\n";
            continue;
        }

        unsigned int terms = estimate_terms_for_digits(digits);
        double sequential_time = measure_sequential(terms);
        double parallel_time = measure_parallel(terms);
        unsigned int tasks = async_tasks_created.load();

        double speedup = sequential_time / parallel_time;

        std::cout << std::left
                  << std::setw(12) << digits
                  << std::setw(12) << terms
                  << std::setw(18) << std::fixed << std::setprecision(6) << sequential_time
                  << std::setw(18) << std::fixed << std::setprecision(6) << parallel_time
                  << std::setw(14) << tasks
                  << std::setw(12) << std::fixed << std::setprecision(3) << speedup
                  << "\n";
    }

    std::cout << "\nAnalysis guide:\n";
    std::cout << "Small digit counts may run slower in parallel because thread creation has overhead.\n";
    std::cout << "Larger inputs can benefit because independent halves of the binary-splitting tree run at the same time.\n";
    std::cout << "Speedup is limited by task overhead, memory allocation, big integer multiplication, and final combination cost.\n";
}

void clear_invalid_input() {
    std::cin.clear();
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
}

int main() {
    std::cout << "Infinite Pi - Chudnovsky Algorithm with Custom BigInt/BigFloat\n";
    std::cout << "Choose mode:\n";
    std::cout << "1. Input number of terms k\n";
    std::cout << "2. Input number of decimal digits\n";
    std::cout << "3. Run basic performance benchmark\n";
    std::cout << "4. Run advanced parallel benchmark\n";
    std::cout << "5. Run all tests\n";
    std::cout << "Mode: ";

    int mode;
    std::cin >> mode;

    if (!std::cin) {
        std::cout << "Invalid input.\n";
        return 1;
    }

    if (mode == 1) {
        unsigned int terms;
        unsigned int digits;

        std::cout << "Enter number of terms k: ";
        std::cin >> terms;

        if (!std::cin || terms == 0) {
            clear_invalid_input();
            std::cout << "Invalid number of terms.\n";
            return 1;
        }

        std::cout << "How many decimal places do you want to print? ";
        std::cin >> digits;

        if (!std::cin || !is_digit_request_valid(digits)) {
            clear_invalid_input();
            std::cout << "Invalid digit request or requested digits are too high.\n";
            std::cout << "Increase MAX_PRECISION in the source code if needed.\n";
            return 1;
        }

        run_single_computation(digits, terms, false);
    } else if (mode == 2) {
        unsigned int digits;

        std::cout << "Enter number of decimal digits: ";
        std::cin >> digits;

        if (!std::cin || !is_digit_request_valid(digits)) {
            clear_invalid_input();
            std::cout << "Invalid digit request or requested digits are too high.\n";
            std::cout << "Increase MAX_PRECISION in the source code if needed.\n";
            return 1;
        }

        unsigned int terms = estimate_terms_for_digits(digits);
        std::cout << "Estimated terms needed: " << terms << "\n";
        run_single_computation(digits, terms, true);
    } else if (mode == 3) {
        run_basic_benchmark();
    } else if (mode == 4) {
        run_parallel_benchmark();
    } else if (mode == 5) {
        std::cout << "\n========== Mode 1 Example: Basic Task ==========\n";
        run_single_computation(50, 4, false);

        std::cout << "\n========== Mode 2 Example: Digit Estimation ==========\n";
        {
            unsigned int digits = 500;
            unsigned int terms = estimate_terms_for_digits(digits);
            std::cout << "Estimated terms needed: " << terms << "\n";
            run_single_computation(digits, terms, true);
        }

        std::cout << "\n========== Mode 3: Basic Performance Benchmark ==========\n";
        run_basic_benchmark();

        std::cout << "\n========== Mode 4: Advanced Parallel Benchmark ==========\n";
        run_parallel_benchmark();
    } else {
        std::cout << "Invalid mode.\n";
        return 1;
    }

    return 0;
}
