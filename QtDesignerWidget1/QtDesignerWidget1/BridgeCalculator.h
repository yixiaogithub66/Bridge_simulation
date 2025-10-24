#pragma once

#include <algorithm>
#include <utility>
#include <vector>

class BridgeCalculator
{
public:
    struct SectionSample {
        double position_m{0.0};
        double deadMoment_kNm{0.0};
        double liveMoment_kNm{0.0};
        double crowdMoment_kNm{0.0};
        double pointMoment_kNm{0.0};
        double factoredMoment_kNm{0.0};
        double deadShear_kN{0.0};
        double liveShear_kN{0.0};
        double crowdShear_kN{0.0};
        double pointShear_kN{0.0};
        double factoredShear_kN{0.0};
    };

    struct DynamicResponseSample {
        double position_m{0.0};
        double deadMoment_kNm{0.0};
        double crowdMoment_kNm{0.0};
        double vehicleMoment_kNm{0.0};
        double extraPointMoment_kNm{0.0};
        double totalMoment_kNm{0.0};
        double factoredMoment_kNm{0.0};
        double totalShear_kN{0.0};
        double deflection_mm{0.0};
    };

    struct DynamicFrameResult {
        double progress{0.0};
        double vehicleFront_m{0.0};
        double vehicleRear_m{0.0};
        double maxMomentAbs_kNm{0.0};
        double maxFactoredAbs_kNm{0.0};
        double maxDeflectionAbs_mm{0.0};
        std::vector<DynamicResponseSample> samples;
    };

    struct MaterialSettings {
    double fc{32.4};
    double ft{2.65};
    double fy{400.0};
        double alpha1{1.0};
        double concreteDensity{25.0}; // kN/m³
    };

    BridgeCalculator();

    void setInputs(double spanMeters, double vehicleLoadkN, double wheelDistanceMeters);
    void setCrowdLoad(double crowdLoadkNPerMeter);
    void setExtraPointLoads(const std::vector<std::pair<double, double>> &loads); // pair(load_kN, position_m)
    void setLoadFactors(double deadFactor, double liveFactor, double crowdFactor);
    bool runCalculation();
    double getCrowdLoad() const;
    const std::vector<std::pair<double, double>> &getExtraPointLoads() const;
    double getDeadFactor() const;
    double getLiveFactor() const;
    double getCrowdFactor() const;
    void setManualSection(double b_mm, double h_mm);
    void setRebarDiameter(double diameterMm);
    void setConcreteCover(double coverMm);
    void setMaterialSettings(const MaterialSettings &settings);
    MaterialSettings getMaterialSettings() const;

    double getBeamWidth() const;
    double getBeamHeight() const;
    double getSteelArea() const;
    double getMaxBendingMoment() const;
    double getFlexuralCapacity() const;
    double getTotalCost() const;
    double getConcreteCost() const;
    double getSteelCost() const;
    double getLaborCost() const;
    double getSteelUnitPrice() const;
    double getSteelWeightInTons() const;
    double getProvidedSteelArea() const;
    double getRebarDiameter() const;
    double getConcreteCover() const;
    int getBarCount() const;
    int getRebarRowCount() const;
    const std::vector<int> &getBarsPerRow() const;
    const std::vector<double> &getRowClearSpacings() const;
    double getRequiredHorizontalClearSpacing() const;
    double getRequiredVerticalClearSpacing() const;
    double getActualMinHorizontalClearSpacing() const;
    bool isClearSpacingSatisfied() const;
    double getReinforcementRatio() const;
    double getMinReinforcementRatio() const;
    bool isReinforcementRatioSatisfied() const;
    bool isUnderReinforcedSection() const;
    double getXiLimit() const;

