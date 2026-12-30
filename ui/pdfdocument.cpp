#include "pdfdocument.h"

#include <QAbstractTextDocumentLayout>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QMap>
#include <QHash>
#include <QColor>
#include <QFont>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextTable>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <functional>

namespace {

// ---------------------------------------------------------------------
// 基础工具
// ---------------------------------------------------------------------

QString escapeHtmlText(const QString &text)
{
    QString out;
    out.reserve(text.size() + 16);
    for (const QChar ch : text) {
        switch (ch.unicode()) {
        case '&': out += QStringLiteral("&amp;"); break;
        case '<': out += QStringLiteral("&lt;"); break;
        case '>': out += QStringLiteral("&gt;"); break;
        case '"': out += QStringLiteral("&quot;"); break;
        default: out += ch; break;
        }
    }
    return out;
}

QString normLabel(const QString &label)
{
    QString s = label.trimmed().toLower();
    s.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    return s;
}

int leadingSpaces(const QString &line)
{
    int n = 0;
    while (n < line.size() && line.at(n) == QLatin1Char(' ')) ++n;
    return n;
}

bool isBlank(const QString &line)
{
    return line.trimmed().isEmpty();
}

bool isCjkLike(QChar c)
{
    const ushort u = c.unicode();
    return (u >= 0x4E00 && u <= 0x9FFF)
        || (u >= 0x3400 && u <= 0x4DBF)
        || (u >= 0x3000 && u <= 0x303F)   // 中文标点
        || (u >= 0xFF00 && u <= 0xFFEF);  // 全角字符
}

bool isEscapable(QChar c)
{
    static const QString punct = QStringLiteral("\\`*_{}[]()#+-.!>~|$");
    return punct.contains(c);
}

bool isAsciiAlnum(QChar c)
{
    return (c >= QLatin1Char('a') && c <= QLatin1Char('z'))
        || (c >= QLatin1Char('A') && c <= QLatin1Char('Z'))
        || (c >= QLatin1Char('0') && c <= QLatin1Char('9'));
}

// ---------------------------------------------------------------------
// Markdown 上下文与定义提取
// ---------------------------------------------------------------------

struct MarkdownContext {
    QHash<QString, QString> linkDefs;       // [id]: url
    QHash<QString, QString> footnoteDefs;   // [^id]: text
    QHash<QString, int> footnoteNumbers;    // id -> 1-based number
    QStringList footnoteOrder;              // 引用顺序
};

bool isFenceLine(const QString &line, QChar *fenceChar = nullptr, int *fenceLen = nullptr,
                 QString *info = nullptr, int *indentOut = nullptr)
{
    const int indent = leadingSpaces(line);
    if (indent > 3) return false;
    const QString rest = line.mid(indent);
    if (rest.size() < 3) return false;
    const QChar ch = rest.at(0);
    if (ch != QLatin1Char('`') && ch != QLatin1Char('~')) return false;
    int len = 0;
    while (len < rest.size() && rest.at(len) == ch) ++len;
    if (len < 3) return false;
    if (ch == QLatin1Char('`') && rest.mid(len).contains(QLatin1Char('`')))
        return false;
    if (fenceChar) *fenceChar = ch;
    if (fenceLen) *fenceLen = len;
    if (info) *info = rest.mid(len).trimmed();
    if (indentOut) *indentOut = indent;
    return true;
}

bool isQuoteLine(const QString &line)
{
    const int indent = leadingSpaces(line);
    return indent <= 3 && indent < line.size() && line.at(indent) == QLatin1Char('>');
}

QString stripQuotePrefix(const QString &line)
{
    QString s = line;
    const int indent = leadingSpaces(s);
    if (indent <= 3 && indent < s.size() && s.at(indent) == QLatin1Char('>')) {
        s.remove(0, indent + 1);
        if (s.startsWith(QLatin1Char(' '))) s.remove(0, 1);
    } else {
        s.remove(0, qMin(indent, s.size()));
    }
    return s;
}

bool isHorizontalRule(const QString &line)
{
    const QString s = line.trimmed();
    if (s.size() < 3) return false;
    QChar ch;
    int count = 0;
    for (const QChar c : s) {
        if (c == QLatin1Char(' ') || c == QLatin1Char('\t')) continue;
        if (c != QLatin1Char('-') && c != QLatin1Char('*') && c != QLatin1Char('_'))
            return false;
        if (ch.isNull()) ch = c;
        else if (c != ch) return false;
        ++count;
    }
    return count >= 3;
}

struct ListLine {
    bool valid = false;
    int indent = 0;
    bool ordered = false;
    int number = 1;
    QString text;
};

ListLine parseListLine(const QString &line)
{
    ListLine out;
    const int indent = leadingSpaces(line);
    const QString rest = line.mid(indent);
    if (rest.size() < 2) return out;
    const QChar first = rest.at(0);
    if (first == QLatin1Char('-') || first == QLatin1Char('+') || first == QLatin1Char('*')) {
        if (!rest.at(1).isSpace()) return out;
        int p = 1;
        while (p < rest.size() && rest.at(p).isSpace()) ++p;
        out.valid = true;
        out.indent = indent;
        out.ordered = false;
        out.number = 1;
        out.text = rest.mid(p);
        return out;
    }
    if (first.isDigit()) {
        int p = 0;
        while (p < rest.size() && rest.at(p).isDigit()) ++p;
        if (p > 0 && p + 1 < rest.size()
            && (rest.at(p) == QLatin1Char('.') || rest.at(p) == QLatin1Char(')'))) {
            if (!rest.at(p + 1).isSpace()) return out;
            int q = p + 1;
            while (q < rest.size() && rest.at(q).isSpace()) ++q;
            out.valid = true;
            out.indent = indent;
            out.ordered = true;
            out.number = rest.left(p).toInt();
            out.text = rest.mid(q);
            return out;
        }
    }
    return out;
}

QString joinParagraphLines(const QStringList &rawLines)
{
    QString out;
    for (int k = 0; k < rawLines.size(); ++k) {
        QString s = rawLines.at(k);
        bool hardBreak = false;
        if (s.endsWith(QStringLiteral("  "))) {
            hardBreak = true;
        } else {
            int slashes = 0;
            for (int p = s.size() - 1; p >= 0 && s.at(p) == QLatin1Char('\\'); --p) ++slashes;
            if (slashes % 2 == 1) {
                hardBreak = true;
                s.chop(1);
            }
        }
        s = s.trimmed();
        if (out.isEmpty()) {
            out = s;
        } else if (out.endsWith(QLatin1Char('\n'))) {
            out += s;
        } else {
            const QChar prev = out.at(out.size() - 1);
            const QChar next = s.isEmpty() ? QChar() : s.at(0);
            if (!isCjkLike(prev) && !isCjkLike(next))
                out += QLatin1Char(' ');
            out += s;
        }
        if (hardBreak && k + 1 < rawLines.size())
            out += QLatin1Char('\n');
    }
    return out;
}

QStringList prepareMarkdownLines(const QString &markdown, MarkdownContext &ctx)
{
    QString normalized = markdown;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    normalized.replace(QLatin1Char('\t'), QStringLiteral("    "));
    QStringList lines = normalized.split(QLatin1Char('\n'));

    static const QRegularExpression footnoteRe(QStringLiteral("^\\[\\^([^\\]]+)\\]\\s*:\\s*(.*)$"));
    static const QRegularExpression linkDefRe(
        QStringLiteral("^\\[([^\\]]+)\\]\\s*:\\s*(\\S+)(?:\\s+(?:\"([^\"]*)\"|'([^']*)'|\\(([^)]*)\\)))?\\s*$"));

    bool inFence = false;
    QChar fenceChar;
    int fenceLen = 0;

    for (int i = 0; i < lines.size(); ++i) {
        const QString &line = lines[i];
        QChar ch;
        int len = 0;
        if (isFenceLine(line, &ch, &len)) {
            if (!inFence) {
                inFence = true;
                fenceChar = ch;
                fenceLen = len;
            } else if (ch == fenceChar && len >= fenceLen) {
                inFence = false;
            }
            continue;
        }
        if (inFence) continue;

        const QString trimmed = line.trimmed();
        const QRegularExpressionMatch fn = footnoteRe.match(trimmed);
        if (fn.hasMatch()) {
            const QString id = fn.captured(1).trimmed();
            QString text = fn.captured(2);
            int j = i + 1;
            while (j < lines.size() && leadingSpaces(lines[j]) >= 4 && !isBlank(lines[j])) {
                text += QLatin1Char('\n');
                text += lines[j].trimmed();
                ++j;
            }
            ctx.footnoteDefs.insert(id, text);
            for (int k = i; k < j; ++k) lines[k].clear();
            i = j - 1;
            continue;
        }

        const QRegularExpressionMatch lr = linkDefRe.match(trimmed);
        if (lr.hasMatch()) {
            QString label = lr.captured(1).trimmed();
            if (!label.startsWith(QLatin1Char('^'))) {
                QString url = lr.captured(2).trimmed();
                if (url.startsWith(QLatin1Char('<')) && url.endsWith(QLatin1Char('>')))
                    url = url.mid(1, url.size() - 2);
                ctx.linkDefs.insert(normLabel(label), url);
                lines[i].clear();
            }
        }
    }
    return lines;
}

// ---------------------------------------------------------------------
// LaTeX 公式的轻量可读化渲染
// ---------------------------------------------------------------------

QString latexToHtml(const QString &source);

QString mapLatexCommand(const QString &cmd, bool *handled)
{
    *handled = true;
    static const QHash<QString, QString> table = {
        { QStringLiteral("pi"), QStringLiteral("π") },
        { QStringLiteral("alpha"), QStringLiteral("α") },
        { QStringLiteral("beta"), QStringLiteral("β") },
        { QStringLiteral("gamma"), QStringLiteral("γ") },
        { QStringLiteral("delta"), QStringLiteral("δ") },
        { QStringLiteral("Delta"), QStringLiteral("Δ") },
        { QStringLiteral("theta"), QStringLiteral("θ") },
        { QStringLiteral("lambda"), QStringLiteral("λ") },
        { QStringLiteral("mu"), QStringLiteral("μ") },
        { QStringLiteral("sigma"), QStringLiteral("σ") },
        { QStringLiteral("phi"), QStringLiteral("φ") },
        { QStringLiteral("omega"), QStringLiteral("ω") },
        { QStringLiteral("infty"), QStringLiteral("∞") },
        { QStringLiteral("pm"), QStringLiteral("±") },
        { QStringLiteral("mp"), QStringLiteral("∓") },
        { QStringLiteral("cdot"), QStringLiteral("·") },
        { QStringLiteral("times"), QStringLiteral("×") },
        { QStringLiteral("div"), QStringLiteral("÷") },
        { QStringLiteral("le"), QStringLiteral("≤") },
        { QStringLiteral("leq"), QStringLiteral("≤") },
        { QStringLiteral("ge"), QStringLiteral("≥") },
        { QStringLiteral("geq"), QStringLiteral("≥") },
        { QStringLiteral("ne"), QStringLiteral("≠") },
        { QStringLiteral("neq"), QStringLiteral("≠") },
        { QStringLiteral("approx"), QStringLiteral("≈") },
        { QStringLiteral("sim"), QStringLiteral("∼") },
        { QStringLiteral("to"), QStringLiteral("→") },
        { QStringLiteral("rightarrow"), QStringLiteral("→") },
        { QStringLiteral("leftarrow"), QStringLiteral("←") },
        { QStringLiteral("leftrightarrow"), QStringLiteral("↔") },
        { QStringLiteral("Rightarrow"), QStringLiteral("⇒") },
        { QStringLiteral("Leftarrow"), QStringLiteral("⇐") },
        { QStringLiteral("Leftrightarrow"), QStringLiteral("⇔") },
        { QStringLiteral("sum"), QStringLiteral("∑") },
        { QStringLiteral("prod"), QStringLiteral("∏") },
        { QStringLiteral("int"), QStringLiteral("∫") },
        { QStringLiteral("ldots"), QStringLiteral("…") },
        { QStringLiteral("dots"), QStringLiteral("…") },
        { QStringLiteral("quad"), QStringLiteral("  ") },
        { QStringLiteral("qquad"), QStringLiteral("    ") },
        { QStringLiteral(","), QStringLiteral(" ") },
        { QStringLiteral(";"), QStringLiteral("  ") },
        { QStringLiteral(":"), QStringLiteral("  ") },
        { QStringLiteral("!"), QStringLiteral("") },
        { QStringLiteral("left"), QStringLiteral("") },
        { QStringLiteral("right"), QStringLiteral("") },
    };
    const auto it = table.constFind(cmd);
    if (it != table.constEnd()) {
        *handled = true;
        return it.value();
    }
    *handled = false;
    return QString();
}

struct LatexParser {
    const QString &src;
    int pos = 0;

