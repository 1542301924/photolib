#include "NativeOps.h"
#include "ImageDecoder.h"
#include <QProcess>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QImage>
#include <QGuiApplication>
#include <QClipboard>
#include <QDateTime>
#include <QImageReader>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <dwmapi.h>
#endif

namespace NativeOps {

int moveToRecycleBin(const QStringList &paths, bool *ok, QString *errMsg) {
    if (ok) *ok = false;
    if (paths.isEmpty()) { if (ok) *ok = true; return 0; }
#ifdef Q_OS_WIN
    HRESULT hrInit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileOperation *pfo = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&pfo));
    if (FAILED(hr) || !pfo) {
        if (hrInit == S_OK) CoUninitialize();
        if (errMsg) *errMsg = QStringLiteral("无法初始化系统文件操作 (0x%1)").arg(hr, 0, 16);
        return 0;
    }
    pfo->SetOperationFlags(FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOFX_EARLYFAILURE);
    int added = 0;
    for (const QString &p : paths) {
        IShellItem *item = nullptr;
        const std::wstring wp = p.toStdWString();
        hr = SHCreateItemFromParsingName(wp.c_str(), nullptr, IID_PPV_ARGS(&item));
        if (SUCCEEDED(hr) && item) {
            if (SUCCEEDED(pfo->DeleteItem(item, nullptr))) ++added;
            item->Release();
        }
    }
    BOOL aborted = FALSE;
    int done = 0;
    if (added > 0) {
        hr = pfo->PerformOperations();
        pfo->GetAnyOperationsAborted(&aborted);
        if (SUCCEEDED(hr) && !aborted) done = added;
        else if (errMsg) *errMsg = aborted ? QStringLiteral("操作被取消") : QStringLiteral("移入回收站失败 (0x%1)").arg(hr, 0, 16);
    }
    pfo->Release();
    if (hrInit == S_OK || hrInit == S_FALSE) CoUninitialize();
    if (ok) *ok = (done == paths.size());
    return done;
#else
    return 0;
#endif
}

bool revealInExplorer(const QString &path) {
#ifdef Q_OS_WIN
    const QString native = QDir::toNativeSeparators(path);
    return QProcess::startDetached(QStringLiteral("explorer.exe"), QStringList() << QStringLiteral("/select,") << native);
#else
    Q_UNUSED(path); return false;
#endif
}

bool openWithSystemDefault(const QString &path) {
#ifdef Q_OS_WIN
    const QString native = QDir::toNativeSeparators(path);
    HINSTANCE h = ShellExecuteW(nullptr, L"open", native.toStdWString().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(h) > 32;
#else
    return QProcess::startDetached(QStringLiteral("xdg-open"), QStringList() << path);
#endif
}

bool copyImageToClipboard(const QString &path) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    QImage img = reader.read();
    if (img.isNull()) img = ImageDecoder::decode(path, 2048, false);
    if (img.isNull()) return false;
    QGuiApplication::clipboard()->setImage(img, QClipboard::Clipboard);
    return true;
}

void applyWindowChrome(quintptr winId, bool darkTitleBar) {
#ifdef Q_OS_WIN
    HWND hwnd = reinterpret_cast<HWND>(winId);
    if (!hwnd) return;
    BOOL dark = darkTitleBar ? TRUE : FALSE;
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark)))) {
        DwmSetWindowAttribute(hwnd, 19, &dark, sizeof(dark));
    }
#else
    Q_UNUSED(winId); Q_UNUSED(darkTitleBar);
#endif
}

QVariantMap transferToLibrary(const QStringList &paths, const QString &libraryRoot, bool moveOriginals) {
    QVariantMap res;
    int okCount = 0, failCount = 0;
    QStringList movedOldPaths;
    for (const QString &p : paths) {
        QFileInfo fi(p);
        if (!fi.exists() || !fi.isFile()) { ++failCount; continue; }
        const QString sub = QDir(libraryRoot).filePath(QStringLiteral("%1/%2").arg(fi.lastModified().date().year()).arg(fi.lastModified().date().month(), 2, 10, QLatin1Char('0')));
        QDir().mkpath(sub);
        const QString base = fi.completeBaseName();
        const QString ext = fi.suffix();
        QString target = QDir(sub).filePath(fi.fileName());
        int seq = 1;
        while (QFileInfo::exists(target)) {
            target = QDir(sub).filePath(QStringLiteral("%1 (%2).%3").arg(base).arg(seq++).arg(ext));
        }
        // Normalize to canonical absolute path
        target = QDir::cleanPath(QFileInfo(target).absoluteFilePath());
        const QString srcClean = QDir::cleanPath(fi.absoluteFilePath());
        if (target.compare(srcClean, Qt::CaseInsensitive) == 0) { ++okCount; continue; }
        bool success = false;
        if (moveOriginals) {
            if (QFile::rename(srcClean, target)) success = true;
            else {
                // Cross-drive rename fails; fallback to copy + remove
                if (QFile::copy(srcClean, target)) {
                    if (QFile::remove(srcClean)) success = true;
                    else QFile::remove(target);
                }
            }
        } else {
            success = QFile::copy(srcClean, target);
        }
        if (success) { ++okCount; if (moveOriginals) movedOldPaths.append(srcClean); }
        else ++failCount;
    }
    res[QStringLiteral("successCount")] = okCount;
    res[QStringLiteral("failedCount")] = failCount;
    res[QStringLiteral("movedOldPaths")] = movedOldPaths;
    return res;
}
}
