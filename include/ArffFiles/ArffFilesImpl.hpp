#ifndef ARFFFILES_IMPL_HPP
#define ARFFFILES_IMPL_HPP

#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <fstream>
#include <cctype>
#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "ArffFiles/ArffEncoder.hpp"
#include "ArffFiles/ArffData.hpp"
#include "arffFiles_config.h"

namespace ArffFiles {

    /**
     * @brief Lightweight summary of an ARFF file, produced without loading all data.
     */
    struct ArffSummary {
        size_t numSamples = 0;
        size_t numFeatures = 0;
        size_t numClasses = 0;
        /** @brief Data lines dropped because they hold a missing value ('?'). */
        size_t numMissingValueLines = 0;
        std::string className;
        std::string classType;
        std::vector<std::string> classLabels;
        std::vector<std::pair<std::string, std::string>> featureInfo;
    };

    /**
     * @brief Header-only ARFF (Attribute-Relation File Format) reader.
     *
     * Parses an ARFF file into a numeric feature matrix and an integer label vector,
     * factorizing categorical attributes automatically. Feature storage is delegated
     * to BasicArffData (so the in-memory DataLayout is selectable) and label
     * factorization to ArffEncoder.
     *
     * The file is streamed: rows are tokenized, encoded and written into the matrix
     * as they are read, so neither the raw text nor an intermediate copy of the
     * categorical columns is ever held in memory.
     *
     * The class is single-instance, single-threaded: create one, call load(), then
     * read the data via the getters. The static summary()/trim()/split()/stateLabel()
     * helpers are stateless and safe to call concurrently.
     *
     * @tparam T Scalar type of the feature matrix. Pick it to match your data:
     *         ArffFiles (float) is enough for the decimal precision of typical ARFF
     *         datasets, ArffFilesD (double) keeps more than 7 significant digits.
     */
    template <typename T>
    class BasicArffFiles {
        static_assert(std::is_floating_point<T>::value,
            "BasicArffFiles requires a floating-point scalar type");

    public:
        using value_type = T;

        // Resource limits (guard against malformed or hostile inputs).
        static constexpr size_t DEFAULT_MAX_FILE_SIZE = 100 * 1024 * 1024; // 100 MB
        static constexpr size_t DEFAULT_MAX_SAMPLES = 1000000;
        static constexpr size_t DEFAULT_MAX_FEATURES = 10000;

        BasicArffFiles() = default;
        ~BasicArffFiles() = default;

        // Move-only: instances own potentially large buffers.
        BasicArffFiles(BasicArffFiles&&) noexcept = default;
        BasicArffFiles& operator=(BasicArffFiles&&) noexcept = default;
        BasicArffFiles(const BasicArffFiles&) = delete;
        BasicArffFiles& operator=(const BasicArffFiles&) = delete;

        // ==================== Loading API ====================

        /**
         * @brief Load a file, taking the class attribute from the last (default) or
         *        first column.
         * @param fileName Path to the ARFF file.
         * @param classLast If true the class is the last attribute, otherwise the first.
         * @param layout In-memory layout of the resulting feature matrix.
         * @return Reference to *this, to allow chaining.
         */
        BasicArffFiles& load(const std::string& fileName, bool classLast = true,
            DataLayout layout = DataLayout::FeatureMajor)
        {
            if (fileName.empty()) {
                throw std::invalid_argument("File name cannot be empty");
            }

            std::ifstream file;
            std::string firstDataLine;
            // parseHeader() already rejects a header with no attributes and an
            // attribute with an empty name, so neither needs re-checking here.
            parseHeader(fileName, file, firstDataLine);

            int labelIndex;
            if (classLast) {
                className_ = std::get<0>(attributes_.back());
                classType_ = std::get<1>(attributes_.back());
                attributes_.pop_back();
                labelIndex = static_cast<int>(attributes_.size());
            } else {
                className_ = std::get<0>(attributes_.front());
                classType_ = std::get<1>(attributes_.front());
                attributes_.erase(attributes_.begin());
                labelIndex = 0;
            }

            preprocessDataset();
            parseDataSection(file, firstDataLine, labelIndex, layout);
            return *this;
        }

