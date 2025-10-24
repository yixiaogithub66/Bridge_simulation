// Copyright (c) 2025
#pragma once

#include <QtWidgets/QWidget>

class QtDesignerWidget1;

class DiagramWidget : public QWidget
{
public:
	explicit DiagramWidget(QtDesignerWidget1 *owner, QWidget *parent = nullptr);

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	QtDesignerWidget1 *m_owner{nullptr};
};
