cmake_minimum_required(VERSION 3.20)

# vcpkg's MinGW triplet discovers its internal compiler from PATH. On Windows,
# GMP's Unix build scripts cannot handle a compiler whose real installation
# path contains spaces. Prefer a relocatable, no-space MinGW copy when present.
set(INFINITE_PI_LOCAL_MINGW "$ENV{USERPROFILE}/MinGW/bin")
if(CMAKE_HOST_WIN32 AND EXISTS "${INFINITE_PI_LOCAL_MINGW}/gcc.exe")
    set(CMAKE_C_COMPILER
        "${INFINITE_PI_LOCAL_MINGW}/gcc.exe" CACHE FILEPATH "C compiler" FORCE)
    set(CMAKE_CXX_COMPILER
        "${INFINITE_PI_LOCAL_MINGW}/g++.exe" CACHE FILEPATH "C++ compiler" FORCE)
    set(VCPKG_OVERLAY_TRIPLETS
        "${CMAKE_CURRENT_LIST_DIR}/triplets" CACHE STRING "Project vcpkg triplets" FORCE)
    set(VCPKG_TARGET_TRIPLET
        "x64-mingw-dynamic-infinitepi" CACHE STRING "vcpkg target triplet" FORCE)
endif()

if(CMAKE_HOST_WIN32 AND DEFINED CMAKE_C_COMPILER)
    get_filename_component(INFINITE_PI_COMPILER_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
    set(ENV{PATH} "${INFINITE_PI_COMPILER_DIR};$ENV{PATH}")

    # The copied CLion MinGW compiler starts cc1/cc1plus as child processes.
    # Those programs need DLLs from the compiler's bin directory, but CLion's
    # Ninja build does not inherit the PATH changed during CMake configure.
    # Use a tiny launcher for every compile and link command so clean rebuilds
    # work without requiring a global user PATH change.
    set(INFINITE_PI_MINGW_LAUNCHER
        "${CMAKE_BINARY_DIR}/run-with-mingw-path.cmd")
    file(WRITE "${INFINITE_PI_MINGW_LAUNCHER}"
        "@echo off\r\n"
        "set \"PATH=${INFINITE_PI_COMPILER_DIR};%PATH%\"\r\n"
        "%*\r\n")
    set(CMAKE_C_COMPILER_LAUNCHER "${INFINITE_PI_MINGW_LAUNCHER}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${INFINITE_PI_MINGW_LAUNCHER}")
    set(CMAKE_C_LINKER_LAUNCHER "${INFINITE_PI_MINGW_LAUNCHER}")
    set(CMAKE_CXX_LINKER_LAUNCHER "${INFINITE_PI_MINGW_LAUNCHER}")
endif()

project(InfinitePi)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_C_STANDARD 99)

find_package(Threads REQUIRED)

add_executable(InfinitePi main.cpp)

target_link_libraries(InfinitePi PRIVATE Threads::Threads)

function(deploy_local_mingw_runtime target_name)
    if(WIN32 AND MINGW AND DEFINED INFINITE_PI_COMPILER_DIR)
        foreach(runtime_dll
                libstdc++-6.dll
                libgcc_s_seh-1.dll
                libwinpthread-1.dll)
            if(EXISTS "${INFINITE_PI_COMPILER_DIR}/${runtime_dll}")
                add_custom_command(TARGET ${target_name} POST_BUILD
                    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                            "${INFINITE_PI_COMPILER_DIR}/${runtime_dll}"
                            "$<TARGET_FILE_DIR:${target_name}>"
                    VERBATIM)
            endif()
        endforeach()
    endif()
endfunction()

deploy_local_mingw_runtime(InfinitePi)

include(CTest)
if(BUILD_TESTING)
    add_test(NAME pi_50_digits COMMAND InfinitePi --pi 50 1)
    set_tests_properties(pi_50_digits PROPERTIES
        PASS_REGULAR_EXPRESSION "3\\.14159265358979323846264338327950288419716939937510")

    add_test(NAME digits_above_old_limit COMMAND InfinitePi --pi 1080 1)
    set_tests_properties(digits_above_old_limit PROPERTIES
        PASS_REGULAR_EXPRESSION "3\\.141592653589793238462643383279")

    add_test(NAME reject_negative_digits COMMAND InfinitePi --pi -1 1)
    set_tests_properties(reject_negative_digits PROPERTIES WILL_FAIL TRUE)
