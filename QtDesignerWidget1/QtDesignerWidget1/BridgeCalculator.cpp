#include "BridgeCalculator.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace {
constexpr double CONCRETE_PRICE_PER_CUBIC_METER = 600.0;
constexpr double STEEL_PRICE_BASE_PER_TON = 3500.0;
constexpr double STEEL_PRICE_INCREMENT_PER_MM = 0.025;
constexpr double BASE_REBAR_DIAMETER = 14.0;
constexpr double LABOR_COST_PER_BAR = 500.0;
constexpr double STEEL_DENSITY = 7850.0;
constexpr double XI_LIMIT = 0.518;
constexpr double PI = 3.14159265358979323846;

struct PointLoadResponse {
    double moment_kNm{0.0};
    double shear_kN{0.0};
};

static PointLoadResponse evaluatePointLoads(double span,
                                            double x,
                                            const std::vector<std::pair<double, double>> &loads)
{
    PointLoadResponse response;
    if (span <= 0.0 || loads.empty()) {
        return response;
    }

    double reactionLeft = 0.0;
    for (const auto &load : loads) {
        if (load.first <= 0.0) {
            continue;
        }
        const double position = std::clamp(load.second, 0.0, span);
        reactionLeft += load.first * (span - position) / span;
    }

    if (reactionLeft == 0.0) {
        return response;
    }

    response.moment_kNm = reactionLeft * x;
    response.shear_kN = reactionLeft;

    for (const auto &load : loads) {
        if (load.first <= 0.0) {
            continue;
        }
        const double position = std::clamp(load.second, 0.0, span);
        if (x >= position) {
            response.moment_kNm -= load.first * (x - position);
            response.shear_kN -= load.first;
        }
    }

    return response;
}
}

BridgeCalculator::BridgeCalculator()
{
    resetRebarLayout();
}

void BridgeCalculator::setInputs(double spanMeters, double vehicleLoadkN, double wheelDistanceMeters)
{
    m_span = spanMeters;
    m_vehicleLoad = vehicleLoadkN;
    m_wheelDistance = wheelDistanceMeters;
}

void BridgeCalculator::setCrowdLoad(double crowdLoadkNPerMeter)
{
    m_crowdLoad = std::max(0.0, crowdLoadkNPerMeter);
}

void BridgeCalculator::setExtraPointLoads(const std::vector<std::pair<double, double>> &loads)
{
    m_extraPointLoads.clear();
    m_extraPointLoads.reserve(loads.size());
    for (const auto &load : loads) {
        if (load.first <= 0.0) continue;
        double position = std::max(0.0, load.second);
        m_extraPointLoads.emplace_back(load.first, position);
    }
}

void BridgeCalculator::setLoadFactors(double deadFactor, double liveFactor, double crowdFactor)
{
    auto sanitize = [](double value, double fallback) {
        return value > 0.0 ? value : fallback;
    };

    m_deadFactor = sanitize(deadFactor, 1.2);
    m_liveFactor = sanitize(liveFactor, 1.4);
    m_crowdFactor = sanitize(crowdFactor, m_liveFactor);
}

void BridgeCalculator::setMaterialSettings(const MaterialSettings &settings)
{
    auto positiveOr = [](double value, double fallback) {
        return value > 0.0 ? value : fallback;
    };

    MaterialSettings sanitized = settings;
    sanitized.fc = positiveOr(sanitized.fc, 32.4);
    sanitized.ft = positiveOr(sanitized.ft, 2.65);
    sanitized.fy = positiveOr(sanitized.fy, 400.0);
    sanitized.alpha1 = positiveOr(sanitized.alpha1, 1.0);
    sanitized.concreteDensity = positiveOr(sanitized.concreteDensity, 25.0);

    m_material = sanitized;
}

BridgeCalculator::MaterialSettings BridgeCalculator::getMaterialSettings() const
{
    return m_material;
}

void BridgeCalculator::setManualSection(double b_mm, double h_mm)
{
    if(b_mm > 0.0 && h_mm > 0.0)
    {
        m_useManualSection = true;
        m_manual_b = b_mm;
        m_manual_h = h_mm;
    }
    else{
        m_useManualSection = false;
        m_manual_b = 0.0;
        m_manual_h = 0.0;
    }
}

void BridgeCalculator::setRebarDiameter(double diameterMm)
{
    if (diameterMm > 0.0) {
        m_rebarDiameter = diameterMm;
    }
    updateEffectiveHeight();
}

void BridgeCalculator::setConcreteCover(double coverMm)
{
    if (coverMm > 0.0) {
        m_concreteCover = coverMm;
    }
    updateEffectiveHeight();
}

