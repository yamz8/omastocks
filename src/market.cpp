#include "market.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QUrlQuery>

#include <cmath>
#include <limits>

namespace {

double number(const QJsonValue &value) {
    return value.isDouble() ? value.toDouble() : qQNaN();
}

qint64 whole(const QJsonValue &value) {
    return value.isDouble() ? static_cast<qint64>(value.toDouble()) : 0;
}

// Yahoo leaves a hole, as null, for a minute with no print. The line skips it
// rather than plotting a zero.
void appendCloses(Quote *quote, const QJsonArray &times, const QJsonArray &closes) {
    const int count = qMin(times.size(), closes.size());
    for (int i = 0; i < count; ++i) {
        if (!closes.at(i).isDouble() || !times.at(i).isDouble())
            continue;
        quote->closes.append(closes.at(i).toDouble());
        quote->times.append(static_cast<qint64>(times.at(i).toDouble()));
    }
}

// A seeded walk, eased onto the close, so a screenshot looks like a price and
// the last segment isn't a cliff where the series was pinned.
QVector<double> wave(int count, double start, double end, int seed) {
    if (count < 2)
        count = 2;
    QVector<double> points(count);
    unsigned state = static_cast<unsigned>(seed) * 1103515245u + 12345u;
    auto next = [&] {
        state = state * 1664525u + 1013904223u;
        return int(state >> 16 & 0x7fff) / 32767.0 * 2.0 - 1.0;
    };
    const double span = end - start;
    const double noise = std::max(std::abs(end) * 0.0012, std::abs(span) * 0.15);
    const double step = span / (count - 1);
    points[0] = start;
    double value = start;
    for (int i = 1; i < count; ++i) {
        value += step + next() * noise;
        points[i] = value;
    }
    for (int pass = 0; pass < 3; ++pass) {
        for (int i = 1; i < count - 1; ++i)
            points[i] = points[i - 1] * 0.25 + points[i] * 0.5 + points[i + 1] * 0.25;
    }
    for (int i = 1; i < count - 1; ++i) {
        const double t = double(i) / (count - 1);
        const double guide = start + span * t;
        const double pull = t * t * t;
        points[i] = points[i] * (1.0 - pull) + guide * pull;
    }
    points[0] = start;
    points[count - 1] = end;
    return points;
}

int pointsFor(const QString &range) {
    if (range == "1W")
        return 80;
    if (range == "1M")
        return 22;
    if (range == "3M")
        return 64;
    if (range == "6M")
        return 120;
    if (range == "YTD")
        return 180;
    if (range == "1Y")
        return 240;
    if (range == "5Y" || range == "ALL")
        return 200;
    return 78;
}

} // namespace

QStringList Market::defaultSymbols() {
    return {"^GSPC", "^DJI", "^IXIC", "AAPL", "MSFT", "NVDA"};
}

QString Market::normalizeSymbol(const QString &text) {
    return text.trimmed().toUpper();
}

bool Market::validSymbol(const QString &symbol) {
    if (symbol.isEmpty() || symbol.size() > 16)
        return false;
    for (const QChar c : symbol) {
        const bool ok = c.isDigit() || (c >= 'A' && c <= 'Z') || c == '^' || c == '.' || c == '-' || c == '=';
        if (!ok)
            return false;
    }
    return true;
}

// The chart host is unauthenticated. `^` has to stay a single escape, or the
// index symbols 404.
QString Market::chartUrl(const QString &symbol, const QString &interval, const QString &range) {
    QUrl url(QStringLiteral("https://query1.finance.yahoo.com/v8/finance/chart/x"));
    url.setPath("/v8/finance/chart/" + symbol);
    QUrlQuery query;
    query.addQueryItem("interval", interval);
    query.addQueryItem("range", range);
    query.addQueryItem("includePrePost", "false");
    url.setQuery(query);
    return url.toString(QUrl::FullyEncoded);
}

QString Market::searchUrl(const QString &queryText) {
    QUrl url(QStringLiteral("https://query1.finance.yahoo.com/v1/finance/search"));
    QUrlQuery query;
    query.addQueryItem("q", queryText);
    query.addQueryItem("quotesCount", "8");
    query.addQueryItem("newsCount", "0");
    url.setQuery(query);
    return url.toString(QUrl::FullyEncoded);
}

