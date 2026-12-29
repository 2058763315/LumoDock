#pragma once
// =====================================================================
//  system/ocr.h — 文字识别（调用系统自带 Windows.Media.Ocr 引擎）
//  离线识别，无需附带任何第三方库或语言包；通过 PowerShell 子进程调用
//  系统 WinRT 接口，与 data 备份的 PowerShell 用法保持一致。
// =====================================================================

#include <QImage>
#include <QObject>
#include <QRectF>
#include <QString>
#include <QVector>

class QProcess;
class QTimer;

// 识别出的一行文字及其在原图中的像素矩形（用于平铺翻译定位）
struct OcrTextLine
{
    QString text;
    QRectF rect;
};

class OcrRunner : public QObject
{
    Q_OBJECT
public:
    explicit OcrRunner(QObject *parent = nullptr);

    // languageMode：0 自动（跟随系统语言）/ 1 中文 / 2 英文
    void recognize(const QImage &image, int languageMode);
    void cancel();

signals:
    void finished(const QString &text);
    void linesRecognized(const QVector<OcrTextLine> &lines, const QString &text);
    void failed(const QString &message);

private:
    void cleanup();
    bool startProcess(const QString &imagePath, const QString &languageTag);
    void finishWithFailure(const QString &message);

    QProcess *process_ = nullptr;
    QTimer *timeout_ = nullptr;
    QImage image_;
    int mode_ = 0;            // 0 自动 / 1 中文 / 2 英文
    int stage_ = 0;           // 自动模式下：0 先用中文引擎，1 再用英文引擎
    qreal scale_ = 1.0;       // 小图放大倍数，坐标需除回原图
    QString imagePath_;
    QString output_;
    QString error_;
};
