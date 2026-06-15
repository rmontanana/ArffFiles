# Release Plan for ArffFiles v2.0.0

**Status**: Implemented (pending release tag)  **Target Release Date**: TBD  
**Version Strategy**: Major Version (Breaking Changes)  
**Last Updated**: 2026-06-14

---

## 1. Release Goals

### 1.1 Primary Objectives

The v2.0.0 release aims to modernize the ArffFiles library architecture while maintaining backward compatibility where possible and introducing significant API improvements:

- **Modular Architecture**: Refactor from single-header to modular structure with clear separation of concerns
- **Namespace Organization**: Move from global class to `ArffFiles` namespace for better API organization
- **Modern C++ Patterns**: Embrace C++17 best practices including move semantics, fluent API, and type safety
- **Improved Data Layout**: Introduce `DataLayout` enum for flexible memory organization (FeatureMajor vs SampleMajor)
- **Encapsulated Components**: Create dedicated classes for encoding (`ArffEncoder`), data storage (`ArffData`), and implementation (`ArffFilesImpl`)

### 1.2 Breaking Changes

The v2.0.0 release includes several breaking changes that require user code updates:

| **Change** | **v1.x** | **v2.0** | **Migration Required** |
|------------|----------|----------|------------------------|
| **Namespace** | Global `ArffFiles` class | `ArffFiles::ArffFiles` | Yes |
| **Include Path** | `#include "ArffFiles.hpp"` | `#include "ArffFiles/ArffFiles.hpp"` | Yes |
| **Default Layout** | Feature-major only | Sample-major (ML-friendly) | No (configurable) |
| **Class Position** | `classLast` boolean | `DataLayout` enum | No (fluent API) |

### 1.3 Backward Compatible Changes

Some improvements will be available without breaking existing code:

- Enhanced error messages with more context
- Additional utility functions (static trim, split)
- Extended ARFF format support (DATE, STRING attributes)
- Improved security validation (path traversal, resource limits)
- Better documentation and examples

---

## 2. Version Strategy

### 2.1 Version Number Decision

**Decision**: **v2.0.0** (Major Version)

**Rationale**:
- Namespace change from global to `ArffFiles::`
- Include path change requires user code updates
- DataLayout default change may affect performance characteristics
- Modular architecture is a significant structural change

### 2.2 Version Update Locations

The following files need version updates:

#### CMake Configuration
```cmake
# CMakeLists.txt (Line 4)
project(ArffFiles
  VERSION 2.0.0  # Update from 1.2.1
  ...
)
```

#### Configuration Header
```c
// config/config.h.in
#define ARFFLIB_VERSION_MAJOR 2
#define ARFFLIB_VERSION_MINOR 0
#define ARFFLIB_VERSION_PATCH 0

#define ARFFLIB_VERSION "2.0.0"
```

#### Main Header File
```cpp
// ArffFiles_v2.0.0.hpp (or consolidated ArffFiles.hpp)
#ifndef ARFFLIB_VERSION
#define ARFFLIB_VERSION "2.0.0"
#endif
```

#### Conan Package
```python
# conanfile.py
class ArffFilesConan(ConanFile):
    name = "arff-files"
    version = "2.0.0"  # Update from X.X.X
    ...
```

### 2.3 CHANGELOG.md Updates

Add v2.0.0 section at the top (see full plan for details).

---

## 3. Code Structure Decisions

### 3.1 Architecture Overview

**Decision**: **Modular Structure with Single-Header Fallback**

**Rationale**:
- Modular structure for maintainability and clarity
- Single-header fallback for easy integration
- Clear separation of concerns for future development

### 3.2 Modular Structure Design

```
include/ArffFiles/
├── ArffEncoder.hpp      # Categorical encoding logic
├── ArffData.hpp         # Data storage with layout support
├── ArffFilesImpl.hpp    # Core implementation
└── ArffFiles.hpp        # Main public header (aggregates all)
```

### 3.3 Component Responsibilities

#### ArffEncoder.hpp
```cpp
namespace ArffFiles {

class ArffEncoder {
public:
    // Encode categorical labels to numeric codes
    std::vector<int> encode(const std::vector<std::string>& labels);
    int encodeLabel(const std::string& label);
    
    // Query methods
    size_t size() const;
    bool hasLabel(const std::string& label) const;
    std::vector<std::string> getLabels() const;
    
    // Reverse lookup
    std::string getLabelAt(int code) const;
    int getCodeFor(const std::string& label) const;
    
    // State management
    void clear();
    bool empty() const;

private:
    std::map<std::string, int> labelMap_;
    std::vector<std::string> labelVector_;
};

} // namespace ArffFiles
```

