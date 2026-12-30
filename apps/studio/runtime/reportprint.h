#pragma once

#include <QString>
#include <QVariantMap>

// A table of records on paper: a title, headings on every page, rows whose long
// text wraps, groups with their totals, a total at the end, and page numbers.
// Black on white, into a PDF, which is what goes to the printer too.
//
// report: { title, subtitle, columns: [{ label, width (pixels), right }],
//           rows: [{ kind: "" | "group" | "subtotal" | "total", text (a group's),
//                    cells: ["..."], styles: [{ foreColor, backColor, fontBold, fontItalic }] or null }] }
// options: { paper: "A4", landscape, from, to (pages; 0: to the last) }
// -> { ok, error, path, pages (in the file), all (there'd be, with none left out) }
QVariantMap printReport(const QVariantMap &report, const QVariantMap &options, const QString &path);
