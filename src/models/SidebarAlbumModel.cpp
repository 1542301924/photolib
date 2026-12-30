#include "SidebarAlbumModel.h"
#include "core/Database.h"

QHash<int, QByteArray> SidebarAlbumModel::roleNames() const {
    return {
        {ItemIdRole, "itemId"}, {NameRole, "name"}, {ParentIdRole, "parentId"},
        {IsFolderRole, "isFolder"}, {DepthRole, "depth"}, {CountRole, "count"},
        {CoverIdRole, "coverId"}, {ExpandedRole, "expanded"}, {HasChildrenRole, "hasChildren"}
    };
}

QVariant SidebarAlbumModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_flat.size()) return QVariant();
    const QVariantMap &m = m_flat.at(index.row());
    switch (role) {
    case ItemIdRole: return m.value(QStringLiteral("id"));
    case NameRole: return m.value(QStringLiteral("name"));
    case ParentIdRole: return m.value(QStringLiteral("parentId"));
    case IsFolderRole: return m.value(QStringLiteral("isFolder"));
    case DepthRole: return m.value(QStringLiteral("depth"));
    case CountRole: return m.value(QStringLiteral("count"));
    case CoverIdRole: return m.value(QStringLiteral("coverId"));
    case ExpandedRole: return m.value(QStringLiteral("expanded"));
    case HasChildrenRole: return m.value(QStringLiteral("hasChildren"));
    default: return QVariant();
    }
}

void SidebarAlbumModel::appendChildren(qint64 parentId, int depth, QList<QVariantMap> &out,
                                       const QList<QVariantMap> &all, QSet<qint64> &visited) {
    for (const QVariantMap &node : all) {
        const qint64 id = node.value(QStringLiteral("id")).toLongLong();
        if (node.value(QStringLiteral("parentId")).toLongLong() != parentId || visited.contains(id)) continue;
        visited.insert(id);
        QVariantMap row = node;
        row[QStringLiteral("depth")] = depth;
        row[QStringLiteral("expanded")] = m_expanded.contains(id);
        bool hasChild = false;
        for (const QVariantMap &n2 : all) {
            if (n2.value(QStringLiteral("parentId")).toLongLong() == id) { hasChild = true; break; }
        }
        row[QStringLiteral("hasChildren")] = hasChild;
        out.append(row);
        if (m_expanded.contains(id)) appendChildren(id, depth + 1, out, all, visited);
    }
}

void SidebarAlbumModel::refresh() {
    beginResetModel();
    QList<QVariantMap> all = Database::instance().allAlbumNodes();
    m_flat.clear();
    QSet<qint64> visited;
    appendChildren(0, 0, m_flat, all, visited);
    // Append orphaned nodes whose parent was deleted (safety)
    appendChildren(-1, 0, m_flat, all, visited);
    for (const QVariantMap &node : all) {
        if (!visited.contains(node.value(QStringLiteral("id")).toLongLong())) {
            QVariantMap row = node;
            row[QStringLiteral("depth")] = 0;
            row[QStringLiteral("expanded")] = m_expanded.contains(node.value(QStringLiteral("id")).toLongLong());
            row[QStringLiteral("hasChildren")] = false;
            m_flat.append(row);
        }
    }
    endResetModel();
}

void SidebarAlbumModel::toggleExpanded(qint64 id) {
    if (m_expanded.contains(id)) m_expanded.remove(id); else m_expanded.insert(id);
    refresh();
}

void SidebarAlbumModel::setExpanded(qint64 id, bool expanded) {
    if (expanded) m_expanded.insert(id); else m_expanded.remove(id);
}
