#include "ModalAnimationDialog.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <utility>
#include <vector>

#include <QtCore/QEventLoop>
#include <QtCore/QObject>
#include <QtCore/QPointF>
#include <QtCore/QString>
#include <QtGui/QColor>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QPolygonF>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWidget>

class ModalAnimationCanvas : public QWidget
{
public:
	explicit ModalAnimationCanvas(QWidget *parent = nullptr)
		: QWidget(parent)
	{
		setMinimumSize(640, 360);
	}

	struct SnapshotSample {
		double ratio{0.0};
		double deflection_mm{0.0};
		double totalMoment_kNm{0.0};
		double factoredMoment_kNm{0.0};
	};

	struct Snapshot {
		std::vector<SnapshotSample> samples;
		double span_m{0.0};
		double vehicleFront_m{0.0};
		double vehicleRear_m{0.0};
		double vehicleCenter_m{0.0};
		double vehicleFrontDeflection_mm{0.0};
		double vehicleRearDeflection_mm{0.0};
		double vehicleCenterDeflection_mm{0.0};
		double peakMoment_kNm{0.0};
		double peakFactoredMoment_kNm{0.0};
		double peakDeflection_mm{0.0};
		bool wheelsOnSpan{false};
		double progress{0.0};
	};

	void setSimulationFrames(std::vector<BridgeCalculator::DynamicFrameResult> frames)
	{
		m_frames = std::move(frames);
		m_spanMeters = 0.0;
		m_globalMomentAbs = 0.0;
		m_globalFactoredAbs = 0.0;
		m_globalDeflectionAbs = 0.0;
		m_vehicleMinPosition = 0.0;
		m_vehicleMaxPosition = 0.0;
		m_vehicleDisplayMinRatio = -0.12;
		m_vehicleDisplayMaxRatio = 1.12;

		bool firstVehicleSample = true;

		for (const auto &frame : m_frames) {
			if (!frame.samples.empty()) {
				m_spanMeters = std::max(m_spanMeters, frame.samples.back().position_m);
				m_globalMomentAbs = std::max(m_globalMomentAbs, frame.maxMomentAbs_kNm);
				m_globalFactoredAbs = std::max(m_globalFactoredAbs, frame.maxFactoredAbs_kNm);
				m_globalDeflectionAbs = std::max(m_globalDeflectionAbs, frame.maxDeflectionAbs_mm);
			}

			const double frameMin = std::min(frame.vehicleFront_m, frame.vehicleRear_m);
			const double frameMax = std::max(frame.vehicleFront_m, frame.vehicleRear_m);
			if (firstVehicleSample) {
				m_vehicleMinPosition = frameMin;
				m_vehicleMaxPosition = frameMax;
				firstVehicleSample = false;
			} else {
				m_vehicleMinPosition = std::min(m_vehicleMinPosition, frameMin);
				m_vehicleMaxPosition = std::max(m_vehicleMaxPosition, frameMax);
			}
		}

		if (m_spanMeters <= 0.0) {
			m_spanMeters = 1.0;
		}
		if (m_globalMomentAbs <= 0.0) {
			m_globalMomentAbs = 1.0;
		}
		if (m_globalFactoredAbs <= 0.0) {
			m_globalFactoredAbs = m_globalMomentAbs;
		}
		if (m_globalDeflectionAbs <= 0.0) {
			m_globalDeflectionAbs = 1.0;
		}

		const double defaultMargin = std::max(m_spanMeters * 0.08, 1.0);
		if (firstVehicleSample) {
			m_vehicleMinPosition = -defaultMargin;
			m_vehicleMaxPosition = m_spanMeters + defaultMargin;
		} else {
			m_vehicleMinPosition = std::min(m_vehicleMinPosition, -defaultMargin);
			m_vehicleMaxPosition = std::max(m_vehicleMaxPosition, m_spanMeters + defaultMargin);
		}

		if (m_spanMeters > 1e-6) {
			m_vehicleDisplayMinRatio = m_vehicleMinPosition / m_spanMeters;
			m_vehicleDisplayMaxRatio = m_vehicleMaxPosition / m_spanMeters;
		} else {
			m_vehicleDisplayMinRatio = -0.2;
			m_vehicleDisplayMaxRatio = 1.2;
		}

		setProgress(0.0);
	}

	void setProgress(double progress)
	{
		m_progress = std::clamp(progress, 0.0, 1.0);
		m_latestSnapshot = computeSnapshot(m_progress);
		update();
	}

	const Snapshot &latestSnapshot() const
	{
		return m_latestSnapshot;
	}

