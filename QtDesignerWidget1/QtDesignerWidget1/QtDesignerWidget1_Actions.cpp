#include "QtDesignerWidget1.h"

#include "ModalAnimationDialog.h"
#include "PointLoadParser.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <QtCore/QDir>
#include <QtCore/QEventLoop>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QLocale>
#include <QtCore/QRegularExpression>
#include <QtCore/QSignalBlocker>
#include <QtCore/QStringList>
#include <QtCore/QTextStream>
#include <QtCore/QVariant>

#include <QtWidgets/QApplication>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>

void QtDesignerWidget1::onTransmitParams()
{
	QString pointLoadPreview;
	if (m_pointLoadsLineEdit) {
		const auto parseResult = parsePointLoadString(m_pointLoadsLineEdit->text());
		pointLoadPreview = formatPointLoadSummary(parseResult.loads);
		if (!parseResult.invalidTokens.isEmpty()) {
			pointLoadPreview += tr("（忽略无效项：%1）")
									.arg(parseResult.invalidTokens.join(tr("，")));
		}
	}

	showStyledMessage(QMessageBox::Information,
					  tr("参数确认"),
					  tr("跨径 = %1 mm\n荷载 = %2 kN\n作用间距 = %3 m\n保护层厚度 = %4 mm\n人群均布荷载 = %5 kN/m\n附加集中荷载 = %6\nγ_dead = %7, γ_live = %8, γ_crowd = %9")
						  .arg(m_spanLineEdit->text())
						  .arg(m_loadLineEdit->text())
						  .arg(m_distanceLineEdit->text())
						  .arg(m_coverLineEdit->text())
						  .arg(m_crowdLineEdit ? m_crowdLineEdit->text() : QStringLiteral("0"))
						  .arg(pointLoadPreview.isEmpty() ? tr("无") : pointLoadPreview)
						  .arg(m_deadFactorLineEdit ? m_deadFactorLineEdit->text() : QStringLiteral("1.20"))
						  .arg(m_liveFactorLineEdit ? m_liveFactorLineEdit->text() : QStringLiteral("1.40"))
						  .arg(m_crowdFactorLineEdit ? m_crowdFactorLineEdit->text() : QStringLiteral("1.40")));
}

