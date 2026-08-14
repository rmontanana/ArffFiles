# <img src="logo.png" alt="logo" width="50"/> ArffFiles

![C++](https://img.shields.io/badge/c++-%2300599C.svg?style=flat&logo=c%2B%2B&logoColor=white)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](<https://opensource.org/licenses/MIT>)
![Gitea Release](https://img.shields.io/gitea/v/release/rmontanana/arfffiles?gitea_url=https://gitea.rmontanana.es)
![Gitea Last Commit](https://img.shields.io/gitea/last-commit/rmontanana/arfffiles?gitea_url=https://gitea.rmontanana.es&logo=gitea)
[![Ask DeepWiki](https://deepwiki.com/badge.svg)](https://deepwiki.com/rmontanana/ArffFiles)

A modern C++17 header-only library to read **ARFF (Attribute-Relation File Format)** files and convert them into STL vectors for machine learning and data analysis applications.

## Features

- 🔧 **Header-only**: Simply include `ArffFiles/ArffFiles.hpp` - no compilation required
- 🚀 **Modern C++17**: Clean, efficient implementation using modern C++ standards
- 🔄 **Automatic Type Detection**: Distinguishes between numeric and categorical attributes
- 📊 **Flexible Class Positioning**: Support for class attributes at any position
- 🎯 **STL Integration**: Returns standard `std::vector` containers for seamless integration
- 🧹 **Data Cleaning**: Automatically handles missing values (lines with '?' are skipped)
- 🏷️ **Label Encoding**: Automatic factorization of categorical features into numeric codes

## Requirements

- **C++17** compatible compiler
- **Standard Library**: Uses STL containers (no external dependencies)

## Installation

### Using Conan

```bash
# Add the package to your conanfile.txt
[requires]
arff-files/2.0.0

# Or install directly
conan install arff-files/2.0.0@
```

### Manual Installation

Copy the `include/ArffFiles/` directory into your project and add `include/` to
your include path, then:

```cpp
#include "ArffFiles/ArffFiles.hpp"
```

## Migrating from 1.x

v2.0.0 is a breaking change, but a small one for most callers: the include path
and the namespace move, and everything else keeps working.

```cpp
// 1.x
#include "ArffFiles.hpp"

ArffFiles arff;
arff.load("data.arff", true);
auto& X = arff.getX();          // X[feature][sample]
auto& y = arff.getY();

// 2.0
#include "ArffFiles/ArffFiles.hpp"

ArffFiles::ArffFiles arff;
arff.load("data.arff");         // classLast still defaults to true
auto& X = arff.getX();          // unchanged: X[feature][sample]
auto& y = arff.getY();
```

Checklist:

1. **Include path** — `"ArffFiles.hpp"` becomes `"ArffFiles/ArffFiles.hpp"`.
2. **Namespace** — every type is in `ArffFiles`; the reader is
   `ArffFiles::ArffFiles`. A `using Arff = ArffFiles::ArffFiles;` alias keeps the
   rest of your code untouched.
3. **Nothing else has to change.** The default layout is still feature-major, so
   `getX()`, `getY()`, `getLabels()`, `getStates()` and the rest return exactly
   what they did in 1.x, with the same values in the same order.

Worth knowing, though nothing forces you to act on it:

- `load()` now returns `*this`, so calls can be chained, and there are fluent
  aliases: `withClassLast()`, `withClassFirst()`, `withClassNamed()`.
- Passing a string literal as the class name works without a cast now — there is
  a `const char*` overload, so it no longer binds to the `bool classLast`
  parameter.
- `summary()` reads a file's shape without loading it.
- If you opt into `DataLayout::SampleMajor`, `getX()` throws `std::logic_error`
  by design; use `getData()`.
- `getMissingValueLines()` reports how many rows were dropped for holding a `?` —
  a silent loss in 1.x.

## Quick Start

```cpp
#include "ArffFiles/ArffFiles.hpp"
#include <iostream>

int main() {
    ArffFiles::ArffFiles arff;
    
    // Load ARFF file (class attribute at the end by default)
    arff.load("dataset.arff");
    
    // Get feature matrix and labels
    auto& X = arff.getX();  // std::vector<std::vector<float>>
    auto& y = arff.getY();  // std::vector<int>
    
    std::cout << "Dataset size: " << arff.getSize() << " samples" << std::endl;
    std::cout << "Features: " << X.size() << std::endl;
    std::cout << "Classes: " << arff.getLabels().size() << std::endl;
    
    return 0;
}
```

## API Reference

### Loading Data

```cpp
// Load with class attribute at the end (default)
arff.load("dataset.arff");

// Load with class attribute at the beginning
arff.load("dataset.arff", false);

// Load with specific named class attribute
arff.load("dataset.arff", "class_name");

// Fluent helpers (equivalent to the calls above)
arff.withClassLast("dataset.arff");
arff.withClassFirst("dataset.arff");
arff.withClassNamed("dataset.arff", "class_name");
```

### Memory Layout

The feature matrix can be stored feature-major (the default, returned by
`getX()`) or sample-major (a flat buffer, read via `getData()`):

```cpp
using ArffFiles::DataLayout;

// Default: feature-major, X[feature][sample]
arff.load("dataset.arff");
auto& X = arff.getX();                 // X[feature][sample]

// Sample-major, ML-framework friendly
arff.load("dataset.arff", true, DataLayout::SampleMajor);
auto rows = arff.getData();            // rows[sample][feature]
```

Under `SampleMajor` the feature-major matrix is never built, so `getX()` and
`moveX()` throw `std::logic_error` rather than hand back an empty vector. Use
`getData()` (any layout) or `getY()`, which is layout-independent.

### Scalar Type

The reader is a template over the scalar type of the feature matrix, with two
ready-made instantiations:

```cpp
ArffFiles::ArffFiles  arff;   // BasicArffFiles<float>  - the default
ArffFiles::ArffFilesD arff;   // BasicArffFiles<double>
```

`float` holds about 7 significant decimal digits, and that covers the precision
actually written in typical ARFF files — across the five datasets shipped with
the tests, not one of ~409,000 numeric values loses the decimal it was written
with. Reach for `ArffFilesD` when your data carries more than 7 significant
digits, at the cost of doubling the matrix. The choice is made at compile time,
so no runtime dispatch and no variant leaks into the API.

If you would rather decide from the data than by guessing, `probeScalar()` reads
the header and samples the first rows (1000 by default) and tells you which one
the file needs:

```cpp
using ArffFiles::Scalar;

if (ArffFiles::ArffFiles::probeScalar("dataset.arff") == Scalar::Float) {
    ArffFiles::ArffFiles arff;
    arff.load("dataset.arff");
} else {
    ArffFiles::ArffFilesD arff;
    arff.load("dataset.arff");
}
```

It answers the only question that matters — does a `float` reproduce the decimal
the file actually wrote? — rather than counting decimal places. Values with 6 or
fewer significant digits always round-trip, so most files are settled without a
single conversion.

Numeric parsing goes through `std::from_chars` where the standard library
provides it, so it is independent of the process locale: a file written with dot
decimals reads the same under `es_ES.UTF-8` as under `C`.

### Sparse Data

Sparse rows are read as ordinary samples:

```
@data
{0 5.0, 3 b}
{1 7.5}
{}
```

An entry is `<index> <value>`, indices addressing the attributes as declared with
the class included. Omitted entries take the ARFF default: zero for a numeric
attribute, the first declared value for a nominal one. Dense and sparse rows can
be mixed in the same file, and `summary()` counts both.

### Categorical Codes

By default a categorical attribute's codes follow the order values appear in the
data, which is what 1.x did. Seed them from the `{a,b,c}` declaration instead
when you need codes that are stable across files sharing a header:

```cpp
arff.setUseDeclaredStates().load("dataset.arff");
```

With that on, `getStates()` also lists values that are declared but never used.

### Resource Limits

`load()` refuses files above 100 MB, beyond 1,000,000 samples or beyond 10,000
attributes. Adjust the ceilings per reader:

```cpp
ArffFiles::ResourceLimits limits;
limits.maxSamples = 5000000;        // a legitimately large dataset
limits.maxFileSize = 512 * 1024;    // or tighten up for untrusted input
arff.setLimits(limits).load("dataset.arff");
```

Rows are counted as they stream, so an oversized file is rejected without being
read to the end.

### Memory

The file is streamed: each row is tokenized, converted or encoded, and appended
to the matrix as it is read. The raw text is never accumulated, so peak memory
tracks the matrix rather than the file. Loading the 5.7 MB `adult.arff` peaks at
6.6 MiB with `ArffFiles` and 11.2 MiB with `ArffFilesD`.

### Accessing Data

```cpp
// Get feature matrix (each inner vector is a feature, not a sample)
std::vector<std::vector<float>>& X = arff.getX();

// Get labels (encoded as integers)
std::vector<int>& y = arff.getY();

// Get dataset information
std::string className = arff.getClassName();
std::vector<std::string> labels = arff.getLabels();
unsigned long size = arff.getSize();

// Rows dropped because they held a missing value ('?'); the data section
// had getSize() + getMissingValueLines() rows in total
size_t skipped = arff.getMissingValueLines();

// Get attribute information
auto attributes = arff.getAttributes();  // std::vector<std::pair<std::string, std::string>>
auto numericFeatures = arff.getNumericAttributes();  // std::map<std::string, bool>
```

### Utility Methods

```cpp
// Get library version
std::string version = arff.version();

// Get label states mapping
auto states = arff.getStates();  // std::map<std::string, std::vector<std::string>>
```

## Data Processing Pipeline

1. **File Parsing**: Reads ARFF format, extracts `@attribute` declarations and data
2. **Missing Value Handling**: Skips lines containing `?` (missing values)
3. **Feature Type Detection**: Automatically identifies `REAL`, `INTEGER`, `NUMERIC` vs categorical
4. **Label Positioning**: Handles class attributes at any position in the data
5. **Factorization**: Converts categorical features and labels to numeric codes
6. **Data Organization**: Creates feature matrix `X` and label vector `y`

## Example: Complete Workflow

```cpp
#include "ArffFiles/ArffFiles.hpp"
#include <iostream>

int main() {
    try {
        ArffFiles::ArffFiles arff;
        arff.load("iris.arff");
        
        // Display dataset information
        std::cout << "Dataset: " << arff.getClassName() << std::endl;
        std::cout << "Samples: " << arff.getSize() << std::endl;
        std::cout << "Features: " << arff.getX().size() << std::endl;
        
        // Show class labels
        auto labels = arff.getLabels();
        std::cout << "Classes: ";
        for (const auto& label : labels) {
            std::cout << label << " ";
        }
        std::cout << std::endl;
        
        // Show which features are numeric
        auto numericFeatures = arff.getNumericAttributes();
        for (const auto& [feature, isNumeric] : numericFeatures) {
            std::cout << feature << ": " << (isNumeric ? "numeric" : "categorical") << std::endl;
        }
        
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}
```

## Supported ARFF Features

- ✅ Numeric attributes (`@attribute feature REAL/INTEGER/NUMERIC`)
- ✅ Categorical attributes (`@attribute feature {value1,value2,...}`)
- ✅ Comments (lines starting with `%`)
- ✅ Missing values (lines with `?` are skipped and counted, see
  `getMissingValueLines()`)
- ✅ Sparse rows (`{0 5.0, 3 b}`), mixable with dense ones
- ✅ Nominal declarations honoured on request (`setUseDeclaredStates()`)
- ✅ Flexible class attribute positioning
- ✅ Case-insensitive keywords (`@attribute`, `@ATTRIBUTE`, `@Attribute`)
- ✅ Locale-independent numeric parsing

## Error Handling

The library throws `std::invalid_argument` for problems with the file:
- Unable to open file
- No attributes found in file
- Duplicate attribute name
- Specified class name not found

and `std::logic_error` for misuse of the API:
- `getX()` / `moveX()` called on data loaded with `DataLayout::SampleMajor`

## Development

### Building and Testing

```bash
# Build and run tests
make build && make test

# Run tests with verbose output
make test opt="-s"

# Clean test artifacts
make clean
```

### Using CMake Directly

```bash
mkdir build_debug
cmake -S . -B build_debug -D CMAKE_BUILD_TYPE=Debug -D ENABLE_TESTING=ON
cmake --build build_debug -t unit_tests_arffFiles
cd build_debug/tests && ./unit_tests_arffFiles
```

## License

This project is licensed under the MIT License - see the [LICENSE](LICENSE) file for details.

## Contributing

Contributions are welcome! Please feel free to submit a Pull Request.