	double factoredEnvelopeMax() const { return m_globalFactoredAbs; }
	double deflectionEnvelopeMax() const { return m_globalDeflectionAbs; }

protected:
	void paintEvent(QPaintEvent *event) override
	{
		QWidget::paintEvent(event);

		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing, true);

		painter.fillRect(rect(), QColor(236, 240, 252));
		QRectF skyBand = rect().adjusted(0, 0, 0, -rect().height() * 0.55);
		painter.fillRect(skyBand, QColor(255, 255, 255, 65));

		const QRectF outer = rect().adjusted(24, 20, -24, -24);
		const double legendWidth = 196.0;
		const double bottomCaption = 76.0;
		const double heatPanelGap = 28.0;

		QRectF legendRect(outer.right() - legendWidth, outer.top(), legendWidth, 236.0);

		const double availableHeight = outer.height() - bottomCaption;
		double stagePanelHeight = std::clamp(availableHeight * 0.62, 220.0, availableHeight - 150.0);
		double heatPanelHeight = availableHeight - stagePanelHeight - heatPanelGap;
		if (heatPanelHeight < 140.0) {
			heatPanelHeight = 140.0;
			stagePanelHeight = std::max(150.0, availableHeight - heatPanelGap - heatPanelHeight);
		}

		QRectF stagePanel(outer.left(), outer.top(), outer.width() - legendWidth - 22.0, stagePanelHeight);
		QRectF heatPanel(stagePanel.left(), stagePanel.bottom() + heatPanelGap, stagePanel.width(), heatPanelHeight);

		painter.setPen(Qt::NoPen);
		QPainterPath stageShadow;
		stageShadow.addRoundedRect(stagePanel.translated(6.0, 8.0), 32, 32);
		painter.fillPath(stageShadow, QColor(37, 58, 115, 30));

		QPainterPath stagePanelPath;
		stagePanelPath.addRoundedRect(stagePanel, 32, 32);
		painter.fillPath(stagePanelPath, QColor(255, 255, 255, 240));
		painter.setPen(QPen(QColor(142, 156, 205, 110), 1.2));
		painter.drawPath(stagePanelPath);

		painter.setPen(Qt::NoPen);
		QPainterPath heatShadow;
		heatShadow.addRoundedRect(heatPanel.translated(6.0, 8.0), 28, 28);
		painter.fillPath(heatShadow, QColor(37, 58, 115, 24));

		QPainterPath heatPanelPath;
		heatPanelPath.addRoundedRect(heatPanel, 28, 28);
		painter.fillPath(heatPanelPath, QColor(255, 255, 255, 235));
		painter.setPen(QPen(QColor(142, 156, 205, 105), 1.2));
		painter.drawPath(heatPanelPath);

		QRectF stageRect = stagePanel.adjusted(32.0, 32.0, -32.0, -68.0);

		painter.setPen(Qt::NoPen);
		QPainterPath legendShadow;
		legendShadow.addRoundedRect(legendRect.translated(4.0, 6.0), 20, 20);
		painter.fillPath(legendShadow, QColor(37, 58, 115, 25));

		QPainterPath legendPath;
		legendPath.addRoundedRect(legendRect, 20, 20);
		painter.fillPath(legendPath, QColor(255, 255, 255, 235));
		painter.setPen(QPen(QColor(142, 156, 205, 110), 1.0));
		painter.drawPath(legendPath);

		painter.setPen(QColor(64, 82, 140));
		painter.setFont(QFont(painter.font().family(), painter.font().pointSize() + 1));
		QRectF stageCaption(stagePanel.left() + 12.0,
							stagePanel.bottom() - 34.0,
							stagePanel.width() - 24.0,
							26.0);
		painter.drawText(stageCaption,
						 Qt::AlignCenter,
						 QObject::tr("桥梁受力与挠度实时示意"));

		const std::array<std::pair<QColor, QString>, 5> legendEntries{{
			{QColor(0x4A, 0xC7, 0x72), QObject::tr("0~20%% Mu_max")},
			{QColor(0x3F, 0x7E, 0xFF), QObject::tr("20~40%% Mu_max")},
			{QColor(0xF6, 0xA8, 0x63), QObject::tr("40~60%% Mu_max")},
			{QColor(0xF1, 0x6C, 0x33), QObject::tr("60~80%% Mu_max")},
			{QColor(0xDE, 0x36, 0x2F), QObject::tr(">=80%% Mu_max")}
		}};

		painter.setFont(QFont(painter.font().family(), painter.font().pointSize()));
		painter.drawText(QRectF(legendRect.left(), legendRect.top() + 14, legendRect.width(), 22),
						 Qt::AlignHCenter | Qt::AlignTop,
						 QObject::tr("组合弯矩占比"));