#### ArffData.hpp
```cpp
namespace ArffFiles {

enum class DataLayout {
    FeatureMajor,  // X[feature][sample] - original layout
    SampleMajor    // X[sample][feature] - ML framework friendly
};

class ArffData {
public:
    void initialize(size_t numFeatures, size_t numSamples, DataLayout layout);
    
    // Data access
    void set(size_t featureIdx, size_t sampleIdx, float value);
    float get(size_t featureIdx, size_t sampleIdx) const;
    
    // Label management
    void setLabel(size_t sampleIdx, int label);
    int getLabel(size_t sampleIdx) const;
    
    // Feature access
    std::vector<float>& getFeature(size_t featureIdx);
    const std::vector<float>& getFeature(size_t featureIdx) const;
    
    // Sample access
    std::vector<float> getSample(size_t sampleIdx) const;
    
    // Bulk operations
    std::vector<std::vector<float>>& getFeatures();
    std::vector<int>& getLabels();
    
    // Move operations
    std::pair<std::vector<std::vector<float>>, std::vector<int>> moveData();
    
    // Metadata
    size_t getNumFeatures() const;
    size_t getNumSamples() const;
    DataLayout getLayout() const;
    bool empty() const;
    void reset();

private:
    DataLayout layout_;
    size_t numFeatures_, numSamples_;
    std::vector<std::vector<float>> data_;
    std::vector<float> flatData_;
    std::vector<int> labels_;
};

} // namespace ArffFiles
```

#### ArffFilesImpl.hpp
```cpp
namespace ArffFiles {

class ArffFilesImpl {
public:
    // Main parsing methods
    void parseHeader(const std::string& fileName);
    void parseData(const std::string& fileName, DataLayout layout);
    
    // Helper methods
    void selectClassAttribute(const std::string& name);
    void parseAttributeLine(const std::string& line);
    bool isNumericAttribute(const std::string& type) const;
    
    // Validation
    static void validateFilePath(const std::string& fileName);
    static void validateResourceLimits(const std::string& fileName, ...);
    static bool containsMissingValue(const std::string& line);
    
    // Static summary methods
    static ArffSummary summarizeFile(const std::string& fileName, bool classLast);
    static ArffSummary summarizeFile(const std::string& fileName, const std::string& className);
    static int parseArffFile(const std::string& fileName, ...);

private:
    ArffData data_;
    std::vector<std::string> lines_;
    std::vector<std::pair<std::string, std::string>> attributes_;
    std::map<std::string, bool> numericFeatures_;
    std::map<std::string, std::vector<std::string>> states_;
    std::string className_, classType_;
    std::vector<std::vector<std::string>> categoricalData_;
    ArffEncoder encoder_;
};

} // namespace ArffFiles
```

#### ArffFiles.hpp (Main Header)
```cpp
#ifndef ARFFFILES_HPP
#define ARFFFILES_HPP

// Modular includes
#include "ArffFiles/ArffEncoder.hpp"
#include "ArffFiles/ArffData.hpp"
#include "ArffFiles/ArffFilesImpl.hpp"

// Main class (aggregates implementation)
namespace ArffFiles {

class ArffFiles : public ArffFilesImpl {
public:
    // Constructors
    ArffFiles() = default;
    
    // Fluent API methods
    ArffFiles& load(const std::string& fileName);
    ArffFiles& load(const std::string& fileName, DataLayout layout);
    ArffFiles& load(const std::string& fileName, bool classLast);
    ArffFiles& load(const std::string& fileName, const std::string& className);
    
    // Convenience methods
    ArffFiles& withClassLast(const std::string& fileName);
    ArffFiles& withClassFirst(const std::string& fileName);
    ArffFiles& withClassNamed(const std::string& fileName, const std::string& className);
    
    // Static summary methods
    static ArffSummary summary(const std::string& fileName);
    static ArffSummary summary(const std::string& fileName, bool classLast);
    static ArffSummary summary(const std::string& fileName, const std::string& className);
    
    // Getters (from ArffFilesImpl)
    std::vector<std::vector<float>>& getX();
    std::vector<int>& getY();
    std::string getClassName() const;
    std::string getClassType() const;
    std::map<std::string, std::vector<std::string>> getStates() const;
    std::vector<std::string> getLabels() const;
    
    // Move-enabled getters
    std::vector<std::vector<float>> moveX() noexcept;
    std::vector<int> moveY() noexcept;
    
    // Utility
    std::string version() const;
    DataLayout getLayout() const;
    
    // Static utilities (from global functions)
    static std::string trim(const std::string& source);
    std::vector<std::string> split(const std::string& text, char delimiter);
};

} // namespace ArffFiles

#endif // ARFFFILES_HPP
```

