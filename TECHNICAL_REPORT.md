# ArffFiles 2.0.0 — Technical Report

**Scope**: state of the `release/2.0.0` branch as of 2026-08-12
**Library**: header-only C++17 ARFF reader
**Status**: feature complete, tests green, package builds and is consumable

---

## 1. What 2.0.0 is

Version 2.0.0 splits the single 822-line `ArffFiles.hpp` of the 1.x series into
four headers under `include/ArffFiles/`, puts every public type in an
`ArffFiles` namespace, and makes the in-memory layout of the feature matrix
selectable. Parsing behaviour is otherwise the same as 1.2.x: the reader still
produces a float feature matrix and an integer label vector, still factorizes
categorical attributes in order of first appearance, and still drops rows that
carry a missing value.

| | 1.2.2 | 2.0.0 |
|---|---|---|
| Headers | 1 file, 822 lines | 4 files, 1104 lines |
| Namespace | none | `ArffFiles` |
| Include | `"ArffFiles.hpp"` | `"ArffFiles/ArffFiles.hpp"` |
| Feature matrix layout | feature-major only | feature-major or sample-major |
| Test cases / assertions | 23 / 249 | 35 / 278 |
| Line coverage | 96.2% | 100.0% |

### Module map

| Header | Lines | Responsibility |
|---|---|---|
| `ArffFiles/ArffFiles.hpp` | 21 | Umbrella header; includes the other three |
| `ArffFiles/ArffEncoder.hpp` | 110 | Categorical label ↔ integer code mapping |
| `ArffFiles/ArffData.hpp` | 187 | Feature matrix + labels, layout-aware storage |
| `ArffFiles/ArffFilesImpl.hpp` | 786 | Parsing, validation, factorization, summary |

`ArffEncoder` and `ArffData` have no dependency on the reader and can be used on
their own. `ArffFilesImpl.hpp` depends on both plus the generated
`arffFiles_config.h`, which carries `ARFFLIB_VERSION`.

### Load pipeline

1. **Validate the path** — reject empty, `..`, control characters, over 4096 chars.
2. **Validate resources (pre-read)** — reject a file over `DEFAULT_MAX_FILE_SIZE`.
3. **Parse** — read `@attribute` declarations (case-insensitive, anchored at the
   start of the line), reject empty and duplicate names and empty types; collect
   data rows, skipping comments, `@` directives, sparse `{...}` rows, and rows
   with an unquoted `?` (counted in `getMissingValueLines()`).
4. **Validate resources (post-read)** — reject over `DEFAULT_MAX_SAMPLES` rows or
   `DEFAULT_MAX_FEATURES` attributes.
5. **Split off the class** — last, first, or by name; the rest are features.
6. **Classify features** — `REAL`/`INTEGER`/`NUMERIC` are numeric, everything else
   categorical.
7. **Build the dataset** — parse numerics with `std::stof`, factorize categoricals
   and the class through `ArffEncoder`, write into the requested layout.

---

## 2. Public API

**Loading** — four `load()` overloads (class last/first, class by name, `const
char*`, explicit layout) plus the fluent `withClassLast()`, `withClassFirst()`,
`withClassNamed()`. All return `*this`.

**Summary without loading** — four static `summary()` overloads returning
`ArffSummary` (`numSamples`, `numFeatures`, `numClasses`,
`numMissingValueLines`, `className`, `classType`, `classLabels`, `featureInfo`).
It scans the file without building the matrix.

**Accessors** — `getX()`, `getY()`, `getData()`, `getLines()`, `getSize()`,
`getMissingValueLines()`, `getNumFeatures()`, `getClassName()`, `getClassType()`,
`getStates()`, `getLabels()`, `getNumericAttributes()`, `getAttributes()`,
`getLayout()`, `version()`.

**Move-out accessors** — `moveX()`, `moveY()`, `moveLines()`, `moveStates()`,
`moveAttributes()`, `moveNumericAttributes()`. Independent of one another.

**Static string helpers** — `trim()`, `split()`, `stateLabel()`.

### Error contract

`std::invalid_argument` signals a problem with the file or the arguments:
unreadable path, no attributes, duplicate attribute name, empty attribute name
or type, no data rows, wrong token count on a row, unparseable numeric, empty
class label, class name not found, resource limit exceeded.

