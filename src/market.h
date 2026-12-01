#pragma once

#include <QString>
#include <QVector>
#include <QtGlobal>

// A parsed Yahoo chart: the quote the list shows, and the closes behind a chart.
struct Quote {
    QString symbol;
    QString name;
    QString exchange;
    QString currency;
    double price = qQNaN();
    double previousClose = qQNaN();
    double change = qQNaN();
    double changePercent = qQNaN();
    double dayOpen = qQNaN();
    double dayHigh = qQNaN();
    double dayLow = qQNaN();
    double volume = qQNaN();
    double yearHigh = qQNaN();
    double yearLow = qQNaN();
    int decimals = 2;
    qint64 marketTime = 0;
    qint64 preStart = 0;
    qint64 preEnd = 0;
    qint64 regularStart = 0;
    qint64 regularEnd = 0;
    qint64 postStart = 0;
    qint64 postEnd = 0;
    bool hasSession = false;
    QVector<double> closes;
    QVector<qint64> times;
    bool loaded = false;
};

struct SearchHit {
    QString symbol;
    QString name;
    QString exchange;
    QString type;
};

// Yahoo's public chart and search documents, plus the made-up quotes the
// screenshots use so they don't depend on the network or a personal watchlist.
class Market {
public:
    static Quote parseChart(const QByteArray &json, QString *error = nullptr);
    static QVector<SearchHit> parseSearch(const QByteArray &json, QString *error = nullptr);
    static QString sessionAt(const Quote &quote, qint64 now);
    static QString normalizeSymbol(const QString &text);
    static bool validSymbol(const QString &symbol);
    static QString chartUrl(const QString &symbol, const QString &interval, const QString &range);
    static QString searchUrl(const QString &query);
    static Quote demoQuote(const QString &symbol, const QString &range);
    static QVector<SearchHit> demoSearch(const QString &query);

    static QStringList defaultSymbols();
};
