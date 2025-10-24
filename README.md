# Bridge_simulation (桥梁拟真程序)

> 国豪高程进阶课第一次大作业 — 桥梁拟真程序

## 📝 项目概述

本项目是一个使用 C++ 和 Qt 框架开发的桥梁结构模拟与可视化桌面应用。程序提供了一个图形用户界面（GUI），用于输入桥梁参数、设置荷载并对结果进行可视化分析。

项目是为课程设计与学习而创建，旨在演示桥梁力学的基本建模与计算过程。

## ✨ 主要特性

- **图形用户界面**：通过 Qt 实现，方便用户交互式地输入参数。
- **桥梁建模**：支持定义基本的桥梁几何结构、材料属性和边界条件。
- **荷载与分析**：可施加不同类型的荷载，并进行简化的力学分析。
- **结果可视化**：以图形方式展示桥梁的变形或内力分布。

## 🛠️ 技术栈

- **语言**: C++
- **框架**: Qt
- **开发环境**: Visual Studio

## 🚀 如何构建与运行

本项目是一个 Visual Studio 项目，需要配置好 Qt 开发环境才能成功编译。

### 依赖环境
1.  **Visual Studio**: 推荐 Visual Studio 2019 或更高版本，并安装 “使用 C++ 的桌面开发” 工作负载。
2.  **Qt SDK**: 安装与项目匹配的 Qt 版本（例如 Qt 5.x 或 6.x）。
3.  **Qt VS Tools**: 在 Visual Studio 的“扩展”菜单中搜索并安装 `Qt VS Tools` 插件。

### 构建步骤
1.  **克隆仓库**:
    ```bash
    git clone https://github.com/yixiaogithub66/Bridge_simulation.git
    ```
2.  **配置 Qt 环境**:
    - 在 Visual Studio 中，转到 `扩展 -> Qt VS Tools -> Qt Versions`。
    - 点击 `Add New Qt Version`，然后选择你安装的 Qt 目录下的 `msvc` 文件夹（例如 `C:\Qt\6.2.4\msvc2019_64`）。
3.  **打开项目**:
    - 打开 `Bridge_simulation/QtDesignerWidget1/QtDesignerWidget1.sln` 解决方案文件。
4.  **设置项目 Qt 版本**:
    - 在“解决方案资源管理器”中右键点击 `QtDesignerWidget1` 项目，选择 `Project -> Qt Project Settings`。
    - 在 `Qt Version` 下拉菜单中，选择你刚刚配置好的 Qt 版本。
5.  **编译与运行**:
    - 按 `F5` 或点击工具栏上的“本地 Windows 调试器”按钮来编译和运行程序。

## 🖥️ 使用演示

仓库中包含一个屏幕录制视频，演示了程序的基本操作方法。你可以通过以下路径查看：

- [**查看演示视频**](https://github.com/yixiaogithub66/Bridge_simulation/blob/main/QtDesignerWidget1/%E5%B1%8F%E5%B9%95%E5%BD%95%E5%88%B6%202025-10-11%20184200.mp4)

## ⚖️ 许可

本项目采用 [MIT License](LICENSE) 开源许可。

## 👤 作者

- **@yixiaogithub66**
