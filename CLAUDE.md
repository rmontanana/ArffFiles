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

**Current coverage: ~95% lines.** The remaining uncovered lines are unreachable
by design and are intentionally left untested (no `LCOV_EXCL` markers, by
project decision):
- **Exception-cleanup landing pads** on the closing `}` of value-returning
  functions (`trim`, `getData`, `ArffEncoder::encode`) — emitted by the
  compiler, not reachable without throwing mid-function.
- **Redundant defensive guards** already enforced upstream — e.g. the
  "No attributes found" / empty-class-name throws inside `load()` (caught first
  by `loadCommon`), the `feature == className_` `continue` (the class column is
  removed before `preprocessDataset`), and the `numSamples == 0` /
  `labelIndex < 0` / "Too many feature values" checks in `generateDataset`.
- **Resource/filesystem safety paths** that need impractical inputs — files
  >100 MB, >1,000,000 samples, and the `std::filesystem::filesystem_error`
  `catch` blocks. The >10,000 feature limit *is* covered by a generated test.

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