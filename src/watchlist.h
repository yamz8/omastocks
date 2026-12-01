#pragma once

#include <QAbstractListModel>

#include "market.h"

// The symbols on the watchlist. A row keeps the last quote that arrived, so a
// refresh can update one line without rebuilding the list.
class Watchlist : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles {
        SymbolRole = Qt::UserRole + 1,
        NameRole,
        PriceRole,
        ChangeRole,
        ChangePercentRole,
        SparkRole,
        DecimalsRole,
        LoadedRole,
    };

    explicit Watchlist(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString symbolAt(int row) const;
    int indexOf(const QString &symbol) const;
    Quote at(int row) const;

    void setSymbols(const QStringList &symbols);
    void append(const QString &symbol);
    void removeAt(int row);
    void setQuote(int row, const Quote &quote);

private:
    QVector<Quote> m_quotes;
};
