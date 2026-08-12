# ArffFiles 2.0.0 — Technical Report

**Scope**: state of the `release/2.0.0` branch as of 2026-08-12
**Library**: header-only C++17 ARFF reader
**Status**: feature complete, tests green, package builds and is consumable

---

## 1. What 2.0.0 is

Version 2.0.0 splits the single 822-line `ArffFiles.hpp` of the 1.x series into
four headers under `include/ArffFiles/`, puts every public type in an
`ArffFiles` namespace, makes the in-memory layout of the feature matrix
selectable, makes its scalar type a template parameter, and streams the file
into the matrix instead of buffering its text. The parsing *results* are the
same as 1.2.x: the same feature matrix, the same integer labels, categoricals
factorized in order of first appearance, rows with a missing value dropped.

| | 1.2.2 | 2.0.0 |
|---|---|---|
| Headers | 1 file, 822 lines | 4 files, 1211 lines |
| Namespace | none | `ArffFiles` |
| Include | `"ArffFiles.hpp"` | `"ArffFiles/ArffFiles.hpp"` |
| Feature matrix layout | feature-major only | feature-major or sample-major |
| Matrix scalar | `float` | `float` or `double`, chosen at compile time |
| Parsing | whole file buffered as text | streamed row by row |
| Peak memory, `adult.arff` | 20.4 MiB | 4.9 MiB |
| Load time, `adult.arff` | 84 ms | 48 ms |
| Test cases / assertions | 23 / 249 | 38 / 886 |
| Line coverage | 96.2% | 100.0% |

### Module map

| Header | Lines | Responsibility |
|---|---|---|
| `ArffFiles/ArffFiles.hpp` | 21 | Umbrella header; includes the other three |
| `ArffFiles/ArffEncoder.hpp` | 110 | Categorical label ↔ integer code mapping |
| `ArffFiles/ArffData.hpp` | 262 | Feature matrix + labels, layout-aware storage |
| `ArffFiles/ArffFilesImpl.hpp` | 818 | Parsing, validation, encoding, summary |

`ArffEncoder` and `BasicArffData<T>` have no dependency on the reader and can be
used on their own. `ArffFilesImpl.hpp` depends on both plus the generated
`arffFiles_config.h`, which carries `ARFFLIB_VERSION`.

### Load pipeline

1. **Validate the path** — reject empty, `..`, control characters, over 4096 chars.
2. **Validate resources (pre-read)** — reject a file over `DEFAULT_MAX_FILE_SIZE`.
3. **Parse the header** — read `@attribute` declarations (case-insensitive,
   anchored at the start of the line), rejecting empty and duplicate names and
   empty types. Stops at the first data row; the stream stays open there.
4. **Check the attribute count** against `DEFAULT_MAX_FEATURES`.
5. **Split off the class** — last, first, or by name; the rest are features.
6. **Classify features** — `REAL`/`INTEGER`/`NUMERIC` are numeric, everything else
   categorical.
7. **Stream the data section** — for each row: skip comments, `@` directives,
   sparse `{...}` rows and rows with an unquoted `?` (counted in
   `getMissingValueLines()`); otherwise tokenize, check the token count, convert
   numerics and encode categoricals and the class on the spot, then append the
   row to the matrix. Row count is checked against `DEFAULT_MAX_SAMPLES` as it
   grows, so an oversized file is rejected without being read to the end.

---

## 2. Public API

**Loading** — four `load()` overloads (class last/first, class by name, `const
char*`, explicit layout) plus the fluent `withClassLast()`, `withClassFirst()`,
`withClassNamed()`. All return `*this`.

**Summary without loading** — four static `summary()` overloads returning
`ArffSummary` (`numSamples`, `numFeatures`, `numClasses`,
`numMissingValueLines`, `className`, `classType`, `classLabels`, `featureInfo`).
It scans the file without building the matrix.

**Accessors** — `getX()`, `getY()`, `getData()`, `getSize()`,
`getMissingValueLines()`, `getNumFeatures()`, `getClassName()`, `getClassType()`,
`getStates()`, `getLabels()`, `getNumericAttributes()`, `getAttributes()`,
`getLayout()`, `version()`.

**Move-out accessors** — `moveX()`, `moveY()`, `moveStates()`,
`moveAttributes()`, `moveNumericAttributes()`. Independent of one another.

**Static string helpers** — `trim()`, `split()`, `stateLabel()`.

### Scalar type

The reader and the storage are templates: `BasicArffFiles<T>` and
`BasicArffData<T>`, with `ArffFiles`/`ArffData` aliasing the `float`
instantiation and `ArffFilesD`/`ArffDataD` the `double` one. The choice is made
at compile time, so `getX()` returns a plain `std::vector<std::vector<T>>&` —
no variant, no runtime dispatch, no duplicated getters.

`float` was kept as the default on evidence. Across the ~409,000 numeric values
in the five test datasets, **not one loses the decimal it was written with** when
parsed into a `float` and printed back:

| Dataset | Numeric values | >6 significant digits | Fail the float round-trip |
|---|---|---|---|
| iris | 600 | 0 | 0 |
| glass | 1926 | 0 | 0 |
| diabetes | 6144 | 0 | 0 |
| adult | 271332 | 17 | 0 |
| kdd_JapaneseVowels | 129493 | 4967 | 0 |

