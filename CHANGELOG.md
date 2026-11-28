# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## Development tooling 2026-11-28

The library, its version and the recipe revision do not change.

### Changed

- `make conan-create` creates the conan package, the same target name as in
  BayesNet, mdlp, folding and PyClassifiers. `make conan-build` stays as an
  alias. `make conan-upload` uploads it to the Cimmeria remote, as before.

## [2.0.0] 2026-08-13 Major Release

### Added

- Modular header layout under `include/ArffFiles/`: `ArffEncoder.hpp`,
  `ArffData.hpp`, `ArffFilesImpl.hpp`, and the `ArffFiles.hpp` umbrella header.
- `ArffEncoder` class: standalone, reusable categorical label encoder.
- `ArffData` class with the `DataLayout` enum, allowing the in-memory feature
  matrix to be stored feature-major (`X[feature][sample]`, the default) or
  sample-major (`X[sample][feature]`).
- `getData()` accessor returning the feature matrix as a sample-major copy
  regardless of the configured layout.
- Fluent loading helpers: `withClassLast()`, `withClassFirst()`,
  `withClassNamed()`; `load()` overloads now return `*this`.
- `const char*` overloads for `load()`/`summary()` so string literals no longer
  bind to the `bool classLast` overload.
- `getMissingValueLines()` and `ArffSummary::numMissingValueLines`: how many data
  rows were dropped for holding an unquoted `?`. The data section held
  `getSize() + getMissingValueLines()` rows.
- Case-insensitive ARFF keywords: `@Attribute` is now recognised alongside
  `@attribute` and `@ATTRIBUTE`, and the keyword must start the line instead of
  merely appearing somewhere in it.
- The scalar type of the feature matrix is a template parameter:
  `BasicArffFiles<T>` / `BasicArffData<T>`, with `ArffFiles`/`ArffData` aliasing
  the `float` instantiation and `ArffFilesD`/`ArffDataD` the `double` one. The
  choice is made at compile time, so nothing is dispatched at runtime.
- `BasicArffData::initialize(numFeatures, layout)`, `appendSample()` and
  `reserveSamples()` for filling the matrix row by row.
- Sparse ARFF rows (`{0 5.0, 3 b}`) are read as ordinary samples, mixable with
  dense rows in the same file. Omitted entries take the value the ARFF
  specification prescribes: zero for a numeric attribute, the first declared
  value for a nominal one. `summary()` counts them too.
- Configurable resource limits: `ResourceLimits` plus `setLimits()`/`getLimits()`
  replace the hard-coded ceilings, which stay as the defaults. Loading a
  legitimately large dataset no longer means recompiling.
- `setUseDeclaredStates()` seeds a categorical attribute's codes from its
  `{a,b,c}` declaration rather than from the order values appear in, so codes are
  stable across files sharing a header and a declared-but-unused value still
  shows up in `getStates()`. Off by default, since it changes the codes.
- `probeScalar(file, maxRows = 1000)` reports whether a file needs `float` or
  `double`, sampling the first rows. It tests the only thing that matters —
  whether a float reproduces the decimal the file wrote — instead of counting
  decimal places, and never decides anything on its own. Its answer does not
  depend on the toolchain: the round-trip is checked by re-printing the value to
  the precision the file used, which needs no `std::to_chars`.
- `parseNominalValues()`, a public static helper returning the values listed in a
  `{a,b,c}` declaration.

### Changed (breaking)

- All public types now live in the `ArffFiles` namespace; the reader is
  `ArffFiles::ArffFiles`.
- Include path changed from `#include "ArffFiles.hpp"` to
  `#include "ArffFiles/ArffFiles.hpp"`.
- Feature storage and label factorization are delegated to `ArffData` and
  `ArffEncoder`; parsing behaviour and outputs are unchanged from 1.2.1.
- `getX()` and `moveX()` throw `std::logic_error` when the data was loaded with
  `DataLayout::SampleMajor`, where the feature-major matrix is never populated.
  They previously returned an empty vector with no indication of the problem.
- `summary()` now rejects duplicate attribute names, as `load()` always did, so
  both entry points accept the same files.
- `ArffSummary::classLabels` is in first-appearance order (matching the codes in
  `getY()` and the labels in `getLabels()`) instead of alphabetical, and applies
  the same `"Class <n>"` renaming to all-digit labels that `load()` does.
- `split()` is now a static member, as its documentation already claimed.
- `getLabels()` returns an empty vector when nothing has been loaded instead of
  throwing `std::out_of_range` from `std::map::at`.
- The data section is now streamed straight into the feature matrix instead of
  being buffered as text and then converted. Loading `adult.arff` (5.7 MB) peaks
  at 6.6 MiB instead of 21.8 MiB and takes 46 ms instead of 84 ms.
- The header parser stops at the first data row, matching what `summary()`
  already did. An `@attribute` declared *after* the data starts is no longer
  picked up.
