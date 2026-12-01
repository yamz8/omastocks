import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1120
    height: 740
    minimumWidth: 860
    minimumHeight: 600
    visible: true
    title: qsTr("Stocks")
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool typing: addDialog.opened || removeDialog.opened
    readonly property bool blocked: typing || help.opened
    property int scrubIndex: -1

    readonly property var ranges: {
        if (translator.language.length < 0)
            return []
        return [
            { id: "1D", label: qsTr("1D") },
            { id: "1W", label: qsTr("1W") },
            { id: "1M", label: qsTr("1M") },
            { id: "3M", label: qsTr("3M") },
            { id: "6M", label: qsTr("6M") },
            { id: "YTD", label: qsTr("YTD") },
            { id: "1Y", label: qsTr("1Y") },
            { id: "5Y", label: qsTr("5Y") },
            { id: "ALL", label: qsTr("All") }
        ]
    }

    readonly property var shortcuts: {
        if (translator.language.length < 0)
            return []
        return [
            { keys: "Up / Down", action: qsTr("Select a symbol") },
            { keys: "Left / Right", action: qsTr("Change the chart range") },
            { keys: "1–9", action: qsTr("Pick a chart range") },
            { keys: "A", action: qsTr("Add a symbol") },
            { keys: "Delete", action: qsTr("Remove the selected symbol") },
            { keys: "Space / R", action: qsTr("Refresh quotes") },
            { keys: "?", action: qsTr("Show or hide the shortcuts") },
            { keys: "Q", action: qsTr("Quit") }
        ]
    }

    // The figure on the chart, or the point under the pointer.
    readonly property real shownPrice: {
        if (scrubIndex >= 0 && scrubIndex < backend.chartCloses.length)
            return backend.chartCloses[scrubIndex]
        if (backend.range === "1D" || backend.chartCloses.length === 0)
            return backend.price
        return backend.chartCloses[backend.chartCloses.length - 1]
    }
    readonly property real shownChange: {
        if (!backend.loaded)
            return NaN
        var base = backend.range === "1D" ? backend.previousClose : backend.chartBaseline
        if (scrubIndex >= 0 && scrubIndex < backend.chartCloses.length && isFinite(base))
            return backend.chartCloses[scrubIndex] - base
        return backend.chartChange
    }
    readonly property real shownPercent: {
        var base = backend.range === "1D" ? backend.previousClose : backend.chartBaseline
        if (!isFinite(shownChange) || !isFinite(base) || base === 0)
            return NaN
        return shownChange / base * 100
    }

    function money(value, digits) {
        if (translator.language.length < 0 || !isFinite(value))
            return "—"
        const locale = Qt.locale()
        const negative = value < 0
        // 'f' already inserts the locale's grouping, so don't add it again.
        const body = Math.abs(value).toLocaleString(locale, "f", digits)
        return negative ? "−" + body : body
    }

    function signed(value, digits) {
        if (translator.language.length < 0 || !isFinite(value))
            return "—"
        const body = money(Math.abs(value), digits)
        if (value > 0)
            return "+" + body
        if (value < 0)
            return "−" + body
        return body
    }

    function percent(value) {
        if (translator.language.length < 0 || !isFinite(value))
            return "—"
        const body = Math.abs(value).toLocaleString(Qt.locale(), "f", 2) + "%"
        if (value > 0)
            return "+" + body
        if (value < 0)
            return "−" + body
        return body
    }

    function volumeText(value) {
        if (translator.language.length < 0 || !isFinite(value) || value <= 0)
            return "—"
        const locale = Qt.locale()
        if (value >= 1e12)
            return (value / 1e12).toLocaleString(locale, "f", 2) + "T"
        if (value >= 1e9)
            return (value / 1e9).toLocaleString(locale, "f", 2) + "B"
        if (value >= 1e6)
            return (value / 1e6).toLocaleString(locale, "f", 2) + "M"
        if (value >= 1e3)
            return (value / 1e3).toLocaleString(locale, "f", 1) + "K"
        return value.toLocaleString(locale, "f", 0)
    }

    function moveColor(change) {
        if (!isFinite(change) || change === 0)
            return theme.colors.muted
        return change > 0 ? theme.colors.green : theme.colors.red
    }

    function inkOn(color) {
        var c = Qt.color(color)
        var y = 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b
        return y > 0.62 ? "#111111" : "#ffffff"
    }

    function sessionText(session) {
        if (session === "regular")
            return qsTr("Market open")
        if (session === "pre")
            return qsTr("Pre-market")
        if (session === "post")
            return qsTr("After hours")
        if (session === "closed")
            return qsTr("Market closed")
        return ""
    }

    function periodText(range) {
        if (range === "1D")
            return qsTr("Today")
        if (range === "1W")
            return qsTr("Past week")
        if (range === "1M")
            return qsTr("Past month")
        if (range === "3M")
            return qsTr("Past 3 months")
        if (range === "6M")
            return qsTr("Past 6 months")
        if (range === "YTD")
            return qsTr("Year to date")
        if (range === "1Y")
            return qsTr("Past year")
        if (range === "5Y")
            return qsTr("Past 5 years")
        if (range === "ALL")
            return qsTr("All time")
        return ""
    }

    function errorText() {
        if (translator.language.length < 0)
            return ""
        if (backend.errorCode === "network")
            return qsTr("Couldn't reach the market")
        if (backend.errorCode === "busy")
            return qsTr("The quote service is busy")
        if (backend.errorCode === "nodata")
            return qsTr("No data for %1").arg(backend.errorDetail)
        if (backend.errorCode === "watchlist")
            return qsTr("Couldn't read the watchlist")
        if (backend.errorCode === "save")
            return qsTr("Couldn't save the watchlist")
        if (backend.errorCode === "chart")
            return qsTr("Couldn't load the chart")
        return ""
    }

    function noticeText() {
        if (translator.language.length < 0)
            return ""
        if (backend.noticeCode === "duplicate")
            return qsTr("%1 is already on the watchlist").arg(backend.noticeSymbol)
        if (backend.noticeCode === "invalid")
            return qsTr("Enter a symbol like AAPL")
        if (backend.noticeCode === "full")
            return qsTr("The watchlist is full")
        return ""
    }

    function typeText(type) {
        if (type === "EQUITY")
            return qsTr("Equity")
        if (type === "ETF")
            return qsTr("ETF")
        if (type === "INDEX")
            return qsTr("Index")
        if (type === "CRYPTOCURRENCY")
            return qsTr("Crypto")
        if (type === "MUTUALFUND")
            return qsTr("Fund")
        return type
    }

    function timeText(epoch) {
        if (translator.language.length < 0 || !epoch)
            return ""
        return new Date(epoch * 1000).toLocaleString(Qt.locale(), Locale.ShortFormat)
    }

    function stepRange(delta) {
        var ids = ["1D", "1W", "1M", "3M", "6M", "YTD", "1Y", "5Y", "ALL"]
        var i = ids.indexOf(backend.range)
        if (i < 0)
            i = 0
        backend.setRange(ids[Math.max(0, Math.min(ids.length - 1, i + delta))])
    }

    function commitAdd() {
        var symbol = field.text
        if (resultList.count > 0 && resultList.currentIndex >= 0)
            symbol = backend.searchResults[resultList.currentIndex].symbol
        if (backend.addSymbol(symbol))
            addDialog.close()
    }

    Shortcut { sequence: "Up"; enabled: !win.blocked; onActivated: backend.currentIndex = Math.max(0, backend.currentIndex - 1) }
    Shortcut { sequence: "Down"; enabled: !win.blocked; onActivated: backend.currentIndex = Math.min(list.count - 1, backend.currentIndex + 1) }
    Shortcut { sequence: "Left"; enabled: !win.blocked; onActivated: win.stepRange(-1) }
    Shortcut { sequence: "Right"; enabled: !win.blocked; onActivated: win.stepRange(1) }
    Shortcut { sequence: "A"; enabled: !win.blocked; onActivated: addDialog.open() }
    Shortcut { sequence: "Delete"; enabled: !win.blocked && backend.hasSelection; onActivated: removeDialog.open() }
    Shortcut { sequence: "Backspace"; enabled: !win.blocked && backend.hasSelection; onActivated: removeDialog.open() }
    Shortcut { sequence: "Space"; enabled: !win.blocked; onActivated: backend.refresh() }
    Shortcut { sequence: "R"; enabled: !win.blocked; onActivated: backend.refresh() }
    Shortcut { sequence: "?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: !win.blocked; onActivated: Qt.quit() }
    Shortcut { sequence: "1"; enabled: !win.blocked; onActivated: backend.setRange("1D") }
    Shortcut { sequence: "2"; enabled: !win.blocked; onActivated: backend.setRange("1W") }
    Shortcut { sequence: "3"; enabled: !win.blocked; onActivated: backend.setRange("1M") }
    Shortcut { sequence: "4"; enabled: !win.blocked; onActivated: backend.setRange("3M") }
    Shortcut { sequence: "5"; enabled: !win.blocked; onActivated: backend.setRange("6M") }
    Shortcut { sequence: "6"; enabled: !win.blocked; onActivated: backend.setRange("YTD") }
    Shortcut { sequence: "7"; enabled: !win.blocked; onActivated: backend.setRange("1Y") }
    Shortcut { sequence: "8"; enabled: !win.blocked; onActivated: backend.setRange("5Y") }
    Shortcut { sequence: "9"; enabled: !win.blocked; onActivated: backend.setRange("ALL") }

    Connections {
        target: backend
        function onChartChanged() { win.scrubIndex = -1 }
    }

    Component.onCompleted: backend.refresh()
    onActiveChanged: backend.setWindowActive(active)

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            Rectangle {
                Layout.preferredWidth: 380
                Layout.fillHeight: true
                color: theme.background

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 8
                        Layout.rightMargin: 8
                        Layout.topMargin: 8
                        spacing: 0

                        Label {
                            Layout.fillWidth: true
                            text: qsTr("Watchlist")
                            font.pixelSize: 22
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            text: qsTr("%Ln symbols", "", list.count)
                            color: theme.colors.muted
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            visible: backend.loading
                            text: qsTr("Loading quotes…")
                            color: theme.colors.muted
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }

                    ListView {
                        id: list
                        objectName: "list"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: backend.watch
                        currentIndex: backend.currentIndex
                        spacing: 2
                        boundsBehavior: Flickable.StopAtBounds
                        keyNavigationEnabled: false

                        delegate: Item {
                            required property int index
                            required property string symbol
                            required property string name
                            required property real price
                            required property real change
                            required property real changePercent
                            required property var spark
                            required property int decimals
                            required property bool loaded

                            width: ListView.view.width
                            height: 72

                            Rectangle {
                                anchors.fill: parent
                                radius: Math.min(4, theme.radius)
                                color: index === backend.currentIndex ? theme.colors.selection : "transparent"

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: 3
                                    visible: index === backend.currentIndex
                                    color: theme.accent
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 10

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Label {
                                        Layout.fillWidth: true
                                        text: name
                                        font.pixelSize: 15
                                        font.bold: true
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: symbol
                                        font.pixelSize: 12
                                        color: theme.colors.muted
                                        elide: Text.ElideRight
                                    }
                                }

                                Sparkline {
                                    Layout.preferredWidth: 84
                                    Layout.preferredHeight: 32
                                    Layout.alignment: Qt.AlignVCenter
                                    visible: loaded && spark.length > 1
                                    closes: spark
                                    lineColor: win.moveColor(change)
                                }

                                ColumnLayout {
                                    Layout.preferredWidth: 92
                                    spacing: 4

                                    Label {
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignRight
                                        text: loaded ? win.money(price, decimals) : "—"
                                        font.pixelSize: 15
                                        font.bold: true
                                        elide: Text.ElideRight
                                    }
                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 22
                                        radius: Math.min(4, theme.radius)
                                        color: loaded ? win.moveColor(changePercent) : "transparent"

                                        Label {
                                            anchors.centerIn: parent
                                            width: parent.width - 8
                                            horizontalAlignment: Text.AlignHCenter
                                            text: loaded ? win.percent(changePercent) : "—"
                                            font.pixelSize: 12
                                            font.bold: true
                                            elide: Text.ElideRight
                                            color: loaded ? win.inkOn(win.moveColor(changePercent)) : theme.colors.muted
                                        }
                                    }
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: backend.currentIndex = index
                            }
                        }
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: list.count === 0
                    text: qsTr("Press A to add a symbol")
                    color: theme.colors.muted
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: theme.colors.selection
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Label {
                    anchors.centerIn: parent
                    visible: !backend.hasSelection
                    text: qsTr("Press A to add a symbol")
                    color: theme.colors.muted
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 28
                    visible: backend.hasSelection
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16

                        Label {
                            id: company
                            objectName: "company"
                            Layout.fillWidth: true
                            text: backend.company
                            font.pixelSize: 26
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Label {
                            text: win.sessionText(backend.session)
                            color: theme.colors.muted
                            font.pixelSize: 13
                            visible: text !== ""
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: {
                            if (translator.language.length < 0)
                                return ""
                            let line = backend.exchange
                            if (backend.symbol !== "")
                                line = line === "" ? backend.symbol : line + " · " + backend.symbol
                            if (backend.currency !== "")
                                line = line + " · " + backend.currency
                            return line
                        }
                        color: theme.colors.muted
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }

                    Label {
                        id: price
                        objectName: "price"
                        Layout.fillWidth: true
                        text: backend.loaded ? win.money(win.shownPrice, backend.decimals) : "—"
                        font.pixelSize: 48
                        font.bold: true
                        elide: Text.ElideRight
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Label {
                            text: backend.loaded ? win.signed(win.shownChange, backend.decimals) : "—"
                            color: win.moveColor(win.shownChange)
                            font.pixelSize: 16
                            font.bold: true
                        }
                        Label {
                            text: backend.loaded ? win.percent(win.shownPercent) : ""
                            color: win.moveColor(win.shownChange)
                            font.pixelSize: 16
                        }
                        Label {
                            text: win.periodText(backend.range)
                            color: theme.colors.muted
                            font.pixelSize: 14
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: backend.marketTime > 0 ? qsTr("As of %1").arg(win.timeText(backend.marketTime)) : ""
                            color: theme.colors.muted
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                    }

                    Label {
                        objectName: "error"
                        Layout.fillWidth: true
                        visible: win.errorText() !== ""
                        text: win.errorText()
                        color: theme.colors.red
                        wrapMode: Text.Wrap
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 160

                        PriceChart {
                            id: chart
                            objectName: "chart"
                            anchors.fill: parent
                            anchors.bottomMargin: 8
                            closes: backend.chartCloses
                            referencePrice: backend.chartBaseline
                            showReference: backend.range === "1D" && isFinite(backend.chartBaseline)
                            lineColor: win.moveColor(win.shownChange)
                            referenceColor: theme.colors.muted
                            guideColor: theme.foreground
                            hoverIndex: win.scrubIndex
                        }

                        HoverHandler {
                            id: chartHover
                            onHoveredChanged: if (!hovered) win.scrubIndex = -1
                            onPointChanged: {
                                if (!hovered || backend.chartCloses.length < 2 || chart.width <= 0) {
                                    win.scrubIndex = -1
                                    return
                                }
                                var i = Math.round(point.position.x / chart.width * (backend.chartCloses.length - 1))
                                win.scrubIndex = Math.max(0, Math.min(backend.chartCloses.length - 1, i))
                            }
                        }

                        Label {
                            visible: win.scrubIndex >= 0
                            text: win.scrubIndex >= 0 ? win.timeText(backend.chartTimes[win.scrubIndex]) : ""
                            color: theme.foreground
                            font.pixelSize: 12
                            padding: 4
                            background: Rectangle {
                                color: theme.background
                                border.color: theme.colors.selection
                                radius: Math.min(4, theme.radius)
                            }
                            x: Math.max(0, Math.min(chart.width - width, chartHover.point.position.x - width / 2))
                            y: 0
                        }

                        Label {
                            anchors.centerIn: parent
                            visible: backend.chartCloses.length < 2
                            text: backend.loading ? qsTr("Loading quotes…") : qsTr("No chart for this range")
                            color: theme.colors.muted
                        }
                    }

                    Row {
                        id: rangeRow
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredHeight: 32
                        spacing: 4

                        Repeater {
                            model: win.ranges
                            delegate: Rectangle {
                                required property var modelData
                                width: rangeLabel.implicitWidth + 16
                                height: 28
                                radius: Math.min(4, theme.radius)
                                color: backend.range === modelData.id ? theme.accent : "transparent"

                                Label {
                                    id: rangeLabel
                                    objectName: backend.range === modelData.id ? "selectedRange" : ""
                                    anchors.centerIn: parent
                                    text: modelData.label
                                    font.pixelSize: 13
                                    font.bold: backend.range === modelData.id
                                    color: backend.range === modelData.id ? theme.accentForeground : theme.foreground
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: backend.setRange(modelData.id)
                                }
                            }
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 4
                        columnSpacing: 18
                        rowSpacing: 12

                        Repeater {
                            model: {
                                if (translator.language.length < 0)
                                    return []
                                const digits = backend.decimals
                                return [
                                    { label: qsTr("Open"), value: backend.loaded ? win.money(backend.dayOpen, digits) : "—" },
                                    { label: qsTr("High"), value: backend.loaded ? win.money(backend.dayHigh, digits) : "—" },
                                    { label: qsTr("Low"), value: backend.loaded ? win.money(backend.dayLow, digits) : "—" },
                                    { label: qsTr("Volume"), value: backend.loaded ? win.volumeText(backend.volume) : "—" },
                                    { label: qsTr("Prev close"), value: backend.loaded ? win.money(backend.previousClose, digits) : "—" },
                                    { label: qsTr("52W high"), value: backend.loaded ? win.money(backend.yearHigh, digits) : "—" },
                                    { label: qsTr("52W low"), value: backend.loaded ? win.money(backend.yearLow, digits) : "—" }
                                ]
                            }
                            delegate: ColumnLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 2

                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.label
                                    color: theme.colors.muted
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.value
                                    font.pixelSize: 15
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Dialog {
        id: addDialog
        objectName: "addDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        title: qsTr("Add a symbol")
        Material.roundedScale: theme.radius
        padding: 20
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onOpened: {
            field.text = ""
            backend.clearNotice()
            backend.search("")
            field.forceActiveFocus()
        }

        ColumnLayout {
            implicitWidth: 400
            spacing: 10
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            TextField {
                id: field
                // The floated placeholder is clipped if the field is only as wide
                // as an empty control, so give it a width of its own.
                implicitWidth: 380
                Layout.fillWidth: true
                Layout.minimumWidth: 380
                placeholderText: qsTr("Symbol or company")
                Material.roundedScale: theme.radius
                onTextChanged: searchTimer.restart()
                onAccepted: win.commitAdd()
                Keys.onUpPressed: resultList.decrementCurrentIndex()
                Keys.onDownPressed: resultList.incrementCurrentIndex()
            }
            Timer {
                id: searchTimer
                interval: 250
                onTriggered: backend.search(field.text)
            }
            Label {
                Layout.fillWidth: true
                visible: win.noticeText() !== ""
                text: win.noticeText()
                color: theme.colors.red
                wrapMode: Text.Wrap
            }
            Label {
                Layout.fillWidth: true
                visible: backend.searching && resultList.count === 0
                text: qsTr("Searching…")
                color: theme.colors.muted
            }
            Label {
                Layout.fillWidth: true
                visible: backend.searchErrorCode === "network"
                text: qsTr("Couldn't reach the market")
                color: theme.colors.red
                wrapMode: Text.Wrap
            }
            ListView {
                id: resultList
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(220, Math.max(count, 1) * 48)
                visible: count > 0
                clip: true
                model: backend.searchResults
                currentIndex: 0
                keyNavigationEnabled: false
                boundsBehavior: Flickable.StopAtBounds

                delegate: Item {
                    required property int index
                    required property string symbol
                    required property string name
                    required property string exchange
                    required property string type
                    width: resultList.width
                    height: 48

                    Rectangle {
                        anchors.fill: parent
                        radius: Math.min(4, theme.radius)
                        color: resultList.currentIndex === index ? theme.colors.selection : "transparent"
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 8

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Label {
                                Layout.fillWidth: true
                                text: symbol
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                text: name
                                color: theme.colors.muted
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }
                        Label {
                            text: win.typeText(type)
                            color: theme.colors.muted
                            font.pixelSize: 12
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: resultList.currentIndex = index
                        onDoubleClicked: win.commitAdd()
                    }
                }
            }
            Label {
                Layout.fillWidth: true
                visible: field.text.trim() !== "" && !backend.searching && resultList.count === 0 && backend.searchErrorCode === ""
                text: qsTr("No matches")
                color: theme.colors.muted
            }
        }
    }

    Dialog {
        id: removeDialog
        objectName: "removeDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        title: qsTr("Remove %1?").arg(backend.symbol)
        standardButtons: Dialog.Cancel | Dialog.Ok
        Material.roundedScale: theme.radius
        padding: 20
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onAccepted: backend.removeAt(backend.currentIndex)

        ColumnLayout {
            implicitWidth: 340
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.fillWidth: true
                text: qsTr("This only removes it from the watchlist.")
                wrapMode: Text.Wrap
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: win.shortcuts
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 110
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
