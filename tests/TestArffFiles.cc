#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include "ArffFiles/ArffFiles.hpp"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <clocale>

// The reader now lives in namespace ArffFiles; alias it for concise test code.
using Arff = ArffFiles::ArffFiles;
using ArffFiles::ArffEncoder;
using ArffFiles::ArffData;
using ArffFiles::DataLayout;

class Paths {
public:
    static std::string datasets(const std::string& name)
    {
        std::string path = { arffFiles_data_path.begin(), arffFiles_data_path.end() };
        std::string file_name = path + name + ".arff";
        return file_name;
    }

    static std::string error_datasets(const std::string& name)
    {
        std::string path = { arffFiles_data_path.begin(), arffFiles_data_path.end() };
        // Replace "data/" with "error_data/"
        path = path.substr(0, path.length() - 5) + "error_data/";
        std::string file_name = path + name + ".arff";
        return file_name;
    }
};

TEST_CASE("Version Test", "[ArffFiles]")
{
    Arff arff;
    REQUIRE(arff.version() == "2.0.0");
}
TEST_CASE("Load Test", "[ArffFiles]")
{
    Arff arff;
    arff.load(Paths::datasets("iris"));
    REQUIRE(arff.getClassName() == "class");
    REQUIRE(arff.getClassType() == "{Iris-setosa,Iris-versicolor,Iris-virginica}");
    REQUIRE(arff.getLabels().size() == 3);
    REQUIRE(arff.getLabels()[0] == "Iris-setosa");
    REQUIRE(arff.getLabels()[1] == "Iris-versicolor");
    REQUIRE(arff.getLabels()[2] == "Iris-virginica");
    REQUIRE(arff.getSize() == 150);
    REQUIRE(arff.getX().size() == 4);  // 4 features
    for (int i = 0; i < 4; ++i) {
        REQUIRE(arff.getX()[i].size() == 150);  // 150 samples per feature
    }
    // Test first 4 samples: X[feature][sample]
    auto expected = std::vector<std::vector<float>>{
        {5.1, 4.9, 4.7, 4.6},  // Feature 0 (sepallength)
        {3.5, 3.0, 3.2, 3.1},  // Feature 1 (sepalwidth)
        {1.4, 1.4, 1.3, 1.5},  // Feature 2 (petallength)
        {0.2, 0.2, 0.2, 0.2}   // Feature 3 (petalwidth)
    };
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j)
            REQUIRE(arff.getX()[i][j] == Catch::Approx(expected[i][j]));
    }
    auto expected_y = std::vector<int>{ 2, 2, 2, 2 };
    for (int i = 120; i < 124; ++i)
        REQUIRE(arff.getY()[i] == expected_y[i - 120]);
    auto expected_attributes = std::vector<std::pair<std::string, std::string>>{
        {"sepallength", "REAL"},
        {"sepalwidth", "REAL"},
        {"petallength", "REAL"},
        {"petalwidth", "REAL"}
    };
    for (size_t i = 0; i < arff.getAttributes().size(); ++i) {
        REQUIRE(arff.getAttributes()[i].first == expected_attributes[i].first);
        REQUIRE(arff.getAttributes()[i].second == expected_attributes[i].second);
    }
}
TEST_CASE("Load with class name", "[ArffFiles]")
{
    Arff arff;
    arff.load(Paths::datasets("glass"), std::string("Type"));
    REQUIRE(arff.getClassName() == "Type");
    REQUIRE(arff.getClassType() == "{ 'build wind float', 'build wind non-float', 'vehic wind float', 'vehic wind non-float', containers, tableware, headlamps}");
    REQUIRE(arff.getLabels().size() == 6);
    REQUIRE(arff.getLabels()[0] == "build wind float");
    REQUIRE(arff.getLabels()[1] == "vehic wind float");
    REQUIRE(arff.getLabels()[2] == "tableware");
    REQUIRE(arff.getLabels()[3] == "build wind non-float");
    REQUIRE(arff.getLabels()[4] == "headlamps");
    REQUIRE(arff.getLabels()[5] == "containers");
    REQUIRE(arff.getSize() == 214);
    REQUIRE(arff.getX().size() == 9);  // 9 features
    for (int i = 0; i < 9; ++i) {
        REQUIRE(arff.getX()[i].size() == 214);  // 214 samples per feature
    }
    // Test first 4 samples: X[feature][sample]
    std::vector<std::vector<float>> expected = {
        {1.51793, 1.51643, 1.51793, 1.51299},  // Feature 0
        {12.79, 12.16, 13.21, 14.4},           // Feature 1
        {3.5, 3.52, 3.48, 1.74},               // Feature 2
        {1.12, 1.35, 1.41, 1.54}               // Feature 3
    };
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j)
            REQUIRE(arff.getX()[i][j] == Catch::Approx(expected[i][j]));
    }
    auto expected_y = std::vector<int>{ 3, 0, 3, 3 };
    for (int i = 120; i < 124; ++i)
        REQUIRE(arff.getY()[i] == expected_y[i - 120]);
}
TEST_CASE("Load with class name as first attribute", "[ArffFiles]")
{
    Arff arff;
    arff.load(Paths::datasets("kdd_JapaneseVowels"), false);
    REQUIRE(arff.getClassName() == "speaker");
    auto expected = std::vector<std::vector<float>>{ {
        {1, 1, 1, 1},
        {1, 2, 3, 4 },
        {1.86094, 1.89165, 1.93921, 1.71752},
        {-0.207383, -0.193249, -0.239664, -0.218572} }
    };
    auto X = arff.getX();
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j)
            REQUIRE(X[i][j] == Catch::Approx(expected[i][j]));
    }
    auto expected_y = std::vector<int>{ 0, 0, 0, 0 };
    for (int i = 120; i < 124; ++i)
        REQUIRE(arff.getY()[i] == expected_y[i - 120]);
}
TEST_CASE("Adult dataset", "[ArffFiles]")
{
    Arff arff;
    arff.load(Paths::datasets("adult"), std::string("class"));
    REQUIRE(arff.getClassName() == "class");
    REQUIRE(arff.getClassType() == "{ >50K, <=50K }");
    REQUIRE(arff.getLabels().size() == 2);
    REQUIRE(arff.getLabels()[0] == "<=50K");
    REQUIRE(arff.getLabels()[1] == ">50K");
    REQUIRE(arff.getSize() == 45222);
    auto X = arff.getX();
    REQUIRE(X[0][0] == 25);
    REQUIRE(X[1][0] == 0);
    REQUIRE(X[2][0] == 226802);
    REQUIRE(X[3][0] == 0);
    REQUIRE(X[4][0] == 7);
    REQUIRE(X[5][0] == 0);
    REQUIRE(X[6][0] == 0);
    REQUIRE(X[7][0] == 0);
    REQUIRE(X[8][0] == 0);
    REQUIRE(X[9][0] == 0);
    REQUIRE(X[10][0] == 0);
    REQUIRE(X[11][0] == 0);
    REQUIRE(X[12][0] == 40);
    REQUIRE(X[13][0] == 0);
}