        /** @brief Load a file selecting the class by name. */
        BasicArffFiles& load(const std::string& fileName, const std::string& name,
            DataLayout layout = DataLayout::FeatureMajor)
        {
            if (fileName.empty()) {
                throw std::invalid_argument("File name cannot be empty");
            }
            if (name.empty()) {
                throw std::invalid_argument("Class name cannot be empty");
            }

            std::ifstream file;
            std::string firstDataLine;
            parseHeader(fileName, file, firstDataLine);

            int labelIndex = -1;
            for (size_t i = 0; i < attributes_.size(); ++i) {
                if (attributes_[i].first == name) {
                    className_ = std::get<0>(attributes_[i]);
                    classType_ = std::get<1>(attributes_[i]);
                    attributes_.erase(attributes_.begin() + i);
                    labelIndex = static_cast<int>(i);
                    break;
                }
            }
            if (labelIndex == -1) {
                throw std::invalid_argument("Class name '" + name + "' not found in attributes");
            }

            preprocessDataset();
            parseDataSection(file, firstDataLine, labelIndex, layout);
            return *this;
        }

        /** @brief Overload to keep string literals from binding to the bool overload. */
        BasicArffFiles& load(const std::string& fileName, const char* name,
            DataLayout layout = DataLayout::FeatureMajor)
        {
            return load(fileName, std::string(name), layout);
        }

        /** @brief Load with the class as the last attribute and an explicit layout. */
        BasicArffFiles& load(const std::string& fileName, DataLayout layout)
        {
            return load(fileName, true, layout);
        }

        // ==================== Fluent helpers ====================

        BasicArffFiles& withClassLast(const std::string& fileName, DataLayout layout = DataLayout::FeatureMajor)
        {
            return load(fileName, true, layout);
        }
        BasicArffFiles& withClassFirst(const std::string& fileName, DataLayout layout = DataLayout::FeatureMajor)
        {
            return load(fileName, false, layout);
        }
        BasicArffFiles& withClassNamed(const std::string& fileName, const std::string& name,
            DataLayout layout = DataLayout::FeatureMajor)
        {
            return load(fileName, name, layout);
        }

        // ==================== Summary (static, no full load) ====================

        static ArffSummary summary(const std::string& fileName)
        {
            return summary(fileName, true);
        }

        static ArffSummary summary(const std::string& fileName, bool classLast)
        {
            if (fileName.empty()) {
                throw std::invalid_argument("File name cannot be empty");
            }
            return summarizeFile(fileName, classLast);
        }

        static ArffSummary summary(const std::string& fileName, const char* className)
        {
            return summary(fileName, std::string(className));
        }

        static ArffSummary summary(const std::string& fileName, const std::string& className)
        {
            if (fileName.empty()) {
                throw std::invalid_argument("File name cannot be empty");
            }
            if (className.empty()) {
                throw std::invalid_argument("Class name cannot be empty");
            }
            return summarizeFile(fileName, className);
        }

        // ==================== Getters ====================

        std::vector<std::vector<T>>& getX() { return data_.getFeatures(); }
        const std::vector<std::vector<T>>& getX() const { return data_.getFeatures(); }
        std::vector<int>& getY() { return data_.getLabels(); }
        const std::vector<int>& getY() const { return data_.getLabels(); }

        /** @brief Sample-major copy of the feature matrix (works for any layout). */
        std::vector<std::vector<T>> getData() const
        {
            std::vector<std::vector<T>> samples;
            samples.reserve(data_.getNumSamples());
            for (size_t s = 0; s < data_.getNumSamples(); ++s) {
                samples.push_back(data_.getSample(s));
            }
            return samples;
        }

        /** @brief Number of samples loaded. */
        size_t getSize() const noexcept { return data_.getNumSamples(); }

