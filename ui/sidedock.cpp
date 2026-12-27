#include "sidedock.h"

#include <QCursor>
#include <QDateTime>
#include <QEnterEvent>
#include <QFont>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScreen>
#include <QStringList>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>
#include <functional>

#include "state.h"
#include "themes.h"

namespace {

QIcon glyphIcon(const QString &kind, bool accent = false)
{
    const QColor ink = accent ? Accent::base() : UiMode::color("#3C4654", "#C9D2E2");
    QPixmap pm(40, 40);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(ink, 3.4));
    p.setBrush(Qt::NoBrush);
    if (kind == QLatin1String("basket")) {
        QPainterPath body;
        body.moveTo(8, 14);
        body.lineTo(32, 14);
        body.lineTo(28, 31);
        body.lineTo(12, 31);
        body.closeSubpath();
        p.drawPath(body);
        QPainterPath handle;
        handle.moveTo(12, 14);
        handle.quadTo(20, 3, 28, 14);
        p.drawPath(handle);
        p.drawLine(QPointF(15, 19), QPointF(16.5, 26));
        p.drawLine(QPointF(25, 19), QPointF(23.5, 26));
    } else if (kind == QLatin1String("texts")) {
        p.drawRoundedRect(QRectF(11, 8, 21, 24), 3.5, 3.5);
        p.save();
        p.setPen(QPen(ink, 2.4));
        p.drawLine(QPointF(7, 13), QPointF(12, 13));
        p.drawLine(QPointF(7, 20), QPointF(12, 20));
        p.drawLine(QPointF(7, 27), QPointF(12, 27));
        p.drawLine(QPointF(16, 14.5), QPointF(27, 14.5));
        p.drawLine(QPointF(16, 20), QPointF(27, 20));
        p.drawLine(QPointF(16, 25.5), QPointF(23, 25.5));
        p.restore();
    } else if (kind == QLatin1String("recordings")) {
        p.drawRoundedRect(QRectF(7, 10, 26, 20), 4.2, 4.2);
        QPainterPath play;
        play.moveTo(17.2, 15.4);
        play.lineTo(25.4, 20.0);
        play.lineTo(17.2, 24.6);
        play.closeSubpath();
        p.setPen(QPen(ink, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(ink);
        p.drawPath(play);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, 3.4));
    } else if (kind == QLatin1String("colors")) {
        p.setPen(QPen(ink, 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(8, 11, 16, 20), 3.5, 3.5);
        p.drawRoundedRect(QRectF(14, 8, 18, 22), 3.5, 3.5);
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(QPointF(23, 19), 3.0, 3.0);
        p.restore();
    } else if (kind == QLatin1String("collage")) {
        // 拼图：2×2 方格
        p.setPen(QPen(ink, 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(7, 7, 11, 11), 2.2, 2.2);
        p.drawRoundedRect(QRectF(22, 7, 11, 11), 2.2, 2.2);
        p.drawRoundedRect(QRectF(7, 22, 11, 11), 2.2, 2.2);
        p.drawRoundedRect(QRectF(22, 22, 11, 11), 2.2, 2.2);
    } else if (kind == QLatin1String("screenshot")) {
        p.drawLine(QPointF(7, 13), QPointF(7, 7));
        p.drawLine(QPointF(7, 7), QPointF(13, 7));
        p.drawLine(QPointF(27, 7), QPointF(33, 7));
        p.drawLine(QPointF(33, 7), QPointF(33, 13));
        p.drawLine(QPointF(7, 27), QPointF(7, 33));
        p.drawLine(QPointF(7, 33), QPointF(13, 33));
        p.drawLine(QPointF(27, 33), QPointF(33, 33));
        p.drawLine(QPointF(33, 33), QPointF(33, 27));
        p.drawEllipse(QPointF(20, 20), 4.0, 4.0);
    } else if (kind == QLatin1String("record")) {
        p.drawRoundedRect(QRectF(7, 9, 26, 22), 5.0, 5.0);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(QPointF(20, 20), 5.2, 5.2);
        p.setPen(QPen(ink, 3.4));
        p.setBrush(Qt::NoBrush);
    } else if (kind == QLatin1String("gif")) {
        // GIF 录制：圆角画框 + GIF 字样
        p.setPen(QPen(ink, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(5, 9, 30, 22), 5.0, 5.0);
        QFont f = p.font();
        f.setBold(true);
        f.setPixelSize(12);
        p.setFont(f);
        p.setPen(ink);
        p.drawText(QRectF(5, 9, 30, 22), Qt::AlignCenter, QStringLiteral("GIF"));
    } else if (kind == QLatin1String("replay")) {
        // 回溯录制：双左三角（倒带 / 回放）
        p.setPen(QPen(ink, 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        QPainterPath t1;
        t1.moveTo(18, 11);
        t1.lineTo(8, 20);
        t1.lineTo(18, 29);
        t1.closeSubpath();
        QPainterPath t2;
        t2.moveTo(31, 11);
        t2.lineTo(21, 20);
        t2.lineTo(31, 29);
        t2.closeSubpath();
        p.drawPath(t1);
        p.drawPath(t2);
    } else if (kind == QLatin1String("picker")) {
        p.save();
        p.translate(20, 20);
        p.rotate(45);
        p.setPen(QPen(ink, 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawRoundedRect(QRectF(-4.6, -10.5, 9.2, 18.0), 4.4, 4.4);
        p.drawLine(QPointF(0, -15.5), QPointF(0, -10.5));
        p.drawLine(QPointF(-3.2, 7.5), QPointF(-1.4, 15.0));
        p.drawLine(QPointF(3.2, 7.5), QPointF(1.4, 15.0));
        p.setBrush(ink);
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPointF(0, -15.5), 3.2, 3.2);
        p.restore();
    } else if (kind == QLatin1String("gear")) {
        p.setPen(QPen(ink, 3.0));
        const QPointF c(20, 20);
        for (int i = 0; i < 8; ++i) {
            const qreal a = i * 3.14159265358979 / 4.0;
            const qreal dx = std::cos(a);
            const qreal dy = std::sin(a);
            p.drawLine(QPointF(c.x() + 9.5 * dx, c.y() + 9.5 * dy),
                       QPointF(c.x() + 13.2 * dx, c.y() + 13.2 * dy));
        }
        p.drawEllipse(c, 9.5, 9.5);
        p.drawEllipse(c, 3.8, 3.8);
    }
    pm.setDevicePixelRatio(2.0);
    return QIcon(pm);
}

QString buttonStyle()
{
    return QStringLiteral(
        "QToolButton{background:transparent;border:none;border-radius:10px;}");
}

// 快捷菜单按钮：自行绘制悬停/按下背景，避免窗口滑出到光标下方时收不到进入事件而漏掉悬停态
class SideDockButton : public QToolButton
{
public:
    explicit SideDockButton(QWidget *parent = nullptr) : QToolButton(parent) {}

    void setHovered(bool on)
    {
        if (hovered_ == on) return;
        hovered_ = on;
        update();
    }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        hovered_ = true;
        update();
        QToolButton::enterEvent(event);
    }

    void leaveEvent(QEvent *event) override
    {
        hovered_ = false;
        update();
        QToolButton::leaveEvent(event);
    }

    void paintEvent(QPaintEvent *event) override
    {
        if (hovered_ || isDown()) {
            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(127, 127, 127, isDown() ? 76 : 46));
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 10, 10);
        }
        QToolButton::paintEvent(event);
    }

private:
    bool hovered_ = false;
};

// 回溯录制时长选择弹层：点击快捷菜单的「回溯录制」后贴着按钮弹出
class ReplayDurationPopup : public QWidget
{
public:
    ReplayDurationPopup(QWidget *parent, const QVector<QPair<QString, int>> &choices,
                        std::function<void(int)> onPick)
        : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint),
          onPick_(std::move(onPick))
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_DeleteOnClose);
        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(10, 10, 10, 10);
        auto *card = new QFrame(this);
        card->setObjectName(QStringLiteral("replayDurationCard"));
        card->setStyleSheet(QStringLiteral(
            "QFrame#replayDurationCard{background:%1;border:1px solid %2;border-radius:16px;}"
            "QLabel#replayTitle{color:%3;font-size:12px;font-weight:600;}"
            "QPushButton{background:%4;border:none;border-radius:10px;padding:0 14px;"
            "min-height:36px;color:%5;font-size:13px;font-weight:600;}"
            "QPushButton:hover{background:%6;color:%7;}")
            .arg(UiMode::pick("#FFFFFF", "#222B3A"),
                 UiMode::pick("#DCE4F0", "#3A475D"),
                 UiMode::pick("#7D8797", "#8B95A8"),
                 UiMode::pick("#F1F5FB", "#2B3445"),
                 UiMode::pick("#2A364A", "#DDE7F5"),
                 Accent::softHex(),
                 Accent::softTextHex()));
        outer->addWidget(card);
        auto *col = new QVBoxLayout(card);
        col->setContentsMargins(12, 10, 12, 12);
        col->setSpacing(8);
        auto *title = new QLabel(tr("回溯录制"), card);
        title->setObjectName(QStringLiteral("replayTitle"));
        col->addWidget(title);
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        for (const auto &choice : choices) {
            auto *btn = new QPushButton(choice.first, card);
            btn->setCursor(Qt::PointingHandCursor);
            btn->setFocusPolicy(Qt::NoFocus);
            btn->setFixedHeight(36);
            const int value = choice.second;
            connect(btn, &QPushButton::clicked, this, [this, value]{
                if (onPick_) onPick_(value);
                close();
            });
            row->addWidget(btn);
        }
        col->addLayout(row);
        adjustSize();
    }

private:
    std::function<void(int)> onPick_;
};

} // namespace

