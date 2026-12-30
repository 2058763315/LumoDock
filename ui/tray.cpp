#include "tray.h"

#include <QMenu>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCursor>
#include <QEvent>
#include <QGuiApplication>
#include <QIcon>
#include <QPair>
#include <QScreen>
#include <QStyleFactory>
#include <QTimer>
#include <QVector>

#include "state.h"
#include "themes.h"

namespace {
// 托盘菜单配色：不显示勾选图标，打开的功能用蓝色文字表示（深色用更醒目的亮蓝），
// indicator 宽度归零，所有菜单文字统一靠左对齐
QString menuStyle()
{
    const QString accent = Accent::strongHex();
    return QStringLiteral("QMenu{background:") + UiMode::pick("#FFFFFF", "#262B36")
        + ";border:1px solid " + UiMode::pick("#E1E6EE", "#3A414F") + ";padding:6px;}"
        + "QMenu::item{padding:6px 14px 6px 12px;border-radius:6px;text-align:left;font-size:14px;color:"
        + UiMode::pick("#2A303A", "#DDE3EE") + ";}"
        + "QMenu::item:selected{background:" + Accent::softHex()
        + ";color:" + Accent::softTextHex() + ";}"
        + "QMenu::item:checked{color:" + accent + ";}"
        + "QMenu::item:selected:checked{background:" + Accent::softHex()
        + ";color:" + accent + ";}"
        + "QMenu::separator{height:1px;background:" + UiMode::pick("#EDF0F5", "#3A414F") + ";margin:5px 10px;}"
        + "QMenu::indicator{width:0;height:0;}";
}
}

TrayController::TrayController(StateStore *store, QObject *parent)
    : QObject(parent), store_(store)
{
    icon_ = new QSystemTrayIcon(this);
    icon_->setIcon(QIcon(QStringLiteral(":/app.ico")));
    icon_->setToolTip(tr("灵坞"));
    buildMenu();
    icon_->setContextMenu(menu_);
    connect(icon_, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason r) {
                // 仅响应单击：Windows 双击会先发 Trigger 再发 DoubleClick，避免重复切换
                if (r == QSystemTrayIcon::Trigger)
                    emit settingsToggleRequested();
            });
}

TrayController::~TrayController()
{
    icon_->hide();
}

void TrayController::show()
{
    icon_->show();
}

