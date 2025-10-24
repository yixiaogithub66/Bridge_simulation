#include <QtWidgets/QApplication>
#include "QtDesignerWidget1.h" // 直接包含您的控件头文件

int main(int argc, char* argv[])
{
    // 1. 创建应用程序实例
    QApplication a(argc, argv);

    // 2. 创建您的自定义控件实例
    QtDesignerWidget1 w;

    // 3. 设置一个合适的窗口标题和大小
    w.setWindowTitle("QtDesignerWidget1 Test");
    w.resize(800, 600);

    // 4. 显示控件窗口
    w.show();

    // 5. 运行应用程序的事件循环
    return a.exec();
}