- Numeric values are converted with `std::from_chars` where the standard library
  provides it, falling back to a classic-locale stream where it does not. Parsing
  no longer depends on the process locale, and trailing garbage is rejected:
  `1.2abc` used to load as `1.2`, and is now an "Invalid numeric value" error.

### Fixed

- The `CodeCoverage` CMake module is only included when `CODE_COVERAGE=ON`. It
  aborts the configure when `gcov` is missing, so including it unconditionally
  broke every build on a toolchain without gcov — a clang-only image, say —
  whether or not coverage had been asked for.
- `moveX()` and `moveY()` are independent again: `moveX()` used to move the
  labels out along with the features and discard them, so a following `moveY()`
  returned an empty vector. This was a regression against 1.2.x.
- `ArffEncoder::getLabels()` is no longer marked `noexcept`, since it copies a
  vector of strings and can therefore throw.

### Removed

- The old `TECHNICAL_REPORT.md`, which described version 1.1.0; rewritten from
  scratch for 2.0.0 with the current architecture, measured figures, known
  limitations and a roadmap.
- Unreachable validation code: the duplicated "No attributes found in file" and
  "Class attribute name cannot be empty" checks in `load()` (both already
  enforced by `loadCommon()`), the negative-label-index and
  "Too many feature values" guards in `generateDataset()` (both ruled out by
  checks made earlier in the same call), the class-name skip in
  `preprocessDataset()`, and the post-`canonical()` path-traversal check (any
  `..` is rejected before it, and `canonical()` cannot produce one).
- The unused `labelIndex` parameter of `preprocessDataset()`.
- `getLines()` and `moveLines()`, along with the raw-text buffer behind them.
  The reader no longer keeps the file's text after parsing it. No consumer in
  the ecosystem (Platform, BayesNet, PyClassifiers) called either.
- The sample-count branch of `validateResourceLimits()`, now that rows are
  counted as they stream and the limit is enforced there.

### Internal

- 100% line coverage on the three library headers, up from 96.2%, with no
  exclusion markers left in the code.
- `make coverage` asks lcov for `--filter brace,region`: naming `region`
  explicitly is required because lcov drops it from the defaults as soon as
  `--filter` is given, and it is the filter that honours `LCOV_EXCL_*` markers.
- Verified on Linux as well as macOS: GCC 14 and Clang 19 over libstdc++ build
  the suite with no warnings under `-Wall -Wextra -Wpedantic` and pass all 952
  assertions, including under an `es_ES.UTF-8` locale; GCC 10, whose libstdc++
  has no floating-point `from_chars`, exercises the stream fallback and agrees
  with the others; and `conan create` plus a `find_package` consumer works
  end to end.
- Conan packaging updated to export the modular `include/` tree; the version is
  no longer hard-coded in `conanfile.py` — `set_version()` reads it from the
  `project()` call in `CMakeLists.txt`, the single source of truth.
- `make conan-upload` target to push the created package to the Cimmeria remote,
  matching the *folding* and *fimdlp* Makefiles.
- `config.h.in` restored to a CMake template so the version is generated from
  `PROJECT_VERSION` in a single place.
- Includes every change released in 1.2.2 (see below).

## [1.2.2] 2026-08-11 Makefile Help Improvements

### Added

- Library name, version and description header in the `make help` output, matching the *folding* and *fimdlp* Makefiles

### Fixed

- `make help` no longer lists comment lines containing `##` as if they were tasks
- Wrong library name (*Folding*) in the `make build` message

## [1.2.1] 2025-07-15 Bug Fixes and Improvements

### Added

- Library version from CMake projecto to `ArffFiles.hpp`
- Library `catch2` as a conan test requirement
- Install target for CMake

## [1.2.0] 2025-06-27 Refactoring and Improvements

### Added

- Claude TECHNICAL_REPORT.md for detailed analysis
- Claude CLAUDE.md for AI engine usage
- Method summary that returns the number of features, samples, and classes without loading the data
- Check for file size before loading to prevent memory issues
- Check for number of samples and features before loading to prevent memory issues
- Check for number of classes before loading to prevent memory issues

### Internal

- Refactored code to improve readability and maintainability
- Improved error handling with exceptions
- Actions to build and upload the conan package to Cimmeria
- Eliminate redundant memory allocations and enhance memory usage
- Enhance error handling with exceptions
- Change `getSize` return type to `size_t` for better compatibility with standard library containers
- Implement move semantics for better performance


## [1.1.0] 2024-07-24 String Values in Features

### Added

- Allow string values in features
- Library logo

### Fixed

- Fixed bug in numeric attributes states

### Removed

- Catch2 git submodule
- iostream include

## [1.0.0] 2024-05-21 Initial Release

### Added

- Read Arff Files with last or first column as target
- Read Arff Files with determined target column
- Return X with a vector of vectors of dimensions (n_features, n_samples), this way each feature is a vector
- The class values a factorized to integers (factorize method can be used to factorize any vector of strings)
- Return y as a vector of integers
- Values marked as ? are replaced with -1
- Can return the original lines read as a vector of strings
- Can return the className and the classType
- Can return the features as a vector of strings (exluding the target)
