#ifndef ARFFFILES_DATA_HPP
#define ARFFFILES_DATA_HPP

#include <string>
#include <vector>
#include <cassert>
#include <stdexcept>
#include <utility>

namespace ArffFiles {

/**
 * @brief Memory layout for the feature matrix.
 *
 * - FeatureMajor: X[feature][sample] - the classic ArffFiles layout, returned
 *   directly by ArffFiles::getX().
 * - SampleMajor: X[sample][feature] - a flat, ML-framework-friendly layout,
 *   accessed through ArffFiles::getData() / getSample().
 */
enum class DataLayout {
    FeatureMajor,  // X[feature][sample]
    SampleMajor    // X[sample][feature]
};

/**
 * @brief Storage for the feature matrix and label vector with layout support.
 *
 * The class allocates either a feature-major vector-of-vectors or a single flat
 * sample-major buffer depending on the requested DataLayout, and exposes a
 * uniform set/get interface keyed by (featureIdx, sampleIdx). It is move-only.
 */
class ArffData {
public:
    ArffData() = default;
    ~ArffData() = default;
    ArffData(ArffData&&) noexcept = default;
    ArffData& operator=(ArffData&&) noexcept = default;
    ArffData(const ArffData&) = delete;
    ArffData& operator=(const ArffData&) = delete;

    /**
     * @brief Allocate storage for @p numFeatures x @p numSamples plus labels.
     */
    void initialize(size_t numFeatures, size_t numSamples, DataLayout layout = DataLayout::FeatureMajor) {
        layout_ = layout;
        numFeatures_ = numFeatures;
        numSamples_ = numSamples;
        data_.clear();
        flatData_.clear();
        if (layout == DataLayout::FeatureMajor) {
            data_.assign(numFeatures, std::vector<float>(numSamples));
        } else {
            flatData_.assign(numSamples * numFeatures, 0.0f);
        }
        labels_.assign(numSamples, 0);
    }

    void set(size_t featureIdx, size_t sampleIdx, float value) {
        assert(featureIdx < numFeatures_);
        assert(sampleIdx < numSamples_);
        if (layout_ == DataLayout::FeatureMajor) {
            data_[featureIdx][sampleIdx] = value;
        } else {
            flatData_[sampleIdx * numFeatures_ + featureIdx] = value;
        }
    }

    float get(size_t featureIdx, size_t sampleIdx) const {
        assert(featureIdx < numFeatures_);
        assert(sampleIdx < numSamples_);
        if (layout_ == DataLayout::FeatureMajor) {
            return data_[featureIdx][sampleIdx];
        }
        return flatData_[sampleIdx * numFeatures_ + featureIdx];
    }

    void setLabel(size_t sampleIdx, int label) {
        assert(sampleIdx < numSamples_);
        labels_[sampleIdx] = label;
    }

    int getLabel(size_t sampleIdx) const {
        assert(sampleIdx < numSamples_);
        return labels_[sampleIdx];
    }

    /**
     * @brief Feature-major view of the data.
     * @throws std::logic_error if the layout is SampleMajor, where this matrix
     *         is never populated. Use getSample() or ArffFiles::getData().
     */
    std::vector<std::vector<float>>& getFeatures()
    {
        requireFeatureMajor();
        return data_;
    }
    const std::vector<std::vector<float>>& getFeatures() const
    {
        requireFeatureMajor();
        return data_;
    }

    /**
     * @brief Build a single sample as a feature vector, regardless of layout.
     */
    std::vector<float> getSample(size_t sampleIdx) const {
        assert(sampleIdx < numSamples_);
        std::vector<float> sample(numFeatures_);
        for (size_t f = 0; f < numFeatures_; ++f) {
            sample[f] = get(f, sampleIdx);
        }
        return sample;
    }

    std::vector<int>& getLabels() { return labels_; }
    const std::vector<int>& getLabels() const { return labels_; }

    /**
     * @brief Move the feature-major matrix and the labels out in one go,
     *        leaving this object reset.
     */
    std::pair<std::vector<std::vector<float>>, std::vector<int>> moveData()
    {
        requireFeatureMajor();
        auto features = std::move(data_);
        auto labels = std::move(labels_);
        reset();
        return { std::move(features), std::move(labels) };
    }

    /**
     * @brief Move just the feature-major matrix out. The labels stay behind, so
     *        moveLabels() can still retrieve them afterwards.
     * @throws std::logic_error if the layout is SampleMajor.
     */
    std::vector<std::vector<float>> moveFeatures()
    {
        requireFeatureMajor();
        auto features = std::move(data_);
        data_.clear();
        numFeatures_ = 0;
        return features;
    }

    /** @brief Move just the labels out, leaving the feature matrix untouched. */
    std::vector<int> moveLabels() noexcept
    {
        auto labels = std::move(labels_);
        labels_.clear();
        return labels;
    }

    size_t getNumFeatures() const noexcept { return numFeatures_; }
    size_t getNumSamples() const noexcept { return numSamples_; }
    DataLayout getLayout() const noexcept { return layout_; }
    bool empty() const noexcept { return numFeatures_ == 0 || numSamples_ == 0; }

    void reset() noexcept {
        data_.clear();
        flatData_.clear();
        labels_.clear();
        numFeatures_ = 0;
        numSamples_ = 0;
        layout_ = DataLayout::FeatureMajor;
    }

private:
    void requireFeatureMajor() const
    {
        if (layout_ == DataLayout::SampleMajor) {
            throw std::logic_error(
                "The feature-major matrix is not populated under DataLayout::SampleMajor; "
                "use getSample()/ArffFiles::getData() instead");
        }
    }

    DataLayout layout_ = DataLayout::FeatureMajor;
    size_t numFeatures_ = 0;
    size_t numSamples_ = 0;
    std::vector<std::vector<float>> data_;  // feature-major storage
    std::vector<float> flatData_;           // sample-major storage
    std::vector<int> labels_;
};

} // namespace ArffFiles

#endif // ARFFFILES_DATA_HPP
