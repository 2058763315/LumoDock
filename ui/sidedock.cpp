#include "sidedock.h"

#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEnterEvent>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScreen>
#include <QStringList>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <cmath>
#include <functional>

#include "state.h"
#include "themes.h"

namespace {

constexpr int kDockCompactWidth = 56;    // 仅图标时的菜单宽度
constexpr int kDockExpandedWidth = 228;  // 展开后显示名称与数据的宽度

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
    } else if (kind == QLatin1String("translate")) {
        // 边写边译：左上「文」、右下「A」，右上与左下各一段弧形线条
        QFont f = p.font();
        f.setBold(true);
        f.setPixelSize(19);
        p.setFont(f);
        p.setPen(ink);
        p.drawText(QRectF(0, 1, 22, 21), Qt::AlignCenter, QStringLiteral("文"));
        p.drawText(QRectF(17, 16, 22, 21), Qt::AlignCenter, QStringLiteral("A"));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath topRight;
        topRight.moveTo(22, 5);
        topRight.lineTo(30, 5);
        topRight.quadTo(34, 5, 34, 9);
        topRight.lineTo(34, 13);
        p.drawPath(topRight);
        QPainterPath bottomLeft;
        bottomLeft.moveTo(4, 24);
        bottomLeft.lineTo(4, 30);
        bottomLeft.quadTo(4, 34, 8, 34);
        bottomLeft.lineTo(15, 34);
        p.drawPath(bottomLeft);
    } else if (kind == QLatin1String("pdf")) {
        // 转 PDF：带折角的文档 + PDF 字样
        p.setPen(QPen(ink, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(9, 5, 22, 30), 3.5, 3.5);
        // 折角：用面板底色盖掉右上角，再画折线
        QPolygonF fold;
        fold << QPointF(21, 5) << QPointF(31.5, 5) << QPointF(31.5, 15) << QPointF(21, 15);
        p.setPen(Qt::NoPen);
        p.setBrush(UiMode::isDark() ? QColor(30, 36, 46) : QColor(252, 253, 255));
        p.drawPolygon(fold);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(21, 5.5), QPointF(21, 15));
        p.drawLine(QPointF(21, 15), QPointF(30.5, 15));
        QFont f = p.font();
        f.setBold(true);
        f.setPixelSize(10);
        p.setFont(f);
        p.setPen(ink);
        p.drawText(QRectF(9, 17, 22, 16), Qt::AlignCenter, QStringLiteral("PDF"));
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
    } else if (kind == QLatin1String("more")) {
        // 列表圆点：三行圆点 + 横线，表示展开查看各入口的说明与数据
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(QPointF(9, 10.5), 2.2, 2.2);
        p.drawEllipse(QPointF(9, 20.0), 2.2, 2.2);
        p.drawEllipse(QPointF(9, 29.5), 2.2, 2.2);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, 3.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(16, 10.5), QPointF(32, 10.5));
        p.drawLine(QPointF(16, 20.0), QPointF(32, 20.0));
        p.drawLine(QPointF(16, 29.5), QPointF(27, 29.5));
    }
    pm.setDevicePixelRatio(2.0);
    return QIcon(pm);
}

// 从拖放数据中提取本地文件路径
QStringList localFileUrls(const QMimeData *mime)
{
    QStringList files;
    if (!mime || !mime->hasUrls()) return files;
    for (const QUrl &url : mime->urls()) {
        if (!url.isLocalFile()) continue;
        const QString path = url.toLocalFile();
        if (QFileInfo(path).isFile()) files.append(path);
    }
    return files;
}

