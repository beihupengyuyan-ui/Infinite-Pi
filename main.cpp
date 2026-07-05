#include <iostream>
#include <iomanip>
#include <chrono>
#include <cmath>
#include <vector>
#include <limits>
#include <future>
#include <thread>
#include <algorithm>
#include <atomic>

#include <boost/multiprecision/cpp_int.hpp>
#include <boost/multiprecision/cpp_dec_float.hpp>

using boost::multiprecision::cpp_int;

// Maximum decimal precision supported by this program.
// Increase this value if more digits are required.
constexpr int MAX_PRECISION = 1100;

// High-precision decimal floating-point type.
using BigFloat = boost::multiprecision::number<
        boost::multiprecision::cpp_dec_float<MAX_PRECISION>
>;

// This structure stores the integer values used in binary splitting.
struct BSResult {
    cpp_int P;
    cpp_int Q;
    cpp_int T;
};

// This constant is equal to 640320^3 / 24.
// It is used in the binary splitting form of the Chudnovsky algorithm.
const cpp_int C3_OVER_24 = cpp_int("10939058860032000");

// Count how many asynchronous tasks are created during parallel binary splitting.
std::atomic<unsigned int> async_tasks_created{0};

// Recursively computes P, Q, and T for the interval [a, b) using sequential binary splitting.
BSResult binary_split(unsigned int a, unsigned int b) {
    // Base case: the interval contains exactly one Chudnovsky term.
    if (b - a == 1) {
        // Special case for the first term.
        if (a == 0) {
            return {
                    cpp_int(1),
                    cpp_int(1),
                    cpp_int(13591409)
            };
        }

        cpp_int k = a;

        // Compute P(k).
        cpp_int P = (6 * k - 5) * (2 * k - 1) * (6 * k - 1);

        // Compute Q(k).
        cpp_int Q = k * k * k * C3_OVER_24;

        // Compute T(k).
        cpp_int T = P * (13591409 + 545140134 * k);

        // Chudnovsky terms alternate in sign.
        if (a % 2 == 1) {
            T = -T;
        }

        return {P, Q, T};
    }

    // Split the interval into two smaller intervals.
    unsigned int m = (a + b) / 2;

    BSResult left = binary_split(a, m);
    BSResult right = binary_split(m, b);

    BSResult result;

    // Combine the results from the two intervals.
    result.P = left.P * right.P;
    result.Q = left.Q * right.Q;
    result.T = left.T * right.Q + left.P * right.T;

    return result;
}

// Recursively computes P, Q, and T using parallel binary splitting.
// The function only creates new async tasks up to max_depth.
// This avoids creating too many threads for small subproblems.
BSResult binary_split_parallel(
        unsigned int a,
        unsigned int b,
        unsigned int depth,
        unsigned int max_depth,
        unsigned int sequential_threshold
) {
    // For small intervals, the overhead of creating threads is larger than the benefit.
    if (b - a <= sequential_threshold || depth >= max_depth) {
        return binary_split(a, b);
    }

    unsigned int m = (a + b) / 2;

    // Run the left half asynchronously.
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

    // Compute the right half in the current thread.
    BSResult right = binary_split_parallel(
            m,
            b,
            depth + 1,
            max_depth,
            sequential_threshold
    );

    // Wait for the left half.
    BSResult left = left_future.get();

    BSResult result;

    // Combine the results from the two intervals.
    result.P = left.P * right.P;
    result.Q = left.Q * right.Q;
    result.T = left.T * right.Q + left.P * right.T;

    return result;
}

// Computes a reasonable maximum parallel recursion depth from the hardware thread count.
unsigned int get_default_parallel_depth() {
    unsigned int threads = std::thread::hardware_concurrency();

    // If the hardware thread count cannot be detected, use a conservative default.
    if (threads == 0) {
        threads = 4;
    }

    unsigned int depth = 0;
    unsigned int tasks = 1;

    // A binary recursion tree with depth d has about 2^d tasks.
    while (tasks * 2 <= threads) {
        tasks *= 2;
        depth++;
    }

    return std::max(1u, depth);
}

// Computes pi using the Chudnovsky algorithm with sequential binary splitting.
BigFloat compute_pi_by_terms_sequential(unsigned int terms) {
    BSResult result = binary_split(0, terms);

    BigFloat sqrt10005 = sqrt(BigFloat(10005));

    // Final Chudnovsky formula:
    // pi = 426880 * sqrt(10005) * Q / T
    BigFloat numerator = BigFloat(426880) * sqrt10005 * BigFloat(result.Q);
    BigFloat denominator = BigFloat(result.T);

    return numerator / denominator;
}

