pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Freefall 1.0

Window {
    id: root
    required property Desktop desktop
    required property Session session
    title: "Freefall"
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
    color: "transparent"
    width: mini ? 62 : Math.min(426, screen.width - 16)
    height: 50 + (panel.visible ? panel.height + 6 : 0)

    property bool mini: false
    property bool menu: false
    property string mode: "dry-run"
    readonly property bool pending: root.session.phase === Session.Consent
    readonly property bool restarting: root.session.phase === Session.RestartingPortal
    readonly property bool working: root.session.phase === Session.Preparing || root.session.phase === Session.Running || restarting
    readonly property bool portalTimeout: root.session.phase === Session.PortalTimeout
    property bool confirmRestart: false
    readonly property bool response: root.session.phase === Session.Answer || error
    readonly property bool error: root.session.phase === Session.Error || portalTimeout
    onMenuChanged: confirmRestart = false
    onMiniChanged: confirmRestart = false
    readonly property color accent: root.desktop.accent
    readonly property color bg: root.desktop.background
    readonly property color fg: root.desktop.foreground
    readonly property bool dark: bg.hslLightness < 0.5
    readonly property color muted: Qt.tint(bg, Qt.alpha(fg, 0.77))
    readonly property color line: Qt.tint(bg, Qt.alpha(fg, 0.26))
    readonly property color hover: Qt.tint(bg, Qt.alpha(fg, 0.10))
    readonly property color danger: dark ? "#ff8996" : "#ad2439"
    readonly property int corner: root.desktop.rounding
    readonly property string family: "Adwaita Sans"
    Material.theme: dark ? Material.Dark : Material.Light
    Material.accent: accent

    function dismiss() {
        menu = false
        root.session.reset()
        input.forceActiveFocus()
    }
    function collapse() {
        if (pending || working) return
        menu = false
        mini = !mini
        if (!mini) input.forceActiveFocus()
    }
    function submit() {
        if (!input.text.trim() || working || pending) return
        menu = false
        root.session.ask(input.text, mode)
    }

    Connections {
        target: root.desktop
        function onReopened() {
            root.mini = false
            root.menu = false
            input.forceActiveFocus()
        }
    }
    Connections {
        target: root.session
        function onChanged() {
            root.confirmRestart = false
            if (root.session.phase === Session.Answer && !root.session.isDemo) input.clear()
            if (root.session.phase === Session.Idle) input.forceActiveFocus()
            if (root.response) {
                copied.stop()
                outputScroll.contentY = 0
            }
        }
    }

    Shortcut {
        sequence: "Escape"
        onActivated: {
            if (root.menu) root.menu = false
            else if (root.confirmRestart) root.confirmRestart = false
            else if (root.response || root.pending || root.working) root.dismiss()
            else if (!root.mini) root.collapse()
            else root.close()
        }
    }
    Shortcut { sequence: "Ctrl+Q"; onActivated: root.close() }
    Shortcut { sequence: "Ctrl+L"; onActivated: { root.mini = false; input.forceActiveFocus(); input.selectAll() } }
    Shortcut {
        sequence: "Ctrl+M"
        enabled: !root.pending && !root.working
        onActivated: { root.mini = false; root.menu = !root.menu }
    }

    component Label: Text {
        font.family: root.family
        font.pixelSize: 14
        color: root.fg
        textFormat: Text.PlainText
        verticalAlignment: Text.AlignVCenter
    }

    component Action: Controls.AbstractButton {
        id: action
        property string glyph
        property bool primary: false
        property bool chevron: false
        property color tint: root.accent
        property color ink: primary ? (tint.hslLightness > 0.58 ? "#11141e" : "white") : root.fg
        implicitWidth: text ? contents.implicitWidth + 20 : 32
        implicitHeight: 32
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        opacity: enabled ? 1 : 0.48
        background: Rectangle {
            radius: Math.min(7, root.corner)
            color: action.primary ? (action.down ? Qt.darker(action.tint, 1.13)
                    : action.hovered ? Qt.lighter(action.tint, 1.09) : action.tint)
                : action.hovered || action.down ? root.hover : "transparent"
            border.width: action.visualFocus ? 1 : 0
            border.color: action.primary ? action.ink : root.accent
        }
        contentItem: Item {
            Row {
                id: contents
                anchors.centerIn: parent
                spacing: 4
                Glyph {
                    visible: !!action.glyph
                    name: action.glyph
                    ink: action.ink
                    anchors.verticalCenter: parent.verticalCenter
                }
                Label {
                    visible: !!action.text
                    text: action.text
                    color: action.ink
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    anchors.verticalCenter: parent.verticalCenter
                }
                Glyph {
                    visible: action.chevron
                    width: 14
                    height: 14
                    name: "down"
                    rotation: root.menu ? 180 : 0
                    ink: action.ink
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }

    component Choice: Controls.AbstractButton {
        id: choice
        required property string symbol
        required property string description
        property bool selected: false
        width: parent.width
        height: 48
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        background: Rectangle {
            color: choice.hovered || choice.visualFocus ? root.hover
                : choice.selected ? Qt.alpha(root.accent, 0.09) : "transparent"
            radius: Math.min(root.corner, 7)
        }
        contentItem: RowLayout {
            spacing: 10
            Glyph {
                Layout.leftMargin: 10
                name: choice.symbol
                ink: choice.selected ? root.accent : root.fg
            }
            Column {
                Layout.fillWidth: true
                spacing: 2
                Label { text: choice.text; font.weight: Font.DemiBold; color: choice.selected ? root.accent : root.fg }
                Label { text: choice.description; font.pixelSize: 12; color: root.muted }
            }
            Glyph { Layout.rightMargin: 12; name: "check"; ink: root.accent; visible: choice.selected }
        }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }

    component Surface: Rectangle {
        width: root.width
        color: root.bg
        radius: root.corner
        border.color: root.line
    }

    Surface {
        id: panel
        visible: !root.mini && (root.menu || root.pending || root.response)
        height: (root.menu ? choices.implicitHeight : root.pending ? consent.implicitHeight : result.implicitHeight) + 20
        Column {
            id: choices
            x: 10; y: 10; width: parent.width - 20
            visible: root.menu
            spacing: 3
            RowLayout {
                width: parent.width
                Label {
                    Layout.leftMargin: 10
                    Layout.fillWidth: true
                    text: "Freefall"
                    font.weight: Font.Bold
                    font.pixelSize: 15
                }
                Action {
                    glyph: "shrink"
                    Accessible.name: qsTr("Collapse")
                    onClicked: root.collapse()
                }
                Action {
                    objectName: "quit"
                    glyph: "close"
                    Accessible.name: qsTr("Quit Freefall")
                    onClicked: root.close()
                }
            }
            Choice {
                objectName: "guide"
                symbol: "eye"
                text: qsTr("Guide")
                description: qsTr("Explain what’s on screen without clicking.")
                selected: root.mode === "guide"
                onClicked: { root.mode = "guide"; root.menu = false; input.forceActiveFocus() }
            }
            Choice {
                objectName: "dry-run"
                symbol: "cursor"
                text: qsTr("Dry run")
                description: qsTr("Preview actions without changing anything.")
                selected: root.mode === "dry-run"
                onClicked: { root.mode = "dry-run"; root.menu = false; input.forceActiveFocus() }
            }
            Rectangle { width: parent.width; height: 1; color: root.line }
            Choice {
                objectName: "demo"
                symbol: "play"
                text: qsTr("Try offline demo")
                description: qsTr("Use a sample screen and a scripted reply.")
                onClicked: { root.menu = false; root.session.runDemo() }
            }
        }
        Column {
            id: consent
            visible: root.pending
            x: 16; y: 10; width: parent.width - 32
            spacing: 9
            Row {
                spacing: 8
                height: 30
                Glyph { name: "display"; ink: root.accent; anchors.verticalCenter: parent.verticalCenter }
                Label { text: qsTr("Share your screen?"); font.weight: Font.Bold; anchors.verticalCenter: parent.verticalCenter }
            }
            Label {
                text: root.session.recipients
                width: parent.width
                wrapMode: Text.Wrap
                font.weight: Font.DemiBold
                color: root.accent
            }
            Label {
                text: qsTr("Your request and the entire selected screen will be shared for this task. Hide sensitive content first.")
                width: parent.width
                wrapMode: Text.Wrap
                lineHeight: 1.14
                font.pixelSize: 13
            }
            Row {
                spacing: 8
                anchors.right: parent.right
                Action { objectName: "cancel"; text: qsTr("Cancel"); onClicked: root.dismiss() }
                Action { objectName: "approve"; primary: true; text: qsTr("Share once"); onClicked: root.session.allowOnce() }
            }
        }
        Column {
            id: result
            visible: root.response && !root.menu
            x: 14; y: 10; width: parent.width - 28
            spacing: 6
            RowLayout {
                width: parent.width
                Label {
                    Layout.fillWidth: true
                    text: root.confirmRestart ? qsTr("Restart screen sharing?")
                        : root.portalTimeout ? qsTr("Screen sharing timed out")
                        : root.error ? qsTr("Couldn’t complete the request") : root.session.isDemo ? qsTr("Offline demo") : "Freefall"
                    font.weight: Font.Bold
                    color: root.error ? root.danger : root.accent
                }
                Action {
                    objectName: "copy"
                    visible: !root.portalTimeout
                    glyph: copied.running ? "check" : "copy"
                    Accessible.name: qsTr("Copy reply")
                    onClicked: { root.desktop.copy(root.session.message); copied.restart() }
                    Timer { id: copied; interval: 1500 }
                }
                Action { objectName: "dismiss"; glyph: "close"; Accessible.name: qsTr("Dismiss"); onClicked: root.dismiss() }
            }
            Flickable {
                id: outputScroll
                clip: true
                width: parent.width
                height: Math.min(218, output.height + 6)
                contentWidth: width
                contentHeight: output.height + 6
                boundsBehavior: Flickable.StopAtBounds
                Controls.ScrollBar.vertical: Controls.ScrollBar {}
                TextEdit {
                    id: output
                    width: outputScroll.width - 10
                    color: root.fg
                    selectionColor: root.accent
                    selectedTextColor: root.bg
                    textFormat: TextEdit.PlainText
                    text: root.confirmRestart
                        ? qsTr("Restarting the Hyprland portal will end other active screen shares. Your question will stay here. Press Enter afterwards to try again.")
                        : root.session.message
                    wrapMode: TextEdit.Wrap
                    font.family: root.family
                    font.pixelSize: 14
                    readOnly: true
                    selectByMouse: true
                }
            }
            Row {
                visible: root.portalTimeout
                anchors.right: parent.right
                spacing: 6
                Action {
                    objectName: "restartPortal"
                    visible: root.session.canRestartPortal && !root.confirmRestart
                    text: qsTr("Restart sharing…")
                    onClicked: root.confirmRestart = true
                }
                Action {
                    objectName: "retry"
                    visible: !root.confirmRestart
                    enabled: !!input.text.trim()
                    primary: true
                    text: qsTr("Try again")
                    onClicked: root.submit()
                }
                Action {
                    visible: root.confirmRestart
                    text: qsTr("Cancel")
                    onClicked: root.confirmRestart = false
                }
                Action {
                    objectName: "confirmRestart"
                    visible: root.confirmRestart && root.session.canRestartPortal
                    primary: true
                    tint: root.danger
                    text: qsTr("Restart")
                    onClicked: root.session.restartPortal()
                }
            }
        }
    }

    Surface {
        height: 50
        y: root.height - height
        border.color: input.activeFocus && root.active ? Qt.alpha(root.accent, 0.85) : root.line
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 8
            spacing: 4

            MouseArea {
                id: handle
                objectName: "handle"
                Layout.preferredWidth: root.mini ? 48 : 44
                Layout.preferredHeight: 40
                hoverEnabled: true
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                property point start
                property bool moving: false
                Accessible.name: qsTr("Drag to move. Click to collapse or expand.")
                onPressed: mouse => { start = Qt.point(mouse.x, mouse.y); moving = false }
                onPositionChanged: mouse => {
                    if (!pressed) return
                    let dx = Math.round(mouse.x - start.x)
                    let dy = Math.round(mouse.y - start.y)
                    if (!moving && Math.abs(dx) + Math.abs(dy) < 5) return
                    moving = true
                    root.desktop.moveBy(dx, dy)
                }
                onReleased: moving ? root.desktop.rememberPosition() : root.collapse()
                Glyph {
                    anchors.verticalCenter: parent.verticalCenter
                    name: "grip"
                    ink: handle.containsMouse ? root.fg : Qt.alpha(root.fg, 0.52)
                    width: 14; height: 14
                }
                Image {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right
                    width: 26; height: 26
                    sourceSize: Qt.size(52, 52)
                    source: "qrc:/freefall.svg"
                }
            }
            Controls.TextField {
                id: input
                objectName: "prompt"
                visible: !root.mini && !root.working
                Layout.fillWidth: true
                Layout.minimumWidth: 40
                Layout.leftMargin: 4
                Layout.preferredHeight: 36
                background: null
                focus: true
                readOnly: root.pending
                color: root.fg
                font.family: root.family
                font.pixelSize: 14
                placeholderText: qsTr("Ask Freefall…")
                placeholderTextColor: root.muted
                selectionColor: root.accent
                selectedTextColor: root.bg
                maximumLength: 2048
                selectByMouse: true
                onAccepted: root.submit()
                onPressed: root.menu = false
            }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                visible: root.working
                text: root.restarting ? qsTr("Restarting screen sharing…")
                    : root.session.waitingForScreen ? qsTr("Waiting for screen access…")
                    : root.session.isDemo ? qsTr("Running offline demo…")
                    : root.session.phase === Session.Preparing ? qsTr("Checking connection…") : qsTr("Waiting for Freefall…")
                elide: Text.ElideRight
            }
            Action {
                id: modeButton
                objectName: "mode"
                visible: !root.mini && !root.working
                enabled: !root.pending
                text: root.mode === "guide" ? qsTr("Guide") : qsTr("Dry run")
                ink: root.menu ? root.accent : root.muted
                chevron: true
                onClicked: root.menu = !root.menu
            }
            Action {
                objectName: "submit"
                visible: !root.mini
                glyph: root.working ? "stop" : "up"
                primary: true
                enabled: root.working || (!root.pending && !!input.text.trim())
                tint: root.working ? root.danger : root.accent
                Accessible.name: root.working ? qsTr("Stop") : qsTr("Send")
                onClicked: root.working ? root.dismiss() : root.submit()
            }
        }
    }
}