        /**
         * @brief Data lines dropped by the last load() because they contained an
         *        unquoted '?' (an ARFF missing value).
         *
         * getSize() reports the samples that were kept, so the data section of
         * the file held getSize() + getMissingValueLines() rows.
         */
        size_t getMissingValueLines() const noexcept { return missing_value_lines_; }

        size_t getNumFeatures() const { return attributes_.size(); }
        std::string getClassName() const { return className_; }
        std::string getClassType() const { return classType_; }
        const std::map<std::string, std::vector<std::string>>& getStates() const { return states_; }
        /** @brief Class labels in code order, or empty if nothing is loaded. */
        std::vector<std::string> getLabels() const
        {
            auto it = states_.find(className_);
            return it != states_.end() ? it->second : std::vector<std::string>{};
        }
        const std::map<std::string, bool>& getNumericAttributes() const { return numeric_features_; }
        const std::vector<std::pair<std::string, std::string>>& getAttributes() const { return attributes_; }
        DataLayout getLayout() const { return data_.getLayout(); }
        std::string version() const { return ARFFLIB_VERSION; }

        // Move-enabled getters. WARNING: these move data out, leaving the object
        // empty. moveX() and moveY() are independent: calling one does not
        // discard what the other would return.
        std::vector<std::vector<T>> moveX() { return data_.moveFeatures(); }
        std::vector<int> moveY() noexcept { return data_.moveLabels(); }
        std::map<std::string, std::vector<std::string>> moveStates() noexcept { return std::move(states_); }
        std::vector<std::pair<std::string, std::string>> moveAttributes() noexcept { return std::move(attributes_); }
        std::map<std::string, bool> moveNumericAttributes() noexcept { return std::move(numeric_features_); }

        // ==================== String utilities ====================

        /** @brief Trim surrounding whitespace and single quotes. */
        static std::string trim(const std::string& source)
        {
            std::string s(source);
            s.erase(0, s.find_first_not_of(" '\n\r\t"));
            s.erase(s.find_last_not_of(" '\n\r\t") + 1);
            return s;
        }

        /** @brief Split @p text on @p delimiter, trimming each token. */
        static std::vector<std::string> split(const std::string& text, char delimiter)
        {
            return splitStatic(text, delimiter);
        }

        /**
         * @brief Display form of a factorized value: all-digit labels become
         *        "Class <value>" so they stay readable.
         *
         * Used both by load() and by summary(), so the two agree on the labels
         * they report.
         */
        static std::string stateLabel(const std::string& label)
        {
            const bool allDigits = !label.empty() &&
                std::all_of(label.begin(), label.end(), [](unsigned char c) { return std::isdigit(c); });
            return allDigits ? "Class " + label : label;
        }

    private:
        void preprocessDataset()
        {
            numeric_features_.clear();
            // The class attribute has already been removed from attributes_ by the
            // caller, and duplicate names are rejected while parsing the header, so
            // no entry here can be the class.
            for (const auto& attribute : attributes_) {
                const auto& feature = attribute.first;
                std::string values = attribute.second;
                std::transform(values.begin(), values.end(), values.begin(), ::toupper);
                bool isNumeric = values == "REAL" || values == "INTEGER" || values == "NUMERIC";
                numeric_features_[feature] = isNumeric;
            }
        }

        /** @brief Parse @p token into the scalar type, or throw for this feature. */
        T parseNumeric(const std::string& token, size_t sampleIdx, size_t featureIdx) const
        {
            try {
                if constexpr (std::is_same_v<T, float>) {
                    return std::stof(token);
                } else {
                    return std::stod(token);
                }
            }
            catch (const std::exception&) {
                throw std::invalid_argument("Invalid numeric value '" + token + "' at sample " +
                    std::to_string(sampleIdx) + ", feature " +
                    attributes_[featureIdx].first);
            }
        }

