#pragma once
// =====================================================================
//  ui/livetranslate.h — 边写边译窗口
//  上方展示译文与复制按钮，下方输入原文并自动翻译；
//  翻译服务复用截图翻译的 Translator（百度 / DeepL，设置中配置）。
// =====================================================================

#include "panels.h"

#include <QString>

class StateStore;
class Translator;
class QTimer;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QAbstractButton;
class QEvent;
class QShowEvent;

class LiveTranslateWindow : public PanelWindow
{
    Q_OBJECT
public:
    explicit LiveTranslateWindow(StateStore *store, QWidget *parent = nullptr);

    void refreshUiMode();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void applyStyles();
    void scheduleTranslate();
    void translateNow();
    void clearTranslation();
    void showLanguageMenu(QPushButton *anchor, bool target);
    void setSourceLanguage(const QString &lang);
    void setTargetLanguage(const QString &lang);
    void copyResult();

    StateStore *store_ = nullptr;
    Translator *translator_ = nullptr;
    QTimer *debounce_ = nullptr;
    QTimer *copyReset_ = nullptr;

    QWidget *bottomBar_ = nullptr;
    QPlainTextEdit *output_ = nullptr;
    QPlainTextEdit *input_ = nullptr;
    QAbstractButton *copyBtn_ = nullptr;
    QPushButton *sourceBtn_ = nullptr;
    QPushButton *targetBtn_ = nullptr;
    QLabel *arrowLabel_ = nullptr;

    QString sourceLang_ = QStringLiteral("auto");
    QString targetLang_ = QStringLiteral("en");
    QString translatedText_;
};