Quote Market::parseChart(const QByteArray &json, QString *error) {
    Quote quote;
    const QJsonObject root = QJsonDocument::fromJson(json).object().value("chart").toObject();
    const QJsonArray results = root.value("result").toArray();
    if (results.isEmpty()) {
        const QString description = root.value("error").toObject().value("description").toString();
        if (error)
            *error = description.isEmpty() ? QStringLiteral("No data") : description;
        return quote;
    }

    const QJsonObject result = results.at(0).toObject();
    const QJsonObject meta = result.value("meta").toObject();
    quote.symbol = meta.value("symbol").toString();
    quote.name = meta.value("shortName").toString();
    if (quote.name.isEmpty())
        quote.name = meta.value("longName").toString();
    if (quote.name.isEmpty())
        quote.name = quote.symbol;
    quote.exchange = meta.value("fullExchangeName").toString();
    if (quote.exchange.isEmpty())
        quote.exchange = meta.value("exchangeName").toString();
    quote.currency = meta.value("currency").toString();
    quote.price = number(meta.value("regularMarketPrice"));
    quote.previousClose = number(meta.value("chartPreviousClose"));
    if (!std::isfinite(quote.previousClose))
        quote.previousClose = number(meta.value("previousClose"));
    quote.dayHigh = number(meta.value("regularMarketDayHigh"));
    quote.dayLow = number(meta.value("regularMarketDayLow"));
    quote.volume = number(meta.value("regularMarketVolume"));
    quote.yearHigh = number(meta.value("fiftyTwoWeekHigh"));
    quote.yearLow = number(meta.value("fiftyTwoWeekLow"));
    quote.marketTime = whole(meta.value("regularMarketTime"));
    quote.decimals = meta.value("priceHint").toInt(2);
    if (quote.decimals < 2)
        quote.decimals = 2;
    if (quote.decimals > 4)
        quote.decimals = 4;

    const QJsonObject period = meta.value("currentTradingPeriod").toObject();
    if (!period.isEmpty()) {
        const QJsonObject pre = period.value("pre").toObject();
        const QJsonObject regular = period.value("regular").toObject();
        const QJsonObject post = period.value("post").toObject();
        quote.preStart = whole(pre.value("start"));
        quote.preEnd = whole(pre.value("end"));
        quote.regularStart = whole(regular.value("start"));
        quote.regularEnd = whole(regular.value("end"));
        quote.postStart = whole(post.value("start"));
        quote.postEnd = whole(post.value("end"));
        quote.hasSession = quote.regularStart > 0;
    }

    const QJsonObject bars = result.value("indicators").toObject().value("quote").toArray().at(0).toObject();
    appendCloses(&quote, result.value("timestamp").toArray(), bars.value("close").toArray());
    const QJsonArray opens = bars.value("open").toArray();
    for (const QJsonValue &open : opens) {
        if (open.isDouble()) {
            quote.dayOpen = open.toDouble();
            break;
        }
    }

    // The published change percent is rounded, and sometimes belongs to a
    // different session than the price, so the figure is the price against the
    // previous close.
    if (std::isfinite(quote.price) && std::isfinite(quote.previousClose) && quote.previousClose != 0.0) {
        quote.change = quote.price - quote.previousClose;
        quote.changePercent = quote.change / quote.previousClose * 100.0;
    }
    quote.loaded = !quote.symbol.isEmpty() && std::isfinite(quote.price);
    if (!quote.loaded && error)
        *error = QStringLiteral("No data");
    return quote;
}

QVector<SearchHit> Market::parseSearch(const QByteArray &json, QString *error) {
    QVector<SearchHit> hits;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    if (root.isEmpty() && error)
        *error = QStringLiteral("No data");
    const QJsonArray quotes = root.value("quotes").toArray();
    for (const QJsonValue &value : quotes) {
        const QJsonObject object = value.toObject();
        const QString type = object.value("quoteType").toString();
        const QString symbol = object.value("symbol").toString();
        // The search mixes futures and options in ahead of the stock.
        if (symbol.isEmpty() || symbol.contains('=') || type == "FUTURE" || type == "OPTION" || type == "ECNQUOTE")
            continue;
        if (type != "EQUITY" && type != "ETF" && type != "INDEX" && type != "CRYPTOCURRENCY" && type != "MUTUALFUND")
            continue;
        SearchHit hit;
        hit.symbol = symbol;
        hit.name = object.value("shortname").toString();
        if (hit.name.isEmpty())
            hit.name = object.value("longname").toString();
        if (hit.name.isEmpty())
            hit.name = symbol;
        hit.exchange = object.value("exchDisp").toString();
        if (hit.exchange.isEmpty())
            hit.exchange = object.value("exchange").toString();
        hit.type = type;
        hits.append(hit);
        if (hits.size() == 8)
            break;
    }
    return hits;
}

QString Market::sessionAt(const Quote &quote, qint64 now) {
    if (!quote.hasSession)
        return {};
    if (quote.regularStart && now >= quote.regularStart && now < quote.regularEnd)
        return QStringLiteral("regular");
    if (quote.preStart && now >= quote.preStart && now < quote.preEnd)
        return QStringLiteral("pre");
    if (quote.postStart && now >= quote.postStart && now < quote.postEnd)
        return QStringLiteral("post");
    return QStringLiteral("closed");
}

