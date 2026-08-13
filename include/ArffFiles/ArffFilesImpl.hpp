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
#include <locale>
#include <stdexcept>
#include <type_traits>
#include <utility>

#if defined(__has_include)
#  if __has_include(<charconv>)
#    include <charconv>
#    define ARFFLIB_HAS_CHARCONV 1
#  endif
#endif
#ifndef ARFFLIB_HAS_CHARCONV
#  define ARFFLIB_HAS_CHARCONV 0
#endif

#include "ArffFiles/ArffEncoder.hpp"
#include "ArffFiles/ArffData.hpp"
#include "arffFiles_config.h"

namespace ArffFiles {

    /**
     * @brief Number conversion that does not consult the process locale.
     *
     * std::from_chars / std::to_chars gained their floating-point overloads
     * later than the integral ones, and some standard libraries ship them
     * without advertising `__cpp_lib_to_chars` -- libc++ 21 is one. So instead of
     * trusting the feature macro, each helper is picked by overload resolution:
     * the charconv version wins whenever the call actually compiles, and a
     * classic-locale stream takes over when it does not.
     *
     * The int/long parameter is only there to rank the overloads; callers pass 0.
     */
    namespace detail {

#if ARFFLIB_HAS_CHARCONV
        template <typename U>
        auto parseNumber(const char* first, const char* last, U& out, int)
            -> decltype(std::from_chars(first, last, out), bool())
        {
            auto result = std::from_chars(first, last, out);
            // Reject trailing garbage: "1.2abc" is not a number.
            return result.ec == std::errc() && result.ptr == last;
        }

        template <typename U>
        auto shortestDecimal(char* first, char* last, U value, int)
            -> decltype(std::to_chars(first, last, value), std::string())
        {
            auto result = std::to_chars(first, last, value);
            return result.ec == std::errc() ? std::string(first, result.ptr) : std::string();
        }
#endif

        template <typename U>
        bool parseNumber(const char* first, const char* last, U& out, long)
        {
            std::istringstream stream(std::string(first, last));
            stream.imbue(std::locale::classic());
            stream >> out;
            return !stream.fail() && stream.eof();
        }

        /** @brief Empty means "this build cannot print shortest decimals". */
        template <typename U>
        std::string shortestDecimal(char*, char*, U, long)
        {
            return std::string();
        }

        template <typename U>
        bool parse(const std::string& text, U& out)
        {
            return parseNumber(text.data(), text.data() + text.size(), out, 0);
        }

        template <typename U>
        std::string shortest(U value)
        {
            char buffer[64];
            return shortestDecimal(buffer, buffer + sizeof(buffer), value, 0);
        }

    } // namespace detail

    /**
     * @brief Ceilings the loader enforces, to guard against malformed or hostile
     *        inputs. Adjust with BasicArffFiles::setLimits().
     */
    struct ResourceLimits {
        size_t maxFileSize = 100 * 1024 * 1024;  // 100 MB
        size_t maxSamples = 1000000;
        size_t maxFeatures = 10000;
    };

    /** @brief Scalar width a file needs, as reported by probeScalar(). */
    enum class Scalar {
        Float,   // every numeric value round-trips through float
        Double   // at least one value needs more precision than float offers
    };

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

        // Default resource limits, kept as named constants for callers that want
        // to derive their own ResourceLimits from them.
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

        // ==================== Configuration ====================

        /**
         * @brief Replace the resource ceilings enforced during load().
         *
         * Defaults are 100 MB, 1,000,000 samples and 10,000 features. Raise them
         * for a legitimately large dataset; lower them to harden against
         * untrusted input.
         */
        BasicArffFiles& setLimits(const ResourceLimits& limits)
        {
            limits_ = limits;
            return *this;
        }
        const ResourceLimits& getLimits() const noexcept { return limits_; }

        /**
         * @brief Seed each categorical attribute's codes from its `{a,b,c}`
         *        declaration instead of from the order values appear in the data.
         *
         * With this on, codes are stable across files that share a header, and a
         * value declared but never used still shows up in getStates(). Off (the
         * default) codes follow first appearance, which is what 1.x did.
         */
        BasicArffFiles& setUseDeclaredStates(bool use = true)
        {
            use_declared_states_ = use;
            return *this;
        }
        bool usesDeclaredStates() const noexcept { return use_declared_states_; }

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

