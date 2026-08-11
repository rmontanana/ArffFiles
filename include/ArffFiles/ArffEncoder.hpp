#ifndef ARFFFILES_ENCODER_HPP
#define ARFFFILES_ENCODER_HPP

#include <string>
#include <vector>
#include <map>
#include <stdexcept>

namespace ArffFiles {

/**
 * @brief Encoder for categorical labels to numeric codes.
 *
 * Maintains a bidirectional mapping between categorical string labels and the
 * numeric codes assigned to them. Codes are assigned in first-encounter order,
 * starting at 0. The class is move-only to make ownership of the (potentially
 * large) internal maps explicit.
 *
 * @code
 * ArffEncoder encoder;
 * auto codes = encoder.encode({"cat", "dog", "cat", "bird"}); // {0, 1, 0, 2}
 * auto labels = encoder.getLabels();                          // {"cat", "dog", "bird"}
 * @endcode
 */
class ArffEncoder {
public:
    ArffEncoder() = default;
    ~ArffEncoder() = default;

    // Move-only: copying the internal maps is rarely intended.
    ArffEncoder(ArffEncoder&&) noexcept = default;
    ArffEncoder& operator=(ArffEncoder&&) noexcept = default;
    ArffEncoder(const ArffEncoder&) = delete;
    ArffEncoder& operator=(const ArffEncoder&) = delete;

    /**
     * @brief Encode a vector of labels to numeric codes.
     * @param labels Vector of categorical labels.
     * @return Vector of numeric codes, one per input label.
     */
    std::vector<int> encode(const std::vector<std::string>& labels) {
        std::vector<int> codes;
        codes.reserve(labels.size());
        for (const auto& label : labels) {
            codes.push_back(encodeLabel(label));
        }
        return codes;
    }

    /**
     * @brief Encode a single label, assigning a new code if unseen.
     * @param label The categorical label to encode.
     * @return The numeric code for the label.
     */
    int encodeLabel(const std::string& label) {
        auto it = labelMap_.find(label);
        if (it == labelMap_.end()) {
            int code = static_cast<int>(labelMap_.size());
            labelMap_[label] = code;
            labelVector_.push_back(label);
            return code;
        }
        return it->second;
    }

    /** @brief Number of unique labels seen. */
    size_t size() const noexcept { return labelMap_.size(); }

    /** @brief Whether @p label has already been encoded. */
    bool hasLabel(const std::string& label) const noexcept {
        return labelMap_.find(label) != labelMap_.end();
    }

    /** @brief All encoded labels, in code order. Copies, so it can throw. */
    std::vector<std::string> getLabels() const { return labelVector_; }

    /**
     * @brief Label assigned to a given code.
     * @throws std::out_of_range if @p code is out of bounds.
     */
    std::string getLabelAt(int code) const {
        if (code < 0 || code >= static_cast<int>(labelVector_.size())) {
            throw std::out_of_range("Code index out of range: " + std::to_string(code));
        }
        return labelVector_[code];
    }

    /** @brief Code for @p label, or -1 if it has not been encoded. */
    int getCodeFor(const std::string& label) const noexcept {
        auto it = labelMap_.find(label);
        return (it != labelMap_.end()) ? it->second : -1;
    }

    /** @brief Drop all state so the encoder can be reused for another feature. */
    void clear() noexcept {
        labelMap_.clear();
        labelVector_.clear();
    }

    /** @brief Whether no labels have been encoded yet. */
    bool empty() const noexcept { return labelMap_.empty(); }

private:
    std::map<std::string, int> labelMap_;   // label -> code
    std::vector<std::string> labelVector_;  // code  -> label
};

} // namespace ArffFiles

#endif // ARFFFILES_ENCODER_HPP
