#include "SectionOptimizer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <random>

#include <QDir>
#include <QFile>
#include <QObject>
#include <QTextStream>

namespace
{
constexpr int kTargetDatasetSize = 240;
constexpr int kMaxAttempts = 6000;
constexpr double kMinWidthMm = 180.0;
constexpr double kMaxWidthMm = 600.0;
constexpr double kMinHeightMm = 400.0;
constexpr double kMaxHeightMm = 1600.0;
constexpr double kDistanceFloor = 1e-9;
constexpr double kWeightEpsilon = 1e-6;
constexpr double kRegularization = 1e-3;
constexpr double kMinVariance = 1e-6;
constexpr double kMinRange = 1.0;

constexpr std::array<double, SectionOptimizer::kFeatureCount> kFeatureScales{
    40.0,
    1200.0,
    2.0,
    12.0,
    0.4,
    0.4,
    0.4,
    30.0,
    120.0};

constexpr std::array<double, 18> kWidthCandidates{
    200.0, 220.0, 240.0, 260.0, 280.0, 300.0,
    320.0, 340.0, 360.0, 380.0, 400.0, 420.0,
    440.0, 460.0, 480.0, 500.0, 520.0, 540.0};
constexpr std::array<double, 17> kHeightCandidates{
    450.0, 500.0, 550.0, 600.0, 650.0, 700.0,
    750.0, 800.0, 850.0, 900.0, 950.0, 1000.0,
    1100.0, 1200.0, 1300.0, 1400.0, 1500.0};
constexpr std::array<double, 5> kWidthOffsets{-40.0, -20.0, 0.0, 20.0, 40.0};
constexpr std::array<double, 6> kHeightOffsets{-120.0, -60.0, 0.0, 60.0, 120.0, 180.0};

constexpr int kDesignDim = SectionOptimizer::kFeatureCount + 1;
constexpr double kLinearSolveEps = 1e-10;

bool solveLinearSystem(std::array<std::array<double, kDesignDim>, kDesignDim> matrix,
                       std::array<double, kDesignDim> rhs,
                       std::array<double, kDesignDim> &solution)
{
    for (int pivot = 0; pivot < kDesignDim; ++pivot) {
        int bestRow = pivot;
        double bestValue = std::abs(matrix[bestRow][pivot]);
        for (int row = pivot + 1; row < kDesignDim; ++row) {
            const double value = std::abs(matrix[row][pivot]);
            if (value > bestValue) {
                bestValue = value;
                bestRow = row;
            }
        }
        if (bestValue < kLinearSolveEps) {
            return false;
        }
        if (bestRow != pivot) {
            std::swap(matrix[pivot], matrix[bestRow]);
            std::swap(rhs[pivot], rhs[bestRow]);
        }

        const double pivotValue = matrix[pivot][pivot];
        const double invPivot = 1.0 / pivotValue;
        for (int col = pivot; col < kDesignDim; ++col) {
            matrix[pivot][col] *= invPivot;
        }
        rhs[pivot] *= invPivot;

        for (int row = 0; row < kDesignDim; ++row) {
            if (row == pivot) {
                continue;
            }
            const double factor = matrix[row][pivot];
            if (std::abs(factor) < kLinearSolveEps) {
                continue;
            }
            for (int col = pivot; col < kDesignDim; ++col) {
                matrix[row][col] -= factor * matrix[pivot][col];
            }
            rhs[row] -= factor * rhs[pivot];
        }
    }

    solution = rhs;
    return true;
}
} // namespace

SectionOptimizer::SectionOptimizer() = default;

void SectionOptimizer::setLogCallback(LogCallback callback)
{
    m_logger = std::move(callback);
}

void SectionOptimizer::invalidateModel()
{
    m_modelReady = false;
    m_samples.clear();
    m_model = Model{};
}

bool SectionOptimizer::isModelReady() const
{
    return m_modelReady;
}

bool SectionOptimizer::ensureModelReady()
{
    if (m_modelReady) {
        return true;
    }

    std::vector<Sample> samples;
    if (!ensureDataset(samples)) {
        return false;
    }

    Model model;
    if (!loadModel(model) || !model.trained) {
        if (!trainModel(model, samples)) {
            log(QObject::tr("截面优化模型训练失败"));
            return false;
        }
        if (!saveModel(model)) {
            log(QObject::tr("警告：模型保存失败，下次将重新训练"));
        }
    }

    m_samples = std::move(samples);
    m_model = model;
    m_modelReady = true;
    log(QObject::tr("截面优化模型已准备，共 %1 条样本").arg(m_samples.size()));
    return true;
}

