#include "livetranslate.h"

#include "state.h"
#include "themes.h"
#include "translate.h"
#include "win32.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QCursor>
#include <QEnterEvent>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputMethodEvent>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QShortcut>
#include <QShowEvent>
#include <QStyleFactory>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>

namespace {

QString languageMenuStyle()
{
    const QString accent = Accent::strongHex();
    return QStringLiteral("QMenu{background:%1;border:1px solid %2;padding:6px;}"
                          "QMenu::item{padding:7px 20px 7px 16px;border-radius:6px;font-size:14px;color:%3;}"
                          "QMenu::item:selected{background:%4;color:%5;}"
                          "QMenu::item:checked{color:%6;}"
                          "QMenu::indicator{width:0;height:0;}")
        .arg(UiMode::pick("#FFFFFF", "#262B36"), UiMode::pick("#E1E6EE", "#3A414F"),
             UiMode::pick("#2A303A", "#DDE3EE"), Accent::softHex(), Accent::softTextHex(), accent);
}

// 语言下拉胶囊：圆角描边 + 文字 + 向下箭头
class PillButton : public QPushButton
{
public:
    explicit PillButton(QWidget *parent = nullptr) : QPushButton(parent)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
        setFixedHeight(34);
    }

    QSize sizeHint() const override
    {
        QFont f = font();
        f.setPixelSize(14);
        const QFontMetrics fm(f);
        return QSize(16 + fm.horizontalAdvance(text()) + 10 + 10 + 16, 34);
    }

    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        const bool hovered = underMouse() || isDown();
        p.setPen(QPen(hovered ? UiMode::color("#C6D0DF", "#5A6782")
                              : UiMode::color("#E3E7ED", "#3E4757"), 1.0));
        p.setBrush(UiMode::color("#FFFFFF", "#2C3340"));
        p.drawRoundedRect(r, 10, 10);

        QFont f = font();
        f.setPixelSize(14);
        p.setFont(f);
        p.setPen(UiMode::color("#1F2329", "#E2E7F0"));
        p.drawText(QRectF(16, 0, width() - 16 - 28, height()),
                   Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, text());

        const qreal cx = width() - 20;
        const qreal cy = height() / 2.0;
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(UiMode::color("#7A828E", "#98A3B5"), 1.7,
                      Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath chevron;
        chevron.moveTo(cx - 4, cy - 2);
        chevron.lineTo(cx, cy + 2);
        chevron.lineTo(cx + 4, cy - 2);
        p.drawPath(chevron);
    }
};

// 复制按钮：自绘双纸张图标 + 文字，悬停变主题色，点击后文字短暂变为「已复制」
class CopyButton : public QAbstractButton
{
public:
    explicit CopyButton(QWidget *parent = nullptr) : QAbstractButton(parent)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
        setFixedHeight(26);
    }

    QSize sizeHint() const override
    {
        QFont f = font();
        f.setPixelSize(13);
        const QFontMetrics fm(f);
        return QSize(20 + fm.horizontalAdvance(text()) + 4, 26);
    }

    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        update();
        QAbstractButton::enterEvent(event);
    }

    void leaveEvent(QEvent *event) override
    {
        update();
        QAbstractButton::leaveEvent(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool active = underMouse() || isDown();
        const QColor ink = active ? Accent::strong() : UiMode::color("#7A828E", "#9AA5B8");

        const qreal top = (height() - 16.0) / 2.0;
        p.setPen(QPen(ink, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(7.5, top + 1.5, 8.0, 10.0), 2.0, 2.0);
        p.setBrush(UiMode::color("#FFFFFF", "#2A303C"));
        p.drawRoundedRect(QRectF(3.5, top + 5.0, 8.0, 10.0), 2.0, 2.0);

        QFont f = font();
        f.setPixelSize(13);
        p.setFont(f);
        p.setPen(ink);
        p.drawText(QRectF(20, 0, width() - 20, height()),
                   Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, text());
    }
};

} // namespace

