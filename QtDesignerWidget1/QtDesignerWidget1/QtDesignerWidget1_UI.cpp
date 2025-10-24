#include "QtDesignerWidget1.h"

#include "DiagramWidget.h"

#include <array>
#include <algorithm>
#include <cmath>

#include <QtCore/QByteArray>
#include <QtCore/QLatin1Char>
#include <QtCore/QRegularExpression>
#include <QtCore/QSignalBlocker>
#include <QtCore/QStringList>
#include <QtCore/QVariant>

#include <QtWidgets/QComboBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSizePolicy>
#include <QtWidgets/QStyle>
#include <QtWidgets/QVBoxLayout>

void QtDesignerWidget1::setupUI()
{
	setObjectName(QStringLiteral("rootWidget"));
	setStyleSheet(QStringLiteral(R"(
#rootWidget {
	background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #f5f7fb, stop:1 #edf1f9);
}
QMenuBar {
	background: transparent;
	border: none;
}
QGroupBox#formGroup {
	border: 1px solid rgba(74, 121, 255, 0.25);
	border-radius: 12px;
	padding: 14px 18px;
	background: rgba(255, 255, 255, 0.88);
}
QLabel#titleLabel {
	font-size: 20px;
	font-weight: 600;
	color: #2a365f;
}
QLabel#subtitleLabel {
	font-size: 12px;
	color: #66708c;
}
QLabel#diagramTitle {
	font-size: 18px;
	font-weight: 600;
	color: #2a365f;
}
QLabel#diagramSubtitle {
	font-size: 12px;
	color: #5c6789;
}
QFrame#controlCard {
	border-radius: 18px;
	background: rgba(255, 255, 255, 0.94);
	border: 1px solid rgba(74, 121, 255, 0.2);
}
QFrame#diagramCard {
	border-radius: 22px;
	background: rgba(255, 255, 255, 0.96);
	border: 1px solid rgba(74, 121, 255, 0.2);
}
QPushButton {
	border-radius: 10px;
	background: #4a79ff;
	color: white;
	font-weight: 600;
}
QPushButton[btnType="secondary"] {
	background: rgba(74, 121, 255, 0.08);
	color: #1f2a4d;
}
QLabel#hintLabel {
	color: #5c6789;
	font-size: 11px;
}
)"));

	m_mainLayout = new QHBoxLayout(this);
	m_mainLayout->setContentsMargins(30, 24, 30, 24);
	m_mainLayout->setSpacing(28);

	m_leftWidget = new QWidget(this);
	m_leftLayout = new QVBoxLayout(m_leftWidget);
	m_leftLayout->setContentsMargins(0, 0, 0, 0);
	m_leftLayout->setSpacing(14);

	setupMenuBar();

	m_titleLabel = new QLabel(tr("截面参数输入"), m_leftWidget);
	m_titleLabel->setObjectName(QStringLiteral("titleLabel"));
	m_subtitleLabel = new QLabel(tr("输入跨径、荷载及材料常数，自动得到截面与配筋建议"), m_leftWidget);
	m_subtitleLabel->setObjectName(QStringLiteral("subtitleLabel"));
	m_subtitleLabel->setWordWrap(true);

	m_controlCard = new QFrame(m_leftWidget);
	m_controlCard->setObjectName(QStringLiteral("controlCard"));
	m_cardLayout = new QVBoxLayout(m_controlCard);
	m_cardLayout->setSpacing(18);
	m_cardLayout->setContentsMargins(20, 22, 20, 22);

	setupInputSection();
	setupButtonSection();

	m_leftLayout->addWidget(m_menuBar);
	m_leftLayout->addWidget(m_titleLabel);
	m_leftLayout->addWidget(m_subtitleLabel);
	auto *controlScroll = new QScrollArea(m_leftWidget);
	controlScroll->setFrameShape(QFrame::NoFrame);
	controlScroll->setWidgetResizable(true);
	controlScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	controlScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	controlScroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
	controlScroll->setWidget(m_controlCard);

	m_leftLayout->addWidget(controlScroll, 1);
	m_leftLayout->addStretch();

	m_mainLayout->addWidget(m_leftWidget, 3);

	setupDiagramSection();
}