		double legendY = legendRect.top() + 46;
		for (const auto &entry : legendEntries) {
			QRectF swatch(legendRect.left() + 20, legendY, 30, 18);
			painter.setBrush(entry.first);
			painter.setPen(Qt::NoPen);
			painter.drawRoundedRect(swatch, 6, 6);
			painter.setPen(QColor(45, 58, 92));
			painter.drawText(QRectF(swatch.right() + 12, legendY - 2, legendRect.width() - 70, 22),
							 Qt::AlignVCenter | Qt::AlignLeft,
							 entry.second);
			legendY += 32;
		}

		const auto colorForRatio = [&](double ratio) {
			if (ratio >= 0.8) return legendEntries[4].first;
			if (ratio >= 0.6) return legendEntries[3].first;
			if (ratio >= 0.4) return legendEntries[2].first;
			if (ratio >= 0.2) return legendEntries[1].first;
			return legendEntries[0].first;
		};

		const double beamThickness = 52.0;
		const double beamBaseY = stageRect.top() + stageRect.height() * 0.38;
		const double deflectionScale = (m_globalDeflectionAbs > 1e-6)
			? (stageRect.height() * 0.25 / m_globalDeflectionAbs)
			: 0.0;

		const QRectF heatRect = heatPanel.adjusted(28.0, 26.0, -28.0, -78.0);
		painter.setPen(Qt::NoPen);
		QPainterPath heatPath;
		heatPath.addRoundedRect(heatRect, 20, 20);
		painter.fillPath(heatPath, QColor(230, 235, 251));

