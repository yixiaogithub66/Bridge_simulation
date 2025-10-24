#pragma once

#include <QtCore/QElapsedTimer>
#include <QtCore/QTimer>
#include <QtGui/QCloseEvent>
#include <QtWidgets/QDialog>

#include <vector>

#include "BridgeCalculator.h"

class QLabel;
class ModalAnimationCanvas;

class ModalAnimationDialog : public QDialog
{
	Q_OBJECT
public:
	explicit ModalAnimationDialog(std::vector<BridgeCalculator::DynamicFrameResult> frames,
								  QWidget *parent = nullptr);

	void start();

protected:
	void closeEvent(QCloseEvent *event) override;

private:
	void advanceFrame();
	void updateStatusLabel();

	ModalAnimationCanvas *m_canvas{nullptr};
	QLabel *m_infoLabel{nullptr};
	QTimer m_timer;
	QElapsedTimer m_elapsed;
};