// Error Handling Tests
TEST_CASE("Input Validation Errors", "[ArffFiles][Error]")
{
    Arff arff;

    SECTION("Empty filename")
    {
        REQUIRE_THROWS_AS(arff.load(""), std::invalid_argument);
        REQUIRE_THROWS_WITH(arff.load(""), "File name cannot be empty");
    }

    SECTION("Nonexistent file")
    {
        REQUIRE_THROWS_AS(arff.load("nonexistent_file.arff"), std::invalid_argument);
        REQUIRE_THROWS_WITH(arff.load("nonexistent_file.arff"), Catch::Matchers::ContainsSubstring("Unable to open file"));
    }

    // TODO: These tests need refinement to trigger the validation conditions properly
    // SECTION("Empty class name") {
    //     REQUIRE_THROWS_AS(arff.load(Paths::datasets("iris"), ""), std::invalid_argument);
    //     REQUIRE_THROWS_WITH(arff.load(Paths::datasets("iris"), ""), "Class name cannot be empty");
    // }

    // SECTION("Invalid class name") {
    //     REQUIRE_THROWS_AS(arff.load(Paths::datasets("iris"), "nonexistent_class"), std::invalid_argument);
    //     REQUIRE_THROWS_WITH(arff.load(Paths::datasets("iris"), "nonexistent_class"), 
    //                        Catch::Matchers::ContainsSubstring("Class name 'nonexistent_class' not found"));
    // }
}

TEST_CASE("File Structure Validation Errors", "[ArffFiles][Error]")
{
    Arff arff;

    SECTION("No attributes defined")
    {
        REQUIRE_THROWS_AS(arff.load(Paths::error_datasets("empty_attributes")), std::invalid_argument);
        REQUIRE_THROWS_WITH(arff.load(Paths::error_datasets("empty_attributes")), "No attributes found in file");
    }

    SECTION("No data samples")
    {
        REQUIRE_THROWS_AS(arff.load(Paths::error_datasets("no_data")), std::invalid_argument);
        REQUIRE_THROWS_WITH(arff.load(Paths::error_datasets("no_data")), "No data samples found in file");
    }

    SECTION("Duplicate attribute names")
    {
        REQUIRE_THROWS_AS(arff.load(Paths::error_datasets("duplicate_attributes")), std::invalid_argument);
        REQUIRE_THROWS_WITH(arff.load(Paths::error_datasets("duplicate_attributes")),
            Catch::Matchers::ContainsSubstring("Duplicate attribute name"));
    }

    // TODO: This test needs a better test case to trigger empty attribute name validation
    // SECTION("Empty attribute name") {
    //     REQUIRE_THROWS_AS(arff.load(Paths::error_datasets("empty_attribute_name")), std::invalid_argument);
    //     REQUIRE_THROWS_WITH(arff.load(Paths::error_datasets("empty_attribute_name")), 
    //                        Catch::Matchers::ContainsSubstring("Empty attribute name"));
    // }

    SECTION("Empty attribute type")
    {
        REQUIRE_THROWS_AS(arff.load(Paths::error_datasets("empty_attribute_type")), std::invalid_argument);
        REQUIRE_THROWS_WITH(arff.load(Paths::error_datasets("empty_attribute_type")),
            Catch::Matchers::ContainsSubstring("Empty attribute type"));
    }
}

TEST_CASE("Data Parsing Validation Errors", "[ArffFiles][Error]")
{
    Arff arff;

    SECTION("Wrong number of tokens")
    {
        REQUIRE_THROWS_AS(arff.load(Paths::error_datasets("wrong_token_count")), std::invalid_argument);
        REQUIRE_THROWS_WITH(arff.load(Paths::error_datasets("wrong_token_count")),
            Catch::Matchers::ContainsSubstring("has") &&
            Catch::Matchers::ContainsSubstring("tokens, expected"));
    }

    SECTION("Invalid numeric value")
    {
        REQUIRE_THROWS_AS(arff.load(Paths::error_datasets("invalid_numeric")), std::invalid_argument);
        REQUIRE_THROWS_WITH(arff.load(Paths::error_datasets("invalid_numeric")),
            Catch::Matchers::ContainsSubstring("Invalid numeric value"));
    }

    // TODO: This test needs a better test case to trigger empty class label validation
    // SECTION("Empty class label") {
    //     REQUIRE_THROWS_AS(arff.load(Paths::error_datasets("empty_class_label")), std::invalid_argument);
    //     REQUIRE_THROWS_WITH(arff.load(Paths::error_datasets("empty_class_label")), 
    //                        Catch::Matchers::ContainsSubstring("Empty class label"));
    // }

    SECTION("Empty categorical value")
    {
        REQUIRE_THROWS_AS(arff.load(Paths::error_datasets("empty_categorical")), std::invalid_argument);
        REQUIRE_THROWS_WITH(arff.load(Paths::error_datasets("empty_categorical")),
            Catch::Matchers::ContainsSubstring("Empty categorical value"));
    }
}

TEST_CASE("Missing Value Detection", "[ArffFiles][MissingValues]")
{
    Arff arff;

    SECTION("Quoted question marks should not be treated as missing")
    {
        // This should NOT throw an error - quoted question marks are valid data
        REQUIRE_NOTHROW(arff.load(Paths::error_datasets("quoted_question_mark")));
        // Note: This test would need a valid quoted string ARFF for string attributes
        // For now, it tests that our quote detection logic works
    }
}

