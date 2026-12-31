#include "pdfconvert.h"

#include "state.h"
#include "themes.h"
#include "dialog.h"
#include "pdfdocument.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QHBoxLayout>
#include <QImage>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QMouseEvent>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QXmlStreamReader>
#include <functional>

namespace {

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

bool readTextFile(const QString &path, QString *text)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    QByteArray data = file.readAll();
    if (data.contains('\0')) return false;   // 二进制文件按不支持处理
    if (data.startsWith("\xEF\xBB\xBF")) data.remove(0, 3);
    QString content = QString::fromUtf8(data);
    if (content.startsWith(QChar(0xFEFF))) content.remove(0, 1);
    if (text) *text = content;
    return true;
}

bool isImageSuffix(const QString &suffix)
{
    static const QStringList imageSuffixes = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("bmp"), QStringLiteral("gif"), QStringLiteral("webp"),
        QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("svg"),
        QStringLiteral("ico")
    };
    return imageSuffixes.contains(suffix);
}

QString uniquePdfPath(const QString &sourcePath)
{
    const QFileInfo info(sourcePath);
    const QString base = info.absolutePath() + QLatin1Char('/') + info.completeBaseName();
    QString candidate = base + QStringLiteral(".pdf");
    for (int i = 2; QFileInfo::exists(candidate); ++i)
        candidate = QStringLiteral("%1 (%2).pdf").arg(base).arg(i);
    return candidate;
}

bool writeImagePdf(const QString &sourcePath, const QString &outPath, QString *error)
{
    QImageReader reader(sourcePath);
    reader.setAutoTransform(true);
    const QImage image = reader.read();
    if (image.isNull()) {
        if (error) *error = QCoreApplication::translate("PdfConvertWindow", "无法读取图片：%1").arg(reader.errorString());
        return false;
    }

    QDir().mkpath(QFileInfo(outPath).absolutePath());
    QPdfWriter writer(outPath);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setResolution(96);
    QPainter painter(&writer);
    if (!painter.isActive()) {
        if (error) *error = QCoreApplication::translate("PdfConvertWindow", "无法创建 PDF 文件");
        return false;
    }
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const int margin = qRound(6.0 / 25.4 * writer.resolution());
    const QRect area(margin, margin,
                     qMax(1, writer.width() - 2 * margin),
                     qMax(1, writer.height() - 2 * margin));
    QSize scaled = image.size();
    scaled.scale(area.size(), Qt::KeepAspectRatio);
    const QRect target(area.x() + (area.width() - scaled.width()) / 2,
                       area.y() + (area.height() - scaled.height()) / 2,
                       scaled.width(), scaled.height());
    painter.drawImage(target, image);
    painter.end();

    const QFileInfo written(outPath);
    if (!written.exists() || written.size() <= 0) {
        if (error) *error = QCoreApplication::translate("PdfConvertWindow", "无法写入 PDF 文件");
        return false;
    }
    return true;
}

QString pdfTr(const char *text)
{
    return QCoreApplication::translate("PdfConvertWindow", text);
}

// PowerShell -EncodedCommand 需要 UTF-16LE 小端字节序的 Base64
QString encodedPowerShell(const QString &script)
{
    const char *raw = reinterpret_cast<const char *>(script.utf16());
    const QByteArray utf16(raw, script.size() * 2);
    return QString::fromLatin1(utf16.toBase64());
}

bool runProcess(const QString &program, const QStringList &args, int timeoutMs,
                int *exitCode = nullptr)
{
    QProcess proc;
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(program, args);
    if (!proc.waitForStarted(5000)) return false;
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(1000);
        return false;
    }
    if (exitCode) *exitCode = proc.exitCode();
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

QString findLibreOffice()
{
    for (const QString &name : { QStringLiteral("soffice"), QStringLiteral("libreoffice") }) {
        const QString path = QStandardPaths::findExecutable(name);
        if (!path.isEmpty()) return path;
    }
    const QStringList candidates = {
        QStringLiteral("C:/Program Files/LibreOffice/program/soffice.exe"),
        QStringLiteral("C:/Program Files (x86)/LibreOffice/program/soffice.exe"),
    };
    for (const QString &path : candidates)
        if (QFileInfo::exists(path)) return path;
    return QString();
}

