#pragma once

#include <array>
#include <functional>
#include <optional>
#include <vector>

#include <QString>

#include "BridgeCalculator.h"

class SectionOptimizer
{
public:
    static constexpr int kFeatureCount = 9;
    static constexpr int kOutputCount = 2;

    using LogCallback = std::function<void(const QString &)>;

    SectionOptimizer();

    void setLogCallback(LogCallback callback);
    void invalidateModel();
    bool isModelReady() const;
    bool ensureModelReady();
    bool predictSection(const BridgeCalculator &calculator,
                        double &outWidthMm,
                        double &outHeightMm);

    void setMaterialSettings(const BridgeCalculator::MaterialSettings &settings);

private:
    struct Sample {
        std::array<double, kFeatureCount> features{}; // span, veh, wheel, crowd, g_dead, g_live, g_crowd, fc, fy
        std::array<double, kOutputCount> targets{};   // width_mm, height_mm
        double totalCost{0.0};
    };

    struct Model {
        std::array<double, kFeatureCount> featureMean{};
        std::array<double, kFeatureCount> featureInvStd{};
        std::array<double, kOutputCount> targetMin{};
        std::array<double, kOutputCount> targetRange{};
        std::array<std::array<double, kFeatureCount>, kOutputCount> weights{};
        std::array<double, kOutputCount> bias{};
        bool trained{false};
    };

    void log(const QString &message) const;
    QString datasetFilePath() const;
    QString modelFilePath() const;
    bool loadDataset(std::vector<Sample> &samples) const;
    bool saveDataset(const std::vector<Sample> &samples) const;
    bool ensureDataset(std::vector<Sample> &samples);
    bool generateDataset(std::vector<Sample> &samples);
    Sample buildSample(const BridgeCalculator &calc) const;
    std::array<double, kFeatureCount> extractFeatures(const BridgeCalculator &calculator) const;
    double featureDistance(const std::array<double, kFeatureCount> &lhs, const std::array<double, kFeatureCount> &rhs) const;
    bool evaluateCandidate(const BridgeCalculator &baseCalc, double width, double height,
                           double &outCost) const;
    bool pickFromNeighbors(const BridgeCalculator &calculator,
                           const std::vector<Sample> &samples,
                           double &outWidth,
                           double &outHeight) const;

    bool loadModel(Model &model) const;
    bool saveModel(const Model &model) const;
    bool trainModel(Model &model, const std::vector<Sample> &samples);
    std::array<double, kFeatureCount> normalizeFeatures(const std::array<double, kFeatureCount> &features,
                                                        const Model &model) const;
    std::array<double, kOutputCount> denormalizeTargets(const std::array<double, kOutputCount> &values,
                                                       const Model &model) const;
    bool runModelPrediction(const BridgeCalculator &calculator,
                            double &outWidth,
                            double &outHeight) const;
    void storeValidatedResult(const BridgeCalculator &calculator, double width, double height);

    LogCallback m_logger;
    std::vector<Sample> m_samples;
    Model m_model{};
    bool m_modelReady{false};
    BridgeCalculator::MaterialSettings m_material{};
};
