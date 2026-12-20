#pragma once

// An app's tests: scripts kept beside the project, in a folder named after
// it (money.w95proj's in money.tests/), and the older money.test.js beside
// it, which is one more. Each runs on its own (win95apprun --test-all, the
// Studio's Run > Run Tests, the run_tests tool): on a fresh copy of the
// database, with no form open first, for at most 60 s.

#include <QString>
#include <QStringList>
#include <QVariantList>

namespace TestScripts {

QString folder(const QString &projectPath);
// the old single test beside the project: NAME.test.js
QString besideFile(const QString &projectPath);
// "Record Side" -> "record-side.js"; "a.js" stays; "" if nothing's left
QString fileName(const QString &name);
// the scripts in the folder, by name
QStringList scripts(const QString &projectPath);
// every test: [{ name, file (its whole path) }], the folder's, then NAME.test.js
QVariantList all(const QString &projectPath);
QString read(const QString &projectPath, const QString &script);
// written (the folder made); "" or why not
QString write(const QString &projectPath, const QString &script, const QString &code);
bool remove(const QString &projectPath, const QString &script);

} // namespace TestScripts
