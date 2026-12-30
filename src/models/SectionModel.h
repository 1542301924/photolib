#pragma once
#include <QAbstractListModel>
#include <QHash>
#include <QVariantList>
#include "core/Database.h"

class SectionModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles { KeyRole = Qt::UserRole + 1, TitleRole, CountRole, ItemsRole, IdsRole };
    explicit SectionModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}
    int rowCount(const QModelIndex &p = QModelIndex()) const override { return p.isValid() ? 0 : m_keys.size(); }
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override {
        if (!index.isValid() || index.row() < 0 || index.row() >= m_keys.size()) return QVariant();
        const int r = index.row();
        if (role == KeyRole) return m_keys.at(r);
        if (role == TitleRole) return m_titles.at(r);
        if (role == CountRole) return m_counts.at(r);
        if (role == ItemsRole) {
            if (!m_itemCache.contains(r)) {
                QVariantList list;
                const QList<QVariantMap> maps = Database::instance().photoMapsByIds(m_idGroups.at(r));
                for (const QVariantMap &m : maps) list.append(m);
                m_itemCache.insert(r, list);
            }
            return m_itemCache.value(r);
        }
        if (role == IdsRole) {
            QVariantList v;
            for (qint64 id : m_idGroups.at(r)) v.append(id);
            return v;
        }
        return QVariant();
    }
    QHash<int, QByteArray> roleNames() const override {
        return {{KeyRole, "sectionKey"}, {TitleRole, "title"}, {CountRole, "count"}, {ItemsRole, "items"}, {IdsRole, "photoIds"}};
    }
    void setSections(const QList<DaySection> &sections) {
        beginResetModel();
        m_keys.clear(); m_titles.clear(); m_counts.clear(); m_idGroups.clear(); m_itemCache.clear();
        for (const DaySection &s : sections) {
            m_keys.append(s.key);
            m_titles.append(s.title);
            m_counts.append(s.count);
            m_idGroups.append(s.ids);
        }
        endResetModel();
    }
    qint64 firstPhotoIdAt(int row) const {
        return (row >= 0 && row < m_idGroups.size() && !m_idGroups.at(row).isEmpty()) ? m_idGroups.at(row).first() : 0;
    }
private:
    QStringList m_keys, m_titles;
    QList<int> m_counts;
    QList<QList<qint64>> m_idGroups;
    mutable QHash<int, QVariantList> m_itemCache;
};
