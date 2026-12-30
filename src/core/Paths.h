#pragma once
#include <QString>

namespace Paths {
// Portable root is passed by the single-file bootstrap via --portable-root,
// otherwise it defaults to the application executable directory.
void setPortableRoot(const QString &dir);
QString portableRoot();

// Returns the writable data directory (creates it if needed).
// Falls back to %LOCALAPPDATA%\PhotoLib\data when portable root is read-only.
QString dataDir();
bool isDataDirFallback();

QString cacheDir();        // <dataDir>/cache
QString thumbCacheDir();   // <dataDir>/cache/thumbs
QString dbPath();          // <dataDir>/photolib.sqlite
QString libraryDir();      // Default optional managed library folder: <dataDir>/Library
QString modelsDir();       // Models bundled beside inner executable (or PHOTOLIB_MODELS_DIR)
QString onnxDllPath();     // onnxruntime.dll next to exe
bool ensureDir(const QString &path);
bool isDirWritable(const QString &path);
}