void QtDesignerWidget1::setupMenuBar()
{
	m_menuBar = new QMenuBar(m_leftWidget);
	m_menuBar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	auto *fileMenu = m_menuBar->addMenu(tr("文件"));
	fileMenu->addAction(tr("导出报告"), this, &QtDesignerWidget1::onGenerateReport);
	auto *helpMenu = m_menuBar->addMenu(tr("帮助"));
	helpMenu->addAction(tr("关于"), this, [this]() {
		showStyledMessage(QMessageBox::Information,
						  tr("关于"),
						  tr("桥梁截面设计平台\n版本 1.0"));
	});
}

void QtDesignerWidget1::setupInputSection()
{
	m_geomGroup = new QGroupBox(tr("几何参数"), m_controlCard);
	m_geomGroup->setObjectName(QStringLiteral("formGroup"));
	m_geomForm = new QFormLayout(m_geomGroup);
	m_geomForm->setSpacing(12);
	m_geomForm->setHorizontalSpacing(18);
	m_geomForm->setLabelAlignment(Qt::AlignLeft);

	auto makePresetRow = [&](QLineEdit *lineEdit, QComboBox *&combo, QWidget *parent) {
		auto *container = new QWidget(parent);
		auto *layout = new QHBoxLayout(container);
		layout->setContentsMargins(0, 0, 0, 0);
		layout->setSpacing(8);
		layout->addWidget(lineEdit, 1);
		combo = new QComboBox(container);
		combo->setMinimumHeight(34);
		combo->setFixedWidth(132);
		combo->addItem(tr("自定义"));
		layout->addWidget(combo);
		return container;
	};

	m_spanLineEdit = new QLineEdit(m_geomGroup);
	m_spanLineEdit->setPlaceholderText(tr("跨径 (mm)"));
	m_spanLineEdit->setText(QStringLiteral("20000"));
	m_spanLineEdit->setMinimumHeight(34);
	QWidget *spanRow = makePresetRow(m_spanLineEdit, m_spanPresetCombo, m_geomGroup);
	m_spanPresetCombo->setToolTip(tr("典型桥跨：10/15/18/20/22/25/28/30 m"));
	const QList<int> spanOptions = {10000, 15000, 18000, 20000, 22000, 25000, 28000, 30000};
	for (int value : spanOptions) {
		const double meters = static_cast<double>(value) / 1000.0;
		m_spanPresetCombo->addItem(tr("%1 m").arg(meters, 0, 'f', meters == static_cast<int>(meters) ? 0 : 1), value);
	}
	connect(m_spanPresetCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
		const QVariant data = m_spanPresetCombo->itemData(index);
		if (data.isValid()) {
			m_spanLineEdit->setText(QString::number(data.toInt()));
		}
	});
	const int defaultSpanIndex = m_spanPresetCombo->findData(20000);
	if (defaultSpanIndex >= 0) {
		m_spanPresetCombo->setCurrentIndex(defaultSpanIndex);
	}
	m_geomForm->addRow(tr("跨径 (mm)"), spanRow);

	m_coverLineEdit = new QLineEdit(m_geomGroup);
	m_coverLineEdit->setPlaceholderText(tr("保护层厚度 (mm)"));
	m_coverLineEdit->setText(QStringLiteral("30"));
	m_coverLineEdit->setMinimumHeight(34);
	m_geomForm->addRow(tr("保护层厚度 (mm)"), m_coverLineEdit);
	m_geomGroup->setLayout(m_geomForm);
	m_cardLayout->addWidget(m_geomGroup);

	m_loadGroup = new QGroupBox(tr("荷载参数"), m_controlCard);
	m_loadGroup->setObjectName(QStringLiteral("formGroup"));
	m_loadForm = new QFormLayout(m_loadGroup);
	m_loadForm->setSpacing(12);
	m_loadForm->setHorizontalSpacing(18);
	m_loadForm->setLabelAlignment(Qt::AlignLeft);

	m_loadLineEdit = new QLineEdit(m_loadGroup);
	m_loadLineEdit->setPlaceholderText(tr("荷载 (kN)"));
	m_loadLineEdit->setText(QStringLiteral("150"));
	m_loadLineEdit->setMinimumHeight(34);
	QWidget *loadRow = makePresetRow(m_loadLineEdit, m_loadPresetCombo, m_loadGroup);
	m_loadPresetCombo->setToolTip(tr("典型车辆轴重：100~400 kN"));
	const QList<int> loadOptions = {100, 150, 200, 250, 300, 350, 400};
	for (int value : loadOptions) {
		m_loadPresetCombo->addItem(tr("%1 kN").arg(value), value);
	}
	connect(m_loadPresetCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
		const QVariant data = m_loadPresetCombo->itemData(index);
		if (data.isValid()) {
			m_loadLineEdit->setText(QString::number(data.toInt()));
		}
	});
	const int defaultLoadIndex = m_loadPresetCombo->findData(150);
	if (defaultLoadIndex >= 0) {
		m_loadPresetCombo->setCurrentIndex(defaultLoadIndex);
	}
	m_loadForm->addRow(tr("荷载 (kN)"), loadRow);

	m_distanceLineEdit = new QLineEdit(m_loadGroup);
	m_distanceLineEdit->setPlaceholderText(tr("作用间距 (m)"));
	m_distanceLineEdit->setText(QStringLiteral("3"));
	m_distanceLineEdit->setMinimumHeight(34);
	QWidget *distanceRow = makePresetRow(m_distanceLineEdit, m_distancePresetCombo, m_loadGroup);
	m_distancePresetCombo->setToolTip(tr("典型后轴轮距：2.0~4.0 m"));
	const QList<double> distanceOptions = {2.0, 2.5, 3.0, 3.5, 4.0};
	for (double value : distanceOptions) {
		m_distancePresetCombo->addItem(tr("%1 m").arg(value, 0, 'f', value == std::floor(value) ? 0 : 1), value);
	}
	connect(m_distancePresetCombo, &QComboBox::currentIndexChanged, this, [this](int index) {
		const QVariant data = m_distancePresetCombo->itemData(index);
		if (data.isValid()) {
			m_distanceLineEdit->setText(QString::number(data.toDouble(), 'f', (data.toDouble() == std::floor(data.toDouble())) ? 0 : 1));
		}
	});
	const int defaultDistanceIndex = m_distancePresetCombo->findData(3.0);
	if (defaultDistanceIndex >= 0) {
		m_distancePresetCombo->setCurrentIndex(defaultDistanceIndex);
	}
	m_loadForm->addRow(tr("作用间距 (m)"), distanceRow);

	m_rebarDiaCombo = new QComboBox(m_loadGroup);
	m_rebarDiaCombo->setMinimumHeight(34);

	const QList<double> rebarOptions = {10.0, 12.0, 14.0, 16.0, 18.0, 20.0, 22.0, 25.0, 28.0};
	for (double value : rebarOptions) {
		const bool isInteger = std::floor(value) == value;
		m_rebarDiaCombo->addItem(tr("Φ%1").arg(value, 0, 'f', isInteger ? 0 : 1), value);
	}
	const QString customLabel = tr("自定义...");
	m_rebarDiaCombo->addItem(customLabel);
	const int defaultDiaIndex = m_rebarDiaCombo->findData(18.0);
	if (defaultDiaIndex >= 0) {
		m_rebarDiaCombo->setCurrentIndex(defaultDiaIndex);
	}

	connect(m_rebarDiaCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, customLabel](int index) {
		if (!m_rebarDiaCombo) return;
		if (index < 0) return;
		const bool isCustomRow = (m_rebarDiaCombo->itemText(index) == customLabel) && !m_rebarDiaCombo->itemData(index).isValid();
		if (!isCustomRow) return;

		bool ok = false;
		const double customValue = QInputDialog::getDouble(
			this,
			tr("自定义钢筋直径"),
			tr("请输入钢筋直径 (mm)，范围 10~40："),
			18.0,
			10.0,
			40.0,
			1,
			&ok);

		if (!ok) {
			const int fallback = m_rebarDiaCombo->findData(18.0);
			if (fallback >= 0) {
				QSignalBlocker blocker(m_rebarDiaCombo);
				m_rebarDiaCombo->setCurrentIndex(fallback);
			}
			return;
		}

		const bool isInteger = std::floor(customValue) == customValue;
		const QString display = tr("Φ%1 (自定义)").arg(customValue, 0, 'f', isInteger ? 0 : 1);

		int existing = m_rebarDiaCombo->findData(customValue);
		if (existing >= 0) {
			QSignalBlocker blocker(m_rebarDiaCombo);
			m_rebarDiaCombo->setCurrentIndex(existing);
			return;
		}

		const int insertPos = m_rebarDiaCombo->count() - 1;
		m_rebarDiaCombo->insertItem(insertPos, display, customValue);
		{
			QSignalBlocker blocker(m_rebarDiaCombo);
			m_rebarDiaCombo->setCurrentIndex(insertPos);
		}
	});

	m_loadForm->addRow(tr("钢筋直径 (mm)"), m_rebarDiaCombo);

	m_crowdLineEdit = new QLineEdit(m_loadGroup);
	m_crowdLineEdit->setPlaceholderText(tr("人群均布荷载 (kN/m)"));
	m_crowdLineEdit->setText(QStringLiteral("0"));
	m_crowdLineEdit->setMinimumHeight(34);
	m_loadForm->addRow(tr("人群荷载 q (kN/m)"), m_crowdLineEdit);

	m_pointLoadsLineEdit = new QLineEdit(m_loadGroup);
	m_pointLoadsLineEdit->setPlaceholderText(tr("附加集中荷载，示例：120@5;80@12 (kN@m)"));
	m_pointLoadsLineEdit->setMinimumHeight(34);
	m_loadForm->addRow(tr("附加集中荷载"), m_pointLoadsLineEdit);

	auto makeFactorField = [&](QLineEdit *&field, double value) {
		field = new QLineEdit(m_loadGroup);
		field->setMinimumHeight(34);
		field->setText(QString::number(value, 'f', 2));
		field->setPlaceholderText(tr("请输入系数"));
		return field;
	};

	makeFactorField(m_deadFactorLineEdit, m_calculator.getDeadFactor());
	m_loadForm->addRow(tr("γ_dead"), m_deadFactorLineEdit);

	makeFactorField(m_liveFactorLineEdit, m_calculator.getLiveFactor());
	m_loadForm->addRow(tr("γ_live"), m_liveFactorLineEdit);

	makeFactorField(m_crowdFactorLineEdit, m_calculator.getCrowdFactor());
	m_loadForm->addRow(tr("γ_crowd"), m_crowdFactorLineEdit);

	m_loadGroup->setLayout(m_loadForm);
	m_cardLayout->addWidget(m_loadGroup);

	const auto material = m_calculator.getMaterialSettings();
	m_materialGroup = new QGroupBox(tr("材料参数"), m_controlCard);
	m_materialGroup->setObjectName(QStringLiteral("formGroup"));
	m_materialForm = new QFormLayout(m_materialGroup);
	m_materialForm->setSpacing(12);
	m_materialForm->setHorizontalSpacing(18);
	m_materialForm->setLabelAlignment(Qt::AlignLeft);

	auto makeField = [&](QLineEdit *&field, double value, const QString &placeholder) {
		field = new QLineEdit(m_materialGroup);
		field->setPlaceholderText(placeholder);
		field->setText(QString::number(value, 'f', 2));
		field->setMinimumHeight(34);
		return field;
	};

	makeField(m_fcLineEdit, material.fc, tr("混凝土抗压强度 f_c (MPa)"));
	m_materialForm->addRow(tr("f_c (MPa)"), m_fcLineEdit);

	makeField(m_ftLineEdit, material.ft, tr("混凝土抗拉强度 f_t (MPa)"));
	m_materialForm->addRow(tr("f_t (MPa)"), m_ftLineEdit);

	makeField(m_fyLineEdit, material.fy, tr("钢筋屈服强度 f_y (MPa)"));
	m_materialForm->addRow(tr("f_y (MPa)"), m_fyLineEdit);

	makeField(m_alpha1LineEdit, material.alpha1, tr("α₁ 系数"));
	m_materialForm->addRow(tr("α₁"), m_alpha1LineEdit);

	makeField(m_densityLineEdit, material.concreteDensity, tr("混凝土重度 γ (kN/m³)"));
	m_materialForm->addRow(tr("γ (kN/m³)"), m_densityLineEdit);

	m_materialGroup->setLayout(m_materialForm);
	m_cardLayout->addWidget(m_materialGroup);

	m_hintLabel = new QLabel(tr("小提示：可通过下拉选项快速套用课程典型跨径/荷载/轮距，附加集中荷载填写格式为 100@5;80@12（单位：kN@m）。调整参数后点击“静力计算”刷新示意图。"), m_controlCard);
	m_hintLabel->setObjectName(QStringLiteral("hintLabel"));
	m_hintLabel->setWordWrap(true);
	m_cardLayout->addWidget(m_hintLabel);
}

