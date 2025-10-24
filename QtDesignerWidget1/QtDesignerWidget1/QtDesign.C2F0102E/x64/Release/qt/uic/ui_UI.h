/********************************************************************************
** Form generated from reading UI file 'UI.ui'
**
** Created by: Qt User Interface Compiler version 6.8.3
**
** WARNING! All changes made in this file will be lost when recompiling UI file!
********************************************************************************/

#ifndef UI_UI_H
#define UI_UI_H

#include <QtCore/QVariant>
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>
#include "QtDesignerWidget1.h"

QT_BEGIN_NAMESPACE

class Ui_Form
{
public:
    QtDesignerWidget1 *QtDesignerWidget1;

    void setupUi(QWidget *Form)
    {
        if (Form->objectName().isEmpty())
            Form->setObjectName("Form");
        Form->resize(912, 726);
        QtDesignerWidget1 = new QtDesignerWidget1(Form);
        QtDesignerWidget1->setObjectName("QtDesignerWidget1");
        QtDesignerWidget1->setGeometry(QRect(60, 30, 800, 600));

        retranslateUi(Form);

        QMetaObject::connectSlotsByName(Form);
    } // setupUi

    void retranslateUi(QWidget *Form)
    {
        Form->setWindowTitle(QCoreApplication::translate("Form", "\346\241\245\346\242\201\346\210\252\351\235\242\350\256\276\350\256\241\345\271\263\345\217\260", nullptr));
        QtDesignerWidget1->setWindowTitle(QCoreApplication::translate("Form", "\346\241\245\346\242\201\346\210\252\351\235\242\350\256\276\350\256\241\345\271\263\345\217\260", nullptr));
    } // retranslateUi

};

namespace Ui {
    class Form: public Ui_Form {};
} // namespace Ui

QT_END_NAMESPACE

#endif // UI_UI_H