### 3.3 Single-Header Fallback (Optional)

For users who prefer single-header distribution, provide:

```cpp
// ArffFiles_single.hpp (auto-generated from modular)
// Includes all modular components in one file
```

This can be generated automatically using a build script or CMake target.

---

## 4. API Changes

### 4.1 Namespace Organization

**Current (v1.x)**:
```cpp
class ArffFiles {
    // All methods in global class
};
```

**Proposed (v2.0)**:
```cpp
namespace ArffFiles {

class ArffEncoder { /* ... */ };
class ArffData { /* ... */ };
class ArffFilesImpl { /* ... */ };

class ArffFiles : public ArffFilesImpl {
    // Public API with fluent methods
};

} // namespace ArffFiles
```

### 4.2 Fluent API Methods

Add method chaining capability:

```cpp
// Example usage
ArffFiles arff;
arff.withClassLast("dataset.arff")
    .withClassFirst("another.arff")
    .withClassNamed("data.arff", "target");
```

### 4.3 DataLayout Enum

Introduce layout specification:

```cpp
enum class DataLayout {
    FeatureMajor,  // X[feature][sample] - original layout
    SampleMajor    // X[sample][feature] - ML framework friendly
};

// Usage
arff.load("dataset.arff", DataLayout::SampleMajor);
```

### 4.4 Backward Compatibility Layer

To maintain some backward compatibility, provide type aliases:

```cpp
// In config or main header
using ArffFiles_v1 = ArffFiles;  // v1.x compatible API
```

### 4.5 API Migration Guide

**Before (v1.x)**:
```cpp
ArffFiles arff;
arff.load("data.arff", true);
auto X = arff.getX();
auto y = arff.getY();
```

**After (v2.0)**:
```cpp
#include "ArffFiles/ArffFiles.hpp"

ArffFiles::ArffFiles arff;
arff.load("data.arff");  // Default: SampleMajor layout
auto X = arff.getX();
auto y = arff.getY();
```


---

## 5. Testing Strategy

### 5.1 Test Structure

```
tests/
├── data/              # Valid ARFF files
│   ├── iris.arff
│   ├── glass.arff
│   └── ...
├── error/             # Error test cases (new structure)
│   ├── duplicate_attributes.arff
│   └── ...
├── main.cpp           # Catch2 main
└── unit/              # Modular tests
    ├── test_v2_full.cc
    ├── test_v2_encoders.cc (NEW)
    ├── test_v2_data.cc (NEW)
    └── test_v2_api.cc (NEW)
```

### 5.2 Test Categories

#### v2.0 Test Suite Requirements

| Test File | Coverage | Status |
|-----------|----------|--------|
| `test_v2_full.cc` | Core functionality | ✅ Partial (in progress) |
| `test_v2_encoders.cc` | ArffEncoder class | ⏳ Not started |
| `test_v2_data.cc` | ArffData class | ⏳ Not started |
| `test_v2_api.cc` | Fluent API | ⏳ Not started |
| `test_v2_layout.cc` | DataLayout variants | ⏳ Not started |
| `test_v2_compatibility.cc` | v1.x compatibility | ⏳ Not started |

### 5.3 Test Requirements

**Must-Have Tests**:
- [ ] All v1.x tests pass with v2.0 (backward compatibility)
- [ ] ArffEncoder encoding/decoding tests
- [ ] ArffData layout tests (FeatureMajor vs SampleMajor)
- [ ] Fluent API method chaining tests
- [ ] Error handling tests (all error scenarios)
- [ ] Security tests (path traversal, resource limits)
- [ ] Large dataset tests (Adult dataset)
- [ ] Categorical feature tests (Glass dataset)
- [ ] Missing value tests
- [ ] Summary function tests

**Coverage Targets**:
- **Line Coverage**: > 90%
- **Branch Coverage**: > 85%
- **Test Cases**: > 100
- **Assertion Count**: > 500

