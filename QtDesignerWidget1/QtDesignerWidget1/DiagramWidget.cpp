#include "DiagramWidget.h"

#include "QtDesignerWidget1.h"

DiagramWidget::DiagramWidget(QtDesignerWidget1 *owner, QWidget *parent)
	: QWidget(parent)
	, m_owner(owner)
{
}

void DiagramWidget::paintEvent(QPaintEvent *event)
{
	QWidget::paintEvent(event);
	if (m_owner) {
		m_owner->renderDiagram(this);
	}
}
