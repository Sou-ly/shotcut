/*
 * Copyright (c) 2026 Meltytech, LLC
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

// The Oneshot agent panel, laid out like docs/design/mockups/main.html (oneshot-cloud):
// header · conversation · Plan · Activity · review bar · composer with @mentions · footer.
// Data and actions come from the C++ AgentDock as the `agent` context property; colours and
// fonts from `oneshotTheme` (src/oneshot/ui/theme.h).
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: root

    readonly property var t: oneshotTheme
    readonly property int lastUser: {
        const m = agent.messages;
        for (let i = m.length - 1; i >= 0; --i)
            if (m[i].kind === 'user')
                return i;
        return -1;
    }

    // External agent setup stays open until the agent starts working, then folds to one line.
    property bool setupOpen: false
    readonly property bool externalActive: agent.activity.length > 0 || agent.plan.length > 0

    color: t.panel

    component Mono: Text {
        color: root.t.muted
        font.family: root.t.mono
        font.pixelSize: 11
    }

    component SectionLabel: Mono {
        font.letterSpacing: 0.7
        font.capitalization: Font.AllUppercase
    }

    component Pill: Button {
        id: pill

        property color fill: root.t.raised
        property color ink: root.t.text
        property color edge: 'transparent'

        font.family: root.t.font
        font.pixelSize: 12
        font.weight: Font.DemiBold
        padding: 8
        leftPadding: 12
        rightPadding: 12
        hoverEnabled: true
        background: Rectangle {
            radius: 7
            color: pill.down ? Qt.darker(pill.fill, 1.2) : pill.hovered ? Qt.lighter(pill.fill, 1.12) : pill.fill
            border.color: pill.edge
            border.width: pill.edge === 'transparent' ? 0 : 1
        }
        contentItem: Text {
            text: pill.text
            color: pill.ink
            font: pill.font
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    // A copyable snippet (setup commands).
    component CodeBox: Rectangle {
        id: codeBox

        property string code

        Layout.fillWidth: true
        implicitHeight: codeText.implicitHeight + 16
        radius: 6
        color: root.t.bg
        border.color: root.t.line

        Text {
            id: codeText

            x: 8
            y: 8
            width: codeBox.width - 60
            text: codeBox.code
            color: root.t.text
            font.family: root.t.mono
            font.pixelSize: 11
            wrapMode: Text.WrapAnywhere
        }

        Text {
            id: copyLabel

            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 8
            text: qsTr('Copy')
            color: copyMouse.containsMouse ? root.t.text : root.t.muted
            font.family: root.t.font
            font.pixelSize: 11

            MouseArea {
                id: copyMouse

                anchors.fill: parent
                anchors.margins: -4
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    agent.copyText(codeBox.code);
                    copyLabel.text = qsTr('Copied');
                    copyReset.restart();
                }
            }

            Timer {
                id: copyReset

                interval: 1500
                onTriggered: copyLabel.text = qsTr('Copy')
            }
        }
    }

    // One message in the conversation.
    component Message: Item {
        id: msg

        required property var modelData
        readonly property bool isUser: modelData.kind === 'user'

        width: parent ? parent.width : 0
        implicitHeight: isUser ? bubble.height : body.implicitHeight

        Rectangle {
            id: bubble

            visible: msg.isUser
            anchors.right: parent.right
            width: Math.min(msg.width * 0.88, userText.implicitWidth + 24)
            height: userText.implicitHeight + 20
            radius: 10
            color: root.t.raised

            Text {
                id: userText

                x: 12
                y: 10
                width: Math.min(msg.width * 0.88 - 24, implicitWidth)
                text: msg.modelData.text
                textFormat: Text.RichText
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                color: root.t.text
                font.family: root.t.font
                font.pixelSize: 13
                lineHeight: 1.35
            }
        }

        Text {
            id: body

            visible: !msg.isUser
            width: msg.width
            text: msg.modelData.text
            textFormat: msg.modelData.kind === 'assistant' ? Text.MarkdownText : Text.PlainText
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            lineHeight: 1.35
            color: msg.modelData.kind === 'error' ? root.t.bad : msg.modelData.kind === 'info' ? root.t.muted : root.t.text
            font.family: root.t.font
            font.pixelSize: msg.modelData.kind === 'info' ? 12 : 13
            onLinkActivated: link => Qt.openUrlExternally(link)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ------------------------------------------------------------------ header
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            color: root.t.panel

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 8
                spacing: 8

                Text {
                    text: agent.backend === 'external' ? qsTr('External agent') : (agent.title || qsTr('New chat'))
                    color: root.t.text
                    font.family: root.t.font
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Text {
                    visible: agent.turn > 0
                    text: '· ' + qsTr('turn %1').arg(agent.turn)
                    color: root.t.muted
                    font.family: root.t.font
                    font.pixelSize: 12
                }

                Rectangle {
                    visible: agent.model !== ''
                    implicitWidth: modelText.implicitWidth + 12
                    implicitHeight: 20
                    radius: 5
                    color: 'transparent'
                    border.color: root.t.line2

                    Mono {
                        id: modelText

                        anchors.centerIn: parent
                        text: agent.model
                    }
                }

                ToolButton {
                    id: menuButton

                    text: '⋯'
                    font.pixelSize: 16
                    onClicked: menu.open()
                    background: Rectangle {
                        radius: 6
                        color: menuButton.hovered ? root.t.raised : 'transparent'
                    }
                    contentItem: Text {
                        text: menuButton.text
                        font: menuButton.font
                        color: root.t.muted
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    Menu {
                        id: menu

                        y: menuButton.height

                        MenuItem {
                            text: qsTr('New chat')
                            enabled: !agent.busy
                            onTriggered: agent.newChat()
                        }

                        MenuSeparator {}

                        MenuItem {
                            text: (agent.backend === 'cloud' ? '✓  ' : '     ') + qsTr('Agent: Oneshot Cloud')
                            enabled: !agent.busy
                            onTriggered: agent.setBackend('cloud')
                        }

                        MenuItem {
                            text: (agent.backend === 'local' ? '✓  ' : '     ') + qsTr('Agent: local model…')
                            enabled: !agent.busy
                            onTriggered: localPopup.open()
                        }

                        MenuItem {
                            text: (agent.backend === 'external' ? '✓  ' : '     ') + qsTr('Agent: Claude Code or other MCP agent')
                            enabled: !agent.busy
                            onTriggered: agent.setBackend('external')
                        }

                        MenuSeparator {}

                        MenuItem {
                            text: qsTr('Oneshot server…')
                            onTriggered: serverPopup.open()
                        }

                        MenuItem {
                            text: agent.signedIn ? qsTr('Sign out (%1)').arg(agent.account) : qsTr('Sign in')
                            onTriggered: agent.signedIn ? agent.signOut() : agent.signIn()
                        }
                    }
                }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: root.t.line
            }
        }

        // ------------------------------------------------------------------ sign-in card
        ColumnLayout {
            visible: agent.backend === 'cloud' && !agent.signedIn
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 24
            spacing: 12

            Item {
                Layout.fillHeight: true
            }

            Text {
                text: qsTr('Sign in to Oneshot')
                color: root.t.text
                font.family: root.t.font
                font.pixelSize: 17
                font.weight: Font.Bold
                Layout.alignment: Qt.AlignHCenter
            }

            Text {
                text: agent.signInCode
                      ? qsTr('Approve code %1 in the browser page that just opened.').arg(agent.signInCode)
                      : qsTr('The agent edits your timeline and generates media through Oneshot Cloud.')
                color: agent.signInCode ? root.t.accentText : root.t.muted
                font.family: root.t.font
                font.pixelSize: 13
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                horizontalAlignment: Text.AlignHCenter
                Layout.fillWidth: true
            }

            Pill {
                text: agent.signInCode ? qsTr('Waiting for approval…') : qsTr('Sign in')
                enabled: !agent.signInCode
                fill: root.t.accent
                ink: root.t.accentInk
                Layout.alignment: Qt.AlignHCenter
                onClicked: agent.signIn()
            }

            Mono {
                text: agent.server
                Layout.alignment: Qt.AlignHCenter
            }

            Item {
                Layout.fillHeight: true
            }
        }

        // ------------------------------------------------------------------ conversation
        Flickable {
            id: flick

            visible: agent.canChat || agent.backend === 'external'
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            flickableDirection: Flickable.VerticalFlick
            contentHeight: convo.implicitHeight + 28
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            onContentHeightChanged: if (contentHeight > height) contentY = contentHeight - height
            onHeightChanged: if (contentHeight > height) contentY = contentHeight - height

            ColumnLayout {
                id: convo

                x: 14
                y: 14
                width: flick.width - 28
                spacing: 14

                // External agent: how to connect, then its plan and activity show below.
                ColumnLayout {
                    visible: agent.backend === 'external'
                    Layout.fillWidth: true
                    spacing: 8

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            Layout.fillWidth: true
                            text: root.externalActive ? qsTr('● External agent connected') : qsTr('An external agent drives the editor')
                            color: root.externalActive ? root.t.good : root.t.text
                            font.family: root.t.font
                            font.pixelSize: root.externalActive ? 12 : 14
                            font.weight: root.externalActive ? Font.Medium : Font.DemiBold
                        }

                        Text {
                            visible: root.externalActive
                            text: root.setupOpen ? qsTr('Hide setup') : qsTr('Setup')
                            color: setupMouse.containsMouse ? root.t.text : root.t.muted
                            font.family: root.t.font
                            font.pixelSize: 11

                            MouseArea {
                                id: setupMouse

                                anchors.fill: parent
                                anchors.margins: -4
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.setupOpen = !root.setupOpen
                            }
                        }
                    }

                    Text {
                        visible: !root.externalActive || root.setupOpen
                        Layout.fillWidth: true
                        text: qsTr('Claude Code, Cursor or any MCP client edits the timeline through the same tools, and you see its plan and every change here. Your Oneshot plan is only used when it generates media.')
                        color: root.t.muted
                        font.family: root.t.font
                        font.pixelSize: 12
                        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                    }

                    SectionLabel {
                        visible: !root.externalActive || root.setupOpen
                        text: qsTr('Claude Code')
                        Layout.topMargin: 4
                    }

                    CodeBox {
                        visible: !root.externalActive || root.setupOpen
                        code: agent.claudeCommand
                    }

                    SectionLabel {
                        visible: !root.externalActive || root.setupOpen
                        text: qsTr('Cursor and other MCP clients')
                    }

                    CodeBox {
                        visible: !root.externalActive || root.setupOpen
                        code: agent.mcpJson
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !agent.signedIn
                        text: qsTr('Sign in to Oneshot (⋯ menu) so the agent can generate media.')
                        color: root.t.accentText
                        font.family: root.t.font
                        font.pixelSize: 12
                        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                    }
                }

                Text {
                    visible: agent.messages.length === 0 && agent.backend !== 'external'
                    Layout.fillWidth: true
                    text: agent.backend === 'local'
                          ? qsTr('Using your local model at %1. Media generation still goes through Oneshot Cloud.').arg(agent.localUrl)
                          : qsTr('Describe an edit, ask about the project, or have it generate media. Selected clips are included automatically.')
                    color: root.t.muted
                    font.family: root.t.font
                    font.pixelSize: 13
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                }

                Repeater {
                    model: agent.messages.slice(0, root.lastUser + 1)
                    delegate: Message {
                        Layout.fillWidth: true
                    }
                }

                // Plan for the current turn
                ColumnLayout {
                    visible: agent.plan.length > 0
                    Layout.fillWidth: true
                    spacing: 8

                    SectionLabel {
                        text: qsTr('Plan')
                    }

                    Repeater {
                        model: agent.plan
                        delegate: RowLayout {
                            required property var modelData
                            readonly property string st: modelData.status

                            spacing: 8
                            Layout.fillWidth: true

                            Text {
                                text: st === 'done' ? '✓' : st === 'active' ? '●' : '○'
                                color: st === 'done' ? root.t.good : st === 'active' ? root.t.accent : root.t.muted
                                font.pixelSize: 13

                                SequentialAnimation on opacity {
                                    running: st === 'active'
                                    loops: Animation.Infinite
                                    onStopped: parent.opacity = 1

                                    NumberAnimation { to: 0.35; duration: 600 }
                                    NumberAnimation { to: 1; duration: 600 }
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: modelData.text
                                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                                color: st === 'active' ? root.t.accentText : st === 'done' ? root.t.text : root.t.muted
                                font.family: root.t.font
                                font.pixelSize: 13
                            }
                        }
                    }
                }

                // Activity: every gateway call, live
                ColumnLayout {
                    visible: agent.activity.length > 0
                    Layout.fillWidth: true
                    spacing: 2

                    Rectangle {
                        Layout.fillWidth: true
                        height: 1
                        color: root.t.line
                    }

                    SectionLabel {
                        text: qsTr('Activity')
                        Layout.topMargin: 10
                        Layout.bottomMargin: 6
                    }

                    Repeater {
                        model: agent.activity
                        delegate: Rectangle {
                            id: row

                            required property var modelData
                            readonly property string st: modelData.status
                            readonly property color tone: st === 'done' ? root.t.good : st === 'failed' ? root.t.bad : root.t.accent

                            Layout.fillWidth: true
                            implicitHeight: rowLayout.implicitHeight + 10
                            radius: 5
                            color: st === 'working' ? Qt.rgba(root.t.accent.r, root.t.accent.g, root.t.accent.b, 0.08) : 'transparent'

                            RowLayout {
                                id: rowLayout

                                anchors.fill: parent
                                anchors.leftMargin: 6
                                anchors.rightMargin: 6
                                spacing: 8

                                Text {
                                    text: '●'
                                    color: row.tone
                                    font.pixelSize: 11

                                    SequentialAnimation on opacity {
                                        running: row.st === 'working'
                                        loops: Animation.Infinite
                                        onStopped: parent.opacity = 1

                                        NumberAnimation { to: 0.35; duration: 600 }
                                        NumberAnimation { to: 1; duration: 600 }
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: '<b>' + row.modelData.where + '</b>&nbsp; ' + String(row.modelData.label).replace(/&/g, '&amp;').replace(/</g, '&lt;')
                                    textFormat: Text.StyledText
                                    elide: Text.ElideRight
                                    color: root.t.text
                                    font.family: root.t.font
                                    font.pixelSize: 12
                                    ToolTip.visible: hover.hovered && truncated
                                    ToolTip.text: row.modelData.label

                                    HoverHandler {
                                        id: hover
                                    }
                                }

                                Mono {
                                    text: row.modelData.detail
                                    color: row.tone
                                    elide: Text.ElideRight
                                    Layout.maximumWidth: root.width * 0.35
                                }
                            }
                        }
                    }
                }

                Repeater {
                    model: agent.messages.slice(root.lastUser + 1)
                    delegate: Message {
                        Layout.fillWidth: true
                    }
                }

                Text {
                    visible: agent.streaming !== ''
                    Layout.fillWidth: true
                    text: agent.streaming
                    textFormat: Text.MarkdownText
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                    color: root.t.text
                    font.family: root.t.font
                    font.pixelSize: 13
                }
            }
        }

        // ------------------------------------------------------------------ review bar
        Rectangle {
            visible: agent.pending
            Layout.fillWidth: true
            Layout.preferredHeight: 34
            color: Qt.rgba(root.t.accent.r, root.t.accent.g, root.t.accent.b, 0.07)
            border.color: Qt.rgba(root.t.accent.r, root.t.accent.g, root.t.accent.b, 0.35)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 10
                spacing: 8

                Text {
                    Layout.fillWidth: true
                    text: qsTr('Changes are live · review them')
                    color: root.t.accentText
                    font.family: root.t.font
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }

                Pill {
                    text: qsTr('Reject')
                    fill: 'transparent'
                    ink: root.t.muted
                    font.pixelSize: 11
                    padding: 3
                    leftPadding: 8
                    rightPadding: 8
                    onClicked: agent.reject()
                }

                Pill {
                    text: qsTr('Accept')
                    fill: root.t.raised
                    ink: root.t.accentText
                    font.pixelSize: 11
                    padding: 3
                    leftPadding: 8
                    rightPadding: 8
                    onClicked: agent.accept()
                }
            }
        }

        // ------------------------------------------------------------------ composer
        // Cursor-style: one big prompt box; a quiet row inside it with context chips,
        // status and a small round send button.
        Item {
            visible: agent.canChat
            Layout.fillWidth: true
            Layout.preferredHeight: box.height + 20

            Rectangle {
                width: parent.width
                height: 1
                color: root.t.line
            }

            Rectangle {
                id: box

                x: 10
                y: 10
                width: parent.width - 20
                height: boxColumn.implicitHeight + 16
                radius: 10
                color: root.t.bg
                border.color: input.activeFocus ? root.t.line2 : root.t.line

                ColumnLayout {
                    id: boxColumn

                    x: 8
                    y: 8
                    width: box.width - 16
                    spacing: 4

                    Flow {
                        visible: agent.mentions.length > 0
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        spacing: 4

                        Repeater {
                            model: agent.mentions
                            delegate: Rectangle {
                                required property string modelData

                                implicitWidth: Math.min(chip.implicitWidth + 10, box.width - 24)
                                implicitHeight: chip.implicitHeight + 4
                                radius: 4
                                color: root.t.chipBg

                                Text {
                                    id: chip

                                    anchors.centerIn: parent
                                    width: Math.min(implicitWidth, box.width - 34)
                                    text: parent.modelData
                                    elide: Text.ElideMiddle
                                    color: root.t.chipText
                                    font.family: root.t.font
                                    font.pixelSize: 11
                                }
                            }
                        }
                    }

                    ScrollView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(Math.max(input.implicitHeight, 40), 220)
                        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                        contentWidth: availableWidth

                        TextArea {
                            id: input

                            placeholderText: qsTr('Plan, edit, or generate anything. @ to mention clips')
                            placeholderTextColor: root.t.faint
                            color: root.t.text
                            font.family: root.t.font
                            font.pixelSize: 13
                            wrapMode: TextEdit.WrapAtWordBoundaryOrAnywhere
                            leftPadding: 4
                            rightPadding: 4
                            topPadding: 4
                            bottomPadding: 4
                            background: null
                            Keys.onReturnPressed: event => {
                                if (event.modifiers & Qt.ShiftModifier) {
                                    event.accepted = false;
                                    return;
                                }
                                send();
                            }
                            Keys.onEnterPressed: send()

                            function send() {
                                if (agent.busy || text.trim() === '')
                                    return;
                                agent.send(text);
                                text = '';
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 4
                        spacing: 6

                        Mono {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            color: root.t.faint
                            text: agent.busy ? qsTr('working…') : agent.changes > 0 ? qsTr('%1 changes · 1 undo step').arg(agent.changes) : qsTr('↵ send · ⇧↵ new line')
                        }

                        // Send / stop: small and quiet, like Cursor's.
                        Rectangle {
                            id: sendButton

                            readonly property bool ready: agent.busy || input.text.trim() !== ''

                            Layout.preferredWidth: 26
                            Layout.preferredHeight: 26
                            radius: 13
                            color: !ready ? root.t.raised : sendMouse.containsMouse ? '#ffffff' : root.t.text

                            Text {
                                anchors.centerIn: parent
                                text: agent.busy ? '■' : '↑'
                                color: sendButton.ready ? root.t.bg : root.t.faint
                                font.pixelSize: agent.busy ? 10 : 14
                                font.weight: Font.Bold
                            }

                            MouseArea {
                                id: sendMouse

                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: sendButton.ready ? Qt.PointingHandCursor : Qt.ArrowCursor
                                onClicked: agent.busy ? agent.stop() : input.send()
                            }

                            ToolTip.visible: sendMouse.containsMouse
                            ToolTip.text: agent.busy ? qsTr('Stop') : qsTr('Send (↵)')
                        }
                    }
                }
            }
        }
    }

    // ---------------------------------------------------------------------- local model popup
    Popup {
        id: localPopup

        anchors.centerIn: parent
        width: Math.min(root.width - 32, 380)
        modal: true
        padding: 16
        background: Rectangle {
            radius: 10
            color: root.t.raised
            border.color: root.t.line2
        }
        onOpened: {
            localUrlField.text = agent.localUrl;
            localModelField.text = agent.localModel;
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 8

            Text {
                text: qsTr('Local model')
                color: root.t.text
                font.family: root.t.font
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }

            Text {
                Layout.fillWidth: true
                text: qsTr('Any OpenAI-compatible server: Ollama, LM Studio, llama.cpp. The model should support tool calls (e.g. qwen3, llama3.1).')
                color: root.t.muted
                font.family: root.t.font
                font.pixelSize: 12
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            }

            Mono { text: qsTr('Server URL') }
            TextField {
                id: localUrlField

                Layout.fillWidth: true
                color: root.t.text
                font.family: root.t.mono
                font.pixelSize: 12
                background: Rectangle { radius: 6; color: root.t.bg; border.color: root.t.line2 }
            }

            Mono { text: qsTr('Model') }
            TextField {
                id: localModelField

                Layout.fillWidth: true
                color: root.t.text
                font.family: root.t.mono
                font.pixelSize: 12
                background: Rectangle { radius: 6; color: root.t.bg; border.color: root.t.line2 }
            }

            Mono { text: qsTr('API key (optional)') }
            TextField {
                id: localKeyField

                Layout.fillWidth: true
                echoMode: TextInput.Password
                color: root.t.text
                font.family: root.t.mono
                font.pixelSize: 12
                background: Rectangle { radius: 6; color: root.t.bg; border.color: root.t.line2 }
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                Layout.topMargin: 4

                Pill {
                    text: qsTr('Cancel')
                    fill: 'transparent'
                    ink: root.t.muted
                    onClicked: localPopup.close()
                }

                Pill {
                    text: qsTr('Use this model')
                    fill: root.t.raised
                    ink: root.t.text
                    onClicked: {
                        agent.setLocal(localUrlField.text, localModelField.text, localKeyField.text);
                        localPopup.close();
                    }
                }
            }
        }
    }

    // ---------------------------------------------------------------------- server popup
    Popup {
        id: serverPopup

        anchors.centerIn: parent
        width: Math.min(root.width - 32, 360)
        modal: true
        padding: 16
        background: Rectangle {
            radius: 10
            color: root.t.raised
            border.color: root.t.line2
        }
        onOpened: serverField.text = agent.server

        ColumnLayout {
            anchors.fill: parent
            spacing: 10

            Text {
                text: qsTr('Oneshot server')
                color: root.t.text
                font.family: root.t.font
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }

            Mono {
                text: qsTr('Local development: http://localhost:8080/v1')
            }

            TextField {
                id: serverField

                Layout.fillWidth: true
                color: root.t.text
                font.family: root.t.mono
                font.pixelSize: 12
                background: Rectangle {
                    radius: 6
                    color: root.t.bg
                    border.color: root.t.line2
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight

                Pill {
                    text: qsTr('Cancel')
                    fill: 'transparent'
                    edge: root.t.line2
                    onClicked: serverPopup.close()
                }

                Pill {
                    text: qsTr('Save and sign out')
                    fill: root.t.accent
                    ink: root.t.accentInk
                    onClicked: {
                        agent.setServer(serverField.text);
                        serverPopup.close();
                    }
                }
            }
        }
    }
}