### 5.4 Testing Commands

```bash
# Build tests
mkdir build_test && cd build_test
cmake -DENABLE_TESTING=ON ..
make

# Run all tests
./tests/unit_tests_arffFiles

# Run specific test suite
./tests/unit_tests_arffFiles "[v2][load]"

# Run with verbose output
./tests/unit_tests_arffFiles -s
```

---

## 6. Documentation Updates

### 6.1 README.md

Update to reflect v2.0 changes (see full plan for details).

### 6.2 Technical Documentation

#### MIGRATION_GUIDE.md (New)
Create a comprehensive migration guide:

```markdown
# Migration Guide: v1.x to v2.0

## Breaking Changes

### 1. Namespace Change

**Before**:
```cpp
#include "ArffFiles.hpp"
ArffFiles arff;
```

**After**:
```cpp
#include "ArffFiles/ArffFiles.hpp"
ArffFiles::ArffFiles arff;
```

### 2. Include Path

**Before**:
```cpp
#include "ArffFiles.hpp"
```

**After**:
```cpp
#include "ArffFiles/ArffFiles.hpp"
```

### 3. Default Data Layout

**Before**: Always FeatureMajor  
**After**: Default SampleMajor (configurable)

## New Features

### Fluent API

```cpp
// Method chaining
arff.withClassLast("data.arff")
    .withClassFirst("data.arff")
    .withClassNamed("data.arff", "target");
```

### DataLayout Selection

```cpp
// Choose layout for your use case
arff.load("data.arff", DataLayout::FeatureMajor);
arff.load("data.arff", DataLayout::SampleMajor);
```

### Modular Components

```cpp
// Use individual components
#include "ArffFiles/ArffEncoder.hpp"
#include "ArffFiles/ArffData.hpp"

ArffEncoder encoder;
ArffData data;
```

## Migration Checklist

- [ ] Update include paths
- [ ] Update namespace usage
- [ ] Choose appropriate data layout
- [ ] Update any code using private members
- [ ] Test with sample datasets
```

---

## 7. Conan Package Updates

### 7.1 conanfile.py Updates

Update version and export structure (see full plan for details).

### 7.2 Testing Conan Package

```bash
# Test local build
conan create . --version=2.0.0

# Test consumption
conan install --requires=arff-files/2.0.0 --output-folder=example --generator=CMakeDeps --generator=CMakeToolchain
```

---

## 8. Release Checklist

### 8.1 Pre-Release Tasks

- [ ] **Version Management**
  - [ ] Update `CMakeLists.txt` version to `2.0.0`
  - [ ] Update `config/config.h.in` version macros
  - [ ] Update `ArffFiles_v2.0.0.hpp` version
  - [ ] Update `conanfile.py` version to `2.0.0`

- [ ] **Code Structure**
  - [ ] Implement `ArffEncoder.hpp` module
  - [ ] Implement `ArffData.hpp` module
  - [ ] Implement `ArffFilesImpl.hpp` module
  - [ ] Create main `ArffFiles.hpp` aggregator
  - [ ] Verify all modular includes work
  - [ ] Create single-header fallback `ArffFiles_single.hpp` (optional)

- [ ] **API Implementation**
  - [ ] Implement `DataLayout` enum
  - [ ] Implement fluent API methods
  - [ ] Implement all getters and setters
  - [ ] Verify move semantics work correctly
  - [ ] Test backward compatibility where possible

### 8.2 Testing Tasks

- [ ] **Unit Tests** (see section 5.3)

- [ ] **Integration Tests**
  - [ ] Test with real ARFF datasets
  - [ ] Verify Conan package installation
  - [ ] Test CMake integration
  - [ ] Verify include paths work correctly

- [ ] **Documentation Tests**
  - [ ] README examples compile and run
  - [ ] Migration guide covers all breaking changes
  - [ ] Technical report updated with v2.0 changes

### 8.3 Documentation Tasks

- [ ] **README.md** - Updated for v2.0
- [ ] **CHANGELOG.md** - v2.0.0 section with all changes
- [ ] **MIGRATION_GUIDE.md** - New file for upgrading from v1.x
- [ ] **TECHNICAL_REPORT.md** - Updated for v2.0
- [ ] **CLAUDE.md** - Updated for v2.0
- [ ] **Code Documentation** - Document all public classes with Doxygen

### 8.4 Conan Package Tasks