void QtDesignerWidget1::onStaticCalculate()
{
	const double span = m_spanLineEdit->text().toDouble();
	const double load = m_loadLineEdit->text().toDouble();
	const double dist = m_distanceLineEdit->text().toDouble();
	m_last_span = span;

	auto parseDouble = [](QLineEdit *edit, double fallback) {
		if (!edit) return fallback;
		bool ok = false;
		const double value = edit->text().toDouble(&ok);
		return ok ? value : fallback;
	};

	auto material = m_calculator.getMaterialSettings();
	material.fc = parseDouble(m_fcLineEdit, material.fc);
	material.ft = parseDouble(m_ftLineEdit, material.ft);
	material.fy = parseDouble(m_fyLineEdit, material.fy);
	material.alpha1 = parseDouble(m_alpha1LineEdit, material.alpha1);
	material.concreteDensity = parseDouble(m_densityLineEdit, material.concreteDensity);
	m_calculator.setMaterialSettings(material);

	const double cover = parseDouble(m_coverLineEdit, 30.0);
	m_calculator.setConcreteCover(cover);

	const double crowdLoad = parseDouble(m_crowdLineEdit, 0.0);
	m_calculator.setCrowdLoad(crowdLoad);
	if (m_crowdLineEdit) {
		m_crowdLineEdit->setText(QString::number(m_calculator.getCrowdLoad(), 'f', 2));
	}

	QString pointLoadWarning;
	if (m_pointLoadsLineEdit) {
		const auto parseResult = parsePointLoadString(m_pointLoadsLineEdit->text());
		m_calculator.setExtraPointLoads(parseResult.loads);
		if (!parseResult.invalidTokens.isEmpty()) {
			pointLoadWarning = tr("以下集中荷载条目未能解析（已忽略）：%1")
								   .arg(parseResult.invalidTokens.join(tr("，")));
		}
	} else {
		m_calculator.setExtraPointLoads({});
	}

	const double gammaDead = parseDouble(m_deadFactorLineEdit, m_calculator.getDeadFactor());
	const double gammaLive = parseDouble(m_liveFactorLineEdit, m_calculator.getLiveFactor());
	const double gammaCrowd = parseDouble(m_crowdFactorLineEdit, m_calculator.getCrowdFactor());
	m_calculator.setLoadFactors(gammaDead, gammaLive, gammaCrowd);
	if (m_deadFactorLineEdit) {
		m_deadFactorLineEdit->setText(QString::number(m_calculator.getDeadFactor(), 'f', 2));
	}
	if (m_liveFactorLineEdit) {
		m_liveFactorLineEdit->setText(QString::number(m_calculator.getLiveFactor(), 'f', 2));
	}
	if (m_crowdFactorLineEdit) {
		m_crowdFactorLineEdit->setText(QString::number(m_calculator.getCrowdFactor(), 'f', 2));
	}

	m_lastPointLoadWarning = pointLoadWarning;

	m_calculator.setInputs(span / 1000.0, load, dist);
	double rebarDiameter = 18.0;
	if (m_rebarDiaCombo) {
		const QVariant data = m_rebarDiaCombo->currentData();
		if (data.isValid()) {
			rebarDiameter = data.toDouble();
		} else {
			bool ok = false;
			const double parsed = m_rebarDiaCombo->currentText().remove(QRegularExpression("[^0-9.]"))
									 .toDouble(&ok);
			if (ok) {
				rebarDiameter = parsed;
			}
		}
	}
	m_calculator.setRebarDiameter(rebarDiameter);

	QMessageBox box(QMessageBox::Question,
					tr("截面参数选择"),
					tr("请选择截面参数获取方式：\n\n1. 系统自动拟定\n2. 手动输入\n3. 机器学习(深度学习)优化推荐"),
					QMessageBox::NoButton, this);
	QPushButton *autoBtn = box.addButton(tr("系统自动拟定"), QMessageBox::AcceptRole);
	QPushButton *manualBtn = box.addButton(tr("手动输入"), QMessageBox::ActionRole);
	QPushButton *mlBtn = box.addButton(tr("AI 优化推荐"), QMessageBox::DestructiveRole);

	auto applyButtonStyle = [](QPushButton *btn, const QByteArray &roleProperty, int minWidth) {
		if (!btn) return;
		btn->setMinimumSize(minWidth, 40);
		QFont font = btn->font();
		font.setPointSizeF(font.pointSizeF() + 0.8);
		font.setBold(true);
		btn->setFont(font);
		btn->setCursor(Qt::PointingHandCursor);
		btn->setProperty("btnRole", roleProperty);
	};

	applyButtonStyle(autoBtn, QByteArrayLiteral("primary"), 138);
	applyButtonStyle(mlBtn, QByteArrayLiteral("accent"), 138);
	applyButtonStyle(manualBtn, QByteArrayLiteral("secondary"), 128);

	box.setStyleSheet(QStringLiteral(
		"QMessageBox {"
		"  background-color: #f6f8ff;"
		"  border-radius: 18px;"
		"}"
		"QMessageBox QLabel {"
		"  color: #1f2a4d;"
		"  font-size: 13px;"
		"  line-height: 1.5;"
		"}"
		"QPushButton {"
		"  border: none;"
		"  padding: 10px 26px;"
		"  border-radius: 18px;"
		"  background-color: #5c6bc0;"
		"  color: #ffffff;"
		"}"
		"QPushButton:hover { background-color: #6f7fd5; }"
		"QPushButton:pressed { background-color: #4656a8; }"
		"QPushButton[btnRole='primary'] {"
		"  background-color: #3454e8;"
		"  color: #ffffff;"
		"}"
		"QPushButton[btnRole='primary']:hover { background-color: #4764f1; }"
		"QPushButton[btnRole='primary']:pressed { background-color: #2b46c7; }"
		"QPushButton[btnRole='accent'] {"
		"  background-color: #4dc0b5;"
		"  color: #0b2f3c;"
		"}"
		"QPushButton[btnRole='accent']:hover { background-color: #63cec3; }"
		"QPushButton[btnRole='accent']:pressed { background-color: #3aa297; }"
		"QPushButton[btnRole='secondary'] {"
		"  background-color: rgba(92, 107, 192, 0.16);"
		"  color: #1f2a4d;"
		"}"
		"QPushButton[btnRole='secondary']:hover { background-color: rgba(92, 107, 192, 0.28); }"
		"QPushButton[btnRole='secondary']:pressed { background-color: rgba(92, 107, 192, 0.34); }"
	));

	box.setDefaultButton(autoBtn);
	box.exec();

	if (box.clickedButton() == manualBtn) {
		bool okB = false;
		bool okH = false;
		const double manualB = QInputDialog::getDouble(
			this,
			tr("输入截面宽度"),
			tr("请输入矩形截面宽度 b (mm)："),
			300.0,
			10.0,
			2000.0,
			1,
			&okB);
		if (!okB) {
			showStyledMessage(QMessageBox::Information,
							  tr("提示"),
							  tr("已取消截面输入。"));
			return;
		}

		const double manualH = QInputDialog::getDouble(
			this,
			tr("输入截面高度"),
			tr("请输入矩形截面高度 h (mm)："),
			600.0,
			10.0,
			3000.0,
			1,
			&okH);
		if (!okH) {
			showStyledMessage(QMessageBox::Information,
							  tr("提示"),
							  tr("已取消截面输入。"));
			return;
		}

		if (manualB < 10.0 || manualH < 10.0) {
			showStyledMessage(QMessageBox::Warning,
							  tr("输入错误"),
							  tr("矩形截面尺寸不得小于 10 mm。"));
			return;
		}
		m_calculator.setManualSection(manualB, manualH);
	} else if (box.clickedButton() == mlBtn) {
		QStringList logMessages;
		m_sectionOptimizer.setMaterialSettings(material);
		m_sectionOptimizer.setLogCallback([&logMessages](const QString &text) {
			logMessages << text;
			QApplication::processEvents(QEventLoop::AllEvents, 5);
		});

		QApplication::setOverrideCursor(Qt::BusyCursor);
		const bool ready = m_sectionOptimizer.ensureModelReady();
		bool predicted = false;
		double optB = 0.0;
		double optH = 0.0;
		if (ready) {
			predicted = m_sectionOptimizer.predictSection(m_calculator, optB, optH);
		}
		QApplication::restoreOverrideCursor();

		const QString detail = logMessages.join(QStringLiteral("\n"));
		m_sectionOptimizer.setLogCallback(nullptr);

		if (!ready || !predicted) {
			QString message = tr("AI 优化未能给出有效截面，系统将自动拟定。");
			if (!detail.isEmpty()) {
				message.append(QStringLiteral("\n\n"));
				message.append(detail);
			}
			showStyledMessage(QMessageBox::Warning, tr("AI 优化推荐"), message);
			m_calculator.setManualSection(0.0, 0.0);
		} else {
			const QString message = tr("AI 推荐截面：b = %1 mm，h = %2 mm\n\n%3")
										.arg(optB, 0, 'f', 1)
										.arg(optH, 0, 'f', 1)
										.arg(detail);
			showStyledMessage(QMessageBox::Information,
							  tr("AI 优化推荐"),
							  message);
			m_calculator.setManualSection(optB, optH);
		}
	} else {
		m_calculator.setManualSection(0.0, 0.0);
	}

	if (m_calculator.runCalculation()) {
		m_last_b = m_calculator.getBeamWidth();
		m_last_h = m_calculator.getBeamHeight();
		const double requiredAs = m_calculator.getSteelArea();
		const double providedAs = m_calculator.getProvidedSteelArea();
		m_last_As = providedAs > 0.0 ? providedAs : requiredAs;
		m_last_M = m_calculator.getMaxBendingMoment();
		m_last_Mu = m_calculator.getFlexuralCapacity();
		const double concreteCost = m_calculator.getConcreteCost();
		const double steelCost = m_calculator.getSteelCost();
		const double laborCost = m_calculator.getLaborCost();
		const double totalCost = m_calculator.getTotalCost();
		const double steelUnitPrice = m_calculator.getSteelUnitPrice();
		const double steelWeightTon = m_calculator.getSteelWeightInTons();
		const double shearDemand = m_calculator.getMaxFactoredShear();
		const double shearCapacity = m_calculator.getShearCapacity();
		const QString shearStatus = m_calculator.isShearSatisfied() ? tr("满足") : tr("不满足！");
		const double stirrupSpacing = m_calculator.getRecommendedStirrupSpacing();
		const double stirrupDia = m_calculator.getRecommendedStirrupDiameter();
		const int stirrupLegs = m_calculator.getRecommendedStirrupLegs();
		const double rho_sv_min = m_calculator.getMinStirrupRatio();
		const double min_As = m_calculator.getMinSteelArea();
		const double deadPos = m_calculator.getDeadLoadCriticalLocation();
		const double livePos = m_calculator.getLiveLoadCriticalLocation();
		const double criticalPos = m_calculator.getCombinedCriticalLocation();
		const int barCount = std::max(0, m_calculator.getBarCount());
		const double rebarDiaUsed = m_calculator.getRebarDiameter();
		m_last_deadPos = deadPos;
		m_last_livePos = livePos;
		m_last_criticalPos = criticalPos;
		const double criticalRatio = (m_last_span > 0.0) ? (criticalPos / m_last_span * 100.0) : 0.0;
		const double rho = m_calculator.getReinforcementRatio();
		const double rho_min = m_calculator.getMinReinforcementRatio();
		const double xi = m_calculator.getNeutralAxisRatio();
		const double xi_limit = m_calculator.getXiLimit();
		const QString ratioStatus = m_calculator.isReinforcementRatioSatisfied() ? tr("满足") : tr("不足！");
		const QString xiStatus = m_calculator.isUnderReinforcedSection() ? tr("满足") : tr("不满足！");
		const RebarLayoutInfo layoutInfo = collectRebarLayoutInfo();

		m_hasResults = true;

		const QLocale numberLocale;
		const double crowdLoadUsed = m_calculator.getCrowdLoad();
		const QString extraLoadText = formatPointLoadSummary(m_calculator.getExtraPointLoads());
		const double gammaDeadUsed = m_calculator.getDeadFactor();
		const double gammaLiveUsed = m_calculator.getLiveFactor();
		const double gammaCrowdUsed = m_calculator.getCrowdFactor();

		QStringList lines;
		lines << tr("计算完成：");
		lines << tr("推荐截面：%1 mm × %2 mm")
					  .arg(m_last_b, 0, 'f', 0)
					  .arg(m_last_h, 0, 'f', 0);
		lines << tr("组合最不利截面：距左支座 %1 mm（约占跨长 %2%）")
					  .arg(criticalPos, 0, 'f', 0)
					  .arg(criticalRatio, 0, 'f', 1);
		lines << tr("恒载控制截面：距左支座 %1 mm")
					  .arg(deadPos, 0, 'f', 0);
		lines << tr("活载控制截面：距左支座 %1 mm")
					  .arg(livePos, 0, 'f', 0);
		lines << tr("人群均布荷载：%1 kN/m").arg(crowdLoadUsed, 0, 'f', 2);
		lines << tr("附加集中荷载：%1").arg(extraLoadText);
		lines << tr("荷载分项系数：γ_dead = %1，γ_live = %2，γ_crowd = %3")
				  .arg(gammaDeadUsed, 0, 'f', 2)
				  .arg(gammaLiveUsed, 0, 'f', 2)
				  .arg(gammaCrowdUsed, 0, 'f', 2);
		lines << tr("所需钢筋面积：%1 mm²")
					  .arg(requiredAs, 0, 'f', 2);
		lines << tr("推荐布置：%1 根 Φ%2（实际配筋面积：%3 mm²）")
					  .arg(barCount)
					  .arg(rebarDiaUsed, 0, 'f', 0)
					  .arg(m_last_As, 0, 'f', 2);
		lines << layoutInfo.arrangementLine;
		lines << layoutInfo.spacingLine;
		lines << tr("混凝土保护层厚度：%1 mm")
					  .arg(m_calculator.getConcreteCover(), 0, 'f', 1);
		const double maxMomentNmm = m_last_M * 1e6;
		const double capacityNmm = m_last_Mu * 1e6;
		lines << tr("最大弯矩：%1 kN·m（约 %2 N·mm）")
				  .arg(m_last_M, 0, 'f', 2)
				  .arg(numberLocale.toString(maxMomentNmm, 'f', 0));
		lines << tr("承载力：%1 kN·m（约 %2 N·mm）")
				  .arg(m_last_Mu, 0, 'f', 2)
				  .arg(numberLocale.toString(capacityNmm, 'f', 0));
		lines << tr("安全性：%1")
					  .arg(m_last_Mu >= m_last_M ? tr("满足") : tr("不满足！"));
		lines << tr("配筋率 ρ = %1 %%（ρ_min = %2 %% ，判定：%3）")
					  .arg(rho * 100.0, 0, 'f', 2)
					  .arg(rho_min * 100.0, 0, 'f', 2)
					  .arg(ratioStatus);
		lines << tr("截面相对受压区高度 ξ = %1（ξ_b = %2，判定：%3）")
					  .arg(xi, 0, 'f', 3)
					  .arg(xi_limit, 0, 'f', 3)
					  .arg(xiStatus);
		lines << tr("规范最小配筋：%1 mm²")
					  .arg(min_As, 0, 'f', 2);
		lines << tr("最大剪力：%1 kN")
  				  .arg(shearDemand, 0, 'f', 2);
		lines << tr("抗剪承载力：%1 kN（判定：%2）")
  				  .arg(shearCapacity, 0, 'f', 2)
  				  .arg(shearStatus);
		if (stirrupSpacing > 0.0) {
			lines << tr("建议箍筋：%1 根 Φ%2 @ %3 mm（rho_sv,min approx %4 x10^-3）")
						  .arg(stirrupLegs)
						  .arg(stirrupDia, 0, 'f', 0)
						  .arg(stirrupSpacing, 0, 'f', 0)
						  .arg(rho_sv_min * 1000.0, 0, 'f', 2);
		}
		lines << tr("混凝土材料费：%1 元")
					  .arg(concreteCost, 0, 'f', 2);
		lines << tr("钢筋材料费：%1 元（%2 吨 × %3 元/吨）")
					  .arg(steelCost, 0, 'f', 2)
					  .arg(steelWeightTon, 0, 'f', 3)
					  .arg(steelUnitPrice, 0, 'f', 2);
		lines << tr("钢筋绑扎人工费：%1 元（%2 根 × 500 元）")
					  .arg(laborCost, 0, 'f', 2)
					  .arg(barCount);
		lines << tr("总造价：%1 元")
					  .arg(totalCost, 0, 'f', 2);
		lines << tr("恒载弯矩表达式：M_g(x) = 0.5 * γ * b * h * x * (l - x)");
		lines << tr("集中荷载峰值弯矩：M_P,max(x) = P * x * (l - x) / l");
		if (!pointLoadWarning.isEmpty()) {
			lines << tr("提醒：%1").arg(pointLoadWarning);
		}

		const QString resultText = lines.join('\n');

		showStyledMessage(QMessageBox::Information,
						  tr("计算结果"),
						  resultText);
	} else {
		QStringList issues;
		if (!m_calculator.isMomentSatisfied()) {
			issues << tr("受弯承载力不足");
		}
		if (!m_calculator.isShearSatisfied()) {
			issues << tr("受剪承载力不足");
		}
		if (m_calculator.requiresSectionGrowth()) {
			issues << tr("需进一步放大截面尺寸或重新选择方案");
		}
		if (issues.isEmpty()) {
			issues << tr("计算未收敛或输入参数超出可选范围");
		}

		showStyledMessage(QMessageBox::Critical,
						  tr("计算失败"),
						  issues.join(tr("；")));
	}

	m_diagramWidget->update();
}

