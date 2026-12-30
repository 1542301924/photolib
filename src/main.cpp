#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScreen>
#include <QIcon>
#include <QSettings>
#include <QTimer>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QTime>
#include <QJSEngine>
#include <QJSValue>
#include <QFile>
#include <QFileInfo>
#include <QVariantList>
#include <memory>
#include <functional>
#include <atomic>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#endif

#include "core/Paths.h"
#include "core/Database.h"
#include "core/LibraryController.h"
#include "core/PhotoImageProvider.h"

static std::atomic<int> g_qmlErrors{0};

static void messageHandler(QtMsgType type, const QMessageLogContext &ctx, const QString &msg) {
    if (type == QtCriticalMsg || type == QtFatalMsg || (type == QtWarningMsg && msg.contains(QStringLiteral("qrc:/")))) g_qmlErrors++;
    if (msg.contains(QLatin1String("qrc:/")) || msg.contains(QLatin1String("QML")) || type >= QtWarningMsg) {
        fprintf(stderr, "[Qt %d] %s\n", int(type), msg.toUtf8().constData());
        fflush(stderr);
    }
    (void)ctx;
}

class WindowHelper : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE void setDarkTitleBar(QObject *windowObj, bool dark) {
#ifdef Q_OS_WIN
        QWindow *w = qobject_cast<QWindow *>(windowObj);
        if (!w) return;
        HWND hwnd = reinterpret_cast<HWND>(w->winId());
        if (!hwnd) return;
        BOOL d = dark ? TRUE : FALSE;
        if (FAILED(DwmSetWindowAttribute(hwnd, 20, &d, sizeof(d))))
            DwmSetWindowAttribute(hwnd, 19, &d, sizeof(d));
#else
        Q_UNUSED(windowObj); Q_UNUSED(dark);
#endif
    }
};