The criterion matters. Asking instead "is the value exactly representable in
binary?" flags 76–85% of these files, because almost no decimal fraction is
exact in binary — but the largest relative error measured is 5.9e-08, which is
just float's epsilon. What matters is whether the written decimal survives the
round-trip, and it always does here. `ArffFilesD` exists for data that carries
more than 7 significant digits.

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
sample-major copy) or `BasicArffData::getSample()`. `getY()` works under both.

---

## 3. Quality

**Tests** — 38 test cases, 886 assertions, Catch2 3.8.1, ~2 s for a full
`make test` including the build. Five real datasets (iris, glass, diabetes,
adult, kdd_JapaneseVowels) plus 13 hand-written malformed files under
`tests/error_data/`. Two tests generate their input at run time to exercise the
resource limits without committing large files.

**Coverage** — 100.0% of 518 lines across the three implementation headers,
measured with `make coverage`:

| File | Lines |
|---|---|
| `ArffData.hpp` | 100.0% (74/74) |
| `ArffEncoder.hpp` | 100.0% (33/33) |
| `ArffFilesImpl.hpp` | 100.0% (411/411) |

Two notes on how that number is produced honestly. Clang attributes each
function's exception landing pad to its closing brace and no test can execute
that block, so the capture runs with `lcov --filter brace`, which drops lines
holding nothing but a brace. And the run passes `--ignore-errors` for
`inconsistent`, `unsupported`, `format`, `mismatch` and `gcov`, all of which
lcov 2.x raises on Catch2 headers and on the test file — files the `--remove`
step discards anyway.

**Reaching 100% removed code rather than adding tests.** Seven guards were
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

Apple Silicon, AppleClang 21, `-O2`. Time is the best of three warm runs; memory
is peak RSS above baseline in a fresh process loading the file once.

| Dataset | File size | Samples × features | Load | Peak memory |
|---|---|---|---|---|
| iris | 7.3 KB | 150 × 4 | 0.45 ms | 176 KiB |
| glass | 17 KB | 214 × 9 | 0.40 ms | 240 KiB |
| diabetes | 37 KB | 768 × 8 | 1.1 ms | 272 KiB |
| kdd_JapaneseVowels | 1.2 MB | 9961 × 14 | 15 ms | 3600 KiB |
| adult | 5.7 MB | 45222 × 14 | 48 ms | 4880 KiB |

Throughput is roughly 120 MB/s of input. Peak memory stays close to the matrix
itself because the data section is streamed: a row is tokenized, converted or
encoded, appended, and dropped. Nothing accumulates but the matrix, the labels
and the per-feature encoders.

Against the same code before the streaming rewrite, `adult.arff` went from
20.4 MiB to 4.9 MiB of peak memory (**4.2× less**) and from 84 ms to 48 ms — the
buffers that disappeared were the raw text plus a full string copy of every
categorical column.

The `double` instantiation costs what you would expect and nothing more: the
same file peaks at 8.4 MiB instead of 4.9 MiB, at the same speed.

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

- **The scalar type is one per instantiation.** `ArffFiles` and `ArffFilesD`
  cover float and double, but a single matrix cannot mix them, and categorical
  codes share the same matrix as genuine measurements.
- **`getData()` copies the whole matrix** on every call. There is no zero-copy
  view over the flat sample-major buffer.
- **The raw text is gone.** Streaming removed `getLines()`; code that wanted the
  original rows has to read the file itself.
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

### Done during 2.0.0

Three items that were on this list have already been built and are described
above: the raw-text buffer is gone (streaming), the scalar type is a template
parameter, and the missing-value loss is now visible through
`getMissingValueLines()`.

### 2.1 — reach without breaking anything

1. **Sparse ARFF support.** Closes the biggest format gap. Parse
   `{index value, ...}` rows against the declared attribute count, defaulting
   unlisted entries to zero. Additive; existing files behave identically.
2. **Configurable resource limits.** An options struct or setters for the three
   limits, defaulting to today's values. Removes the recompile-to-load-big-data
   trap.
3. **Locale-independent numeric parsing.** Replace `std::stof`/`std::stod` with
   `std::from_chars`, which is locale-independent and measurably faster — the
   conversion is now the hot loop, so this is the next real speed-up.
4. **Honour nominal declarations.** Optionally seed the encoder from the
   `{a,b,c}` in the header so codes are stable across files and declared-but-
   absent classes still exist. Opt-in, since it changes the codes.
5. **A `probeScalar()` helper.** Sample the first N rows and report whether
   `float` reproduces every written decimal, so a caller can choose between
   `ArffFiles` and `ArffFilesD` on evidence instead of by guess. The criterion is
   the round-trip test used to produce the table in §2, not a decimal count.

### 2.2 — wider use cases

6. **A missing-value policy.** Choose between skip (today), imputation, or NaN
   propagation, instead of the current fixed behaviour.
7. **Zero-copy access to the sample-major buffer.** A span-like view avoiding the
   `getData()` copy.
8. **An ARFF writer.** Round-tripping a dataset is a common need and the metadata
   to do it is already retained.
9. **Reserve from the file size.** Estimate the row count from bytes ÷ average
   row length and `reserveSamples()` up front, trading a cheap guess for fewer
   reallocations on large files.

### 3.0 — if the API is opened again

10. **Chunked loading**, yielding batches so a dataset need not fit in memory at
    all — the streaming parser is already most of the way there.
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