// 开源方案 LibreOffice headless：兼容 DOC/DOCX/XLS/XLSX/PPT/PPTX/ODT 等，保真度高
bool convertWithLibreOffice(const QString &sourcePath, const QString &outPath, QString *error)
{
    const QString soffice = findLibreOffice();
    if (soffice.isEmpty()) return false;
    QTemporaryDir tempDir;
    if (!tempDir.isValid()) return false;
    const QString profileDir = tempDir.filePath(QStringLiteral("profile"));
    QDir().mkpath(profileDir);
    const QString profileUrl = QUrl::fromLocalFile(profileDir).toString(QUrl::FullyEncoded);
    int code = -1;
    const bool started = runProcess(soffice, {
        QStringLiteral("--headless"),
        QStringLiteral("--norestore"),
        QStringLiteral("--nolockcheck"),
        QStringLiteral("-env:UserInstallation=%1").arg(profileUrl),
        QStringLiteral("--convert-to"), QStringLiteral("pdf"),
        QStringLiteral("--outdir"), tempDir.path(),
        sourcePath
    }, 120000, &code);
    if (!started) {
        if (error) *error = pdfTr("LibreOffice 转换失败");
        return false;
    }
    const QFileInfoList outputs = QDir(tempDir.path()).entryInfoList(
        QStringList() << QStringLiteral("*.pdf"), QDir::Files);
    if (outputs.isEmpty()) {
        if (error) *error = pdfTr("LibreOffice 未生成 PDF");
        return false;
    }
    QFile::remove(outPath);
    if (!QFile::copy(outputs.first().absoluteFilePath(), outPath)) {
        if (error) *error = pdfTr("无法写入 PDF 文件");
        return false;
    }
    return QFileInfo(outPath).size() > 0;
}

// Windows 常见方案（类似 docx2pdf）：通过 Microsoft Office COM 导出 PDF
bool convertWithOfficeCom(const QString &group, const QString &sourcePath,
                          const QString &outPath, QString *error)
{
    QString script;
    if (group == QLatin1String("word")) {
        script = QStringLiteral(
            "$ErrorActionPreference = 'Stop'\n"
            "$app = $null\n"
            "try {\n"
            "  $app = New-Object -ComObject Word.Application\n"
            "  $app.Visible = $false\n"
            "  $app.DisplayAlerts = 0\n"
            "  $doc = $app.Documents.Open($env:LUMODOCK_SRC, $false, $true)\n"
            "  # WPS 等生成的交叉引用域缓存结果本身正确，但 Word 重新计算会报非法开关；\n"
            "  # 锁定缓存结果有效的 REF / NOTEREF / PAGEREF 域，导出时即可保留原本的角标。\n"
            "  try {\n"
            "    foreach ($f in $doc.Fields) {\n"
            "      $code = $f.Code.Text\n"
            "      $res = $f.Result.Text\n"
            "      if ($code -match '^\\s*(REF|NOTEREF|PAGEREF)\\b' -and $res -notmatch '错误|Error!') {\n"
            "        $f.Locked = $true\n"
            "      } elseif ($f.Locked) {\n"
            "        $f.Locked = $false\n"
            "      }\n"
            "    }\n"
            "  } catch { }\n"
            "  # PDF 导出：包含文档属性 / 结构标签 / 缺失字体位图 / 由标题样式生成书签大纲\n"
            "  $doc.ExportAsFixedFormat($env:LUMODOCK_DST, 17, $false, 0, 0, 1, 1, 0, $true, $true, 1, $true, $true, $false)\n"
            "  $doc.Close($false)\n"
            "  $app.Quit()\n"
            "  exit 0\n"
            "} catch {\n"
            "  try { if ($app) { $app.Quit() } } catch { }\n"
            "  [Console]::Error.WriteLine($_.Exception.Message)\n"
            "  exit 1\n"
            "}\n");
    } else if (group == QLatin1String("excel")) {
        script = QStringLiteral(
            "$ErrorActionPreference = 'Stop'\n"
            "$app = $null\n"
            "try {\n"
            "  $app = New-Object -ComObject Excel.Application\n"
            "  $app.Visible = $false\n"
            "  $app.DisplayAlerts = $false\n"
            "  $book = $app.Workbooks.Open($env:LUMODOCK_SRC, 0, $true)\n"
            "  $book.ExportAsFixedFormat(0, $env:LUMODOCK_DST)\n"
            "  $book.Close($false)\n"
            "  $app.Quit()\n"
            "  exit 0\n"
            "} catch {\n"
            "  try { if ($app) { $app.Quit() } } catch { }\n"
            "  [Console]::Error.WriteLine($_.Exception.Message)\n"
            "  exit 1\n"
            "}\n");
    } else {
        script = QStringLiteral(
            "$ErrorActionPreference = 'Stop'\n"
            "$app = $null\n"
            "try {\n"
            "  $app = New-Object -ComObject PowerPoint.Application\n"
            "  $pres = $app.Presentations.Open($env:LUMODOCK_SRC, $true, $false, $false)\n"
            "  $pres.SaveAs($env:LUMODOCK_DST, 32)\n"
            "  $pres.Close()\n"
            "  $app.Quit()\n"
            "  exit 0\n"
            "} catch {\n"
            "  try { if ($app) { $app.Quit() } } catch { }\n"
            "  [Console]::Error.WriteLine($_.Exception.Message)\n"
            "  exit 1\n"
            "}\n");
    }

    QString program = QStringLiteral("powershell.exe");
    QStringList args = {
        QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
        QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
        QStringLiteral("-EncodedCommand"), encodedPowerShell(script)
    };
    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LUMODOCK_SRC"), QDir::toNativeSeparators(sourcePath));
    env.insert(QStringLiteral("LUMODOCK_DST"), QDir::toNativeSeparators(outPath));
    proc.setProcessEnvironment(env);
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(program, args);
    if (!proc.waitForStarted(5000)) {
        if (error) *error = pdfTr("无法调用 Microsoft Office 转换");
        return false;
    }
    if (!proc.waitForFinished(120000)) {
        proc.kill();
        proc.waitForFinished(1000);
        if (error) *error = pdfTr("Microsoft Office 转换超时");
        return false;
    }
    if (proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0
        && QFileInfo::exists(outPath) && QFileInfo(outPath).size() > 0)
        return true;
    if (error) *error = pdfTr("Microsoft Office 转换失败或未安装");
    return false;
}