    double getDeadLoadMoment() const;
    double getLiveLoadMoment() const;
    double getNeutralAxisDepth() const;
    double getNeutralAxisRatio() const;
    double getEffectiveHeight() const;
    double getMinSteelArea() const;
    double getCalculatedAs() const;
    double getDeadLoadCriticalLocation() const;
    double getLiveLoadCriticalLocation() const;
    double getCombinedCriticalLocation() const;
    double getCriticalSectionPosition() const;
    const std::vector<SectionSample> &getDistributionSamples() const;
    const std::vector<double> &getRowCentroidOffsets() const;
    double getMaxFactoredShear() const;
    double getShearCapacity() const;
    double getRecommendedStirrupSpacing() const;
    double getRecommendedStirrupDiameter() const;
    int getRecommendedStirrupLegs() const;
    double getMinStirrupRatio() const;
    bool isShearSatisfied() const;
    bool isMomentSatisfied() const;
    bool requiresSectionGrowth() const;
    double getSpan() const;
    double getVehicleLoad() const;
    double getWheelDistance() const;
    std::vector<DynamicFrameResult> generateDynamicSimulation(int frameCount = 160, int samplesPerSpan = 120) const;

private:
    void determineInitialSection();
    void calculateMaxBendingMoment();
    void designReinforcement();
    void calculateCapacity();
    void calculateShearCapacity();
    void calculateCost();
    void updateEffectiveHeight();
    void layoutReinforcement();
    void resetRebarLayout();
    
    bool m_useManualSection{false};
    double m_manual_b{0.0}; // mm
    double m_manual_h{0.0}; // mm
    double m_span{0.0};
    double m_vehicleLoad{0.0};
    double m_wheelDistance{0.0};
    double m_crowdLoad{0.0};
    std::vector<std::pair<double, double>> m_extraPointLoads;
    double m_deadFactor{1.2};
    double m_liveFactor{1.4};
    double m_crowdFactor{1.4};

    double m_beamWidth{0.0};
    double m_beamHeight{0.0};
    double m_steelArea{0.0};
    double m_effectiveHeight{0.0};
    double m_providedSteelArea{0.0};

    double m_Mg{0.0};
    double m_Mp_max{0.0};
    double m_x{0.0};
    double m_xi{0.0};
    double m_min_As{0.0};
    double m_As_calc{0.0};
    double m_deadCriticalX{0.0};
    double m_liveCriticalX{0.0};
    double m_combinedCriticalX{0.0};

    double m_maxBendingMoment{0.0};
    double m_flexuralCapacity{0.0};
    double m_totalCost{0.0};
    double m_criticalPosition{0.0};
    double m_concreteCost{0.0};
    double m_steelCost{0.0};
    double m_laborCost{0.0};
    double m_rebarDiameter{18.0};
    double m_concreteCover{30.0};
    double m_steelWeightTon{0.0};
    double m_steelUnitPrice{3500.0};
    int m_barCount{0};
    int m_rebarRows{1};
    std::vector<int> m_barsPerRow;
    std::vector<double> m_rowClearSpacing;
    std::vector<double> m_rowCentroidOffsets;
    double m_minHorizontalSpacing{0.0};
    double m_minVerticalSpacing{0.0};
    double m_actualMinHorizontalSpacing{0.0};
    bool m_spacingSatisfied{true};
    double m_tensionCentroid{0.0};
    double m_reinfRatio{0.0};
    double m_reinfRatioMin{0.0};
    bool m_hasSufficientReinf{false};
    bool m_isUnderReinforced{false};
    double m_xiLimit{0.518};
    double m_maxFactoredShear{0.0};
    double m_shearCapacity{0.0};
    double m_requiredStirrupSpacing{0.0};
    double m_recommendedStirrupDiameter{8.0};
    int m_recommendedStirrupLegs{2};
    double m_minStirrupRatio{0.0};
    bool m_shearSatisfied{false};
    bool m_momentSatisfied{false};
    bool m_requiresSectionGrowth{false};
    double m_sectionScaleFactor{1.0};
    MaterialSettings m_material{};
    std::vector<SectionSample> m_distributionSamples;
};