        /**
         * @brief Encode @p value for @p feature, recording a newly seen label in
         *        states_ so the state list keeps first-appearance order.
         */
        int encodeValue(ArffEncoder& encoder, const std::string& feature, const std::string& value)
        {
            if (!encoder.hasLabel(value)) {
                states_[feature].push_back(stateLabel(value));
            }
            return encoder.encodeLabel(value);
        }

        /**
         * @brief Open @p fileName and read its header, stopping at the first data
         *        line, which is returned in @p firstDataLine.
         *
         * The stream is left positioned just after that line so parseDataSection()
         * can carry on from there.
         */
        void parseHeader(const std::string& fileName, std::ifstream& file, std::string& firstDataLine)
        {
            attributes_.clear();
            states_.clear();
            numeric_features_.clear();
            className_.clear();
            classType_.clear();
            missing_value_lines_ = 0;
            data_.reset();
            firstDataLine.clear();

            validateFilePath(fileName);
            validateResourceLimits(fileName);

            file.open(fileName);
            if (!file.is_open()) {
                throw std::invalid_argument("Unable to open file: " + fileName);
            }

            std::string line;
            std::string keyword, attribute, type, type_w;
            while (getline(file, line)) {
                if (line.empty() || line[0] == '%' || line == "\r" || line == " ") {
                    continue;
                }

                if (startsWithKeyword(line, "@attribute")) {
                    std::stringstream ss(line);
                    ss >> keyword >> attribute;

                    if (attribute.empty()) {
                        throw std::invalid_argument("Empty attribute name in line: " + line);
                    }
                    for (const auto& existing : attributes_) {
                        if (existing.first == attribute) {
                            throw std::invalid_argument("Duplicate attribute name: " + attribute);
                        }
                    }

                    std::ostringstream typeStream;
                    while (ss >> type_w) {
                        if (typeStream.tellp() > 0) typeStream << " ";
                        typeStream << type_w;
                    }
                    type = typeStream.str();
                    if (type.empty()) {
                        throw std::invalid_argument("Empty attribute type for attribute: " + attribute);
                    }

                    attributes_.emplace_back(trim(attribute), trim(type));
                    continue;
                }
                if (line[0] == '@') {
                    continue;
                }
                firstDataLine = line;   // start of the data section
                break;
            }

            if (attributes_.empty()) {
                throw std::invalid_argument("No attributes found in file");
            }
            validateResourceLimits(fileName, attributes_.size());

            for (const auto& attribute : attributes_) {
                states_[attribute.first] = std::vector<std::string>();
            }
        }

