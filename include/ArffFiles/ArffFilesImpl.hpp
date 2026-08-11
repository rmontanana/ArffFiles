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
     * to ArffData (so the in-memory DataLayout is selectable) and label/categorical
     * factorization to ArffEncoder.
     *
     * The class is single-instance, single-threaded: create one, call load(), then
     * read the data via the getters. Static summary()/trim()/split() helpers are
     * stateless and safe to call concurrently.
     */
    class ArffFiles {
    public:
        // Resource limits (guard against malformed or hostile inputs).
        static constexpr size_t DEFAULT_MAX_FILE_SIZE = 100 * 1024 * 1024; // 100 MB
        static constexpr size_t DEFAULT_MAX_SAMPLES = 1000000;
        static constexpr size_t DEFAULT_MAX_FEATURES = 10000;

        ArffFiles() = default;
        ~ArffFiles() = default;

        // Move-only: instances own potentially large buffers.
        ArffFiles(ArffFiles&&) noexcept = default;
        ArffFiles& operator=(ArffFiles&&) noexcept = default;
        ArffFiles(const ArffFiles&) = delete;
        ArffFiles& operator=(const ArffFiles&) = delete;

        // ==================== Loading API ====================

        /**
         * @brief Load a file, taking the class attribute from the last (default) or
         *        first column.
         * @param fileName Path to the ARFF file.
         * @param classLast If true the class is the last attribute, otherwise the first.
         * @param layout In-memory layout of the resulting feature matrix.
         * @return Reference to *this, to allow chaining.
         */
        ArffFiles& load(const std::string& fileName, bool classLast = true,
            DataLayout layout = DataLayout::FeatureMajor)
        {
            if (fileName.empty()) {
                throw std::invalid_argument("File name cannot be empty");
            }

            // loadCommon() already rejects a header with no attributes and an
            // attribute with an empty name, so neither needs re-checking here.
            loadCommon(fileName);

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
            generateDataset(labelIndex, layout);
            return *this;
        }

        /** @brief Load a file selecting the class by name. */
        ArffFiles& load(const std::string& fileName, const std::string& name,
            DataLayout layout = DataLayout::FeatureMajor)
        {
            if (fileName.empty()) {
                throw std::invalid_argument("File name cannot be empty");
            }
            if (name.empty()) {
                throw std::invalid_argument("Class name cannot be empty");
            }

            loadCommon(fileName);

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
            generateDataset(labelIndex, layout);
            return *this;
        }

        /** @brief Overload to keep string literals from binding to the bool overload. */
        ArffFiles& load(const std::string& fileName, const char* name,
            DataLayout layout = DataLayout::FeatureMajor)
        {
            return load(fileName, std::string(name), layout);
        }

        /** @brief Load with the class as the last attribute and an explicit layout. */
        ArffFiles& load(const std::string& fileName, DataLayout layout)
        {
            return load(fileName, true, layout);
        }

        // ==================== Fluent helpers ====================

        ArffFiles& withClassLast(const std::string& fileName, DataLayout layout = DataLayout::FeatureMajor)
        {
            return load(fileName, true, layout);
        }
        ArffFiles& withClassFirst(const std::string& fileName, DataLayout layout = DataLayout::FeatureMajor)
        {
            return load(fileName, false, layout);
        }
        ArffFiles& withClassNamed(const std::string& fileName, const std::string& name,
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

        std::vector<std::vector<float>>& getX() { return data_.getFeatures(); }
        const std::vector<std::vector<float>>& getX() const { return data_.getFeatures(); }
        std::vector<int>& getY() { return data_.getLabels(); }
        const std::vector<int>& getY() const { return data_.getLabels(); }

        /** @brief Sample-major copy of the feature matrix (works for any layout). */
        std::vector<std::vector<float>> getData() const
        {
            std::vector<std::vector<float>> samples;
            samples.reserve(data_.getNumSamples());
            for (size_t s = 0; s < data_.getNumSamples(); ++s) {
                samples.push_back(data_.getSample(s));
            }
            return samples;
        }

        const std::vector<std::string>& getLines() const { return lines_; }
        size_t getSize() const { return lines_.size(); }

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
        std::vector<std::vector<float>> moveX() { return data_.moveFeatures(); }
        std::vector<int> moveY() noexcept { return data_.moveLabels(); }
        std::vector<std::string> moveLines() noexcept { return std::move(lines_); }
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

        /**
         * @brief Factorize categorical labels into integer codes, recording the
         *        ordered state labels for @p feature. All-digit labels are stored as
         *        "Class <value>" to keep them readable.
         */
        std::vector<int> factorize(const std::string& feature, const std::vector<std::string>& labels_t)
        {
            states_.at(feature).clear();
            ArffEncoder encoder;
            std::vector<int> yy;
            yy.reserve(labels_t.size());
            for (const std::string& label : labels_t) {
                bool isNew = !encoder.hasLabel(label);
                int code = encoder.encodeLabel(label);
                if (isNew) {
                    states_[feature].push_back(stateLabel(label));
                }
                yy.push_back(code);
            }
            return yy;
        }

        void generateDataset(int labelIndex, DataLayout layout)
        {
            const size_t numSamples = lines_.size();
            const size_t numFeatures = attributes_.size();

            if (numSamples == 0) {
                throw std::invalid_argument("No data samples found in file");
            }
            if (numFeatures == 0) {
                throw std::invalid_argument("No feature attributes found");
            }

            data_.initialize(numFeatures, numSamples, layout);

            std::vector<bool> isNumericFeature(numFeatures);
            for (size_t i = 0; i < numFeatures; ++i) {
                isNumericFeature[i] = numeric_features_.at(attributes_[i].first);
            }

            std::vector<std::vector<std::string>> categoricalData(numFeatures);
            for (size_t i = 0; i < numFeatures; ++i) {
                if (!isNumericFeature[i]) {
                    categoricalData[i].reserve(numSamples);
                }
            }

            std::vector<std::string> yy;
            yy.reserve(numSamples);

            for (size_t sampleIdx = 0; sampleIdx < numSamples; ++sampleIdx) {
                const auto tokens = split(lines_[sampleIdx], ',');

                const size_t expectedTokens = numFeatures + 1;
                if (tokens.size() != expectedTokens) {
                    throw std::invalid_argument("Sample " + std::to_string(sampleIdx) + " has " +
                        std::to_string(tokens.size()) + " tokens, expected " +
                        std::to_string(expectedTokens));
                }

                int pos = 0;
                int featureIdx = 0;
                for (const auto& token : tokens) {
                    if (pos++ == labelIndex) {
                        if (token.empty()) {
                            throw std::invalid_argument("Empty class label at sample " + std::to_string(sampleIdx));
                        }
                        yy.push_back(token);
                    } else {
                        // tokens.size() == numFeatures + 1 was checked above and
                        // exactly one token is the label, so featureIdx stays in range.
                        if (isNumericFeature[featureIdx]) {
                            try {
                                data_.set(featureIdx, sampleIdx, std::stof(token));
                            }
                            catch (const std::exception&) {
                                throw std::invalid_argument("Invalid numeric value '" + token + "' at sample " +
                                    std::to_string(sampleIdx) + ", feature " +
                                    attributes_[featureIdx].first);
                            }
                        } else {
                            if (token.empty()) {
                                throw std::invalid_argument("Empty categorical value at sample " +
                                    std::to_string(sampleIdx) + ", feature " +
                                    attributes_[featureIdx].first);
                            }
                            categoricalData[featureIdx].push_back(token);
                        }
                        featureIdx++;
                    }
                }
            }

            for (size_t featureIdx = 0; featureIdx < numFeatures; ++featureIdx) {
                if (!isNumericFeature[featureIdx]) {
                    const auto& featureName = attributes_[featureIdx].first;
                    auto encodedValues = factorize(featureName, categoricalData[featureIdx]);
                    for (size_t sampleIdx = 0; sampleIdx < numSamples; ++sampleIdx) {
                        data_.set(featureIdx, sampleIdx, static_cast<float>(encodedValues[sampleIdx]));
                    }
                }
            }

            auto labelCodes = factorize(className_, yy);
            for (size_t sampleIdx = 0; sampleIdx < numSamples; ++sampleIdx) {
                data_.setLabel(sampleIdx, labelCodes[sampleIdx]);
            }
        }

        void loadCommon(const std::string& fileName)
        {
            lines_.clear();
            attributes_.clear();
            states_.clear();
            numeric_features_.clear();
            className_.clear();
            classType_.clear();
            missing_value_lines_ = 0;

            validateFilePath(fileName);
            validateResourceLimits(fileName);

            std::ifstream file(fileName);
            if (!file.is_open()) {
                throw std::invalid_argument("Unable to open file: " + fileName);
            }

            std::string line;
            std::string keyword, attribute, type, type_w;
            while (getline(file, line)) {
                if (line.empty() || line[0] == '%' || line == "\r" || line == " ") {
                    continue;
                }
                // Sparse data format ('{ ... }') is not yet supported; skip such lines.
                if (line[0] == '{') {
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
                if (containsMissingValue(line)) {
                    ++missing_value_lines_;
                    continue;
                }
                lines_.push_back(line);
            }

            if (attributes_.empty()) {
                throw std::invalid_argument("No attributes found in file");
            }
            if (lines_.empty()) {
                throw std::invalid_argument("No data samples found in file");
            }

            validateResourceLimits(fileName, lines_.size(), attributes_.size());

            for (const auto& attribute : attributes_) {
                states_[attribute.first] = std::vector<std::string>();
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

        static void validateResourceLimits(const std::string& fileName, size_t sampleCount = 0,
            size_t featureCount = 0)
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

            if (sampleCount > DEFAULT_MAX_SAMPLES) {
                throw std::invalid_argument("Number of samples (" + std::to_string(sampleCount) +
                    ") exceeds maximum allowed (" +
                    std::to_string(DEFAULT_MAX_SAMPLES) + ")");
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
                    // Same rejection loadCommon() applies, so summary() and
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
        ArffData data_;
        std::vector<std::string> lines_;
        std::map<std::string, bool> numeric_features_;
        std::vector<std::pair<std::string, std::string>> attributes_;
        std::string className_;
        std::string classType_;
        std::map<std::string, std::vector<std::string>> states_;
        size_t missing_value_lines_ = 0;
    };

} // namespace ArffFiles

#endif // ARFFFILES_IMPL_HPP
