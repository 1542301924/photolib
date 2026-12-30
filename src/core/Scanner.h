#pragma once
#include <QObject>
#include <QStringList>
#include <QThread>
#include <QMutex>
#include <atomic>

class Scanner : public QObject {
    Q_OBJECT
public:
    explicit Scanner(QObject *parent = nullptr);
    ~Scanner() override;

    void startWorker();
    void stopWorker();
    void requestCancel();

public slots:
    void scanFolders(const QStringList &roots, bool pruneMissing);

signals:
    void scanStarted();
    void scanProgress(int processed, int totalEstimate, const QString &currentFile);
    void scanBatchCommitted();
    void scanFinished(int addedOrUpdated, int relinked);

private:
    bool processFile(const QString &path, const QHash<QString, QPair<qint64, qint64>> &statMap, bool force);
    QThread *m_thread = nullptr;
    std::atomic<bool> m_cancel{false};
    std::atomic<bool> m_scanning{false};
    QMutex m_pendingMutex;
    QStringList m_pendingRoots;
    bool m_pendingPrune = false;
    bool m_hasPending = false;
};

QString computeFastHash(const QString &path, qint64 fileSize);