LiveTranslateWindow::LiveTranslateWindow(StateStore *store, QWidget *parent)
    : PanelWindow(tr("边写边译"), parent), store_(store)
{
    setFixedSize(680, 640);

    translator_ = new Translator(store_, this);
    connect(translator_, &Translator::finished, this, [this](const QString &result){
        translatedText_ = result;
        output_->setPlainText(result);
        if (copyBtn_) {
            copyBtn_->setText(tr("复制"));
            copyBtn_->setVisible(!result.trimmed().isEmpty());
        }
    });
    connect(translator_, &Translator::failed, this, [this](const QString &message){
        translatedText_.clear();
        output_->setPlainText(message);
        if (copyBtn_) copyBtn_->hide();
    });

    auto *root = contentLayout();
    root->setContentsMargins(0, 0, 0, 0);   // 与图片篮子 / 录屏胶卷一致：内容直接对齐面板内边距
    root->setSpacing(0);

    auto *body = new QWidget(this);
    root->addWidget(body, 1);
    auto *bodyLay = new QVBoxLayout(body);
    bodyLay->setContentsMargins(0, 0, 0, 0);
    bodyLay->setSpacing(10);

    // 上方：输入框（小框）
    input_ = new QPlainTextEdit(body);
    input_->setFrameShape(QFrame::NoFrame);
    input_->setTabChangesFocus(true);
    input_->setPlaceholderText(tr("输入需要翻译的内容…"));
    input_->document()->setDocumentMargin(0);
    input_->setFixedHeight(120);
    input_->installEventFilter(this);
    bodyLay->addWidget(input_);

    // 下方：翻译结果（大框），与输入框之间只留少量缝隙
    output_ = new QPlainTextEdit(body);
    output_->setReadOnly(true);
    output_->setFrameShape(QFrame::NoFrame);
    output_->setTabChangesFocus(true);
    output_->document()->setDocumentMargin(0);
    bodyLay->addWidget(output_, 1);

    // 底部栏：左侧语言选择，右侧复制按钮（翻译成功后显示）
    bottomBar_ = new QWidget(body);
    auto *bottomRow = new QHBoxLayout(bottomBar_);
    bottomRow->setContentsMargins(0, 0, 0, 0);
    bottomRow->setSpacing(10);

    sourceBtn_ = new PillButton(bottomBar_);
    sourceBtn_->setText(tr("自动检测"));
    targetBtn_ = new PillButton(bottomBar_);
    targetBtn_->setText(tr("英文"));
    arrowLabel_ = new QLabel(QStringLiteral("→"), bottomBar_);
    bottomRow->addWidget(sourceBtn_, 0, Qt::AlignVCenter);
    bottomRow->addWidget(arrowLabel_, 0, Qt::AlignVCenter);
    bottomRow->addWidget(targetBtn_, 0, Qt::AlignVCenter);
    bottomRow->addStretch(1);

    copyBtn_ = new CopyButton(bottomBar_);
    copyBtn_->setText(tr("复制"));
    copyBtn_->setVisible(false);
    bottomRow->addWidget(copyBtn_, 0, Qt::AlignVCenter);
    bodyLay->addWidget(bottomBar_);

    connect(copyBtn_, &QAbstractButton::clicked, this, &LiveTranslateWindow::copyResult);
    connect(sourceBtn_, &QPushButton::clicked, this, [this]{ showLanguageMenu(sourceBtn_, false); });
    connect(targetBtn_, &QPushButton::clicked, this, [this]{ showLanguageMenu(targetBtn_, true); });
    connect(input_, &QPlainTextEdit::textChanged, this, &LiveTranslateWindow::scheduleTranslate);

    debounce_ = new QTimer(this);
    debounce_->setSingleShot(true);
    debounce_->setInterval(550);
    connect(debounce_, &QTimer::timeout, this, &LiveTranslateWindow::translateNow);

    copyReset_ = new QTimer(this);
    copyReset_->setSingleShot(true);
    copyReset_->setInterval(1400);
    connect(copyReset_, &QTimer::timeout, this, [this]{
        if (copyBtn_) copyBtn_->setText(tr("复制"));
    });

    auto *esc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(esc, &QShortcut::activated, this, &QWidget::hide);

    applyStyles();
}

void LiveTranslateWindow::applyStyles()
{
    const QString editQss = QStringLiteral(
        "QPlainTextEdit{background:%1;border:1px solid %2;border-radius:10px;"
        "padding:10px 12px;color:%3;font-size:20px;selection-background-color:%4;}")
        .arg(UiMode::pick("#F7F9FC", "#22262F"),
             UiMode::pick("#DCE2EC", "#434B5C"),
             UiMode::pick("#1F2329", "#E7EBF2"),
             Accent::softHex());
    output_->setStyleSheet(editQss);
    input_->setStyleSheet(editQss);
    QPalette pal = input_->palette();
    pal.setColor(QPalette::PlaceholderText, UiMode::color("#B4BBC6", "#7B8698"));
    input_->setPalette(pal);

    arrowLabel_->setStyleSheet(QStringLiteral("QLabel{color:%1;font-size:17px;}")
        .arg(UiMode::pick("#2A303A", "#DDE3EE")));
}

void LiveTranslateWindow::refreshUiMode()
{
    PanelWindow::refreshUiMode();
    applyStyles();
    for (QWidget *w : findChildren<QWidget *>())
        w->update();
    update();
}

void LiveTranslateWindow::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (input_) input_->setFocus();
}

