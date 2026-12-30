#pragma once
#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QVector>
#include <QPair>
#include <QVariantMap>
#include <algorithm>

class SimpleListModel : public QAbstractListModel {
    Q_OBJECT
public:
    // pairs of (mapKey, roleName); role numbers start at Qt::UserRole + 1 in order
    explicit SimpleListModel(const QList<QPair<QByteArray, QByteArray>> &keyRoles, QObject *parent = nullptr)
        : QAbstractListModel(parent) {
        for (int i = 0; i < keyRoles.size(); ++i) {
            const int r = Qt::UserRole + 1 + i;
            m_keyByRole.insert(r, QString::fromLatin1(keyRoles.at(i).first));
            m_roles.insert(r, keyRoles.at(i).second);
        }
    }
    int rowCount(const QModelIndex &p = QModelIndex()) const override { return p.isValid() ? 0 : m_rows.size(); }
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override {
        if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size()) return QVariant();
        auto it = m_keyByRole.constFind(role);
        return it != m_keyByRole.constEnd() ? m_rows.at(index.row()).value(it.value()) : QVariant();
    }
    QHash<int, QByteArray> roleNames() const override { return m_roles; }
    void setRows(const QList<QVariantMap> &rows) { beginResetModel(); m_rows = rows; endResetModel(); }
private:
    QHash<int, QString> m_keyByRole;
    QHash<int, QByteArray> m_roles;
    QList<QVariantMap> m_rows;
};