endif()

option(BUILD_REFERENCE "Download and build the GMP Chudnovsky reference implementation" OFF)

set(REFERENCE_SOURCE_URL
    "https://gmplib.org/download/misc/gmp-chudnovsky.c")

if(BUILD_REFERENCE)
    set(REFERENCE_DIR "${CMAKE_BINARY_DIR}/reference")
    set(REFERENCE_SOURCE "${REFERENCE_DIR}/gmp-chudnovsky.c")

    file(MAKE_DIRECTORY "${REFERENCE_DIR}")

    if(NOT EXISTS "${REFERENCE_SOURCE}")
        message(STATUS "Downloading GMP Chudnovsky reference implementation")
        file(DOWNLOAD
            "${REFERENCE_SOURCE_URL}"
            "${REFERENCE_SOURCE}"
            STATUS DOWNLOAD_STATUS
            TLS_VERIFY ON
            SHOW_PROGRESS)

        list(GET DOWNLOAD_STATUS 0 DOWNLOAD_CODE)
        list(GET DOWNLOAD_STATUS 1 DOWNLOAD_MESSAGE)

        if(NOT DOWNLOAD_CODE EQUAL 0)
            file(REMOVE "${REFERENCE_SOURCE}")
            message(FATAL_ERROR
                "Failed to download gmp-chudnovsky.c from ${REFERENCE_SOURCE_URL}: "
                "${DOWNLOAD_MESSAGE}")
        endif()
    endif()

    add_executable(gmp-chudnovsky "${REFERENCE_SOURCE}")
    deploy_local_mingw_runtime(gmp-chudnovsky)

    # The official reference selects getrusage() on unknown platforms.
    # MinGW has no sys/resource.h; USG selects its portable clock() fallback.
    if(WIN32 AND MINGW)
        target_compile_definitions(gmp-chudnovsky PRIVATE USG)
    endif()

    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(GMP_PKG QUIET IMPORTED_TARGET gmp)
    endif()

    if(GMP_PKG_FOUND)
        target_link_libraries(gmp-chudnovsky PRIVATE PkgConfig::GMP_PKG)
    else()
        find_path(GMP_INCLUDE_DIR NAMES gmp.h)
        find_library(GMP_LIBRARY NAMES gmp libgmp)

        if(NOT GMP_INCLUDE_DIR OR NOT GMP_LIBRARY)
            message(FATAL_ERROR
                "BUILD_REFERENCE downloaded gmp-chudnovsky.c, but GMP was not found. "
                "This project includes a vcpkg 'reference' feature with the gmp dependency. "
                "In CLion, use the vcpkg toolchain file and configure with "
                "-DBUILD_REFERENCE=ON -DVCPKG_MANIFEST_FEATURES=reference "
                "-DVCPKG_TARGET_TRIPLET=x64-mingw-dynamic, then reload CMake.")
        endif()

        target_include_directories(gmp-chudnovsky PRIVATE "${GMP_INCLUDE_DIR}")
        target_link_libraries(gmp-chudnovsky PRIVATE "${GMP_LIBRARY}")
    endif()

    if(NOT MSVC)
        target_link_libraries(gmp-chudnovsky PRIVATE m)
    endif()

    add_custom_target(compare-gmp
        COMMAND "${CMAKE_COMMAND}"
                -DCUSTOM_EXE="$<TARGET_FILE:InfinitePi>"
                -DREFERENCE_EXE="$<TARGET_FILE:gmp-chudnovsky>"
                -DCOMPILER_RUNTIME_DIR="${INFINITE_PI_COMPILER_DIR}"
                -DREFERENCE_RUNTIME_DIR="${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin"
                -DOUTPUT_CSV="${CMAKE_BINARY_DIR}/gmp-comparison.csv"
                -DREPETITIONS=5
                -P "${CMAKE_CURRENT_SOURCE_DIR}/benchmark_compare.cmake"
        DEPENDS InfinitePi gmp-chudnovsky
        USES_TERMINAL
        COMMENT "Benchmarking the custom implementation against gmp-chudnovsky")
endif()