bool BridgeCalculator::runCalculation()
{
    if (m_span <= 0.0) {
        m_momentSatisfied = false;
        m_shearSatisfied = false;
        return false;
    }

    const bool manualSection = m_useManualSection && m_manual_b > 0.0 && m_manual_h > 0.0;
    m_sectionScaleFactor = 1.0;

    constexpr int kMaxAttempts = 10;
    m_momentSatisfied = false;
    m_shearSatisfied = false;
    m_requiresSectionGrowth = false;

    for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
        resetRebarLayout();
        determineInitialSection();

        calculateMaxBendingMoment();
        m_requiresSectionGrowth = false;
        designReinforcement();
        layoutReinforcement();
        calculateCapacity();

        const double fy = m_material.fy;
        const double ft = m_material.ft;
        const double rho_min = (fy > 0.0) ? (0.45 * ft / fy) : 0.0;
        const double min_As = rho_min * m_beamWidth * m_effectiveHeight;
        if (m_steelArea < min_As) {
            m_steelArea = min_As;
            layoutReinforcement();
            calculateCapacity();
        }

        calculateShearCapacity();
        calculateCost();

        m_momentSatisfied = (m_flexuralCapacity + 1e-6) >= m_maxBendingMoment;
        m_shearSatisfied = (m_shearCapacity + 1e-6) >= m_maxFactoredShear;

        if (m_momentSatisfied && m_shearSatisfied) {
            return true;
        }

        if (manualSection) {
            return false;
        }

        m_sectionScaleFactor *= 1.1;
    }

    return false;
}

double BridgeCalculator::getCrowdLoad() const
{
    return m_crowdLoad;
}

const std::vector<std::pair<double, double>> &BridgeCalculator::getExtraPointLoads() const
{
    return m_extraPointLoads;
}

double BridgeCalculator::getDeadFactor() const
{
    return m_deadFactor;
}

double BridgeCalculator::getLiveFactor() const
{
    return m_liveFactor;
}

double BridgeCalculator::getCrowdFactor() const
{
    return m_crowdFactor;
}

void BridgeCalculator::determineInitialSection()
{
    if (m_useManualSection && m_manual_b > 0.0 && m_manual_h > 0.0) {
        m_beamWidth = m_manual_b;
        m_beamHeight = m_manual_h;
    } else {
        const double span_mm = m_span * 1000.0;
        const double bios = span_mm / 4000.0 + 10.0;
        double rawH = std::ceil(span_mm / (bios * 100.0)) * 100.0;
        double rawB = 0.5 * rawH;

        if (m_sectionScaleFactor > 1.0) {
            rawH *= m_sectionScaleFactor;
            rawB *= m_sectionScaleFactor;
        }

        const auto &heightCatalog = []() -> const std::vector<double>& {
            static const std::vector<double> values = []() {
                std::vector<double> v;
                for (double h = 200.0; h <= 800.0; h += 50.0) {
                    v.push_back(h);
                }
                for (double h = 900.0; h <= 2200.0; h += 100.0) {
                    v.push_back(h);
                }
                return v;
            }();
            return values;
        }();

        const auto &widthCatalog = []() -> const std::vector<double>& {
            static const std::vector<double> values = []() {
                std::vector<double> v{150.0, 180.0, 200.0, 220.0, 250.0};
                for (double b = 300.0; b <= 600.0; b += 50.0) {
                    v.push_back(b);
                }
                return v;
            }();
            return values;
        }();

        auto snapToCatalog = [](double value, const std::vector<double> &catalog) {
            double best = catalog.front();
            double minDiff = std::numeric_limits<double>::infinity();
            for (double candidate : catalog) {
                const double diff = std::abs(candidate - value);
                if (diff < minDiff) {
                    minDiff = diff;
                    best = candidate;
                }
            }
            return best;
        };

        double snappedH = snapToCatalog(rawH, heightCatalog);
        const double heightMin = heightCatalog.front();
        const double heightMax = heightCatalog.back();
        snappedH = std::clamp(snappedH, heightMin, heightMax);

        const double targetWidth = std::clamp(rawB, 0.35 * snappedH, 0.7 * snappedH);
        double snappedB = snapToCatalog(targetWidth, widthCatalog);
        const double widthMin = widthCatalog.front();
        const double widthMax = widthCatalog.back();
        snappedB = std::clamp(snappedB, widthMin, widthMax);

        m_beamHeight = snappedH;
        m_beamWidth = snappedB;
    }

    updateEffectiveHeight();
}

void BridgeCalculator::updateEffectiveHeight()
{
    if (m_beamHeight <= 0.0) {
        m_effectiveHeight = 0.0;
        return;
    }

    if (m_tensionCentroid > 0.0 && m_tensionCentroid < m_beamHeight) {
        m_effectiveHeight = m_beamHeight - m_tensionCentroid;
        if (m_effectiveHeight < 0.0) {
            m_effectiveHeight = 0.0;
        }
        return;
    }

    const double cover = std::clamp(m_concreteCover, 0.0, m_beamHeight);
    const double radius = std::max(0.0, m_rebarDiameter) * 0.5;
    const double effective = m_beamHeight - cover - radius;
    m_effectiveHeight = effective > 0.0 ? effective : 0.0;
}

void BridgeCalculator::resetRebarLayout()
{
    m_barCount = 0;
    m_rebarRows = 1;
    m_barsPerRow.clear();
    m_rowClearSpacing.clear();
    m_rowCentroidOffsets.clear();
    m_minHorizontalSpacing = 0.0;
    m_minVerticalSpacing = 0.0;
    m_actualMinHorizontalSpacing = 0.0;
    m_spacingSatisfied = true;
    m_tensionCentroid = 0.0;
    m_providedSteelArea = 0.0;
    updateEffectiveHeight();
}