void QtDesignerWidget1::onModalCalculate()
{
	if (!m_hasResults) {
		showStyledMessage(QMessageBox::Information,
						  tr("提示"),
						  tr("请先完成一次静态计算后再查看行驶动画。"));
		return;
	}

	auto frames = m_calculator.generateDynamicSimulation();
	if (frames.empty()) {
		showStyledMessage(QMessageBox::Warning,
						  tr("无法生成"),
						  tr("当前参数下无法生成行驶动画，请检查跨径及荷载输入。"));
		return;
	}

	auto *dialog = new ModalAnimationDialog(std::move(frames), this);
	dialog->start();
}

void QtDesignerWidget1::onShowResults()
{
	if (!m_hasResults) {
		showStyledMessage(QMessageBox::Information,
						  tr("提示"),
						  tr("暂无可展示的结果。"));
		return;
	}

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
	const QLocale numberLocale;
	const double maxMomentNmm = m_calculator.getMaxBendingMoment() * 1e6;
	const double capacityNmm = m_calculator.getFlexuralCapacity() * 1e6;

	QString midText = tr(
		"组合最不利截面：距左支座 %1 mm（约占跨长 %2%）\n"
		"恒载控制截面：距左支座 %3 mm\n"
		"活载控制截面：距左支座 %4 mm\n"
		"恒载弯矩（MG）= %5 kN·m\n"
		"活载弯矩（MP）= %6 kN·m\n"
		"中性轴深度 x = %7 mm  ξ = %8\n"
		"有效高度 h₀ = %9 mm\n"
		"计算配筋面积 As(计算值) = %10 mm²\n"
		"规范最小配筋面积 As(最小值) = %11 mm²\n"
		"配筋率 ρ = %12 %%（ρ_min = %13 %% ，判定：%14）\n"
		"ξ_b = %15，判定：%16\n"
		"承载力 Mu = %17 kN·m")
		.arg(criticalPos, 0, 'f', 0)
		.arg(criticalRatio, 0, 'f', 1)
		.arg(deadPos, 0, 'f', 0)
		.arg(livePos, 0, 'f', 0)
		.arg(m_calculator.getDeadLoadMoment(), 0, 'f', 2)
		.arg(m_calculator.getLiveLoadMoment(), 0, 'f', 2)
		.arg(m_calculator.getNeutralAxisDepth(), 0, 'f', 2)
		.arg(m_calculator.getNeutralAxisRatio(), 0, 'f', 3)
		.arg(m_calculator.getEffectiveHeight(), 0, 'f', 2)
		.arg(m_calculator.getCalculatedAs(), 0, 'f', 2)
		.arg(m_calculator.getMinSteelArea(), 0, 'f', 2)
		.arg(rho * 100.0, 0, 'f', 2)
		.arg(rho_min * 100.0, 0, 'f', 2)
		.arg(ratioStatus)
		.arg(xi_limit, 0, 'f', 3)
		.arg(xiStatus)
		.arg(m_calculator.getFlexuralCapacity(), 0, 'f', 2);

	midText += tr(
		"\n人群均布荷载 q = %1 kN/m\n"
		"附加集中荷载：%2\n"
		"荷载分项系数：γ_dead = %3，γ_live = %4，γ_crowd = %5\n"
		"最大弯矩 M_max = %6 kN·m（约 %7 N·mm）\n"
		"承载力 Mu = %8 kN·m（约 %9 N·mm）")
				   .arg(crowdLoad, 0, 'f', 2)
				   .arg(extraLoadText)
				   .arg(gammaDeadUsed, 0, 'f', 2)
				   .arg(gammaLiveUsed, 0, 'f', 2)
				   .arg(gammaCrowdUsed, 0, 'f', 2)
				   .arg(m_calculator.getMaxBendingMoment(), 0, 'f', 2)
				   .arg(numberLocale.toString(maxMomentNmm, 'f', 0))
				   .arg(m_calculator.getFlexuralCapacity(), 0, 'f', 2)
				   .arg(numberLocale.toString(capacityNmm, 'f', 0));

	QStringList extra;
	extra << layoutInfo.arrangementLine;
	extra << layoutInfo.spacingLine;
	extra << tr("实际配筋面积 As = %1 mm²（%2 根 Φ%3）")
				  .arg(providedAs > 0.0 ? providedAs : requiredAs, 0, 'f', 2)
				  .arg(barCount)
				  .arg(rebarDiaUsed, 0, 'f', 0);
	extra << tr("混凝土保护层 c = %1 mm")
				  .arg(m_calculator.getConcreteCover(), 0, 'f', 1);
	extra << tr("人群均布荷载 q = %1 kN/m").arg(crowdLoad, 0, 'f', 2);
	extra << tr("附加集中荷载：%1").arg(extraLoadText);
	extra << tr("荷载分项系数：γ_dead = %1，γ_live = %2，γ_crowd = %3")
				  .arg(gammaDeadUsed, 0, 'f', 2)
				  .arg(gammaLiveUsed, 0, 'f', 2)
				  .arg(gammaCrowdUsed, 0, 'f', 2);
	extra << tr("M_max ≈ %1 N·mm，Mu ≈ %2 N·mm")
				  .arg(numberLocale.toString(maxMomentNmm, 'f', 0))
				  .arg(numberLocale.toString(capacityNmm, 'f', 0));
	if (!m_lastPointLoadWarning.isEmpty()) {
		extra << tr("提醒：%1").arg(m_lastPointLoadWarning);
	}
	extra << tr("混凝土材料费 = %1 元")
				  .arg(concreteCost, 0, 'f', 2);
	extra << tr("钢筋材料费 = %1 元（%2 吨 × %3 元/吨）")
				  .arg(steelCost, 0, 'f', 2)
				  .arg(steelWeightTon, 0, 'f', 3)
				  .arg(steelUnitPrice, 0, 'f', 2);
	extra << tr("钢筋绑扎人工费 = %1 元（%2 根 × 500 元）")
				  .arg(laborCost, 0, 'f', 2)
				  .arg(barCount);
	extra << tr("总造价 = %1 元")
				  .arg(totalCost, 0, 'f', 2);
	midText += '\n' + extra.join('\n');

	showStyledMessage(QMessageBox::Information,
					  tr("阶段性结果"),
					  midText);
}