		if (!m_latestSnapshot.samples.empty()) {
			const auto &samples = m_latestSnapshot.samples;
			const int segmentCount = static_cast<int>(samples.size()) - 1;

			if (segmentCount > 0) {
				for (int i = 0; i < segmentCount; ++i) {
					const double ratioLeft = samples[i].ratio;
					const double ratioRight = samples[i + 1].ratio;
					const double xLeft = stageRect.left() + ratioLeft * stageRect.width();
					const double xRight = stageRect.left() + ratioRight * stageRect.width();
					const double defLeft = -samples[i].deflection_mm * deflectionScale;
					const double defRight = -samples[i + 1].deflection_mm * deflectionScale;

					const double factoredLeft = std::abs(samples[i].factoredMoment_kNm);
					const double factoredRight = std::abs(samples[i + 1].factoredMoment_kNm);
					const double ratio = (m_globalFactoredAbs > 1e-6)
						? 0.5 * (factoredLeft + factoredRight) / m_globalFactoredAbs
						: 0.0;

					QPolygonF quad;
					quad << QPointF(xLeft, beamBaseY + defLeft - beamThickness / 2.0)
						 << QPointF(xLeft, beamBaseY + defLeft + beamThickness / 2.0)
						 << QPointF(xRight, beamBaseY + defRight + beamThickness / 2.0)
						 << QPointF(xRight, beamBaseY + defRight - beamThickness / 2.0);

					QColor segmentColor = colorForRatio(ratio);
					segmentColor.setAlpha(235);
					painter.setBrush(segmentColor);
					painter.setPen(Qt::NoPen);
					painter.drawPolygon(quad);
				}
			}

			if (segmentCount > 0) {
				QPainterPath highlight;
				const double topStart = beamBaseY - samples.front().deflection_mm * deflectionScale - beamThickness / 2.0;
				highlight.moveTo(stageRect.left(), topStart);
				for (const auto &sample : samples) {
					const double x = stageRect.left() + sample.ratio * stageRect.width();
					const double offset = -sample.deflection_mm * deflectionScale - beamThickness / 2.0;
					highlight.lineTo(x, beamBaseY + offset);
				}
				const double highlightDepth = 10.0;
				highlight.lineTo(stageRect.right(), beamBaseY - samples.back().deflection_mm * deflectionScale - beamThickness / 2.0 + highlightDepth);
				highlight.lineTo(stageRect.left(), topStart + highlightDepth);
				highlight.closeSubpath();
				painter.setPen(Qt::NoPen);
				painter.setBrush(QColor(255, 255, 255, 30));
				painter.drawPath(highlight);
			}

			painter.setPen(QPen(QColor(32, 53, 110), 2.0));
			QPainterPath outline;
			outline.moveTo(stageRect.left(), beamBaseY - samples.front().deflection_mm * deflectionScale - beamThickness / 2.0);
			for (const auto &sample : samples) {
				const double x = stageRect.left() + sample.ratio * stageRect.width();
				const double offset = -sample.deflection_mm * deflectionScale - beamThickness / 2.0;
				outline.lineTo(x, beamBaseY + offset);
			}
			for (auto it = samples.rbegin(); it != samples.rend(); ++it) {
				const double x = stageRect.left() + it->ratio * stageRect.width();
				const double offset = -it->deflection_mm * deflectionScale + beamThickness / 2.0;
				outline.lineTo(x, beamBaseY + offset);
			}
			outline.closeSubpath();
			painter.drawPath(outline);

			if (segmentCount > 0) {
				painter.save();
				painter.setClipPath(heatPath);
				painter.setPen(Qt::NoPen);
				for (int i = 0; i < segmentCount; ++i) {
					const double segLeft = heatRect.left() + (static_cast<double>(i) / segmentCount) * heatRect.width();
					const double segRight = heatRect.left() + (static_cast<double>(i + 1) / segmentCount) * heatRect.width();
					const double factoredLeft = std::abs(samples[i].factoredMoment_kNm);
					const double factoredRight = std::abs(samples[i + 1].factoredMoment_kNm);
					const double ratio = (m_globalFactoredAbs > 1e-6)
						? 0.5 * (factoredLeft + factoredRight) / m_globalFactoredAbs
						: 0.0;
					QColor blockColor = colorForRatio(ratio);
					blockColor.setAlpha(230);
					painter.setBrush(blockColor);
					painter.drawRect(QRectF(segLeft, heatRect.top(), segRight - segLeft + 0.5, heatRect.height()));
				}
				painter.restore();
				painter.setPen(QPen(QColor(142, 156, 205, 120), 1.0));
				painter.drawPath(heatPath);
			}

			const double span = m_spanMeters;
			const bool frontOn = (span > 1e-6) && (m_latestSnapshot.vehicleFront_m >= 0.0 && m_latestSnapshot.vehicleFront_m <= span);
			const bool rearOn = (span > 1e-6) && (m_latestSnapshot.vehicleRear_m >= 0.0 && m_latestSnapshot.vehicleRear_m <= span);
			const bool anyWheelOn = frontOn || rearOn;

			const auto clampDisplayRatio = [&](double ratio) {
				if (!std::isfinite(ratio)) {
					return 0.0;
				}
				return std::clamp(ratio, m_vehicleDisplayMinRatio, m_vehicleDisplayMaxRatio);
			};

			const double frontRatioRaw = (span > 1e-6) ? (m_latestSnapshot.vehicleFront_m / span) : 0.0;
			const double rearRatioRaw = (span > 1e-6) ? (m_latestSnapshot.vehicleRear_m / span) : 0.0;
			const double centerRatioRaw = (span > 1e-6) ? (m_latestSnapshot.vehicleCenter_m / span) : 0.0;

			const double centerRatio = clampDisplayRatio(centerRatioRaw);

			const double stageWidth = stageRect.width();
			const double heatWidth = heatRect.width();

			const auto offsetFromCenter = [&](double ratioRaw, double width) {
				if (!(span > 1e-6) || !std::isfinite(ratioRaw) || !std::isfinite(centerRatioRaw)) {
					return 0.0;
				}
				return (ratioRaw - centerRatioRaw) * width;
			};

			const auto computePresence = [&](double ratioRaw) {
				if (!(span > 1e-6)) {
					return 1.0;
				}
				const double leftRange = std::max(0.0001, 0.0 - m_vehicleDisplayMinRatio);
				const double rightRange = std::max(0.0001, m_vehicleDisplayMaxRatio - 1.0);
				if (ratioRaw <= 0.0) {
					const double t = (ratioRaw - m_vehicleDisplayMinRatio) / leftRange;
					return std::clamp(t, 0.0, 1.0);
				}
				if (ratioRaw >= 1.0) {
					const double t = (m_vehicleDisplayMaxRatio - ratioRaw) / rightRange;
					return std::clamp(t, 0.0, 1.0);
				}
				return 1.0;
			};

			double truckPresence = std::clamp(computePresence(centerRatioRaw), 0.0, 1.0);
			truckPresence = std::pow(truckPresence, 0.85);

			const double centerDeflection = anyWheelOn
				? -m_latestSnapshot.vehicleCenterDeflection_mm * deflectionScale
				: 0.0;
			const double truckXCenter = stageRect.left() + centerRatio * stageRect.width();
			const double truckBaseY = beamBaseY + centerDeflection - beamThickness / 2.0 - 6.0;

			const auto wheelVerticalOffset = [&](bool onSpan, double deflectionMm) {
				if (onSpan) {
					return -deflectionMm * deflectionScale;
				}
				return centerDeflection;
			};

			if (truckPresence > 0.01) {
				painter.save();
				painter.setOpacity(truckPresence);
				const double truckWidth = 92.0;
				const double truckHeight = 34.0;
				QRectF truckBody(truckXCenter - truckWidth / 2.0,
								 truckBaseY - truckHeight,
								 truckWidth,
								 truckHeight);
				painter.setPen(Qt::NoPen);
				painter.setBrush(QColor(62, 96, 232));
				painter.drawRoundedRect(truckBody, 12, 12);

				QRectF cargoRect = truckBody.adjusted(8.0, 6.0, -truckWidth * 0.32, -6.0);
				painter.setBrush(QColor(90, 126, 255));
				painter.drawRoundedRect(cargoRect, 10, 10);

				QRectF cabRect(truckBody.right() - truckWidth * 0.30,
							   truckBody.top() + 4.0,
							   truckWidth * 0.26,
							   truckHeight - 8.0);
				painter.setBrush(QColor(74, 121, 255));
				painter.drawRoundedRect(cabRect, 9, 9);

				QRectF windowRect = cabRect.adjusted(5.0, 5.0, -6.0, -10.0);
				painter.setBrush(QColor(232, 243, 255));
				painter.drawRoundedRect(windowRect, 6, 6);

				painter.setBrush(QColor(255, 208, 92));
				painter.drawRoundedRect(QRectF(cabRect.right() - 6.5, cabRect.center().y() - 3.5, 6.5, 6.5), 3, 3);

				painter.setBrush(QColor(34, 46, 92, 170));
				painter.drawRoundedRect(truckBody.adjusted(6.0, truckHeight - 10.0, -6.0, -4.0), 6, 6);

				const double wheelRadius = 6.3;
				const double wheelOffsetY = 6.0;
				painter.setBrush(QColor(22, 31, 66));
				painter.setPen(Qt::NoPen);

				const double rearWheelOffset = offsetFromCenter(rearRatioRaw, stageWidth);
				const double rearWheelX = truckXCenter + rearWheelOffset;
				const double rearWheelDef = wheelVerticalOffset(rearOn, m_latestSnapshot.vehicleRearDeflection_mm);
				const QPointF rearCenter(rearWheelX,
										 beamBaseY + rearWheelDef - beamThickness / 2.0 + wheelOffsetY);
				painter.drawEllipse(rearCenter, wheelRadius + 1.0, wheelRadius);
				painter.setBrush(QColor(244, 246, 255));
				painter.drawEllipse(rearCenter, wheelRadius - 2.2, wheelRadius - 2.4);
				painter.setBrush(QColor(22, 31, 66));

				const double frontWheelOffset = offsetFromCenter(frontRatioRaw, stageWidth);
				const double frontWheelX = truckXCenter + frontWheelOffset;
				const double frontWheelDef = wheelVerticalOffset(frontOn, m_latestSnapshot.vehicleFrontDeflection_mm);
				const QPointF frontCenter(frontWheelX,
										  beamBaseY + frontWheelDef - beamThickness / 2.0 + wheelOffsetY);
				painter.drawEllipse(frontCenter, wheelRadius + 1.0, wheelRadius);
				painter.setBrush(QColor(244, 246, 255));
				painter.drawEllipse(frontCenter, wheelRadius - 2.2, wheelRadius - 2.4);
				painter.setBrush(QColor(22, 31, 66));

				painter.setBrush(QColor(255, 255, 255, 28));
				painter.drawRoundedRect(truckBody.adjusted(6.0, 6.0, -36.0, -truckHeight * 0.55), 8, 8);
				painter.restore();
			}

			if (truckPresence > 0.02) {
				painter.save();
				painter.setOpacity(std::clamp(truckPresence + 0.12, 0.0, 1.0));
				const double miniTruckWidth = 62.0;
				const double miniTruckHeight = 24.0;
				const double miniTruckCenterX = heatRect.left() + centerRatio * heatRect.width();
				QRectF miniTruck(miniTruckCenterX - miniTruckWidth / 2.0,
								 heatRect.top() - miniTruckHeight - 10.0,
								 miniTruckWidth,
								 miniTruckHeight);
				painter.setBrush(QColor(88, 125, 254));
				painter.setPen(Qt::NoPen);
				painter.drawRoundedRect(miniTruck, 7, 7);

				QRectF miniCab(miniTruck.right() - miniTruckWidth * 0.32,
							   miniTruck.top() + 3.0,
							   miniTruckWidth * 0.26,
							   miniTruckHeight - 6.0);
				painter.setBrush(QColor(112, 148, 255));
				painter.drawRoundedRect(miniCab, 6, 6);

				painter.setBrush(QColor(235, 243, 255));
				painter.drawRoundedRect(miniCab.adjusted(3.5, 3.5, -4.5, -6.5), 4, 4);

				painter.setBrush(QColor(22, 31, 66));
				const double miniRearWheelX = miniTruckCenterX + offsetFromCenter(rearRatioRaw, heatWidth);
				painter.drawEllipse(QPointF(miniRearWheelX, miniTruck.bottom() + 5.5), 4.8, 4.4);

				const double miniFrontWheelX = miniTruckCenterX + offsetFromCenter(frontRatioRaw, heatWidth);
				painter.drawEllipse(QPointF(miniFrontWheelX, miniTruck.bottom() + 5.5), 4.8, 4.4);

				painter.restore();
			}
		}