    explicit LatexParser(const QString &s) : src(s) {}

    QString parse(bool stopAtBrace = false)
    {
        QString out;
        while (pos < src.size()) {
            const QChar c = src.at(pos);
            if (stopAtBrace && c == QLatin1Char('}')) {
                ++pos;
                break;
            }
            if (c == QLatin1Char('\\')) {
                out += parseCommand();
                continue;
            }
            if (c == QLatin1Char('{')) {
                ++pos;
                out += parse(true);
                continue;
            }
            if (c == QLatin1Char('}')) {
                ++pos;
                continue;
            }
            if (c == QLatin1Char('^') || c == QLatin1Char('_')) {
                const bool sup = (c == QLatin1Char('^'));
                ++pos;
                QString inner;
                if (pos < src.size() && src.at(pos) == QLatin1Char('{')) {
                    ++pos;
                    inner = parse(true);
                } else {
                    inner = parseSingle();
                }
                out += sup ? QStringLiteral("<sup>") + inner + QStringLiteral("</sup>")
                           : QStringLiteral("<sub>") + inner + QStringLiteral("</sub>");
                continue;
            }
            if (c == QLatin1Char('&')) {
                out += QStringLiteral("&nbsp;&nbsp;&nbsp;&nbsp;");
                ++pos;
                continue;
            }
            if (c == QLatin1Char('~')) {
                out += QStringLiteral("&nbsp;");
                ++pos;
                continue;
            }
            if (c == QLatin1Char('\n') || c == QLatin1Char('\r')) {
                out += QLatin1Char(' ');
                ++pos;
                continue;
            }
            out += escapeHtmlText(QString(c));
            ++pos;
        }
        return out;
    }

    QString parseSingle()
    {
        if (pos >= src.size()) return QString();
        if (src.at(pos) == QLatin1Char('\\')) return parseCommand();
        const QChar c = src.at(pos);
        ++pos;
        return escapeHtmlText(QString(c));
    }

    QString parseGroupRaw()
    {
        QString out;
        if (pos >= src.size()) return out;
        if (src.at(pos) == QLatin1Char('{')) {
            ++pos;
            int depth = 1;
            while (pos < src.size()) {
                const QChar c = src.at(pos);
                if (c == QLatin1Char('\\') && pos + 1 < src.size()) {
                    out += c;
                    out += src.at(pos + 1);
                    pos += 2;
                    continue;
                }
                if (c == QLatin1Char('{')) {
                    ++depth;
                    out += c;
                    ++pos;
                    continue;
                }
                if (c == QLatin1Char('}')) {
                    --depth;
                    ++pos;
                    if (depth == 0) break;
                    out += c;
                    continue;
                }
                out += c;
                ++pos;
            }
            return out;
        }
        return parseSingleRaw();
    }

    QString parseSingleRaw()
    {
        if (pos >= src.size()) return QString();
        if (src.at(pos) == QLatin1Char('\\')) {
            const int start = pos++;
            while (pos < src.size() && src.at(pos).isLetter()) ++pos;
            if (pos == start + 1) ++pos;
            return src.mid(start, pos - start);
        }
        return QString(src.at(pos++));
    }

    static bool needsParens(const QString &raw)
    {
        const QString t = raw.trimmed();
        if (t.isEmpty()) return false;
        if (t.size() > 1 && t.at(0) == QLatin1Char('-')) return true;
        for (const QChar c : t) {
            if (c == QLatin1Char('+') || c == QLatin1Char('-') || c == QLatin1Char('=')
                || c == QLatin1Char(' ') || c.unicode() == 0x00B1 || c.unicode() == 0x00B7)
                return true;
        }
        return false;
    }

    QString parseCommand()
    {
        ++pos;   // '\'
        if (pos >= src.size()) return QStringLiteral("\\");
        const QChar c = src.at(pos);
        if (!c.isLetter()) {
            ++pos;
            if (c == QLatin1Char('\\')) return QStringLiteral("<br/>");
            if (c == QLatin1Char('{') || c == QLatin1Char('}') || c == QLatin1Char('%')
                || c == QLatin1Char('$') || c == QLatin1Char('#') || c == QLatin1Char('&')
                || c == QLatin1Char('_'))
                return escapeHtmlText(QString(c));
            bool handled = false;
            const QString mapped = mapLatexCommand(QString(c), &handled);
            if (handled) return mapped;
            return escapeHtmlText(QString(c));
        }
        const int start = pos;
        while (pos < src.size() && src.at(pos).isLetter()) ++pos;
        const QString cmd = src.mid(start, pos - start);
        if (cmd == QLatin1String("frac")) {
            const QString aRaw = parseGroupRaw();
            const QString bRaw = parseGroupRaw();
            QString a = latexToHtml(aRaw);
            QString b = latexToHtml(bRaw);
            if (needsParens(aRaw)) a = QStringLiteral("(") + a + QStringLiteral(")");
            const QString bTrim = bRaw.trimmed();
            if (needsParens(bRaw) || (bTrim.size() > 1 && !bTrim.startsWith(QLatin1Char('('))))
                b = QStringLiteral("(") + b + QStringLiteral(")");
            return a + QStringLiteral(" / ") + b;
        }
        if (cmd == QLatin1String("sqrt")) {
            const QString raw = parseGroupRaw();
            return QStringLiteral("√(") + latexToHtml(raw) + QStringLiteral(")");
        }
        if (cmd == QLatin1String("text") || cmd == QLatin1String("mathrm")
            || cmd == QLatin1String("mathbf")) {
            const QString raw = parseGroupRaw();
            return escapeHtmlText(raw);
        }
        if (cmd == QLatin1String("begin") || cmd == QLatin1String("end")) {
            parseGroupRaw();
            return QString();
        }
        bool handled = false;
        const QString mapped = mapLatexCommand(cmd, &handled);
        if (handled) return mapped;
        return QStringLiteral("\\") + escapeHtmlText(cmd);
    }
};

QString latexToHtml(const QString &source)
{
    QString s = source;
    s.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    s.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    s = s.trimmed();
    LatexParser parser(s);
    return parser.parse(false);
}

// ---------------------------------------------------------------------
// 代码高亮
// ---------------------------------------------------------------------

enum class HighlightKind { None, CLike, Python, Shell, Json };

HighlightKind highlightKindFor(const QString &lang)
{
    const QString l = lang.trimmed().toLower();
    if (l == QLatin1String("c") || l == QLatin1String("h") || l == QLatin1String("cpp")
        || l == QLatin1String("c++") || l == QLatin1String("cc") || l == QLatin1String("cxx")
        || l == QLatin1String("hpp") || l == QLatin1String("cs") || l == QLatin1String("java")
        || l == QLatin1String("js") || l == QLatin1String("javascript")
        || l == QLatin1String("ts") || l == QLatin1String("typescript")
        || l == QLatin1String("rust") || l == QLatin1String("go"))
        return HighlightKind::CLike;
    if (l == QLatin1String("python") || l == QLatin1String("py"))
        return HighlightKind::Python;
    if (l == QLatin1String("bash") || l == QLatin1String("sh")
        || l == QLatin1String("shell") || l == QLatin1String("zsh"))
        return HighlightKind::Shell;
    if (l == QLatin1String("json"))
        return HighlightKind::Json;
    return HighlightKind::None;
}

bool isCKeyword(const QString &id)
{
    static const QSet<QString> words = {
        QStringLiteral("include"), QStringLiteral("define"), QStringLiteral("ifndef"),
        QStringLiteral("endif"), QStringLiteral("if"), QStringLiteral("else"),
        QStringLiteral("for"), QStringLiteral("while"), QStringLiteral("do"),
        QStringLiteral("switch"), QStringLiteral("case"), QStringLiteral("break"),
        QStringLiteral("continue"), QStringLiteral("return"), QStringLiteral("struct"),
        QStringLiteral("typedef"), QStringLiteral("static"), QStringLiteral("const"),
        QStringLiteral("void"), QStringLiteral("int"), QStringLiteral("char"),
        QStringLiteral("unsigned"), QStringLiteral("signed"), QStringLiteral("long"),
        QStringLiteral("short"), QStringLiteral("float"), QStringLiteral("double"),
        QStringLiteral("bool"), QStringLiteral("true"), QStringLiteral("false"),
        QStringLiteral("nullptr"), QStringLiteral("NULL"), QStringLiteral("uint8_t"),
        QStringLiteral("uint16_t"), QStringLiteral("uint32_t"), QStringLiteral("uint64_t"),
        QStringLiteral("int8_t"), QStringLiteral("int16_t"), QStringLiteral("int32_t"),
        QStringLiteral("int64_t"), QStringLiteral("size_t"), QStringLiteral("class"),
        QStringLiteral("public"), QStringLiteral("private"), QStringLiteral("protected"),
        QStringLiteral("template"), QStringLiteral("namespace"), QStringLiteral("using"),
        QStringLiteral("new"), QStringLiteral("delete"), QStringLiteral("auto"),
        QStringLiteral("enum"), QStringLiteral("union"), QStringLiteral("volatile"),
        QStringLiteral("extern"), QStringLiteral("inline"), QStringLiteral("sizeof"),
        QStringLiteral("goto"), QStringLiteral("default")
    };
    return words.contains(id);
}

bool isPythonKeyword(const QString &id)
{
    static const QSet<QString> words = {
        QStringLiteral("import"), QStringLiteral("from"), QStringLiteral("as"),
        QStringLiteral("def"), QStringLiteral("class"), QStringLiteral("return"),
        QStringLiteral("if"), QStringLiteral("elif"), QStringLiteral("else"),
        QStringLiteral("for"), QStringLiteral("while"), QStringLiteral("in"),
        QStringLiteral("range"), QStringLiteral("not"), QStringLiteral("and"),
        QStringLiteral("or"), QStringLiteral("is"), QStringLiteral("None"),
        QStringLiteral("True"), QStringLiteral("False"), QStringLiteral("try"),
        QStringLiteral("except"), QStringLiteral("pass"), QStringLiteral("break"),
        QStringLiteral("continue"), QStringLiteral("with"), QStringLiteral("lambda"),
        QStringLiteral("yield"), QStringLiteral("global"), QStringLiteral("nonlocal"),
        QStringLiteral("async"), QStringLiteral("await"), QStringLiteral("raise"),
        QStringLiteral("finally"), QStringLiteral("del"), QStringLiteral("assert")
    };
    return words.contains(id);
}

bool isShellKeyword(const QString &id)
{
    static const QSet<QString> words = {
        QStringLiteral("if"), QStringLiteral("then"), QStringLiteral("else"),
        QStringLiteral("elif"), QStringLiteral("fi"), QStringLiteral("for"),
        QStringLiteral("in"), QStringLiteral("do"), QStringLiteral("done"),
        QStringLiteral("while"), QStringLiteral("case"), QStringLiteral("esac"),
        QStringLiteral("function"), QStringLiteral("set"), QStringLiteral("export"),
        QStringLiteral("local"), QStringLiteral("echo"), QStringLiteral("mkdir"),
        QStringLiteral("cmake"), QStringLiteral("cd"), QStringLiteral("exit"),
        QStringLiteral("return"), QStringLiteral("read")
    };
    return words.contains(id);
}

QString spanToken(const QString &cls, const QString &text)
{
    return QStringLiteral("<span class=\"") + cls + QStringLiteral("\">")
        + escapeHtmlText(text) + QStringLiteral("</span>");
}

struct CodeHighlighter {
    HighlightKind kind;
    bool blockComment = false;

