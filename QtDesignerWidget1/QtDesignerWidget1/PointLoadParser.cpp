#include "PointLoadParser.h"

#include <QtCore/QObject>
#include <QtCore/QRegularExpression>

PointLoadParseResult parsePointLoadString(const QString &text)
{
	PointLoadParseResult result;
	const QString trimmed = text.trimmed();
	if (trimmed.isEmpty()) {
		return result;
	}

	const auto parts = trimmed.split(QRegularExpression(QStringLiteral("[;,]")), Qt::SkipEmptyParts);
	QRegularExpression pattern(QStringLiteral("^\\s*([0-9]+(?:\\.[0-9]+)?)\\s*@\\s*([0-9]+(?:\\.[0-9]+)?)\\s*$"));

	for (const QString &part : parts) {
		const QString piece = part.trimmed();
		const QRegularExpressionMatch match = pattern.match(piece);
		if (!match.hasMatch()) {
			result.invalidTokens << piece;
			continue;
		}

		const double load = match.captured(1).toDouble();
		const double position = match.captured(2).toDouble();
		if (load <= 0.0) {
			result.invalidTokens << piece;
			continue;
		}

		result.loads.emplace_back(load, position);
	}

	return result;
}

QString formatPointLoadSummary(const std::vector<std::pair<double, double>> &loads)
{
	if (loads.empty()) {
		return QObject::tr("无");
	}

	QStringList parts;
	for (const auto &entry : loads) {
		parts << QObject::tr("%1 kN @ %2 m")
					   .arg(entry.first, 0, 'f', 2)
					   .arg(entry.second, 0, 'f', 2);
	}
	return parts.join(QObject::tr("；"));
}