void QtDesignerWidget1::setupDiagramSection()
{
	m_rightPanel = new QFrame(this);
	m_rightPanel->setObjectName(QStringLiteral("diagramCard"));
	m_rightPanel->setFrameShape(QFrame::NoFrame);

	m_rightLayout = new QVBoxLayout(m_rightPanel);
	m_rightLayout->setSpacing(18);
	m_rightLayout->setContentsMargins(30, 28, 30, 28);

	m_diagramTitle = new QLabel(tr("截面预览"), m_rightPanel);
	m_diagramTitle->setObjectName(QStringLiteral("diagramTitle"));

	m_diagramSubtitle = new QLabel(tr("完成计算后，会在这里展示截面尺寸、配筋与比例信息"), m_rightPanel);
	m_diagramSubtitle->setObjectName(QStringLiteral("diagramSubtitle"));
	m_diagramSubtitle->setWordWrap(true);

	m_diagramWidget = new DiagramWidget(this, m_rightPanel);
	m_diagramWidget->setObjectName(QStringLiteral("diagramWidget"));
	m_diagramWidget->setMinimumSize(320, 480);
	m_diagramWidget->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);

	m_rightLayout->addWidget(m_diagramTitle);
	m_rightLayout->addWidget(m_diagramSubtitle);
	m_rightLayout->addWidget(m_diagramWidget, 1);

	m_mainLayout->addWidget(m_rightPanel, 4);
}