`std::logic_error` signals misuse of the API: calling `getX()` or `moveX()` on
data loaded with `DataLayout::SampleMajor`, where the feature-major matrix is
never populated.

`ArffEncoder::getLabelAt()` throws `std::out_of_range` for an invalid code.

### Layout selection

`DataLayout::FeatureMajor` (default) stores `X[feature][sample]` as a
vector-of-vectors and is what `getX()` returns. `DataLayout::SampleMajor` stores
one flat `numSamples * numFeatures` buffer; read it with `getData()` (a
sample-major copy) or `ArffData::getSample()`. `getY()` works under both.

---

## 3. Quality

**Tests** — 35 test cases, 278 assertions, Catch2 3.8.1, ~2 s for a full
`make test` including the build. Five real datasets (iris, glass, diabetes,
adult, kdd_JapaneseVowels) plus 13 hand-written malformed files under
`tests/error_data/`. Two tests generate their input at run time to exercise the
resource limits without committing large files.

**Coverage** — 100.0% of 510 lines across the three implementation headers,
measured with `make coverage`:

| File | Lines |
|---|---|
| `ArffData.hpp` | 100.0% (60/60) |
| `ArffEncoder.hpp` | 100.0% (33/33) |
| `ArffFilesImpl.hpp` | 100.0% (417/417) |

Two notes on how that number is produced honestly. Clang attributes each
function's exception landing pad to its closing brace and no test can execute
that block, so the capture runs with `lcov --filter brace`, which drops lines
holding nothing but a brace. And the run passes `--ignore-errors` for
`inconsistent`, `unsupported`, `format`, `mismatch` and `gcov`, all of which
lcov 2.x raises on Catch2 headers and on the test file — files the `--remove`
step discards anyway.

**Reaching 100% removed code rather than adding tests.** Six guards were
unreachable duplicates of checks made earlier in the same call path and were
deleted; see the CHANGELOG's *Removed* section. The remaining gaps became three
new tests: file-size limit (via a sparse file that reports 101 MB while
occupying no blocks), sample-count limit, and a path `std::filesystem` cannot
stat (a component over `NAME_MAX`).

**Review fixes** — a review of the branch found nine inconsistencies, all fixed
and covered by regression tests. The two that mattered: `moveX()` used to move
the labels out with the features and discard them, so a following `moveY()`
returned empty (a regression against 1.2.x); and `getX()` returned an empty
vector under `SampleMajor` instead of reporting the mismatch. The rest were
`load()`/`summary()` disagreeing about duplicate attributes and about class
label order and naming, mixed-case `@Attribute` not being recognised, `split()`
not being static as documented, `getLabels()` throwing on an unloaded reader,
a wrongly-`noexcept` accessor, and a dead parameter.

---

## 4. Measured behaviour

Wall-clock `load()` on an Apple Silicon machine, AppleClang 21, `-O2`:

| Dataset | File size | Samples × features | Load | `lines_` | Matrix |
|---|---|---|---|---|---|
| iris | 7.3 KB | 150 × 4 | 0.36 ms | 8 KiB | 2 KiB |
| glass | 17 KB | 214 × 9 | 0.38 ms | 18 KiB | 7 KiB |
| diabetes | 37 KB | 768 × 8 | 0.59 ms | 53 KiB | 24 KiB |
| kdd_JapaneseVowels | 1.2 MB | 9961 × 14 | 14 ms | 1463 KiB | 544 KiB |
| adult | 5.7 MB | 45222 × 14 | 84 ms | 6612 KiB | 2473 KiB |

Throughput is roughly 70 MB/s of input. The `lines_` column is the point of
interest: the raw text is retained after the numeric matrix is built, and it is
consistently **2.7× larger** than the matrix it produced. Nothing frees it short
of destroying the reader or calling `moveLines()`.

---

## 5. Packaging

Header-only Conan recipe `arff-files/2.0.0`, `package_type = "header-library"`.
`set_version()` reads the version from the `project()` call in `CMakeLists.txt`,
which is the single source of truth. `conan create` packages the four headers
under `include/ArffFiles/`, the generated `arffFiles_config.h` at the include
root, plus LICENSE and README.

Verified end to end: a CMake project outside the repo doing
`find_package(arff-files)` and `#include <ArffFiles/ArffFiles.hpp>` compiles,
reports `ARFFLIB_VERSION` as `2.0.0`, and loads iris correctly.