        /**
         * @brief Stream the data section straight into the feature matrix.
         *
         * Each row is tokenized, its values converted or encoded on the spot, and
         * appended to the matrix. Nothing accumulates across rows except the
         * matrix itself, the labels and the per-feature encoders.
         */
        void parseDataSection(std::ifstream& file, const std::string& firstLine,
            int labelIndex, DataLayout layout)
        {
            const size_t numFeatures = attributes_.size();
            if (numFeatures == 0) {
                throw std::invalid_argument("No feature attributes found");
            }

            data_.initialize(numFeatures, layout);

            std::vector<bool> isNumericFeature(numFeatures);
            for (size_t i = 0; i < numFeatures; ++i) {
                isNumericFeature[i] = numeric_features_.at(attributes_[i].first);
            }
            std::vector<ArffEncoder> featureEncoders(numFeatures);
            ArffEncoder classEncoder;

            const size_t expectedTokens = numFeatures + 1;
            std::vector<T> values(numFeatures);
            std::string line = firstLine;
            size_t sampleIdx = 0;
            bool haveLine = !firstLine.empty();

            while (haveLine || getline(file, line)) {
                haveLine = false;
                if (line.empty() || line[0] == '%' || line == "\r" || line == " ") {
                    continue;
                }
                // Sparse data format ('{ ... }') is not yet supported; skip such lines.
                if (line[0] == '{') {
                    continue;
                }
                if (line[0] == '@') {
                    continue;
                }
                if (containsMissingValue(line)) {
                    ++missing_value_lines_;
                    continue;
                }

                const auto tokens = split(line, ',');
                if (tokens.size() != expectedTokens) {
                    throw std::invalid_argument("Sample " + std::to_string(sampleIdx) + " has " +
                        std::to_string(tokens.size()) + " tokens, expected " +
                        std::to_string(expectedTokens));
                }

                int pos = 0;
                size_t featureIdx = 0;
                int labelCode = 0;
                for (const auto& token : tokens) {
                    if (pos++ == labelIndex) {
                        if (token.empty()) {
                            throw std::invalid_argument("Empty class label at sample " + std::to_string(sampleIdx));
                        }
                        labelCode = encodeValue(classEncoder, className_, token);
                    } else {
                        // tokens.size() == numFeatures + 1 was checked above and
                        // exactly one token is the label, so featureIdx stays in range.
                        if (isNumericFeature[featureIdx]) {
                            values[featureIdx] = parseNumeric(token, sampleIdx, featureIdx);
                        } else {
                            if (token.empty()) {
                                throw std::invalid_argument("Empty categorical value at sample " +
                                    std::to_string(sampleIdx) + ", feature " +
                                    attributes_[featureIdx].first);
                            }
                            values[featureIdx] = static_cast<T>(
                                encodeValue(featureEncoders[featureIdx], attributes_[featureIdx].first, token));
                        }
                        ++featureIdx;
                    }
                }

                data_.appendSample(values, labelCode);
                if (++sampleIdx > DEFAULT_MAX_SAMPLES) {
                    throw std::invalid_argument("Number of samples (" + std::to_string(sampleIdx) +
                        ") exceeds maximum allowed (" +
                        std::to_string(DEFAULT_MAX_SAMPLES) + ")");
                }
            }

            if (sampleIdx == 0) {
                throw std::invalid_argument("No data samples found in file");
            }
        }

        // ==================== Validation ====================

        static void validateFilePath(const std::string& fileName)
        {
            if (fileName.empty()) {
                throw std::invalid_argument("File path cannot be empty");
            }
            if (fileName.find("..") != std::string::npos) {
                throw std::invalid_argument("Path traversal detected in file path: " + fileName);
            }

            const std::string suspiciousChars = "\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0b\x0c\x0e\x0f\x10\x11\x12\x13\x14\x15\x16\x17\x18\x19\x1a\x1b\x1c\x1d\x1e\x1f";
            for (char c : suspiciousChars) {
                if (fileName.find(c) != std::string::npos) {
                    throw std::invalid_argument("Invalid character detected in file path");
                }
            }

            constexpr size_t MAX_PATH_LENGTH = 4096;
            if (fileName.length() > MAX_PATH_LENGTH) {
                throw std::invalid_argument("File path too long (exceeds " +
                    std::to_string(MAX_PATH_LENGTH) + " characters)");
            }

            // No post-normalization traversal check: any ".." is already rejected
            // above, and canonical() never yields a path containing one.
        }

        /**
         * @brief Check the file size and the attribute count against the limits.
         *
         * The sample limit is not checked here: rows are counted as they stream
         * into the matrix, so parseDataSection() enforces it there.
         */
        static void validateResourceLimits(const std::string& fileName, size_t featureCount = 0)
        {
            try {
                if (std::filesystem::exists(fileName)) {
                    auto fileSize = std::filesystem::file_size(fileName);
                    if (fileSize > DEFAULT_MAX_FILE_SIZE) {
                        throw std::invalid_argument("File size (" + std::to_string(fileSize) +
                            " bytes) exceeds maximum allowed size (" +
                            std::to_string(DEFAULT_MAX_FILE_SIZE) + " bytes)");
                    }
                }
            }
            catch (const std::filesystem::filesystem_error&) {
                // Ignore: continue without the size check.
            }

            if (featureCount > DEFAULT_MAX_FEATURES) {
                throw std::invalid_argument("Number of features (" + std::to_string(featureCount) +
                    ") exceeds maximum allowed (" +
                    std::to_string(DEFAULT_MAX_FEATURES) + ")");
            }
        }