void BridgeCalculator::layoutReinforcement()
{
    const double diameter = std::max(m_rebarDiameter, 1.0);
    const double singleArea = (PI * diameter * diameter) / 4.0;
    if (singleArea <= 0.0 || m_beamWidth <= 0.0 || m_beamHeight <= 0.0) {
        resetRebarLayout();
        return;
    }

    const double cover = std::clamp(m_concreteCover, 0.0, m_beamHeight * 0.95);
    double availableWidth = m_beamWidth - 2.0 * cover;
    if (availableWidth < diameter && cover > 0.0) {
        availableWidth = std::max(0.0, m_beamWidth - 2.0 * cover);
    }

    const bool allowSingleBar = (m_beamWidth > 0.0 && m_beamWidth < 100.0);
    int barsNeeded = (m_steelArea > 0.0) ? static_cast<int>(std::ceil(m_steelArea / singleArea)) : 0;
    if (barsNeeded <= 0) {
        resetRebarLayout();
        return;
    }
    barsNeeded = std::max(allowSingleBar ? 1 : 2, barsNeeded);

    const double minHorizontalSpacing = std::max(25.0, diameter);
    const double minVerticalSpacing = std::max(25.0, diameter);
    const double topCoverReserve = 30.0;

    m_minHorizontalSpacing = minHorizontalSpacing;
    m_minVerticalSpacing = minVerticalSpacing;

    const int maxRows = 3;
    bool foundAny = false;
        bool bestSatisfied = false;
        int bestRows = 0;
    std::vector<int> bestDistribution;
    std::vector<double> bestSpacing;
    std::vector<double> bestCenters;
    double bestMinSpacing = 0.0;

    for (int rows = 1; rows <= maxRows; ++rows) {
        std::vector<int> distribution(rows, 0);
        int remaining = barsNeeded;
        for (int r = 0; r < rows && remaining > 0; ++r) {
            const int rowsLeft = rows - r;
            const int count = std::max(1, static_cast<int>(std::ceil(static_cast<double>(remaining) / rowsLeft)));
            distribution[r] = count;
            remaining -= count;
        }
        if (remaining > 0) {
            distribution.back() += remaining;
        }

        std::vector<double> rowSpacing(rows, availableWidth);
        std::vector<double> centers(rows, 0.0);
        double minSpacingValue = std::numeric_limits<double>::infinity();
        bool horizontalOk = true;

        for (int r = 0; r < rows; ++r) {
            const int bars = distribution[r];
            if (bars <= 0) continue;

            if (bars == 1) {
                rowSpacing[r] = availableWidth;
            } else {
                const double requiredWidth = bars * diameter;
                if (availableWidth <= requiredWidth) {
                    horizontalOk = false;
                        rowSpacing[r] = 0.0;
                } else {
                    const double spacing = (availableWidth - requiredWidth) / static_cast<double>(bars - 1);
                    rowSpacing[r] = spacing;
                    if (spacing < minHorizontalSpacing - 1e-6) {
                        horizontalOk = false;
                    }
                    minSpacingValue = std::min(minSpacingValue, spacing);
                }
            }
        }

        if (minSpacingValue == std::numeric_limits<double>::infinity()) {
            minSpacingValue = availableWidth;
        }

        const double totalStack = cover + rows * diameter + (rows - 1) * minVerticalSpacing;
        const bool verticalOk = (totalStack + topCoverReserve) <= m_beamHeight;

        for (int r = 0; r < rows; ++r) {
            centers[r] = cover + diameter * 0.5 + r * (diameter + minVerticalSpacing);
        }

        const bool currentSatisfied = horizontalOk && verticalOk;

        if (!foundAny || (currentSatisfied && !bestSatisfied)) {
            foundAny = true;
            bestDistribution = distribution;
            bestSpacing = rowSpacing;
            bestCenters = centers;
            bestMinSpacing = minSpacingValue;
            bestSatisfied = currentSatisfied;
            bestRows = rows;
        }

        if (currentSatisfied) {
            m_rebarRows = rows;
            break;
        }
    }

    if (!foundAny) {
        resetRebarLayout();
        return;
    }

    if (bestRows > 0) {
        m_rebarRows = bestRows;
    }

    m_barCount = barsNeeded;
    m_barsPerRow = bestDistribution;
    m_rowClearSpacing = bestSpacing;
    m_rowCentroidOffsets = bestCenters;
    m_actualMinHorizontalSpacing = bestMinSpacing;
    m_spacingSatisfied = bestSatisfied;

    double sumArea = 0.0;
    double sumMoment = 0.0;
    for (std::size_t i = 0; i < m_barsPerRow.size(); ++i) {
        const int bars = m_barsPerRow[i];
        if (bars <= 0) continue;
        const double center = m_rowCentroidOffsets[i];
        const double area = bars * singleArea;
        sumArea += area;
        sumMoment += area * center;
    }

    m_providedSteelArea = sumArea;
    if (sumArea > 0.0) {
        m_tensionCentroid = sumMoment / sumArea;
    } else {
        m_tensionCentroid = cover + diameter * 0.5;
    }

    updateEffectiveHeight();
}