    QString run(const QString &code)
    {
        QString out;
        const int n = code.size();
        int i = 0;
        bool lineStart = true;
        while (i < n) {
            const QChar c = code.at(i);

            if (kind == HighlightKind::CLike && blockComment) {
                const int start = i;
                while (i < n) {
                    if (code.at(i) == QLatin1Char('*') && i + 1 < n
                        && code.at(i + 1) == QLatin1Char('/')) {
                        i += 2;
                        blockComment = false;
                        break;
                    }
                    ++i;
                }
                out += QStringLiteral("<span class=\"cm\">")
                    + escapeHtmlText(code.mid(start, i - start)) + QStringLiteral("</span>");
                continue;
            }

            if (c == QLatin1Char('\n')) {
                out += QLatin1Char('\n');
                ++i;
                lineStart = true;
                continue;
            }

            // 行注释
            if ((kind == HighlightKind::CLike || kind == HighlightKind::Json)
                && c == QLatin1Char('/') && i + 1 < n && code.at(i + 1) == QLatin1Char('/')) {
                const int start = i;
                while (i < n && code.at(i) != QLatin1Char('\n')) ++i;
                out += spanToken(QStringLiteral("cm"), code.mid(start, i - start));
                continue;
            }
            if (kind == HighlightKind::CLike && c == QLatin1Char('/') && i + 1 < n
                && code.at(i + 1) == QLatin1Char('*')) {
                blockComment = true;
                continue;
            }
            if ((kind == HighlightKind::Python || kind == HighlightKind::Shell)
                && c == QLatin1Char('#')) {
                const int start = i;
                while (i < n && code.at(i) != QLatin1Char('\n')) ++i;
                out += spanToken(QStringLiteral("cm"), code.mid(start, i - start));
                continue;
            }

            // 字符串
            if (kind == HighlightKind::Python
                && ((c == QLatin1Char('"') && code.mid(i, 3) == QStringLiteral("\"\"\""))
                    || (c == QLatin1Char('\'') && code.mid(i, 3) == QStringLiteral("'''")))) {
                const QString quote = code.mid(i, 3);
                const int start = i;
                i += 3;
                const int end = code.indexOf(quote, i);
                if (end >= 0) i = end + 3;
                else i = n;
                out += spanToken(QStringLiteral("str"), code.mid(start, i - start));
                continue;
            }
            if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
                const QChar quote = c;
                const int start = i++;
                bool closed = false;
                while (i < n) {
                    if (code.at(i) == QLatin1Char('\\') && i + 1 < n) {
                        i += 2;
                        continue;
                    }
                    if (code.at(i) == quote) {
                        ++i;
                        closed = true;
                        break;
                    }
                    if (code.at(i) == QLatin1Char('\n')) break;
                    ++i;
                }
                Q_UNUSED(closed);
                QString cls = QStringLiteral("str");
                if (kind == HighlightKind::Json && start >= 0) {
                    int j = i;
                    while (j < n && (code.at(j) == QLatin1Char(' ') || code.at(j) == QLatin1Char('\t')))
                        ++j;
                    if (j < n && code.at(j) == QLatin1Char(':'))
                        cls = QStringLiteral("key");
                }
                out += spanToken(cls, code.mid(start, i - start));
                continue;
            }

            // Shell 变量
            if (kind == HighlightKind::Shell && c == QLatin1Char('$')) {
                int j = i + 1;
                if (j < n && code.at(j) == QLatin1Char('{')) {
                    const int end = code.indexOf(QLatin1Char('}'), j);
                    j = end >= 0 ? end + 1 : n;
                } else if (j < n && code.at(j).isDigit()) {
                    while (j < n && code.at(j).isDigit()) ++j;
                } else {
                    while (j < n && (code.at(j).isLetterOrNumber() || code.at(j) == QLatin1Char('_')))
                        ++j;
                }
                out += spanToken(QStringLiteral("var"), code.mid(i, j - i));
                i = j;
                continue;
            }

            // C 预处理指令（#include / #define 等）
            if (kind == HighlightKind::CLike && c == QLatin1Char('#') && lineStart) {
                int j = i + 1;
                while (j < n && (code.at(j) == QLatin1Char(' ') || code.at(j) == QLatin1Char('\t')))
                    ++j;
                const int k = j;
                while (j < n && code.at(j).isLetter()) ++j;
                if (j > k) {
                    out += QStringLiteral("#");
                    out += spanToken(QStringLiteral("kw"), code.mid(k, j - k));
                    i = j;
                    lineStart = false;
                    continue;
                }
            }

            // 数字
            if (c.isDigit() && !(i > 0 && (code.at(i - 1).isLetterOrNumber()
                                          || code.at(i - 1) == QLatin1Char('_')))) {
                int j = i;
                if (j + 1 < n && code.at(j) == QLatin1Char('0')
                    && (code.at(j + 1) == QLatin1Char('x') || code.at(j + 1) == QLatin1Char('X'))) {
                    j += 2;
                    while (j < n && code.at(j).isDigit()) ++j;
                } else {
                    while (j < n && (code.at(j).isDigit() || code.at(j) == QLatin1Char('.'))) ++j;
                }
                out += spanToken(QStringLiteral("num"), code.mid(i, j - i));
                i = j;
                lineStart = false;
                continue;
            }

            // 标识符 / 关键字
            if (c.isLetter() || c == QLatin1Char('_')) {
                int j = i;
                while (j < n && (code.at(j).isLetterOrNumber() || code.at(j) == QLatin1Char('_'))) ++j;
                const QString word = code.mid(i, j - i);
                bool kw = false;
                if (kind == HighlightKind::CLike) kw = isCKeyword(word);
                else if (kind == HighlightKind::Python) kw = isPythonKeyword(word);
                else if (kind == HighlightKind::Shell) kw = isShellKeyword(word);
                else if (kind == HighlightKind::Json) {
                    kw = (word == QLatin1String("true") || word == QLatin1String("false")
                          || word == QLatin1String("null"));
                }
                if (kw) out += spanToken(QStringLiteral("kw"), word);
                else out += escapeHtmlText(word);
                i = j;
                lineStart = false;
                continue;
            }

            out += escapeHtmlText(QString(c));
            ++i;
            if (c != QLatin1Char(' ') && c != QLatin1Char('\t')) lineStart = false;
        }
        return out;
    }
};

QString highlightCode(const QString &code, const QString &lang)
{
    CodeHighlighter highlighter{ highlightKindFor(lang), false };
    if (highlighter.kind == HighlightKind::None)
        return escapeHtmlText(code);
    return highlighter.run(code);
}

// ---------------------------------------------------------------------
// 行内 Markdown 解析
// ---------------------------------------------------------------------

QString renderInline(const QString &text, MarkdownContext &ctx, bool inLink = false);

bool isTaskPrefix(const QString &text, bool *checked, QString *rest)
{
    if (text.size() < 3 || text.at(0) != QLatin1Char('[') || text.at(2) != QLatin1Char(']'))
        return false;
    const QChar mark = text.at(1);
    if (mark != QLatin1Char(' ') && mark != QLatin1Char('x') && mark != QLatin1Char('X'))
        return false;
    if (text.size() > 3 && !text.at(3).isSpace()) return false;
    *checked = (mark == QLatin1Char('x') || mark == QLatin1Char('X'));
    *rest = text.mid(3).trimmed();
    return true;
}

struct BracketMatch {
    bool found = false;
    int close = -1;
    QString content;
};

BracketMatch matchBracket(const QString &text, int openPos)
{
    BracketMatch out;
    if (openPos >= text.size() || text.at(openPos) != QLatin1Char('[')) return out;
    int depth = 1;
    int i = openPos + 1;
    while (i < text.size()) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('\\') && i + 1 < text.size()) {
            i += 2;
            continue;
        }
        if (c == QLatin1Char('`')) {
            int run = 1;
            while (i + run < text.size() && text.at(i + run) == QLatin1Char('`')) ++run;
            int j = i + run;
            int found = -1;
            while (j < text.size()) {
                if (text.at(j) == QLatin1Char('`')) {
                    int r = 1;
                    while (j + r < text.size() && text.at(j + r) == QLatin1Char('`')) ++r;
                    if (r == run) { found = j + r; break; }
                    j += r;
                } else {
                    ++j;
                }
            }
            if (found >= 0) i = found;
            else i += run;
            continue;
        }
        if (c == QLatin1Char('[')) ++depth;
        else if (c == QLatin1Char(']')) {
            --depth;
            if (depth == 0) {
                out.found = true;
                out.close = i;
                out.content = text.mid(openPos + 1, i - openPos - 1);
                return out;
            }
        }
        ++i;
    }
    return out;
}

BracketMatch matchParen(const QString &text, int openPos)
{
    BracketMatch out;
    if (openPos >= text.size() || text.at(openPos) != QLatin1Char('(')) return out;
    int depth = 1;
    int i = openPos + 1;
    bool inQuote = false;
    QChar quoteChar;
    while (i < text.size()) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('\\') && i + 1 < text.size()) {
            i += 2;
            continue;
        }
        if (inQuote) {
            if (c == quoteChar) inQuote = false;
            ++i;
            continue;
        }
        if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            inQuote = true;
            quoteChar = c;
            ++i;
            continue;
        }
        if (c == QLatin1Char('(')) ++depth;
        else if (c == QLatin1Char(')')) {
            --depth;
            if (depth == 0) {
                out.found = true;
                out.close = i;
                out.content = text.mid(openPos + 1, i - openPos - 1);
                return out;
            }
        }
        ++i;
    }
    return out;
}

QString parseLinkTarget(const QString &raw, QString *urlOut, QString *titleOut)
{
    QString s = raw.trimmed();
    QString url;
    QString title;
    if (s.startsWith(QLatin1Char('<'))) {
        const int end = s.indexOf(QLatin1Char('>'));
        if (end > 0) {
            url = s.mid(1, end - 1);
            s = s.mid(end + 1).trimmed();
        }
    }
    if (url.isEmpty()) {
        int split = -1;
        for (int i = 0; i < s.size(); ++i) {
            if (s.at(i).isSpace()) { split = i; break; }
        }
        if (split < 0) {
            url = s;
            s.clear();
        } else {
            url = s.left(split);
            s = s.mid(split).trimmed();
        }
    }
    if (!s.isEmpty()) {
        if (s.size() >= 2 && ((s.startsWith(QLatin1Char('"')) && s.endsWith(QLatin1Char('"')))
                              || (s.startsWith(QLatin1Char('\'')) && s.endsWith(QLatin1Char('\'')))
                              || (s.startsWith(QLatin1Char('(')) && s.endsWith(QLatin1Char(')')))))
            title = s.mid(1, s.size() - 2);
        else
            title = s;
    }
    if (urlOut) *urlOut = url;
    if (titleOut) *titleOut = title;
    return url;
}

bool tryParseLink(const QString &text, int i, MarkdownContext &ctx, bool inLink,
                  QString *htmlOut, int *nextIndex)
{
    const BracketMatch label = matchBracket(text, i);
    if (!label.found) return false;
    int after = label.close + 1;
    QString url;
    QString title;
    int end = after;

    if (after < text.size() && text.at(after) == QLatin1Char('(')) {
        const BracketMatch target = matchParen(text, after);
        if (!target.found) return false;
        parseLinkTarget(target.content, &url, &title);
        end = target.close + 1;
    } else if (after < text.size() && text.at(after) == QLatin1Char('[')) {
        const BracketMatch ref = matchBracket(text, after);
        if (!ref.found) return false;
        const QString refLabel = ref.content.trimmed().isEmpty()
            ? label.content : ref.content;
        const auto it = ctx.linkDefs.constFind(normLabel(refLabel));
        if (it == ctx.linkDefs.constEnd()) return false;
        url = it.value();
        end = ref.close + 1;
    } else {
        const auto it = ctx.linkDefs.constFind(normLabel(label.content));
        if (it == ctx.linkDefs.constEnd()) return false;
        url = it.value();
        end = after;
    }

    QString content = renderInline(label.content, ctx, true);
    if (content.isEmpty()) content = escapeHtmlText(url);
    htmlOut->clear();
    if (inLink) {
        *htmlOut = content;
    } else {
        *htmlOut = QStringLiteral("<a href=\"") + escapeHtmlText(url) + QStringLiteral("\">")
            + content + QStringLiteral("</a>");
    }
    *nextIndex = end;
    return true;
}