        /**
         * @brief Whether @p line opens with @p keyword, ignoring case and any
         *        leading whitespace. ARFF keywords are case-insensitive.
         */
        static bool startsWithKeyword(const std::string& line, const std::string& keyword)
        {
            size_t start = line.find_first_not_of(" \t");
            if (start == std::string::npos || line.size() - start < keyword.size()) {
                return false;
            }
            for (size_t i = 0; i < keyword.size(); ++i) {
                if (std::tolower(static_cast<unsigned char>(line[start + i])) !=
                    std::tolower(static_cast<unsigned char>(keyword[i]))) {
                    return false;
                }
            }
            return true;
        }

        /** @brief Detect an unquoted '?' (an ARFF missing value) in @p line. */
        static bool containsMissingValue(const std::string& line)
        {
            bool inQuotes = false;
            char quoteChar = '\0';
            for (char c : line) {
                if (!inQuotes && (c == '\'' || c == '\"')) {
                    inQuotes = true;
                    quoteChar = c;
                } else if (inQuotes && c == quoteChar) {
                    inQuotes = false;
                    quoteChar = '\0';
                } else if (!inQuotes && c == '?') {
                    return true;
                }
            }
            return false;
        }

        // ==================== Summary helpers ====================

        /**
         * @brief Parse the header and scan the data section of @p fileName.
         *
         * @param uniqueClasses Receives the class values in order of first
         *        appearance -- the same order load() assigns codes in -- so the
         *        summary and the loaded data agree.
         */
        static int parseArffFile(const std::string& fileName,
            std::vector<std::pair<std::string, std::string>>& attributes,
            std::vector<std::string>& uniqueClasses,
            size_t& sampleCount,
            size_t& missingValueLines,
            int classIndex = -1,
            const std::string& classNameToFind = "")
        {
            validateFilePath(fileName);

            std::ifstream file(fileName);
            if (!file.is_open()) {
                throw std::invalid_argument("Unable to open file: " + fileName);
            }

            std::string line;
            attributes.clear();
            uniqueClasses.clear();
            sampleCount = 0;
            missingValueLines = 0;

            while (getline(file, line)) {
                if (line.empty() || line[0] == '%' || line == "\r" || line == " ") {
                    continue;
                }
                if (line[0] == '{') {
                    continue;
                }
                if (startsWithKeyword(line, "@attribute")) {
                    std::stringstream ss(line);
                    std::string keyword, attribute, type_w;
                    ss >> keyword >> attribute;
                    if (attribute.empty()) {
                        throw std::invalid_argument("Empty attribute name in line: " + line);
                    }
                    // Same rejection parseHeader() applies, so summary() and
                    // load() accept exactly the same set of files.
                    for (const auto& existing : attributes) {
                        if (existing.first == trim(attribute)) {
                            throw std::invalid_argument("Duplicate attribute name: " + trim(attribute));
                        }
                    }
                    std::ostringstream typeStream;
                    while (ss >> type_w) {
                        if (typeStream.tellp() > 0) typeStream << " ";
                        typeStream << type_w;
                    }
                    std::string type = typeStream.str();
                    if (type.empty()) {
                        throw std::invalid_argument("Empty attribute type for attribute: " + attribute);
                    }
                    attributes.emplace_back(trim(attribute), trim(type));
                    continue;
                }
                if (line[0] == '@') {
                    continue;
                }
                break; // start of data section
            }

            if (attributes.empty()) {
                throw std::invalid_argument("No attributes found in file");
            }

            int actualClassIndex = classIndex;
            if (!classNameToFind.empty()) {
                actualClassIndex = -1;
                for (size_t i = 0; i < attributes.size(); ++i) {
                    if (attributes[i].first == classNameToFind) {
                        actualClassIndex = static_cast<int>(i);
                        break;
                    }
                }
                if (actualClassIndex == -1) {
                    throw std::invalid_argument("Class name '" + classNameToFind + "' not found in attributes");
                }
            }

            do {
                if (line.empty() || line[0] == '@' || line[0] == '%' || line[0] == '{') {
                    continue;
                }
                if (containsMissingValue(line)) {
                    ++missingValueLines;
                    continue;
                }
                {
                    auto tokens = splitStatic(line, ',');
                    if (!tokens.empty()) {
                        std::string classValue;
                        if (actualClassIndex == -1) {
                            classValue = trim(tokens.back());
                        } else if (actualClassIndex == 0) {
                            classValue = trim(tokens.front());
                        } else if (actualClassIndex > 0 &&
                            static_cast<size_t>(actualClassIndex) < tokens.size()) {
                            classValue = trim(tokens[actualClassIndex]);
                        }
                        if (!classValue.empty()) {
                            const std::string label = stateLabel(classValue);
                            if (std::find(uniqueClasses.begin(), uniqueClasses.end(), label) ==
                                uniqueClasses.end()) {
                                uniqueClasses.push_back(label);
                            }
                            sampleCount++;
                        }
                    }
                }
            }
            while (getline(file, line));

            return actualClassIndex;
        }