bool SectionOptimizer::predictSection(const BridgeCalculator &calculator,
                                      double &outWidthMm,
                                      double &outHeightMm)
{
    if (!ensureModelReady()) {
        return false;
    }

    double predictedWidth = 0.0;
    double predictedHeight = 0.0;

    if (runModelPrediction(calculator, predictedWidth, predictedHeight)) {
        outWidthMm = predictedWidth;
        outHeightMm = predictedHeight;
        storeValidatedResult(calculator, outWidthMm, outHeightMm);
        return true;
    }

    if (pickFromNeighbors(calculator, m_samples, predictedWidth, predictedHeight)) {
        outWidthMm = predictedWidth;
        outHeightMm = predictedHeight;
        storeValidatedResult(calculator, outWidthMm, outHeightMm);
        return true;
    }

    log(QObject::tr("未能通过模型或样本库找到合适的截面"));
    return false;
}

void SectionOptimizer::setMaterialSettings(const BridgeCalculator::MaterialSettings &settings)
{
    m_material = settings;
}

void SectionOptimizer::log(const QString &message) const
{
    if (m_logger) {
        m_logger(message);
    }
}

QString SectionOptimizer::datasetFilePath() const
{
    QDir currentDir = QDir::current();
    return currentDir.filePath(QStringLiteral("section_optimizer_dataset.csv"));
}

QString SectionOptimizer::modelFilePath() const
{
    QDir currentDir = QDir::current();
    return currentDir.filePath(QStringLiteral("section_optimizer_model.dat"));
}

bool SectionOptimizer::loadDataset(std::vector<Sample> &samples) const
{
    QFile file(datasetFilePath());
    if (!file.exists()) {
        return false;
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream stream(&file);
    samples.clear();

    while (!stream.atEnd()) {
        const QString line = stream.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#')) {
            continue;
        }
        const QStringList fields = line.split(',', Qt::KeepEmptyParts);
        if (fields.size() < 12) {
            continue;
        }

        Sample sample;
        bool ok = true;
        for (int i = 0; i < kFeatureCount; ++i) {
            sample.features[i] = fields.at(i).toDouble(&ok);
            if (!ok) {
                break;
            }
        }
        if (!ok) {
            continue;
        }

        sample.targets[0] = fields.at(9).toDouble(&ok);
        if (!ok) {
            continue;
        }
        sample.targets[1] = fields.at(10).toDouble(&ok);
        if (!ok) {
            continue;
        }
        sample.totalCost = fields.at(11).toDouble(&ok);
        if (!ok) {
            continue;
        }
        if (sample.targets[0] <= 0.0 || sample.targets[1] <= 0.0) {
            continue;
        }

        samples.push_back(sample);
    }

    return !samples.empty();
}

bool SectionOptimizer::saveDataset(const std::vector<Sample> &samples) const
{
    QFile file(datasetFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        return false;
    }

    QTextStream stream(&file);
    stream.setRealNumberNotation(QTextStream::FixedNotation);
    stream.setRealNumberPrecision(6);

    stream << "# span_m,vehicle_kN,wheel_m,crowd_kNpm,gamma_dead,gamma_live,gamma_crowd,fc_MPa,fy_MPa,width_mm,height_mm,total_cost\n";

    for (const Sample &sample : samples) {
        for (int i = 0; i < kFeatureCount; ++i) {
            stream << sample.features[i] << ',';
        }
        stream << sample.targets[0] << ','
               << sample.targets[1] << ','
               << sample.totalCost << '\n';
    }

    return stream.status() == QTextStream::Ok;
}

bool SectionOptimizer::ensureDataset(std::vector<Sample> &samples)
{
    if (loadDataset(samples)) {
        return true;
    }

    log(QObject::tr("未找到截面优化数据集，开始离线生成样本"));
    if (!generateDataset(samples)) {
        log(QObject::tr("截面优化数据集生成失败"));
        return false;
    }

    if (!saveDataset(samples)) {
        log(QObject::tr("警告：数据集生成完成但保存失败"));
    }

    return !samples.empty();
}

