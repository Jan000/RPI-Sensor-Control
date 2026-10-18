cmake_minimum_required(VERSION 3.25)

project(destillator
  VERSION 0.3.0
  DESCRIPTION "Temperatur-Monitoring und -Steuerung für den Raspberry Pi"
  LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(DESTILLATOR_BUILD_TESTS "Unit-Tests bauen" ON)
option(DESTILLATOR_WARNINGS_AS_ERRORS "Warnungen als Fehler behandeln" OFF)

include(GNUInstallDirs)
include(cmake/CompilerWarnings.cmake)

find_package(PkgConfig REQUIRED)

# 64-Bit-Atomics brauchen auf manchen Zielen (Raspbian/ARMv6) libatomic.
include(CheckCXXSourceCompiles)
check_cxx_source_compiles([[
  #include <atomic>
  #include <cstdint>
  int main() { std::atomic<std::int64_t> a{0}; return static_cast<int>(a.fetch_add(1)); }
]] DESTILLATOR_ATOMIC64_WITHOUT_LIB)
find_package(Threads REQUIRED)
find_package(nlohmann_json 3.11 REQUIRED)
find_package(tomlplusplus 3 REQUIRED)
find_package(SQLiteCpp REQUIRED)
find_package(CURL REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(spdlog REQUIRED)
find_package(CLI11 REQUIRED)
find_package(Drogon REQUIRED)
pkg_check_modules(GPIOD REQUIRED IMPORTED_TARGET libgpiodcxx>=2.0)
pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)

add_subdirectory(src)

if(DESTILLATOR_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

include(cmake/Packaging.cmake)