TEST_CASE("Path Validation Security", "[ArffFiles][Security]")
{
    Arff arff;

    SECTION("Path traversal attempts should be blocked")
    {
        REQUIRE_THROWS_AS(arff.load("../../../etc/passwd"), std::invalid_argument);
        REQUIRE_THROWS_WITH(arff.load("../../../etc/passwd"), "Path traversal detected in file path: ../../../etc/passwd");

        REQUIRE_THROWS_AS(arff.load("..\\..\\windows\\system32\\config\\sam"), std::invalid_argument);
        REQUIRE_THROWS_WITH(arff.load("..\\..\\windows\\system32\\config\\sam"), "Path traversal detected in file path: ..\\..\\windows\\system32\\config\\sam");
    }

    SECTION("Path validation should work for valid paths")
    {
        // Valid paths should still work and go through validation without issues
        // This verifies that our validation doesn't break normal functionality
        REQUIRE_NOTHROW(Arff::summary(Paths::datasets("iris")));
    }

    SECTION("Excessively long paths should be blocked")
    {
        std::string longPath(5000, 'a');
        longPath += ".arff";
        REQUIRE_THROWS_AS(arff.load(longPath), std::invalid_argument);
        REQUIRE_THROWS_WITH(arff.load(longPath), Catch::Matchers::ContainsSubstring("File path too long"));
    }

    SECTION("Summary functions should also validate paths")
    {
        REQUIRE_THROWS_AS(Arff::summary("../../../etc/passwd"), std::invalid_argument);
        REQUIRE_THROWS_WITH(Arff::summary("../../../etc/passwd"), "Path traversal detected in file path: ../../../etc/passwd");

        REQUIRE_THROWS_AS(Arff::summary("../malicious.arff", "class"), std::invalid_argument);
        REQUIRE_THROWS_WITH(Arff::summary("../malicious.arff", "class"), "Path traversal detected in file path: ../malicious.arff");
    }

    SECTION("Valid relative paths should still work")
    {
        // This should NOT throw - valid relative paths are allowed
        REQUIRE_NOTHROW(Arff::summary(Paths::datasets("iris")));
    }
}

TEST_CASE("Summary Functionality", "[ArffFiles][Summary]")
{
    SECTION("Basic summary with class last")
    {
        auto summary = Arff::summary(Paths::datasets("iris"));

        REQUIRE(summary.numSamples == 150);
        REQUIRE(summary.numFeatures == 4);
        REQUIRE(summary.numClasses == 3);
        REQUIRE(summary.className == "class");
        REQUIRE(summary.classType == "{Iris-setosa,Iris-versicolor,Iris-virginica}");
        REQUIRE(summary.classLabels.size() == 3);
        REQUIRE(summary.featureInfo.size() == 4);

        // Check feature information
        REQUIRE(summary.featureInfo[0].first == "sepallength");
        REQUIRE(summary.featureInfo[0].second == "REAL");
        REQUIRE(summary.featureInfo[1].first == "sepalwidth");
        REQUIRE(summary.featureInfo[1].second == "REAL");
        REQUIRE(summary.featureInfo[2].first == "petallength");
        REQUIRE(summary.featureInfo[2].second == "REAL");
        REQUIRE(summary.featureInfo[3].first == "petalwidth");
        REQUIRE(summary.featureInfo[3].second == "REAL");
    }

    SECTION("Summary with specific class name")
    {
        auto summary = Arff::summary(Paths::datasets("glass"), "Type");

        REQUIRE(summary.numSamples == 214);
        REQUIRE(summary.numFeatures == 9);
        REQUIRE(summary.numClasses == 6);
        REQUIRE(summary.className == "Type");
        REQUIRE(summary.classType == "{ 'build wind float', 'build wind non-float', 'vehic wind float', 'vehic wind non-float', containers, tableware, headlamps}");
        REQUIRE(summary.classLabels.size() == 6);
        REQUIRE(summary.featureInfo.size() == 9);
    }

    SECTION("Summary with class first")
    {
        auto summary = Arff::summary(Paths::datasets("kdd_JapaneseVowels"), false);

        REQUIRE(summary.className == "speaker");
        REQUIRE(summary.numFeatures > 0);
        REQUIRE(summary.numClasses > 0);
        REQUIRE(summary.numSamples > 0);
    }

    SECTION("Summary error handling")
    {
        REQUIRE_THROWS_AS(Arff::summary(""), std::invalid_argument);
        REQUIRE_THROWS_WITH(Arff::summary(""), "File name cannot be empty");

        REQUIRE_THROWS_AS(Arff::summary("nonexistent.arff"), std::invalid_argument);
        REQUIRE_THROWS_WITH(Arff::summary("nonexistent.arff"), Catch::Matchers::ContainsSubstring("Unable to open file"));

        std::cout << "Now it's time to test class name errors" << std::endl;
        REQUIRE_THROWS_AS(Arff::summary(Paths::datasets("iris"), ""), std::invalid_argument);
        REQUIRE_THROWS_WITH(Arff::summary(Paths::datasets("iris"), ""), "Class name cannot be empty");

        REQUIRE_THROWS_AS(Arff::summary(Paths::datasets("iris"), "nonexistent"), std::invalid_argument);
        REQUIRE_THROWS_WITH(Arff::summary(Paths::datasets("iris"), "nonexistent"), "Class name 'nonexistent' not found in attributes");
    }
}

// ==================== Modular component tests (v2.0.0) ====================

TEST_CASE("ArffEncoder basic encoding", "[ArffFiles][Encoder]")
{
    ArffEncoder encoder;
    auto codes = encoder.encode({ "cat", "dog", "cat", "bird", "dog" });
    REQUIRE(codes == std::vector<int>{ 0, 1, 0, 2, 1 });
    REQUIRE(encoder.size() == 3);
    REQUIRE(encoder.getLabels() == std::vector<std::string>{ "cat", "dog", "bird" });

    REQUIRE(encoder.hasLabel("dog"));
    REQUIRE_FALSE(encoder.hasLabel("fish"));
    REQUIRE(encoder.getCodeFor("bird") == 2);
    REQUIRE(encoder.getCodeFor("fish") == -1);
    REQUIRE(encoder.getLabelAt(0) == "cat");
    REQUIRE_THROWS_AS(encoder.getLabelAt(99), std::out_of_range);

    encoder.clear();
    REQUIRE(encoder.empty());
    REQUIRE(encoder.size() == 0);
}