// 内置 DOCX 回退：用 PowerShell 解压取出 word/document.xml
bool extractDocxDocumentXml(const QString &sourcePath, QByteArray *xmlOut)
{
    QTemporaryDir tempDir;
    if (!tempDir.isValid()) return false;
    const QString xmlPath = tempDir.filePath(QStringLiteral("document.xml"));
    const QString script = QStringLiteral(
        "$ErrorActionPreference = 'Stop'\n"
        "try {\n"
        "  Add-Type -AssemblyName System.IO.Compression.FileSystem\n"
        "  $zip = [System.IO.Compression.ZipFile]::OpenRead($env:LUMODOCK_SRC)\n"
        "  try {\n"
        "    $entry = $zip.Entries | Where-Object { $_.FullName -eq 'word/document.xml' } | Select-Object -First 1\n"
        "    if (-not $entry) { throw 'not a valid docx' }\n"
        "    [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $env:LUMODOCK_OUT, $true)\n"
        "  } finally { $zip.Dispose() }\n"
        "} catch { [Console]::Error.WriteLine($_.Exception.Message); exit 1 }\n");
    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LUMODOCK_SRC"), QDir::toNativeSeparators(sourcePath));
    env.insert(QStringLiteral("LUMODOCK_OUT"), QDir::toNativeSeparators(xmlPath));
    proc.setProcessEnvironment(env);
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(QStringLiteral("powershell.exe"), {
        QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
        QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
        QStringLiteral("-EncodedCommand"), encodedPowerShell(script)
    });
    if (!proc.waitForStarted(5000)) return false;
    if (!proc.waitForFinished(60000)) {
        proc.kill();
        proc.waitForFinished(1000);
        return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) return false;
    QFile file(xmlPath);
    if (!file.open(QIODevice::ReadOnly)) return false;
    *xmlOut = file.readAll();
    return !xmlOut->isEmpty();
}