        /**
         * @brief The values listed in a `{a,b,c}` attribute declaration, in order.
         *
         * Returns an empty vector for a numeric or otherwise non-nominal type.
         */
        static std::vector<std::string> parseNominalValues(const std::string& type)
        {
            const std::string t = trim(type);
            if (t.size() < 2 || t.front() != '{' || t.back() != '}') {
                return {};
            }
            std::vector<std::string> values;
            for (auto& value : splitStatic(t.substr(1, t.size() - 2), ',')) {
                if (!value.empty()) {
                    values.push_back(value);
                }
            }
            return values;
        }

        /**
         * @brief Convert @p token to @p out, independently of the process locale.
         * @return false if the token is not a complete, in-range number.
         */
        static bool parseScalar(const std::string& token, T& out)
        {
            return !token.empty() && detail::parse(token, out);
        }

        /**
         * @brief Sample @p fileName and report whether float holds its numbers.
         *
         * Reads the header and then up to @p maxRows data rows, checking every
         * numeric value against the only criterion that matters: does a float
         * reproduce the decimal the file actually wrote? Values with 6 or fewer
         * significant digits always do, so most files answer without any
         * conversion at all.
         *
         * Use it to choose between ArffFiles and ArffFilesD; it never loads the
         * data and never decides anything on its own.
         */
        static Scalar probeScalar(const std::string& fileName, size_t maxRows = 1000)
        {
            if (fileName.empty()) {
                throw std::invalid_argument("File name cannot be empty");
            }
            validateFilePath(fileName);

            std::ifstream file(fileName);
            if (!file.is_open()) {
                throw std::invalid_argument("Unable to open file: " + fileName);
            }

            std::vector<bool> isNumeric;
            std::string line;
            while (getline(file, line)) {
                if (line.empty() || line[0] == '%' || line == "\r" || line == " ") {
                    continue;
                }
                if (startsWithKeyword(line, "@attribute")) {
                    std::stringstream ss(line);
                    std::string keyword, attribute, rest, word;
                    ss >> keyword >> attribute;
                    std::ostringstream typeStream;
                    while (ss >> word) {
                        if (typeStream.tellp() > 0) typeStream << " ";
                        typeStream << word;
                    }
                    std::string type = typeStream.str();
                    std::transform(type.begin(), type.end(), type.begin(), ::toupper);
                    isNumeric.push_back(type == "REAL" || type == "INTEGER" || type == "NUMERIC");
                    continue;
                }
                if (line[0] == '@') {
                    continue;
                }
                break;  // start of the data section
            }

            size_t rows = 0;
            do {
                if (line.empty() || line[0] == '@' || line[0] == '%' || line[0] == '{') {
                    continue;
                }
                auto tokens = splitStatic(line, ',');
                for (size_t i = 0; i < tokens.size() && i < isNumeric.size(); ++i) {
                    if (!isNumeric[i] || tokens[i].empty() || tokens[i] == "?") {
                        continue;
                    }
                    if (!floatKeepsDecimal(tokens[i])) {
                        return Scalar::Double;
                    }
                }
                if (++rows >= maxRows) {
                    break;
                }
            }
            while (getline(file, line));

            return Scalar::Float;
        }

    private:
        /** @brief Significant decimal digits written in @p token. */
        static size_t significantDigits(const std::string& token)
        {
            size_t digits = 0;
            bool started = false;
            for (char c : token) {
                if (c == 'e' || c == 'E') {
                    break;
                }
                if (c >= '0' && c <= '9') {
                    if (c != '0') started = true;
                    if (started) ++digits;
                }
            }
            return digits;
        }

