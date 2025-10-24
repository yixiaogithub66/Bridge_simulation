#include "QtDesignerWidget1.h"

QtDesignerWidget1::QtDesignerWidget1(QWidget *parent)
    : QWidget(parent)
{
    setupUI();
    setWindowTitle(tr("桥梁截面设计平台"));
    setMinimumSize(900, 620);
}

// 文件其余部分已重构至专用模块。