// 将 DOCX 的 document.xml 轻量转换为 HTML（段落、标题、列表、粗斜体、表格）
QString docxXmlToHtml(const QByteArray &xmlBytes)
{
    QXmlStreamReader xml(xmlBytes);
    QString html = QStringLiteral("<html><body>");
    bool inParagraph = false;
    bool inText = false;
    bool inRunProps = false;
    bool bold = false;
    bool italic = false;
    bool listItem = false;
    QString paragraphStyle;
    QString paragraph;

    auto appendParagraph = [&]{
        if (!inParagraph) return;
        if (!paragraph.trimmed().isEmpty() || listItem) {
            QString tag = QStringLiteral("p");
            const QString style = paragraphStyle.trimmed();
            if (style.compare(QStringLiteral("Title"), Qt::CaseInsensitive) == 0) {
                tag = QStringLiteral("h1");
            } else if (style.compare(QStringLiteral("Subtitle"), Qt::CaseInsensitive) == 0) {
                tag = QStringLiteral("h2");
            } else if (style.contains(QStringLiteral("Heading"), Qt::CaseInsensitive)
                       || style.startsWith(QStringLiteral("标题"))) {
                int level = 1;
                for (const QChar ch : style) {
                    if (ch >= QLatin1Char('1') && ch <= QLatin1Char('6')) {
                        level = ch.digitValue();
                        break;
                    }
                }
                tag = QStringLiteral("h%1").arg(level);
            }
            html += QStringLiteral("<") + tag + QStringLiteral(">")
                + (listItem ? QStringLiteral("• ") : QString()) + paragraph
                + QStringLiteral("</") + tag + QStringLiteral(">");
        }
        paragraph.clear();
        paragraphStyle.clear();
        listItem = false;
        inParagraph = false;
    };

    while (!xml.atEnd()) {
        const QXmlStreamReader::TokenType token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QString name = xml.name().toString();
            if (name == QLatin1String("p")) {
                appendParagraph();
                inParagraph = true;
                paragraph.clear();
                paragraphStyle.clear();
                listItem = false;
            } else if (inParagraph && name == QLatin1String("pStyle")) {
                paragraphStyle = xml.attributes().value(QLatin1String("val")).toString();
            } else if (inParagraph && name == QLatin1String("numPr")) {
                listItem = true;
            } else if (name == QLatin1String("r")) {
                bold = false;
                italic = false;
                inRunProps = false;
            } else if (name == QLatin1String("rPr")) {
                inRunProps = true;
            } else if (inRunProps && name == QLatin1String("b")) {
                const QString val = xml.attributes().value(QLatin1String("val")).toString();
                bold = !(val == QLatin1String("0")
                         || val.compare(QStringLiteral("false"), Qt::CaseInsensitive) == 0);
            } else if (inRunProps && name == QLatin1String("i")) {
                const QString val = xml.attributes().value(QLatin1String("val")).toString();
                italic = !(val == QLatin1String("0")
                           || val.compare(QStringLiteral("false"), Qt::CaseInsensitive) == 0);
            } else if (inParagraph && name == QLatin1String("t")) {
                inText = true;
            } else if (inParagraph && (name == QLatin1String("br")
                                       || name == QLatin1String("cr"))) {
                paragraph += QStringLiteral("<br/>");
            } else if (inParagraph && name == QLatin1String("tab")) {
                paragraph += QStringLiteral("&nbsp;&nbsp;&nbsp;&nbsp;");
            } else if (name == QLatin1String("tbl")) {
                appendParagraph();
                html += QStringLiteral("<table border=\"1\" cellspacing=\"0\" cellpadding=\"4\">");
            } else if (name == QLatin1String("tr")) {
                html += QStringLiteral("<tr>");
            } else if (name == QLatin1String("tc")) {
                html += QStringLiteral("<td>");
            }
        } else if (token == QXmlStreamReader::EndElement) {
            const QString name = xml.name().toString();
            if (name == QLatin1String("t")) {
                inText = false;
            } else if (name == QLatin1String("rPr")) {
                inRunProps = false;
            } else if (name == QLatin1String("p")) {
                appendParagraph();
            } else if (name == QLatin1String("tc")) {
                html += QStringLiteral("</td>");
            } else if (name == QLatin1String("tr")) {
                html += QStringLiteral("</tr>");
            } else if (name == QLatin1String("tbl")) {
                html += QStringLiteral("</table>");
            }
        } else if (token == QXmlStreamReader::Characters) {
            if (inText && inParagraph) {
                QString escaped = escapeHtmlText(xml.text().toString());
                if (bold) escaped = QStringLiteral("<b>") + escaped + QStringLiteral("</b>");
                if (italic) escaped = QStringLiteral("<i>") + escaped + QStringLiteral("</i>");
                paragraph += escaped;
            }
        }
    }
    html += QStringLiteral("</body></html>");
    return html;
}

