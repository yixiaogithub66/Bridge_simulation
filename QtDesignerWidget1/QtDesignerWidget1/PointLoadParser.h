#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>

#include <utility>
#include <vector>

struct PointLoadParseResult
{
	std::vector<std::pair<double, double>> loads;
	QStringList invalidTokens;
};

PointLoadParseResult parsePointLoadString(const QString &text);
QString formatPointLoadSummary(const std::vector<std::pair<double, double>> &loads);
