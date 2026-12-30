#pragma once
// =====================================================================
//  ui/pdfdocument.h — 转 PDF 文档渲染
//  Markdown / 纯文本 → HTML → PDF 的纯渲染逻辑，不依赖界面，
//  可在后台线程调用。
// =====================================================================

#include <QString>

namespace PdfDocument {

// 内置默认样式（当用户未选择 CSS 且程序目录缺少 documents/pdf.css 时使用）
QString defaultCss();

// 轻量 Markdown 渲染：标题、段落、嵌套列表、引用、表格、代码块与高亮、
// 链接、图片占位、任务清单、脚注、公式、定义列表、分隔线与转义字符
QString markdownToHtml(const QString &markdown);

// 纯文本保持换行输出
QString plainTextToHtml(const QString &text);

// 将 HTML 按给定 CSS 输出为 A4 PDF
bool writeTextPdf(const QString &outPath, const QString &html, const QString &css,
                  QString *error);

} // namespace PdfDocument