void QtDesignerWidget1::setupButtonSection()
{
	auto *buttonContainer = new QWidget(m_controlCard);
	m_buttonLayout = new QGridLayout(buttonContainer);
	m_buttonLayout->setSpacing(14);
	m_buttonLayout->setContentsMargins(0, 12, 0, 0);

	m_transmitButton = new QPushButton(tr("传递参数"), buttonContainer);
	m_staticButton = new QPushButton(tr("静力计算"), buttonContainer);
	m_modalButton = new QPushButton(tr("模态计算"), buttonContainer);
	m_showButton = new QPushButton(tr("查看结果"), buttonContainer);
	m_reportButton = new QPushButton(tr("生成报告"), buttonContainer);

	const std::array<QPushButton *, 5> buttons{m_transmitButton, m_staticButton, m_modalButton,
											   m_showButton, m_reportButton};
	for (auto *btn : buttons) {
		btn->setMinimumHeight(44);
		btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	}

	m_transmitButton->setProperty("btnType", QByteArrayLiteral("secondary"));
	m_modalButton->setProperty("btnType", QByteArrayLiteral("secondary"));
	m_showButton->setProperty("btnType", QByteArrayLiteral("secondary"));

	m_buttonLayout->addWidget(m_transmitButton, 0, 0);
	m_buttonLayout->addWidget(m_staticButton, 0, 1);
	m_buttonLayout->addWidget(m_modalButton, 0, 2);
	m_buttonLayout->addWidget(m_showButton, 1, 0, 1, 2);
	m_buttonLayout->addWidget(m_reportButton, 1, 2);
	m_buttonLayout->setColumnStretch(0, 1);
	m_buttonLayout->setColumnStretch(1, 1);
	m_buttonLayout->setColumnStretch(2, 1);

	m_cardLayout->addWidget(buttonContainer);

	connect(m_transmitButton, &QPushButton::clicked, this, &QtDesignerWidget1::onTransmitParams);
	connect(m_staticButton, &QPushButton::clicked, this, &QtDesignerWidget1::onStaticCalculate);
	connect(m_modalButton, &QPushButton::clicked, this, &QtDesignerWidget1::onModalCalculate);
	connect(m_showButton, &QPushButton::clicked, this, &QtDesignerWidget1::onShowResults);
	connect(m_reportButton, &QPushButton::clicked, this, &QtDesignerWidget1::onGenerateReport);
}

