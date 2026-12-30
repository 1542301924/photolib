#pragma once
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace NativeOps {
// Moves files to the Windows Recycle Bin using IFileOperation. Returns number succeeded and sets ok flag.
int moveToRecycleBin(const QStringList &paths, bool *ok = nullptr, QString *errMsg = nullptr);
bool revealInExplorer(const QString &path);
bool openWithSystemDefault(const QString &path);
bool copyImageToClipboard(const QString &path);
void applyWindowChrome(quintptr winId, bool darkTitleBar);
// Copy (or move) original files into managed library dir structured as YYYY/MM/filename.
// Returns map with copiedCount, movedCount, failedCount, targetDir
QVariantMap transferToLibrary(const QStringList &paths, const QString &libraryRoot, bool moveOriginals);
}