// 清理 DOCX 域代码中 Word 不认识的 \* 格式开关（如交叉引用角标变成
// 「错误!不能识别的开关参数。」），生成临时副本交给 Office / LibreOffice 重新计算域。
bool prepareDocxFriendlyCopy(const QString &sourcePath, const QString &outPath)
{
    const QString script = QString::fromUtf8(R"PS(
$ErrorActionPreference = 'Stop'
$script:known = @{
    'MERGEFORMAT' = $true; 'CHARFORMAT' = $true
    'MERGEFORMATINET' = $true; 'CHARFORMATINET' = $true
    'ARABIC' = $true; 'ARABICDASH' = $true
    'ALPHABETIC' = $true; 'ALPHABETICDASH' = $true
    'ROMAN' = $true; 'ROMANDASH' = $true
    'ORDINAL' = $true; 'CARDTEXT' = $true; 'ORDTEXT' = $true
    'HEX' = $true; 'DOLLARTEXT' = $true
    'CAPS' = $true; 'FIRSTCAP' = $true; 'UPPER' = $true; 'LOWER' = $true
    'ARABICABJAD' = $true; 'HEBREW1' = $true; 'HEBREW2' = $true
    'HINDI' = $true; 'HINDIARABIC' = $true; 'HINDIWORDS' = $true
    'THAI' = $true; 'VIETNAMESE' = $true; 'SYMBOL' = $true; 'WINGDINGS' = $true
}
function Sanitize-FieldXml([string]$xmlText) {
    $instrPattern = '(?s)(<w:instrText\b[^>]*>)(.*?)(</w:instrText>)'
    $switchPattern = '\\\*\s*([^\s\\}]+)'
    return [regex]::Replace($xmlText, $instrPattern, {
        param($m)
        $inner = $m.Groups[2].Value
        $fixed = [regex]::Replace($inner, $switchPattern, {
            param($sm)
            $tok = $sm.Groups[1].Value
            if ($script:known.ContainsKey($tok.ToUpperInvariant())) { return $sm.Value }
            return ''
        })
        return $m.Groups[1].Value + $fixed + $m.Groups[3].Value
    })
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
$files = @()
$zip = [System.IO.Compression.ZipFile]::OpenRead($env:LUMODOCK_SRC)
try {
    foreach ($entry in $zip.Entries) {
        if ($entry.FullName -notmatch '^word/.*\.xml$') { continue }
        $stream = $entry.Open()
        $sr = New-Object System.IO.StreamReader($stream, [System.Text.Encoding]::UTF8)
        $text = $sr.ReadToEnd()
        $sr.Close()
        $stream.Close()
        if ($text -notmatch 'instrText') { continue }
        $fixed = Sanitize-FieldXml $text
        if ($fixed -ne $text) {
            $files += @{ Name = $entry.FullName; Text = $fixed }
        }
    }
} finally {
    $zip.Dispose()
}
if ($files.Count -eq 0) { exit 3 }
Copy-Item -LiteralPath $env:LUMODOCK_SRC -Destination $env:LUMODOCK_DST -Force
$zip = [System.IO.Compression.ZipFile]::Open($env:LUMODOCK_DST, 'Update')
try {
    foreach ($f in $files) {
        $entry = $zip.GetEntry($f.Name)
        if ($entry) { $entry.Delete() }
        $newEntry = $zip.CreateEntry($f.Name, [System.IO.Compression.CompressionLevel]::Optimal)
        $sw = New-Object System.IO.StreamWriter($newEntry.Open(), (New-Object System.Text.UTF8Encoding($false)))
        $sw.Write($f.Text)
        $sw.Close()
    }
} finally {
    $zip.Dispose()
}
exit 0
)PS");

    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LUMODOCK_SRC"), QDir::toNativeSeparators(sourcePath));
    env.insert(QStringLiteral("LUMODOCK_DST"), QDir::toNativeSeparators(outPath));
    proc.setProcessEnvironment(env);
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(QStringLiteral("powershell.exe"), {
        QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
        QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
        QStringLiteral("-EncodedCommand"), encodedPowerShell(script)
    });
    if (!proc.waitForStarted(5000)) return false;
    if (!proc.waitForFinished(60000)) {
        proc.kill();
        proc.waitForFinished(1000);
        return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) return false;
    const QFileInfo fixed(outPath);
    return fixed.exists() && fixed.size() > 0;
}

struct ResolvedCss {
    QString css;
    QMarginsF margins = QMarginsF(12, 12, 12, 12);
    bool builtinTypora = false;   // 未使用任何 CSS 文件时的内置 Typora 版式
};

ResolvedCss cssForFileCore(const QString &sourcePath, const QString &selectedCssPath)
{
    QString userCss;
    if (!selectedCssPath.isEmpty()) {
        QFile cssFile(selectedCssPath);
        if (cssFile.open(QIODevice::ReadOnly))
            userCss = QString::fromUtf8(cssFile.readAll());
    }
    if (userCss.trimmed().isEmpty()) {
        // 未指定或无法读取所选 CSS 时，尝试使用原文件同目录的 pdf.css
        const QString sidecar = QFileInfo(sourcePath).absolutePath() + QStringLiteral("/pdf.css");
        QFile cssFile(sidecar);
        if (cssFile.open(QIODevice::ReadOnly))
            userCss = QString::fromUtf8(cssFile.readAll());
    }
    if (userCss.trimmed().isEmpty()) {
        // 再使用随程序打包的 documents/pdf.css 模板
        const QString bundled = QCoreApplication::applicationDirPath()
            + QStringLiteral("/documents/pdf.css");
        QFile cssFile(bundled);
        if (cssFile.open(QIODevice::ReadOnly))
            userCss = QString::fromUtf8(cssFile.readAll());
    }
    if (userCss.startsWith(QChar(0xFEFF))) userCss.remove(0, 1);
    if (userCss.trimmed().isEmpty()) {
        ResolvedCss result;
        result.css = PdfDocument::defaultCss();
        // 与 Typora 默认导出页面几何一致（A4、左右约 18.4mm、上下约 10mm）
        result.margins = QMarginsF(18.45, 6.04, 18.25, 10.0);
        result.builtinTypora = true;
        return result;
    }
    // 磁盘上的 CSS（用户所选、同目录或自带模板）作为主题来源：
    // 先用中性结构样式保证代码块 / 引用块 / 表格等能正常显示，
    // 再叠加适配 Qt 富文本后的自定义 CSS，避免默认蓝色主题残留导致
    // “换了 CSS 但 PDF 看起来没变化”。
    ResolvedCss result;
    const QString adapted = PdfDocument::adaptCustomCss(userCss, &result.margins);
    result.css = PdfDocument::structuralCss(adapted);
    if (!adapted.trimmed().isEmpty())
        result.css += QLatin1Char('\n') + adapted;
    return result;
}

// 单个文件转换（纯函数，可在后台线程执行）；返回写入日志的文案
QString convertFileCore(const QString &rawPath, const QString &selectedCssPath, bool *okOut)
{
    if (okOut) *okOut = false;
    const QFileInfo info(rawPath);
    if (!info.exists() || !info.isFile())
        return pdfTr("✗ 跳过不存在的文件：%1").arg(QDir::toNativeSeparators(rawPath));
    const QString sourcePath = info.absoluteFilePath();
    const QString suffix = info.suffix().toLower();
    if (suffix == QLatin1String("pdf"))
        return pdfTr("✗ %1：已是 PDF，无需转换").arg(info.fileName());

    const QString outPath = uniquePdfPath(sourcePath);
    const ResolvedCss resolvedCss = cssForFileCore(sourcePath, selectedCssPath);
    const QString css = resolvedCss.css;
    const QMarginsF pdfMargins = resolvedCss.margins;
    QString error;
    bool ok = false;

    const bool wordDoc = suffix == QLatin1String("doc") || suffix == QLatin1String("docx")
        || suffix == QLatin1String("rtf") || suffix == QLatin1String("odt");
    const bool excelDoc = suffix == QLatin1String("xls") || suffix == QLatin1String("xlsx")
        || suffix == QLatin1String("xlsm") || suffix == QLatin1String("ods");
    const bool pptDoc = suffix == QLatin1String("ppt") || suffix == QLatin1String("pptx")
        || suffix == QLatin1String("odp");

    if (wordDoc || excelDoc || pptDoc) {
        // 优先使用开源方案 LibreOffice headless，其次调用 Microsoft Office COM；
        // DOCX 在两者都不可用时使用内置轻量解析（文本 / 标题 / 列表 / 表格）
        const QString group = wordDoc ? QStringLiteral("word")
            : (excelDoc ? QStringLiteral("excel") : QStringLiteral("ppt"));
        QString extError;
        QString convertSource = sourcePath;
        QTemporaryDir docxFixDir;
        if (suffix == QLatin1String("docx") && docxFixDir.isValid()) {
            const QString fixedPath = docxFixDir.filePath(QStringLiteral("fixed.docx"));
            if (prepareDocxFriendlyCopy(sourcePath, fixedPath))
                convertSource = fixedPath;
        }
        ok = convertWithLibreOffice(convertSource, outPath, &extError);
        if (!ok) ok = convertWithOfficeCom(group, convertSource, outPath, &extError);
        if (!ok && suffix == QLatin1String("docx")) {
            QByteArray xml;
            if (extractDocxDocumentXml(convertSource, &xml)) {
                error.clear();
                ok = PdfDocument::writeTextPdf(outPath, docxXmlToHtml(xml), css, &error, pdfMargins,
                                               resolvedCss.builtinTypora);
                if (!ok && error.isEmpty()) error = pdfTr("生成 PDF 失败");
            } else {
                error = pdfTr("无法读取 DOCX 文档内容");
            }
        } else if (!ok) {
            error = pdfTr("无法转换该文档（可安装 LibreOffice 或 Microsoft Office）");
        }
    } else if (isImageSuffix(suffix)) {
        ok = writeImagePdf(sourcePath, outPath, &error);
    } else if (suffix == QLatin1String("html") || suffix == QLatin1String("htm")) {
        QString html;
        if (!readTextFile(sourcePath, &html))
            error = pdfTr("无法读取文本内容");
        else
            ok = PdfDocument::writeTextPdf(outPath, html, css, &error, pdfMargins,
                                           resolvedCss.builtinTypora);
    } else if (suffix == QLatin1String("md") || suffix == QLatin1String("markdown")) {
        QString markdown;
        if (!readTextFile(sourcePath, &markdown))
            error = pdfTr("无法读取文本内容");
        else
            ok = PdfDocument::writeTextPdf(outPath,
                                           PdfDocument::markdownToHtml(markdown, resolvedCss.builtinTypora),
                                           css, &error, pdfMargins, resolvedCss.builtinTypora);
    } else {
        QString text;
        if (!readTextFile(sourcePath, &text))
            return pdfTr("✗ %1：无法转换（不支持的文件类型）").arg(info.fileName());
        ok = PdfDocument::writeTextPdf(outPath, PdfDocument::plainTextToHtml(text), css, &error,
                                       pdfMargins, resolvedCss.builtinTypora);
    }

    if (!ok) {
        QFile::remove(outPath);
        return pdfTr("✗ %1：%2").arg(info.fileName(),
                                     error.isEmpty() ? pdfTr("生成 PDF 失败") : error);
    }
    if (okOut) *okOut = true;
    return pdfTr("✓ 已生成：%1").arg(QDir::toNativeSeparators(outPath));
}

// 后台转换线程：避免拖入转 PDF 时阻塞界面与快捷菜单
class PdfConvertThread : public QThread
{
public:
    PdfConvertThread(const QStringList &paths, const QString &cssPath, QObject *receiver,
                     std::function<void(const QString &)> onLog,
                     std::function<void(int, int)> onFinished)
        : paths_(paths), cssPath_(cssPath), receiver_(receiver),
          onLog_(std::move(onLog)), onFinished_(std::move(onFinished)) {}

protected:
    void run() override
    {
        int succeeded = 0;
        const int total = paths_.size();
        for (int i = 0; i < total; ++i) {
            if (isInterruptionRequested()) break;
            bool ok = false;
            const QString message = convertFileCore(paths_.at(i), cssPath_, &ok);
            if (ok) ++succeeded;
            if (receiver_) {
                QMetaObject::invokeMethod(receiver_, [cb = onLog_, message]{
                    if (cb) cb(message);
                }, Qt::QueuedConnection);
            }
        }
        if (receiver_) {
            QMetaObject::invokeMethod(receiver_, [cb = onFinished_, succeeded, total]{
                if (cb) cb(succeeded, total);
            }, Qt::QueuedConnection);
        }
    }

private:
    QStringList paths_;
    QString cssPath_;
    QObject *receiver_ = nullptr;
    std::function<void(const QString &)> onLog_;
    std::function<void(int, int)> onFinished_;
};

} // namespace