QMessageBox::StandardButton QtDesignerWidget1::showStyledMessage(
	QMessageBox::Icon icon,
	const QString &title,
	const QString &text,
	QMessageBox::StandardButtons buttons,
	QMessageBox::StandardButton defaultButton)
{
	QMessageBox box(icon, title, text, QMessageBox::NoButton, this);
	box.setStandardButtons(buttons);
	box.setDefaultButton(defaultButton);
	box.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
	box.setTextFormat(Qt::PlainText);

	box.setStyleSheet(QStringLiteral(
		"QMessageBox { background-color: #f6f8ff; border-radius: 18px; }"
		"QMessageBox QLabel { color: #2a365f; font-size: 13px; line-height: 1.4; }"
		"QLabel#qt_msgbox_label { padding: 6px 4px; }"
		"QPushButton {"
		"    border: none;"
		"    border-radius: 18px;"
		"    padding: 8px 20px;"
		"    min-width: 88px;"
		"    font-weight: 600;"
		"    background-color: #4a79ff;"
		"    color: #ffffff;"
		"}"
		"QPushButton:hover { background-color: #5c88ff; }"
		"QPushButton:pressed { background-color: #365de0; }"
		"QPushButton:default { background-color: #325bea; }"
		"QPushButton[btnRole=secondary] {"
		"    background-color: rgba(74, 121, 255, 0.12);"
		"    color: #1f2a4d;"
		"}"
		"QPushButton[btnRole=secondary]:hover { background-color: rgba(74, 121, 255, 0.24); }"
		"QPushButton[btnRole=secondary]:pressed { background-color: rgba(74, 121, 255, 0.32); }"
	));

	const auto buttonsList = box.buttons();
	for (auto *btn : buttonsList) {
		const auto role = box.buttonRole(btn);
		if (role == QMessageBox::RejectRole || role == QMessageBox::DestructiveRole) {
			btn->setProperty("btnRole", QByteArrayLiteral("secondary"));
		}
	}

	for (auto *btn : buttonsList) {
		btn->style()->unpolish(btn);
		btn->style()->polish(btn);
		btn->update();
	}

	return static_cast<QMessageBox::StandardButton>(box.exec());
}