		painter.setPen(QPen(QColor(96, 134, 255), 2.0, Qt::DashLine));
		painter.drawLine(QPointF(heatRect.left(), heatRect.bottom() + 22.0),
						 QPointF(heatRect.right(), heatRect.bottom() + 22.0));
		painter.drawLine(QPointF(heatRect.right(), heatRect.bottom() + 22.0),
						 QPointF(heatRect.right() - 12.0, heatRect.bottom() + 16.0));
		painter.drawLine(QPointF(heatRect.right(), heatRect.bottom() + 22.0),
						 QPointF(heatRect.right() - 12.0, heatRect.bottom() + 28.0));

		painter.setPen(QColor(72, 94, 158));
		painter.setFont(QFont(painter.font().family(), painter.font().pointSize() - 1));
		painter.drawText(QRectF(heatRect.left(), heatRect.bottom() + 10.0, heatRect.width(), 24.0),
						 Qt::AlignCenter,
						 QObject::tr("车辆行驶方向"));

		painter.setPen(QColor(82, 104, 170));
		painter.setFont(QFont(painter.font().family(), painter.font().pointSize() - 1));
		painter.drawText(QRectF(heatPanel.left() + 12.0,
								heatPanel.bottom() - 30.0,
								heatPanel.width() - 24.0,
								24.0),
						 Qt::AlignCenter,
						 QObject::tr("组合弯矩热度条（颜色越暖表示弯矩越大）"));
	}

