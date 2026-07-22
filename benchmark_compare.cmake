cmake_minimum_required(VERSION 3.20)

foreach(required_variable CUSTOM_EXE REFERENCE_EXE OUTPUT_CSV REPETITIONS)
    if(NOT DEFINED ${required_variable})
        message(FATAL_ERROR "Missing -D${required_variable}=...")
    endif()
endforeach()

# Make MinGW and dynamically linked vcpkg DLLs available to both executables.
# This changes only the environment of this benchmark process and its children.
if(WIN32)
    if(DEFINED COMPILER_RUNTIME_DIR AND EXISTS "${COMPILER_RUNTIME_DIR}")
        set(ENV{PATH} "${COMPILER_RUNTIME_DIR};$ENV{PATH}")
    endif()
    if(DEFINED REFERENCE_RUNTIME_DIR AND EXISTS "${REFERENCE_RUNTIME_DIR}")
        set(ENV{PATH} "${REFERENCE_RUNTIME_DIR};$ENV{PATH}")
    endif()
endif()

function(format_fixed value decimal_places output_variable)
    set(divisor 1)
    foreach(_ RANGE 1 ${decimal_places})
        math(EXPR divisor "${divisor} * 10")
    endforeach()
    math(EXPR whole "${value} / ${divisor}")
    math(EXPR fraction "${value} % ${divisor}")
    set(fraction_text "${fraction}")
    string(LENGTH "${fraction_text}" fraction_length)
    while(fraction_length LESS decimal_places)
        set(fraction_text "0${fraction_text}")
        string(LENGTH "${fraction_text}" fraction_length)
    endwhile()
    set(${output_variable} "${whole}.${fraction_text}" PARENT_SCOPE)
endfunction()

function(run_checked)
    execute_process(
        COMMAND ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_QUIET
        ERROR_QUIET)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Command failed (${result}): ${ARGN}")
    endif()
endfunction()

function(measure_median output_variable)
    run_checked(${ARGN})
    set(samples "")
    foreach(_ RANGE 1 ${REPETITIONS})
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E time ${ARGN}
            RESULT_VARIABLE result
            OUTPUT_VARIABLE timing_stdout
            ERROR_VARIABLE timing_stderr)
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "Timed command failed (${result}): ${ARGN}")
        endif()
        set(timing_text "${timing_stdout}\n${timing_stderr}")
        string(REGEX MATCH
            "Elapsed time \\(seconds\\): ([0-9]+)\\.([0-9]+)"
            timing_match "${timing_text}")
        if(NOT timing_match)
            message(FATAL_ERROR "Could not parse CMake timer output: ${timing_text}")
        endif()
        set(seconds_part "${CMAKE_MATCH_1}")
        set(fraction_part "${CMAKE_MATCH_2}0000000")
        string(SUBSTRING "${fraction_part}" 0 7 fraction_part)
        math(EXPR ticks "${seconds_part} * 10000000 + ${fraction_part}")
        list(APPEND samples "${ticks}")
    endforeach()
    list(SORT samples COMPARE NATURAL ORDER ASCENDING)
    list(LENGTH samples sample_count)
    math(EXPR middle "${sample_count} / 2")
    list(GET samples ${middle} median)
    set(${output_variable} "${median}" PARENT_SCOPE)
endfunction()

function(verify_digits digits output_variable)
    # gmp-chudnovsky rounds its last printed digit, while InfinitePi prints
    # the requested decimal expansion by truncation.  Ask the reference for
    # guard digits and compare only the originally requested prefix so a
    # rounding-only difference at the final digit is not reported as wrong.
    math(EXPR reference_digits_requested "${digits} + 10")
    execute_process(
        COMMAND "${CUSTOM_EXE}" --pi "${digits}" 1
        RESULT_VARIABLE custom_result
        OUTPUT_VARIABLE custom_output
        ERROR_VARIABLE custom_error)
    execute_process(
        COMMAND "${REFERENCE_EXE}" "${reference_digits_requested}" 1
        RESULT_VARIABLE reference_result
        OUTPUT_VARIABLE reference_output
        ERROR_VARIABLE reference_error)
    if(NOT custom_result EQUAL 0 OR NOT reference_result EQUAL 0)
        message(FATAL_ERROR
            "Correctness run failed. Custom: ${custom_error}; GMP: ${reference_error}")
    endif()

    string(STRIP "${custom_output}" custom_pi)
    string(REPLACE "." "" custom_digits "${custom_pi}")
    set(reference_text "${reference_output}\n${reference_error}")
    string(REGEX MATCH "0\\.([0-9]+)[eE]\\+?1" reference_match "${reference_text}")
    if(NOT reference_match)
        message(FATAL_ERROR "Could not find pi in gmp-chudnovsky output")
    endif()
    set(reference_digits "${CMAKE_MATCH_1}")
    math(EXPR required_length "${digits} + 1")
    string(SUBSTRING "${custom_digits}" 0 ${required_length} custom_prefix)
    string(SUBSTRING "${reference_digits}" 0 ${required_length} reference_prefix)
    if(custom_prefix STREQUAL reference_prefix)
        set(${output_variable} "true" PARENT_SCOPE)
    else()
        set(${output_variable} "false" PARENT_SCOPE)
    endif()
endfunction()

set(digit_values 100 500 1000)
file(WRITE "${OUTPUT_CSV}"
    "digits,custom_seconds,gmp_seconds,gmp_speedup,digits_match\n")

message("Median of ${REPETITIONS} measured runs after one warm-up")
message("Digits | Custom(s) | GMP(s) | GMP speedup | Digits match")

set(all_digits_match true)
foreach(digits IN LISTS digit_values)
    measure_median(custom_ticks "${CUSTOM_EXE}" --benchmark-run "${digits}" 1)
    measure_median(gmp_ticks "${REFERENCE_EXE}" "${digits}" 0)
    verify_digits("${digits}" digits_match)

    if(gmp_ticks EQUAL 0)
        set(gmp_ticks 1)
    endif()
    math(EXPR speedup_milli "${custom_ticks} * 1000 / ${gmp_ticks}")
    format_fixed(${custom_ticks} 7 custom_seconds)
    format_fixed(${gmp_ticks} 7 gmp_seconds)
    format_fixed(${speedup_milli} 3 speedup)

    message("${digits} | ${custom_seconds} | ${gmp_seconds} | ${speedup}x | ${digits_match}")
    file(APPEND "${OUTPUT_CSV}"
        "${digits},${custom_seconds},${gmp_seconds},${speedup},${digits_match}\n")
    if(NOT digits_match)
        set(all_digits_match false)
    endif()
endforeach()

message("\nAnalysis:")
message("- GMP uses optimized limb arithmetic and advanced multiplication algorithms.")
message("- The custom BigInt uses schoolbook multiplication, general division, and more allocations.")
message("- Small cases include process startup and timer noise; larger cases are more representative.")
message("- CSV results: ${OUTPUT_CSV}")

if(NOT all_digits_match)
    message(FATAL_ERROR "At least one requested pi prefix did not match GMP")
endif()
