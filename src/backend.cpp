#include "backend.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

Backend::Backend(const QString &configDirectory, QObject *parent, bool online)
    : QObject(parent),
      m_directory(configDirectory),
      m_online(online) {
    if (m_directory.isEmpty())
        m_directory = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    // Quotes have no event to follow, so the only refresh is a timer, and only
    // while the window is in front.
    m_timer.setInterval(60000);
    connect(&m_timer, &QTimer::timeout, this, &Backend::refresh);
    load();
}

Backend::~Backend() {
    abortReplies();
    if (m_chartReply) {
        m_chartReply->disconnect(this);
        m_chartReply->abort();
    }
    if (m_searchReply) {
        m_searchReply->disconnect(this);
        m_searchReply->abort();
    }
}

const Backend::RangeSpec *Backend::rangeSpec(const QString &id) {
    static const RangeSpec ranges[] = {
        {"1D", "5m", "1d"}, {"1W", "15m", "5d"}, {"1M", "1d", "1mo"}, {"3M", "1d", "3mo"}, {"6M", "1d", "6mo"},
        {"YTD", "1d", "ytd"}, {"1Y", "1d", "1y"}, {"5Y", "1wk", "5y"}, {"ALL", "1mo", "max"},
    };
    for (const RangeSpec &spec : ranges)
        if (id == QLatin1String(spec.id))
            return &spec;
    return nullptr;
}

bool Backend::hasSelection() const {
    return m_currentIndex >= 0 && m_currentIndex < m_watch.rowCount();
}

QString Backend::symbol() const {
    return hasSelection() ? m_watch.at(m_currentIndex).symbol : QString();
}

QString Backend::company() const {
    return hasSelection() ? m_watch.at(m_currentIndex).name : QString();
}

QString Backend::exchange() const {
    return hasSelection() ? m_watch.at(m_currentIndex).exchange : QString();
}

QString Backend::currency() const {
    return hasSelection() ? m_watch.at(m_currentIndex).currency : QString();
}

double Backend::price() const {
    return hasSelection() ? m_watch.at(m_currentIndex).price : qQNaN();
}

double Backend::change() const {
    return hasSelection() ? m_watch.at(m_currentIndex).change : qQNaN();
}

double Backend::changePercent() const {
    return hasSelection() ? m_watch.at(m_currentIndex).changePercent : qQNaN();
}

double Backend::dayOpen() const {
    return hasSelection() ? m_watch.at(m_currentIndex).dayOpen : qQNaN();
}

double Backend::dayHigh() const {
    return hasSelection() ? m_watch.at(m_currentIndex).dayHigh : qQNaN();
}

double Backend::dayLow() const {
    return hasSelection() ? m_watch.at(m_currentIndex).dayLow : qQNaN();
}

double Backend::volume() const {
    return hasSelection() ? m_watch.at(m_currentIndex).volume : qQNaN();
}

double Backend::previousClose() const {
    return hasSelection() ? m_watch.at(m_currentIndex).previousClose : qQNaN();
}

double Backend::yearHigh() const {
    return hasSelection() ? m_watch.at(m_currentIndex).yearHigh : qQNaN();
}

double Backend::yearLow() const {
    return hasSelection() ? m_watch.at(m_currentIndex).yearLow : qQNaN();
}

int Backend::decimals() const {
    return hasSelection() ? m_watch.at(m_currentIndex).decimals : 2;
}

qint64 Backend::marketTime() const {
    return hasSelection() ? m_watch.at(m_currentIndex).marketTime : 0;
}

QString Backend::session() const {
    if (!hasSelection())
        return {};
    return Market::sessionAt(m_watch.at(m_currentIndex), QDateTime::currentSecsSinceEpoch());
}

bool Backend::loaded() const {
    return hasSelection() && m_watch.at(m_currentIndex).loaded;
}

QVariantList Backend::searchResults() const {
    QVariantList list;
    for (const SearchHit &hit : m_results) {
        list.append(QVariantMap{
            {QStringLiteral("symbol"), hit.symbol},
            {QStringLiteral("name"), hit.name},
            {QStringLiteral("exchange"), hit.exchange},
            {QStringLiteral("type"), hit.type},
        });
    }
    return list;
}

void Backend::setCurrentIndex(int index) {
    if (index >= m_watch.rowCount())
        index = m_watch.rowCount() - 1;
    if (index < -1)
        index = -1;
    if (m_watch.rowCount() == 0)
        index = -1;
    if (index == m_currentIndex)
        return;
    m_currentIndex = index;
    emit selectionChanged();
    showSelectionChart();
}

void Backend::setRange(const QString &range) {
    if (!rangeSpec(range) || range == m_range)
        return;
    m_range = range;
    emit rangeChanged();
    showSelectionChart();
}