SideDock::SideDock(StateStore *store, QWidget *parent)
    : QWidget(parent), store_(store)
{
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(4);

    auto addButton = [&](const QString &glyph, const QString &tip, std::function<void()> onTrigger) {
        auto *btn = new SideDockButton(this);
        btn->setAutoRaise(true);
        btn->setIconSize(QSize(20, 20));
        btn->setFixedSize(40, 40);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setIcon(glyphIcon(glyph));
        btn->setToolTip(tip);
        btn->setStyleSheet(buttonStyle());
        connect(btn, &QToolButton::clicked, this, [onTrigger]{ onTrigger(); });
        layout->addWidget(btn, 0, Qt::AlignHCenter);
        buttons_.append(btn);
        return btn;
    };

    addButton(QStringLiteral("basket"), tr("图片篮子"), [this]{ emit basketRequested(); });
    addButton(QStringLiteral("texts"), tr("文字笔记"), [this]{ emit textsRequested(); });
    addButton(QStringLiteral("recordings"), tr("录屏胶卷"), [this]{ emit recordingsRequested(); });
    addButton(QStringLiteral("colors"), tr("取色记录"), [this]{ emit colorHistoryRequested(); });
    addButton(QStringLiteral("collage"), tr("拼图"), [this]{ emit collageRequested(); });
    addButton(QStringLiteral("screenshot"), tr("区域截图"), [this]{ emit captureRequested(); });
    addButton(QStringLiteral("record"), tr("录屏"), [this]{ emit recordRequested(); });
    addButton(QStringLiteral("gif"), tr("GIF 录制"), [this]{ emit gifRequested(); });
    addButton(QStringLiteral("replay"), tr("回溯录制"), [this]{ showReplayPopup(); });
    addButton(QStringLiteral("picker"), tr("取色器"), [this]{ emit colorPickerRequested(); });
    addButton(QStringLiteral("gear"), tr("设置"), [this]{ emit settingsRequested(); });

    adjustSize();
    setFixedSize(56, layout->sizeHint().height());
    refreshMenuButtons();

    anim_ = new QPropertyAnimation(this, "pos", this);
    anim_->setDuration(180);
    anim_->setEasingCurve(QEasingCurve::OutCubic);

    timer_ = new QTimer(this);
    timer_->setInterval(50);
    connect(timer_, &QTimer::timeout, this, &SideDock::tick);
    timer_->start();
}