int main(int argc, char *argv[]) {
    qInstallMessageHandler(messageHandler);

    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("PhotoLib"));
    QCoreApplication::setApplicationName(QStringLiteral("PhotoLib"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));
    app.setWindowIcon(QIcon(QStringLiteral(":/assets/icons/app_icon.png")));

    // Ensure QML singleton / context knows portable root before any Paths:: calls
    const QStringList rawArgs = app.arguments();
    for (int i = 0; i + 1 < rawArgs.size(); ++i) {
        if (rawArgs.at(i) == QLatin1String("--portable-root")) {
            Paths::setPortableRoot(rawArgs.at(i + 1));
            break;
        }
    }

    // Keep settings.ini inside portable data folder so entire profile is self-contained
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, Paths::dataDir());

    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption smokeOpt(QStringLiteral("smoke-test"), QStringLiteral("Run headless QML smoke test and exit"));
    QCommandLineOption autoQuitOpt(QStringLiteral("auto-quit-ms"), QStringLiteral("Quit after given milliseconds"), QStringLiteral("ms"));
    QCommandLineOption portableOpt(QStringLiteral("portable-root"), QStringLiteral("Portable data root directory"), QStringLiteral("dir"));
    QCommandLineOption demoOpt(QStringLiteral("demo"), QStringLiteral("Generate demo photos on startup"));
    parser.addOption(smokeOpt);
    parser.addOption(autoQuitOpt);
    parser.addOption(portableOpt);
    QCommandLineOption qaOpt(QStringLiteral("qa-shots"), QStringLiteral("Generate populated QA screenshots into directory"), QStringLiteral("dir"));
    QCommandLineOption qaFontOpt(QStringLiteral("qa-font"), QStringLiteral("Run font scaling and UI removal safety QA"), QStringLiteral("dir"));
    parser.addOption(qaOpt);
    parser.addOption(qaFontOpt);
    parser.addOption(demoOpt);
    parser.process(app);

    qRegisterMetaType<QVariantList>("QVariantList");

    Database::instance().init();

    WindowHelper windowHelper;
    LibraryController library;
    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("photo"), new PhotoImageProvider());
    engine.rootContext()->setContextProperty(QStringLiteral("library"), &library);
    engine.rootContext()->setContextProperty(QStringLiteral("windowHelper"), &windowHelper);

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, []() {
        qCritical() << "QML root object creation failed!";
        QCoreApplication::exit(-1);
    }, Qt::QueuedConnection);

    engine.loadFromModule("PhotoLib", "Main");

    if (engine.rootObjects().isEmpty()) {
        qCritical() << "No root QML objects loaded";
        return -1;
    }

    if (parser.isSet(qaFontOpt)) {
        const QString qaDir = parser.value(qaFontOpt);
        QDir().mkpath(qaDir);
        QQuickWindow *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        auto grab = std::make_shared<std::function<void(const QString &)>>([qaDir, win](const QString &name) {
            if (!win) return;
            const QString path = QDir(qaDir).filePath(name);
            const bool ok = win->grabWindow().save(path, "PNG");
            qInfo().noquote() << QStringLiteral("QA_FONT_SHOT %1 saved=%2").arg(name).arg(ok);
        });
        const QString userPhotoDir = QDir::cleanPath(Paths::dataDir() + QStringLiteral("/../QaUserPhotos"));

        QTimer::singleShot(200, &library, [&library]() { library.generateDemoPhotos(); });
        QTimer::singleShot(2200, [userPhotoDir, &library]() {
            QDir().mkpath(QDir(userPhotoDir).filePath(QStringLiteral("子文件夹 A")));
            for (int n = 0; n < 7; ++n) {
                QImage img(480, 320, QImage::Format_RGB32);
                for (int y = 0; y < img.height(); ++y) {
                    for (int x = 0; x < img.width(); ++x) {
                        img.setPixel(x, y, qRgb((x * 3 + n * 53) % 256, (y * 2 + n * 71) % 256, (x + y + n * 37) % 256));
                    }
                }
                const QString rel = n < 5 ? QStringLiteral("用户图 %1.jpg").arg(n + 1)
                                          : QStringLiteral("子文件夹 A/子图 %1.jpg").arg(n - 4);
                img.save(QDir(userPhotoDir).filePath(rel), "JPG", 92);
            }
            QFile note(userPhotoDir + QStringLiteral("/用户备注.txt"));
            if (note.open(QIODevice::WriteOnly)) { note.write("do not delete me"); note.close(); }
            library.addSourceFolder(userPhotoDir);
            library.scanNow();
        });
        QTimer::singleShot(5600, [grab]() { (*grab)(QStringLiteral("font_115_default.png")); });
        QTimer::singleShot(8000, [&library]() { library.showTimeline(); library.setTimeGrouping(3); library.setFontScale(1.35); });
        QTimer::singleShot(9800, [grab]() { (*grab)(QStringLiteral("font_135_all.png")); });
        QTimer::singleShot(10600, [win]() {
            QObject *fp = win ? win->findChild<QObject*>(QStringLiteral("fontSizePopup")) : nullptr;
            const bool ok = fp && QMetaObject::invokeMethod(fp, "open", Qt::DirectConnection);
            qInfo() << "QA font popup open ok=" << ok;
        });
        QTimer::singleShot(12000, [grab]() { (*grab)(QStringLiteral("font_135_fontpopup.png")); });
        QTimer::singleShot(12800, [win]() {
            if (!win) return;
            QObject *fp = win->findChild<QObject*>(QStringLiteral("fontSizePopup"));
            if (fp) QMetaObject::invokeMethod(fp, "close", Qt::DirectConnection);
            QObject *dlg = win->property("dialogs").value<QObject *>();
            if (dlg) QMetaObject::invokeMethod(dlg, "openSettings", Qt::DirectConnection);
        });
        QTimer::singleShot(14400, [grab]() { (*grab)(QStringLiteral("font_135_settings.png")); });
        QTimer::singleShot(15200, [&library]() { library.setFontScale(1.5); });
        QTimer::singleShot(16800, [grab]() { (*grab)(QStringLiteral("font_150_settings.png")); });
        QTimer::singleShot(17600, [win, &library]() {
            if (win) {
                QObject *dlg = win->property("dialogs").value<QObject *>();
                if (dlg) QMetaObject::invokeMethod(dlg, "close", Qt::DirectConnection);
            }
            library.showTimeline(); library.setTimeGrouping(3); library.setFontScale(1.5);
        });
        QTimer::singleShot(19200, [grab]() { (*grab)(QStringLiteral("font_150_all.png")); });
        // Full UI removal confirmation flow on 2 real user files
        QTimer::singleShot(20500, [userPhotoDir, &library, &engine, win, grab]() {
            QVariantList userIds;
            QStringList allDiskPaths;
            const QVariantList ids = library.currentViewPhotoIds();
            for (const QVariant &v : ids) {
                const QVariantMap m = library.photoDetail(v.toLongLong());
                const QString p = m.value(QStringLiteral("path")).toString();
                if (p.startsWith(userPhotoDir, Qt::CaseInsensitive)) userIds.append(v);
            }
            QDirIterator it(userPhotoDir, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) allDiskPaths.append(it.next());
            if (userIds.size() < 2 || !win) {
                qInfo() << "QA_FONT_FAIL user photos indexed count=" << userIds.size();
                QCoreApplication::exit(9);
                return;
            }
            const QString jsCode = QStringLiteral("({ '%1': true, '%2': true })")
                                       .arg(userIds.at(0).toLongLong())
                                       .arg(userIds.at(1).toLongLong());
            const QJSValue obj = engine.evaluate(jsCode);
            win->setProperty("selectedIds", QVariant::fromValue(obj));
            qInfo() << "QA selectedIds set; selectedCount=" << win->property("selectedCount").toInt();
            const bool inv = QMetaObject::invokeMethod(win, "confirmRemoveFromLibrary", Qt::DirectConnection);
            qInfo() << "QA confirmRemoveFromLibrary invoked=" << inv << "mode=" << win->property("dialogs").toString();
            const QString p1 = library.photoDetail(userIds.at(0).toLongLong()).value(QStringLiteral("path")).toString();
            const QString p2 = library.photoDetail(userIds.at(1).toLongLong()).value(QStringLiteral("path")).toString();
            PhotoFilter pf; pf.showDuplicates = true;
            const int dbBefore = Database::instance().queryPhotos(pf).size();
            QTimer::singleShot(1500, [win, grab, dbBefore, p1, p2, allDiskPaths, &library]() {
                (*grab)(QStringLiteral("font_135_remove_confirm.png"));
                QObject *okBtn = win ? win->findChild<QObject*>(QStringLiteral("dialogOkButton")) : nullptr;
                const bool clicked = okBtn && QMetaObject::invokeMethod(okBtn, "click", Qt::DirectConnection);
                qInfo() << "QA clicked dialog OK button:" << clicked;
                QTimer::singleShot(1800, [dbBefore, p1, p2, allDiskPaths, &library]() {
                    PhotoFilter pf; pf.showDuplicates = true;
                    const int dbAfter = Database::instance().queryPhotos(pf).size();
                    bool filesOk = QFileInfo::exists(p1) && QFileInfo::exists(p2);
                    int existingCount = 0;
                    for (const QString &p : allDiskPaths) if (QFileInfo::exists(p)) ++existingCount;
                    const bool dbRemovedOk = (dbAfter == dbBefore - 2);
                    qInfo() << "QA_UI_REMOVE_RESULT dbBefore=" << dbBefore << "dbAfter=" << dbAfter
                            << "dbRemovedOk=" << dbRemovedOk
                            << "selectedFilesStillOnDisk=" << filesOk
                            << "allFilesStillOnDisk=" << (existingCount == allDiskPaths.size())
                            << "qmlErrors=" << g_qmlErrors.load();
                    library.setFontScale(1.3); // leave persisted 130% to verify QSettings save
                    QCoreApplication::exit((dbRemovedOk && filesOk && existingCount == allDiskPaths.size() && g_qmlErrors.load() == 0) ? 0 : 8);
                });
            });
        });
    } else if (parser.isSet(qaOpt)) {
        const QString qaDir = parser.value(qaOpt);
        QDir().mkpath(qaDir);
        QQuickWindow *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        auto logStep = [](const QString &tag) {
            qInfo().noquote() << QStringLiteral("QA_TIME %1 %2").arg(QTime::currentTime().toString("HH:mm:ss.zzz"), tag);
        };
        logStep("QA_START");
        auto grab = std::make_shared<std::function<void(const QString &)>>([qaDir, win](const QString &name) {
            if (!win) return;
            const QString path = QDir(qaDir).filePath(name);
            bool ok = win->grabWindow().save(path, "PNG");
            qInfo().noquote() << QStringLiteral("QA_SHOT %1 saved=%2 t=%3 viewerOpen=%4").arg(path).arg(ok).arg(QTime::currentTime().toString("HH:mm:ss.zzz")).arg(win ? win->property("viewerOpen").toBool() : false);
        });
        const QString demoFolder = QDir::cleanPath(Paths::dataDir() + QStringLiteral("/../DemoPhotos"));
        QTimer::singleShot(300, &library, [&library]() { library.generateDemoPhotos(); });
        QTimer::singleShot(2500, [demoFolder, &library]() {
            const QStringList extras = {
                QStringLiteral("E:/Dev/testdata/mix/biden.jpg"),
                QStringLiteral("E:/Dev/testdata/mix/obama.jpg"),
                QStringLiteral("E:/Dev/testdata/mix/obama2.jpg"),
                QStringLiteral("E:/Dev/testdata/mix/obama3.jpg"),
                QStringLiteral("E:/Dev/testdata/mix/obama_portrait.heic")
            };
            for (const QString &src : extras) {
                QFileInfo fi(src);
                if (fi.exists()) QFile::copy(src, QDir(demoFolder).filePath(fi.fileName()));
            }
            library.addSourceFolder(demoFolder);
            library.scanNow();
        });
        QTimer::singleShot(10000, [&library]() {
            const qint64 folderId = library.createAlbumFolder(QStringLiteral("旅行与风景"), 0);
            const qint64 a1 = library.createAlbum(QStringLiteral("山川湖海"), folderId);
            const qint64 a2 = library.createAlbum(QStringLiteral("人物写真"), 0);
            QVariantList ids = library.currentViewPhotoIds();
            if (ids.size() >= 8) {
                library.addToAlbum(a1, ids.mid(0, 6));
                library.addToAlbum(a2, ids.mid(ids.size() - 6, 6));
                library.addTag(ids.mid(0, 8), QStringLiteral("精选"));
                library.addTag(ids.mid(2, 6), QStringLiteral("自然风光"));
            }
            library.faceService()->startScan();
        });
        QTimer::singleShot(16000, [&library]() { library.showTimeline(); library.setTimeGrouping(0); });
        QTimer::singleShot(18500, [grab]() { (*grab)(QStringLiteral("01_year_light.png")); });
        QTimer::singleShot(20500, [&library]() { library.openYear(2026); });
        QTimer::singleShot(23000, [grab]() { (*grab)(QStringLiteral("02_month_light.png")); });
        QTimer::singleShot(25000, [&library]() { library.showTimeline(); library.setTimeGrouping(3); });
        QTimer::singleShot(27500, [grab]() { (*grab)(QStringLiteral("03_all_light.png")); });
        QTimer::singleShot(29500, [&library, &engine]() {
            const QVariantList ids = library.currentViewPhotoIds();
            if (!ids.isEmpty()) {
                QVariant arg = ids.first();
                QMetaObject::invokeMethod(engine.rootObjects().first(), "openViewer", Qt::DirectConnection,
                                          QGenericArgument("QVariant", &arg));
            }
        });
        QTimer::singleShot(32000, [grab]() { (*grab)(QStringLiteral("04_viewer.png")); });
        QTimer::singleShot(34000, [&engine]() {
            QMetaObject::invokeMethod(engine.rootObjects().first(), "closeViewer", Qt::DirectConnection);
        });
        QTimer::singleShot(35500, [&library, win, &windowHelper]() { library.setDarkTheme(true); if (win) windowHelper.setDarkTitleBar(win, true); library.setTimeGrouping(3); });
        QTimer::singleShot(38000, [grab]() { (*grab)(QStringLiteral("05_all_dark.png")); });
        QTimer::singleShot(40000, [&library]() { library.showTimeline(); library.setTimeGrouping(0); });
        QTimer::singleShot(42500, [grab]() { (*grab)(QStringLiteral("06_year_dark.png")); });
        QTimer::singleShot(44000, [&library]() {
            qInfo() << "QA_TOTAL_COUNT" << library.totalCount() << "persons=" << library.personModel()->rowCount();
            QCoreApplication::exit(g_qmlErrors.load() > 0 ? 2 : 0);
        });
    } else if (parser.isSet(demoOpt)) {
        QTimer::singleShot(300, &library, [&library]() { library.generateDemoPhotos(); });
    }
    if (parser.isSet(smokeOpt)) {
        for (int g = 0; g < 4; ++g) {
            QTimer::singleShot(900 + g * 900, &library, [&library, g]() {
                library.showTimeline();
                library.setTimeGrouping(g);
            });
        }
        QTimer::singleShot(4600, &app, [&]() {
            qInfo() << "SMOKE_TEST_DONE qmlCriticalCount=" << g_qmlErrors.load() << "fontScale=" << library.fontScale();
            QCoreApplication::exit(g_qmlErrors.load() > 0 ? 2 : 0);
        });
    } else if (parser.isSet(autoQuitOpt)) {
        const int ms = parser.value(autoQuitOpt).toInt();
        QTimer::singleShot(qMax(200, ms), &app, &QCoreApplication::quit);
    }

    return app.exec();
}

#include "main.moc"