void BridgeCalculator::calculateMaxBendingMoment()
{
    const double span = m_span;
    if (span <= 0.0) {
        m_Mg = 0.0;
        m_Mp_max = 0.0;
        m_maxBendingMoment = 0.0;
        m_deadCriticalX = 0.0;
        m_liveCriticalX = 0.0;
        m_combinedCriticalX = 0.0;
        m_criticalPosition = 0.0;
        m_maxFactoredShear = 0.0;
        m_distributionSamples.clear();
        return;
    }

    const double concrete_gamma = m_material.concreteDensity;
    const double sectionWidth_m = m_beamWidth / 1000.0;
    const double sectionHeight_m = m_beamHeight / 1000.0;
    const double g = sectionWidth_m * sectionHeight_m * concrete_gamma;

    constexpr int sectionSteps = 240;
    constexpr int loadSteps = 360;
    const double factor_g = m_deadFactor > 0.0 ? m_deadFactor : 1.0;
    const double factor_p = m_liveFactor > 0.0 ? m_liveFactor : 1.0;
    const double factor_c = m_crowdFactor > 0.0 ? m_crowdFactor : factor_p;

    const double scanLength = span + std::max(0.0, m_wheelDistance);
    const double P_half = (m_vehicleLoad > 0.0) ? (m_vehicleLoad / 2.0) : 0.0;
    const double crowd_q = std::max(0.0, m_crowdLoad);

    std::vector<std::pair<double, double>> extraLoads;
    double extraReactionLeft = 0.0;
    if (!m_extraPointLoads.empty()) {
        extraLoads.reserve(m_extraPointLoads.size());
        for (const auto &load : m_extraPointLoads) {
            if (load.first <= 0.0) continue;
            double pos = std::clamp(load.second, 0.0, span);
            extraLoads.emplace_back(load.first, pos);
            extraReactionLeft += load.first * (span - pos) / span;
        }
    }

    m_distributionSamples.clear();
    m_distributionSamples.reserve(sectionSteps + 1);

    double bestFactored = -std::numeric_limits<double>::infinity();
    double bestX = 0.0;
    double maxDeadMoment = -std::numeric_limits<double>::infinity();
    double deadLocation = 0.0;
    double maxLiveMoment = -std::numeric_limits<double>::infinity();
    double liveLocation = 0.0;
    double maxFactoredShear = 0.0;

    auto deadMomentAt = [&](double x) -> double {
        return 0.5 * g * x * (span - x);
    };

    for (int i = 0; i <= sectionSteps; ++i) {
        const double x = span * static_cast<double>(i) / sectionSteps;
        const double deadMoment = deadMomentAt(x);
        const double deadShear = g * (0.5 * span - x);

        double liveMomentVehicleMax = 0.0;
        double bestVehicleShear = 0.0;
        if (P_half > 0.0) {
            for (int j = 0; j <= loadSteps; ++j) {
                const double front = scanLength * static_cast<double>(j) / loadSteps;
                const double rear = front - m_wheelDistance;

                std::vector<std::pair<double, double>> loads;
                if (rear >= 0.0 && rear <= span) loads.emplace_back(P_half, rear);
                if (front >= 0.0 && front <= span) loads.emplace_back(P_half, front);
                if (loads.empty()) continue;

                double reactionLeft = 0.0;
                for (const auto &load : loads) {
                    reactionLeft += load.first * (span - load.second) / span;
                }

                double liveMoment = reactionLeft * x;
                double liveShear = reactionLeft;
                for (const auto &load : loads) {
                    if (x >= load.second) {
                        liveMoment -= load.first * (x - load.second);
                        liveShear -= load.first;
                    }
                }

                if (liveMoment > liveMomentVehicleMax) {
                    liveMomentVehicleMax = liveMoment;
                    bestVehicleShear = liveShear;
                }
            }
        }

        double pointMoment = 0.0;
        double pointShear = 0.0;
        if (!extraLoads.empty()) {
            pointMoment = extraReactionLeft * x;
            pointShear = extraReactionLeft;
            for (const auto &load : extraLoads) {
                if (x >= load.second) {
                    pointMoment -= load.first * (x - load.second);
                    pointShear -= load.first;
                }
        }
        }

        double crowdMoment = 0.0;
        double crowdShear = 0.0;
        if (crowd_q > 0.0) {
            crowdMoment = 0.5 * crowd_q * x * (span - x);
            crowdShear = crowd_q * (0.5 * span - x);
        }

        const double liveMomentTotal = liveMomentVehicleMax + pointMoment + crowdMoment;
        const double liveShearTotal = bestVehicleShear + pointShear + crowdShear;

        if (deadMoment > maxDeadMoment) {
            maxDeadMoment = deadMoment;
            deadLocation = x;
        }

        if (liveMomentTotal > maxLiveMoment) {
            maxLiveMoment = liveMomentTotal;
            liveLocation = x;
        }

        const double factored = factor_g * deadMoment +
                                factor_p * (liveMomentVehicleMax + pointMoment) +
                                factor_c * crowdMoment;
        const double factoredShear = factor_g * deadShear +
                                     factor_p * (bestVehicleShear + pointShear) +
                                     factor_c * crowdShear;

        if (factored > bestFactored) {
            bestFactored = factored;
            bestX = x;
        }

        SectionSample sample;
        sample.position_m = x;
        sample.deadMoment_kNm = deadMoment;
        sample.liveMoment_kNm = liveMomentTotal;
        sample.crowdMoment_kNm = crowdMoment;
        sample.pointMoment_kNm = pointMoment;
        sample.factoredMoment_kNm = factored;
        sample.deadShear_kN = deadShear;
        sample.liveShear_kN = liveShearTotal;
        sample.crowdShear_kN = crowdShear;
        sample.pointShear_kN = pointShear;
        sample.factoredShear_kN = factoredShear;
        m_distributionSamples.push_back(sample);

        maxFactoredShear = std::max(maxFactoredShear, std::abs(factoredShear));
    }

        if (!std::isfinite(bestFactored)) {
            bestFactored = 0.0;
            bestX = span / 2.0;
        }

        if (!std::isfinite(maxDeadMoment)) {
            maxDeadMoment = 0.0;
            deadLocation = span / 2.0;
        }
        if (!std::isfinite(maxLiveMoment)) {
            maxLiveMoment = 0.0;
            liveLocation = span / 2.0;
        }

        m_Mg = maxDeadMoment;
        m_Mp_max = maxLiveMoment;
    m_maxBendingMoment = bestFactored;
        m_deadCriticalX = deadLocation * 1000.0;
        m_liveCriticalX = liveLocation * 1000.0;
        m_combinedCriticalX = bestX * 1000.0;
        m_criticalPosition = m_combinedCriticalX;
    m_maxFactoredShear = maxFactoredShear;
}