void SideDock::setHoldOpen(bool hold)
{
    holdOpen_ = hold;
    if (hold) awaySince_ = -1;
}

QRect SideDock::dockRect() const
{
    if (!shown_) return QRect();
    return QRect(mapToGlobal(QPoint(0, 0)), size());
}

void SideDock::forceHidden()
{
    if (anim_) anim_->stop();
    shown_ = false;
    awaySince_ = -1;
    hide();
}

void SideDock::refreshUiMode()
{
    const QStringList glyphs = {
        QStringLiteral("basket"), QStringLiteral("texts"), QStringLiteral("recordings"),
        QStringLiteral("colors"), QStringLiteral("collage"), QStringLiteral("screenshot"),
        QStringLiteral("record"), QStringLiteral("gif"), QStringLiteral("replay"),
        QStringLiteral("picker"), QStringLiteral("gear")
    };
    for (int i = 0; i < buttons_.size() && i < glyphs.size(); ++i) {
        const bool replayActive = glyphs.at(i) == QLatin1String("replay")
            && store_ && store_->state.replayEnabled;
        const bool gifActive = glyphs.at(i) == QLatin1String("gif") && gifRecording_;
        buttons_.at(i)->setIcon(glyphIcon(glyphs.at(i), replayActive || gifActive));
        buttons_.at(i)->setStyleSheet(buttonStyle());
    }
    update();
}