QString formatSize(qint64 bytes)
{
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(double(bytes) / 1024.0, 0, 'f', 1);
    if (bytes < 1024LL * 1024 * 1024)
        return QStringLiteral("%1 MB").arg(double(bytes) / (1024.0 * 1024.0), 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(double(bytes) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

QString buttonStyle()
{
    return QStringLiteral(
        "QToolButton{background:transparent;border:none;border-radius:10px;}");
}

// 快捷菜单按钮：自行绘制悬停/按下背景，避免窗口滑出到光标下方时收不到进入事件而漏掉悬停态；
// 菜单展开变宽时在图标右侧绘制名称与数据（变宽过程中文字随宽度自然露出）
class SideDockButton : public QToolButton
{
public:
    explicit SideDockButton(QWidget *parent = nullptr) : QToolButton(parent) {}

    void setLabel(const QString &text) { label_ = text; update(); }
    void setDataText(const QString &text)
    {
        if (data_ == text) return;
        data_ = text;
        update();
    }
    void setAccent(bool on)
    {
        if (accent_ == on) return;
        accent_ = on;
        update();
    }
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

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const bool wide = width() > 48;
        if (accent_ && wide) {
            p.setPen(Qt::NoPen);
            p.setBrush(Accent::soft());
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 10, 10);
        } else if (hovered_ || isDown()) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(127, 127, 127, isDown() ? 76 : 46));
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 10, 10);
        }

        const QColor ink = accent_ ? Accent::base() : UiMode::color("#3C4654", "#C9D2E2");
        p.drawPixmap(QPointF(10, (height() - 20) / 2.0), icon().pixmap(QSize(20, 20)));
        if (!wide || label_.isEmpty()) return;

        QFont f = font();
        f.setPixelSize(13);
        f.setWeight(accent_ ? QFont::DemiBold : QFont::Normal);
        const QFontMetrics fm(f);
        const int labelX = 38;
        const int labelW = fm.horizontalAdvance(label_);
        p.setFont(f);
        p.setPen(ink);
        p.drawText(QRectF(labelX, 0, width() - labelX - 6, height()),
                   Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, label_);

        if (data_.isEmpty()) return;
        QFont df = font();
        df.setPixelSize(11);
        const QFontMetrics dfm(df);
        const int dataW = dfm.horizontalAdvance(data_);
        if (width() < labelX + labelW + 12 + dataW + 10) return;   // 宽度不够时先不画，避免与名称重叠
        p.setFont(df);
        p.setPen(accent_ ? Accent::base() : UiMode::color("#8A94A6", "#8B95A8"));
        p.drawText(QRectF(0, 0, width() - 10, height()),
                   Qt::AlignVCenter | Qt::AlignRight | Qt::TextSingleLine, data_);
    }

private:
    bool hovered_ = false;
    bool accent_ = false;
    QString label_;
    QString data_;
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
    setAcceptDrops(true);   // 接收文件拖放：直接转 PDF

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
        btn->setLabel(tip);
        connect(btn, &QToolButton::clicked, this, [onTrigger]{ onTrigger(); });
        layout->addWidget(btn, 0, Qt::AlignHCenter);
        buttons_.append(btn);
        return btn;
    };

    // 顶部「⋯」按钮：点击后把菜单向外展开，露出各入口名称与当前数据
    moreButton_ = new SideDockButton(this);
    moreButton_->setAutoRaise(true);
    moreButton_->setIconSize(QSize(20, 20));
    moreButton_->setFixedSize(40, 40);
    moreButton_->setCursor(Qt::PointingHandCursor);
    moreButton_->setFocusPolicy(Qt::NoFocus);
    moreButton_->setIcon(glyphIcon(QStringLiteral("more")));
    moreButton_->setToolTip(tr("说明与数据"));
    moreButton_->setStyleSheet(buttonStyle());
    static_cast<SideDockButton *>(moreButton_)->setLabel(tr("收起"));
    connect(moreButton_, &QToolButton::clicked, this, &SideDock::toggleExpanded);
    layout->addWidget(moreButton_, 0, Qt::AlignHCenter);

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
    addButton(QStringLiteral("translate"), tr("边写边译"), [this]{ emit liveTranslateRequested(); });
    pdfButton_ = addButton(QStringLiteral("pdf"), tr("转 PDF"), [this]{ emit pdfConvertRequested(); });
    addButton(QStringLiteral("gear"), tr("设置"), [this]{ emit settingsRequested(); });

    adjustSize();
    setFixedSize(kDockCompactWidth, layout->sizeHint().height());
    refreshMenuButtons();

    anim_ = new QPropertyAnimation(this, "pos", this);
    anim_->setDuration(180);
    anim_->setEasingCurve(QEasingCurve::OutCubic);

    // 展开 / 收起动画：只改宽度（贴边一侧固定，向屏幕内侧展开）
    expandAnim_ = new QVariantAnimation(this);
    expandAnim_->setDuration(160);
    expandAnim_->setEasingCurve(QEasingCurve::OutCubic);
    connect(expandAnim_, &QVariantAnimation::valueChanged, this, [this](const QVariant &value){
        applyDockWidth(qRound(kDockCompactWidth
            + (kDockExpandedWidth - kDockCompactWidth) * value.toReal()));
    });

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
    if (expandAnim_) expandAnim_->stop();
    expanded_ = false;
    shown_ = false;
    awaySince_ = -1;
    applyDockWidth(kDockCompactWidth);
    hide();
}