TEST_CASE("DataLayout selection", "[ArffFiles][DataLayout]")
{
    SECTION("Default layout is FeatureMajor and feeds getX()")
    {
        Arff arff;
        arff.load(Paths::datasets("iris"));
        REQUIRE(arff.getLayout() == DataLayout::FeatureMajor);
        REQUIRE(arff.getX().size() == 4);          // feature-major: 4 features
        REQUIRE(arff.getX()[0].size() == 150);     // 150 samples per feature
    }

    SECTION("SampleMajor exposes data through getData()")
    {
        Arff arff;
        arff.load(Paths::datasets("iris"), true, DataLayout::SampleMajor);
        REQUIRE(arff.getLayout() == DataLayout::SampleMajor);

        auto data = arff.getData();                // sample-major view
        REQUIRE(data.size() == 150);               // 150 samples
        REQUIRE(data[0].size() == 4);              // 4 features per sample

        // Same values regardless of in-memory layout.
        REQUIRE(data[0][0] == Catch::Approx(5.1));
        REQUIRE(data[1][0] == Catch::Approx(4.9));
        REQUIRE(data[0][1] == Catch::Approx(3.5));
    }

    SECTION("getData() matches getX() transposed in FeatureMajor")
    {
        Arff arff;
        arff.load(Paths::datasets("iris"));
        auto X = arff.getX();
        auto data = arff.getData();
        for (int s = 0; s < 4; ++s)
            for (int f = 0; f < 4; ++f)
                REQUIRE(data[s][f] == Catch::Approx(X[f][s]));
    }
}

TEST_CASE("Fluent loading API", "[ArffFiles][Fluent]")
{
    SECTION("withClassNamed")
    {
        Arff arff;
        arff.withClassNamed(Paths::datasets("glass"), "Type");
        REQUIRE(arff.getClassName() == "Type");
        REQUIRE(arff.getLabels().size() == 6);
    }

    SECTION("withClassFirst")
    {
        Arff arff;
        arff.withClassFirst(Paths::datasets("kdd_JapaneseVowels"));
        REQUIRE(arff.getClassName() == "speaker");
    }
}

// Error paths specific to the named-class load() overload.
TEST_CASE("load(file, className) error paths", "[ArffFiles][Error]")
{
    Arff arff;

    SECTION("Empty filename")
    {
        REQUIRE_THROWS_WITH(arff.load(std::string(""), std::string("class")),
                            "File name cannot be empty");
    }

    SECTION("Empty class name")
    {
        REQUIRE_THROWS_WITH(arff.load(Paths::datasets("iris"), std::string("")),
                            "Class name cannot be empty");
    }

    SECTION("Class name not found")
    {
        REQUIRE_THROWS_WITH(arff.load(Paths::datasets("iris"), std::string("nope")),
                            "Class name 'nope' not found in attributes");
    }
}

TEST_CASE("summary(file, className) empty filename", "[ArffFiles][Error]")
{
    REQUIRE_THROWS_WITH(Arff::summary(std::string(""), std::string("class")),
                        "File name cannot be empty");
}

TEST_CASE("Path with control character is rejected", "[ArffFiles][Security]")
{
    Arff arff;
    std::string bad = std::string("data") + '\x01' + ".arff";
    REQUIRE_THROWS_WITH(arff.load(bad), "Invalid character detected in file path");
}

TEST_CASE("File with only a class attribute has no features", "[ArffFiles][Error]")
{
    Arff arff;
    REQUIRE_THROWS_WITH(arff.load(Paths::error_datasets("only_class")),
                        "No feature attributes found");
}

TEST_CASE("Empty class label is rejected", "[ArffFiles][Error]")
{
    Arff arff;
    REQUIRE_THROWS_WITH(arff.load(Paths::error_datasets("empty_class_label")),
                        Catch::Matchers::ContainsSubstring("Empty class label"));
}

TEST_CASE("Empty attribute name is rejected", "[ArffFiles][Error]")
{
    SECTION("load")
    {
        Arff arff;
        REQUIRE_THROWS_WITH(arff.load(Paths::error_datasets("empty_attribute_first")),
                            Catch::Matchers::ContainsSubstring("Empty attribute name"));
    }
    SECTION("summary")
    {
        REQUIRE_THROWS_WITH(Arff::summary(Paths::error_datasets("empty_attribute_first")),
                            Catch::Matchers::ContainsSubstring("Empty attribute name"));
    }
}

TEST_CASE("A sparse row counts as a sample", "[ArffFiles][Sparse]")
{
    // The fixture mixes one '{ 0 1.0, 1 A }' row with two dense ones.
    SECTION("load")
    {
        Arff arff;
        arff.load(Paths::error_datasets("sparse_line"));
        REQUIRE(arff.getSize() == 3);
        REQUIRE(arff.getClassName() == "class");
        REQUIRE(arff.getX()[0] == std::vector<float>{ 1.0f, 1.0f, 2.0f });
    }
    SECTION("summary agrees")
    {
        auto summary = Arff::summary(Paths::error_datasets("sparse_line"));
        REQUIRE(summary.numSamples == 3);
    }
}

TEST_CASE("Feature count limit is enforced", "[ArffFiles][Error][Limits]")
{
    // Generate a file that exceeds DEFAULT_MAX_FEATURES (10000) and check the
    // resource-limit guard fires. Written to a temp path (no traversal).
    namespace fs = std::filesystem;
    fs::path tmp = fs::temp_directory_path() / "arff_too_many_features.arff";
    {
        std::ofstream out(tmp);
        out << "@relation big\n";
        for (int i = 0; i <= 10000; ++i) {           // 10001 attributes
            out << "@attribute a" << i << " real\n";
        }
        out << "@data\n0\n";
    }
    Arff arff;
    REQUIRE_THROWS_WITH(arff.load(tmp.string()),
                        Catch::Matchers::ContainsSubstring("Number of features") &&
                        Catch::Matchers::ContainsSubstring("exceeds maximum allowed"));
    fs::remove(tmp);
}

// Summary path versions of the header-structure errors.
TEST_CASE("summary() header-structure errors", "[ArffFiles][Summary][Error]")
{
    SECTION("No attributes")
    {
        REQUIRE_THROWS_WITH(Arff::summary(Paths::error_datasets("empty_attributes")),
                            "No attributes found in file");
    }
    SECTION("Empty attribute type")
    {
        REQUIRE_THROWS_WITH(Arff::summary(Paths::error_datasets("empty_attribute_type")),
                            Catch::Matchers::ContainsSubstring("Empty attribute type"));
    }
}


// ---------------------------------------------------------------------------
// Resource-limit guards. These need files that are awkward to keep in the repo,
// so each test builds its own under the system temp directory and removes it.
// ---------------------------------------------------------------------------

