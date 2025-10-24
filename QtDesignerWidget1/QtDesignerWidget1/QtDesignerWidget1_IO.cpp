#include "QtDesignerWidget1.h"

#include "PointLoadParser.h"

#include <algorithm>

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QLocale>
#include <QtCore/QTextStream>
#include <QStringConverter>

#include <QtWidgets/QFileDialog>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMessageBox>

void QtDesignerWidget1::onGenerateReport()
{
    if (!m_hasResults) {
        showStyledMessage(QMessageBox::Information,
                          tr("提示"),
                          tr("请先进行计算。"));
        return;
    }

    const QString filePath = QFileDialog::getSaveFileName(
        this, tr("保存计算结果"), QStringLiteral("桥梁计算报告.txt"),
        tr("文本文件 (*.txt);;所有文件 (*.*)"));
    if (filePath.isEmpty()) return;

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        showStyledMessage(QMessageBox::Warning,
                          tr("错误"),
                          tr("无法写入文件。"));
        return;
    }

    QTextStream out(&file);
    out << tr("截面: %1 mm × %2 mm\n").arg(m_last_b).arg(m_last_h);
    const double deadPos = m_calculator.getDeadLoadCriticalLocation();
    const double livePos = m_calculator.getLiveLoadCriticalLocation();
    const double criticalPos = m_calculator.getCombinedCriticalLocation();
    const double spanForRatio = m_last_span > 0.0 ? m_last_span : m_spanLineEdit->text().toDouble();
    const double criticalRatio = (spanForRatio > 0.0) ? (criticalPos / spanForRatio * 100.0) : 0.0;
    const double rho = m_calculator.getReinforcementRatio();
    const double rho_min = m_calculator.getMinReinforcementRatio();
    const QString ratioStatus = m_calculator.isReinforcementRatioSatisfied() ? tr("满足") : tr("不足！");
    const double xi_limit = m_calculator.getXiLimit();
    const QString xiStatus = m_calculator.isUnderReinforcedSection() ? tr("满足") : tr("不满足！");
    const double requiredAs = m_calculator.getSteelArea();
    const double providedAs = m_calculator.getProvidedSteelArea();
    const int barCount = std::max(0, m_calculator.getBarCount());
    const double rebarDiaUsed = m_calculator.getRebarDiameter();
    const double concreteCost = m_calculator.getConcreteCost();
    const double steelCost = m_calculator.getSteelCost();
    const double laborCost = m_calculator.getLaborCost();
    const double totalCost = m_calculator.getTotalCost();
    const double steelUnitPrice = m_calculator.getSteelUnitPrice();
    const double steelWeightTon = m_calculator.getSteelWeightInTons();
    const RebarLayoutInfo layoutInfo = collectRebarLayoutInfo();
    const double crowdLoad = m_calculator.getCrowdLoad();
    const QString extraLoadText = formatPointLoadSummary(m_calculator.getExtraPointLoads());
    const double gammaDeadUsed = m_calculator.getDeadFactor();
    const double gammaLiveUsed = m_calculator.getLiveFactor();
    const double gammaCrowdUsed = m_calculator.getCrowdFactor();
    const double shearDemand = m_calculator.getMaxFactoredShear();
    const double shearCapacity = m_calculator.getShearCapacity();
    const QString shearStatus = m_calculator.isShearSatisfied() ? tr("满足") : tr("不满足");
    const double stirrupSpacing = m_calculator.getRecommendedStirrupSpacing();
    const double stirrupDia = m_calculator.getRecommendedStirrupDiameter();
    const int stirrupLegs = m_calculator.getRecommendedStirrupLegs();
    const double rho_sv_min = m_calculator.getMinStirrupRatio();
    const QLocale numberLocale;
    const double maxMomentNmm = m_last_M * 1e6;
    const double capacityNmm = m_last_Mu * 1e6;

    out << tr("组合最不利截面距左支座: %1 mm（约占跨长 %2%）\n")
           .arg(criticalPos, 0, 'f', 2)
           .arg(criticalRatio, 0, 'f', 1);
    out << tr("恒载控制截面距左支座: %1 mm\n").arg(deadPos, 0, 'f', 2);
    out << tr("活载控制截面距左支座: %1 mm\n").arg(livePos, 0, 'f', 2);
    out << tr("人群均布荷载 q: %1 kN/m\n").arg(crowdLoad, 0, 'f', 2);
    out << tr("附加集中荷载: %1\n").arg(extraLoadText);
    out << tr("荷载分项系数: γ_dead = %1，γ_live = %2，γ_crowd = %3\n")
        .arg(gammaDeadUsed, 0, 'f', 2)
        .arg(gammaLiveUsed, 0, 'f', 2)
        .arg(gammaCrowdUsed, 0, 'f', 2);
    out << tr("有效高度 h0: %1 mm\n").arg(m_calculator.getEffectiveHeight(), 0, 'f', 2);
    out << tr("中性轴 x: %1 mm (ξ = %2)\n")
           .arg(m_calculator.getNeutralAxisDepth(), 0, 'f', 2)
           .arg(m_calculator.getNeutralAxisRatio(), 0, 'f', 4);
    out << tr("死载弯矩 MG: %1 kN·m\n").arg(m_calculator.getDeadLoadMoment(), 0, 'f', 2);
    out << tr("活载最大弯矩 MP: %1 kN·m\n").arg(m_calculator.getLiveLoadMoment(), 0, 'f', 2);
    out << tr("组合弯矩: %1 kN·m（约 %2 N·mm）\n")
        .arg(m_last_M, 0, 'f', 2)
        .arg(numberLocale.toString(maxMomentNmm, 'f', 0));
    out << tr("承载力 Mu: %1 kN·m（约 %2 N·mm）\n")
        .arg(m_last_Mu, 0, 'f', 2)
        .arg(numberLocale.toString(capacityNmm, 'f', 0));
    out << tr("计算配筋面积 As(计算值): %1 mm²\n").arg(m_calculator.getCalculatedAs(), 0, 'f', 2);
    out << tr("规范最小配筋面积 As(最小值): %1 mm²\n").arg(m_calculator.getMinSteelArea(), 0, 'f', 2);
    out << tr("配筋率 ρ: %1 %% (ρ_min = %2 %% ，判定：%3)\n")
           .arg(rho * 100.0, 0, 'f', 2)
           .arg(rho_min * 100.0, 0, 'f', 2)
           .arg(ratioStatus);
    out << tr("ξ_b = %1 ，判定：%2\n")
        .arg(xi_limit, 0, 'f', 3)
        .arg(xiStatus);
    out << tr("所需配筋面积 As: %1 mm²\n").arg(requiredAs, 0, 'f', 2);
    out << tr("实际配筋面积 As: %1 mm²（%2 根 Φ%3）\n")
        .arg(providedAs > 0.0 ? providedAs : requiredAs, 0, 'f', 2)
        .arg(barCount)
        .arg(rebarDiaUsed, 0, 'f', 0);
    out << tr("最大剪力: %1 kN\n").arg(shearDemand, 0, 'f', 2);
    out << tr("抗剪承载力: %1 kN（判定：%2）\n")
        .arg(shearCapacity, 0, 'f', 2)
        .arg(shearStatus);
    if (stirrupSpacing > 0.0) {
        out << tr("建议箍筋: %1 根 Φ%2 @ %3 mm（rho_sv,min approx %4 x10^-3）\n")
            .arg(stirrupLegs)
            .arg(stirrupDia, 0, 'f', 0)
            .arg(stirrupSpacing, 0, 'f', 0)
            .arg(rho_sv_min * 1000.0, 0, 'f', 2);
    }
    out << tr("钢筋直径: Φ%1 mm\n").arg(rebarDiaUsed, 0, 'f', 0);
    out << tr("钢筋根数: %1 根\n").arg(barCount);
    out << layoutInfo.arrangementLine << '\n';
    out << layoutInfo.spacingLine << '\n';
    out << tr("混凝土保护层厚度: %1 mm\n").arg(m_calculator.getConcreteCover(), 0, 'f', 2);
    out << tr("混凝土材料费: %1 元\n").arg(concreteCost, 0, 'f', 2);
    out << tr("钢筋材料费: %1 元（%2 吨 × %3 元/吨）\n")
        .arg(steelCost, 0, 'f', 2)
        .arg(steelWeightTon, 0, 'f', 3)
        .arg(steelUnitPrice, 0, 'f', 2);
    out << tr("钢筋绑扎人工费: %1 元（%2 根 × 500 元）\n")
        .arg(laborCost, 0, 'f', 2)
        .arg(barCount);
    out << tr("总造价: %1 元\n").arg(totalCost, 0, 'f', 2);
    out << tr("安全性: %1\n").arg(m_last_Mu >= m_last_M ? tr("满足") : tr("不满足"));
    out << tr("恒载弯矩表达式: M_g(x) = 0.5 * γ * b * h * x * (l - x)\n");
    out << tr("集中荷载峰值弯矩: M_P,max(x) = P * x * (l - x) / l\n");
    if (!m_lastPointLoadWarning.isEmpty()) {
        out << tr("提醒: %1\n").arg(m_lastPointLoadWarning);
    }

    file.close();
    QString notificationText;
    const auto &samples = m_calculator.getDistributionSamples();
    if (!samples.empty()) {
        QFileInfo info(filePath);
        const QString csvPath = info.path() + QLatin1Char('/') + info.completeBaseName() + QStringLiteral("_distribution.csv");
        QFile csvFile(csvPath);
        if (csvFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream csvOut(&csvFile);
            csvOut.setEncoding(QStringConverter::Utf8);
            csvOut.setGenerateByteOrderMark(true);
            csvOut << QStringLiteral("位置(mm),恒载弯矩(kN·m),活载弯矩(kN·m),人群弯矩(kN·m),集中荷载弯矩(kN·m),组合弯矩(kN·m),恒载剪力(kN),活载剪力(kN),人群剪力(kN),集中荷载剪力(kN),组合剪力(kN)\n");
            for (const auto &sample : samples) {
                csvOut << QString::number(sample.position_m * 1000.0, 'f', 1) << ','
                       << QString::number(sample.deadMoment_kNm, 'f', 3) << ','
                       << QString::number(sample.liveMoment_kNm, 'f', 3) << ','
                       << QString::number(sample.crowdMoment_kNm, 'f', 3) << ','
                       << QString::number(sample.pointMoment_kNm, 'f', 3) << ','
                       << QString::number(sample.factoredMoment_kNm, 'f', 3) << ','
                       << QString::number(sample.deadShear_kN, 'f', 3) << ','
                       << QString::number(sample.liveShear_kN, 'f', 3) << ','
                       << QString::number(sample.crowdShear_kN, 'f', 3) << ','
                       << QString::number(sample.pointShear_kN, 'f', 3) << ','
                       << QString::number(sample.factoredShear_kN, 'f', 3) << '\n';
            }
            csvFile.close();
            notificationText = tr("报告已保存，并生成配套的弯矩/剪力分布 CSV：%1").arg(QDir::toNativeSeparators(csvPath));
        } else {
            notificationText = tr("报告已保存，但 CSV 导出失败：%1").arg(csvFile.errorString());
        }
    } else {
        notificationText = tr("报告已保存。当前计算未生成分布数据，未输出 CSV。");
    }

    showStyledMessage(QMessageBox::Information,
                      tr("完成"),
                      notificationText);
}