void SideDock::refreshMenuButtons()
{
    if (!store_ || buttons_.size() < 11) return;
    const SavedState &s = store_->state;
    const bool visible[11] = {
        s.ropeShowBasket, s.ropeShowTexts, s.ropeShowRecordings,
        s.ropeShowColorHistory, s.ropeShowCollage, s.ropeShowCapture,
        s.ropeShowRecord, s.ropeShowGif, s.ropeShowReplay, s.ropeShowColorPicker,
        s.ropeShowSettings
    };
    int count = 0;
    for (int i = 0; i < 11; ++i) {
        buttons_.at(i)->setVisible(visible[i]);
        if (visible[i]) ++count;
    }
    // 回溯录制：开启时图标用主题色高亮，点击后在按钮旁弹出时长选择
    if (QToolButton *replayBtn = buttons_.at(8)) {
        replayBtn->setIcon(glyphIcon(QStringLiteral("replay"), s.replayEnabled));
        replayBtn->setToolTip(s.replayEnabled
            ? tr("回溯录制 · 选择时长保存") : tr("回溯录制"));
    }
    // GIF 录制：录制中高亮图标并提示再次点击停止
    if (QToolButton *gifBtn = buttons_.at(7)) {
        gifBtn->setIcon(glyphIcon(QStringLiteral("gif"), gifRecording_));
        gifBtn->setToolTip(gifRecording_ ? tr("停止 GIF 录制") : tr("GIF 录制"));
    }
    const int height = count > 0 ? 16 + count * 40 + (count - 1) * 4 : 16;
    setFixedSize(56, height);
    if (count == 0 && shown_) forceHidden();
    update();
}

void SideDock::setGifRecording(bool on)
{
    if (gifRecording_ == on) return;
    gifRecording_ = on;
    refreshMenuButtons();
}

void SideDock::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF body = QRectF(rect()).adjusted(1, 1, -1, -1);
    p.setPen(QPen(QColor(UiMode::pick("#D8DEE8", "#3B4658")), 1));
    p.setBrush(UiMode::isDark() ? QColor(30, 36, 46, 240)
                                : QColor(252, 253, 255, 246));
    p.drawRoundedRect(body, 12, 12);
}