bool isAutoLinkInner(const QString &inner, QString *href, QString *label)
{
    const QString s = inner.trimmed();
    static const QRegularExpression urlRe(QStringLiteral("^https?://[^\\s<>]+$"),
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression mailRe(QStringLiteral("^[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\\.[A-Za-z]{2,}$"));
    if (urlRe.match(s).hasMatch()) {
        *href = s;
        *label = s;
        return true;
    }
    if (s.startsWith(QStringLiteral("mailto:"), Qt::CaseInsensitive)) {
        const QString addr = s.mid(7);
        if (mailRe.match(addr).hasMatch()) {
            *href = s;
            *label = addr;
            return true;
        }
    }
    if (mailRe.match(s).hasMatch()) {
        *href = QStringLiteral("mailto:") + s;
        *label = s;
        return true;
    }
    return false;
}

QString renderInline(const QString &text, MarkdownContext &ctx, bool inLink)
{
    QString out;
    const int n = text.size();
    int i = 0;

    auto findDelimiter = [&](int from, const QString &delim, bool underscore) -> int {
        int j = from;
        while (j + delim.size() <= n) {
            if (text.mid(j, delim.size()) == delim) {
                if (j > from && text.at(j - 1).isSpace()) {
                    j += delim.size();
                    continue;
                }
                if (underscore && j + delim.size() < n) {
                    const QChar prev = j > 0 ? text.at(j - 1) : QChar();
                    const QChar next = text.at(j + delim.size());
                    if (isAsciiAlnum(prev) && isAsciiAlnum(next)) {
                        j += delim.size();
                        continue;
                    }
                }
                return j;
            }
            if (text.at(j) == QLatin1Char('\\') && j + 1 < n) {
                j += 2;
                continue;
            }
            ++j;
        }
        return -1;
    };

    while (i < n) {
        const QChar c = text.at(i);

        if (c == QLatin1Char('\n')) {
            out += QStringLiteral("<br/>");
            ++i;
            continue;
        }

        // 反斜杠转义
        if (c == QLatin1Char('\\') && i + 1 < n && isEscapable(text.at(i + 1))) {
            out += escapeHtmlText(QString(text.at(i + 1)));
            i += 2;
            continue;
        }

        // 行内代码（支持多反引号）
        if (c == QLatin1Char('`')) {
            int run = 1;
            while (i + run < n && text.at(i + run) == QLatin1Char('`')) ++run;
            int j = i + run;
            int found = -1;
            while (j < n) {
                if (text.at(j) == QLatin1Char('`')) {
                    int r = 1;
                    while (j + r < n && text.at(j + r) == QLatin1Char('`')) ++r;
                    if (r == run) { found = j; break; }
                    j += r;
                } else {
                    ++j;
                }
            }
            if (found >= 0) {
                QString code = text.mid(i + run, found - i - run);
                code.replace(QLatin1Char('\n'), QLatin1Char(' '));
                if (code.size() >= 2 && code.startsWith(QLatin1Char(' '))
                    && code.endsWith(QLatin1Char(' ')) && !code.trimmed().isEmpty())
                    code = code.mid(1, code.size() - 2);
                out += QStringLiteral("<code>") + escapeHtmlText(code) + QStringLiteral("</code>");
                i = found + run;
                continue;
            }
            out += escapeHtmlText(text.mid(i, run));
            i += run;
            continue;
        }

        // 图片：保留 alt 文本作为占位提示
        if (c == QLatin1Char('!') && i + 1 < n && text.at(i + 1) == QLatin1Char('[')) {
            const BracketMatch alt = matchBracket(text, i + 1);
            if (alt.found && !inLink) {
                int after = alt.close + 1;
                QString url;
                int end = after;
                bool ok = false;
                if (after < n && text.at(after) == QLatin1Char('(')) {
                    const BracketMatch target = matchParen(text, after);
                    if (target.found) {
                        parseLinkTarget(target.content, &url, nullptr);
                        end = target.close + 1;
                        ok = true;
                    }
                } else if (after < n && text.at(after) == QLatin1Char('[')) {
                    const BracketMatch ref = matchBracket(text, after);
                    if (ref.found) {
                        const QString key = normLabel(ref.content.trimmed().isEmpty()
                                                      ? alt.content : ref.content);
                        if (ctx.linkDefs.contains(key)) {
                            url = ctx.linkDefs.value(key);
                            end = ref.close + 1;
                            ok = true;
                        }
                    }
                } else {
                    const auto it = ctx.linkDefs.constFind(normLabel(alt.content));
                    if (it != ctx.linkDefs.constEnd()) {
                        url = it.value();
                        end = after;
                        ok = true;
                    }
                }
                if (ok) {
                    QString caption = renderInline(alt.content, ctx, true).trimmed();
                    if (caption.isEmpty()) caption = QFileInfo(url).fileName();
                    if (caption.isEmpty()) caption = QStringLiteral("image");
                    out += QStringLiteral("<span class=\"img-alt\">▣ ")
                        + caption + QStringLiteral("</span>");
                    i = end;
                    continue;
                }
            }
        }

        // 脚注引用 [^id]
        if (c == QLatin1Char('[') && i + 1 < n && text.at(i + 1) == QLatin1Char('^')) {
            const int close = text.indexOf(QLatin1Char(']'), i + 2);
            if (close > i + 2) {
                const QString id = text.mid(i + 2, close - i - 2).trimmed();
                if (ctx.footnoteDefs.contains(id)) {
                    if (!ctx.footnoteNumbers.contains(id)) {
                        const int num = ctx.footnoteOrder.size() + 1;
                        ctx.footnoteNumbers.insert(id, num);
                        ctx.footnoteOrder.append(id);
                    }
                    const int num = ctx.footnoteNumbers.value(id);
                    out += QStringLiteral("<sup class=\"fnref\">[")
                        + QString::number(num) + QStringLiteral("]</sup>");
                    i = close + 1;
                    continue;
                }
            }
        }

        // 链接 [text](url) / [text][ref] / [ref]
        if (c == QLatin1Char('[')) {
            QString linkHtml;
            int next = i;
            if (tryParseLink(text, i, ctx, inLink, &linkHtml, &next)) {
                out += linkHtml;
                i = next;
                continue;
            }
        }

        // 自动链接 <https://...> / <mailto:...>
        if (c == QLatin1Char('<')) {
            const int close = text.indexOf(QLatin1Char('>'), i + 1);
            if (close > i + 1) {
                QString href, label;
                if (isAutoLinkInner(text.mid(i + 1, close - i - 1), &href, &label)) {
                    if (inLink) out += escapeHtmlText(label);
                    else out += QStringLiteral("<a href=\"") + escapeHtmlText(href)
                        + QStringLiteral("\">") + escapeHtmlText(label) + QStringLiteral("</a>");
                    i = close + 1;
                    continue;
                }
            }
        }

        // 裸链接
        if (!inLink && (c == QLatin1Char('h') || c == QLatin1Char('H'))
            && (text.mid(i, 7).compare(QStringLiteral("http://"), Qt::CaseInsensitive) == 0
                || text.mid(i, 8).compare(QStringLiteral("https://"), Qt::CaseInsensitive) == 0)) {
            int j = i;
            while (j < n && !text.at(j).isSpace()
                   && text.at(j) != QLatin1Char('<') && text.at(j) != QLatin1Char('>')
                   && text.at(j) != QLatin1Char('"'))
                ++j;
            while (j > i) {
                const QChar tail = text.at(j - 1);
                if (QStringLiteral(".,;:!?)]}").contains(tail)
                    || QStringLiteral("。，；：！？）】》」』、").contains(tail)) {
                    --j;
                    continue;
                }
                break;
            }
            const QString url = text.mid(i, j - i);
            if (url.size() > 8) {
                out += QStringLiteral("<a href=\"") + escapeHtmlText(url)
                    + QStringLiteral("\">") + escapeHtmlText(url) + QStringLiteral("</a>");
                i = j;
                continue;
            }
        }

        // 删除线 ~~text~~
        if (c == QLatin1Char('~') && i + 1 < n && text.at(i + 1) == QLatin1Char('~')) {
            const int close = findDelimiter(i + 2, QStringLiteral("~~"), false);
            if (close > i + 2) {
                out += QStringLiteral("<span class=\"strike\">")
                    + renderInline(text.mid(i + 2, close - i - 2), ctx, inLink)
                    + QStringLiteral("</span>");
                i = close + 2;
                continue;
            }
        }

        // 加粗 / 斜体
        if (c == QLatin1Char('*') || c == QLatin1Char('_')) {
            const bool underscore = (c == QLatin1Char('_'));
            bool canOpen = true;
            if (underscore && i > 0 && isAsciiAlnum(text.at(i - 1))) canOpen = false;
            if (canOpen && i + 1 < n && text.at(i + 1).isSpace()) canOpen = false;
            if (canOpen) {
                QString delim;
                QString openTag;
                QString closeTag;
                if (text.mid(i, 3) == QString(3, c) && i + 3 < n && !text.at(i + 3).isSpace()) {
                    delim = QString(3, c);
                    openTag = QStringLiteral("<b><i>");
                    closeTag = QStringLiteral("</i></b>");
                } else if (text.mid(i, 2) == QString(2, c) && i + 2 < n && !text.at(i + 2).isSpace()) {
                    delim = QString(2, c);
                    openTag = QStringLiteral("<b>");
                    closeTag = QStringLiteral("</b>");
                } else if (i + 1 < n && !text.at(i + 1).isSpace()) {
                    delim = QString(c);
                    openTag = QStringLiteral("<i>");
                    closeTag = QStringLiteral("</i>");
                }
                if (!delim.isEmpty()) {
                    const int close = findDelimiter(i + delim.size(), delim, underscore);
                    if (close > i + delim.size()) {
                        out += openTag
                            + renderInline(text.mid(i + delim.size(), close - i - delim.size()),
                                           ctx, inLink)
                            + closeTag;
                        i = close + delim.size();
                        continue;
                    }
                }
            }
        }

        // 行内公式 $...$
        if (c == QLatin1Char('$') && i + 1 < n && text.at(i + 1) != QLatin1Char('$')) {
            int close = -1;
            for (int j = i + 1; j < n; ++j) {
                if (text.at(j) == QLatin1Char('\\') && j + 1 < n) { ++j; continue; }
                if (text.at(j) == QLatin1Char('\n')) break;
                if (text.at(j) == QLatin1Char('$')) { close = j; break; }
            }
            if (close > i + 1) {
                const QString formula = text.mid(i + 1, close - i - 1).trimmed();
                if (!formula.isEmpty()) {
                    out += QStringLiteral("<span class=\"math-inline\">")
                        + latexToHtml(formula) + QStringLiteral("</span>");
                    i = close + 1;
                    continue;
                }
            }
        }

        out += escapeHtmlText(QString(c));
        ++i;
    }
    return out;
}

// ---------------------------------------------------------------------
// 表格 / 列表 / 块级解析
// ---------------------------------------------------------------------

QStringList splitTableRow(const QString &line)
{
    QString s = line.trimmed();
    if (s.startsWith(QLatin1Char('|'))) s.remove(0, 1);
    if (s.endsWith(QLatin1Char('|'))) {
        int slashes = 0;
        for (int p = s.size() - 2; p >= 0 && s.at(p) == QLatin1Char('\\'); --p) ++slashes;
        if (slashes % 2 == 0) s.chop(1);
    }
    QStringList cells;
    QString cur;
    bool inCode = false;
    int codeRun = 0;
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (c == QLatin1Char('\\') && i + 1 < s.size() && s.at(i + 1) == QLatin1Char('|')) {
            cur += QLatin1Char('|');
            ++i;
            continue;
        }
        if (c == QLatin1Char('`')) {
            int run = 1;
            while (i + run < s.size() && s.at(i + run) == QLatin1Char('`')) ++run;
            if (!inCode) { inCode = true; codeRun = run; }
            else if (run == codeRun) { inCode = false; codeRun = 0; }
            cur += s.mid(i, run);
            i += run - 1;
            continue;
        }
        if (c == QLatin1Char('|') && !inCode) {
            cells << cur.trimmed();
            cur.clear();
            continue;
        }
        cur += c;
    }
    cells << cur.trimmed();
    return cells;
}

bool isTableDelimiter(const QString &line, QVector<int> *aligns)
{
    if (!line.contains(QLatin1Char('|'))) return false;
    const QStringList cells = splitTableRow(line);
    if (cells.isEmpty()) return false;
    QVector<int> out;
    for (const QString &cell : cells) {
        QString c = cell.trimmed();
        if (c.isEmpty()) return false;
        bool left = false;
        bool right = false;
        if (c.startsWith(QLatin1Char(':'))) { left = true; c.remove(0, 1); }
        if (c.endsWith(QLatin1Char(':'))) { right = true; c.chop(1); }
        if (c.size() < 3) return false;
        for (const QChar ch : c)
            if (ch != QLatin1Char('-')) return false;
        int align = 0;
        if (left && right) align = 1;
        else if (right) align = 2;
        out.append(align);
    }
    if (aligns) *aligns = out;
    return true;
}

QString alignAttr(int align)
{
    if (align == 1) return QStringLiteral("center");
    if (align == 2) return QStringLiteral("right");
    return QStringLiteral("left");
}

int displayWidth(const QString &s)
{
    int w = 0;
    QString plain = s;
    plain.remove(QRegularExpression(QStringLiteral("<[^>]+>")));
    for (const QChar c : plain) {
        const ushort u = c.unicode();
        if (u >= 0x2E80) w += 2;
        else ++w;
    }
    return w;
}

struct ListGroup {
    bool ordered = false;
    int start = 1;
    struct Item {
        QString text;
        QVector<ListGroup> children;
    };
    QVector<Item> items;
};

