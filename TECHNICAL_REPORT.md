# ArffFiles 2.0.0 — Technical Report

**Scope**: state of the `release/2.0.0` branch as of 2026-08-13
**Verified on**: macOS/AppleClang 21, Linux/GCC 14, Linux/GCC 10, Linux/Clang 19
**Library**: header-only C++17 ARFF reader
**Status**: feature complete, tests green, package builds and is consumable

---

## 1. What 2.0.0 is

Version 2.0.0 splits the single 822-line `ArffFiles.hpp` of the 1.x series into
four headers under `include/ArffFiles/`, puts every public type in an
`ArffFiles` namespace, makes the in-memory layout and the scalar type of the
feature matrix selectable, streams the file into the matrix instead of buffering
its text, and closes the format gaps that were left open: sparse rows, nominal
declarations and locale-dependent number parsing.

Defaults are unchanged from 1.2.x, so a file that loaded then loads the same way
now: the same feature matrix, the same integer labels, categoricals factorized in
order of first appearance, rows with a missing value dropped.

| | 1.2.2 | 2.0.0 |
|---|---|---|
| Headers | 1 file, 822 lines | 4 files, 1587 lines |
| Namespace | none | `ArffFiles` |
| Include | `"ArffFiles.hpp"` | `"ArffFiles/ArffFiles.hpp"` |
| Feature matrix layout | feature-major only | feature-major or sample-major |
| Matrix scalar | `float` | `float` or `double`, chosen at compile time |
| Parsing | whole file buffered as text | streamed row by row |
| Sparse rows | skipped silently | read as samples |
| Numeric conversion | `std::stof`, locale-dependent | `std::from_chars`, locale-independent |
| Resource limits | compile-time constants | configurable per reader |
| Peak memory, `adult.arff` | 20.4 MiB | 4.9 MiB |
| Load time, `adult.arff` | 84 ms | 48 ms |
| Test cases / assertions | 23 / 249 | 48 / 952 |
| Line coverage | 96.2% | 100.0% |

### Module map

| Header | Lines | Responsibility |
|---|---|---|
| `ArffFiles/ArffFiles.hpp` | 21 | Umbrella header; includes the other three |
| `ArffFiles/ArffEncoder.hpp` | 110 | Categorical label ↔ integer code mapping |
| `ArffFiles/ArffData.hpp` | 262 | Feature matrix + labels, layout-aware storage |
| `ArffFiles/ArffFilesImpl.hpp` | 1194 | Parsing, validation, encoding, summary |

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
7. **Stream the data section** — for each row: skip comments, `@` directives and
   rows with an unquoted `?` (counted in `getMissingValueLines()`); expand a
   sparse `{...}` row against its defaults; otherwise tokenize. Then check the
   token count, convert numerics and encode categoricals and the class on the
   spot, and append the row to the matrix. The row count is checked against the
   sample limit as it grows, so an oversized file is rejected without being read
   to the end.

---

## 2. Public API

**Loading** — four `load()` overloads (class last/first, class by name, `const
char*`, explicit layout) plus the fluent `withClassLast()`, `withClassFirst()`,
`withClassNamed()`. All return `*this`.

**Configuration** — `setLimits()`/`getLimits()` for the resource ceilings and
`setUseDeclaredStates()`/`usesDeclaredStates()` for how categorical codes are
assigned. Both return `*this`, so they chain into a `load()`.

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

**Static helpers** — `trim()`, `split()`, `stateLabel()`, `parseNominalValues()`
and `probeScalar()`.

### Sparse rows

A row of the form `{<index> <value>, ...}` is expanded against a defaults vector
built once per load: `"0"` for a numeric attribute and the first value of the
`{a,b,c}` declaration for a nominal one, which is what the ARFF specification
prescribes for an omitted entry. Indices address the attributes as declared,
class included. Dense and sparse rows mix freely, and `summary()` expands them
the same way, so both entry points report the same sample count.

Malformed rows are rejected rather than skipped: an entry without a value, an
index that is not a number, and an index past the last attribute each raise
`std::invalid_argument` naming the offending sample.

### Categorical codes

Codes follow first appearance by default, as in 1.x. `setUseDeclaredStates()`
seeds each encoder from the attribute's `{a,b,c}` declaration instead, which
makes codes reproducible across files that share a header and keeps
declared-but-unused values visible in `getStates()`. It is opt-in precisely
because it changes the codes.

### Numeric conversion

Values go through `std::from_chars`, which is locale-independent and rejects
trailing garbage. The floating-point overloads arrived later than the integral
ones and the feature macro is not a reliable signal in either direction —
libc++ 21 ships them without defining `__cpp_lib_to_chars`, GCC 10 defines
neither but has the integral ones — so availability is detected by overload
resolution instead, with a classic-locale stream as the fallback. Both paths
accept exactly the same inputs, and both were exercised: GCC 14 takes the
charconv path, GCC 10 the stream one.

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

`probeScalar(file, maxRows)` applies exactly that test to a sample of the file
and returns `Scalar::Float` or `Scalar::Double`, so the choice can be made from
the data. Values with 6 or fewer significant digits are accepted without any
conversion (FLT_DIG guarantees their round-trip); only longer ones are narrowed
to float, written back out with as many significant digits as the file used, and
compared with what the file wrote. Printing to the file's own precision rather
than to the shortest reproducing decimal is what keeps the answer identical on
every toolchain — an earlier version leaned on `std::to_chars` and reported
`Double` for kdd_JapaneseVowels on GCC 10 while reporting `Float` everywhere
else. The probe reports; it never switches types on its own.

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

