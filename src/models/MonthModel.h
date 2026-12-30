#pragma once
#include <QAbstractListModel>
#include "core/Database.h"

class MonthModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles { YearRole = Qt::UserRole + 1, MonthRole, TitleRole, CountRole, CoversRole };
    explicit MonthModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}
    int rowCount(const QModelIndex &p = QModelIndex()) const override { return p.isValid() ? 0 : m_items.size(); }
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override {
        if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) return QVariant();
        const MonthSummary &m = m_items.at(index.row());
        if (role == YearRole) return m.year;
        if (role == MonthRole) return m.month;
        if (role == TitleRole) return QStringLiteral("%1月").arg(m.month);
        if (role == CountRole) return m.count;
        if (role == CoversRole) {
            QVariantList v;
            for (qint64 id : m.coverIds) v.append(id);
            return v;
        }
        return QVariant();
    }
    QHash<int, QByteArray> roleNames() const override {
        return {{YearRole, "year"}, {MonthRole, "month"}, {TitleRole, "monthTitle"}, {CountRole, "count"}, {CoversRole, "coverIds"}};
    }
    void setItems(const QList<MonthSummary> &items) {
        beginResetModel(); m_items = items; endResetModel();
    }
private:
    QList<MonthSummary> m_items;
};