void Backend::refresh() {
    if (!m_online || m_demo || m_watch.rowCount() == 0)
        return;
    abortReplies();
    ++m_generation;
    m_pending = 0;
    m_successes = 0;
    m_failures = 0;
    if (m_errorCode == QLatin1String("network"))
        setError({}, {});
    setLoading(true);
    for (int i = 0; i < m_watch.rowCount(); ++i)
        fetchQuote(m_watch.symbolAt(i), m_generation);
    if (m_range != QLatin1String("1D") && hasSelection())
        fetchChart(symbol(), m_range);
    if (m_pending == 0)
        setLoading(false);
}

void Backend::setWindowActive(bool active) {
    if (!active) {
        m_timer.stop();
        return;
    }
    if (!m_timer.isActive())
        m_timer.start();
    if (!m_loading && (!m_lastRefresh.isValid() || m_lastRefresh.elapsed() > 30000))
        refresh();
}

bool Backend::addSymbol(const QString &text) {
    const QString symbol = Market::normalizeSymbol(text);
    if (!Market::validSymbol(symbol)) {
        setNotice(QStringLiteral("invalid"), text.trimmed());
        return false;
    }
    if (m_watch.indexOf(symbol) >= 0) {
        setNotice(QStringLiteral("duplicate"), symbol);
        return false;
    }
    if (m_watch.rowCount() >= 40) {
        setNotice(QStringLiteral("full"), symbol);
        return false;
    }
    setNotice({}, {});
    m_watch.append(symbol);
    if (!save())
        setError(QStringLiteral("save"), {});
    const int row = m_watch.rowCount() - 1;
    if (m_demo)
        m_watch.setQuote(row, Market::demoQuote(symbol, QStringLiteral("1D")));
    setCurrentIndex(row);
    if (m_online && !m_demo && !m_watch.at(row).loaded)
        fetchQuote(symbol, m_generation);
    return true;
}

void Backend::removeAt(int index) {
    if (index < 0 || index >= m_watch.rowCount())
        return;
    m_watch.removeAt(index);
    if (!save())
        setError(QStringLiteral("save"), {});
    if (m_watch.rowCount() == 0) {
        m_currentIndex = -1;
        emit selectionChanged();
        clearChart();
        return;
    }
    int next = m_currentIndex;
    if (index < m_currentIndex)
        --next;
    if (next >= m_watch.rowCount())
        next = m_watch.rowCount() - 1;
    if (next != m_currentIndex) {
        setCurrentIndex(next);
        return;
    }
    // The index didn't move, but the symbol in it did: the row after the
    // removed one slid into the selection.
    if (index == next) {
        emit selectionChanged();
        showSelectionChart();
    }
}

void Backend::search(const QString &query) {
    const QString text = query.trimmed();
    if (m_searchReply) {
        m_searchReply->disconnect(this);
        m_searchReply->abort();
        m_searchReply->deleteLater();
        m_searchReply = nullptr;
    }
    if (text.isEmpty()) {
        m_results.clear();
        m_searching = false;
        m_searchError.clear();
        emit searchChanged();
        return;
    }
    if (m_demo || !m_online) {
        m_results = m_demo ? Market::demoSearch(text) : QVector<SearchHit>{};
        m_searching = false;
        m_searchError = m_demo ? QString() : QStringLiteral("network");
        emit searchChanged();
        return;
    }
    m_searching = true;
    m_searchError.clear();
    emit searchChanged();
    m_searchReply = get(Market::searchUrl(text));
    connect(m_searchReply, &QNetworkReply::finished, this, [this, reply = m_searchReply] {
        if (reply == m_searchReply)
            m_searchReply = nullptr;
        reply->deleteLater();
        m_searching = false;
        if (reply->error() != QNetworkReply::NoError) {
            m_results.clear();
            m_searchError = QStringLiteral("network");
            emit searchChanged();
            return;
        }
        m_results = Market::parseSearch(reply->readAll());
        m_searchError.clear();
        emit searchChanged();
    });
}

void Backend::clearNotice() {
    setNotice({}, {});
}

void Backend::setDemo(bool demo) {
    m_demo = demo;
    if (!demo)
        return;
    // Screenshots must not read or write the user's watchlist.
    m_online = false;
    m_save = false;
    const QStringList symbols = Market::defaultSymbols();
    m_watch.setSymbols(symbols);
    for (const QString &symbol : symbols)
        m_watch.setQuote(m_watch.indexOf(symbol), Market::demoQuote(symbol, QStringLiteral("1D")));
    m_range = QStringLiteral("1D");
    m_currentIndex = symbols.indexOf(QStringLiteral("AAPL"));
    if (m_currentIndex < 0)
        m_currentIndex = 0;
    emit rangeChanged();
    emit selectionChanged();
    showSelectionChart();
}