void SideDock::tick()
{
    if (!store_) return;
    const QPoint cursor = QCursor::pos();
    QScreen *screen = QGuiApplication::screenAt(cursor);
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen) return;
    const QRect avail = screen->availableGeometry();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    // 每帧按真实光标位置同步悬停态：窗口滑出 / 移动经过静止光标下方时也能正确高亮
    const bool dockVisible = shown_ && isVisible();
    for (QToolButton *btn : buttons_) {
        if (!btn) continue;
        auto *dockBtn = static_cast<SideDockButton *>(btn);
        const bool hover = dockVisible && btn->isVisible()
            && QRect(btn->mapToGlobal(QPoint(0, 0)), btn->size()).contains(cursor);
        dockBtn->setHovered(hover);
    }

    const int sideMode = store_->state.sideDockSide;
    if (sideMode == 3) {
        edgeSince_ = -1;
        if (shown_) forceHidden();
        return;
    }
    const bool allowLeft = sideMode == 0 || sideMode == 2;
    const bool allowRight = sideMode == 1 || sideMode == 2;
    const bool nearLeft = allowLeft && cursor.x() <= avail.left() + 2;
    const bool nearRight = allowRight && cursor.x() >= avail.right() - 2;
    bool hasVisible = false;
    for (QToolButton *btn : buttons_)
        if (btn && !btn->isHidden()) { hasVisible = true; break; }

    if (nearLeft || nearRight) {
        awaySince_ = -1;
        const bool wantLeft = nearLeft;
        if (edgeSince_ < 0 || edgeLeft_ != wantLeft) {
            edgeSince_ = now;
            edgeLeft_ = wantLeft;
        }
        const int showDelay = qMax(0, store_->state.sideDockShowDelayMs);
        if (!hasVisible) return;
        if (shown_ && leftSide_ == wantLeft) return;
        if (now - edgeSince_ >= showDelay) showOnSide(wantLeft);
        return;
    }
    edgeSince_ = -1;

    if (!shown_) return;
    if (holdOpen_) { awaySince_ = -1; return; }
    if (geometry().contains(cursor)) { awaySince_ = -1; return; }
    const int hideDelay = store_->state.sideDockHideDelayMs;
    if (hideDelay < 0) return;
    if (hideDelay == 0) { hideDock(); return; }
    if (awaySince_ < 0) awaySince_ = now;
    if (now - awaySince_ >= hideDelay) hideDock();
}

void SideDock::showOnSide(bool left)
{
    const QPoint cursor = QCursor::pos();
    QScreen *screen = QGuiApplication::screenAt(cursor);
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen) return;
    const QRect avail = screen->availableGeometry();
    screenGeom_ = avail;
    leftSide_ = left;
    shown_ = true;
    const int y = avail.top() + (avail.height() - height()) / 2;
    const int targetX = left ? avail.left() : avail.right() - width() + 1;
    const int startX = left ? avail.left() - width() : avail.right() + 1;
    anim_->stop();
    move(startX, y);
    show();
    raise();
    anim_->disconnect();
    connect(anim_, &QPropertyAnimation::finished, this, [this]{
        if (!shown_) hide();
    });
    anim_->setStartValue(QPoint(startX, y));
    anim_->setEndValue(QPoint(targetX, y));
    anim_->start();
}

void SideDock::hideDock()
{
    if (!shown_) return;
    shown_ = false;
    awaySince_ = -1;
    const int targetX = leftSide_ ? screenGeom_.left() - width() : screenGeom_.right() + 1;
    anim_->stop();
    anim_->disconnect();
    connect(anim_, &QPropertyAnimation::finished, this, [this]{
        if (!shown_) hide();
    });
    anim_->setStartValue(pos());
    anim_->setEndValue(QPoint(targetX, y()));
    anim_->start();
}

void SideDock::showReplayPopup()
{
    if (!store_) return;
    if (!store_->state.replayEnabled) {
        emit replayDisabledRequested();
        return;
    }
    QToolButton *btn = buttons_.size() > 8 ? buttons_.at(8) : nullptr;
    if (!btn) return;
    const QVector<QPair<QString, int>> choices = {
        { tr("10 秒"), 10 }, { tr("30 秒"), 30 }, { tr("1 分钟"), 60 }
    };
    holdOpen_ = true;   // 选择时长期间保持快捷菜单展开，避免弹层还没选完菜单就收起
    auto *popup = new ReplayDurationPopup(this, choices, [this](int seconds){
        emit replayRequested(seconds);
    });
    connect(popup, &QObject::destroyed, this, [this]{
        holdOpen_ = false;
        awaySince_ = -1;
    });
    popup->adjustSize();
    const QRect br(btn->mapToGlobal(QPoint(0, 0)), btn->size());
    const QRect dockGeom(mapToGlobal(QPoint(0, 0)), size());
    int x = leftSide_ ? dockGeom.right() + 10 : dockGeom.left() - popup->width() - 10;
    int y = br.center().y() - popup->height() / 2;
    QScreen *screen = QGuiApplication::screenAt(br.center());
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (screen) {
        const QRect avail = screen->availableGeometry();
        x = qBound(avail.left() + 8, x,
                   qMax(avail.left() + 8, avail.right() - popup->width() - 8));
        y = qBound(avail.top() + 8, y,
                   qMax(avail.top() + 8, avail.bottom() - popup->height() - 8));
    }
    popup->move(x, y);
    popup->show();
    popup->raise();
}