        static ArffSummary summarizeFile(const std::string& fileName, bool classLast)
        {
            ArffSummary summary;
            std::vector<std::pair<std::string, std::string>> attributes;
            std::vector<std::string> uniqueClasses;
            size_t sampleCount = 0;
            size_t missingValueLines = 0;

            parseArffFile(fileName, attributes, uniqueClasses, sampleCount, missingValueLines,
                classLast ? -1 : 0);

            if (classLast) {
                summary.className = attributes.back().first;
                summary.classType = attributes.back().second;
                attributes.pop_back();
            } else {
                summary.className = attributes.front().first;
                summary.classType = attributes.front().second;
                attributes.erase(attributes.begin());
            }

            summary.numFeatures = attributes.size();
            for (const auto& attr : attributes) {
                summary.featureInfo.emplace_back(attr.first, attr.second);
            }
            summary.numSamples = sampleCount;
            summary.numMissingValueLines = missingValueLines;
            summary.numClasses = uniqueClasses.size();
            summary.classLabels = std::move(uniqueClasses);
            return summary;
        }

        static ArffSummary summarizeFile(const std::string& fileName, const std::string& className)
        {
            ArffSummary summary;
            std::vector<std::pair<std::string, std::string>> attributes;
            std::vector<std::string> uniqueClasses;
            size_t sampleCount = 0;
            size_t missingValueLines = 0;

            int classIndex = parseArffFile(fileName, attributes, uniqueClasses, sampleCount,
                missingValueLines, -1, className);

            summary.className = attributes[classIndex].first;
            summary.classType = attributes[classIndex].second;
            attributes.erase(attributes.begin() + classIndex);
            summary.numFeatures = attributes.size();

            for (const auto& attr : attributes) {
                summary.featureInfo.emplace_back(attr.first, attr.second);
            }
            summary.numSamples = sampleCount;
            summary.numMissingValueLines = missingValueLines;
            summary.numClasses = uniqueClasses.size();
            summary.classLabels = std::move(uniqueClasses);
            return summary;
        }

        static std::vector<std::string> splitStatic(const std::string& text, char delimiter)
        {
            std::vector<std::string> result;
            std::stringstream ss(text);
            std::string token;
            while (std::getline(ss, token, delimiter)) {
                result.push_back(trim(token));
            }
            return result;
        }

    private:
        BasicArffData<T> data_;
        std::map<std::string, bool> numeric_features_;
        std::vector<std::pair<std::string, std::string>> attributes_;
        std::string className_;
        std::string classType_;
        std::map<std::string, std::vector<std::string>> states_;
        size_t missing_value_lines_ = 0;
    };

    /** @brief Single-precision reader (the default). */
    using ArffFiles = BasicArffFiles<float>;
    /** @brief Double-precision reader. */
    using ArffFilesD = BasicArffFiles<double>;

} // namespace ArffFiles

#endif // ARFFFILES_IMPL_HPP
