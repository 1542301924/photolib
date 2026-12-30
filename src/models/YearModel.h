#pragma once
#include <QAbstractListModel>
#include "core/Database.h"

class YearModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles { YearRole = Qt::UserRole + 1, CountRole, CoversRole };
    explicit YearModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}
    int rowCount(const QModelIndex &p = QModelIndex()) const override { return p.isValid() ? 0 : m_items.size(); }
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override {
        if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) return QVariant();
        const YearSummary &y = m_items.at(index.row());
        if (role == YearRole) return y.year;
        if (role == CountRole) return y.count;
        if (role == CoversRole) {
            QVariantList v;
            for (qint64 id : y.coverIds) v.append(id);
            return v;
        }
        return QVariant();
    }
    QHash<int, QByteArray> roleNames() const override {
        return {{YearRole, "year"}, {CountRole, "count"}, {CoversRole, "coverIds"}};
    }
    void setItems(const QList<YearSummary> &items) {
        beginResetModel(); m_items = items; endResetModel();
    }
private:
    QList<YearSummary> m_items;
};