void LiveTranslateWindow::scheduleTranslate()
{
    const QString text = input_->toPlainText().trimmed();
    // 输入变化立即丢弃旧请求，避免过期译文覆盖当前内容
    if (translator_) translator_->cancel();
    if (text.isEmpty()) {
        debounce_->stop();
        clearTranslation();
        return;
    }
    debounce_->start();
}

void LiveTranslateWindow::translateNow()
{
    debounce_->stop();
    const QString text = input_->toPlainText().trimmed();
    if (text.isEmpty()) {
        translator_->cancel();
        clearTranslation();
        return;
    }
    // 源语言与目标语言相同时无需请求接口，直接显示原文
    if (sourceLang_ != QLatin1String("auto") && sourceLang_ == targetLang_) {
        translator_->cancel();
        translatedText_ = text;
        output_->setPlainText(text);
        copyBtn_->setText(tr("复制"));
        copyBtn_->setVisible(true);
        return;
    }
    if (!translator_->isConfigured()) {
        translator_->cancel();
        translatedText_.clear();
        output_->setPlainText(translator_->missingConfigHint());
        copyBtn_->hide();
        return;
    }
    translator_->cancel();
    translator_->translate(text, targetLang_, sourceLang_);
}

void LiveTranslateWindow::clearTranslation()
{
    translatedText_.clear();
    if (output_) output_->clear();
    if (copyBtn_) copyBtn_->hide();
    if (copyReset_) copyReset_->stop();
    if (copyBtn_) copyBtn_->setText(tr("复制"));
}

void LiveTranslateWindow::showLanguageMenu(QPushButton *anchor, bool target)
{
    QMenu menu(this);
    menu.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    menu.setStyleSheet(languageMenuStyle());
    if (target) {
        QAction *zh = menu.addAction(tr("中文"));
        QAction *en = menu.addAction(tr("英文"));
        zh->setCheckable(true);
        en->setCheckable(true);
        zh->setChecked(targetLang_ == QLatin1String("zh"));
        en->setChecked(targetLang_ == QLatin1String("en"));
        connect(zh, &QAction::triggered, this, [this]{ setTargetLanguage(QStringLiteral("zh")); });
        connect(en, &QAction::triggered, this, [this]{ setTargetLanguage(QStringLiteral("en")); });
    } else {
        const auto addSourceOption = [&](const QString &label, const QString &lang) {
            QAction *act = menu.addAction(label);
            act->setCheckable(true);
            act->setChecked(sourceLang_ == lang);
            connect(act, &QAction::triggered, this, [this, lang]{ setSourceLanguage(lang); });
        };
        addSourceOption(tr("自动检测"), QStringLiteral("auto"));
        addSourceOption(tr("中文"), QStringLiteral("zh"));
        addSourceOption(tr("英文"), QStringLiteral("en"));
    }
    menu.adjustSize();
    menu.exec(anchor->mapToGlobal(QPoint(0, anchor->height() + 6)));
}

void LiveTranslateWindow::setSourceLanguage(const QString &lang)
{
    if (lang != QLatin1String("auto") && lang != QLatin1String("zh")
        && lang != QLatin1String("en"))
        return;
    if (sourceLang_ == lang) return;
    sourceLang_ = lang;
    sourceBtn_->setText(lang == QLatin1String("zh") ? tr("中文")
                      : lang == QLatin1String("en") ? tr("英文")
                      : tr("自动检测"));
    sourceBtn_->updateGeometry();
    if (input_ && !input_->toPlainText().trimmed().isEmpty())
        translateNow();
}

void LiveTranslateWindow::setTargetLanguage(const QString &lang)
{
    if (lang != QLatin1String("zh") && lang != QLatin1String("en")) return;
    if (targetLang_ == lang) return;
    targetLang_ = lang;
    targetBtn_->setText(lang == QLatin1String("zh") ? tr("中文") : tr("英文"));
    targetBtn_->updateGeometry();
    if (input_ && !input_->toPlainText().trimmed().isEmpty())
        translateNow();
}

void LiveTranslateWindow::copyResult()
{
    if (translatedText_.isEmpty()) return;
    QApplication::clipboard()->setText(translatedText_);
    copyBtn_->setText(tr("已复制"));
    copyReset_->start();
}

bool LiveTranslateWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == input_ && event->type() == QEvent::InputMethod) {
        // 中文输入法拼音（preedit）阶段隐藏占位提示，避免占位文字与拼音重叠
        auto *ime = static_cast<QInputMethodEvent *>(event);
        if (!ime->preeditString().isEmpty()) {
            if (!input_->placeholderText().isEmpty())
                input_->setPlaceholderText(QString());
        } else if (input_->placeholderText().isEmpty()) {
            input_->setPlaceholderText(tr("输入需要翻译的内容…"));
        }
    }
    return QWidget::eventFilter(watched, event);
}