bool SectionOptimizer::generateDataset(std::vector<Sample> &samples)
{
    samples.clear();
    samples.reserve(kTargetDatasetSize);

    std::mt19937 rng(0x53454354);
    std::uniform_real_distribution<double> spanDist(12.0, 48.0);
    std::uniform_real_distribution<double> vehDist(500.0, 1600.0);
    std::uniform_real_distribution<double> wheelDist(1.6, 3.0);
    std::uniform_real_distribution<double> crowdDist(0.0, 12.0);
    std::uniform_real_distribution<double> gammaDeadDist(1.05, 1.3);
    std::uniform_real_distribution<double> gammaLiveDist(1.3, 1.55);
    std::uniform_real_distribution<double> gammaCrowdDist(1.2, 1.55);
    std::uniform_real_distribution<double> fcDist(32.4, 60.0);
    std::uniform_real_distribution<double> fyDist(360.0, 460.0);

    int attempts = 0;
    while (samples.size() < kTargetDatasetSize && attempts < kMaxAttempts) {
        ++attempts;

        BridgeCalculator calc;
        const double span = spanDist(rng);
        const double vehLoad = vehDist(rng);
        const double wheel = wheelDist(rng);
        const double crowd = crowdDist(rng);
        const double gammaDead = gammaDeadDist(rng);
        const double gammaLive = gammaLiveDist(rng);
        const double gammaCrowd = gammaCrowdDist(rng);

        BridgeCalculator::MaterialSettings material = m_material;
        if (material.fc <= 0.0) {
            material.fc = fcDist(rng);
        } else {
            material.fc = std::clamp(material.fc, 30.0, 60.0);
        }
        if (material.fy <= 0.0) {
            material.fy = fyDist(rng);
        } else {
            material.fy = std::clamp(material.fy, 335.0, 500.0);
        }
        if (material.ft <= 0.0) {
            material.ft = 0.395 * std::sqrt(material.fc);
        }

        calc.setMaterialSettings(material);
        calc.setInputs(span, vehLoad, wheel);
        calc.setCrowdLoad(crowd);
        calc.setExtraPointLoads({});
        calc.setLoadFactors(gammaDead, gammaLive, gammaCrowd);
        calc.setRebarDiameter(18.0);
        calc.setConcreteCover(30.0);
        calc.setManualSection(0.0, 0.0);

        double bestCost = std::numeric_limits<double>::max();
        double bestWidth = 0.0;
        double bestHeight = 0.0;

        for (double width : kWidthCandidates) {
            for (double height : kHeightCandidates) {
                double cost = 0.0;
                if (!evaluateCandidate(calc, width, height, cost)) {
                    continue;
                }
                if (cost < bestCost) {
                    bestCost = cost;
                    bestWidth = width;
                    bestHeight = height;
                }
            }
        }

        if (bestCost == std::numeric_limits<double>::max()) {
            continue;
        }

        BridgeCalculator finalCalc = calc;
        finalCalc.setManualSection(bestWidth, bestHeight);
        if (!finalCalc.runCalculation()) {
            continue;
        }
        if (!finalCalc.isMomentSatisfied() || !finalCalc.isShearSatisfied() || finalCalc.requiresSectionGrowth()) {
            continue;
        }

        Sample sample = buildSample(finalCalc);
        sample.totalCost = bestCost;
        samples.push_back(sample);

        if ((samples.size() % 40) == 0) {
            log(QObject::tr("已生成 %1 条截面样本").arg(samples.size()));
        }
    }

    if (samples.size() < kTargetDatasetSize / 2) {
        samples.clear();
        return false;
    }

    return true;
}

SectionOptimizer::Sample SectionOptimizer::buildSample(const BridgeCalculator &calc) const
{
    Sample sample;
    sample.features = extractFeatures(calc);
    sample.targets[0] = calc.getBeamWidth();
    sample.targets[1] = calc.getBeamHeight();
    sample.totalCost = calc.getTotalCost();
    return sample;
}

std::array<double, SectionOptimizer::kFeatureCount> SectionOptimizer::extractFeatures(const BridgeCalculator &calculator) const
{
    const auto material = calculator.getMaterialSettings();
    return {
        calculator.getSpan(),
        calculator.getVehicleLoad(),
        calculator.getWheelDistance(),
        calculator.getCrowdLoad(),
        calculator.getDeadFactor(),
        calculator.getLiveFactor(),
        calculator.getCrowdFactor(),
        material.fc,
        material.fy};
}