- [ ] **Package Testing**
  - [ ] Verify conanfile.py version is 2.0.0
  - [ ] Test local conan build: `conan create . --version=2.0.0`
  - [ ] Test package consumption in example project
  - [ ] Verify all headers are included in package

- [ ] **Package Metadata**
  - [ ] Update description if needed
  - [ ] Verify topics are correct
  - [ ] Check URL and homepage

### 8.5 Final Verification

- [ ] **Code Quality**
  - [ ] Run static analysis (clang-tidy, cppcheck)
  - [ ] Verify no memory leaks (valgrind)
  - [ ] Check for compiler warnings
  - [ ] Verify C++17 compatibility

- [ ] **Build Verification**
  - [ ] Clean build from scratch
  - [ ] Debug build works
  - [ ] Release build works
  - [ ] Tests pass on all platforms

- [ ] **Documentation Verification**
  - [ ] README examples compile
  - [ ] Migration guide complete
  - [ ] API documentation complete

### 8.6 Release Steps

- [ ] **Version Control**
  - [ ] Update CHANGELOG.md with release date
  - [ ] Review all changes
  - [ ] Merge to main branch
  - [ ] Create release tag: `git tag -a v2.0.0 -m "Version 2.0.0"`

- [ ] **Conan Upload**
  - [ ] Build package: `conan create . --version=2.0.0`
  - [ ] Upload to Conan center: `conan upload -r=conan-center arff-files/2.0.0`
  - [ ] Verify package installation from remote

- [ ] **GitHub/Gitea Release**
  - [ ] Create release on GitHub
  - [ ] Upload artifacts (if any)
  - [ ] Write release notes
  - [ ] Publish release

- [ ] **Post-Release**
  - [ ] Update website/documentation
  - [ ] Announce release (if applicable)
  - [ ] Close v2.0.0 milestone
  - [ ] Update roadmap for v2.1

---

## 9. Timeline Estimate

| Phase | Tasks | Estimated Time |
|-------|-------|----------------|
| **Code Structure** | Modular implementation | 3-4 days |
| **API Development** | Fluent API, DataLayout | 2-3 days |
| **Testing** | Unit, integration, v1.x compatibility | 3-4 days |
| **Documentation** | README, migration guide, examples | 2-3 days |
| **Conan Package** | Package updates, testing | 1-2 days |
| **Final Verification** | QA, build verification | 2-3 days |
| **Release** | Tagging, uploading, announcements | 0.5-1 day |
| **Total** | | **14-20 days** |

---

## 10. Risk Assessment

| Risk | Impact | Mitigation |
|------|--------|------------|
| **Breaking Changes Too Major** | High | Provide migration guide, maintain some compatibility where possible |
| **Test Coverage Gaps** | High | Extensive testing, v1.x compatibility verification |
| **Conan Package Issues** | Medium | Test package locally, verify all files included |
| **Documentation Incomplete** | Medium | Create migration guide, update examples |
| **Performance Regression** | Medium | Benchmark tests, verify hot paths optimized |

---

## 11. Future Considerations (v2.1+)

- [ ] Performance improvements (SIMD, parallel processing)
- [ ] Additional ARFF format support (extended types)
- [ ] Configuration API (limits, validation options)
- [ ] Plugin system for custom attribute types
- [ ] Streaming ARFF parsing for very large files
- [ ] GPU acceleration for data transformations

---

## Appendix: Files Checklist

### Files to Create/Modify

#### Version Updates
- [ ] `CMakeLists.txt` - Version 2.0.0
- [ ] `config/config.h.in` - Version macros
- [ ] `ArffFiles_v2.0.0.hpp` - Version define
- [ ] `conanfile.py` - Version 2.0.0

#### New Modular Files
- [ ] `include/ArffFiles/ArffEncoder.hpp`
- [ ] `include/ArffFiles/ArffData.hpp`
- [ ] `include/ArffFiles/ArffFilesImpl.hpp`
- [ ] `include/ArffFiles/ArffFiles.hpp` (main)
- [ ] `ArffFiles_v2.0.0.hpp` (single-header fallback)

#### Documentation
- [ ] `README.md` - Updated for v2.0
- [ ] `CHANGELOG.md` - v2.0.0 section
- [ ] `MIGRATION_GUIDE.md` - New file
- [ ] `TECHNICAL_REPORT.md` - Updated for v2.0
- [ ] `CLAUDE.md` - Updated for v2.0