Quote Market::demoQuote(const QString &symbol, const QString &range) {
    struct Sample {
        const char *symbol;
        const char *name;
        const char *exchange;
        double price;
        double previous;
        double open;
        double high;
        double low;
        double volume;
        double yearHigh;
        double yearLow;
        int seed;
    };
    static const Sample samples[] = {
        {"^GSPC", "S&P 500", "S&P", 5842.12, 5817.60, 5820.40, 5855.00, 5808.25, 2.4e9, 6100.00, 4820.00, 3},
        {"^DJI", "Dow Jones", "Dow", 42108.55, 42184.40, 42190.00, 42310.20, 41980.10, 3.2e8, 45000.00, 37000.00, 7},
        {"^IXIC", "NASDAQ", "NASDAQ", 18934.20, 18800.10, 18810.00, 18990.40, 18740.55, 5.1e9, 20100.00, 14800.00, 11},
        {"AAPL", "Apple", "NASDAQ", 228.45, 225.65, 226.10, 229.80, 225.40, 48.2e6, 260.10, 169.20, 2},
        {"MSFT", "Microsoft", "NASDAQ", 418.90, 421.25, 421.00, 422.40, 417.15, 22.4e6, 468.30, 344.80, 5},
        {"NVDA", "NVIDIA", "NASDAQ", 131.20, 128.44, 128.90, 132.05, 128.10, 210e6, 153.10, 86.60, 9},
    };

    const Sample *sample = nullptr;
    for (const Sample &candidate : samples)
        if (symbol == QLatin1String(candidate.symbol))
            sample = &candidate;

    Quote quote;
    quote.symbol = symbol;
    quote.name = sample ? QString::fromUtf8(sample->name) : symbol;
    quote.exchange = sample ? QString::fromUtf8(sample->exchange) : QStringLiteral("NASDAQ");
    quote.currency = QStringLiteral("USD");
    quote.price = sample ? sample->price : 100.0;
    quote.previousClose = sample ? sample->previous : 99.0;
    quote.change = quote.price - quote.previousClose;
    quote.changePercent = quote.change / quote.previousClose * 100.0;
    quote.dayOpen = sample ? sample->open : 99.4;
    quote.dayHigh = sample ? sample->high : 101.0;
    quote.dayLow = sample ? sample->low : 98.8;
    quote.volume = sample ? sample->volume : 1.2e6;
    quote.yearHigh = sample ? sample->yearHigh : 140.0;
    quote.yearLow = sample ? sample->yearLow : 70.0;
    quote.decimals = quote.price >= 1000 ? 2 : 2;
    const int seed = sample ? sample->seed : symbol.size();
    double start = quote.previousClose;
    if (range == "1Y" || range == "5Y" || range == "ALL")
        start = quote.price * (quote.change >= 0 ? 0.72 : 1.28);
    else if (range != "1D")
        start = quote.price * (quote.change >= 0 ? 0.94 : 1.06);
    quote.closes = wave(pointsFor(range), start, quote.price, seed);
    const qint64 end = 1735689600;
    const qint64 step = range == "1D" ? 300 : range == "1W" ? 1800 : 86400;
    for (int i = 0; i < quote.closes.size(); ++i)
        quote.times.append(end - (quote.closes.size() - 1 - i) * step);
    // A wide regular session so a screenshot reads as the market being open,
    // without a clock that would go stale.
    quote.regularStart = 1;
    quote.regularEnd = std::numeric_limits<qint64>::max();
    quote.hasSession = true;
    quote.loaded = true;
    return quote;
}

QVector<SearchHit> Market::demoSearch(const QString &query) {
    const QString needle = query.trimmed();
    QVector<SearchHit> hits;
    if (needle.isEmpty())
        return hits;
    const QStringList symbols = {"AAPL", "MSFT", "GOOGL", "AMZN", "NVDA", "TSLA", "META", "^GSPC", "BTC-USD"};
    const QStringList names = {"Apple", "Microsoft", "Alphabet", "Amazon", "NVIDIA", "Tesla", "Meta", "S&P 500", "Bitcoin"};
    const QStringList types = {"EQUITY", "EQUITY", "EQUITY", "EQUITY", "EQUITY", "EQUITY", "EQUITY", "INDEX", "CRYPTOCURRENCY"};
    for (int i = 0; i < symbols.size(); ++i) {
        if (!symbols.at(i).contains(needle, Qt::CaseInsensitive) && !names.at(i).contains(needle, Qt::CaseInsensitive))
            continue;
        SearchHit hit;
        hit.symbol = symbols.at(i);
        hit.name = names.at(i);
        hit.exchange = types.at(i) == "INDEX" ? QStringLiteral("S&P") : QStringLiteral("NASDAQ");
        hit.type = types.at(i);
        hits.append(hit);
    }
    return hits;
}
