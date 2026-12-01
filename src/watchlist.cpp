#include "watchlist.h"

Watchlist::Watchlist(QObject *parent) : QAbstractListModel(parent) {}

int Watchlist::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_quotes.size();
}

QVariant Watchlist::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_quotes.size())
        return {};
    const Quote &quote = m_quotes.at(index.row());
    switch (role) {
    case SymbolRole:
        return quote.symbol;
    case NameRole:
        return quote.name.isEmpty() ? quote.symbol : quote.name;
    case PriceRole:
        return quote.price;
    case ChangeRole:
        return quote.change;
    case ChangePercentRole:
        return quote.changePercent;
    case DecimalsRole:
        return quote.decimals;
    case LoadedRole:
        return quote.loaded;
    case SparkRole: {
        QVariantList spark;
        spark.reserve(quote.closes.size());
        for (double close : quote.closes)
            spark.append(close);
        return spark;
    }
    default:
        return {};
    }
}

QHash<int, QByteArray> Watchlist::roleNames() const {
    return {
        {SymbolRole, "symbol"}, {NameRole, "name"},           {PriceRole, "price"},
        {ChangeRole, "change"}, {ChangePercentRole, "changePercent"}, {SparkRole, "spark"},
        {DecimalsRole, "decimals"}, {LoadedRole, "loaded"},
    };
}

QString Watchlist::symbolAt(int row) const {
    return row >= 0 && row < m_quotes.size() ? m_quotes.at(row).symbol : QString();
}

int Watchlist::indexOf(const QString &symbol) const {
    for (int i = 0; i < m_quotes.size(); ++i)
        if (m_quotes.at(i).symbol == symbol)
            return i;
    return -1;
}

Quote Watchlist::at(int row) const {
    return row >= 0 && row < m_quotes.size() ? m_quotes.at(row) : Quote();
}

void Watchlist::setSymbols(const QStringList &symbols) {
    beginResetModel();
    m_quotes.clear();
    for (const QString &symbol : symbols) {
        Quote quote;
        quote.symbol = symbol;
        quote.name = symbol;
        m_quotes.append(quote);
    }
    endResetModel();
}

void Watchlist::append(const QString &symbol) {
    const int row = m_quotes.size();
    beginInsertRows({}, row, row);
    Quote quote;
    quote.symbol = symbol;
    quote.name = symbol;
    m_quotes.append(quote);
    endInsertRows();
}

void Watchlist::removeAt(int row) {
    if (row < 0 || row >= m_quotes.size())
        return;
    beginRemoveRows({}, row, row);
    m_quotes.removeAt(row);
    endRemoveRows();
}

void Watchlist::setQuote(int row, const Quote &quote) {
    if (row < 0 || row >= m_quotes.size())
        return;
    const QString symbol = m_quotes.at(row).symbol;
    m_quotes[row] = quote;
    // The watchlist's own spelling stays, so a refresh can't rename the row.
    m_quotes[row].symbol = symbol;
    const QModelIndex current = index(row);
    emit dataChanged(current, current);
}