double SectionOptimizer::featureDistance(const std::array<double, kFeatureCount> &lhs,
                                         const std::array<double, kFeatureCount> &rhs) const
{
    double accum = 0.0;
    for (std::size_t i = 0; i < lhs.size(); ++i) {
        const double scale = std::max(kFeatureScales[i], kDistanceFloor);
        const double delta = (lhs[i] - rhs[i]) / scale;
        accum += delta * delta;
    }
    return std::sqrt(accum);
}

bool SectionOptimizer::evaluateCandidate(const BridgeCalculator &baseCalc,
                                         double width,
                                         double height,
                                         double &outCost) const
{
    if (width < kMinWidthMm || width > kMaxWidthMm ||
        height < kMinHeightMm || height > kMaxHeightMm) {
        return false;
    }

    BridgeCalculator calc = baseCalc;
    calc.setManualSection(width, height);
    if (!calc.runCalculation()) {
        return false;
    }
    if (!calc.isMomentSatisfied() || !calc.isShearSatisfied() || calc.requiresSectionGrowth()) {
        return false;
    }

    outCost = calc.getTotalCost();
    return outCost > 0.0;
}

bool SectionOptimizer::pickFromNeighbors(const BridgeCalculator &calculator,
                                         const std::vector<Sample> &samples,
                                         double &outWidth,
                                         double &outHeight) const
{
    if (samples.empty()) {
        return false;
    }

    const auto targetFeatures = extractFeatures(calculator);

    struct Neighbor {
        double width{0.0};
        double height{0.0};
        double cost{0.0};
        double distance{0.0};
    };

    std::vector<Neighbor> neighbors;
    neighbors.reserve(samples.size());
    for (const Sample &sample : samples) {
        Neighbor neighbor;
        neighbor.width = sample.targets[0];
        neighbor.height = sample.targets[1];
        neighbor.cost = sample.totalCost;
        neighbor.distance = featureDistance(targetFeatures, sample.features);
        neighbors.push_back(neighbor);
    }

    std::sort(neighbors.begin(), neighbors.end(), [](const Neighbor &a, const Neighbor &b) {
        return a.distance < b.distance;
    });

    const int initialCount = std::min<int>(static_cast<int>(neighbors.size()), 16);
    double bestCost = std::numeric_limits<double>::max();
    double bestWidth = 0.0;
    double bestHeight = 0.0;
    bool found = false;

    for (int i = 0; i < initialCount; ++i) {
        double candidateCost = 0.0;
        if (evaluateCandidate(calculator, neighbors[i].width, neighbors[i].height, candidateCost)) {
            if (candidateCost < bestCost) {
                bestCost = candidateCost;
                bestWidth = neighbors[i].width;
                bestHeight = neighbors[i].height;
                found = true;
            }
        }
    }

    if (!found) {
        const int refineCount = std::min(initialCount, 6);
        for (int i = 0; i < refineCount; ++i) {
            const Neighbor &seed = neighbors[i];
            for (double wOffset : kWidthOffsets) {
                const double width = std::clamp(seed.width + wOffset, kMinWidthMm, kMaxWidthMm);
                for (double hOffset : kHeightOffsets) {
                    const double height = std::clamp(seed.height + hOffset, kMinHeightMm, kMaxHeightMm);
                    double candidateCost = 0.0;
                    if (evaluateCandidate(calculator, width, height, candidateCost)) {
                        if (candidateCost < bestCost) {
                            bestCost = candidateCost;
                            bestWidth = width;
                            bestHeight = height;
                            found = true;
                        }
                    }
                }
            }
        }
    }

    if (!found) {
        double weightSum = 0.0;
        double widthSum = 0.0;
        double heightSum = 0.0;
        const int fallbackCount = std::min(initialCount, 10);
        for (int i = 0; i < fallbackCount; ++i) {
            const double weight = 1.0 / (neighbors[i].distance + kWeightEpsilon);
            widthSum += neighbors[i].width * weight;
            heightSum += neighbors[i].height * weight;
            weightSum += weight;
        }
        if (weightSum > 0.0) {
            const double width = std::clamp(widthSum / weightSum, kMinWidthMm, kMaxWidthMm);
            const double height = std::clamp(heightSum / weightSum, kMinHeightMm, kMaxHeightMm);
            double candidateCost = 0.0;
            if (evaluateCandidate(calculator, width, height, candidateCost)) {
                bestWidth = width;
                bestHeight = height;
                bestCost = candidateCost;
                found = true;
            }
        }
    }

    if (!found) {
        return false;
    }

    outWidth = bestWidth;
    outHeight = bestHeight;
    return true;
}