TEST_CASE("File size limit is enforced", "[ArffFiles][Error][Limits]")
{
    // A sparse file: resize_file allocates no blocks, so this costs nothing on
    // disk while still reporting a size above DEFAULT_MAX_FILE_SIZE (100 MB).
    namespace fs = std::filesystem;
    fs::path tmp = fs::temp_directory_path() / "arff_too_big.arff";
    { std::ofstream out(tmp); }
    fs::resize_file(tmp, 101ull * 1024 * 1024);

    Arff arff;
    REQUIRE_THROWS_WITH(arff.load(tmp.string()),
                        Catch::Matchers::ContainsSubstring("File size") &&
                        Catch::Matchers::ContainsSubstring("exceeds maximum allowed size"));
    fs::remove(tmp);
}

TEST_CASE("Sample count limit is enforced", "[ArffFiles][Error][Limits]")
{
    // One attribute and DEFAULT_MAX_SAMPLES + 1 data lines (~2 MB on disk).
    namespace fs = std::filesystem;
    fs::path tmp = fs::temp_directory_path() / "arff_too_many_samples.arff";
    {
        std::ofstream out(tmp);
        // A real feature besides the class: with a class-only header the loader
        // reports "No feature attributes found" before it ever counts rows.
        out << "@relation big\n@attribute f1 real\n@attribute class {A}\n@data\n";
        for (size_t i = 0; i <= 1000000; ++i) {
            out << "0,A\n";
        }
    }
    Arff arff;
    REQUIRE_THROWS_WITH(arff.load(tmp.string()),
                        Catch::Matchers::ContainsSubstring("Number of samples") &&
                        Catch::Matchers::ContainsSubstring("exceeds maximum allowed"));
    fs::remove(tmp);
}

TEST_CASE("Unstattable path falls through to the open error", "[ArffFiles][Error][Limits]")
{
    // A single path component longer than NAME_MAX makes std::filesystem::exists
    // and file_size throw filesystem_error (ENAMETOOLONG). The size check has to
    // swallow that and let the normal "cannot open" path report the problem.
    // The whole path stays under the 4096-character limit checked earlier.
    namespace fs = std::filesystem;
    fs::path tmp = fs::temp_directory_path() / (std::string(500, 'a') + ".arff");
    Arff arff;
    REQUIRE_THROWS_AS(arff.load(tmp.string()), std::invalid_argument);
}

// ---------------------------------------------------------------------------
// Consistency fixes (v2.0.0 review).
// ---------------------------------------------------------------------------

TEST_CASE("moveX and moveY are independent", "[ArffFiles][Move]")
{
    Arff arff;
    arff.load(Paths::datasets("iris"));
    auto X = arff.moveX();
    auto y = arff.moveY();          // must survive the moveX() above
    REQUIRE(X.size() == 4);
    REQUIRE(X[0].size() == 150);
    REQUIRE(y.size() == 150);

    SECTION("order does not matter")
    {
        Arff other;
        other.load(Paths::datasets("iris"));
        auto y2 = other.moveY();
        auto X2 = other.moveX();
        REQUIRE(X2.size() == 4);
        REQUIRE(y2.size() == 150);
    }
}

TEST_CASE("getX under SampleMajor reports the layout mismatch", "[ArffFiles][DataLayout]")
{
    Arff arff;
    arff.load(Paths::datasets("iris"), DataLayout::SampleMajor);

    REQUIRE_THROWS_AS(arff.getX(), std::logic_error);
    REQUIRE_THROWS_WITH(arff.getX(),
        Catch::Matchers::ContainsSubstring("not populated under DataLayout::SampleMajor"));
    REQUIRE_THROWS_AS(arff.moveX(), std::logic_error);

    // The layout-agnostic accessors still work.
    REQUIRE(arff.getData().size() == 150);
    REQUIRE(arff.getY().size() == 150);
}

TEST_CASE("summary() rejects the same files as load()", "[ArffFiles][Summary][Error]")
{
    REQUIRE_THROWS_WITH(Arff::summary(Paths::error_datasets("duplicate_attributes")),
        Catch::Matchers::ContainsSubstring("Duplicate attribute name"));
}

TEST_CASE("summary() class labels match getLabels()", "[ArffFiles][Summary]")
{
    SECTION("first-appearance order, not alphabetical")
    {
        // glass's first data row is 'build wind float', which sorts after
        // 'containers': a std::set would reorder them.
        Arff arff;
        arff.load(Paths::datasets("glass"), "Type");
        auto summary = Arff::summary(Paths::datasets("glass"), "Type");
        REQUIRE(summary.classLabels == arff.getLabels());
        REQUIRE(summary.classLabels[0] == "build wind float");
    }
    SECTION("all-digit labels get the same 'Class N' form")
    {
        Arff arff;
        arff.load(Paths::datasets("kdd_JapaneseVowels"), "speaker");
        auto summary = Arff::summary(Paths::datasets("kdd_JapaneseVowels"), "speaker");
        REQUIRE(summary.classLabels == arff.getLabels());
        REQUIRE(summary.classLabels[0] == "Class 1");
    }
}

TEST_CASE("ARFF keywords are case-insensitive", "[ArffFiles]")
{
    namespace fs = std::filesystem;
    fs::path tmp = fs::temp_directory_path() / "arff_mixed_case.arff";
    {
        std::ofstream out(tmp);
        out << "@RELATION mixed\n@Attribute f1 real\n@ATTRIBUTE class {a,b}\n@Data\n1.0,a\n2.0,b\n";
    }
    Arff arff;
    arff.load(tmp.string());
    REQUIRE(arff.getNumFeatures() == 1);
    REQUIRE(arff.getSize() == 2);
    REQUIRE(arff.getClassName() == "class");
    fs::remove(tmp);
}

TEST_CASE("split() is callable without an instance", "[ArffFiles]")
{
    auto tokens = Arff::split(" a , b ,c ", ',');
    REQUIRE(tokens == std::vector<std::string>{ "a", "b", "c" });
}

TEST_CASE("getLabels() on an unloaded reader returns empty", "[ArffFiles]")
{
    Arff arff;
    REQUIRE(arff.getLabels().empty());   // used to throw std::out_of_range
}