QString renderListGroup(const ListGroup &group, MarkdownContext &ctx)
{
    const QString tag = group.ordered ? QStringLiteral("ol") : QStringLiteral("ul");
    QString html = QStringLiteral("<") + tag;
    if (group.ordered && group.start != 1)
        html += QStringLiteral(" start=\"") + QString::number(group.start) + QStringLiteral("\"");
    html += QStringLiteral(">");
    for (const ListGroup::Item &item : group.items) {
        QString text = joinParagraphLines(item.text.split(QLatin1Char('\n')));
        bool checked = false;
        QString rest;
        QString content;
        if (isTaskPrefix(text, &checked, &rest)) {
            content = QStringLiteral("<span class=\"task-box") + (checked ? QString() : QStringLiteral(" task-todo"))
                + QStringLiteral("\">") + (checked ? QStringLiteral("☑") : QStringLiteral("☐"))
                + QStringLiteral("</span> ") + renderInline(rest, ctx);
        } else {
            content = renderInline(text, ctx);
        }
        html += QStringLiteral("<li>") + content;
        for (const ListGroup &child : item.children)
            html += renderListGroup(child, ctx);
        html += QStringLiteral("</li>");
    }
    html += QStringLiteral("</") + tag + QStringLiteral(">");
    return html;
}

struct RawListItem {
    int indent = 0;
    bool ordered = false;
    int number = 1;
    QString text;
};

ListGroup parseListGroup(const QVector<RawListItem> &flat, int &idx, int indent, bool ordered)
{
    ListGroup group;
    group.ordered = ordered;
    if (idx < flat.size()) group.start = flat.at(idx).ordered ? flat.at(idx).number : 1;
    while (idx < flat.size()) {
        const RawListItem item = flat.at(idx);
        if (item.indent < indent) break;
        if (item.indent > indent) {
            if (group.items.isEmpty()) break;
            const int childIndent = item.indent;
            const bool childOrdered = item.ordered;
            group.items.last().children.append(
                parseListGroup(flat, idx, childIndent, childOrdered));
            continue;
        }
        if (item.ordered != ordered) break;
        ++idx;
        ListGroup::Item outItem;
        outItem.text = item.text;
        while (idx < flat.size() && flat.at(idx).indent > indent) {
            const int childIndent = flat.at(idx).indent;
            const bool childOrdered = flat.at(idx).ordered;
            outItem.children.append(parseListGroup(flat, idx, childIndent, childOrdered));
        }
        group.items.append(outItem);
    }
    return group;
}

bool isFenceOpen(const QString &line)
{
    return isFenceLine(line, nullptr, nullptr, nullptr, nullptr);
}

bool startsBlock(const QStringList &lines, int idx)
{
    if (idx >= lines.size()) return true;
    const QString &line = lines[idx];
    if (isBlank(line)) return true;
    if (isFenceOpen(line)) return true;
    if (line.trimmed().startsWith(QStringLiteral("$$"))) return true;
    static const QRegularExpression headingRe(QStringLiteral("^ {0,3}#{1,6}(?:[ \\t]+.*)?$"));
    if (headingRe.match(line).hasMatch()) return true;
    if (isHorizontalRule(line)) return true;
    if (isQuoteLine(line)) return true;
    if (parseListLine(line).valid) return true;
    if (line.contains(QLatin1Char('|')) && idx + 1 < lines.size()
        && isTableDelimiter(lines[idx + 1], nullptr))
        return true;
    return false;
}

QString renderBlocks(const QStringList &lines, MarkdownContext &ctx, int quoteDepth)
{
    QString html;
    const int n = lines.size();
    int i = 0;

    while (i < n) {
        const QString &line = lines.at(i);
        if (isBlank(line)) {
            ++i;
            continue;
        }

        // 围栏代码块
        if (isFenceOpen(line)) {
            QChar fenceChar;
            int fenceLen = 0;
            int indent = 0;
            QString info;
            isFenceLine(line, &fenceChar, &fenceLen, &info, &indent);
            QString lang = info.split(QRegularExpression(QStringLiteral("\\s+"))).value(0);
            ++i;
            QStringList codeLines;
            while (i < n) {
                QChar closeChar;
                int closeLen = 0;
                QString closeInfo;
                if (isFenceLine(lines[i], &closeChar, &closeLen, &closeInfo, nullptr)
                    && closeChar == fenceChar && closeLen >= fenceLen
                    && closeInfo.trimmed().isEmpty()) {
                    ++i;
                    break;
                }
                QString codeLine = lines[i];
                int strip = qMin(indent, leadingSpaces(codeLine));
                codeLine.remove(0, strip);
                codeLines << codeLine;
                ++i;
            }
            QString code = codeLines.join(QLatin1Char('\n'));
            QString box = QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\" class=\"codebox\">");
            if (!lang.trimmed().isEmpty()) {
                box += QStringLiteral("<tr><td class=\"codehead\">")
                    + escapeHtmlText(lang.trimmed().toUpper()) + QStringLiteral("</td></tr>");
            }
            box += QStringLiteral("<tr><td class=\"codecell\"><pre class=\"codepre\">")
                + highlightCode(code, lang) + QStringLiteral("</pre></td></tr></table>");
            html += box;
            continue;
        }

        // 块级公式 $$...$$
        if (line.trimmed().startsWith(QStringLiteral("$$"))) {
            QStringList parts;
            QString current = line;
            int start = current.indexOf(QStringLiteral("$$"));
            int end = current.indexOf(QStringLiteral("$$"), start + 2);
            if (end >= 0) {
                parts << current.mid(start + 2, end - start - 2);
                ++i;
            } else {
                const QString first = current.mid(start + 2);
                if (!first.trimmed().isEmpty()) parts << first;
                ++i;
                while (i < n) {
                    QString cur = lines.at(i);
                    const int close = cur.indexOf(QStringLiteral("$$"));
                    if (close >= 0) {
                        const QString before = cur.left(close);
                        if (!before.trimmed().isEmpty()) parts << before;
                        ++i;
                        break;
                    }
                    parts << cur;
                    ++i;
                }
            }
            const QString formula = parts.join(QLatin1Char('\n')).trimmed();
            html += QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\" class=\"mathbox\"><tr><td class=\"mathcell\">")
                + latexToHtml(formula) + QStringLiteral("</td></tr></table>");
            continue;
        }

        // 标题 # ~ ######
        static const QRegularExpression headingRe(QStringLiteral("^ {0,3}(#{1,6})[ \\t]+(.*)$"));
        const QRegularExpressionMatch hm = headingRe.match(line);
        if (hm.hasMatch()) {
            const int level = qBound(1, hm.captured(1).size(), 6);
            QString content = hm.captured(2).trimmed();
            content.remove(QRegularExpression(QStringLiteral("[ \\t]+#+[ \\t]*$")));
            html += QStringLiteral("<h%1>%2</h%1>")
                .arg(level).arg(renderInline(content, ctx));
            ++i;
            continue;
        }

        // Setext 标题
        if (i + 1 < n && !isBlank(line) && !isHorizontalRule(line)) {
            const QString next = lines.at(i + 1).trimmed();
            static const QRegularExpression setextRe(QStringLiteral("^(=+|-+)$"));
            const QRegularExpressionMatch sm = setextRe.match(next);
            if (sm.hasMatch() && !isBlank(line)) {
                const bool isH1 = sm.captured(1).startsWith(QLatin1Char('='));
                html += QStringLiteral("<h%1>%2</h%1>")
                    .arg(isH1 ? 1 : 2).arg(renderInline(line.trimmed(), ctx));
                i += 2;
                continue;
            }
        }

        // 分隔线
        if (isHorizontalRule(line)) {
            html += QStringLiteral("<hr/>");
            ++i;
            continue;
        }

        // 引用块（支持嵌套与列表、多段）
        if (isQuoteLine(line)) {
            QStringList inner;
            int j = i;
            while (j < n) {
                if (isQuoteLine(lines[j])) {
                    inner << stripQuotePrefix(lines[j]);
                    ++j;
                    continue;
                }
                if (isBlank(lines[j])) {
                    int k = j + 1;
                    while (k < n && isBlank(lines[k])) ++k;
                    if (k < n && isQuoteLine(lines[k])) {
                        inner << QString();
                        ++j;
                        continue;
                    }
                }
                break;
            }
            i = j;
            const int depth = quoteDepth + 1;
            const bool alt = (depth % 2 == 0);
            const QString innerHtml = renderBlocks(inner, ctx, quoteDepth + 1);
            if (!innerHtml.trimmed().isEmpty()) {
                html += QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\" class=\"quote\"><tr>")
                    + QStringLiteral("<td width=\"4\" class=\"") + (alt ? QStringLiteral("qbar2") : QStringLiteral("qbar")) + QStringLiteral("\"></td>")
                    + QStringLiteral("<td class=\"") + (alt ? QStringLiteral("qbody2") : QStringLiteral("qbody")) + QStringLiteral("\">")
                    + innerHtml + QStringLiteral("</td></tr></table>");
            }
            continue;
        }

        // 表格
        if (line.contains(QLatin1Char('|')) && i + 1 < n) {
            QVector<int> aligns;
            if (isTableDelimiter(lines.at(i + 1), &aligns)) {
                const QStringList headers = splitTableRow(line);
                const int cols = qMax(headers.size(), aligns.size());
                QVector<QStringList> rows;
                int j = i + 2;
                while (j < n) {
                    const QString &rowLine = lines.at(j);
                    if (isBlank(rowLine) || !rowLine.contains(QLatin1Char('|'))) break;
                    if (isFenceOpen(rowLine) || isHorizontalRule(rowLine)) break;
                    rows.append(splitTableRow(rowLine));
                    ++j;
                }
                i = j;
                if (cols > 0) {
                    QVector<int> widths(cols, 4);
                    auto updateWidths = [&](const QStringList &cells) {
                        for (int c = 0; c < qMin(cols, cells.size()); ++c)
                            widths[c] = qMax(widths[c], displayWidth(cells.at(c)));
                    };
                    updateWidths(headers);
                    for (const QStringList &r : rows) updateWidths(r);
                    // 计入左右单元格内边距，避免短列（如编号、版本号）被挤到逐字折行
                    QVector<double> weights(cols, 1.0);
                    double totalW = 0.0;
                    for (int c = 0; c < cols; ++c) {
                        weights[c] = qMax(4, widths[c]) + 7.0;
                        totalW += weights[c];
                    }
                    if (totalW <= 0.0) totalW = 1.0;
                    QVector<int> percents(cols, 0);
                    int used = 0;
                    for (int c = 0; c + 1 < cols; ++c) {
                        percents[c] = qMax(9, int(qRound(100.0 * weights[c] / totalW)));
                        used += percents[c];
                    }
                    while (used > 91 && cols > 1) {
                        int maxCol = 0;
                        for (int c = 1; c + 1 < cols; ++c)
                            if (percents[c] > percents[maxCol]) maxCol = c;
                        if (percents[maxCol] <= 9) break;
                        --percents[maxCol];
                        --used;
                    }
                    if (cols > 0)
                        percents[cols - 1] = qMax(9, 100 - used);
                    QString table = QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\" class=\"tbl\"><thead><tr>");
                    for (int c = 0; c < cols; ++c) {
                        const int align = c < aligns.size() ? aligns.at(c) : 0;
                        const QString h = c < headers.size() ? headers.at(c) : QString();
                        table += QStringLiteral("<th align=\"") + alignAttr(align)
                            + QStringLiteral("\" width=\"") + QString::number(percents.at(c))
                            + QStringLiteral("%\">") + renderInline(h, ctx) + QStringLiteral("</th>");
                    }
                    table += QStringLiteral("</tr></thead><tbody>");
                    for (int r = 0; r < rows.size(); ++r) {
                        table += r % 2 == 1 ? QStringLiteral("<tr class=\"alt\">") : QStringLiteral("<tr>");
                        const QStringList &cells = rows.at(r);
                        for (int c = 0; c < cols; ++c) {
                            const int align = c < aligns.size() ? aligns.at(c) : 0;
                            const QString cell = c < cells.size() ? cells.at(c) : QString();
                            table += QStringLiteral("<td align=\"") + alignAttr(align)
                                + QStringLiteral("\" width=\"") + QString::number(percents.at(c))
                                + QStringLiteral("%\">") + renderInline(cell, ctx) + QStringLiteral("</td>");
                        }
                        table += QStringLiteral("</tr>");
                    }
                    table += QStringLiteral("</tbody></table>");
                    html += table;
                    continue;
                }
            }
        }

        // 列表（支持多层嵌套、有序 / 无序 / 任务清单）
        if (parseListLine(line).valid) {
            const int baseIndent = parseListLine(line).indent;
            QVector<RawListItem> flat;
            int j = i;
            while (j < n) {
                const ListLine ll = parseListLine(lines.at(j));
                if (ll.valid) {
                    if (ll.indent < baseIndent) break;
                    // 收集列表项续行
                    QString text = ll.text;
                    ++j;
                    while (j < n) {
                        if (isBlank(lines.at(j))) break;
                        if (parseListLine(lines.at(j)).valid) break;
                        if (isFenceOpen(lines.at(j)) || isHorizontalRule(lines.at(j))
                            || isQuoteLine(lines.at(j)))
                            break;
                        const int nextIndent = leadingSpaces(lines.at(j));
                        if (nextIndent > ll.indent) {
                            text += QLatin1Char('\n');
                            text += lines.at(j).trimmed();
                            ++j;
                        } else {
                            break;
                        }
                    }
                    RawListItem item;
                    item.indent = ll.indent;
                    item.ordered = ll.ordered;
                    item.number = ll.number;
                    item.text = text;
                    flat.append(item);
                    continue;
                }
                if (isBlank(lines.at(j))) {
                    int k = j + 1;
                    while (k < n && isBlank(lines.at(k))) ++k;
                    if (k < n && parseListLine(lines.at(k)).valid
                        && parseListLine(lines.at(k)).indent >= baseIndent) {
                        ++j;
                        continue;
                    }
                }
                break;
            }
            i = j;
            if (!flat.isEmpty()) {
                int idx = 0;
                while (idx < flat.size()) {
                    const int indent = flat.at(idx).indent;
                    const bool ordered = flat.at(idx).ordered;
                    const ListGroup group = parseListGroup(flat, idx, indent, ordered);
                    if (!group.items.isEmpty()) html += renderListGroup(group, ctx);
                    else ++idx;
                }
            }
            continue;
        }

        // 定义列表：术语下一行以 ": " 开头
        if (i + 1 < n && !isBlank(line)
            && lines.at(i + 1).trimmed().startsWith(QStringLiteral(": "))
            && !isQuoteLine(line) && !isHorizontalRule(line)) {
            QString table = QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"0\" class=\"deflist\">");
            int j = i;
            while (j < n) {
                if (isBlank(lines.at(j))) break;
                const QString term = lines.at(j).trimmed();
                if (j + 1 >= n || !lines.at(j + 1).trimmed().startsWith(QStringLiteral(": ")))
                    break;
                ++j;
                bool first = true;
                while (j < n) {
                    const QString descLine = lines.at(j).trimmed();
                    if (!descLine.startsWith(QStringLiteral(": "))) break;
                    const QString desc = descLine.mid(2).trimmed();
                    table += QStringLiteral("<tr><td width=\"22%\" class=\"defterm\">")
                        + (first ? renderInline(term, ctx) : QString())
                        + QStringLiteral("</td><td class=\"defdesc\">")
                        + renderInline(desc, ctx) + QStringLiteral("</td></tr>");
                    first = false;
                    ++j;
                }
            }
            table += QStringLiteral("</table>");
            html += table;
            i = j;
            continue;
        }

        // 普通段落
        QStringList paraLines;
        while (i < n) {
            if (isBlank(lines.at(i))) break;
            if (!paraLines.isEmpty() && startsBlock(lines, i)) break;
            paraLines << lines.at(i);
            ++i;
        }
        if (!paraLines.isEmpty()) {
            const QString joined = joinParagraphLines(paraLines);
            html += QStringLiteral("<p>") + renderInline(joined, ctx) + QStringLiteral("</p>");
        }
    }
    return html;
}

} // namespace