        /**
         * @brief Does a float reproduce the decimal @p token was written with?
         *
         * FLT_DIG guarantees a round-trip for 6 significant digits, so anything
         * shorter is accepted outright. Longer values get the exact test: parse
         * to float, print the shortest decimal that reproduces that float, and
         * compare it with the original as a number.
         */
        static bool floatKeepsDecimal(const std::string& token)
        {
            if (significantDigits(token) <= 6) {
                return true;
            }
            float asFloat = 0.0f;
            double asDouble = 0.0;
            if (!detail::parse(token, asFloat) || !detail::parse(token, asDouble)) {
                return true;   // not a number we can judge; leave it alone
            }
            const std::string printed = detail::shortest(asFloat);
            if (printed.empty()) {
                // Reached only where the standard library lacks a floating-point
                // std::to_chars, so no test on a charconv-capable toolchain can
                // cover it. The exact check is unavailable there; answer with the
                // wider type rather than risk losing digits.
                return false;   // LCOV_EXCL_LINE
            }
            // A failed re-parse leaves roundTripped at zero, which compares
            // unequal and so answers "float is not enough" -- the safe side.
            double roundTripped = 0.0;
            detail::parse(printed, roundTripped);
            return roundTripped == asDouble;
        }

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
            T value{};
            if (!parseScalar(token, value)) {
                throw std::invalid_argument("Invalid numeric value '" + token + "' at sample " +
                    std::to_string(sampleIdx) + ", feature " +
                    attributes_[featureIdx].first);
            }
            return value;
        }

        /**
         * @brief Expand a sparse row `{index value, ...}` into a full token list.
         *
         * Per the ARFF specification an omitted entry is zero, which for a nominal
         * attribute means its first declared value. Indices address the attributes
         * as declared, class included.
         *
         * @return false if @p line is not a sparse row.
         */
        static bool expandSparseRow(const std::string& line,
            const std::vector<std::string>& defaults,
            std::vector<std::string>& tokens, size_t sampleIdx)
        {
            const std::string t = trim(line);
            if (t.size() < 2 || t.front() != '{' || t.back() != '}') {
                return false;
            }
            tokens = defaults;
            const std::string body = trim(t.substr(1, t.size() - 2));
            if (body.empty()) {
                return true;    // '{}' is a legal all-defaults row
            }
            for (const auto& entry : splitStatic(body, ',')) {
                if (entry.empty()) {
                    continue;
                }
                const size_t space = entry.find_first_of(" \t");
                if (space == std::string::npos) {
                    throw std::invalid_argument("Malformed sparse entry '" + entry + "' at sample " +
                        std::to_string(sampleIdx) + ": expected '<index> <value>'");
                }
                const std::string indexToken = entry.substr(0, space);
                size_t index = 0;
                try {
                    size_t consumed = 0;
                    index = std::stoul(indexToken, &consumed);
                    if (consumed != indexToken.size()) {
                        throw std::invalid_argument("not an index");
                    }
                }
                catch (const std::exception&) {
                    throw std::invalid_argument("Malformed sparse index '" + indexToken +
                        "' at sample " + std::to_string(sampleIdx));
                }
                if (index >= tokens.size()) {
                    throw std::invalid_argument("Sparse index " + std::to_string(index) +
                        " at sample " + std::to_string(sampleIdx) + " is out of range (" +
                        std::to_string(tokens.size()) + " attributes)");
                }
                tokens[index] = trim(entry.substr(space + 1));
            }
            return true;
        }

        /**
         * @brief Default token for every attribute in a sparse row: "0" for a
         *        numeric attribute, the first declared value for a nominal one.
         * @param types Attribute types in declaration order, class included.
         */
        static std::vector<std::string> sparseDefaults(const std::vector<std::string>& types)
        {
            std::vector<std::string> defaults(types.size(), "0");
            for (size_t i = 0; i < types.size(); ++i) {
                const auto declared = parseNominalValues(types[i]);
                if (!declared.empty()) {
                    defaults[i] = declared.front();
                }
            }
            return defaults;
        }

        /** @brief Attribute types in declaration order, re-inserting the class. */
        std::vector<std::string> declaredTypes(int labelIndex) const
        {
            std::vector<std::string> types;
            types.reserve(attributes_.size() + 1);
            for (const auto& attribute : attributes_) {
                types.push_back(attribute.second);
            }
            types.insert(types.begin() + labelIndex, classType_);
            return types;
        }

        /**
         * @brief Pre-load the encoder for @p feature with its declared values, so
         *        codes follow declaration order rather than first appearance.
         */
        void seedDeclaredStates(ArffEncoder& encoder, const std::string& feature,
            const std::string& type)
        {
            for (const auto& value : parseNominalValues(type)) {
                if (!encoder.hasLabel(value)) {
                    states_[feature].push_back(stateLabel(value));
                    encoder.encodeLabel(value);
                }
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
            if (use_declared_states_) {
                for (size_t i = 0; i < numFeatures; ++i) {
                    if (!isNumericFeature[i]) {
                        seedDeclaredStates(featureEncoders[i], attributes_[i].first, attributes_[i].second);
                    }
                }
                seedDeclaredStates(classEncoder, className_, classType_);
            }

            const size_t expectedTokens = numFeatures + 1;
            const auto defaults = sparseDefaults(declaredTypes(labelIndex));
            std::vector<T> values(numFeatures);
            std::vector<std::string> sparseTokens;
            std::string line = firstLine;
            size_t sampleIdx = 0;
            bool haveLine = !firstLine.empty();

            while (haveLine || getline(file, line)) {
                haveLine = false;
                if (line.empty() || line[0] == '%' || line == "\r" || line == " ") {
                    continue;
                }
                if (line[0] == '@') {
                    continue;
                }
                if (containsMissingValue(line)) {
                    ++missing_value_lines_;
                    continue;
                }

                const bool sparse = expandSparseRow(line, defaults, sparseTokens, sampleIdx);
                const auto tokens = sparse ? sparseTokens : split(line, ',');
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
                if (++sampleIdx > limits_.maxSamples) {
                    throw std::invalid_argument("Number of samples (" + std::to_string(sampleIdx) +
                        ") exceeds maximum allowed (" +
                        std::to_string(limits_.maxSamples) + ")");
                }
            }

            if (sampleIdx == 0) {
                throw std::invalid_argument("No data samples found in file");
            }
        }

        // ==================== Validation ====================

        // Every public entry point rejects an empty file name before reaching
        // here (with the "File name cannot be empty" message the tests expect),
        // so this helper only checks what those callers do not.
        static void validateFilePath(const std::string& fileName)
        {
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
        void validateResourceLimits(const std::string& fileName, size_t featureCount = 0) const
        {
            try {
                if (std::filesystem::exists(fileName)) {
                    auto fileSize = std::filesystem::file_size(fileName);
                    if (fileSize > limits_.maxFileSize) {
                        throw std::invalid_argument("File size (" + std::to_string(fileSize) +
                            " bytes) exceeds maximum allowed size (" +
                            std::to_string(limits_.maxFileSize) + " bytes)");
                    }
                }
            }
            catch (const std::filesystem::filesystem_error&) {
                // Ignore: continue without the size check.
            }

            if (featureCount > limits_.maxFeatures) {
                throw std::invalid_argument("Number of features (" + std::to_string(featureCount) +
                    ") exceeds maximum allowed (" +
                    std::to_string(limits_.maxFeatures) + ")");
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

            std::vector<std::string> types;
            types.reserve(attributes.size());
            for (const auto& attribute : attributes) {
                types.push_back(attribute.second);
            }
            const auto defaults = sparseDefaults(types);
            std::vector<std::string> sparseTokens;

            do {
                if (line.empty() || line[0] == '@' || line[0] == '%') {
                    continue;
                }
                if (containsMissingValue(line)) {
                    ++missingValueLines;
                    continue;
                }
                {
                    const bool sparse = expandSparseRow(line, defaults, sparseTokens, sampleCount);
                    auto tokens = sparse ? sparseTokens : splitStatic(line, ',');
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
        ResourceLimits limits_{};
        bool use_declared_states_ = false;
    };

    /** @brief Single-precision reader (the default). */
    using ArffFiles = BasicArffFiles<float>;
    /** @brief Double-precision reader. */
    using ArffFilesD = BasicArffFiles<double>;

} // namespace ArffFiles

#endif // ARFFFILES_IMPL_HPP