void Backend::applyChart(const QByteArray &json) {
    QString error;
    const Quote quote = Market::parseChart(json, &error);
    if (!quote.loaded) {
        setError(QStringLiteral("nodata"), quote.symbol);
        return;
    }
    int row = m_watch.indexOf(quote.symbol);
    if (row < 0) {
        m_watch.append(quote.symbol);
        row = m_watch.rowCount() - 1;
    }
    m_watch.setQuote(row, quote);
    if (m_currentIndex < 0)
        m_currentIndex = row;
    if (row == m_currentIndex) {
        emit selectionChanged();
        if (m_range == QLatin1String("1D"))
            setChart(quote.closes, quote.times, quote.previousClose, quote.change, quote.changePercent);
    }
}

void Backend::load() {
    const QString path = m_directory + QStringLiteral("/watchlist.json");
    QFile file(path);
    if (!file.exists()) {
        m_watch.setSymbols(Market::defaultSymbols());
        m_currentIndex = m_watch.rowCount() > 0 ? 0 : -1;
        return;
    }
    QStringList symbols;
    bool valid = file.open(QIODevice::ReadOnly);
    if (valid) {
        const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
        const QJsonValue stored = object.value(QStringLiteral("symbols"));
        valid = stored.isArray();
        if (valid) {
            for (const QJsonValue &value : stored.toArray()) {
                const QString symbol = Market::normalizeSymbol(value.toString());
                if (Market::validSymbol(symbol) && !symbols.contains(symbol))
                    symbols.append(symbol);
            }
        }
    }
    if (!valid) {
        // Leave a file we can't read where it is. Overwriting it would throw
        // away whatever the user had.
        setError(QStringLiteral("watchlist"), {});
        m_watch.setSymbols(Market::defaultSymbols());
        m_currentIndex = 0;
        return;
    }
    m_watch.setSymbols(symbols);
    m_currentIndex = symbols.isEmpty() ? -1 : 0;
}

bool Backend::save() {
    if (!m_save)
        return true;
    QDir().mkpath(m_directory);
    QJsonArray symbols;
    for (int i = 0; i < m_watch.rowCount(); ++i)
        symbols.append(m_watch.symbolAt(i));
    QJsonObject object;
    object.insert(QStringLiteral("symbols"), symbols);
    QSaveFile file(m_directory + QStringLiteral("/watchlist.json"));
    // A directory that can't hold a temp file fails the save, rather than
    // truncating the watchlist and rewriting it in place.
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QByteArray json = QJsonDocument(object).toJson(QJsonDocument::Indented);
    return file.write(json) == json.size() && file.commit();
}

void Backend::setError(const QString &code, const QString &detail) {
    if (code == m_errorCode && detail == m_errorDetail)
        return;
    m_errorCode = code;
    m_errorDetail = detail;
    emit errorChanged();
}

void Backend::setNotice(const QString &code, const QString &symbol) {
    if (code == m_noticeCode && symbol == m_noticeSymbol)
        return;
    m_noticeCode = code;
    m_noticeSymbol = symbol;
    emit noticeChanged();
}

