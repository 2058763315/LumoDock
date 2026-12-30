#pragma once
// =====================================================================
//  ui/pdfdocument.h — 转 PDF 文档渲染
//  Markdown / 纯文本 → HTML → PDF 的纯渲染逻辑，不依赖界面，
//  可在后台线程调用。
// =====================================================================

#include <QMarginsF>
#include <QString>

namespace PdfDocument {

// 内置默认样式（当用户未选择 CSS 且程序目录缺少 documents/pdf.css 时使用）
QString defaultCss();

// 轻量 Markdown 渲染：标题、段落、嵌套列表、引用、表格、代码块与高亮、
// 链接、图片占位、任务清单、脚注、公式、定义列表、分隔线与转义字符
QString markdownToHtml(const QString &markdown);

// 结构样式：外部自定义 CSS 生效时的中性兜底样式，保证代码块 / 引用块 /
// 公式框 / 表格 / 脚注等由渲染器生成的特殊结构仍能正常显示
QString structuralCss();

// 让标准 Markdown 打印 CSS 适配 Qt 富文本：解析 CSS 变量、拆分逗号选择器、
// 转换 em / rem 与 background 简写、映射到渲染器实际生成的标签与类名、
// 移除 Qt 不支持的属性；同时可从 @page 读取页边距（mm）
QString adaptCustomCss(const QString &rawCss, QMarginsF *pageMarginsMm = nullptr);

// 纯文本保持换行输出
QString plainTextToHtml(const QString &text);

// 将 HTML 按给定 CSS 输出为 A4 PDF
bool writeTextPdf(const QString &outPath, const QString &html, const QString &css,
                  QString *error,
                  const QMarginsF &pageMarginsMm = QMarginsF(12, 12, 12, 12));

} // namespace PdfDocument