// Computes pi using the Chudnovsky algorithm with parallel binary splitting.
BigFloat compute_pi_by_terms_parallel(unsigned int terms) {
    unsigned int max_depth = get_default_parallel_depth();

    // This threshold prevents parallel overhead for very small intervals.
    unsigned int sequential_threshold = 8;

    BSResult result = binary_split_parallel(
            0,
            terms,
            0,
            max_depth,
            sequential_threshold
    );

    BigFloat sqrt10005 = sqrt(BigFloat(10005));

    // Final Chudnovsky formula:
    // pi = 426880 * sqrt(10005) * Q / T
    BigFloat numerator = BigFloat(426880) * sqrt10005 * BigFloat(result.Q);
    BigFloat denominator = BigFloat(result.T);

    return numerator / denominator;
}

// Estimates how many Chudnovsky terms are needed for a requested number of digits.
unsigned int estimate_terms_for_digits(unsigned int digits) {
    // Each Chudnovsky term gives approximately 14.18 decimal digits.
    const double digits_per_term = 14.181647462725477;

    // Add a safety margin to make the last printed digits more reliable.
    return static_cast<unsigned int>(std::ceil((digits + 10) / digits_per_term));
}

// Checks whether the requested number of digits is supported by MAX_PRECISION.
bool is_digit_request_valid(unsigned int digits) {
    return digits + 30 < MAX_PRECISION;
}

// Runs one computation and prints pi and sqrt(pi).
double run_single_computation(unsigned int digits, unsigned int terms, bool use_parallel) {
    async_tasks_created = 0;

    auto start = std::chrono::high_resolution_clock::now();

    BigFloat pi;
    if (use_parallel) {
        pi = compute_pi_by_terms_parallel(terms);
    } else {
        pi = compute_pi_by_terms_sequential(terms);
    }

    BigFloat sqrt_pi = sqrt(pi);

    auto end = std::chrono::high_resolution_clock::now();

    std::chrono::duration<double> elapsed = end - start;

    std::cout << "\nComputed pi:\n";
    std::cout << std::fixed << std::setprecision(digits) << pi << "\n";

    std::cout << "\nComputed sqrt(pi):\n";
    std::cout << std::fixed << std::setprecision(digits) << sqrt_pi << "\n";

    std::cout << "\nDigits requested: " << digits << "\n";
    std::cout << "Terms used: " << terms << "\n";

    if (use_parallel) {
        std::cout << "Mode: Parallel binary splitting\n";
        std::cout << "Async tasks created: " << async_tasks_created.load() << "\n";
    } else {
        std::cout << "Mode: Sequential binary splitting\n";
    }

    std::cout << "Runtime: " << std::fixed << std::setprecision(6)
              << elapsed.count() << " seconds\n";

    return elapsed.count();
}

// Measures the runtime of the sequential implementation.
double measure_sequential(unsigned int terms) {
    auto start = std::chrono::high_resolution_clock::now();

    BigFloat pi = compute_pi_by_terms_sequential(terms);
    BigFloat sqrt_pi = sqrt(pi);

    auto end = std::chrono::high_resolution_clock::now();

    // Use the results so that the compiler cannot remove the computation.
    volatile double check = pi.convert_to<double>() + sqrt_pi.convert_to<double>();
    (void) check;

    std::chrono::duration<double> elapsed = end - start;
    return elapsed.count();
}

// Measures the runtime of the parallel implementation.
double measure_parallel(unsigned int terms) {
    async_tasks_created = 0;

    auto start = std::chrono::high_resolution_clock::now();

    BigFloat pi = compute_pi_by_terms_parallel(terms);
    BigFloat sqrt_pi = sqrt(pi);

    auto end = std::chrono::high_resolution_clock::now();

    // Use the results so that the compiler cannot remove the computation.
    volatile double check = pi.convert_to<double>() + sqrt_pi.convert_to<double>();
    (void) check;

    std::chrono::duration<double> elapsed = end - start;
    return elapsed.count();
}

// Runs a benchmark for the Boost C++ implementation.
void run_basic_benchmark() {
    std::vector<unsigned int> test_digits = {50, 100, 250, 500, 1000};

    std::cout << "\nPerformance benchmark for Boost C++ implementation\n\n";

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

// Runs an advanced benchmark comparing sequential and parallel binary splitting.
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
    std::cout << "If the number of digits is small, the parallel version may be slower because thread creation has overhead.\n";
    std::cout << "For larger inputs, parallel binary splitting can be faster because the two halves of the recursion tree can be computed at the same time.\n";
    std::cout << "The speedup is limited by task overhead, memory allocation, big integer multiplication cost, and the final combination step.\n";
}

// Clears invalid input from std::cin.
void clear_invalid_input() {
    std::cin.clear();
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
}

int main() {
    std::cout << "Infinite Pi - Chudnovsky Algorithm with Binary Splitting\n";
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

        // Use parallel binary splitting in digit-estimation mode.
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