void Backend::setLoading(bool loading) {
    if (loading == m_loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

void Backend::setChart(const QVector<double> &closes, const QVector<qint64> &times, double baseline, double change,
                       double percent) {
    m_chartCloses.clear();
    m_chartTimes.clear();
    for (double close : closes)
        m_chartCloses.append(close);
    for (qint64 time : times)
        m_chartTimes.append(time);
    m_chartBaseline = baseline;
    m_chartChange = change;
    m_chartChangePercent = percent;
    emit chartChanged();
}

void Backend::clearChart() {
    setChart({}, {}, qQNaN(), qQNaN(), qQNaN());
}

void Backend::showSelectionChart() {
    if (!hasSelection()) {
        clearChart();
        return;
    }
    const Quote quote = m_watch.at(m_currentIndex);
    if (m_demo) {
        const Quote series = Market::demoQuote(quote.symbol, m_range);
        if (m_range == QLatin1String("1D")) {
            setChart(series.closes, series.times, series.previousClose, series.change, series.changePercent);
            return;
        }
        const double first = series.closes.isEmpty() ? series.price : series.closes.first();
        const double last = series.closes.isEmpty() ? series.price : series.closes.last();
        const double change = last - first;
        const double percent = first != 0.0 ? change / first * 100.0 : 0.0;
        setChart(series.closes, series.times, first, change, percent);
        return;
    }
    if (m_range == QLatin1String("1D")) {
        if (!quote.closes.isEmpty())
            setChart(quote.closes, quote.times, quote.previousClose, quote.change, quote.changePercent);
        else
            clearChart();
        if (m_online && !quote.loaded)
            fetchQuote(quote.symbol, m_generation);
        return;
    }
    clearChart();
    if (m_online)
        fetchChart(quote.symbol, m_range);
}

void Backend::fetchQuote(const QString &symbol, int generation, int attempt) {
    // A retry is the same request, so it must not count as a second one in flight.
    if (attempt == 0) {
        if (!m_loading)
            setLoading(true);
        ++m_pending;
    }
    QNetworkReply *reply = get(Market::chartUrl(symbol, QStringLiteral("5m"), QStringLiteral("1d")));
    m_replies.append(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, symbol, generation, attempt] {
        m_replies.removeAll(reply);
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        if (generation != m_generation)
            return;
        // Yahoo answers a burst with 429. Wait and ask again rather than
        // telling the user the market is unreachable.
        if (status == 429 && attempt < 2) {
            QTimer::singleShot(800 * (attempt + 1), this, [this, symbol, generation, attempt] {
                if (generation == m_generation)
                    fetchQuote(symbol, generation, attempt + 1);
            });
            return;
        }
        takeQuote(symbol, reply);
        finishPending();
    });
}

void Backend::fetchChart(const QString &symbol, const QString &range) {
    const RangeSpec *spec = rangeSpec(range);
    if (!spec || !m_online)
        return;
    if (m_chartReply) {
        m_chartReply->disconnect(this);
        m_chartReply->abort();
        m_chartReply->deleteLater();
        m_chartReply = nullptr;
    }
    const int id = ++m_chartFetch;
    m_chartReply = get(Market::chartUrl(symbol, QLatin1String(spec->interval), QLatin1String(spec->yahooRange)));
    connect(m_chartReply, &QNetworkReply::finished, this, [this, reply = m_chartReply, symbol, range, id] {
        if (reply == m_chartReply)
            m_chartReply = nullptr;
        reply->deleteLater();
        if (id != m_chartFetch || symbol != this->symbol() || range != m_range)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            setError(QStringLiteral("chart"), symbol);
            return;
        }
        const Quote parsed = Market::parseChart(reply->readAll());
        if (parsed.closes.size() < 2) {
            setError(QStringLiteral("chart"), symbol);
            return;
        }
        const double first = parsed.closes.first();
        const double last = parsed.closes.last();
        const double change = last - first;
        const double percent = first != 0.0 ? change / first * 100.0 : 0.0;
        setChart(parsed.closes, parsed.times, first, change, percent);
        if (m_errorCode == QLatin1String("chart"))
            setError({}, {});
    });
}

void Backend::takeQuote(const QString &symbol, QNetworkReply *reply) {
    if (reply->error() != QNetworkReply::NoError) {
        ++m_failures;
        if (symbol == this->symbol()) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            setError(reply->error() == QNetworkReply::ContentNotFoundError ? QStringLiteral("nodata")
                     : status == 429                                       ? QStringLiteral("busy")
                                                                           : QStringLiteral("network"),
                     symbol);
        }
        return;
    }
    const Quote quote = Market::parseChart(reply->readAll());
    if (!quote.loaded) {
        ++m_failures;
        if (symbol == this->symbol())
            setError(QStringLiteral("nodata"), symbol);
        return;
    }
    ++m_successes;
    const int row = m_watch.indexOf(symbol);
    if (row >= 0)
        m_watch.setQuote(row, quote);
    if (row == m_currentIndex) {
        emit selectionChanged();
        if (m_range == QLatin1String("1D"))
            setChart(quote.closes, quote.times, quote.previousClose, quote.change, quote.changePercent);
    }
    if (m_errorCode == QLatin1String("network") || m_errorCode == QLatin1String("busy")
        || (m_errorCode == QLatin1String("nodata") && m_errorDetail == symbol))
        setError({}, {});
}

void Backend::finishPending() {
    if (m_pending > 0)
        --m_pending;
    if (m_pending > 0)
        return;
    setLoading(false);
    m_lastRefresh.start();
    if (m_successes == 0 && m_failures > 0 && m_errorCode != QLatin1String("busy"))
        setError(QStringLiteral("network"), {});
}

void Backend::abortReplies() {
    const QList<QNetworkReply *> replies = m_replies;
    m_replies.clear();
    for (QNetworkReply *reply : replies) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

QNetworkReply *Backend::get(const QString &url) {
    QNetworkRequest request{QUrl(url)};
    // A browser user agent is what Yahoo rate-limits. A short one is accepted.
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("omastocks/0.1"));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(15000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    return m_network.get(request);
}
