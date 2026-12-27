#pragma once
// =====================================================================
//  ui/record.h — 录屏交互界面
//   RecordOverlay：选择录制区域（全屏 / 窗口 / 自定义框选）
//   RecordCountdown：开始录制前屏幕中央的大数字倒数
//   RecordBar：录制中的悬浮控制条（计时、暂停、取消、停止）
//   RecordFrame：录制区域边框（画在选区外侧，不会被录进画面）
// =====================================================================

#include <QWidget>
#include <QImage>
#include <QRect>
#include <QPointF>
#include <QVector>
#include <QElapsedTimer>

class QAbstractButton;
class QLabel;
class QScreen;
class QTimer;
class StateStore;

class RecordOverlay : public QWidget
{
    Q_OBJECT
public:
    enum Mode { Video, Gif };   // 录屏（MP4，可带声音）/ GIF 录制（无声音）
    explicit RecordOverlay(StateStore *store, Mode mode = Video, QWidget *parent = nullptr);

    void setDelaySeconds(int seconds);   // 设置页改动延时录制后同步工具栏显示

signals:
    void confirmed(const QRect &globalLogical, const QString &screenName);
    void cancelled();
    void recordDelayChanged(int seconds);   // 工具栏调整延时录制（已写入配置）

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void leaveEvent(QEvent *) override;
    void resizeEvent(QResizeEvent *) override;

private:
    enum class Operation { None, Create, Move, Resize, WindowClick };

    void captureScreens();
    void buildBar();
    void updateBarGeometry();
    void updateBarState();
    void updateAutoWindow();
    int  handleAt(const QPointF &pos) const;
    QRect handleRect(int index) const;
    QPointF clampToWindow(const QPointF &pos) const;
    bool hasSelection() const;
    void startRecording();

    // 每块屏幕在物理像素桌面与 Qt 全局逻辑坐标之间的对应关系
    struct ScreenLayout {
        QScreen *screen = nullptr;
        QRect qtLogical;
        QRect physical;
        qreal ratioX = 1.0;
        qreal ratioY = 1.0;
    };
    QVector<ScreenLayout> screenLayouts_;
    QRect physicalDesktop_;
    QPointF localPointToQtLogical(const QPointF &local) const;
    QRect localRectToQtLogical(const QRect &local) const;
    QRect qtLogicalRectToLocal(const QRect &qt) const;

    QImage desktop_;
    QRect virtualGeometry_;
    qreal pixelScaleX_ = 1.0;
    qreal pixelScaleY_ = 1.0;
    qreal pixelScale_ = 1.0;

    QRect selection_;
    QRect pressSelection_;
    QPointF pressPoint_;
    Operation operation_ = Operation::None;
    int activeHandle_ = -1;
    bool autoWindow_ = false;

    QWidget *bar_ = nullptr;
    QLabel *delayValueLabel_ = nullptr;
    QAbstractButton *startButton_ = nullptr;
    StateStore *store_ = nullptr;
    Mode mode_ = Video;
};

// ---------------------------------------------------------------------
// 开始录制前的屏幕中央大数字倒数（0~10 秒），按 Esc 取消
class RecordCountdown : public QWidget
{
    Q_OBJECT
public:
    RecordCountdown(int seconds, const QRect &screenGeometry, QWidget *parent = nullptr);

    void cancel();   // 立即取消倒数（热键再次触发等）

signals:
    void finished();
    void cancelled();

protected:
    void paintEvent(QPaintEvent *) override;

private:
    void tick();

    int total_ = 3;
    int remaining_ = 3;
    QElapsedTimer clock_;
    QTimer *timer_ = nullptr;
};

// ---------------------------------------------------------------------
class RecordBar : public QWidget
{
    Q_OBJECT
public:
    explicit RecordBar(QWidget *parent = nullptr);

    void placeFor(const QRect &globalRegion);   // 放到录制区域底部（空间不足时放上方/内部）
    void startClock();
    void setPaused(bool paused);
    qint64 elapsedMs() const;

signals:
    void pausedChanged(bool paused);
    void stopRequested();
    void cancelRequested();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;

private:
    void tick();
    void updateText();

    QElapsedTimer clock_;
    qint64 pausedTotal_ = 0;
    qint64 pauseStart_ = -1;
    bool paused_ = false;
    QTimer *timer_ = nullptr;
    QLabel *timeLabel_ = nullptr;
    QAbstractButton *pauseButton_ = nullptr;
    QPoint dragOffset_;
    bool dragging_ = false;
};

// ---------------------------------------------------------------------
class RecordFrame : public QWidget
{
public:
    explicit RecordFrame(const QRect &globalRegion, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *) override;
};