bool SectionOptimizer::loadModel(Model &model) const
{
    QFile file(modelFilePath());
    if (!file.exists()) {
        return false;
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }

    QTextStream stream(&file);
    QString header;
    stream >> header;
    if (header != QStringLiteral("SectionOptimizerModelV1")) {
        return false;
    }

    int trainedFlag = 0;
    stream >> trainedFlag;
    if (!trainedFlag) {
        return false;
    }

    for (int i = 0; i < kFeatureCount; ++i) {
        stream >> model.featureMean[i];
    }
    for (int i = 0; i < kFeatureCount; ++i) {
        stream >> model.featureInvStd[i];
    }
    for (int i = 0; i < kOutputCount; ++i) {
        stream >> model.targetMin[i];
    }
    for (int i = 0; i < kOutputCount; ++i) {
        stream >> model.targetRange[i];
    }
    for (int o = 0; o < kOutputCount; ++o) {
        for (int f = 0; f < kFeatureCount; ++f) {
            stream >> model.weights[o][f];
        }
    }
    for (int o = 0; o < kOutputCount; ++o) {
        stream >> model.bias[o];
    }

    if (stream.status() != QTextStream::Ok) {
        return false;
    }

    model.trained = true;
    return true;
}

bool SectionOptimizer::saveModel(const Model &model) const
{
    QFile file(modelFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        return false;
    }

    QTextStream stream(&file);
    stream.setRealNumberNotation(QTextStream::FixedNotation);
    stream.setRealNumberPrecision(10);

    stream << QStringLiteral("SectionOptimizerModelV1") << '\n';
    stream << (model.trained ? 1 : 0) << '\n';

    for (double value : model.featureMean) {
        stream << value << ' ';
    }
    stream << '\n';
    for (double value : model.featureInvStd) {
        stream << value << ' ';
    }
    stream << '\n';
    for (double value : model.targetMin) {
        stream << value << ' ';
    }
    stream << '\n';
    for (double value : model.targetRange) {
        stream << value << ' ';
    }
    stream << '\n';
    for (int o = 0; o < kOutputCount; ++o) {
        for (int f = 0; f < kFeatureCount; ++f) {
            stream << model.weights[o][f] << ' ';
        }
        stream << '\n';
    }
    for (double value : model.bias) {
        stream << value << ' ';
    }
    stream << '\n';

    return stream.status() == QTextStream::Ok;
}