TEST_CASE("Missing-value lines are counted", "[ArffFiles][MissingValues]")
{
    namespace fs = std::filesystem;
    fs::path tmp = fs::temp_directory_path() / "arff_missing_count.arff";
    {
        std::ofstream out(tmp);
        out << "@relation miss\n@attribute f1 real\n@attribute f2 real\n@attribute class {a,b}\n@data\n"
               "1.0,2.0,a\n?,3.0,b\n4.0,?,a\n5.0,6.0,b\n7.0,8.0,?\n";
    }
    SECTION("load")
    {
        Arff arff;
        arff.load(tmp.string());
        REQUIRE(arff.getSize() == 2);
        REQUIRE(arff.getMissingValueLines() == 3);
    }
    SECTION("summary agrees")
    {
        auto summary = Arff::summary(tmp.string());
        REQUIRE(summary.numSamples == 2);
        REQUIRE(summary.numMissingValueLines == 3);
    }
    SECTION("counter resets between loads")
    {
        Arff arff;
        arff.load(tmp.string());
        arff.load(Paths::datasets("iris"));
        REQUIRE(arff.getMissingValueLines() == 0);
    }
    fs::remove(tmp);
}

TEST_CASE("ArffEncoder::getLabels is not noexcept", "[ArffFiles][Encoder]")
{
    ArffEncoder encoder;
    encoder.encodeLabel("a");
    STATIC_REQUIRE_FALSE(noexcept(encoder.getLabels()));
}

// ---------------------------------------------------------------------------
// Scalar type is a compile-time choice: BasicArffFiles<T>.
// ---------------------------------------------------------------------------

TEST_CASE("The double instantiation loads the same data", "[ArffFiles][Scalar]")
{
    ArffFiles::ArffFiles single;
    ArffFiles::ArffFilesD dbl;
    single.load(Paths::datasets("iris"));
    dbl.load(Paths::datasets("iris"));

    STATIC_REQUIRE(std::is_same_v<ArffFiles::ArffFiles::value_type, float>);
    STATIC_REQUIRE(std::is_same_v<ArffFiles::ArffFilesD::value_type, double>);
    STATIC_REQUIRE(std::is_same_v<decltype(dbl.getX()), std::vector<std::vector<double>>&>);

    REQUIRE(dbl.getSize() == single.getSize());
    REQUIRE(dbl.getY() == single.getY());
    REQUIRE(dbl.getLabels() == single.getLabels());
    REQUIRE(dbl.getX().size() == single.getX().size());
    for (size_t f = 0; f < single.getX().size(); ++f) {
        for (size_t s = 0; s < single.getX()[f].size(); ++s) {
            // iris round-trips through float, so narrowing the double back down
            // reproduces the single-precision matrix bit for bit
            REQUIRE(static_cast<float>(dbl.getX()[f][s]) == single.getX()[f][s]);
        }
    }
}

TEST_CASE("double keeps precision float cannot", "[ArffFiles][Scalar]")
{
    namespace fs = std::filesystem;
    fs::path tmp = fs::temp_directory_path() / "arff_precision.arff";
    {
        std::ofstream out(tmp);
        // 17 significant digits: beyond float's 6-7, inside double's 15-17
        out << "@relation p\n@attribute f1 real\n@attribute class {a}\n@data\n"
               "0.12345678901234567,a\n";
    }
    ArffFiles::ArffFiles single;
    ArffFiles::ArffFilesD dbl;
    single.load(tmp.string());
    dbl.load(tmp.string());

    const double written = 0.12345678901234567;
    REQUIRE(dbl.getX()[0][0] == written);
    REQUIRE(static_cast<double>(single.getX()[0][0]) != written);
    fs::remove(tmp);
}

TEST_CASE("ArffData can be filled row by row", "[ArffFiles][Data]")
{
    ArffFiles::ArffData data;
    data.initialize(2, DataLayout::FeatureMajor);
    REQUIRE(data.getNumSamples() == 0);

    data.reserveSamples(3);
    data.appendSample({ 1.0f, 2.0f }, 0);
    data.appendSample({ 3.0f, 4.0f }, 1);

    REQUIRE(data.getNumSamples() == 2);
    REQUIRE(data.getFeatures() == std::vector<std::vector<float>>{ { 1.0f, 3.0f }, { 2.0f, 4.0f } });
    REQUIRE(data.getLabels() == std::vector<int>{ 0, 1 });

    SECTION("and under SampleMajor too")
    {
        ArffFiles::ArffData flat;
        flat.initialize(2, DataLayout::SampleMajor);
        flat.reserveSamples(2);
        flat.appendSample({ 1.0f, 2.0f }, 7);
        flat.appendSample({ 3.0f, 4.0f }, 8);
        REQUIRE(flat.getNumSamples() == 2);
        REQUIRE(flat.getSample(1) == std::vector<float>{ 3.0f, 4.0f });
        REQUIRE(flat.getLabel(1) == 8);
    }
}

// ---------------------------------------------------------------------------
// Sparse ARFF rows.
// ---------------------------------------------------------------------------

namespace {
    std::filesystem::path writeTemp(const std::string& name, const std::string& content)
    {
        std::filesystem::path tmp = std::filesystem::temp_directory_path() / name;
        std::ofstream out(tmp);
        out << content;
        return tmp;
    }
}

TEST_CASE("Sparse rows expand against their defaults", "[ArffFiles][Sparse]")
{
    // Three numeric features and a nominal class. Omitted numeric entries are
    // zero; an omitted nominal entry is the first declared value ('a').
    auto tmp = writeTemp("arff_sparse.arff",
        "@relation s\n"
        "@attribute f1 real\n"
        "@attribute f2 real\n"
        "@attribute f3 real\n"
        "@attribute class {a,b}\n"
        "@data\n"
        "{0 5.0, 3 b}\n"
        "{1 7.5}\n"
        "{}\n"
        "1.0,2.0,3.0,b\n");

    Arff arff;
    arff.load(tmp.string());
    REQUIRE(arff.getSize() == 4);

    auto X = arff.getData();               // sample-major copy
    REQUIRE(X[0] == std::vector<float>{ 5.0f, 0.0f, 0.0f });
    REQUIRE(X[1] == std::vector<float>{ 0.0f, 7.5f, 0.0f });
    REQUIRE(X[2] == std::vector<float>{ 0.0f, 0.0f, 0.0f });
    REQUIRE(X[3] == std::vector<float>{ 1.0f, 2.0f, 3.0f });

    // Row 0 says class 'b', rows 1 and 2 fall back to the declared first value
    REQUIRE(arff.getLabels()[arff.getY()[0]] == "b");
    REQUIRE(arff.getLabels()[arff.getY()[1]] == "a");
    REQUIRE(arff.getLabels()[arff.getY()[2]] == "a");
    REQUIRE(arff.getY()[3] == arff.getY()[0]);

    SECTION("summary counts them too")
    {
        auto summary = Arff::summary(tmp.string());
        REQUIRE(summary.numSamples == 4);
        REQUIRE(summary.numClasses == 2);
    }
    std::filesystem::remove(tmp);
}