#### Tests
- [ ] `tests/unit/test_v2_encoders.cc` (NEW)
- [ ] `tests/unit/test_v2_data.cc` (NEW)
- [ ] `tests/unit/test_v2_api.cc` (NEW)
- [ ] `tests/unit/test_v2_layout.cc` (NEW)
- [ ] `tests/unit/test_v2_compatibility.cc` (NEW)

#### Conan
- [ ] `conanfile.py` - Updated to 2.0.0

---

**Document Version**: 1.0  
**Last Updated**: 2025-06-14  
**Next Review**: After implementation phase

---

## 12. Detailed Implementation Notes

### 12.1 Header File Organization

When implementing the modular structure, follow these conventions:

#### Header Guards
```cpp
#ifndef ARFFFILES_ENCODER_HPP
#define ARFFFILES_ENCODER_HPP

namespace ArffFiles {

// Class implementation

} // namespace ArffFiles

#endif // ARFFFILES_ENCODER_HPP
```

#### Include Dependencies
- Each module should only include what it needs
- Avoid circular dependencies
- Use forward declarations where possible

#### Namespace Consistency
- All public API classes in `ArffFiles` namespace
- Internal implementation in `ArffFiles::detail` namespace (if needed)

### 12.2 Version Detection in Conan

The conanfile.py already extracts version from CMakeLists.txt. This is good practice - keep it.

### 12.3 Backward Compatibility Strategy

To minimize disruption for existing users:

1. **Document all breaking changes clearly**
2. **Provide migration scripts where possible**
3. **Maintain v1.x branch for bug fixes**
4. **Offer both modular and single-header distribution**

### 12.4 Testing Approach

#### Test Organization
- Group tests by component: `test_v2_encoders.cc`, `test_v2_data.cc`, etc.
- Use Catch2 tags for easy filtering: `[v2][load]`, `[v2][encoding]`, etc.
- Include performance benchmarks for critical paths

#### Test Data
- Include small test datasets (iris, glass)
- Include large test datasets (adult) for performance
- Include edge cases (empty, malformed, security)

### 12.5 Build System Integration

#### CMake Configuration
```cmake
# In include/ArffFiles/ArffFiles.hpp
# Modular includes will work with this include path:
# target_include_directories(ArffFiles INTERFACE "include")
```

#### Conan Package
- Export modular headers: `include/ArffFiles/*.hpp`
- Export single-header fallback: `ArffFiles_v2.0.0.hpp`
- Ensure both work correctly

### 12.6 Error Handling

- Use descriptive exception messages with context
- Include file name, line number (where possible), and specific error
- Follow C++ best practices (std::invalid_argument, std::runtime_error)

### 12.7 Documentation Standards

#### Doxygen Comments
```cpp
/**
 * @brief Encode categorical labels to numeric codes
 * 
 * @param labels Vector of categorical labels
 * @return Vector of numeric codes
 * 
 * @example
 * ArffEncoder encoder;
 * auto codes = encoder.encode({"cat", "dog", "cat"});
 * // Returns: {0, 1, 0}
 */
std::vector<int> encode(const std::vector<std::string>& labels);
```

#### README Examples
- All examples should compile and run
- Test examples as part of CI/CD
- Include both simple and advanced examples

---

## 13. Verification Checklist

### Before Merge to Main

- [ ] All tests pass (v1.x compatibility + v2.0 new tests)
- [ ] Code coverage > 90%
- [ ] No compiler warnings
- [ ] Static analysis passes
- [ ] Memory leak check passes (valgrind)
- [ ] Documentation complete and reviewed
- [ ] CHANGELOG.md updated
- [ ] README.md updated with v2.0 changes
- [ ] MIGRATION_GUIDE.md created
- [ ] Conan package tested and working
- [ ] CMake integration verified

### Before Release

- [ ] Version numbers consistent across all files
- [ ] Git tag created: `v2.0.0`
- [ ] Release notes written
- [ ] Conan package uploaded
- [ ] GitHub/Gitea release published
- [ ] Documentation deployed
- [ ] Announcement prepared (if needed)

---

## 14. Contact and Support

For questions about this release plan or the v2.0.0 implementation:

- **Project**: https://github.com/rmontanana/ArffFiles
- **Issues**: https://github.com/rmontanana/ArffFiles/issues
- **Documentation**: See README.md and MIGRATION_GUIDE.md

---

*This release plan document will be updated as the v2.0.0 development progresses.*