void TrayController::buildMenu()
{
    menu_ = new QMenu;
    // windows11 风格会忽略菜单 QSS 背景，换 Fusion 让深色配色真正生效
    menu_->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    menu_->setStyleSheet(menuStyle());
    actToggle_ = menu_->addAction(tr("显示/收起"), this, &TrayController::toggleRequested);

    menu_->addAction(tr("图片篮子…"), this, &TrayController::basketRequested);
    menu_->addAction(tr("文字笔记…"), this, &TrayController::textsRequested);
    menu_->addAction(tr("录屏胶卷…"), this, &TrayController::recordingsRequested);
    menu_->addAction(tr("取色记录…"), this, &TrayController::colorHistoryRequested);
    menu_->addSeparator();
    // 勾选 = 已开启“鼠标移到屏幕顶部自动弹出挂绳”，与设置界面同一份状态并持久化
    actEdge_ = menu_->addAction(tr("自动弹出挂绳"));
    actEdge_->setCheckable(true);
    connect(actEdge_, &QAction::toggled, this, [this](bool on){
        emit edgePopupChanged(on);
    });

    actClip_ = menu_->addAction(tr("剪贴板收集 · 图片"));
    actClip_->setCheckable(true);
    connect(actClip_, &QAction::toggled, this, &TrayController::collectClipboardChanged);

    actText_ = menu_->addAction(tr("剪贴板收集 · 文字"));
    actText_->setCheckable(true);
    connect(actText_, &QAction::toggled, this, &TrayController::collectTextClipboardChanged);

    actHang_ = menu_->addAction(tr("新图片自动上绳"));
    actHang_->setCheckable(true);
    connect(actHang_, &QAction::toggled, this, &TrayController::autoHangChanged);

    // 使用模式：与「设置 → 功能 → 通用 → 使用模式」一致，便于在托盘快速切换
    usageMenu_ = menu_->addMenu(tr("使用模式"));
    usageMenu_->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    usageMenu_->setStyleSheet(menuStyle());
    usageGroup_ = new QActionGroup(this);
    usageGroup_->setExclusive(true);
    auto addUsageMode = [this](const QString &text, int mode) {
        QAction *act = usageMenu_->addAction(text);
        act->setCheckable(true);
        act->setData(mode);
        usageGroup_->addAction(act);
        connect(act, &QAction::triggered, this, [this, mode]{ emit usageModeRequested(mode); });
        return act;
    };
    addUsageMode(tr("全部打开"), 7);
    addUsageMode(tr("全部关闭"), 0);
    usageMenu_->addSeparator();
    addUsageMode(tr("只打开挂绳"), 1);
    addUsageMode(tr("只打开快捷菜单"), 2);
    addUsageMode(tr("只打开启动菜单"), 4);
    usageMenu_->addSeparator();
    addUsageMode(tr("打开挂绳和快捷菜单"), 3);
    addUsageMode(tr("打开挂绳和启动菜单"), 5);
    addUsageMode(tr("打开快捷菜单和启动菜单"), 6);

    menu_->addSeparator();
    menu_->addAction(tr("设置…"), this, &TrayController::settingsRequested);

    QMenu *more = menu_->addMenu(tr("更多"));
    more->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    more->setStyleSheet(menuStyle());
    actCapture_ = more->addAction(tr("区域截图…"), this, &TrayController::captureRequested);
    actRecord_ = more->addAction(tr("开始录屏…"), this, &TrayController::recordRequested);
    more->addAction(tr("打开收集文件夹"), this, &TrayController::openFolderRequested);
    more->addAction(tr("全部取下（保留文件）"), this, &TrayController::clearShelfRequested);

    QMenu *tools = menu_->addMenu(tr("工具栏"));
    tools->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    tools->setStyleSheet(menuStyle());
    tools->addAction(tr("拼图"), this, &TrayController::collageRequested);
    tools->addAction(tr("取色器"), this, &TrayController::colorPickerRequested);
    actGif_ = tools->addAction(tr("GIF 录制"), this, &TrayController::gifRequested);
    // 回溯录制：子菜单选择保存时长（与快捷菜单弹出选择一致，样式沿用托盘菜单）
    QMenu *replayMenu = tools->addMenu(tr("回溯录制"));
    replayMenu->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    replayMenu->setStyleSheet(menuStyle());
    const QVector<QPair<QString, int>> replayChoices = {
        { tr("10 秒"), 10 }, { tr("30 秒"), 30 }, { tr("1 分钟"), 60 }
    };
    for (const auto &choice : replayChoices) {
        QAction *act = replayMenu->addAction(choice.first);
        const int sec = choice.second;
        connect(act, &QAction::triggered, this, [this, sec]{
            emit replayRequested(sec);
        });
    }
    tools->addAction(tr("边写边译"), this, &TrayController::liveTranslateRequested);
    tools->addAction(tr("转 PDF"), this, &TrayController::pdfConvertRequested);

    menu_->addSeparator();
    menu_->addAction(tr("退出灵坞"), this, &TrayController::exitRequested);

    // 二级菜单改为相对父菜单垂直居中并限制在屏幕内，避免条目增加后一直向下延伸
    const QList<QMenu *> subs = menu_->findChildren<QMenu *>();
    for (QMenu *m : subs) m->installEventFilter(this);

    // 每次弹出托盘菜单前重新同步勾选状态，确保与设置页一致
    connect(menu_, &QMenu::aboutToShow, this, &TrayController::refresh);

    refresh();
}