void BridgeCalculator::designReinforcement()
{
    const double fy = std::max(m_material.fy, 1e-6);
    const double ft = std::max(m_material.ft, 0.0);
    const double alpha1 = std::max(m_material.alpha1, 1e-6);
    const double fc = std::max(m_material.fc, 1e-6);
    const double h0 = m_effectiveHeight;
    const double b = m_beamWidth;
    const double M_N_mm = std::max(0.0, m_maxBendingMoment * 1e6);

    const double rho_min = (fy > 0.0) ? (0.45 * ft / fy) : 0.0;
    m_reinfRatioMin = rho_min;
    m_min_As = rho_min * b * h0;

    m_As_calc = 0.0;
    m_steelArea = m_min_As;

    if (M_N_mm <= 0.0 || h0 <= 0.0 || b <= 0.0 || alpha1 <= 0.0 || fc <= 0.0) {
        return;
    }

    const double k = alpha1 * fc * b;
    const double xi_limit = m_xiLimit;
    const double x_limit = xi_limit * h0;
    const double Mu_limit = k * x_limit * (h0 - 0.5 * x_limit);

    if (Mu_limit <= 0.0 || k <= 0.0) {
        return;
    }

    if (M_N_mm >= Mu_limit) {
        m_requiresSectionGrowth = true;
        m_As_calc = k * x_limit / fy;
        m_steelArea = std::max({m_As_calc, m_min_As, 0.0});
        return;
    }

    const double A = 0.5 * (fy * fy / k);
    const double B = -fy * h0;
    const double C = M_N_mm;
    double discriminant = B * B - 4.0 * A * C;
    if (discriminant < 0.0) {
        discriminant = 0.0;
    }

    const double sqrtDisc = std::sqrt(discriminant);
    double As = (-B - sqrtDisc) / (2.0 * A);
    if (!std::isfinite(As) || As <= 0.0) {
        As = k * x_limit / fy;
        m_requiresSectionGrowth = true;
    }

    m_As_calc = As;
    m_steelArea = std::max(As, m_min_As);
}

void BridgeCalculator::calculateCapacity()
{
    const double h0 = m_effectiveHeight;
    const double fy = std::max(m_material.fy, 1e-6);
    const double alpha1 = std::max(m_material.alpha1, 1e-6);
    const double fc = std::max(m_material.fc, 1e-6);
    const double steelArea = std::max(m_providedSteelArea, m_steelArea);
    double x = (fy * steelArea) / (alpha1 * fc * m_beamWidth);
    const double x_limit = XI_LIMIT * h0;
    if (x > x_limit) x = x_limit;

    m_x = x;
    m_xi = (h0 > 0.0) ? (x / h0) : 0.0;
    m_xiLimit = XI_LIMIT;

    const double denom = m_beamWidth * h0;
    m_reinfRatio = (denom > 0.0) ? (steelArea / denom) : 0.0;
    m_hasSufficientReinf = m_reinfRatio >= m_reinfRatioMin;
    m_isUnderReinforced = (m_xi <= m_xiLimit + 1e-6);

    const double Mu_N_mm = alpha1 * fc * m_beamWidth * x * (h0 - 0.5 * x);
    m_flexuralCapacity = Mu_N_mm / 1e6;
}

