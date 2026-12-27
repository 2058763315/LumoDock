#pragma once
// =====================================================================
//  ui/sidedock.h — 屏幕左右边缘呼出的快捷菜单
//  鼠标移到屏幕左 / 右边缘时滑出，包含全部快捷功能入口。
// =====================================================================

#include <QWidget>
#include <QRect>
#include <QVector>

class QTimer;
class QPropertyAnimation;
class QToolButton;
class StateStore;
class QPaintEvent;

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
    void replayRequested(int seconds);      // 选择时长后保存最近 seconds 秒
    void replayDisabledRequested();         // 回溯录制未开启时点击了入口

protected:
    void paintEvent(QPaintEvent *) override;

private:
    void tick();
    void showOnSide(bool left);
    void hideDock();
    void showReplayPopup();

    StateStore *store_;
    QTimer *timer_ = nullptr;
    QPropertyAnimation *anim_ = nullptr;
    QVector<QToolButton *> buttons_;
    bool shown_ = false;
    bool leftSide_ = false;
    bool holdOpen_ = false;
    bool gifRecording_ = false;
    qint64 awaySince_ = -1;
    qint64 edgeSince_ = -1;
    bool edgeLeft_ = false;
    QRect screenGeom_;
};