bool TrayController::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Show) {
        if (auto *sub = qobject_cast<QMenu *>(watched)) {
            positionSubmenu(sub);
            QTimer::singleShot(0, sub, [this, sub]{
                if (sub->isVisible()) positionSubmenu(sub);
            });
        }
    }
    return QObject::eventFilter(watched, event);
}

void TrayController::positionSubmenu(QMenu *sub)
{
    if (!sub || !sub->isVisible()) return;
    auto *parentMenu = qobject_cast<QMenu *>(sub->parentWidget());
    if (!parentMenu) return;
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen) screen = QGuiApplication::primaryScreen();
    if (!screen) return;
    const QRect avail = screen->availableGeometry();
    const QSize sz = sub->sizeHint().expandedTo(sub->size());
    const QRect parent = parentMenu->geometry();

    // 水平方向：优先在父菜单右侧，右侧放不下时改到左侧，并限制在屏幕内
    const int gap = 2;
    int x = parent.right() + gap;
    if (x + sz.width() > avail.right() + 1) {
        const int leftX = parent.left() - sz.width() - gap;
        x = (leftX >= avail.left()) ? leftX : qMax(avail.left(), avail.right() - sz.width() + 1);
    }
    if (x < avail.left()) x = avail.left();

    // 垂直方向：相对父菜单垂直居中，屏幕底部 / 顶部不足时向内收，不再以左上角对齐
    int y = parent.center().y() - sz.height() / 2;
    const int maxY = avail.bottom() - sz.height() + 1;
    if (maxY >= avail.top()) y = qBound(avail.top(), y, maxY);
    else y = avail.top();
    sub->move(x, y);
}

void TrayController::setRecording(bool recording)
{
    recording_ = recording;
    if (!actRecord_) return;
    actRecord_->setText(recording_ ? tr("停止录屏") : tr("开始录屏…"));
}

void TrayController::setGifRecording(bool recording)
{
    gifRecording_ = recording;
    if (!actGif_) return;
    actGif_->setText(gifRecording_ ? tr("停止 GIF 录制") : tr("GIF 录制"));
}

void TrayController::notify(const QString &title, const QString &message)
{
    if (!icon_) return;
    icon_->showMessage(title, message, QSystemTrayIcon::Information, 4000);
}

void TrayController::refreshUiMode()
{
    if (!menu_) return;
    menu_->setStyleSheet(menuStyle());
    const QList<QMenu *> subs = menu_->findChildren<QMenu *>();
    for (QMenu *m : subs) m->setStyleSheet(menuStyle());
}

void TrayController::refresh()
{
    if (!menu_) return;
    // 刷新时阻断信号，避免勾选状态回写触发 edgePopupChanged 形成回环
    const QSignalBlocker blockEdge(actEdge_);
    actClip_->setChecked(store_->state.collectClipboard);
    actText_->setChecked(store_->state.collectTextClipboard);
    actHang_->setChecked(store_->state.autoHang);
    actEdge_->setChecked(store_->state.edgePopup);   // 勾选 = 已开启自动弹出

    // 挂绳不挂图时，「新图片自动上绳」不可用；挂绳本身的显示/收起与顶部弹出不受影响
    if (actHang_) actHang_->setEnabled(store_->state.shelfEnabled);

    // 使用模式勾选状态：与设置页计算方式一致
    if (usageGroup_) {
        const bool rope = store_->state.shelfEnabled && store_->state.edgePopup;
        const bool quick = store_->state.sideDockSide != 3;
        const bool launch = store_->state.launchDockSide != 3;
        const int mode = (rope ? 1 : 0) | (quick ? 2 : 0) | (launch ? 4 : 0);
        const QList<QAction *> acts = usageGroup_->actions();
        for (QAction *act : acts) {
            const QSignalBlocker blocker(act);
            act->setChecked(act->data().toInt() == mode);
        }
    }
}