private:
	Snapshot computeSnapshot(double progress) const
	{
		Snapshot snapshot;
		snapshot.span_m = m_spanMeters;
		snapshot.progress = progress;

		if (m_frames.empty()) {
			return snapshot;
		}

		const std::size_t frameCount = m_frames.size();
		if (frameCount == 1) {
			return interpolateSnapshot(m_frames.front(), m_frames.front(), 0.0, progress);
		}

		const double scaled = progress * static_cast<double>(frameCount - 1);
		std::size_t index = static_cast<std::size_t>(std::floor(scaled));
		double alpha = scaled - static_cast<double>(index);
		if (index >= frameCount - 1) {
			index = frameCount - 1;
			alpha = 0.0;
		}

		const auto &frameA = m_frames[index];
		const auto &frameB = m_frames[std::min(index + 1, frameCount - 1)];
		return interpolateSnapshot(frameA, frameB, alpha, progress);
	}

	Snapshot interpolateSnapshot(const BridgeCalculator::DynamicFrameResult &frameA,
								 const BridgeCalculator::DynamicFrameResult &frameB,
								 double alpha,
								 double progress) const
	{
		const double wA = 1.0 - alpha;
		const double wB = alpha;

		Snapshot snapshot;
		snapshot.span_m = m_spanMeters;
		snapshot.progress = progress;

		const std::size_t sampleCount = std::min(frameA.samples.size(), frameB.samples.size());
		if (sampleCount == 0) {
			snapshot.vehicleFront_m = wA * frameA.vehicleFront_m + wB * frameB.vehicleFront_m;
			snapshot.vehicleRear_m = wA * frameA.vehicleRear_m + wB * frameB.vehicleRear_m;
			snapshot.vehicleCenter_m = 0.5 * (snapshot.vehicleFront_m + snapshot.vehicleRear_m);
			const bool frontOn = (snapshot.vehicleFront_m >= 0.0 && snapshot.vehicleFront_m <= snapshot.span_m);
			const bool rearOn = (snapshot.vehicleRear_m >= 0.0 && snapshot.vehicleRear_m <= snapshot.span_m);
			snapshot.wheelsOnSpan = frontOn || rearOn;
			return snapshot;
		}

		snapshot.samples.resize(sampleCount);
		double peakMoment = 0.0;
		double peakFactored = 0.0;
		double peakDeflection = 0.0;

		for (std::size_t i = 0; i < sampleCount; ++i) {
			const auto &sa = frameA.samples[i];
			const auto &sb = frameB.samples[i];

			SnapshotSample sample;
			const double position = sa.position_m;
			sample.ratio = (m_spanMeters > 1e-6) ? (position / m_spanMeters) : 0.0;
			sample.deflection_mm = wA * sa.deflection_mm + wB * sb.deflection_mm;
			sample.totalMoment_kNm = wA * sa.totalMoment_kNm + wB * sb.totalMoment_kNm;
			sample.factoredMoment_kNm = wA * sa.factoredMoment_kNm + wB * sb.factoredMoment_kNm;
			snapshot.samples[i] = sample;

			peakMoment = std::max(peakMoment, std::abs(sample.totalMoment_kNm));
			peakFactored = std::max(peakFactored, std::abs(sample.factoredMoment_kNm));
			peakDeflection = std::max(peakDeflection, std::abs(sample.deflection_mm));
		}

		snapshot.vehicleFront_m = wA * frameA.vehicleFront_m + wB * frameB.vehicleFront_m;
		snapshot.vehicleRear_m = wA * frameA.vehicleRear_m + wB * frameB.vehicleRear_m;
		snapshot.vehicleCenter_m = 0.5 * (snapshot.vehicleFront_m + snapshot.vehicleRear_m);
		const bool frontOn = (snapshot.vehicleFront_m >= 0.0 && snapshot.vehicleFront_m <= snapshot.span_m);
		const bool rearOn = (snapshot.vehicleRear_m >= 0.0 && snapshot.vehicleRear_m <= snapshot.span_m);
		snapshot.peakMoment_kNm = peakMoment;
		snapshot.peakFactoredMoment_kNm = peakFactored;
		snapshot.peakDeflection_mm = peakDeflection;

		auto interpolateDeflectionAt = [&](double position_m) {
			if (snapshot.samples.empty()) {
				return 0.0;
			}
			if (position_m <= 0.0) {
				return snapshot.samples.front().deflection_mm;
			}
			if (position_m >= m_spanMeters) {
				return snapshot.samples.back().deflection_mm;
			}
			const double ratio = position_m / m_spanMeters;
			const double scaledIndex = ratio * static_cast<double>(snapshot.samples.size() - 1);
			std::size_t idx = static_cast<std::size_t>(std::floor(scaledIndex));
			double localAlpha = scaledIndex - static_cast<double>(idx);
			const auto &s0 = snapshot.samples[idx];
			const auto &s1 = snapshot.samples[std::min(idx + 1, snapshot.samples.size() - 1)];
			return (1.0 - localAlpha) * s0.deflection_mm + localAlpha * s1.deflection_mm;
		};

		snapshot.vehicleFrontDeflection_mm = interpolateDeflectionAt(snapshot.vehicleFront_m);
		snapshot.vehicleRearDeflection_mm = interpolateDeflectionAt(snapshot.vehicleRear_m);
		snapshot.vehicleCenterDeflection_mm = interpolateDeflectionAt(snapshot.vehicleCenter_m);

		snapshot.wheelsOnSpan = frontOn || rearOn;

		return snapshot;
	}

	std::vector<BridgeCalculator::DynamicFrameResult> m_frames;
	double m_spanMeters{20.0};
	double m_progress{0.0};
	double m_globalMomentAbs{1.0};
	double m_globalFactoredAbs{1.0};
	double m_globalDeflectionAbs{1.0};
	Snapshot m_latestSnapshot;
	double m_vehicleMinPosition{0.0};
	double m_vehicleMaxPosition{0.0};
	double m_vehicleDisplayMinRatio{-0.12};
	double m_vehicleDisplayMaxRatio{1.12};
};
ModalAnimationDialog::ModalAnimationDialog(std::vector<BridgeCalculator::DynamicFrameResult> frames,
										   QWidget *parent)
	: QDialog(parent)
	, m_canvas(new ModalAnimationCanvas(this))
{
	setWindowFlag(Qt::WindowContextHelpButtonHint, false);
	setAttribute(Qt::WA_DeleteOnClose, true);
	setModal(true);
	setMinimumSize(820, 560);
	setStyleSheet(QStringLiteral("QDialog { background-color: #f0f3ff; border-radius: 22px; }"));

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(28, 28, 28, 24);
	layout->setSpacing(18);

	auto *titleLabel = new QLabel(tr("桥梁行驶动画预览"), this);
	QFont titleFont = titleLabel->font();
	titleFont.setPointSizeF(titleFont.pointSizeF() + 3);
	titleFont.setBold(true);
	titleLabel->setFont(titleFont);
	titleLabel->setAlignment(Qt::AlignCenter);
	layout->addWidget(titleLabel);

	m_canvas->setSimulationFrames(std::move(frames));
	layout->addWidget(m_canvas, 1);

	m_infoLabel = new QLabel(this);
	m_infoLabel->setAlignment(Qt::AlignCenter);
	QFont infoFont = m_infoLabel->font();
	infoFont.setPointSizeF(infoFont.pointSizeF() - 1);
	m_infoLabel->setFont(infoFont);
	m_infoLabel->setStyleSheet(QStringLiteral("color: #2b3e6f;"));
	layout->addWidget(m_infoLabel);

	auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
	if (auto *closeBtn = buttonBox->button(QDialogButtonBox::Close)) {
		closeBtn->setText(tr("关闭"));
		QFont btnFont = closeBtn->font();
		btnFont.setPointSizeF(btnFont.pointSizeF() + 0.5);
		closeBtn->setFont(btnFont);
		closeBtn->setMinimumSize(128, 46);
		closeBtn->setCursor(Qt::PointingHandCursor);
		closeBtn->setStyleSheet(QStringLiteral(
			"QPushButton {"
			"  padding: 12px 30px;"
			"  border-radius: 16px;"
			"  background-color: #4E63C8;"
			"  color: white;"
			"}"
			"QPushButton:hover {"
			"  background-color: #5F74D9;"
			"}"
			"QPushButton:pressed {"
			"  background-color: #4357B4;"
			"}"
		));
	}
	if (auto *btnLayout = buttonBox->layout()) {
		btnLayout->setContentsMargins(0, 6, 0, 6);
		btnLayout->setSpacing(18);
	}
	connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttonBox, 0, Qt::AlignRight);

	m_timer.setInterval(16);
	connect(&m_timer, &QTimer::timeout, this, [this]() { advanceFrame(); });
	updateStatusLabel();
}