CMake also installs an export set (`ArffFilesTargets`) and package config files
for consumers who prefer `find_package` without Conan. `make conan-upload`
pushes the built package to the Cimmeria remote.

---

## 6. Limitations

These are known and deliberate for 2.0.0, not defects.

### Format coverage

- **Sparse ARFF (`{index value, ...}`) is unsupported.** Such rows are silently
  skipped, so a fully sparse file parses as zero samples and then throws "No
  data samples found in file". This is the largest functional gap.
- **A missing value discards the whole row.** Any unquoted `?` drops the sample.
  There is no imputation, NaN, or mask policy. Since this release the loss is at
  least visible through `getMissingValueLines()`.
- **Nominal declarations are ignored.** States come from the data, not from the
  `{a,b,c}` in the header. A declared class that never appears in the data does
  not exist as far as the library is concerned, and the integer codes depend on
  row order, so two files with identical class sets can encode them differently.
- **`date` and `string` attribute types are not modelled.** Anything that is not
  `REAL`/`INTEGER`/`NUMERIC` is treated as categorical and factorized.
- **`@relation` and `@data` are not interpreted.** Any line that does not start
  with `@` is treated as data.

### API and performance

- **Everything is `float`.** Double-precision datasets lose precision, and
  categorical codes share the same float matrix as genuine measurements.
- **The raw text is kept for the life of the reader.** See the table in §4 —
  typically ~2.7× the size of the matrix, with no way to release it except
  `moveLines()`.
- **`getData()` copies the whole matrix** on every call. There is no zero-copy
  view over the flat sample-major buffer.
- **Resource limits are compile-time constants.** A legitimately large dataset
  requires recompiling the consumer.
- **`std::stof` is locale-sensitive.** A file with comma decimal separators
  parses differently depending on the process locale.
- **Read-only.** There is no ARFF writer.
- **Single-threaded.** Parsing is sequential; the reader is not thread-safe,
  though the static helpers are.

---

## 7. Roadmap

Ordered by value against cost. Nothing here is required for 2.0.0 to ship.

### 2.1 — reach without breaking anything

1. **Sparse ARFF support.** Closes the biggest format gap. Parse
   `{index value, ...}` rows against the declared attribute count, defaulting
   unlisted entries to zero. Additive; existing files behave identically.
2. **Configurable resource limits.** An options struct or setters for the three
   limits, defaulting to today's values. Removes the recompile-to-load-big-data
   trap.
3. **Release the raw text.** Either a `clearLines()` call or an opt-in flag that
   never retains `lines_`, cutting peak memory by roughly two thirds on large
   files.
4. **Honour nominal declarations.** Optionally seed the encoder from the
   `{a,b,c}` in the header so codes are stable across files and declared-but-
   absent classes still exist. Opt-in, since it changes the codes.
5. **Locale-independent numeric parsing.** Replace `std::stof` with
   `std::from_chars`, which is locale-independent and measurably faster.

### 2.2 — wider use cases

6. **A missing-value policy.** Choose between skip (today), imputation, or NaN
   propagation, instead of the current fixed behaviour.
7. **Zero-copy access to the sample-major buffer.** A span-like view avoiding the
   `getData()` copy.
8. **Configurable scalar type.** Template on `float`/`double`, keeping
   `ArffFiles` as an alias for the float instantiation.
9. **An ARFF writer.** Round-tripping a dataset is a common need and the metadata
   to do it is already retained.

### 3.0 — if the API is opened again

10. **Streaming / chunked loading**, so a file need not fit in memory twice.
11. **Proper `date` and `string` attribute types**, rather than folding them into
    the categorical path.
12. **Split reader from storage in the public API**, so a consumer can parse
    straight into its own container rather than copying out of ours.

### Tooling

13. **A benchmark suite** in the style of the *fimdlp* project, so the numbers in
    §4 are tracked rather than measured once.
14. **CI running the test suite and the coverage gate** (`lcov
    --fail-under-lines 100`) on every push, which would have caught the `moveX()`
    regression at the commit that introduced it.

---

## Appendix — reproducing the numbers

```bash
make build      # debug build of the test binary
make test       # 35 test cases, 278 assertions
make coverage   # per-file line coverage table
make conan-build   # create arff-files/2.0.0 locally
```
