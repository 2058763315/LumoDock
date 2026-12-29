#pragma once
// =====================================================================
//  ui/pdfconvert.h — 转 PDF
//  拖入文件即可在原文件所在目录生成同名 PDF；
//  转换在后台线程执行，界面与快捷菜单保持可响应；
//  CSS 样式配置位于「设置 → 文件转换」。
// =====================================================================

#include "panels.h"

#include <QStringList>

class QLabel;
class QPlainTextEdit;
class QThread;
class StateStore;

class PdfConvertWindow : public PanelWindow
{
    Q_OBJECT
public:
    explicit PdfConvertWindow(StateStore *store, QWidget *parent = nullptr);
    ~PdfConvertWindow() override;

    void convertFiles(const QStringList &paths);   // 加入转换队列（后台线程执行）

private:
    void chooseFiles();
    void startQueue();
    void appendLog(const QString &text);

    StateStore *store_ = nullptr;
    QLabel *status_ = nullptr;
    QPlainTextEdit *log_ = nullptr;
    QStringList queue_;
    QThread *convertThread_ = nullptr;
    bool running_ = false;
};
