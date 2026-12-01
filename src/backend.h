#pragma once

#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QVariantList>

#include "watchlist.h"

// The watchlist, the selected chart, and the Yahoo requests behind them.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(Watchlist *watch READ watch CONSTANT)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY selectionChanged)
    Q_PROPERTY(QString range READ range NOTIFY rangeChanged)
    Q_PROPERTY(QVariantList chartCloses READ chartCloses NOTIFY chartChanged)
    Q_PROPERTY(QVariantList chartTimes READ chartTimes NOTIFY chartChanged)
    Q_PROPERTY(double chartBaseline READ chartBaseline NOTIFY chartChanged)
    Q_PROPERTY(double chartChange READ chartChange NOTIFY chartChanged)
    Q_PROPERTY(double chartChangePercent READ chartChangePercent NOTIFY chartChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString errorCode READ errorCode NOTIFY errorChanged)
    Q_PROPERTY(QString errorDetail READ errorDetail NOTIFY errorChanged)
    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchChanged)
    Q_PROPERTY(QString searchErrorCode READ searchErrorCode NOTIFY searchChanged)
    Q_PROPERTY(QString noticeCode READ noticeCode NOTIFY noticeChanged)
    Q_PROPERTY(QString noticeSymbol READ noticeSymbol NOTIFY noticeChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(QString symbol READ symbol NOTIFY selectionChanged)
    Q_PROPERTY(QString company READ company NOTIFY selectionChanged)
    Q_PROPERTY(QString exchange READ exchange NOTIFY selectionChanged)
    Q_PROPERTY(QString currency READ currency NOTIFY selectionChanged)
    Q_PROPERTY(double price READ price NOTIFY selectionChanged)
    Q_PROPERTY(double change READ change NOTIFY selectionChanged)
    Q_PROPERTY(double changePercent READ changePercent NOTIFY selectionChanged)
    Q_PROPERTY(double dayOpen READ dayOpen NOTIFY selectionChanged)
    Q_PROPERTY(double dayHigh READ dayHigh NOTIFY selectionChanged)
    Q_PROPERTY(double dayLow READ dayLow NOTIFY selectionChanged)
    Q_PROPERTY(double volume READ volume NOTIFY selectionChanged)
    Q_PROPERTY(double previousClose READ previousClose NOTIFY selectionChanged)
    Q_PROPERTY(double yearHigh READ yearHigh NOTIFY selectionChanged)
    Q_PROPERTY(double yearLow READ yearLow NOTIFY selectionChanged)
    Q_PROPERTY(int decimals READ decimals NOTIFY selectionChanged)
    Q_PROPERTY(qint64 marketTime READ marketTime NOTIFY selectionChanged)
    Q_PROPERTY(QString session READ session NOTIFY selectionChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY selectionChanged)

public:
    // Tests pass a temp directory and online=false so nothing is fetched and
    // nothing is written outside that directory.
    explicit Backend(const QString &configDirectory = {}, QObject *parent = nullptr, bool online = true);
    ~Backend() override;

    Watchlist *watch() { return &m_watch; }
    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    QString range() const { return m_range; }
    QVariantList chartCloses() const { return m_chartCloses; }
    QVariantList chartTimes() const { return m_chartTimes; }
    double chartBaseline() const { return m_chartBaseline; }
    double chartChange() const { return m_chartChange; }
    double chartChangePercent() const { return m_chartChangePercent; }
    bool loading() const { return m_loading; }
    QString errorCode() const { return m_errorCode; }
    QString errorDetail() const { return m_errorDetail; }
    QVariantList searchResults() const;
    bool searching() const { return m_searching; }
    QString searchErrorCode() const { return m_searchError; }
    QString noticeCode() const { return m_noticeCode; }
    QString noticeSymbol() const { return m_noticeSymbol; }
    bool hasSelection() const;
    QString symbol() const;
    QString company() const;
    QString exchange() const;
    QString currency() const;
    double price() const;
    double change() const;
    double changePercent() const;
    double dayOpen() const;
    double dayHigh() const;
    double dayLow() const;
    double volume() const;
    double previousClose() const;
    double yearHigh() const;
    double yearLow() const;
    int decimals() const;
    qint64 marketTime() const;
    QString session() const;
    bool loaded() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setRange(const QString &range);
    Q_INVOKABLE bool addSymbol(const QString &text);
    Q_INVOKABLE void removeAt(int index);
    Q_INVOKABLE void search(const QString &query);
    Q_INVOKABLE void clearNotice();
    Q_INVOKABLE void setWindowActive(bool active);

    // A canned watchlist for screenshots, never written to the user's config.
    void setDemo(bool demo);
    // Feeds a Yahoo chart document without the network. Tests use it.
    void applyChart(const QByteArray &json);

signals:
    void selectionChanged();
    void rangeChanged();
    void chartChanged();
    void loadingChanged();
    void errorChanged();
    void searchChanged();
    void noticeChanged();

private:
    struct RangeSpec {
        const char *id;
        const char *interval;
        const char *yahooRange;
    };

    void load();
    bool save();
    void setError(const QString &code, const QString &detail);
    void setNotice(const QString &code, const QString &symbol);
    void setLoading(bool loading);
    void setChart(const QVector<double> &closes, const QVector<qint64> &times, double baseline, double change,
                  double percent);
    void clearChart();
    void showSelectionChart();
    void fetchQuote(const QString &symbol, int generation, int attempt = 0);
    void fetchChart(const QString &symbol, const QString &range);
    void takeQuote(const QString &symbol, QNetworkReply *reply);
    void finishPending();
    void abortReplies();
    QNetworkReply *get(const QString &url);
    static const RangeSpec *rangeSpec(const QString &id);

    QString m_directory;
    bool m_online = true;
    bool m_save = true;
    bool m_demo = false;
    Watchlist m_watch;
    int m_currentIndex = -1;
    QString m_range = QStringLiteral("1D");
    QVariantList m_chartCloses;
    QVariantList m_chartTimes;
    double m_chartBaseline = qQNaN();
    double m_chartChange = qQNaN();
    double m_chartChangePercent = qQNaN();
    bool m_loading = false;
    QString m_errorCode;
    QString m_errorDetail;
    QVector<SearchHit> m_results;
    bool m_searching = false;
    QString m_searchError;
    QString m_noticeCode;
    QString m_noticeSymbol;
    int m_generation = 0;
    int m_pending = 0;
    int m_successes = 0;
    int m_failures = 0;
    int m_chartFetch = 0;
    QNetworkAccessManager m_network;
    QList<QNetworkReply *> m_replies;
    QNetworkReply *m_chartReply = nullptr;
    QNetworkReply *m_searchReply = nullptr;
    QTimer m_timer;
    QElapsedTimer m_lastRefresh;
};