void BridgeCalculator::calculateShearCapacity()
{
    const double h0 = m_effectiveHeight;
    const double b = m_beamWidth;
    const double ft = std::max(m_material.ft, 0.0);
    const double fyv = std::max(m_material.fy, 1e-6);

    m_minStirrupRatio = (fyv > 0.0) ? (0.45 * ft / fyv) : 0.0;
    if (h0 <= 0.0 || b <= 0.0) {
        m_requiredStirrupSpacing = 0.0;
        m_shearCapacity = 0.0;
        return;
    }

    const double Vc_N = 0.7 * ft * b * h0;
    const double Vc_kN = Vc_N / 1e3;

    m_recommendedStirrupDiameter = 8.0;
    m_recommendedStirrupLegs = 2;
    const double stirrupArea = m_recommendedStirrupLegs * (PI * m_recommendedStirrupDiameter * m_recommendedStirrupDiameter / 4.0);

    double shearDemand = m_maxFactoredShear;
    if (!std::isfinite(shearDemand)) {
        shearDemand = 0.0;
    }

    const double sMin = 60.0;
    double sMax = std::min(0.75 * h0, 300.0);
    if (sMax < sMin) {
        sMax = sMin;
    }

    if (shearDemand <= Vc_kN) {
        m_requiredStirrupSpacing = sMax;
        m_shearCapacity = Vc_kN + (fyv * stirrupArea * h0 / m_requiredStirrupSpacing) / 1e3;
    } else {
        double Vs_N = (shearDemand - Vc_kN) * 1e3;
        if (Vs_N < 0.0) Vs_N = 0.0;
        double spacing = (fyv * stirrupArea * h0) / (Vs_N + 1e-6);
        if (!std::isfinite(spacing) || spacing <= 0.0) {
            spacing = sMax;
        }
        spacing = std::clamp(spacing, sMin, sMax);
        m_requiredStirrupSpacing = spacing;
        const double providedVs_kN = (fyv * stirrupArea * h0 / spacing) / 1e3;
        m_shearCapacity = Vc_kN + providedVs_kN;
    }

    if (!std::isfinite(m_shearCapacity) || m_shearCapacity < 0.0) {
        m_shearCapacity = 0.0;
    }

    if ((m_shearCapacity + 1e-6) < shearDemand) {
        m_requiresSectionGrowth = true;
    }
}

void BridgeCalculator::calculateCost()
{
    if (m_span <= 0.0) {
        m_concreteCost = 0.0;
        m_steelCost = 0.0;
        m_laborCost = 0.0;
        m_totalCost = 0.0;
        m_barCount = 0;
        m_providedSteelArea = 0.0;
        m_steelWeightTon = 0.0;
        m_steelUnitPrice = STEEL_PRICE_BASE_PER_TON;
        return;
    }

    const double concrete_volume = (m_beamWidth / 1000.0) * (m_beamHeight / 1000.0) * m_span;
    m_concreteCost = concrete_volume * CONCRETE_PRICE_PER_CUBIC_METER;

    const double diameter = std::max(m_rebarDiameter, 1.0);
    const double singleArea = (PI * diameter * diameter) / 4.0;
    if ((m_barCount <= 0 || m_providedSteelArea <= 0.0) && singleArea > 0.0 && m_steelArea > 0.0) {
        const double requiredBars = m_steelArea / singleArea;
        int bars = static_cast<int>(std::ceil(requiredBars));
        const bool allowSingleBar = (m_beamWidth > 0.0 && m_beamWidth < 100.0);
        bars = std::max(allowSingleBar ? 1 : 2, bars);
        m_barCount = bars;
        m_providedSteelArea = m_barCount * singleArea;
    }

    if (m_barCount > 0 && m_providedSteelArea <= 0.0 && singleArea > 0.0) {
        m_providedSteelArea = m_barCount * singleArea;
    }

    const double steelAreaForCost = (m_providedSteelArea > 0.0) ? m_providedSteelArea : std::max(0.0, m_steelArea);
    const double steel_volume = (steelAreaForCost / 1'000'000.0) * m_span;
    const double steel_weight_ton = steel_volume * STEEL_DENSITY / 1000.0;
    m_steelWeightTon = steel_weight_ton;

    const double priceFactor = 1.0 + STEEL_PRICE_INCREMENT_PER_MM * (diameter - BASE_REBAR_DIAMETER);
    const double adjustedFactor = std::max(0.0, priceFactor);
    const double steelUnitPrice = STEEL_PRICE_BASE_PER_TON * adjustedFactor;
    m_steelUnitPrice = steelUnitPrice;
    m_steelCost = steel_weight_ton * steelUnitPrice;

    m_laborCost = static_cast<double>(m_barCount) * LABOR_COST_PER_BAR;
    m_totalCost = m_concreteCost + m_steelCost + m_laborCost;
}

double BridgeCalculator::getBeamWidth() const { return m_beamWidth; }
double BridgeCalculator::getBeamHeight() const { return m_beamHeight; }
double BridgeCalculator::getSteelArea() const { return m_steelArea; }
double BridgeCalculator::getMaxBendingMoment() const { return m_maxBendingMoment; }
double BridgeCalculator::getFlexuralCapacity() const { return m_flexuralCapacity; }
double BridgeCalculator::getTotalCost() const { return m_totalCost; }
double BridgeCalculator::getConcreteCost() const { return m_concreteCost; }
double BridgeCalculator::getSteelCost() const { return m_steelCost; }
double BridgeCalculator::getLaborCost() const { return m_laborCost; }
double BridgeCalculator::getSteelUnitPrice() const { return m_steelUnitPrice; }
double BridgeCalculator::getSteelWeightInTons() const { return m_steelWeightTon; }
double BridgeCalculator::getProvidedSteelArea() const
{
    return (m_providedSteelArea > 0.0) ? m_providedSteelArea : std::max(0.0, m_steelArea);
}
double BridgeCalculator::getRebarDiameter() const { return m_rebarDiameter; }
double BridgeCalculator::getConcreteCover() const { return m_concreteCover; }
int BridgeCalculator::getBarCount() const { return m_barCount; }
int BridgeCalculator::getRebarRowCount() const { return m_rebarRows; }
const std::vector<int> &BridgeCalculator::getBarsPerRow() const { return m_barsPerRow; }
const std::vector<double> &BridgeCalculator::getRowClearSpacings() const { return m_rowClearSpacing; }
double BridgeCalculator::getRequiredHorizontalClearSpacing() const { return m_minHorizontalSpacing; }
double BridgeCalculator::getRequiredVerticalClearSpacing() const { return m_minVerticalSpacing; }
double BridgeCalculator::getActualMinHorizontalClearSpacing() const { return m_actualMinHorizontalSpacing; }
bool BridgeCalculator::isClearSpacingSatisfied() const { return m_spacingSatisfied; }
double BridgeCalculator::getReinforcementRatio() const { return m_reinfRatio; }
double BridgeCalculator::getMinReinforcementRatio() const { return m_reinfRatioMin; }
bool BridgeCalculator::isReinforcementRatioSatisfied() const { return m_hasSufficientReinf; }
bool BridgeCalculator::isUnderReinforcedSection() const { return m_isUnderReinforced; }
double BridgeCalculator::getXiLimit() const { return m_xiLimit; }