TEST_CASE("Sparse rows with a missing value are skipped and counted", "[ArffFiles][Sparse]")
{
    auto tmp = writeTemp("arff_sparse_missing.arff",
        "@relation s\n@attribute f1 real\n@attribute class {a,b}\n@data\n"
        "{0 1.0}\n{0 ?}\n2.0,b\n");
    Arff arff;
    arff.load(tmp.string());
    REQUIRE(arff.getSize() == 2);
    REQUIRE(arff.getMissingValueLines() == 1);
    std::filesystem::remove(tmp);
}

TEST_CASE("Malformed sparse rows are rejected", "[ArffFiles][Sparse][Error]")
{
    const std::string header =
        "@relation s\n@attribute f1 real\n@attribute class {a,b}\n@data\n";

    SECTION("entry without a value")
    {
        auto tmp = writeTemp("arff_sparse_bad1.arff", header + "{0}\n");
        Arff arff;
        REQUIRE_THROWS_WITH(arff.load(tmp.string()),
            Catch::Matchers::ContainsSubstring("Malformed sparse entry"));
        std::filesystem::remove(tmp);
    }
    SECTION("index that is not a number")
    {
        auto tmp = writeTemp("arff_sparse_bad2.arff", header + "{x 1.0}\n");
        Arff arff;
        REQUIRE_THROWS_WITH(arff.load(tmp.string()),
            Catch::Matchers::ContainsSubstring("Malformed sparse index"));
        std::filesystem::remove(tmp);
    }
    SECTION("index past the last attribute")
    {
        auto tmp = writeTemp("arff_sparse_bad3.arff", header + "{7 1.0}\n");
        Arff arff;
        REQUIRE_THROWS_WITH(arff.load(tmp.string()),
            Catch::Matchers::ContainsSubstring("is out of range"));
        std::filesystem::remove(tmp);
    }
}

// ---------------------------------------------------------------------------
// Nominal declarations.
// ---------------------------------------------------------------------------

TEST_CASE("parseNominalValues reads a declaration", "[ArffFiles][Nominal]")
{
    REQUIRE(Arff::parseNominalValues("{a,b,c}") == std::vector<std::string>{ "a", "b", "c" });
    REQUIRE(Arff::parseNominalValues("{ 'build wind float', containers }") ==
        std::vector<std::string>{ "build wind float", "containers" });
    REQUIRE(Arff::parseNominalValues("REAL").empty());
    REQUIRE(Arff::parseNominalValues("").empty());
    REQUIRE(Arff::parseNominalValues("{}").empty());
}

TEST_CASE("Declared states fix the codes", "[ArffFiles][Nominal]")
{
    // 'zeta' appears first in the data but is declared second.
    auto tmp = writeTemp("arff_declared.arff",
        "@relation d\n@attribute f1 real\n@attribute class {alpha,zeta,never}\n@data\n"
        "1.0,zeta\n2.0,alpha\n");

    SECTION("off by default: first-appearance order, 1.x behaviour")
    {
        Arff arff;
        arff.load(tmp.string());
        REQUIRE(arff.usesDeclaredStates() == false);
        REQUIRE(arff.getLabels() == std::vector<std::string>{ "zeta", "alpha" });
        REQUIRE(arff.getY() == std::vector<int>{ 0, 1 });
    }
    SECTION("on: declaration order, and a declared-but-unused value survives")
    {
        Arff arff;
        arff.setUseDeclaredStates().load(tmp.string());
        REQUIRE(arff.usesDeclaredStates() == true);
        REQUIRE(arff.getLabels() == std::vector<std::string>{ "alpha", "zeta", "never" });
        REQUIRE(arff.getY() == std::vector<int>{ 1, 0 });
    }
    SECTION("categorical features are seeded as well")
    {
        auto features = writeTemp("arff_declared_feat.arff",
            "@relation d\n@attribute colour {red,green,blue}\n@attribute class {a}\n@data\n"
            "blue,a\ngreen,a\n");
        Arff arff;
        arff.setUseDeclaredStates(true).load(features.string());
        REQUIRE(arff.getStates().at("colour") ==
            std::vector<std::string>{ "red", "green", "blue" });
        REQUIRE(arff.getX()[0] == std::vector<float>{ 2.0f, 1.0f });
        std::filesystem::remove(features);
    }
    std::filesystem::remove(tmp);
}

// ---------------------------------------------------------------------------
// Configurable resource limits.
// ---------------------------------------------------------------------------

TEST_CASE("Resource limits are configurable", "[ArffFiles][Limits]")
{
    Arff arff;
    REQUIRE(arff.getLimits().maxSamples == Arff::DEFAULT_MAX_SAMPLES);
    REQUIRE(arff.getLimits().maxFeatures == Arff::DEFAULT_MAX_FEATURES);
    REQUIRE(arff.getLimits().maxFileSize == Arff::DEFAULT_MAX_FILE_SIZE);

    SECTION("a lowered sample limit rejects iris")
    {
        ArffFiles::ResourceLimits limits;
        limits.maxSamples = 10;
        arff.setLimits(limits);
        REQUIRE_THROWS_WITH(arff.load(Paths::datasets("iris")),
            Catch::Matchers::ContainsSubstring("Number of samples") &&
            Catch::Matchers::ContainsSubstring("exceeds maximum allowed"));
    }
    SECTION("a lowered feature limit rejects iris")
    {
        ArffFiles::ResourceLimits limits;
        limits.maxFeatures = 2;
        arff.setLimits(limits);
        REQUIRE_THROWS_WITH(arff.load(Paths::datasets("iris")),
            Catch::Matchers::ContainsSubstring("Number of features"));
    }
    SECTION("a lowered file-size limit rejects iris")
    {
        ArffFiles::ResourceLimits limits;
        limits.maxFileSize = 128;
        arff.setLimits(limits);
        REQUIRE_THROWS_WITH(arff.load(Paths::datasets("iris")),
            Catch::Matchers::ContainsSubstring("File size"));
    }
    SECTION("a raised limit lets a big header through")
    {
        auto tmp = writeTemp("arff_many_features.arff", "");
        {
            std::ofstream out(tmp);
            out << "@relation big\n";
            for (int i = 0; i <= 10000; ++i) out << "@attribute a" << i << " real\n";
            out << "@attribute class {a}\n@data\n";
            for (int i = 0; i <= 10000; ++i) out << "0,";
            out << "a\n";
        }
        ArffFiles::ResourceLimits limits;
        limits.maxFeatures = 20000;
        arff.setLimits(limits).load(tmp.string());
        REQUIRE(arff.getNumFeatures() == 10001);
        REQUIRE(arff.getSize() == 1);
        std::filesystem::remove(tmp);
    }
}

