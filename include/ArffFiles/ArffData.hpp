#ifndef ARFFFILES_DATA_HPP
#define ARFFFILES_DATA_HPP

#include <vector>
#include <cassert>
#include <stdexcept>
#include <type_traits>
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
     *
     * Two ways to fill it:
     *  - initialize(numFeatures, numSamples, layout) when the sample count is known
     *    up front, then set()/setLabel() by index;
     *  - initialize(numFeatures, layout) followed by appendSample() when reading a
     *    file row by row, where the sample count is only known at the end.
     *
     * @tparam T Scalar type of the feature matrix. Instantiated for float and
     *         double by the ArffData / ArffDataD aliases.
     */
    template <typename T>
    class BasicArffData {
        static_assert(std::is_floating_point<T>::value,
            "BasicArffData requires a floating-point scalar type");

    public:
        using value_type = T;

        BasicArffData() = default;
        ~BasicArffData() = default;
        BasicArffData(BasicArffData&&) noexcept = default;
        BasicArffData& operator=(BasicArffData&&) noexcept = default;
        BasicArffData(const BasicArffData&) = delete;
        BasicArffData& operator=(const BasicArffData&) = delete;

        /**
         * @brief Allocate storage for @p numFeatures x @p numSamples plus labels.
         */
        void initialize(size_t numFeatures, size_t numSamples, DataLayout layout = DataLayout::FeatureMajor)
        {
            initialize(numFeatures, layout);
            numSamples_ = numSamples;
            if (layout == DataLayout::FeatureMajor) {
                data_.assign(numFeatures, std::vector<T>(numSamples));
            } else {
                flatData_.assign(numSamples * numFeatures, T{});
            }
            labels_.assign(numSamples, 0);
        }

        /**
         * @brief Prepare for row-by-row filling through appendSample().
         *
         * The number of samples starts at zero and grows with each appended row.
         */
        void initialize(size_t numFeatures, DataLayout layout = DataLayout::FeatureMajor)
        {
            layout_ = layout;
            numFeatures_ = numFeatures;
            numSamples_ = 0;
            data_.clear();
            flatData_.clear();
            labels_.clear();
            if (layout == DataLayout::FeatureMajor) {
                data_.assign(numFeatures, std::vector<T>{});
            }
        }

        /**
         * @brief Append one sample: @p values must hold getNumFeatures() entries.
         *
         * Growth is amortized, so a file can be streamed into the matrix without
         * knowing its row count beforehand and without buffering the raw text.
         */
        void appendSample(const std::vector<T>& values, int label)
        {
            assert(values.size() == numFeatures_);
            if (layout_ == DataLayout::FeatureMajor) {
                for (size_t f = 0; f < numFeatures_; ++f) {
                    data_[f].push_back(values[f]);
                }
            } else {
                flatData_.insert(flatData_.end(), values.begin(), values.end());
            }
            labels_.push_back(label);
            ++numSamples_;
        }

        /** @brief Hint the expected sample count so appendSample() reallocates less. */
        void reserveSamples(size_t numSamples)
        {
            if (layout_ == DataLayout::FeatureMajor) {
                for (auto& feature : data_) {
                    feature.reserve(numSamples);
                }
            } else {
                flatData_.reserve(numSamples * numFeatures_);
            }
            labels_.reserve(numSamples);
        }

        void set(size_t featureIdx, size_t sampleIdx, T value)
        {
            assert(featureIdx < numFeatures_);
            assert(sampleIdx < numSamples_);
            if (layout_ == DataLayout::FeatureMajor) {
                data_[featureIdx][sampleIdx] = value;
            } else {
                flatData_[sampleIdx * numFeatures_ + featureIdx] = value;
            }
        }

        T get(size_t featureIdx, size_t sampleIdx) const
        {
            assert(featureIdx < numFeatures_);
            assert(sampleIdx < numSamples_);
            if (layout_ == DataLayout::FeatureMajor) {
                return data_[featureIdx][sampleIdx];
            }
            return flatData_[sampleIdx * numFeatures_ + featureIdx];
        }

        void setLabel(size_t sampleIdx, int label)
        {
            assert(sampleIdx < numSamples_);
            labels_[sampleIdx] = label;
        }

        int getLabel(size_t sampleIdx) const
        {
            assert(sampleIdx < numSamples_);
            return labels_[sampleIdx];
        }

        /**
         * @brief Feature-major view of the data.
         * @throws std::logic_error if the layout is SampleMajor, where this matrix
         *         is never populated. Use getSample() or ArffFiles::getData().
         */
        std::vector<std::vector<T>>& getFeatures()
        {
            requireFeatureMajor();
            return data_;
        }
        const std::vector<std::vector<T>>& getFeatures() const
        {
            requireFeatureMajor();
            return data_;
        }

        /**
         * @brief Build a single sample as a feature vector, regardless of layout.
         */
        std::vector<T> getSample(size_t sampleIdx) const
        {
            assert(sampleIdx < numSamples_);
            std::vector<T> sample(numFeatures_);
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
        std::pair<std::vector<std::vector<T>>, std::vector<int>> moveData()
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
        std::vector<std::vector<T>> moveFeatures()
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

        void reset() noexcept
        {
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
        std::vector<std::vector<T>> data_;  // feature-major storage
        std::vector<T> flatData_;           // sample-major storage
        std::vector<int> labels_;
    };

    /** @brief Single-precision storage (the default). */
    using ArffData = BasicArffData<float>;
    /** @brief Double-precision storage. */
    using ArffDataD = BasicArffData<double>;

} // namespace ArffFiles

#endif // ARFFFILES_DATA_HPP