namespace PdfDocument {

QString defaultCss()
{
    return QStringLiteral(
        "body{font-family:'Microsoft YaHei UI','Microsoft YaHei','Segoe UI';font-size:15px;color:#1f2937;line-height:1.6;}"
        "h1{font-size:27px;font-weight:700;color:#ffffff;background-color:#0e6fa6;margin-top:4px;margin-bottom:14px;padding:12px 16px;line-height:1.25;}"
        "h2{font-size:20px;font-weight:700;color:#0b5c8a;background-color:#eef7fd;margin-top:16px;margin-bottom:8px;padding:6px 10px;line-height:1.3;}"
        "h3{font-size:17px;font-weight:700;color:#0f2a43;margin-top:12px;margin-bottom:5px;line-height:1.35;}"
        "h4{font-size:15px;font-weight:700;color:#0e6fa6;margin-top:10px;margin-bottom:4px;line-height:1.35;}"
        "h5{font-size:14px;font-weight:700;color:#334155;margin-top:8px;margin-bottom:3px;line-height:1.35;}"
        "h6{font-size:13px;font-weight:700;color:#64748b;margin-top:8px;margin-bottom:3px;line-height:1.35;}"
        "p{margin-top:3px;margin-bottom:7px;line-height:1.65;}"
        "a{color:#0b66b8;text-decoration:underline;}"
        "b,strong{font-weight:700;}i,em{font-style:italic;}"
        ".strike{text-decoration:line-through;color:#7c8b99;}"
        "code{font-family:'Consolas','Courier New';font-size:12px;color:#c0264c;background-color:#f3f5f8;}"
        "pre{font-family:'Consolas','Courier New';font-size:12px;color:#1f2937;margin-top:0px;margin-bottom:0px;line-height:1.5;}"
        ".codepre{font-family:'Consolas','Courier New';font-size:12px;color:#1f2937;line-height:1.5;}"
        ".codebox{background-color:#f7f9fc;border:1px solid #d7e2ec;margin-top:6px;margin-bottom:10px;}"
        ".codehead{background-color:#eaf4fb;color:#0b5c8a;font-family:'Consolas','Segoe UI';font-size:11px;font-weight:700;padding:4px 10px;border:none;}"
        ".codecell{background-color:#f7f9fc;padding:8px 11px;border:none;}"
        ".kw{color:#0b63a8;font-weight:700;}.str{color:#b45309;}.cm{color:#6b8a78;font-style:italic;}"
        ".num{color:#8b5cf6;}.key{color:#0b63a8;}.var{color:#be3455;}"
        "table{border-collapse:collapse;margin-top:6px;margin-bottom:10px;}"
        "th{background-color:#0e6fa6;color:#ffffff;font-weight:700;padding:6px 9px;border:1px solid #0e6fa6;line-height:1.35;}"
        "td{padding:6px 9px;border:1px solid #d7e2ec;color:#1f2937;line-height:1.5;}"
        ".tbl tr.alt td{background-color:#f5f9fc;}"
        ".quote{border:none;background-color:#ffffff;margin-top:5px;margin-bottom:8px;}"
        ".qbar{background-color:#0e6fa6;padding:0px;border:none;}"
        ".qbody{background-color:#f2f8fc;padding:8px 12px;border:none;color:#334155;}"
        ".qbar2{background-color:#e0913a;padding:0px;border:none;}"
        ".qbody2{background-color:#fff8ee;padding:8px 12px;border:none;color:#475569;}"
        "blockquote{color:#475569;background-color:#f2f8fc;margin-left:12px;padding:8px 12px;}"
        ".deflist{border:none;margin-top:5px;margin-bottom:9px;}"
        ".defterm{width:22%;font-weight:700;color:#0f2a43;background-color:#f1f8fd;padding:5px 9px;border:1px solid #d7e2ec;}"
        ".defdesc{color:#475569;padding:5px 9px;border:1px solid #d7e2ec;}"
        ".mathbox{border:none;margin-top:6px;margin-bottom:10px;}"
        ".mathcell{background-color:#f7f5ff;border:1px solid #e2dcf7;padding:10px 14px;color:#3f2d7a;font-family:'Cambria Math','Microsoft YaHei UI';font-size:15px;text-align:center;}"
        ".math-inline{font-family:'Cambria Math','Microsoft YaHei UI';color:#5b3e96;}"
        "sup{font-size:10px;}.fnref{color:#0e6fa6;font-weight:700;}"
        "ul,ol{margin-top:4px;margin-bottom:8px;}li{margin-bottom:2px;line-height:1.55;}"
        ".task-box{color:#0e6fa6;font-weight:700;}.task-todo{color:#94a3b8;}"
        ".img-alt{color:#9a5b00;}"
        "hr{color:#cbd7e3;background-color:#cbd7e3;margin-top:12px;margin-bottom:12px;}"
        ".footnote-title{font-size:13px;font-weight:700;color:#0e6fa6;margin-top:6px;margin-bottom:4px;}"
        ".footnotes{background-color:#f8fafc;padding:6px 10px;}"
        ".footnote{font-size:12px;color:#64748b;margin-top:2px;margin-bottom:2px;}"
        ".plain{font-family:'Microsoft YaHei UI','Microsoft YaHei';font-size:14px;color:#334155;}");
}

QString markdownToHtml(const QString &markdown)
{
    MarkdownContext ctx;
    QStringList lines = prepareMarkdownLines(markdown, ctx);
    QString body = renderBlocks(lines, ctx, 0);

    if (!ctx.footnoteOrder.isEmpty()) {
        QString notes = QStringLiteral("<hr/><p class=\"footnote-title\">脚注</p><div class=\"footnotes\">");
        for (const QString &id : ctx.footnoteOrder) {
            const int num = ctx.footnoteNumbers.value(id);
            const QString text = ctx.footnoteDefs.value(id);
            notes += QStringLiteral("<p class=\"footnote\"><sup class=\"fnref\">[")
                + QString::number(num) + QStringLiteral("]</sup> ")
                + renderInline(text, ctx) + QStringLiteral("</p>");
        }
        notes += QStringLiteral("</div>");
        body += notes;
    }

    return QStringLiteral("<html><body>") + body + QStringLiteral("</body></html>");
}

QString plainTextToHtml(const QString &text)
{
    QString escaped = escapeHtmlText(text);
    escaped.replace(QLatin1Char('\n'), QStringLiteral("<br/>"));
    return QStringLiteral("<html><body><div class=\"plain\">%1</div></body></html>").arg(escaped);
}

namespace {

struct PdfOutlineEntry {
    QString title;
    int level = 1;
    int page = 0;
    qreal destY = 0.0;
};

struct PdfOutlineNode {
    QString title;
    int page = 0;
    qreal destY = 0.0;
    QVector<PdfOutlineNode> children;
    int objNum = 0;
    int descendants = 0;
};

// PDF 字符串：中文统一使用 UTF-16BE 带 BOM 的十六进制形式
QByteArray pdfUtf16Hex(const QString &text)
{
    const QString s = text.simplified();
    QByteArray out("<FEFF");
    static const char *hex = "0123456789ABCDEF";
    for (const QChar ch : s) {
        const ushort u = ch.unicode();
        out.append(hex[(u >> 12) & 0xF]);
        out.append(hex[(u >> 8) & 0xF]);
        out.append(hex[(u >> 4) & 0xF]);
        out.append(hex[u & 0xF]);
    }
    out.append('>');
    return out;
}

// 给 QPdfWriter 生成的 PDF 以增量更新方式写入书签大纲（Outlines）
bool injectPdfOutlines(const QString &pdfPath, const QVector<PdfOutlineEntry> &entries,
                       qreal pageHeightPt)
{
    if (entries.isEmpty()) return true;
    QFile in(pdfPath);
    if (!in.open(QIODevice::ReadOnly)) return false;
    const QByteArray original = in.readAll();
    in.close();

    const QString text = QString::fromLatin1(original);
    const int sxPos = text.lastIndexOf(QStringLiteral("startxref"));
    if (sxPos < 0) return false;
    static const QRegularExpression sxRe(QStringLiteral("startxref\\s+(\\d+)"));
    const QRegularExpressionMatch sxm = sxRe.match(text.mid(sxPos, 80));
    if (!sxm.hasMatch()) return false;
    const qint64 oldXref = sxm.captured(1).toLongLong();
    if (oldXref <= 0 || oldXref >= original.size()) return false;

    const int trailerPos = text.indexOf(QStringLiteral("trailer"), int(oldXref));
    if (trailerPos < 0) return false;
    const int tStart = text.indexOf(QStringLiteral("<<"), trailerPos);
    const int tEnd = tStart >= 0 ? text.indexOf(QStringLiteral(">>"), tStart) : -1;
    if (tStart < 0 || tEnd < 0) return false;
    const QString trailerDict = text.mid(tStart, tEnd - tStart + 2);
    const QRegularExpression sizeRe(QStringLiteral("/Size\\s+(\\d+)"));
    const QRegularExpressionMatch sm = sizeRe.match(trailerDict);
    if (!sm.hasMatch()) return false;
    const int oldSize = sm.captured(1).toInt();
    const QRegularExpression rootRe(QStringLiteral("/Root\\s+(\\d+)\\s+0\\s+R"));
    const QRegularExpressionMatch rm = rootRe.match(trailerDict);
    if (!rm.hasMatch()) return false;
    const int catalogObj = rm.captured(1).toInt();
    const QRegularExpression infoRe(QStringLiteral("/Info\\s+(\\d+\\s+0\\s+R)"));
    const QRegularExpressionMatch im = infoRe.match(trailerDict);
    const QString infoRef = im.hasMatch() ? im.captured(1) : QString();
    const QRegularExpression idRe(QStringLiteral("/ID\\s*\\[([^\\]]*)\\]"),
                                  QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch idm = idRe.match(trailerDict);
    const QString idValue = idm.hasMatch() ? idm.captured(1) : QString();

    auto objectBody = [&](int objNum, QString *body) {
        const QRegularExpression re(
            QStringLiteral("(?:^|\\n)%1 0 obj\\s*(<<.*?>>)\\s*endobj").arg(objNum),
            QRegularExpression::DotMatchesEverythingOption);
        const QRegularExpressionMatch m = re.match(text);
        if (!m.hasMatch()) return false;
        *body = m.captured(1);
        return true;
    };

    QString catalogBody;
    if (!objectBody(catalogObj, &catalogBody)) return false;
    const QRegularExpression pagesRe(QStringLiteral("/Pages\\s+(\\d+)\\s+0\\s+R"));
    const QRegularExpressionMatch pm = pagesRe.match(catalogBody);
    if (!pm.hasMatch()) return false;
    QString pagesBody;
    if (!objectBody(pm.captured(1).toInt(), &pagesBody)) return false;
    const QRegularExpression kidsRe(QStringLiteral("/Kids\\s*\\[(.*?)\\]"),
                                    QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch km = kidsRe.match(pagesBody);
    if (!km.hasMatch()) return false;
    QVector<int> pageObjs;
    const QRegularExpression refRe(QStringLiteral("(\\d+)\\s+0\\s+R"));
    auto refs = refRe.globalMatch(km.captured(1));
    while (refs.hasNext()) pageObjs.append(refs.next().captured(1).toInt());
    if (pageObjs.isEmpty()) return false;

    QVector<PdfOutlineNode> roots;
    std::function<QVector<PdfOutlineNode>(int &, int)> parseNodes =
        [&](int &i, int parentLevel) -> QVector<PdfOutlineNode> {
            QVector<PdfOutlineNode> nodes;
            while (i < entries.size() && entries.at(i).level > parentLevel) {
                PdfOutlineNode node;
                node.title = entries.at(i).title;
                node.page = entries.at(i).page;
                node.destY = entries.at(i).destY;
                const int myLevel = entries.at(i).level;
                ++i;
                node.children = parseNodes(i, myLevel);
                nodes.append(node);
            }
            return nodes;
        };
    int entryIdx = 0;
    roots = parseNodes(entryIdx, 0);
    if (roots.isEmpty()) return false;

    std::function<void(QVector<PdfOutlineNode> &)> sanitize =
        [&](QVector<PdfOutlineNode> &nodes) {
            for (PdfOutlineNode &n : nodes) {
                n.page = qBound(0, n.page, int(pageObjs.size()) - 1);
                n.destY = qBound(0.0, n.destY, pageHeightPt);
                sanitize(n.children);
            }
        };
    sanitize(roots);

    int nextId = qMax(oldSize, 1);
    const int outlineRootId = nextId++;
    std::function<void(QVector<PdfOutlineNode> &)> assignIds =
        [&](QVector<PdfOutlineNode> &nodes) {
            for (PdfOutlineNode &n : nodes) {
                n.objNum = nextId++;
                assignIds(n.children);
            }
        };
    assignIds(roots);

    std::function<int(QVector<PdfOutlineNode> &)> calcDescendants =
        [&](QVector<PdfOutlineNode> &nodes) -> int {
            int total = 0;
            for (PdfOutlineNode &n : nodes) {
                const int childTotal = calcDescendants(n.children);
                n.descendants = childTotal;
                total += 1 + childTotal;
            }
            return total;
        };
    const int totalItems = calcDescendants(roots);

    QByteArray append("\n");
    const qint64 baseOffset = original.size();
    QMap<int, qint64> offsets;
    auto addObject = [&](int objNum, const QByteArray &body) {
        offsets.insert(objNum, baseOffset + append.size());
        append += QByteArray::number(objNum) + " 0 obj\n" + body + "\nendobj\n";
    };
    auto ref = [](int id) { return QByteArray::number(id) + " 0 R"; };

    std::function<void(const QVector<PdfOutlineNode> &, int)> writeNodes =
        [&](const QVector<PdfOutlineNode> &nodes, int parentId) {
            for (int i = 0; i < nodes.size(); ++i) {
                const PdfOutlineNode &n = nodes.at(i);
                QByteArray dict = "<<\n/Title " + pdfUtf16Hex(n.title) + "\n";
                dict += "/Parent " + ref(parentId) + "\n";
                if (i > 0) dict += "/Prev " + ref(nodes.at(i - 1).objNum) + "\n";
                if (i + 1 < nodes.size())
                    dict += "/Next " + ref(nodes.at(i + 1).objNum) + "\n";
                if (!n.children.isEmpty()) {
                    dict += "/First " + ref(n.children.first().objNum) + "\n";
                    dict += "/Last " + ref(n.children.last().objNum) + "\n";
                    if (n.descendants > 0)
                        dict += "/Count " + QByteArray::number(n.descendants) + "\n";
                }
                const int pageObj = pageObjs.at(qBound(0, n.page, int(pageObjs.size()) - 1));
                dict += "/Dest [ " + ref(pageObj) + " /XYZ null "
                    + QByteArray::number(double(n.destY), 'f', 2) + " null ]\n>>";
                addObject(n.objNum, dict);
                writeNodes(n.children, n.objNum);
            }
        };
    QByteArray rootDict = "<<\n/Type /Outlines\n/First " + ref(roots.first().objNum)
        + "\n/Last " + ref(roots.last().objNum)
        + "\n/Count " + QByteArray::number(totalItems) + "\n>>";
    addObject(outlineRootId, rootDict);
    writeNodes(roots, outlineRootId);

    QByteArray newCatalog = catalogBody.toLatin1().trimmed();
    if (newCatalog.endsWith(">>")) newCatalog.chop(2);
    newCatalog = newCatalog.trimmed();
    newCatalog += "\n/Outlines " + ref(outlineRootId)
        + "\n/PageMode /UseOutlines\n>>";
    addObject(catalogObj, newCatalog);

    const qint64 xrefOffset = baseOffset + append.size();
    append += "xref\n0 1\n0000000000 65535 f \n";
    const QList<int> ids = offsets.keys();
    for (int i = 0; i < ids.size();) {
        const int start = ids.at(i);
        int end = start;
        int j = i;
        while (j + 1 < ids.size() && ids.at(j + 1) == end + 1) {
            ++j;
            end = ids.at(j);
        }
        append += QByteArray::number(start) + " " + QByteArray::number(end - start + 1) + "\n";
        for (int id = start; id <= end; ++id) {
            append += QByteArray::number(offsets.value(id)).rightJustified(10, '0');
            append += " 00000 n \n";
        }
        i = j + 1;
    }
    const int newSize = qMax(oldSize, nextId);
    append += "trailer\n<<\n/Size " + QByteArray::number(newSize) + "\n";
    append += "/Root " + ref(catalogObj) + "\n";
    if (!infoRef.isEmpty()) append += "/Info " + infoRef.toLatin1() + "\n";
    if (!idValue.isEmpty()) append += "/ID [" + idValue.toLatin1() + "]\n";
    append += "/Prev " + QByteArray::number(oldXref) + "\n>>\n";
    append += "startxref\n" + QByteArray::number(xrefOffset) + "\n%%EOF\n";

    QFile out(pdfPath);
    if (!out.open(QIODevice::WriteOnly)) return false;
    const qint64 w1 = out.write(original);
    const qint64 w2 = out.write(append);
    out.close();
    return w1 == original.size() && w2 == append.size();
}

QString extractHtmlTitle(const QString &html)
{
    static const QRegularExpression titleRe(
        QStringLiteral("<title[^>]*>(.*?)</title>"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch m = titleRe.match(html);
    if (!m.hasMatch()) return QString();
    QString t = m.captured(1);
    t.remove(QRegularExpression(QStringLiteral("<[^>]+>")));
    t.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    t.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
    t.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
    t.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    t.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    return t.simplified();
}

} // namespace

bool writeTextPdf(const QString &outPath, const QString &html, const QString &css, QString *error)
{
    QDir().mkpath(QFileInfo(outPath).absolutePath());
    QPdfWriter writer(outPath);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(12, 12, 12, 12), QPageLayout::Millimeter);
    writer.setResolution(96);   // CSS px 按 96 DPI 映射，避免文字偏小

    // 手动分页绘制：QTextDocument::print 会额外叠加约 2cm 页边距，
    // 改为按 writer 的可用区域分页，由页面设置精确控制上下左右留白。
    const QRect paintRect = writer.pageLayout().paintRectPixels(writer.resolution());
    const qreal footerHeight = 24.0;
    const QSizeF pageSize(paintRect.width(), qMax(200, paintRect.height() - int(footerHeight)));

    // 分页优化：代码块尽量不被拦腰截断，标题不单独留在页尾
    struct BlockInfo {
        QRectF rect;
        int headingLevel = 0;
        bool empty = true;
        QString text;
    };
    struct TableInfo {
        qreal top = 0.0;
        qreal bottom = 0.0;
        int firstBlock = -1;
    };
    struct LayoutScan {
        QVector<BlockInfo> blocks;
        QVector<TableInfo> tables;
        QVector<int> headingOrdinal;
        int headingCount = 0;
    };

    auto collectHeadings = [](const QString &source, QVector<int> *out) {
        out->clear();
        const int n = source.size();
        int i = 0;
        while (i < n) {
            const int pos = source.indexOf(QStringLiteral("<h"), i);
            if (pos < 0) break;
            if (pos + 2 < n && source.at(pos + 2).isDigit()
                && source.at(pos + 2) >= QLatin1Char('1') && source.at(pos + 2) <= QLatin1Char('6')) {
                const QChar after = pos + 3 < n ? source.at(pos + 3) : QLatin1Char('>');
                if (after == QLatin1Char('>') || after.isSpace()) {
                    const int end = source.indexOf(QLatin1Char('>'), pos + 2);
                    if (end > pos) {
                        out->append(pos);
                        i = end + 1;
                        continue;
                    }
                }
            }
            i = pos + 2;
        }
    };

    auto collectCodeboxes = [](const QString &source, QVector<int> *out) {
        out->clear();
        const int n = source.size();
        int i = 0;
        while (i < n) {
            const int pos = source.indexOf(QStringLiteral("<table"), i);
            if (pos < 0) break;
            const int end = source.indexOf(QLatin1Char('>'), pos);
            if (end < 0) break;
            const QString tag = source.mid(pos, end - pos + 1);
            if (tag.contains(QStringLiteral("class=\"codebox\""), Qt::CaseInsensitive))
                out->append(pos);
            i = end + 1;
        }
    };

    auto isMonoBlock = [](const QTextBlock &block) {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it) {
            if (!it.fragment().isValid()) continue;
            const QString family = it.fragment().charFormat().font().family();
            if (family.contains(QStringLiteral("Consolas"), Qt::CaseInsensitive)
                || family.contains(QStringLiteral("Courier"), Qt::CaseInsensitive))
                return true;
        }
        return false;
    };

    auto scanHtml = [&](const QString &sourceHtml) {
        LayoutScan result;
        QTextDocument probe;
        probe.setDefaultStyleSheet(css);
        probe.setDocumentMargin(0);
        probe.setHtml(sourceHtml);
        probe.setPageSize(pageSize);
        Q_UNUSED(probe.pageCount());
        QAbstractTextDocumentLayout *layout = probe.documentLayout();

        QHash<QTextTable *, int> tableIds;
        int blockIdx = 0;
        for (QTextBlock b = probe.begin(); b.isValid(); b = b.next(), ++blockIdx) {
            BlockInfo info;
            info.rect = layout->blockBoundingRect(b);
            info.headingLevel = b.blockFormat().headingLevel();
            info.empty = b.text().trimmed().isEmpty();
            info.text = b.text();
            QTextCursor cursor(b);
            QTextTable *table = cursor.currentTable();
            if (table && table->columns() == 1 && isMonoBlock(b)) {
                int id = -1;
                if (!tableIds.contains(table)) {
                    id = result.tables.size();
                    tableIds.insert(table, id);
                    TableInfo ti;
                    ti.top = info.rect.top();
                    ti.bottom = info.rect.bottom();
                    ti.firstBlock = blockIdx;
                    result.tables.append(ti);
                } else {
                    id = tableIds.value(table);
                    TableInfo &ti = result.tables[id];
                    ti.top = qMin(ti.top, info.rect.top());
                    ti.bottom = qMax(ti.bottom, info.rect.bottom());
                }
            }
            result.blocks.append(info);
            if (info.headingLevel > 0) {
                result.headingOrdinal.append(result.headingCount);
                ++result.headingCount;
            } else {
                result.headingOrdinal.append(-1);
            }
        }
        return result;
    };

    const QString sourceHtml = html;
    QVector<int> headingPositions;
    QVector<int> codeboxPositions;
    collectHeadings(sourceHtml, &headingPositions);
    collectCodeboxes(sourceHtml, &codeboxPositions);

    const qreal pageH = pageSize.height();
    auto pageIndexOf = [pageH](qreal y) {
        return int(std::floor(qMax<qreal>(0.0, y) / pageH + 0.0001));
    };

    auto findBreaks = [&](const LayoutScan &scan, QVector<bool> *markHeading,
                          QVector<bool> *markCodebox) {
        markHeading->assign(headingPositions.size(), false);
        markCodebox->assign(codeboxPositions.size(), false);
        const int blockCount = scan.blocks.size();

        // 1) 标题与其后正文分处两页时，将标题（连同紧邻的上级标题）移到下一页
        if (headingPositions.size() == scan.headingCount) {
            for (int bi = 0; bi < blockCount; ++bi) {
                if (scan.blocks.at(bi).headingLevel <= 0) continue;
                const int curH = scan.headingOrdinal.at(bi);
                int next = bi + 1;
                while (next < blockCount && scan.blocks.at(next).empty) ++next;
                if (next >= blockCount) continue;
                const int pHead = pageIndexOf(scan.blocks.at(bi).rect.top());
                const int pNext = pageIndexOf(scan.blocks.at(next).rect.top());
                const qreal localTop = scan.blocks.at(bi).rect.top() - pHead * pageH;
                qreal firstLineHeight = 20.0;
                if (scan.blocks.at(next).rect.height() > 0.0 && scan.blocks.at(next).rect.height() < 60.0)
                    firstLineHeight = scan.blocks.at(next).rect.height();
                else
                    firstLineHeight = 20.0;
                const qreal pageEnd = (pHead + 1) * pageH;
                const bool nextOnLaterPage = pNext > pHead
                    || (scan.blocks.at(next).rect.top() + firstLineHeight > pageEnd + 0.5);
                if (!nextOnLaterPage || localTop <= 2.0) continue;
                int targetH = curH;
                int prev = bi - 1;
                while (prev >= 0) {
                    if (scan.blocks.at(prev).empty) { --prev; continue; }
                    if (scan.blocks.at(prev).headingLevel <= 0) break;
                    if (pageIndexOf(scan.blocks.at(prev).rect.top()) != pHead) break;
                    const int prevH = scan.headingOrdinal.at(prev);
                    if (prevH >= 0) targetH = prevH;
                    --prev;
                }
                if (targetH >= 0 && targetH < markHeading->size())
                    (*markHeading)[targetH] = true;
            }
        }

        // 2) 代码块跨页时，若整体能放入一页，则连同上方的标题一起移到下一页
        if (codeboxPositions.size() == scan.tables.size()) {
            for (int ti = 0; ti < scan.tables.size(); ++ti) {
                const TableInfo &t = scan.tables.at(ti);
                const qreal total = t.bottom - t.top;
                if (total <= 0.0 || total > pageH - 20.0) continue;
                const int pTop = pageIndexOf(t.top);
                const int pBottom = pageIndexOf(t.bottom - 0.5);
                if (pTop == pBottom) continue;
                if (t.top - pTop * pageH <= 2.0) continue;
                int firstHeading = -1;
                qreal headingHeight = 0.0;
                int probeIdx = t.firstBlock - 1;
                while (probeIdx >= 0) {
                    if (scan.blocks.at(probeIdx).empty) { --probeIdx; continue; }
                    if (scan.blocks.at(probeIdx).headingLevel <= 0) break;
                    if (pageIndexOf(scan.blocks.at(probeIdx).rect.top()) != pTop) break;
                    const int hOrd = scan.headingOrdinal.at(probeIdx);
                    if (hOrd >= 0 && hOrd < headingPositions.size()) {
                        firstHeading = hOrd;
                        headingHeight += scan.blocks.at(probeIdx).rect.height();
                    }
                    --probeIdx;
                }
                if (total + headingHeight > pageH - 40.0) continue;
                if (firstHeading >= 0) {
                    if (firstHeading < markHeading->size())
                        (*markHeading)[firstHeading] = true;
                } else if (ti < markCodebox->size()) {
                    (*markCodebox)[ti] = true;
                }
            }
        }
    };

    const QString breakMarker = QStringLiteral(
        "<div style=\"page-break-before:always;height:0px;margin:0px;padding:0px;\"></div>");

    QSet<int> brokenHeadings;
    QSet<int> brokenCodeboxes;
    auto buildHtml = [&]() {
        QVector<int> positions;
        for (int h : brokenHeadings)
            if (h >= 0 && h < headingPositions.size()) positions.append(headingPositions.at(h));
        for (int c : brokenCodeboxes)
            if (c >= 0 && c < codeboxPositions.size()) positions.append(codeboxPositions.at(c));
        std::sort(positions.begin(), positions.end(), std::greater<int>());
        QString out = sourceHtml;
        for (int pos : positions) out.insert(pos, breakMarker);
        return out;
    };

    QString finalHtml = sourceHtml;
    LayoutScan currentScan;
    for (int pass = 0; pass < 8; ++pass) {
        currentScan = scanHtml(finalHtml);
        QVector<bool> markH;
        QVector<bool> markC;
        findBreaks(currentScan, &markH, &markC);
        bool added = false;
        for (int h = 0; h < markH.size(); ++h) {
            if (markH.at(h) && !brokenHeadings.contains(h)) {
                brokenHeadings.insert(h);
                added = true;
            }
        }
        for (int c = 0; c < markC.size(); ++c) {
            if (markC.at(c) && !brokenCodeboxes.contains(c)) {
                brokenCodeboxes.insert(c);
                added = true;
            }
        }
        if (!added) break;
        finalHtml = buildHtml();
    }

    // 清理因后续分页变化而不再需要的分页标记，避免留下大片空白页。
    // 仅对“上一页还有足够空位容纳该元素”的标记做移除验证，减少重复排版开销。
    auto hasLayoutIssue = [&](const LayoutScan &scan) {
        QVector<bool> markH;
        QVector<bool> markC;
        findBreaks(scan, &markH, &markC);
        for (bool b : markH) if (b) return true;
        for (bool b : markC) if (b) return true;
        return false;
    };
    auto freeSpaceBeforePage = [&](const LayoutScan &scan, int page) {
        const qreal limit = page * pageH;
        qreal maxBottom = 0.0;
        if (page > 0) {
            for (const BlockInfo &b : scan.blocks) {
                if (b.rect.top() < limit - 0.5)
                    maxBottom = qMax(maxBottom, b.rect.bottom());
            }
        }
        return limit - maxBottom;
    };

    bool changed = true;
    for (int round = 0; round < 2 && changed; ++round) {
        changed = false;
        const QVector<int> hs = QVector<int>(brokenHeadings.begin(), brokenHeadings.end());
        for (int h : hs) {
            qreal headingHeight = 0.0;
            int headingPage = -1;
            for (int bi = 0; bi < currentScan.blocks.size(); ++bi) {
                if (currentScan.headingOrdinal.at(bi) != h) continue;
                const BlockInfo &b = currentScan.blocks.at(bi);
                headingHeight = b.rect.height();
                headingPage = pageIndexOf(b.rect.top());
                break;
            }
            if (headingPage < 0) continue;
            if (freeSpaceBeforePage(currentScan, headingPage) < headingHeight + 36.0)
                continue;
            brokenHeadings.remove(h);
            const QString testHtml = buildHtml();
            const LayoutScan testScan = scanHtml(testHtml);
            if (hasLayoutIssue(testScan)) {
                brokenHeadings.insert(h);
            } else {
                finalHtml = testHtml;
                currentScan = testScan;
                changed = true;
            }
        }
        const QVector<int> cs = QVector<int>(brokenCodeboxes.begin(), brokenCodeboxes.end());
        for (int c : cs) {
            if (c < 0 || c >= currentScan.tables.size()) continue;
            const TableInfo &t = currentScan.tables.at(c);
            const int page = pageIndexOf(t.top);
            const qreal total = t.bottom - t.top;
            if (freeSpaceBeforePage(currentScan, page) < total + 36.0)
                continue;
            brokenCodeboxes.remove(c);
            const QString testHtml = buildHtml();
            const LayoutScan testScan = scanHtml(testHtml);
            if (hasLayoutIssue(testScan)) {
                brokenCodeboxes.insert(c);
            } else {
                finalHtml = testHtml;
                currentScan = testScan;
                changed = true;
            }
        }
    }
    finalHtml = buildHtml();
    QTextDocument doc;
    doc.setDefaultStyleSheet(css);
    doc.setDocumentMargin(0);   // 页边距统一由页面设置控制，避免叠加默认文档边距
    doc.setHtml(finalHtml);
    doc.setPageSize(pageSize);

    const int pageCount = qMax(1, doc.pageCount());

    // 收集标题大纲与文档元数据
    const qreal pageHeightPt = writer.pageLayout().fullRectPoints().height();
    const qreal topMarginPt = paintRect.top() * 72.0 / qMax(1, writer.resolution());
    QVector<PdfOutlineEntry> outlineEntries;
    {
        QAbstractTextDocumentLayout *layout = doc.documentLayout();
        for (QTextBlock b = doc.begin(); b.isValid(); b = b.next()) {
            const int level = b.blockFormat().headingLevel();
            if (level <= 0) continue;
            const QString title = b.text().trimmed();
            if (title.isEmpty()) continue;
            const QRectF rect = layout->blockBoundingRect(b);
            int page = int(std::floor(rect.top() / pageSize.height() + 0.0001));
            page = qBound(0, page, pageCount - 1);
            const qreal localTop = rect.top() - page * pageSize.height();
            const qreal yFromTop = topMarginPt + localTop * 72.0 / qMax(1, writer.resolution());
            const qreal destY = qBound(0.0, pageHeightPt - yFromTop, pageHeightPt);
            PdfOutlineEntry entry;
            entry.title = title;
            entry.level = level;
            entry.page = page;
            entry.destY = destY;
            outlineEntries.append(entry);
        }
    }
    QString docTitle = extractHtmlTitle(html);
    if (docTitle.isEmpty() && !outlineEntries.isEmpty())
        docTitle = outlineEntries.first().title;
    if (docTitle.isEmpty())
        docTitle = QFileInfo(outPath).completeBaseName();
    writer.setTitle(docTitle);
    writer.setCreator(QStringLiteral("LumoDock"));

    QPainter painter(&writer);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QFont footerFont(QStringLiteral("Microsoft YaHei UI"));
    footerFont.setPixelSize(11);
    for (int page = 0; page < pageCount; ++page) {
        if (page > 0) writer.newPage();
        painter.save();
        painter.translate(0, -page * pageSize.height());
        doc.drawContents(&painter,
                         QRectF(0, page * pageSize.height(), pageSize.width(), pageSize.height()));
        painter.restore();

        painter.save();
        painter.setFont(footerFont);
        painter.setPen(QColor(QStringLiteral("#8a98a8")));
        const QString footer = QStringLiteral("%1 / %2").arg(page + 1).arg(pageCount);
        painter.drawText(QRectF(0, pageSize.height() + 3, pageSize.width() - 2, footerHeight - 4),
                         Qt::AlignRight | Qt::AlignVCenter, footer);
        painter.restore();
    }
    painter.end();

    if (!outlineEntries.isEmpty())
        injectPdfOutlines(outPath, outlineEntries, pageHeightPt);

    const QFileInfo written(outPath);
    if (!written.exists() || written.size() <= 0) {
        if (error)
            *error = QCoreApplication::translate("PdfConvertWindow", "无法写入 PDF 文件");
        return false;
    }
    return true;
}

} // namespace PdfDocument
