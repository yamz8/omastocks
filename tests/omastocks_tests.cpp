#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "market.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class StocksTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void chartParsesAQuoteAndSkipsMissingCloses() {
        QFile file(QFINDTESTDATA("fixtures/aapl.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QString error;
        const Quote quote = Market::parseChart(file.readAll(), &error);
        QVERIFY(error.isEmpty());
        QVERIFY(quote.loaded);
        QCOMPARE(quote.symbol, QString("AAPL"));
        QCOMPARE(quote.name, QString("Apple Inc."));
        QCOMPARE(quote.exchange, QString("NasdaqGS"));
        QCOMPARE(quote.currency, QString("USD"));
        QCOMPARE(quote.price, 354.0);
        QCOMPARE(quote.previousClose, 358.54);
        QCOMPARE(quote.change, 354.0 - 358.54);
        QVERIFY(quote.changePercent < 0);
        QCOMPARE(quote.dayOpen, 359.05);
        QCOMPARE(quote.dayHigh, 359.44);
        QCOMPARE(quote.dayLow, 352.13);
        QCOMPARE(quote.volume, 61179184.0);
        QCOMPARE(quote.yearHigh, 360.83);
        QCOMPARE(quote.yearLow, 243.42);
        QCOMPARE(quote.closes, QVector<double>({358.2, 355.1, 354.0}));
        QCOMPARE(quote.times, QVector<qint64>({2000, 2600, 2900}));
        QCOMPARE(Market::sessionAt(quote, 1500), QString("pre"));
        QCOMPARE(Market::sessionAt(quote, 2000), QString("regular"));
        QCOMPARE(Market::sessionAt(quote, 2999), QString("regular"));
        QCOMPARE(Market::sessionAt(quote, 3000), QString("post"));
        QCOMPARE(Market::sessionAt(quote, 4000), QString("closed"));
    }

    void chartReportsNoData() {
        QFile file(QFINDTESTDATA("fixtures/nodata.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QString error;
        const Quote quote = Market::parseChart(file.readAll(), &error);
        QVERIFY(!quote.loaded);
        QCOMPARE(error, QString("No data found, symbol may be delisted"));
    }

    void searchKeepsTheStockAndDropsTheFuture() {
        QFile file(QFINDTESTDATA("fixtures/search.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QVector<SearchHit> hits = Market::parseSearch(file.readAll());
        QCOMPARE(hits.size(), 2);
        QCOMPARE(hits.at(0).symbol, QString("AAPL"));
        QCOMPARE(hits.at(0).name, QString("Apple Inc."));
        QCOMPARE(hits.at(0).type, QString("EQUITY"));
        QCOMPARE(hits.at(1).symbol, QString("^GSPC"));
        QCOMPARE(hits.at(1).type, QString("INDEX"));
    }

    void symbolAndChartUrl() {
        QCOMPARE(Market::normalizeSymbol(" aapl "), QString("AAPL"));
        QVERIFY(Market::validSymbol("^GSPC"));
        QVERIFY(Market::validSymbol("BRK.B"));
        QVERIFY(Market::validSymbol("BTC-USD"));
        QVERIFY(!Market::validSymbol(""));
        QVERIFY(!Market::validSymbol("AAPL!!!"));
        const QString url = Market::chartUrl("^GSPC", "5m", "1d");
        QVERIFY2(url.contains("%5EGSPC"), qPrintable(url));
        QVERIFY(!url.contains("%255E"));
        QVERIFY(url.contains("interval=5m"));
        QVERIFY(url.contains("includePrePost=false"));
    }

    void demoQuoteEndsOnItsPrice() {
        const Quote quote = Market::demoQuote("AAPL", "1D");
        QVERIFY(quote.loaded);
        QCOMPARE(quote.name, QString("Apple"));
        QVERIFY(quote.closes.size() > 2);
        QCOMPARE(quote.closes.last(), quote.price);
        QCOMPARE(Market::sessionAt(quote, 1'700'000'000), QString("regular"));
        QCOMPARE(Market::demoSearch("app").at(0).symbol, QString("AAPL"));
        QVERIFY(Market::demoSearch("zzz").isEmpty());
    }

    void watchlistPersistsAddsAndRemoves() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/watchlist.json", "{\"symbols\":[]}"));
        {
            Backend backend(dir.path(), nullptr, false);
            QVERIFY(backend.addSymbol("aapl"));
            QVERIFY(!backend.addSymbol("AAPL"));
            QCOMPARE(backend.noticeCode(), QString("duplicate"));
            QVERIFY(backend.addSymbol("MSFT"));
            QCOMPARE(backend.watch()->rowCount(), 2);
            backend.removeAt(0);
            QCOMPARE(backend.symbol(), QString("MSFT"));
        }
        Backend again(dir.path(), nullptr, false);
        QCOMPARE(again.watch()->rowCount(), 1);
        QCOMPARE(again.watch()->symbolAt(0), QString("MSFT"));
    }

    void missingWatchlistSeedsTheDefaults() {
        QTemporaryDir dir;
        Backend backend(dir.path(), nullptr, false);
        QCOMPARE(backend.watch()->rowCount(), 6);
        QCOMPARE(backend.watch()->symbolAt(3), QString("AAPL"));
        QVERIFY(!QFile::exists(dir.path() + "/watchlist.json"));
    }

    void corruptWatchlistIsLeftAlone() {
        QTemporaryDir dir;
        const QByteArray junk = "{";
        QVERIFY(write(dir.path() + "/watchlist.json", junk));
        Backend backend(dir.path(), nullptr, false);
        QCOMPARE(backend.errorCode(), QString("watchlist"));
        QCOMPARE(backend.watch()->symbolAt(0), QString("^GSPC"));
        QFile file(dir.path() + "/watchlist.json");
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), junk);
    }

    void invalidSymbolIsRejected() {
        QTemporaryDir dir;
        Backend backend(dir.path(), nullptr, false);
        const int before = backend.watch()->rowCount();
        QVERIFY(!backend.addSymbol("!!!"));
        QCOMPARE(backend.noticeCode(), QString("invalid"));
        QCOMPARE(backend.watch()->rowCount(), before);
    }

    void appliedChartFillsTheSelection() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/watchlist.json", "{\"symbols\":[\"AAPL\"]}"));
        Backend backend(dir.path(), nullptr, false);
        QFile fixture(QFINDTESTDATA("fixtures/aapl.json"));
        QVERIFY(fixture.open(QIODevice::ReadOnly));
        backend.applyChart(fixture.readAll());
        QCOMPARE(backend.symbol(), QString("AAPL"));
        QCOMPARE(backend.company(), QString("Apple Inc."));
        QCOMPARE(backend.price(), 354.0);
        QCOMPARE(backend.chartCloses().size(), 3);
        backend.setRange("1M");
        QCOMPARE(backend.range(), QString("1M"));
        QCOMPARE(backend.chartCloses().size(), 0);
        backend.setRange("1D");
        QCOMPARE(backend.chartCloses().size(), 3);
        backend.refresh();
        QCOMPARE(backend.price(), 354.0);
    }

    void removeAdjustsTheSelection() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/watchlist.json", "{\"symbols\":[\"AAPL\",\"MSFT\",\"NVDA\"]}"));
        Backend backend(dir.path(), nullptr, false);
        backend.setCurrentIndex(2);
        backend.removeAt(2);
        QCOMPARE(backend.currentIndex(), 1);
        QCOMPARE(backend.symbol(), QString("MSFT"));
        backend.removeAt(0);
        QCOMPARE(backend.currentIndex(), 0);
        QCOMPARE(backend.symbol(), QString("MSFT"));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/watchlist.json", "{\"symbols\":[\"AAPL\"]}"));
        QVERIFY(write(dir.path() + "/language", "en\n"));
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend(dir.path(), nullptr, false);
        QFile fixture(QFINDTESTDATA("fixtures/aapl.json"));
        QVERIFY(fixture.open(QIODevice::ReadOnly));
        backend.applyChart(fixture.readAll());

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *company = item(window->contentItem(), "company");
        QVERIFY(company);
        QCOMPARE(company->property("text").toString(), QString("Apple Inc."));
        auto *price = item(window->contentItem(), "price");
        QVERIFY(price);
        QCOMPARE(price->property("text").toString(), QString("354.00"));

        // Space refreshes. Offline, that must not wipe the quote.
        QTest::keyClick(window, Qt::Key_Space);
        QCOMPARE(price->property("text").toString(), QString("354.00"));
        QCOMPARE(backend.watch()->rowCount(), 1);

        // The selected range reads on the accent: black on the fallback yellow.
        auto *range = item(window->contentItem(), "selectedRange");
        QVERIFY(range);
        QCOMPARE(range->property("color").value<QColor>(), theme.accentForeground());

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, '?');
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        QTest::keyClick(window, Qt::Key_A);
        auto *add = window->findChild<QObject *>("addDialog");
        QTRY_VERIFY(add->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!add->property("visible").toBool());

        QTest::keyClick(window, Qt::Key_Delete);
        auto *remove = window->findChild<QObject *>("removeDialog");
        QTRY_VERIFY(remove->property("opened").toBool());
        // Escape keeps the symbol. Accepting would be the loss.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!remove->property("visible").toBool());
        QCOMPARE(backend.watch()->rowCount(), 1);

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(StocksTests)
#include "omastocks_tests.moc"