bool SectionOptimizer::trainModel(Model &model, const std::vector<Sample> &samples)
{
    if (samples.size() < static_cast<std::size_t>(kFeatureCount + 2)) {
        return false;
    }

    const double invCount = 1.0 / static_cast<double>(samples.size());

    std::array<double, kFeatureCount> sum{};
    std::array<double, kFeatureCount> sumSq{};
    for (const Sample &sample : samples) {
        for (int i = 0; i < kFeatureCount; ++i) {
            sum[i] += sample.features[i];
            sumSq[i] += sample.features[i] * sample.features[i];
        }
    }

    for (int i = 0; i < kFeatureCount; ++i) {
        const double mean = sum[i] * invCount;
        double variance = sumSq[i] * invCount - mean * mean;
        if (variance < kMinVariance) {
            variance = kMinVariance;
        }
        const double stddev = std::sqrt(variance);
        model.featureMean[i] = mean;
        model.featureInvStd[i] = stddev > 0.0 ? 1.0 / stddev : 1.0;
    }

    for (int o = 0; o < kOutputCount; ++o) {
        double minValue = std::numeric_limits<double>::max();
        double maxValue = std::numeric_limits<double>::lowest();
        for (const Sample &sample : samples) {
            minValue = std::min(minValue, sample.targets[o]);
            maxValue = std::max(maxValue, sample.targets[o]);
        }
        model.targetMin[o] = minValue;
        model.targetRange[o] = std::max(maxValue - minValue, kMinRange);
    }

    std::array<std::array<double, kDesignDim>, kDesignDim> xtx{};
    std::array<std::array<double, kDesignDim>, kOutputCount> xty{};

    for (const Sample &sample : samples) {
        const auto normalized = normalizeFeatures(sample.features, model);

        std::array<double, kDesignDim> row{};
        row[0] = 1.0;
        for (int f = 0; f < kFeatureCount; ++f) {
            row[f + 1] = normalized[f];
        }

        for (int i = 0; i < kDesignDim; ++i) {
            for (int j = 0; j < kDesignDim; ++j) {
                xtx[i][j] += row[i] * row[j];
            }
        }

        for (int o = 0; o < kOutputCount; ++o) {
            const double target = (sample.targets[o] - model.targetMin[o]) / model.targetRange[o];
            for (int i = 0; i < kDesignDim; ++i) {
                xty[o][i] += row[i] * target;
            }
        }
    }

    for (int i = 0; i < kDesignDim; ++i) {
        xtx[i][i] += kRegularization;
    }

    for (int o = 0; o < kOutputCount; ++o) {
        auto matrix = xtx;
        std::array<double, kDesignDim> rhs{};
        for (int i = 0; i < kDesignDim; ++i) {
            rhs[i] = xty[o][i];
        }

        std::array<double, kDesignDim> solution{};
        if (!solveLinearSystem(matrix, rhs, solution)) {
            return false;
        }

        model.bias[o] = solution[0];
        for (int f = 0; f < kFeatureCount; ++f) {
            model.weights[o][f] = solution[f + 1];
        }
    }

    model.trained = true;
    return true;
}

std::array<double, SectionOptimizer::kFeatureCount> SectionOptimizer::normalizeFeatures(
    const std::array<double, kFeatureCount> &features,
    const Model &model) const
{
    std::array<double, kFeatureCount> result{};
    for (int i = 0; i < kFeatureCount; ++i) {
        const double centered = features[i] - model.featureMean[i];
        result[i] = centered * model.featureInvStd[i];
    }
    return result;
}

std::array<double, SectionOptimizer::kOutputCount> SectionOptimizer::denormalizeTargets(
    const std::array<double, kOutputCount> &values,
    const Model &model) const
{
    std::array<double, kOutputCount> result{};
    for (int i = 0; i < kOutputCount; ++i) {
        result[i] = model.targetMin[i] + values[i] * model.targetRange[i];
    }
    return result;
}

bool SectionOptimizer::runModelPrediction(const BridgeCalculator &calculator,
                                          double &outWidth,
                                          double &outHeight) const
{
    if (!m_model.trained) {
        return false;
    }

    const auto features = extractFeatures(calculator);
    const auto normalized = normalizeFeatures(features, m_model);

    std::array<double, kOutputCount> normOutputs{};
    for (int o = 0; o < kOutputCount; ++o) {
        double sum = m_model.bias[o];
        for (int f = 0; f < kFeatureCount; ++f) {
            sum += m_model.weights[o][f] * normalized[f];
        }
        normOutputs[o] = std::clamp(sum, 0.0, 1.0);
    }

    const auto predicted = denormalizeTargets(normOutputs, m_model);

    double width = std::clamp(predicted[0], kMinWidthMm, kMaxWidthMm);
    double height = std::clamp(predicted[1], kMinHeightMm, kMaxHeightMm);
    double cost = 0.0;
    if (!evaluateCandidate(calculator, width, height, cost)) {
        return false;
    }

    outWidth = width;
    outHeight = height;
    return true;
}

void SectionOptimizer::storeValidatedResult(const BridgeCalculator &calculator,
                                            double width,
                                            double height)
{
    BridgeCalculator updated = calculator;
    updated.setManualSection(width, height);
    if (!updated.runCalculation()) {
        return;
    }
    if (!updated.isMomentSatisfied() || !updated.isShearSatisfied() || updated.requiresSectionGrowth()) {
        return;
    }

    Sample sample = buildSample(updated);
    if (sample.targets[0] <= 0.0 || sample.targets[1] <= 0.0) {
        return;
    }

    m_samples.push_back(sample);
    if (m_samples.size() > 800) {
        const std::size_t removeCount = m_samples.size() - 800;
        m_samples.erase(m_samples.begin(), m_samples.begin() + static_cast<std::ptrdiff_t>(removeCount));
    }

    saveDataset(m_samples);
}