double BridgeCalculator::getDeadLoadMoment() const { return m_Mg; }
double BridgeCalculator::getLiveLoadMoment() const { return m_Mp_max; }
double BridgeCalculator::getNeutralAxisDepth() const { return m_x; }
double BridgeCalculator::getNeutralAxisRatio() const { return m_xi; }
double BridgeCalculator::getEffectiveHeight() const { return m_effectiveHeight; }
double BridgeCalculator::getMinSteelArea() const { return m_min_As; }
double BridgeCalculator::getCalculatedAs() const { return m_As_calc; }
double BridgeCalculator::getCriticalSectionPosition() const { return m_criticalPosition; }
double BridgeCalculator::getDeadLoadCriticalLocation() const { return m_deadCriticalX; }
double BridgeCalculator::getLiveLoadCriticalLocation() const { return m_liveCriticalX; }
double BridgeCalculator::getCombinedCriticalLocation() const { return m_combinedCriticalX; }
const std::vector<BridgeCalculator::SectionSample> &BridgeCalculator::getDistributionSamples() const
{
    return m_distributionSamples;
}
const std::vector<double> &BridgeCalculator::getRowCentroidOffsets() const
{
    return m_rowCentroidOffsets;
}

double BridgeCalculator::getMaxFactoredShear() const
{
    return m_maxFactoredShear;
}

double BridgeCalculator::getShearCapacity() const
{
    return m_shearCapacity;
}

double BridgeCalculator::getRecommendedStirrupSpacing() const
{
    return m_requiredStirrupSpacing;
}

double BridgeCalculator::getRecommendedStirrupDiameter() const
{
    return m_recommendedStirrupDiameter;
}

int BridgeCalculator::getRecommendedStirrupLegs() const
{
    return m_recommendedStirrupLegs;
}

double BridgeCalculator::getMinStirrupRatio() const
{
    return m_minStirrupRatio;
}

bool BridgeCalculator::isShearSatisfied() const
{
    return m_shearSatisfied;
}

bool BridgeCalculator::isMomentSatisfied() const
{
    return m_momentSatisfied;
}

bool BridgeCalculator::requiresSectionGrowth() const
{
    return m_requiresSectionGrowth;
}

double BridgeCalculator::getSpan() const
{
    return m_span;
}

double BridgeCalculator::getVehicleLoad() const
{
    return m_vehicleLoad;
}

double BridgeCalculator::getWheelDistance() const
{
    return m_wheelDistance;
}