// 文件拖放区域：高亮提示并接收本地文件，点击可打开文件选择框
class PdfDropZone : public QWidget
{
    Q_DECLARE_TR_FUNCTIONS(PdfDropZone)
public:
    explicit PdfDropZone(QWidget *parent = nullptr) : QWidget(parent)
    {
        setAcceptDrops(true);
        setCursor(Qt::PointingHandCursor);
        setMinimumHeight(170);
    }

    std::function<void(const QStringList &)> onFiles;
    std::function<void()> onClick;

protected:
    static QStringList localFiles(const QMimeData *mime)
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

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (localFiles(event->mimeData()).isEmpty()) {
            event->ignore();
            return;
        }
        dragOver_ = true;
        update();
        event->acceptProposedAction();
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        if (dragOver_) event->acceptProposedAction();
        else event->ignore();
    }

    void dragLeaveEvent(QDragLeaveEvent *) override
    {
        dragOver_ = false;
        update();
    }

    void dropEvent(QDropEvent *event) override
    {
        dragOver_ = false;
        update();
        const QStringList files = localFiles(event->mimeData());
        if (files.isEmpty()) {
            event->ignore();
            return;
        }
        event->acceptProposedAction();
        if (onFiles) onFiles(files);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton
            && rect().contains(event->position().toPoint()) && onClick) {
            onClick();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF box = QRectF(rect()).adjusted(2, 2, -2, -2);
        const QColor border = dragOver_ ? Accent::base()
                                        : UiMode::color("#C7D0DE", "#4A5568");
        const QColor fill = dragOver_ ? Accent::soft()
                                      : UiMode::color("#F7F9FC", "#242934");
        p.setPen(QPen(border, dragOver_ ? 2.0 : 1.4, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(fill);
        p.drawRoundedRect(box, 12, 12);

        const QPointF center = box.center();
        // 图标与文字作为一个整体在转换区域内上下居中
        const QRectF sheet(center.x() - 18, center.y() - 42, 36, 46);
        const QColor iconInk = dragOver_ ? Accent::base()
                                         : UiMode::color("#6C7A90", "#9AA6BA");
        p.setPen(QPen(iconInk, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(UiMode::color("#FFFFFF", "#2C3340"));
        p.drawRoundedRect(sheet, 4, 4);
        QFont f = font();
        f.setBold(true);
        f.setPixelSize(11);
        p.setFont(f);
        p.setPen(iconInk);
        p.drawText(sheet.adjusted(0, 14, 0, -4), Qt::AlignCenter, QStringLiteral("PDF"));

        f.setBold(true);
        f.setPixelSize(16);
        p.setFont(f);
        p.setPen(UiMode::color("#1F2329", "#E7EBF2"));
        p.drawText(QRectF(box.left() + 16, center.y() + 14, box.width() - 32, 26),
                   Qt::AlignCenter, tr("将文件拖到这里，或点击选择文件"));
    }

private:
    bool dragOver_ = false;
};

PdfConvertWindow::PdfConvertWindow(StateStore *store, QWidget *parent)
    : PanelWindow(tr("转 PDF"), parent), store_(store)
{
    setFixedSize(640, 520);

    auto *root = contentLayout();
    root->setContentsMargins(0, 0, 0, 0);   // 与图片篮子 / 录屏胶卷一致：内容直接对齐面板内边距
    root->setSpacing(10);

    auto *drop = new PdfDropZone(this);
    drop->onFiles = [this](const QStringList &files){ convertFiles(files); };
    drop->onClick = [this]{ chooseFiles(); };
    root->addWidget(drop, 1);

    log_ = new QPlainTextEdit(this);
    log_->setReadOnly(true);
    log_->setFixedHeight(150);
    log_->setPlaceholderText(tr("转换记录"));
    root->addWidget(log_);

    // 完成数量固定在底部显示
    status_ = new QLabel(this);
    status_->setObjectName(QStringLiteral("muted"));
    status_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    root->addWidget(status_);
}

void PdfConvertWindow::chooseFiles()
{
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, tr("选择要转换为 PDF 的文件"),
        QCoreApplication::applicationDirPath(), tr("所有文件 (*)"));
    if (!paths.isEmpty()) convertFiles(paths);
}

PdfConvertWindow::~PdfConvertWindow()
{
    if (convertThread_) {
        convertThread_->requestInterruption();
        convertThread_->wait();
    }
}

void PdfConvertWindow::appendLog(const QString &text)
{
    if (!log_) return;
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    log_->appendPlainText(QStringLiteral("[%1] %2").arg(stamp, text));
}

void PdfConvertWindow::convertFiles(const QStringList &paths)
{
    if (paths.isEmpty()) return;
    queue_.append(paths);
    startQueue();
}

void PdfConvertWindow::startQueue()
{
    if (running_ || queue_.isEmpty()) return;
    running_ = true;
    const QStringList batch = queue_;
    queue_.clear();
    const QString cssPath = store_ ? store_->state.pdfCssPath : QString();
    auto *thread = new PdfConvertThread(batch, cssPath, this,
        [this](const QString &message){ appendLog(message); },
        [this](int succeeded, int total){
            if (status_)
                status_->setText(tr("已完成 %1 / %2 个文件").arg(succeeded).arg(total));
        });
    thread->setParent(this);
    convertThread_ = thread;
    connect(thread, &QThread::finished, this, [this, thread]{
        thread->deleteLater();
        if (convertThread_ == thread) convertThread_ = nullptr;
        running_ = false;
        startQueue();   // 处理转换期间新拖入的文件
    });
    thread->start();
}
