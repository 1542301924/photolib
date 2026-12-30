#pragma once
#include <QAbstractListModel>
#include <QSet>
#include <QList>
#include <QVariantMap>

class SidebarAlbumModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles { ItemIdRole = Qt::UserRole + 1, NameRole, ParentIdRole, IsFolderRole, DepthRole, CountRole, CoverIdRole, ExpandedRole, HasChildrenRole };
    explicit SidebarAlbumModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}
    int rowCount(const QModelIndex &p = QModelIndex()) const override { return p.isValid() ? 0 : m_flat.size(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    Q_INVOKABLE void toggleExpanded(qint64 id);
    Q_INVOKABLE void refresh();
    bool isExpanded(qint64 id) const { return m_expanded.contains(id); }
    void setExpanded(qint64 id, bool expanded);

private:
    void appendChildren(qint64 parentId, int depth, QList<QVariantMap> &out, const QList<QVariantMap> &all, QSet<qint64> &visited);
    QList<QVariantMap> m_flat;
    QSet<qint64> m_expanded;
};