std::vector<BridgeCalculator::DynamicFrameResult> BridgeCalculator::generateDynamicSimulation(int frameCount,
                                                                                             int samplesPerSpan) const
{
    std::vector<DynamicFrameResult> frames;
    if (frameCount <= 1 || samplesPerSpan <= 1 || m_span <= 0.0) {
        return frames;
    }

    const double span = m_span;
    const int sampleCount = samplesPerSpan + 1;
    const double dx = span / static_cast<double>(samplesPerSpan);

    const double sectionWidth_m = m_beamWidth / 1000.0;
    const double sectionHeight_m = m_beamHeight / 1000.0;
    const double concreteDensity = std::max(0.0, m_material.concreteDensity);
    const double g = sectionWidth_m * sectionHeight_m * concreteDensity;

    const double crowd_q = std::max(0.0, m_crowdLoad);
    const double deadFactor = (m_deadFactor > 0.0) ? m_deadFactor : 1.0;
    const double liveFactor = (m_liveFactor > 0.0) ? m_liveFactor : 1.0;
    const double crowdFactor = (m_crowdFactor > 0.0) ? m_crowdFactor : liveFactor;

    const double inertia_m4 = (sectionWidth_m > 0.0 && sectionHeight_m > 0.0)
        ? (sectionWidth_m * std::pow(sectionHeight_m, 3) / 12.0)
        : 0.0;
    const double Ec_Pa = (m_material.fc > 0.0)
        ? (4700.0 * std::sqrt(m_material.fc) * 1e6)
        : 0.0;
    const double EI = Ec_Pa * inertia_m4;

    const double vehicleLoad = std::max(0.0, m_vehicleLoad);
    const double P_half = vehicleLoad * 0.5;
    const double wheelDistance = std::max(0.0, m_wheelDistance);

    std::vector<std::pair<double, double>> extraLoads;
    if (!m_extraPointLoads.empty()) {
        extraLoads.reserve(m_extraPointLoads.size());
        for (const auto &load : m_extraPointLoads) {
            if (load.first <= 0.0) {
                continue;
            }
            const double position = std::clamp(load.second, 0.0, span);
            extraLoads.emplace_back(load.first, position);
        }
    }

    frames.reserve(frameCount);

    const double entryMargin = (span > 0.0)
        ? std::max({wheelDistance, span * 0.12, 2.5})
        : std::max(wheelDistance, 2.5);
    const double exitMargin = entryMargin;
    const double travelDistance = span + entryMargin + exitMargin;

    for (int frameIndex = 0; frameIndex < frameCount; ++frameIndex) {
        const double progress = static_cast<double>(frameIndex) / static_cast<double>(frameCount - 1);
        const double frontPosRaw = progress * travelDistance - entryMargin;
        const double rearPosRaw = frontPosRaw - wheelDistance;

        std::vector<std::pair<double, double>> vehicleLoads;
        vehicleLoads.reserve(2);
        if (P_half > 0.0) {
            if (frontPosRaw >= 0.0 && frontPosRaw <= span) {
                vehicleLoads.emplace_back(P_half, frontPosRaw);
            }
            if (rearPosRaw >= 0.0 && rearPosRaw <= span) {
                vehicleLoads.emplace_back(P_half, rearPosRaw);
            }
        }

        std::vector<DynamicResponseSample> samples;
        samples.reserve(sampleCount);
        std::vector<double> curvature(sampleCount, 0.0);
        std::vector<double> slope(sampleCount, 0.0);
        std::vector<double> deflection(sampleCount, 0.0);

        double maxMomentAbs = 0.0;
        double maxFactoredAbs = 0.0;

        for (int sampleIndex = 0; sampleIndex < sampleCount; ++sampleIndex) {
            const double x = dx * static_cast<double>(sampleIndex);

            const double deadMoment = 0.5 * g * x * (span - x);
            const double deadShear = g * (0.5 * span - x);

            const double crowdMoment = 0.5 * crowd_q * x * (span - x);
            const double crowdShear = crowd_q * (0.5 * span - x);

            const PointLoadResponse extraResponse = evaluatePointLoads(span, x, extraLoads);
            const PointLoadResponse vehicleResponse = evaluatePointLoads(span, x, vehicleLoads);

            const double totalMoment = deadMoment + crowdMoment + extraResponse.moment_kNm + vehicleResponse.moment_kNm;
            const double totalShear = deadShear + crowdShear + extraResponse.shear_kN + vehicleResponse.shear_kN;
            const double factoredMoment = deadFactor * deadMoment +
                                          liveFactor * (extraResponse.moment_kNm + vehicleResponse.moment_kNm) +
                                          crowdFactor * crowdMoment;

            DynamicResponseSample sample;
            sample.position_m = x;
            sample.deadMoment_kNm = deadMoment;
            sample.crowdMoment_kNm = crowdMoment;
            sample.extraPointMoment_kNm = extraResponse.moment_kNm;
            sample.vehicleMoment_kNm = vehicleResponse.moment_kNm;
            sample.totalMoment_kNm = totalMoment;
            sample.factoredMoment_kNm = factoredMoment;
            sample.totalShear_kN = totalShear;
            samples.push_back(sample);

            maxMomentAbs = std::max(maxMomentAbs, std::abs(totalMoment));
            maxFactoredAbs = std::max(maxFactoredAbs, std::abs(factoredMoment));

            if (EI > 0.0) {
                const double moment_Nm = totalMoment * 1000.0;
                curvature[sampleIndex] = moment_Nm / EI;
            } else {
                curvature[sampleIndex] = 0.0;
            }
        }

        for (int sampleIndex = 1; sampleIndex < sampleCount; ++sampleIndex) {
            const double kappaPrev = curvature[sampleIndex - 1];
            const double kappaCurr = curvature[sampleIndex];
            slope[sampleIndex] = slope[sampleIndex - 1] + 0.5 * (kappaPrev + kappaCurr) * dx;
            deflection[sampleIndex] = deflection[sampleIndex - 1] + 0.5 * (slope[sampleIndex - 1] + slope[sampleIndex]) * dx;
        }

        const double endDeflection = deflection.back();
        if (std::abs(endDeflection) > 1e-12 && span > 0.0) {
            for (int sampleIndex = 0; sampleIndex < sampleCount; ++sampleIndex) {
                const double x = dx * static_cast<double>(sampleIndex);
                const double correction = (x / span) * endDeflection;
                deflection[sampleIndex] -= correction;
            }
        }

        double maxDeflectionAbs = 0.0;
        for (int sampleIndex = 0; sampleIndex < sampleCount; ++sampleIndex) {
            const double def_mm = deflection[sampleIndex] * 1000.0;
            samples[sampleIndex].deflection_mm = def_mm;
            maxDeflectionAbs = std::max(maxDeflectionAbs, std::abs(def_mm));
        }

        DynamicFrameResult frame;
        frame.progress = progress;
    frame.vehicleFront_m = frontPosRaw;
    frame.vehicleRear_m = rearPosRaw;
        frame.maxMomentAbs_kNm = maxMomentAbs;
        frame.maxFactoredAbs_kNm = maxFactoredAbs;
        frame.maxDeflectionAbs_mm = maxDeflectionAbs;
        frame.samples = std::move(samples);
        frames.push_back(std::move(frame));
    }

    return frames;
}