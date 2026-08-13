# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

ArffFiles is a header-only C++ library for reading ARFF (Attribute-Relation File Format) files and converting them into STL vectors. The library handles both numeric and categorical features, automatically factorizing categorical attributes.

## Build System

This project uses CMake with Conan for package management:
- **CMake**: Primary build system (requires CMake 3.20+)
- **Conan**: Package management for dependencies
- **Makefile**: Convenience wrapper for common tasks

## Common Development Commands

### Building and Testing
```bash
# Build and run tests (recommended)
make build && make test

# Alternative manual build process
mkdir build_debug
cmake -S . -B build_debug -D CMAKE_BUILD_TYPE=Debug -D ENABLE_TESTING=ON -D CODE_COVERAGE=ON
cmake --build build_debug -t unit_tests_arffFiles -j 16
cd build_debug/tests && ./unit_tests_arffFiles
```

### Testing Options
```bash
# Run tests with verbose output
make test opt="-s"

# Clean test artifacts
make clean
```

### Code Coverage
Run `make coverage` (sets `-D CODE_COVERAGE=ON -D ENABLE_TESTING=ON`, runs the
tests, and prints a per-file line-coverage table computed directly from the
`.info` file). The test executable links the `ArffFiles` interface target so the
header-only code is instrumented.

> **Note on the `lcov --list` discrepancy:** lcov 2.0-1 (the version on this
> machine) miscomputes the `--list` rate/columns, so `make coverage` derives the
> numbers straight from the `LH`/`LF` records in the filtered `.info` instead.
> `lcov --summary` agrees with this table; `lcov --list` does not — don't trust
> the latter on lcov 2.0.

**Current coverage: 100% lines** on all three library headers (measured on
Linux/GCC 15.3.1; the 2.0.0 figures in `TECHNICAL_REPORT.md` were measured on
macOS/AppleClang). Two mechanisms keep it there, and both must be preserved when
adding code:

- `--filter brace` in the `make coverage` recipe drops lines holding nothing but
  a closing `}`. Clang attributes a function's exception landing pad to its
  final `}`, and no test can execute that block, so without the filter every
  value-returning function (`trim`, `getData`, `ArffEncoder::encode`, …) would
  leave a permanently uncovered line.
- `--filter region` honours `LCOV_EXCL_*` markers. There is exactly one in the
  tree: `ArffFilesImpl.hpp`'s `detail::shortest` fallback, reachable only on a
  toolchain lacking floating-point `std::to_chars`.

**Redundant defensive guards are a coverage liability, not free safety.** A
guard already enforced by every caller is dead code that GCC reports as
uncovered while Clang may fold it into the preceding `if` — so it also makes the
two platforms disagree. `validateFilePath` used to re-check `fileName.empty()`
after all five public entry points had already rejected it; the check was
removed rather than excluded. Prefer deleting such a guard over marking it.

The paths that *look* untestable are covered by real tests: the resource limits
(>100 MB files, >1,000,000 samples, >10,000 features) via injected `limits_`
values and generated inputs, and the `std::filesystem::filesystem_error` `catch`
blocks.

## Architecture

### Core Components

**Modular header-only library** under `include/ArffFiles/` (all in namespace `ArffFiles`):
- `ArffFiles.hpp` — umbrella header that includes the three components below.
- `ArffEncoder.hpp` — `ArffEncoder`, the categorical label factorizer.
- `ArffData.hpp` — `ArffData` storage plus the `DataLayout` enum (FeatureMajor / SampleMajor).
- `ArffFilesImpl.hpp` — `ArffFiles`, the reader, and the `ArffSummary` struct.

The generated `arffFiles_config.h` (from `config/config.h.in`) carries the version macros and `arffFiles_data_path`.

**Main Class**: `ArffFiles::ArffFiles`
- Header-only design for easy integration
- Delegates storage to `ArffData` and label encoding to `ArffEncoder`
- Automatically determines numeric vs categorical features
- Supports flexible class attribute positioning and selectable memory layout

### Key Methods
- `load(fileName, classLast=true)`: Load with class attribute at end/beginning
- `load(fileName, className)`: Load with specific named class attribute
- `getX()`: Returns feature vectors as `std::vector<std::vector<float>>`
- `getY()`: Returns labels as `std::vector<int>`
- `getNumericAttributes()`: Returns feature type mapping

### Data Processing Pipeline
1. **File Parsing**: Reads ARFF format, extracts attributes and data
2. **Feature Detection**: Automatically identifies numeric vs categorical attributes
3. **Preprocessing**: Handles missing values (lines with '?' are skipped)
4. **Factorization**: Converts categorical features to numeric codes
5. **Dataset Generation**: Creates final X (features) and y (labels) vectors

### Dependencies
- **Catch2**: Testing framework (fetched via CMake FetchContent)
- **Standard Library**: Uses STL containers (vector, map, string)
- **C++17**: Minimum required standard

### Test Structure
- Tests located in `tests/` directory
- Sample ARFF files in `tests/data/`
- Single test executable: `unit_tests_arffFiles`
- Uses Catch2 v3.3.2 for test framework

### Conan Integration
The project includes a `conanfile.py` that:
- Automatically extracts version from CMakeLists.txt
- Packages as a header-only library
- Exports the modular `include/` tree plus the generated config header