// ---------------------------------------------------------------------------
// Locale-independent numeric parsing and the scalar probe.
// ---------------------------------------------------------------------------

TEST_CASE("Numeric parsing ignores the process locale", "[ArffFiles][Numeric]")
{
    auto tmp = writeTemp("arff_locale.arff",
        "@relation l\n@attribute f1 real\n@attribute class {a}\n@data\n3.5,a\n");

    // A locale whose decimal separator is a comma must not change the result.
    // Skipped where the platform does not ship the locale.
    std::string previous = std::setlocale(LC_ALL, nullptr);
    if (std::setlocale(LC_ALL, "es_ES.UTF-8") != nullptr) {
        Arff arff;
        arff.load(tmp.string());
        REQUIRE(arff.getX()[0][0] == 3.5f);
        std::setlocale(LC_ALL, previous.c_str());
    }
    Arff plain;
    plain.load(tmp.string());
    REQUIRE(plain.getX()[0][0] == 3.5f);
    std::filesystem::remove(tmp);
}

TEST_CASE("Trailing garbage is not a number", "[ArffFiles][Numeric][Error]")
{
    auto tmp = writeTemp("arff_garbage.arff",
        "@relation g\n@attribute f1 real\n@attribute class {a}\n@data\n1.2abc,a\n");
    Arff arff;
    REQUIRE_THROWS_WITH(arff.load(tmp.string()),
        Catch::Matchers::ContainsSubstring("Invalid numeric value '1.2abc'"));
    std::filesystem::remove(tmp);
}

TEST_CASE("probeScalar reports the precision a file needs", "[ArffFiles][Scalar]")
{
    using ArffFiles::Scalar;

    SECTION("the shipped datasets all fit in float")
    {
        REQUIRE(Arff::probeScalar(Paths::datasets("iris")) == Scalar::Float);
        REQUIRE(Arff::probeScalar(Paths::datasets("glass")) == Scalar::Float);
        REQUIRE(Arff::probeScalar(Paths::datasets("diabetes")) == Scalar::Float);
        REQUIRE(Arff::probeScalar(Paths::datasets("adult")) == Scalar::Float);
        REQUIRE(Arff::probeScalar(Paths::datasets("kdd_JapaneseVowels")) == Scalar::Float);
    }
    SECTION("a 17-digit value needs double")
    {
        auto tmp = writeTemp("arff_probe_double.arff",
            "@relation p\n@attribute f1 real\n@attribute class {a}\n@data\n"
            "1.0,a\n0.12345678901234567,a\n");
        REQUIRE(Arff::probeScalar(tmp.string()) == Scalar::Double);
        std::filesystem::remove(tmp);
    }
    SECTION("the row budget bounds the scan")
    {
        auto tmp = writeTemp("arff_probe_budget.arff",
            "@relation p\n@attribute f1 real\n@attribute class {a}\n@data\n"
            "1.0,a\n0.12345678901234567,a\n");
        // Only the first row is examined, so the offending value is never seen
        REQUIRE(Arff::probeScalar(tmp.string(), 1) == Scalar::Float);
        std::filesystem::remove(tmp);
    }
    SECTION("errors match the rest of the API")
    {
        REQUIRE_THROWS_WITH(Arff::probeScalar(""), "File name cannot be empty");
        REQUIRE_THROWS_WITH(Arff::probeScalar("nonexistent.arff"),
            Catch::Matchers::ContainsSubstring("Unable to open file"));
    }
}

TEST_CASE("Parsing edge cases in the probe and the sparse reader", "[ArffFiles][Sparse][Scalar]")
{
    using ArffFiles::Scalar;

    SECTION("scientific notation counts digits up to the exponent")
    {
        // 3 significant digits plus an exponent: comfortably inside float
        auto tmp = writeTemp("arff_sci.arff",
            "@relation s\n@attribute f1 real\n@attribute class {a}\n@data\n1.25e10,a\n");
        REQUIRE(Arff::probeScalar(tmp.string()) == Scalar::Float);
        Arff arff;
        arff.load(tmp.string());
        REQUIRE(arff.getX()[0][0] == 1.25e10f);
        std::filesystem::remove(tmp);
    }
    SECTION("a long unparseable token does not confuse the probe")
    {
        // 8 "digits" but not a number: the probe must not call it Double
        auto tmp = writeTemp("arff_notnum.arff",
            "@relation s\n@attribute f1 real\n@attribute class {a}\n@data\n12345678x,a\n");
        REQUIRE(Arff::probeScalar(tmp.string()) == Scalar::Float);
        std::filesystem::remove(tmp);
    }
    SECTION("empty entries in a sparse row are ignored")
    {
        auto tmp = writeTemp("arff_sparse_comma.arff",
            "@relation s\n@attribute f1 real\n@attribute class {a,b}\n@data\n{0 4.5,,1 b}\n");
        Arff arff;
        arff.load(tmp.string());
        REQUIRE(arff.getSize() == 1);
        REQUIRE(arff.getX()[0][0] == 4.5f);
        REQUIRE(arff.getLabels()[arff.getY()[0]] == "b");
        std::filesystem::remove(tmp);
    }
    SECTION("a partly numeric sparse index is rejected")
    {
        auto tmp = writeTemp("arff_sparse_idx.arff",
            "@relation s\n@attribute f1 real\n@attribute class {a,b}\n@data\n{0x 4.5}\n");
        Arff arff;
        REQUIRE_THROWS_WITH(arff.load(tmp.string()),
            Catch::Matchers::ContainsSubstring("Malformed sparse index '0x'"));
        std::filesystem::remove(tmp);
    }
}