void ModalAnimationDialog::start()
{
	m_elapsed.start();
	m_timer.start();
	show();
}

void ModalAnimationDialog::closeEvent(QCloseEvent *event)
{
	m_timer.stop();
	QDialog::closeEvent(event);
}

void ModalAnimationDialog::advanceFrame()
{
	if (!m_elapsed.isValid()) {
		m_elapsed.start();
	}

	constexpr double cycleMs = 7000.0;
	const double elapsedMs = static_cast<double>(m_elapsed.elapsed());
	const double phase = std::fmod(elapsedMs, cycleMs) / cycleMs;
	m_canvas->setProgress(phase);
	updateStatusLabel();
}

void ModalAnimationDialog::updateStatusLabel()
{
	if (!m_infoLabel) {
		return;
	}

	const auto &snapshot = m_canvas->latestSnapshot();
	if (snapshot.samples.empty()) {
		m_infoLabel->setText(tr("暂无可用的模拟数据"));
		return;
	}

	const double front = snapshot.vehicleFront_m;
	const double rear = snapshot.vehicleRear_m;
	const double span = snapshot.span_m;
	const double peakFactored = snapshot.peakFactoredMoment_kNm;
	const double peakDeflection = snapshot.peakDeflection_mm;
	const double factoredRatio = (m_canvas->factoredEnvelopeMax() > 1e-6)
		? peakFactored / m_canvas->factoredEnvelopeMax() * 100.0
		: 0.0;
	const double deflectionRatio = (m_canvas->deflectionEnvelopeMax() > 1e-6)
		? peakDeflection / m_canvas->deflectionEnvelopeMax() * 100.0
		: 0.0;

	const auto signedLengthString = [](double value) {
		QString text = QString::number(value, 'f', 2);
		if (value > 0.0) {
			text.prepend('+');
		}
		return text;
	};

	const auto formatWheelPosition = [&](double position) {
		const double tol = 1e-3;
		if (position < -tol) {
			QString text = QString::number(position, 'f', 2) + QStringLiteral(" m");
			return tr("左侧桥外（%1）").arg(text);
		}
		if (position > span + tol) {
			QString text = signedLengthString(position - span) + QStringLiteral(" m");
			return tr("右侧桥外（%1）").arg(text);
		}
		return tr("%1 m").arg(position, 0, 'f', 2);
	};

	const QString frontText = formatWheelPosition(front);
	const QString rearText = formatWheelPosition(rear);

	m_infoLabel->setText(tr("前轮：%1  |  后轮：%2  |  峰值组合弯矩：%3 kN·m（%4%%）  |  峰值挠度：%5 mm（%6%%）")
							 .arg(frontText)
							 .arg(rearText)
							 .arg(peakFactored, 0, 'f', 2)
							 .arg(factoredRatio, 0, 'f', 1)
							 .arg(peakDeflection, 0, 'f', 2)
							 .arg(deflectionRatio, 0, 'f', 1));
}
