#pragma once

#include <QtWidgets/QWidget>
#include <QtCore/QString>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QLineEdit>

class QHBoxLayout;
class QVBoxLayout;
class QFormLayout;
class QGridLayout;
class QGroupBox;
class QMenuBar;
class QPushButton;
class QComboBox;
class QLabel;
class QFrame;

#include "BridgeCalculator.h"
#include "SectionOptimizer.h"

class QtDesignerWidget1 : public QWidget
{
    Q_OBJECT
public:
    explicit QtDesignerWidget1(QWidget *parent = nullptr);
    void renderDiagram(QWidget *widget);

protected:
    void paintEvent(QPaintEvent *event) override;

private slots:
    void onTransmitParams();
    void onStaticCalculate();
    void onModalCalculate();
    void onShowResults();
    void onGenerateReport();

private:
    void setupUI();
    void setupMenuBar();
    void setupInputSection();
    void setupDiagramSection();
    void setupButtonSection();
    QMessageBox::StandardButton showStyledMessage(QMessageBox::Icon icon,
                                                  const QString &title,
                                                  const QString &text,
                                                  QMessageBox::StandardButtons buttons = QMessageBox::Ok,
                                                  QMessageBox::StandardButton defaultButton = QMessageBox::Ok);

    struct RebarLayoutInfo {
        QString arrangementLine;
        QString spacingLine;
        QString statusLabel;
        double actualMinSpacing{0.0};
        double requiredSpacing{0.0};
        bool spacingSatisfied{true};
    };
    RebarLayoutInfo collectRebarLayoutInfo() const;

    QHBoxLayout *m_mainLayout{nullptr};
    QWidget *m_leftWidget{nullptr};
    QVBoxLayout *m_leftLayout{nullptr};
    QMenuBar *m_menuBar{nullptr};
    QLabel *m_titleLabel{nullptr};
    QLabel *m_subtitleLabel{nullptr};
    QFrame *m_controlCard{nullptr};
    QVBoxLayout *m_cardLayout{nullptr};

    QGroupBox *m_geomGroup{nullptr};
    QFormLayout *m_geomForm{nullptr};
    QLineEdit *m_spanLineEdit{nullptr};
    QLineEdit *m_coverLineEdit{nullptr};
    QComboBox *m_spanPresetCombo{nullptr};

    QGroupBox *m_loadGroup{nullptr};
    QFormLayout *m_loadForm{nullptr};
    QLineEdit *m_loadLineEdit{nullptr};
    QLineEdit *m_distanceLineEdit{nullptr};
    QComboBox *m_rebarDiaCombo{nullptr};
    QComboBox *m_loadPresetCombo{nullptr};
    QComboBox *m_distancePresetCombo{nullptr};
    QLineEdit *m_crowdLineEdit{nullptr};
    QLineEdit *m_pointLoadsLineEdit{nullptr};
    QLineEdit *m_deadFactorLineEdit{nullptr};
    QLineEdit *m_liveFactorLineEdit{nullptr};
    QLineEdit *m_crowdFactorLineEdit{nullptr};
    QLabel *m_hintLabel{nullptr};

    QGroupBox *m_materialGroup{nullptr};
    QFormLayout *m_materialForm{nullptr};
    QLineEdit *m_fcLineEdit{nullptr};
    QLineEdit *m_ftLineEdit{nullptr};
    QLineEdit *m_fyLineEdit{nullptr};
    QLineEdit *m_alpha1LineEdit{nullptr};
    QLineEdit *m_densityLineEdit{nullptr};

    QFrame *m_rightPanel{nullptr};
    QVBoxLayout *m_rightLayout{nullptr};
    QLabel *m_diagramTitle{nullptr};
    QLabel *m_diagramSubtitle{nullptr};
    QWidget *m_diagramWidget{nullptr};

    QGridLayout *m_buttonLayout{nullptr};
    QPushButton *m_transmitButton{nullptr};
    QPushButton *m_staticButton{nullptr};
    QPushButton *m_modalButton{nullptr};
    QPushButton *m_showButton{nullptr};
    QPushButton *m_reportButton{nullptr};

    BridgeCalculator m_calculator;
     SectionOptimizer m_sectionOptimizer;

    double m_last_b{0.0};
    double m_last_h{0.0};
    double m_last_As{0.0};
    double m_last_M{0.0};
    double m_last_Mu{0.0};
    bool m_hasResults{false};
    double m_last_span{0.0};
    double m_last_criticalPos{0.0};
    double m_last_deadPos{0.0};
    double m_last_livePos{0.0};
    QString m_lastPointLoadWarning;
};