QtDesignerWidget1::RebarLayoutInfo QtDesignerWidget1::collectRebarLayoutInfo() const
{
	RebarLayoutInfo info;
	const auto &distribution = m_calculator.getBarsPerRow();
	const auto &rowSpacings = m_calculator.getRowClearSpacings();
	const auto &rowCenters = m_calculator.getRowCentroidOffsets();
	const bool spacingOk = m_calculator.isClearSpacingSatisfied();
	const double horizontalRequirement = m_calculator.getRequiredHorizontalClearSpacing();
	const double actualMinSpacing = m_calculator.getActualMinHorizontalClearSpacing();
	const double verticalRequirement = m_calculator.getRequiredVerticalClearSpacing();
	const double diameter = m_calculator.getRebarDiameter();

	info.spacingSatisfied = spacingOk;
	info.actualMinSpacing = actualMinSpacing;
	info.requiredSpacing = horizontalRequirement;
	info.statusLabel = spacingOk ? tr("满足") : tr("不满足！");

	QStringList rowText;
	for (int i = 0; i < distribution.size(); ++i) {
		const int bars = distribution[i];
		if (bars <= 0) continue;
		if (distribution.size() == 1) {
			rowText << tr("%1 根").arg(bars);
		} else {
			rowText << tr("第%1排 %2 根").arg(i + 1).arg(bars);
		}
	}
	if (!rowText.isEmpty()) {
		info.arrangementLine = tr("排布详情：%1").arg(rowText.join(tr("，")));
	} else {
		info.arrangementLine = tr("排布详情：--");
	}

	QStringList spacingTexts;
	if (distribution.size() == rowSpacings.size()) {
		for (int i = 0; i < distribution.size(); ++i) {
			const int bars = distribution[i];
			if (bars <= 1) continue;
			spacingTexts << tr("第%1排净距约 %2 mm").arg(i + 1).arg(rowSpacings[i], 0, 'f', 1);
		}
	}

	double verticalClear = 0.0;
	if (rowCenters.size() > 1) {
		verticalClear = (rowCenters[1] - rowCenters[0]) - diameter;
		if (verticalClear < 0.0) verticalClear = 0.0;
	}

	QString spacingLine = tr("钢筋净距判定：%1（最小水平净距 %2 mm，规范要求 ≥ %3 mm）")
							  .arg(info.statusLabel)
							  .arg(actualMinSpacing, 0, 'f', 1)
							  .arg(horizontalRequirement, 0, 'f', 1);
	if (!spacingTexts.isEmpty()) {
		spacingLine += tr("；%1").arg(spacingTexts.join(tr("，")));
	}
	if (rowCenters.size() > 1) {
		spacingLine += tr("；竖向排距约 %1 mm（要求 ≥ %2 mm）")
						   .arg(verticalClear > 0.0 ? verticalClear : verticalRequirement, 0, 'f', 1)
						   .arg(verticalRequirement, 0, 'f', 1);
	}
	if (!spacingOk) {
		spacingLine += tr("，请调整截面或配筋以满足规范净距。");
	}
	if (!spacingLine.endsWith(QStringLiteral("。"))) {
		spacingLine.append(QStringLiteral("。"));
	}
	info.spacingLine = spacingLine;

	return info;
}
