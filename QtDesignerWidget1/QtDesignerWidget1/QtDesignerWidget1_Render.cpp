#include "QtDesignerWidget1.h"

#include <algorithm>
#include <cmath>

#include <QtCore/QLatin1Char>
#include <QtGui/QBrush>
#include <QtGui/QColor>
#include <QtGui/QLinearGradient>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtGui/QPaintEvent>
#include <QtGui/QPen>

void QtDesignerWidget1::renderDiagram(QWidget *widget)
{
	QPainter painter(widget);
	painter.setRenderHint(QPainter::Antialiasing, true);

	QLinearGradient bgGrad(widget->rect().topLeft(), widget->rect().bottomRight());
	bgGrad.setColorAt(0.0, QColor(243, 247, 255));
	bgGrad.setColorAt(1.0, QColor(231, 238, 252));
	painter.fillRect(widget->rect(), bgGrad);

	if (!m_hasResults) {
		QFont placeholderFont = painter.font();
		placeholderFont.setPointSizeF(placeholderFont.pointSizeF() + 1.0);
		painter.setFont(placeholderFont);
		painter.setPen(QColor(120, 134, 161));
		painter.drawText(widget->rect(), Qt::AlignCenter, tr("请先进行计算"));
		return;
	}

	const QRect outer = widget->rect().adjusted(18, 18, -18, -18);
	const int rightWidth = std::min(320, outer.width() / 3);
	const QRect rightPanel(outer.right() - rightWidth + 1, outer.top(), rightWidth, outer.height());
	const QRect leftPanel(outer.left(), outer.top(), outer.width() - rightWidth - 18, outer.height());

	const QColor cardFill(255, 255, 255, 245);
	const QColor cardStroke(162, 177, 219, 140);
	auto paintCard = [&](const QRect &rect, int radius) {
		QPainterPath path;
		path.addRoundedRect(rect, radius, radius);
		QPainterPath shadowPath;
		shadowPath.addRoundedRect(rect.translated(6, 8), radius + 4, radius + 4);
		painter.fillPath(shadowPath, QColor(50, 70, 120, 35));
		painter.fillPath(path, cardFill);
		painter.setPen(QPen(cardStroke, 1.2));
		painter.drawPath(path);
	};

	paintCard(leftPanel, 28);
	paintCard(rightPanel, 24);

	QRect leftContent = leftPanel.adjusted(28, 26, -28, -26);
	const int elevationHeight = std::min(std::max(140, leftContent.height() / 2), leftContent.height() - 52);
	QRect elevationArea(leftContent.left(), leftContent.top(), leftContent.width(), elevationHeight);
	QRect infoArea(leftContent.left(), elevationArea.bottom() + 18, leftContent.width(), leftContent.bottom() - elevationArea.bottom() - 18);

	const double spanMm = m_last_span;
	const double widthMm = std::max(1.0, m_last_b);
	const double heightMm = std::max(1.0, m_last_h);
	const double rebarDia = m_calculator.getRebarDiameter();
	const int barCount = std::max(0, m_calculator.getBarCount());
	const double providedArea = m_calculator.getProvidedSteelArea();
	const double requiredAs = m_calculator.getSteelArea();
	const auto &rowCounts = m_calculator.getBarsPerRow();
	const auto &rowClearSpacing = m_calculator.getRowClearSpacings();
	const auto &rowCenters = m_calculator.getRowCentroidOffsets();
	const RebarLayoutInfo layoutInfo = collectRebarLayoutInfo();

	const int beamHeightPx = std::max(36, elevationArea.height() - 72);
	const int beamTop = elevationArea.top() + (elevationArea.height() - beamHeightPx) / 2;
	const QRect beamRect(elevationArea.left() + 18, beamTop, elevationArea.width() - 36, beamHeightPx);

	QPainterPath beamPath;
	beamPath.addRoundedRect(beamRect, 18, 18);
	QLinearGradient beamGrad(beamRect.topLeft(), beamRect.bottomRight());
	beamGrad.setColorAt(0.0, QColor(78, 118, 255));
	beamGrad.setColorAt(1.0, QColor(62, 95, 218));
	painter.fillPath(beamPath, beamGrad);
	painter.setPen(QPen(QColor(40, 54, 112), 1.4));
	painter.drawPath(beamPath);

	const int rebarY = beamRect.bottom() - beamHeightPx / 5;
	painter.setPen(QPen(QColor(255, 123, 119), 3.2));
	painter.drawLine(beamRect.left() + 22, rebarY, beamRect.right() - 22, rebarY);
	const QColor rebarFill(252, 96, 98);
	const QColor rebarStroke(180, 40, 44);
	painter.setBrush(rebarFill);
	painter.setPen(QPen(rebarStroke, 1.1));
	const int drawBarCount = !rowCounts.empty() ? rowCounts.front() : barCount;
	if (drawBarCount > 0) {
		const double spacing = drawBarCount > 1 ? static_cast<double>(beamRect.width() - 44) / (drawBarCount - 1) : 0.0;
		for (int i = 0; i < drawBarCount; ++i) {
			const double cx = beamRect.left() + 22 + i * spacing;
			painter.drawEllipse(QPointF(cx, rebarY), 4.6, 4.6);
		}
	}

	auto drawArrowHead = [&](const QPointF &tip, const QPointF &base) {
		const QPointF v = base - tip;
		const double len = std::hypot(v.x(), v.y());
		if (len < 1e-6) return;
		const QPointF dir = v / len;
		const QPointF normal(-dir.y(), dir.x());
		const double scale = 9.0;
		const QPointF l = tip + dir * scale + normal * (scale * 0.45);
		const QPointF r = tip + dir * scale - normal * (scale * 0.45);
		painter.drawLine(tip, l);
		painter.drawLine(tip, r);
	};

	auto drawHorizontalDimension = [&](int y, int x1, int x2, const QString &label) {
		if (x2 < x1) std::swap(x1, x2);
		painter.drawLine(QPointF(x1, y), QPointF(x2, y));
		painter.drawLine(QPointF(x1, y - 6), QPointF(x1, y + 6));
		painter.drawLine(QPointF(x2, y - 6), QPointF(x2, y + 6));
		drawArrowHead(QPointF(x1, y), QPointF(x1 + 14, y));
		drawArrowHead(QPointF(x2, y), QPointF(x2 - 14, y));
		QFont f = painter.font();
		painter.drawText(QRectF(x1, y - 26, x2 - x1, 18), Qt::AlignCenter, label);
	};

	auto drawVerticalDimension = [&](int x, int y1, int y2, const QString &label) {
		if (y2 < y1) std::swap(y1, y2);
		painter.drawLine(QPointF(x, y1), QPointF(x, y2));
		painter.drawLine(QPointF(x - 6, y1), QPointF(x + 6, y1));
		painter.drawLine(QPointF(x - 6, y2), QPointF(x + 6, y2));
		drawArrowHead(QPointF(x, y1), QPointF(x, y1 + 14));
		drawArrowHead(QPointF(x, y2), QPointF(x, y2 - 14));
		painter.save();
		painter.translate(x - 20, (y1 + y2) / 2.0);
		painter.rotate(-90.0);
		painter.drawText(QRectF(-(y2 - y1) / 2.0, -18, (y2 - y1), 18), Qt::AlignCenter, label);
		painter.restore();
	};

	painter.setPen(QPen(QColor(90, 110, 165), 1.3, Qt::DashLine, Qt::RoundCap));
	drawHorizontalDimension(beamRect.bottom() + 32, beamRect.left(), beamRect.right(),
								 tr("跨径 %1 mm").arg(spanMm, 0, 'f', 0));
	painter.setPen(QPen(QColor(90, 110, 165), 1.3, Qt::DotLine, Qt::RoundCap));
	drawVerticalDimension(beamRect.left() - 32, beamRect.top(), beamRect.bottom(),
							 tr("截面高度 %1 mm").arg(heightMm, 0, 'f', 0));

	auto drawMarkerChip = [&](double pos_mm, const QColor &color, const QString &label, int offsetY, Qt::PenStyle style) {
		if (spanMm <= 0.0 || pos_mm < 0.0 || !std::isfinite(pos_mm)) return;
		double t = std::clamp(pos_mm / spanMm, 0.0, 1.0);
		const int x = beamRect.left() + static_cast<int>(t * beamRect.width());
		painter.save();
		painter.setPen(QPen(color, 2.0, style));
		painter.drawLine(QPointF(x, beamRect.top()), QPointF(x, beamRect.bottom()));
		painter.restore();
		QRect chip(x - 80, beamRect.top() + offsetY, 160, 24);
		QPainterPath chipPath;
		chipPath.addRoundedRect(chip, 10, 10);
		QColor fill = color;
		fill.setAlpha(60);
		painter.fillPath(chipPath, fill);
		painter.setPen(color.darker(130));
		painter.drawText(chip, Qt::AlignCenter, label);
	};

	drawMarkerChip(m_last_criticalPos, QColor(255, 255, 255), tr("组合最不利"), -44, Qt::DashLine);
	drawMarkerChip(m_last_deadPos, QColor(255, 206, 108), tr("恒载控制"), -18, Qt::DotLine);
	drawMarkerChip(m_last_livePos, QColor(255, 140, 140), tr("活载控制"), 8, Qt::DashDotLine);

	painter.setPen(QPen(QColor(121, 140, 190), 1.1));
	const int loadBaseline = beamRect.top() - 40;
	const int arrowCount = std::clamp(static_cast<int>(beamRect.width() / 52.0), 8, 20);
	for (int i = 0; i < arrowCount; ++i) {
		const double t = (i + 0.5) / arrowCount;
		const int x = beamRect.left() + static_cast<int>(t * beamRect.width());
		painter.drawLine(QPointF(x, loadBaseline), QPointF(x, beamRect.top() - 4));
		drawArrowHead(QPointF(x, beamRect.top() - 4), QPointF(x, loadBaseline));
	}
	painter.setPen(QColor(88, 104, 150));
	QFont headFont = painter.font();
	headFont.setPointSizeF(headFont.pointSizeF() + 0.6);
	painter.setFont(headFont);
	painter.drawText(QRect(beamRect.left(), loadBaseline - 24, beamRect.width(), 18), Qt::AlignCenter,
					 tr("恒载 q = γ·b·h"));

	painter.setFont(painter.font());
	painter.setPen(QColor(70, 87, 132));
	QString arrangement = layoutInfo.arrangementLine;
	const int colonIndex = arrangement.indexOf(QLatin1Char('：'));
	if (colonIndex >= 0) arrangement = arrangement.mid(colonIndex + 1).trimmed();
	if (arrangement == QStringLiteral("--")) arrangement.clear();
	QString line = tr("底筋 %1 根 Φ%2 · 净距判定 %3")
		.arg(barCount)
		.arg(static_cast<int>(std::round(rebarDia)))
		.arg(layoutInfo.statusLabel);
	if (!arrangement.isEmpty()) line += tr(" · %1").arg(arrangement);
	painter.drawText(infoArea.adjusted(0, 0, 0, -(infoArea.height() - 22)), Qt::AlignLeft | Qt::AlignVCenter, line);

	QStringList infoLines;
	infoLines << tr("组合最不利截面：距左支座 %1 mm (%2%)")
				  .arg(m_last_criticalPos, 0, 'f', 0)
				  .arg(spanMm > 0.0 ? (m_last_criticalPos / spanMm * 100.0) : 0.0, 0, 'f', 1);
	infoLines << tr("恒载/活载控制：%1 mm / %2 mm")
				  .arg(m_last_deadPos, 0, 'f', 0)
				  .arg(m_last_livePos, 0, 'f', 0);
	infoLines << tr("配筋面积 As = %1 mm² (需求 %2 mm²)")
				  .arg(providedArea > 0.0 ? providedArea : requiredAs, 0, 'f', 1)
				  .arg(requiredAs, 0, 'f', 1);
	infoLines << tr("保护层 c = %1 mm，钢筋等级 Φ%2").arg(m_calculator.getConcreteCover(), 0, 'f', 1)
				  .arg(static_cast<int>(std::round(rebarDia)));

	int infoY = infoArea.top() + 24;
	painter.setPen(QColor(96, 110, 154));
	for (const QString &text : infoLines) {
		painter.drawText(QRect(leftContent.left(), infoY, leftContent.width(), 18), Qt::AlignLeft, text);
		infoY += 20;
	}

	QRect rightContent = rightPanel.adjusted(24, 24, -24, -24);
	QPainterPath sectionPath;
	const double scaleW = static_cast<double>(rightContent.width()) / widthMm;
	const double scaleH = static_cast<double>(rightContent.height()) / heightMm;
	const double scale = std::min(scaleW, scaleH);
	const int secW = static_cast<int>(widthMm * scale);
	const int secH = static_cast<int>(heightMm * scale);
	const QRect sectionRect(rightContent.left() + (rightContent.width() - secW) / 2,
							 rightContent.top() + (rightContent.height() - secH) / 2,
							 secW, secH);
	sectionPath.addRoundedRect(sectionRect, 18, 18);
	QLinearGradient secGrad(sectionRect.topLeft(), sectionRect.bottomLeft());
	secGrad.setColorAt(0.0, QColor(70, 118, 255));
	secGrad.setColorAt(1.0, QColor(46, 76, 206));
	painter.fillPath(sectionPath, secGrad);
	painter.setPen(QPen(QColor(38, 52, 105), 1.2));
	painter.drawPath(sectionPath);

	const double cover = m_calculator.getConcreteCover();
	const double h0 = m_calculator.getEffectiveHeight();
	const double neutralAxis = m_calculator.getNeutralAxisDepth();
	painter.setPen(QPen(QColor(255, 255, 255), 2, Qt::DashLine));
	if (neutralAxis > 0.0 && neutralAxis < heightMm) {
		const double y = sectionRect.top() + (heightMm - neutralAxis) * scale;
		painter.drawLine(sectionRect.left(), y, sectionRect.right(), y);
		painter.setPen(QColor(247, 249, 255));
		painter.drawText(sectionRect.left() + 6, y - 6, tr("ξ = %1").arg(m_calculator.getNeutralAxisRatio(), 0, 'f', 3));
	}

	painter.setPen(QPen(QColor(90, 110, 165), 1.3, Qt::DashLine, Qt::RoundCap));
	drawVerticalDimension(sectionRect.left() - 24, sectionRect.top(), sectionRect.bottom(),
							 tr("%1 mm").arg(static_cast<int>(heightMm)));
	drawHorizontalDimension(sectionRect.top() - 16, sectionRect.left(), sectionRect.right(),
								 tr("%1 mm").arg(static_cast<int>(widthMm)));

	const QColor sectionRebarFill(254, 83, 92);
	const QColor sectionRebarStroke(165, 28, 36);
	painter.setBrush(sectionRebarFill);
	painter.setPen(QPen(sectionRebarStroke, 1.0));
	const double barRadius = std::clamp((rebarDia * scale) / 5.0, 3.5, 7.0);
	const double leftStart = sectionRect.left() + (cover + rebarDia * 0.5) * scale;
	const double singleCenter = sectionRect.center().x();
	const double usableWidth = std::max(0.0, widthMm - 2.0 * cover);

	for (int r = 0; r < rowCounts.size() && r < rowCenters.size(); ++r) {
		const int count = rowCounts[r];
		if (count <= 0) continue;
		const double rowY = sectionRect.bottom() - rowCenters[r] * scale;
		if (count == 1) {
			painter.drawEllipse(QPointF(singleCenter, rowY), barRadius, barRadius);
			continue;
		}
		double clearSpacing = (r < rowClearSpacing.size()) ? rowClearSpacing[r] : 0.0;
		if (clearSpacing < 0.0) clearSpacing = 0.0;
		double pitch = (rebarDia + clearSpacing) * scale;
		if (pitch <= 0.0 && usableWidth > 0.0) pitch = (usableWidth / std::max(1, count - 1)) * scale;
		for (int j = 0; j < count; ++j) {
			const double cx = leftStart + j * pitch;
			painter.drawEllipse(QPointF(cx, rowY), barRadius, barRadius);
		}
	}

	painter.setPen(QColor(70, 87, 132));
	painter.drawText(sectionRect.left(), sectionRect.bottom() + 22,
					 tr("保护层 c = %1 mm · h₀ = %2 mm")
						 .arg(cover, 0, 'f', 1)
						 .arg(h0, 0, 'f', 1));

	if (!rowCenters.empty()) {
		const double firstRow = rowCenters.front();
		if (firstRow > 0.0) {
			const double y = sectionRect.bottom() - firstRow * scale;
			painter.setPen(QPen(QColor(100, 118, 174), 1.2));
			painter.drawLine(sectionRect.left(), y, sectionRect.left() - 36, y);
			painter.drawLine(sectionRect.left() - 36, sectionRect.bottom(), sectionRect.left() - 36, y);
			drawArrowHead(QPointF(sectionRect.left() - 36, sectionRect.bottom()), QPointF(sectionRect.left() - 36, sectionRect.bottom() - 18));
			drawArrowHead(QPointF(sectionRect.left() - 36, y), QPointF(sectionRect.left() - 36, y + 18));
			painter.drawText(sectionRect.left() - 100, y + (sectionRect.bottom() - y) / 2 - 8, 60, 18,
						 Qt::AlignRight | Qt::AlignVCenter,
						 tr("row d = %1 mm").arg(firstRow, 0, 'f', 1));
		}
	}

	const double centerSpacing = !rowCounts.empty() && rowCounts.front() >= 2
		? ((rowCounts.front() > 1) ? ((usableWidth - rebarDia) / std::max(1, rowCounts.front() - 1)) : 0.0)
		: 0.0;
	if (rowCounts.size() > 0 && rowCounts.front() > 1 && centerSpacing > 0.0) {
		const double y = sectionRect.bottom() - rowCenters.front() * scale;
		const double leftBar = leftStart;
		const double rightBar = leftStart + (rowCounts.front() - 1) * (rebarDia * scale + centerSpacing * scale);
		const double labelY = y - 18;
		painter.setPen(QPen(QColor(100, 118, 174), 1.2));
		painter.drawLine(leftBar, labelY, rightBar, labelY);
		drawArrowHead(QPointF(leftBar, labelY), QPointF(leftBar + 18, labelY));
		drawArrowHead(QPointF(rightBar, labelY), QPointF(rightBar - 18, labelY));
		painter.drawText(QRectF(leftBar, labelY - 20, rightBar - leftBar, 20), Qt::AlignCenter,
					 tr("净距 ≈ %1 mm").arg(centerSpacing, 0, 'f', 1));
	}

	const int scaleBarW = 96;
	const int scaleBarH = 6;
	const int scaleBarX = rightPanel.left() + (rightPanel.width() - scaleBarW) / 2;
	const int scaleBarY = rightPanel.bottom() - 32;
	painter.setBrush(QColor(55, 71, 124));
	painter.drawRoundedRect(scaleBarX, scaleBarY, scaleBarW, scaleBarH, 3, 3);
	painter.setPen(QColor(45, 58, 92));
	const double displayMm = scale > 0.0 ? scaleBarW / scale : 0.0;
	painter.drawText(scaleBarX, scaleBarY - 6, scaleBarW, 16, Qt::AlignCenter,
					 tr("约 %1 mm").arg(displayMm, 0, 'f', 0));

	QString summary = tr("配筋面积 As = %1 mm²（%2 根 Φ%3）")
		.arg(providedArea > 0.0 ? providedArea : requiredAs, 0, 'f', 1)
		.arg(barCount)
		.arg(static_cast<int>(std::round(rebarDia)));
	painter.setPen(QColor(70, 87, 132));
	painter.drawText(leftContent.left(), infoArea.bottom() - 4, leftContent.width(), 18, Qt::AlignLeft, summary);
}

void QtDesignerWidget1::paintEvent(QPaintEvent *event)
{
	QWidget::paintEvent(event);
}