void SideDock::refreshUiMode()
{
    const QStringList glyphs = {
        QStringLiteral("basket"), QStringLiteral("texts"), QStringLiteral("recordings"),
        QStringLiteral("colors"), QStringLiteral("collage"), QStringLiteral("screenshot"),
        QStringLiteral("record"), QStringLiteral("gif"), QStringLiteral("replay"),
        QStringLiteral("picker"), QStringLiteral("translate"), QStringLiteral("pdf"),
        QStringLiteral("gear")
    };
    for (int i = 0; i < buttons_.size() && i < glyphs.size(); ++i) {
        const bool replayActive = glyphs.at(i) == QLatin1String("replay")
            && store_ && store_->state.replayEnabled;
        const bool gifActive = glyphs.at(i) == QLatin1String("gif") && gifRecording_;
        buttons_.at(i)->setIcon(glyphIcon(glyphs.at(i), replayActive || gifActive));
        buttons_.at(i)->setStyleSheet(buttonStyle());
        if (auto *dockBtn = static_cast<SideDockButton *>(buttons_.at(i)))
            dockBtn->setAccent(replayActive || gifActive);
    }
    if (dragHover_) setPdfDropHighlight(true);
    if (moreButton_) {
        moreButton_->setIcon(glyphIcon(QStringLiteral("more")));
        moreButton_->setStyleSheet(buttonStyle());
    }
    update();
}

void SideDock::refreshMenuButtons()
{
    if (!store_ || buttons_.size() < 13) return;
    const SavedState &s = store_->state;
    const bool visible[13] = {
        s.ropeShowBasket, s.ropeShowTexts, s.ropeShowRecordings,
        s.ropeShowColorHistory, s.ropeShowCollage, s.ropeShowCapture,
        s.ropeShowRecord, s.ropeShowGif, s.ropeShowReplay, s.ropeShowColorPicker,
        s.ropeShowLiveTranslate, s.ropeShowPdf, s.ropeShowSettings
    };
    int count = 0;
    for (int i = 0; i < 13; ++i) {
        buttons_.at(i)->setVisible(visible[i]);
        if (visible[i]) ++count;
    }
    // 回溯录制：开启时图标用主题色高亮，点击后在按钮旁弹出时长选择
    if (QToolButton *replayBtn = buttons_.at(8)) {
        replayBtn->setIcon(glyphIcon(QStringLiteral("replay"), s.replayEnabled));
        replayBtn->setToolTip(s.replayEnabled
            ? tr("回溯录制 · 选择时长保存") : tr("回溯录制"));
        if (auto *dockBtn = static_cast<SideDockButton *>(replayBtn))
            dockBtn->setAccent(s.replayEnabled);
    }
    // GIF 录制：录制中高亮图标并提示再次点击停止
    if (QToolButton *gifBtn = buttons_.at(7)) {
        gifBtn->setIcon(glyphIcon(QStringLiteral("gif"), gifRecording_));
        gifBtn->setToolTip(gifRecording_ ? tr("停止 GIF 录制") : tr("GIF 录制"));
        if (auto *dockBtn = static_cast<SideDockButton *>(gifBtn))
            dockBtn->setAccent(gifRecording_);
    }
    refreshEntryData();
    // 顶部「⋯」按钮固定占一格（40 高 + 4 间距），其下才是可见入口
    const int dockW = expanded_ ? kDockExpandedWidth : kDockCompactWidth;
    const int height = 16 + 40 + (count > 0 ? 4 + count * 40 + (count - 1) * 4 : 0);
    setFixedSize(dockW, height);
    for (QToolButton *btn : buttons_) {
        if (btn) btn->setFixedWidth(dockW - 16);
    }
    if (moreButton_) moreButton_->setFixedWidth(dockW - 16);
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
    if (moreButton_) {
        auto *dockBtn = static_cast<SideDockButton *>(moreButton_);
        const bool hover = dockVisible && moreButton_->isVisible()
            && QRect(moreButton_->mapToGlobal(QPoint(0, 0)), moreButton_->size()).contains(cursor);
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
    if (holdOpen_ || dragHover_) { awaySince_ = -1; return; }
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
    if (expandAnim_) expandAnim_->stop();
    if (expanded_) { expanded_ = false; applyDockWidth(kDockCompactWidth); }
    refreshEntryData();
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
        if (shown_) return;
        if (expanded_) { expanded_ = false; applyDockWidth(kDockCompactWidth); }
        hide();
    });
    anim_->setStartValue(QPoint(startX, y));
    anim_->setEndValue(QPoint(targetX, y));
    anim_->start();
}