**Tests** — 48 test cases, 952 assertions, Catch2 3.8.1, ~2 s for a full
`make test` including the build. Five real datasets (iris, glass, diabetes,
adult, kdd_JapaneseVowels) plus 13 hand-written malformed files under
`tests/error_data/`. Two tests generate their input at run time to exercise the
resource limits without committing large files.

**Coverage** — 100.0% of 683 lines across the three implementation headers,
measured with `make coverage`:

| File | Lines |
|---|---|
| `ArffData.hpp` | 100.0% (74/74) |
| `ArffEncoder.hpp` | 100.0% (33/33) |
| `ArffFilesImpl.hpp` | 100.0% (576/576) |

Two notes on how that number is produced honestly. Clang attributes each
function's exception landing pad to its closing brace and no test can execute
that block, so the capture runs with `lcov --filter brace,region`, which drops
lines holding nothing but a brace — `region` has to be named explicitly because
lcov drops it from the defaults as soon as `--filter` is given. No line in the
library carries an exclusion marker. And the run passes `--ignore-errors` for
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

## 5. Portability

Checked on four toolchains, building the suite from source and running it:

| Toolchain | Standard library | Result |
|---|---|---|
| macOS / AppleClang 21 | libc++ 21 | 952 assertions, 100% coverage |
| Linux / GCC 14.4 | libstdc++ 14 | 952 assertions, 0 warnings with `-Wall -Wextra` |
| Linux / Clang 19.1 | libstdc++ 14 | 951 assertions, 0 warnings with `-Wall -Wextra -Wpedantic` |
| Linux / GCC 10.5 | libstdc++ 10 | compiles and loads correctly on the stream fallback |

The GCC 14 run also passes under `LC_ALL=es_ES.UTF-8`, which is the point of the
locale-independent parser. GCC 10 is there on purpose: its libstdc++ has no
floating-point `from_chars`, so it is the only way to exercise the fallback and
confirm the two paths agree — including that `probeScalar()` gives the same
verdict on both.

`conan create` followed by a `find_package(arff-files)` consumer was verified on
Linux as well as macOS.

Two portability bugs surfaced during this pass and are fixed: `probeScalar()`
disagreed with itself across toolchains (see §2), and the `CodeCoverage` CMake
module was included unconditionally, aborting the configure with "gcov not
found" on any toolchain without gcov even when `CODE_COVERAGE` was off.

---

## 6. Packaging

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

## 7. Limitations

These are known and deliberate for 2.0.0, not defects.

### Format coverage

- **A missing value discards the whole row.** Any unquoted `?` drops the sample.
  There is no imputation, NaN, or mask policy. Since this release the loss is at
  least visible through `getMissingValueLines()`.
- **Sparse rows are expanded, not stored sparsely.** A sparse file costs the same
  memory as its dense equivalent, since the matrix is dense either way.
- **`date` and `string` attribute types are not modelled.** Anything that is not
  `REAL`/`INTEGER`/`NUMERIC` is treated as categorical and factorized.
- **`@relation` and `@data` are not interpreted.** Any line that does not start
  with `@` is treated as data.
- **Values are not checked against their declaration.** Even with
  `setUseDeclaredStates()` on, a data value outside the declared `{a,b,c}` set is
  accepted and appended to the state list rather than rejected.

### API and performance

- **The scalar type is one per instantiation.** `ArffFiles` and `ArffFilesD`
  cover float and double, but a single matrix cannot mix them, and categorical
  codes share the same matrix as genuine measurements.
- **`getData()` copies the whole matrix** on every call. There is no zero-copy
  view over the flat sample-major buffer.
- **The raw text is gone.** Streaming removed `getLines()`; code that wanted the
  original rows has to read the file itself.
- **Read-only.** There is no ARFF writer.
- **Single-threaded.** Parsing is sequential; the reader is not thread-safe,
  though the static helpers are.
- **A decimal-comma file still needs care.** Parsing is locale-independent now,
  which means a file written with comma decimals is rejected rather than
  misread — correct, but there is no option to accept that dialect.

---

## 8. Roadmap

Ordered by value against cost. Nothing here is required for 2.0.0 to ship.

### Folded into 2.0.0

Everything that was drafted as a 2.1 milestone is in this release: sparse rows,
configurable resource limits, locale-independent numeric conversion, nominal
declarations honoured on request, and the `probeScalar()` helper. So are three
earlier items — the raw-text buffer is gone, the scalar type is a template
parameter, and missing-value loss is visible through `getMissingValueLines()`.

### 2.1 — wider use cases

1. **A missing-value policy.** Choose between skip (today), imputation, or NaN
   propagation, instead of the current fixed behaviour.
2. **Zero-copy access to the sample-major buffer.** A span-like view avoiding the
   `getData()` copy.
3. **An ARFF writer.** Round-tripping a dataset is a common need and the metadata
   to do it is already retained, sparse output included.
4. **Reserve from the file size.** Estimate the row count from bytes ÷ average
   row length and `reserveSamples()` up front, trading a cheap guess for fewer
   reallocations on large files.
5. **Validate values against their declaration.** With `setUseDeclaredStates()`
   on, optionally reject a value the header never declared instead of silently
   extending the state list.

### 3.0 — if the API is opened again

6. **Chunked loading**, yielding batches so a dataset need not fit in memory at
   all — the streaming parser is already most of the way there.
7. **Proper `date` and `string` attribute types**, rather than folding them into
   the categorical path.
8. **Split reader from storage in the public API**, so a consumer can parse
   straight into its own container rather than copying out of ours.
9. **A sparse storage backend**, so a sparse file costs sparse memory instead of
   being expanded into a dense matrix.

### Tooling

10. **A benchmark suite** in the style of the *fimdlp* project, so the numbers in
    §4 are tracked rather than measured once.
11. **CI running the test suite and the coverage gate** (`lcov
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
