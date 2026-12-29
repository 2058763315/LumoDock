#pragma once
// =====================================================================
//  ui/sidedock.h — 屏幕左右边缘呼出的快捷菜单
//  鼠标移到屏幕左 / 右边缘时滑出，包含全部快捷功能入口。
// =====================================================================

#include <QWidget>
#include <QRect>
#include <QStringList>
#include <QVector>

class QTimer;
class QPropertyAnimation;
class QVariantAnimation;
class QToolButton;
class StateStore;
class QPaintEvent;
class QDragEnterEvent;
class QDragMoveEvent;
class QDragLeaveEvent;
class QDropEvent;

class SideDock : public QWidget
{
    Q_OBJECT
public:
    explicit SideDock(StateStore *store, QWidget *parent = nullptr);

    void setHoldOpen(bool hold);
    bool isShownNow() const { return shown_; }
    QRect dockRect() const;
    void forceHidden();
    void refreshUiMode();
    void refreshMenuButtons();
    void setGifRecording(bool on);   // GIF 录制中：入口图标高亮并提示再次点击停止

signals:
    void basketRequested();
    void textsRequested();
    void recordingsRequested();
    void colorHistoryRequested();
    void collageRequested();
    void settingsRequested();
    void captureRequested();
    void recordRequested();
    void gifRequested();
    void colorPickerRequested();
    void liveTranslateRequested();
    void pdfConvertRequested();
    void pdfFilesDropped(const QStringList &paths);   // 文件拖到快捷菜单上直接转 PDF
    void replayRequested(int seconds);      // 选择时长后保存最近 seconds 秒
    void replayDisabledRequested();         // 回溯录制未开启时点击了入口

protected:
    void paintEvent(QPaintEvent *) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    void tick();
    void showOnSide(bool left);
    void hideDock();
    void showReplayPopup();
    void toggleExpanded();
    void setExpanded(bool on, bool animate);
    void applyDockWidth(int width);
    void refreshEntryData();
    void setPdfDropHighlight(bool on);

    StateStore *store_;
    QTimer *timer_ = nullptr;
    QPropertyAnimation *anim_ = nullptr;
    QVariantAnimation *expandAnim_ = nullptr;
    QToolButton *moreButton_ = nullptr;   // 顶部「⋯」按钮：把菜单向外展开 / 收起
    QToolButton *pdfButton_ = nullptr;    // 「转 PDF」按钮（拖入文件时高亮）
    QVector<QToolButton *> buttons_;
    bool dragHover_ = false;              // 文件正拖到快捷菜单上
    bool expanded_ = false;               // 是否已向外展开（显示名称与数据）
    bool shown_ = false;
    bool leftSide_ = false;
    bool holdOpen_ = false;
    bool gifRecording_ = false;
    qint64 awaySince_ = -1;
    qint64 edgeSince_ = -1;
    bool edgeLeft_ = false;
    QRect screenGeom_;
};