void SideDock::hideDock()
{
    if (!shown_) return;
    if (expandAnim_) expandAnim_->stop();
    shown_ = false;
    awaySince_ = -1;
    const int targetX = leftSide_ ? screenGeom_.left() - width() : screenGeom_.right() + 1;
    anim_->stop();
    anim_->disconnect();
    connect(anim_, &QPropertyAnimation::finished, this, [this]{
        if (shown_) return;
        // 滑出结束后再恢复紧凑宽度，下次滑出仍是仅图标状态
        if (expanded_) { expanded_ = false; applyDockWidth(kDockCompactWidth); }
        hide();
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

void SideDock::toggleExpanded()
{
    setExpanded(!expanded_, true);
}

void SideDock::setExpanded(bool on, bool animate)
{
    if (expanded_ == on) return;
    expanded_ = on;
    if (expandAnim_) expandAnim_->stop();
    if (!animate || !shown_) {
        applyDockWidth(on ? kDockExpandedWidth : kDockCompactWidth);
        return;
    }
    const qreal span = kDockExpandedWidth - kDockCompactWidth;
    const qreal from = qBound<qreal>(0.0, (width() - kDockCompactWidth) / span, 1.0);
    expandAnim_->setStartValue(from);
    expandAnim_->setEndValue(on ? 1.0 : 0.0);
    expandAnim_->start();
}

void SideDock::applyDockWidth(int width)
{
    setFixedWidth(width);
    for (QToolButton *btn : buttons_) {
        if (btn) btn->setFixedWidth(width - 16);
    }
    if (moreButton_) moreButton_->setFixedWidth(width - 16);
    // 贴边一侧保持固定：右侧菜单向左展开，左侧菜单向右展开
    if (shown_ && !screenGeom_.isEmpty()) {
        const int x = leftSide_ ? screenGeom_.left() : screenGeom_.right() - width + 1;
        move(x, y());
    }
    update();
}

void SideDock::refreshEntryData()
{
    if (!store_ || buttons_.size() < 13) return;
    const SavedState &s = store_->state;

    // 录屏胶卷：统计录像目录中的 mp4 数量与占用空间
    QString recFolder = s.recordFolder;
    if (recFolder.isEmpty()) recFolder = QDir(store_->root).filePath(QStringLiteral("Recordings"));
    const QFileInfoList recFiles = QDir(recFolder).entryInfoList(
        QStringList() << QStringLiteral("*.mp4"), QDir::Files);
    qint64 recBytes = 0;
    for (const QFileInfo &fi : recFiles) recBytes += fi.size();
    const QString recData = recFiles.isEmpty()
        ? tr("0 个") : tr("%1 个 · %2").arg(recFiles.size()).arg(formatSize(recBytes));

    const QString noHotkey = tr("未设置");
    auto hotkeyText = [&](const QString &key) { return key.isEmpty() ? noHotkey : key; };

    const QString data[13] = {
        tr("%1 张").arg(s.collection.size()),
        tr("%1 条").arg(s.texts.size()),
        recData,
        tr("%1 种").arg(s.colorHistory.size()),
        QString(),
        hotkeyText(s.captureHotkey),
        hotkeyText(s.recordHotkey),
        hotkeyText(s.gifHotkey),
        s.replayEnabled ? tr("已开启") : tr("未开启"),
        hotkeyText(s.pickerHotkey),
        QString(),
        QString(),
        QString(),
    };
    for (int i = 0; i < 13; ++i) {
        if (auto *btn = static_cast<SideDockButton *>(buttons_.at(i)))
            btn->setDataText(data[i]);
    }
}

void SideDock::setPdfDropHighlight(bool on)
{
    if (!pdfButton_) return;
    pdfButton_->setIcon(glyphIcon(QStringLiteral("pdf"), on));
    if (auto *dockBtn = static_cast<SideDockButton *>(pdfButton_))
        dockBtn->setAccent(on);
}

void SideDock::dragEnterEvent(QDragEnterEvent *event)
{
    if (localFileUrls(event->mimeData()).isEmpty()) {
        event->ignore();
        return;
    }
    dragHover_ = true;
    setPdfDropHighlight(true);
    event->acceptProposedAction();
}

void SideDock::dragMoveEvent(QDragMoveEvent *event)
{
    if (dragHover_) event->acceptProposedAction();
    else event->ignore();
}

void SideDock::dragLeaveEvent(QDragLeaveEvent *)
{
    dragHover_ = false;
    setPdfDropHighlight(false);
}

void SideDock::dropEvent(QDropEvent *event)
{
    const QStringList files = localFileUrls(event->mimeData());
    dragHover_ = false;
    setPdfDropHighlight(false);
    if (files.isEmpty()) {
        event->ignore();
        return;
    }
    event->acceptProposedAction();
    emit pdfFilesDropped(files);
}
