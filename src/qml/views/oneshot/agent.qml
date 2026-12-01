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
                    text: agent.title || qsTr('New chat')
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
                            visible: agent.claudeCodeAvailable
                            height: visible ? implicitHeight : 0
                            text: (agent.backend === 'cloud' ? '✓  ' : '     ') + qsTr('Agent: Oneshot Cloud')
                            enabled: !agent.busy
                            onTriggered: agent.setBackend('cloud')
                        }

                        MenuItem {
                            // Development only: the developer's own Claude Code subscription.
                            visible: agent.claudeCodeAvailable
                            height: visible ? implicitHeight : 0
                            text: (agent.backend === 'claude-code' ? '✓  ' : '     ') + qsTr('Agent: Claude Code · your subscription (dev)')
                            enabled: !agent.busy
                            onTriggered: agent.setBackend('claude-code')
                        }

                        MenuSeparator {}

                        MenuItem {
                            // Developer builds only; release builds always use their own server.
                            visible: agent.devTools
                            height: visible ? implicitHeight : 0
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

            visible: agent.canChat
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

                Text {
                    visible: agent.messages.length === 0
                    Layout.fillWidth: true
                    text: agent.backend === 'claude-code'
                          ? qsTr('Development: your own Claude Code (claude.ai subscription) drives the editor through the Oneshot tools. Users get Oneshot Cloud.')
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

        // ------------------------------------------------------------------ spend approval
        // The hard rule: paid generation over the user's threshold waits for this.
        Rectangle {
            visible: agent.spendCard.id !== undefined
            Layout.fillWidth: true
            Layout.preferredHeight: spendColumn.implicitHeight + 20
            color: Qt.rgba(root.t.accent.r, root.t.accent.g, root.t.accent.b, 0.07)
            border.color: Qt.rgba(root.t.accent.r, root.t.accent.g, root.t.accent.b, 0.35)

            ColumnLayout {
                id: spendColumn

                x: 14
                y: 10
                width: parent.width - 24
                spacing: 4

                Text {
                    Layout.fillWidth: true
                    text: (agent.spendCard.actor || '') + ' · ' + (agent.spendCard.summary || '')
                    color: root.t.text
                    font.family: root.t.font
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Mono {
                        Layout.fillWidth: true
                        text: agent.spendCard.detail || ''
                        color: agent.spendCard.overage ? root.t.accentText : root.t.muted
                        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                    }

                    Pill {
                        text: qsTr('Decline')
                        fill: 'transparent'
                        ink: root.t.muted
                        font.pixelSize: 11
                        padding: 3
                        leftPadding: 8
                        rightPadding: 8
                        onClicked: agent.answerSpend(agent.spendCard.id, false)
                    }

                    Pill {
                        text: qsTr('Generate')
                        fill: root.t.raised
                        ink: root.t.accentText
                        font.pixelSize: 11
                        padding: 3
                        leftPadding: 8
                        rightPadding: 8
                        onClicked: agent.answerSpend(agent.spendCard.id, true)
                    }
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
