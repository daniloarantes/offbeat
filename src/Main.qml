import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 960
    height: 680
    minimumWidth: 680
    minimumHeight: 480
    visible: true
    title: "Mixtape"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool typing: urlField.activeFocus || quitDialog.opened
    readonly property color surfaceColor: theme.colors.lighter_background || (theme.light ? "#f0f0f0" : "#1c1c1e")
    readonly property color borderColor: theme.colors.selection || (theme.light ? "#d4d4d8" : "#323236")
    readonly property color mutedColor: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.68)
    readonly property color successColor: theme.colors.green || "#22c55e"
    readonly property color dangerColor: theme.colors.red || "#ef4444"
    property bool forceQuit: false

    readonly property var formatCodes: ["opus", "flac", "m4a", "mp3"]

    function requestQuit() {
        if (backend.downloading) {
            quitDialog.open()
        } else {
            Qt.quit()
        }
    }

    function errorText() {
        if (backend.errorKey === "")
            return ""
        if (backend.errorKey === "invalid_url")
            return qsTr("Enter a valid Spotify, YouTube, or YouTube Music link.")
        if (backend.errorKey === "network_error")
            return qsTr("Could not load link: %1").arg(backend.errorDetail)
        if (backend.errorKey === "youtube_error")
            return backend.errorDetail.length > 0
                   ? qsTr("Could not load link: %1").arg(backend.errorDetail)
                   : qsTr("Could not read track list from this link.")
        if (backend.errorKey === "parse_failed")
            return qsTr("Could not read track list from this link.")
        if (backend.errorKey === "not_found")
            return qsTr("Playlist not found or is private.")
        if (backend.errorKey === "empty_playlist")
            return qsTr("No playable tracks found in this link.")
        if (backend.errorKey === "missing_tool")
            return qsTr("Required tool '%1' was not found on PATH.").arg(backend.errorDetail)
        if (backend.errorKey === "folder_error")
            return qsTr("Could not create folder: %1").arg(backend.errorDetail)
        if (backend.errorKey === "portal_unavailable")
            return qsTr("Desktop folder picker is unavailable.")
        return backend.errorDetail
    }

    function trackStatusText(status, progress) {
        const lang = translator.language
        void lang
        if (status === "queued")
            return qsTr("Queued")
        if (status === "downloading")
            return qsTr("%1%").arg(Math.round(progress * 100).toLocaleString(Qt.locale(), "f", 0))
        if (status === "converting")
            return qsTr("Converting")
        if (status === "done")
            return qsTr("Done")
        if (status === "skipped")
            return qsTr("Exists")
        if (status === "failed")
            return qsTr("Failed")
        return ""
    }

    function trackStatusColor(status) {
        if (status === "done" || status === "skipped")
            return win.successColor
        if (status === "failed")
            return win.dangerColor
        if (status === "downloading" || status === "converting")
            return theme.accent
        return win.mutedColor
    }

    function shortFolderLabel(path) {
        if (!path)
            return ""
        const parts = path.split("/").filter(function(p) { return p.length > 0 })
        if (parts.length <= 2)
            return path
        return ".../" + parts.slice(parts.length - 2).join("/")
    }

    onClosing: function(close) {
        if (backend.downloading && !win.forceQuit) {
            close.accepted = false
            quitDialog.open()
        }
    }

    Connections {
        target: backend
        function onUrlChanged() {
            if (urlField.text !== backend.url)
                urlField.text = backend.url
        }
    }

    Shortcut {
        sequence: "Ctrl+L"
        onActivated: {
            urlField.forceActiveFocus()
            urlField.selectAll()
        }
    }
    Shortcut {
        sequence: "Escape"
        onActivated: {
            if (help.opened)
                help.close()
            else if (quitDialog.opened)
                quitDialog.close()
            else if (urlField.activeFocus)
                urlField.focus = false
        }
    }
    Shortcut {
        sequence: "?"
        enabled: !win.typing
        onActivated: help.opened ? help.close() : help.open()
    }
    Shortcut {
        sequence: "F1"
        onActivated: help.opened ? help.close() : help.open()
    }
    Shortcut {
        sequence: "Space"
        enabled: !win.typing && !help.opened && (backend.downloading || (backend.selectedCount > 0 && backend.missingTool === ""))
        onActivated: backend.toggleDownload()
    }
    Shortcut {
        sequence: "Up"
        enabled: !win.typing && !help.opened && trackList.count > 0
        onActivated: trackList.decrementCurrentIndex()
    }
    Shortcut {
        sequence: "Down"
        enabled: !win.typing && !help.opened && trackList.count > 0
        onActivated: trackList.incrementCurrentIndex()
    }
    Shortcut {
        sequence: "X"
        enabled: !win.typing && !help.opened && !backend.downloading && trackList.currentIndex >= 0
        onActivated: backend.toggleTrack(trackList.currentIndex)
    }
    Shortcut {
        sequence: "A"
        enabled: !win.typing && !help.opened && !backend.downloading && trackList.count > 0
        onActivated: backend.toggleSelectAll()
    }
    Shortcut {
        sequence: "O"
        enabled: !win.typing && !help.opened && !backend.downloading
        onActivated: backend.chooseOutputDir()
    }
    Shortcut {
        sequence: "Ctrl+O"
        enabled: !backend.downloading
        onActivated: backend.chooseOutputDir()
    }
    Shortcut {
        sequence: "F"
        enabled: !win.typing && !help.opened
        onActivated: backend.openOutputDir()
    }
    Shortcut {
        sequence: "R"
        enabled: !win.typing && !help.opened && !backend.downloading && backend.failedCount > 0
        onActivated: backend.retryFailed()
    }
    Shortcut {
        sequence: "Q"
        enabled: !win.typing
        onActivated: win.requestQuit()
    }
    Shortcut {
        sequence: "Ctrl+Q"
        onActivated: win.requestQuit()
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Top URL bar
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: urlBarLayout.implicitHeight + 28
                color: win.surfaceColor

                RowLayout {
                    id: urlBarLayout
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    anchors.topMargin: 16
                    anchors.bottomMargin: 12
                    spacing: 10

                    TextField {
                        id: urlField
                        objectName: "urlField"
                        Layout.fillWidth: true
                        text: backend.url
                        placeholderText: qsTr("Paste a Spotify, YouTube, or YouTube Music link")
                        selectByMouse: true
                        Material.roundedScale: theme.radius
                        onAccepted: backend.loadUrl(text)
                    }

                    Button {
                        id: loadButton
                        objectName: "loadButton"
                        text: backend.loading ? qsTr("Loading...") : qsTr("Load")
                        highlighted: true
                        enabled: !backend.loading && urlField.text.trim().length > 0
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: {
                            urlField.focus = false
                            backend.loadUrl(urlField.text)
                        }
                        background: Rectangle {
                            implicitWidth: 88
                            implicitHeight: 40
                            radius: theme.radius
                            color: loadButton.enabled
                                   ? (loadButton.down ? Qt.darker(theme.accent, 1.12) : theme.accent)
                                   : win.borderColor
                        }
                        contentItem: Label {
                            text: loadButton.text
                            font: loadButton.font
                            color: loadButton.enabled ? theme.accentForeground : win.mutedColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: win.borderColor
                }
            }

            // Missing tool or error banner
            Rectangle {
                id: errorBanner
                objectName: "errorBanner"
                Layout.fillWidth: true
                visible: backend.errorKey !== "" || backend.missingTool !== ""
                implicitHeight: visible ? bannerRow.implicitHeight + 16 : 0
                color: Qt.rgba(win.dangerColor.r, win.dangerColor.g, win.dangerColor.b, 0.14)

                RowLayout {
                    id: bannerRow
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    anchors.topMargin: 8
                    anchors.bottomMargin: 8
                    spacing: 12

                    Label {
                        objectName: "errorLabel"
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        color: theme.foreground
                        text: backend.errorKey !== ""
                              ? win.errorText()
                              : qsTr("Required tool '%1' was not found on PATH.").arg(backend.missingTool)
                    }

                    Button {
                        visible: backend.errorKey !== ""
                        flat: true
                        text: qsTr("Dismiss")
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: backend.clearError()
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: Qt.rgba(win.dangerColor.r, win.dangerColor.g, win.dangerColor.b, 0.4)
                }
            }

            // Main area: empty state (0) or loaded track list (1)
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: backend.trackCount > 0 ? 1 : 0

                // Page 0: Empty / loading state
                Item {
                    ColumnLayout {
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 64, 480)
                        spacing: 14

                        Image {
                            Layout.alignment: Qt.AlignHCenter
                            source: "qrc:/mixtape.svg"
                            sourceSize: Qt.size(56, 56)
                            visible: !backend.loading
                        }

                        BusyIndicator {
                            Layout.alignment: Qt.AlignHCenter
                            running: backend.loading
                            visible: backend.loading
                        }

                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            font.pixelSize: 22
                            font.bold: true
                            text: backend.loading
                                  ? qsTr("Fetching playlist...")
                                  : qsTr("Paste a Spotify or YouTube link")
                        }

                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            color: win.mutedColor
                            text: qsTr("Mixtape loads playlists, albums, and tracks from Spotify, YouTube, or YouTube Music and downloads each song in the best audio quality.")
                        }

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.topMargin: 8
                            font.pixelSize: 12
                            color: win.mutedColor
                            text: qsTr("Press ? for keyboard shortcuts")
                        }
                    }
                }

                // Page 1: Playlist header and track list
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 12

                        // Playlist summary card
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: headerRow.implicitHeight + 20
                            color: win.surfaceColor
                            border.color: win.borderColor
                            radius: theme.radius

                            RowLayout {
                                id: headerRow
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 14

                                Rectangle {
                                    Layout.preferredWidth: 56
                                    Layout.preferredHeight: 56
                                    radius: Math.min(4, theme.radius)
                                    color: theme.background
                                    border.color: win.borderColor
                                    clip: true

                                    Image {
                                        anchors.centerIn: parent
                                        width: 32
                                        height: 32
                                        source: "qrc:/mixtape.svg"
                                        sourceSize: Qt.size(32, 32)
                                        visible: coverImage.status !== Image.Ready
                                    }

                                    Image {
                                        id: coverImage
                                        anchors.fill: parent
                                        source: backend.coverUrl
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Label {
                                        objectName: "playlistTitle"
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignLeft
                                        text: backend.playlistTitle
                                        font.pixelSize: 20
                                        font.bold: true
                                        elide: Text.ElideRight
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Label {
                                            visible: backend.playlistSubtitle.length > 0
                                            text: backend.playlistSubtitle
                                            color: win.mutedColor
                                            elide: Text.ElideRight
                                            Layout.maximumWidth: 260
                                        }

                                        Label {
                                            visible: backend.playlistSubtitle.length > 0
                                            text: "·"
                                            color: win.mutedColor
                                        }

                                        Label {
                                            objectName: "trackSummary"
                                            text: qsTr("%Ln tracks", "", backend.trackCount)
                                            color: win.mutedColor
                                        }

                                        Label {
                                            text: "·"
                                            color: win.mutedColor
                                        }

                                        Label {
                                            objectName: "selectedSummary"
                                            text: qsTr("%1 selected").arg(backend.selectedCount)
                                            color: theme.accent
                                            font.bold: true
                                        }
                                    }
                                }

                                Button {
                                    id: retryButton
                                    objectName: "retryButton"
                                    visible: backend.failedCount > 0 && !backend.downloading
                                    flat: true
                                    text: qsTr("Retry failed (%1)").arg(backend.failedCount)
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    onClicked: backend.retryFailed()
                                }

                                Button {
                                    id: selectToggleButton
                                    objectName: "selectToggleButton"
                                    flat: true
                                    enabled: !backend.downloading
                                    text: backend.selectedCount === backend.trackCount
                                          ? qsTr("Select none")
                                          : qsTr("Select all")
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    onClicked: backend.toggleSelectAll()
                                }
                            }
                        }

                        // Track list container
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            color: "transparent"
                            border.color: win.borderColor
                            radius: theme.radius
                            clip: true

                            ListView {
                                id: trackList
                                objectName: "trackList"
                                anchors.fill: parent
                                anchors.margins: 6
                                clip: true
                                spacing: 2
                                model: backend.tracks
                                onCountChanged: if (count > 0 && currentIndex < 0) currentIndex = 0
                                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                                delegate: Rectangle {
                                    id: rowItem
                                    required property int index
                                    required property int number
                                    required property string title
                                    required property string artist
                                    required property string duration
                                    required property bool selected
                                    required property string status
                                    required property double progress
                                    required property string error

                                    width: ListView.view.width
                                    height: 52
                                    radius: Math.min(4, theme.radius)
                                    color: ListView.isCurrentItem
                                           ? Qt.rgba(win.borderColor.r, win.borderColor.g, win.borderColor.b, 0.55)
                                           : (rowHover.hovered
                                              ? Qt.rgba(win.borderColor.r, win.borderColor.g, win.borderColor.b, 0.25)
                                              : "transparent")

                                    HoverHandler { id: rowHover }

                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: {
                                            trackList.currentIndex = rowItem.index
                                            if (!backend.downloading)
                                                backend.toggleTrack(rowItem.index)
                                        }
                                    }

                                    // Per-track download progress bar along the bottom edge
                                    Rectangle {
                                        visible: rowItem.status === "downloading" || rowItem.status === "converting"
                                        anchors.left: parent.left
                                        anchors.bottom: parent.bottom
                                        height: 2
                                        width: parent.width * Math.max(0.02, rowItem.progress)
                                        color: theme.accent
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 12
                                        spacing: 10

                                        // Selection box
                                        Rectangle {
                                            Layout.preferredWidth: 18
                                            Layout.preferredHeight: 18
                                            radius: Math.min(3, theme.radius)
                                            color: rowItem.selected ? theme.accent : "transparent"
                                            border.color: rowItem.selected ? theme.accent : win.mutedColor
                                            border.width: 1.5
                                            opacity: backend.downloading ? 0.6 : 1.0

                                            Label {
                                                anchors.centerIn: parent
                                                visible: rowItem.selected
                                                text: "✓"
                                                font.pixelSize: 12
                                                font.bold: true
                                                color: theme.accentForeground
                                            }
                                        }

                                        // Track number
                                        Label {
                                            Layout.preferredWidth: 28
                                            horizontalAlignment: Text.AlignRight
                                            text: rowItem.number.toString()
                                            font.pixelSize: 12
                                            color: win.mutedColor
                                        }

                                        // Title and artist
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 1

                                            Label {
                                                Layout.fillWidth: true
                                                horizontalAlignment: Text.AlignLeft
                                                text: rowItem.title
                                                elide: Text.ElideRight
                                                font.pixelSize: 14
                                                opacity: rowItem.selected ? 1.0 : 0.55
                                            }

                                            Label {
                                                Layout.fillWidth: true
                                                horizontalAlignment: Text.AlignLeft
                                                text: rowItem.error.length > 0 ? rowItem.error : rowItem.artist
                                                elide: Text.ElideRight
                                                font.pixelSize: 12
                                                color: rowItem.error.length > 0 ? win.dangerColor : win.mutedColor
                                                opacity: rowItem.selected || rowItem.error.length > 0 ? 1.0 : 0.55
                                            }
                                        }

                                        // Status indicator
                                        Label {
                                            visible: rowItem.status !== "idle"
                                            text: win.trackStatusText(rowItem.status, rowItem.progress)
                                            color: win.trackStatusColor(rowItem.status)
                                            font.pixelSize: 12
                                            font.bold: rowItem.status === "downloading" || rowItem.status === "converting"
                                        }

                                        // Duration
                                        Label {
                                            Layout.preferredWidth: 46
                                            horizontalAlignment: Text.AlignRight
                                            text: rowItem.duration
                                            font.pixelSize: 12
                                            color: win.mutedColor
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Bottom action bar
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: footerRow.implicitHeight + 24
                color: win.surfaceColor

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 1
                    color: win.borderColor
                }

                Rectangle {
                    visible: backend.downloading
                    anchors.left: parent.left
                    anchors.top: parent.top
                    height: 3
                    width: parent.width * backend.overallProgress
                    color: theme.accent
                }

                RowLayout {
                    id: footerRow
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    anchors.topMargin: 12
                    anchors.bottomMargin: 12
                    spacing: 10

                    ComboBox {
                        id: formatBox
                        objectName: "formatBox"
                        enabled: !backend.downloading
                        Layout.preferredWidth: 192
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        model: [
                            qsTr("Opus (Best)"),
                            qsTr("FLAC (Lossless)"),
                            qsTr("M4A (AAC)"),
                            qsTr("MP3 (320k)")
                        ]
                        currentIndex: Math.max(0, win.formatCodes.indexOf(backend.format))
                        onActivated: function(idx) {
                            if (idx >= 0 && idx < win.formatCodes.length)
                                backend.format = win.formatCodes[idx]
                        }
                    }

                    Button {
                        id: folderButton
                        objectName: "folderButton"
                        flat: true
                        enabled: !backend.downloading
                        Layout.fillWidth: true
                        Layout.minimumWidth: 120
                        text: qsTr("Save to: %1").arg(win.shortFolderLabel(backend.targetFolder))
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: backend.chooseOutputDir()
                        ToolTip.visible: hovered
                        ToolTip.text: backend.targetFolder
                        contentItem: Label {
                            text: folderButton.text
                            font: folderButton.font
                            color: folderButton.enabled ? theme.foreground : win.mutedColor
                            horizontalAlignment: Text.AlignLeft
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideMiddle
                        }
                    }

                    Button {
                        id: openFolderButton
                        objectName: "openFolderButton"
                        flat: true
                        text: qsTr("Open folder")
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: backend.openOutputDir()
                    }

                    Label {
                        objectName: "progressSummary"
                        visible: backend.downloading || backend.completedCount > 0 || backend.failedCount > 0
                        color: win.mutedColor
                        font.pixelSize: 13
                        text: {
                            const lang = translator.language
                            void lang
                            if (backend.downloading)
                                return qsTr("%1 / %2").arg(backend.queueFinished).arg(backend.queueTotal)
                            if (backend.failedCount > 0)
                                return qsTr("%1 done, %2 failed").arg(backend.completedCount).arg(backend.failedCount)
                            return qsTr("%Ln tracks saved", "", backend.completedCount)
                        }
                    }

                    Button {
                        id: downloadButton
                        objectName: "downloadButton"
                        highlighted: true
                        enabled: backend.downloading || (backend.selectedCount > 0 && backend.missingTool === "")
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        text: backend.downloading
                              ? qsTr("Cancel")
                              : (backend.trackCount > 0
                                 ? qsTr("Download (%1)").arg(backend.selectedCount)
                                 : qsTr("Download"))
                        onClicked: backend.toggleDownload()
                        background: Rectangle {
                            implicitWidth: 128
                            implicitHeight: 40
                            radius: theme.radius
                            color: downloadButton.enabled
                                   ? (downloadButton.down ? Qt.darker(theme.accent, 1.12) : theme.accent)
                                   : win.borderColor
                        }
                        contentItem: Label {
                            text: downloadButton.text
                            font: downloadButton.font
                            color: downloadButton.enabled ? theme.accentForeground : win.mutedColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }
        }
    }

    // Keyboard shortcuts overlay
    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: win.borderColor
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 10
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Keyboard shortcuts")
                font.pixelSize: 16
                font.bold: true
                Layout.bottomMargin: 4
            }

            Repeater {
                model: [
                    { keys: "Ctrl+L", action: qsTr("Focus the link field") },
                    { keys: "Space", action: qsTr("Start or cancel download") },
                    { keys: "Up / Down", action: qsTr("Move through the track list") },
                    { keys: "X", action: qsTr("Toggle the selected track") },
                    { keys: "A", action: qsTr("Select all or none") },
                    { keys: "O", action: qsTr("Choose download folder") },
                    { keys: "F", action: qsTr("Open download folder") },
                    { keys: "R", action: qsTr("Retry failed tracks") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 88
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }

    // Quit confirmation while downloads are active
    Dialog {
        id: quitDialog
        objectName: "quitDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Downloads in progress")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: win.borderColor
            radius: theme.radius
        }
        standardButtons: Dialog.Cancel | Dialog.Ok
        onAccepted: {
            backend.cancelDownload()
            win.forceQuit = true
            Qt.quit()
        }

        ColumnLayout {
            implicitWidth: 360
            spacing: 8
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("Cancel active downloads and quit Mixtape?")
            }
        }
    }
}
