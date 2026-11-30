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

// The ⌘K box (docs/design/mockups/review.html, "Inline instruction"): scope chip, prompt,
// then the reply with Accept (⌘↵) / Reject (Esc) while the change is live and pending.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: root

    readonly property var t: oneshotTheme
    readonly property string st: inlineEdit.state

    function focusPrompt() {
        prompt.text = '';
        prompt.forceActiveFocus();
    }

    color: t.raised
    border.color: st === 'working' ? t.accent : t.line2
    implicitHeight: column.implicitHeight + 20
    onImplicitHeightChanged: inlineEdit.fitHeight(implicitHeight)
    Component.onCompleted: inlineEdit.fitHeight(implicitHeight)

    Keys.onEscapePressed: st === 'review' ? inlineEdit.reject() : inlineEdit.dismiss()

    Shortcut {
        sequences: ['Ctrl+Return', 'Ctrl+Enter']
        enabled: root.st === 'review'
        onActivated: inlineEdit.accept()
    }

    Shortcut {
        sequence: 'Escape'
        onActivated: root.st === 'review' ? inlineEdit.reject() : inlineEdit.dismiss()
    }

    ColumnLayout {
        id: column

        x: 10
        y: 10
        width: root.width - 20
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: '⌘K'
                color: root.t.accentText
                font.family: root.t.mono
                font.pixelSize: 11
                font.weight: Font.DemiBold
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: scopeText.implicitHeight + 6
                radius: 4
                color: root.t.chipBg

                Text {
                    id: scopeText

                    x: 6
                    y: 3
                    width: parent.width - 12
                    text: inlineEdit.scopeLabel
                    elide: Text.ElideMiddle
                    color: root.t.chipText
                    font.family: root.t.font
                    font.pixelSize: 11
                }
            }
        }

        TextField {
            id: prompt

            visible: root.st === 'prompt'
            Layout.fillWidth: true
            placeholderText: qsTr('Change only this: "warmer and 1 s shorter", "fade out", "title: The end"')
            placeholderTextColor: root.t.faint
            color: root.t.text
            font.family: root.t.font
            font.pixelSize: 13
            leftPadding: 8
            background: Rectangle {
                radius: 6
                color: root.t.bg
                border.color: root.t.line
            }
            onAccepted: inlineEdit.submit(text)
        }

        Text {
            visible: root.st !== 'prompt' && (inlineEdit.reply !== '' || root.st === 'working')
            Layout.fillWidth: true
            text: inlineEdit.reply !== '' ? inlineEdit.reply : qsTr('Working on the selection…')
            textFormat: Text.MarkdownText
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            color: inlineEdit.replyIsError ? root.t.bad : root.st === 'working' ? root.t.muted : root.t.text
            font.family: root.t.font
            font.pixelSize: 12
        }

        // A generation in this edit waiting for approval.
        RowLayout {
            visible: inlineEdit.spendCard.id !== undefined
            Layout.fillWidth: true
            spacing: 6

            Text {
                Layout.fillWidth: true
                text: (inlineEdit.spendCard.summary || '') + ' · ' + (inlineEdit.spendCard.detail || '')
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                color: root.t.accentText
                font.family: root.t.font
                font.pixelSize: 11
            }

            Button {
                text: qsTr('Decline')
                onClicked: inlineEdit.answerSpend(inlineEdit.spendCard.id, false)
            }

            Button {
                text: qsTr('Generate')
                onClicked: inlineEdit.answerSpend(inlineEdit.spendCard.id, true)
            }
        }

        RowLayout {
            visible: root.st === 'review' || root.st === 'message'
            Layout.fillWidth: true
            spacing: 8

            Text {
                Layout.fillWidth: true
                text: root.st === 'review' ? qsTr('Live on the timeline') : ''
                color: root.t.muted
                font.family: root.t.mono
                font.pixelSize: 11
            }

            Text {
                text: root.st === 'review' ? qsTr('✕ Reject  Esc') : qsTr('Close  Esc')
                color: rejectMouse.containsMouse ? root.t.text : root.t.muted
                font.family: root.t.font
                font.pixelSize: 12

                MouseArea {
                    id: rejectMouse

                    anchors.fill: parent
                    anchors.margins: -4
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.st === 'review' ? inlineEdit.reject() : inlineEdit.dismiss()
                }
            }

            Rectangle {
                visible: root.st === 'review'
                implicitWidth: acceptText.implicitWidth + 16
                implicitHeight: acceptText.implicitHeight + 8
                radius: 6
                color: acceptMouse.containsMouse ? Qt.lighter(root.t.bg, 1.4) : root.t.bg

                Text {
                    id: acceptText

                    anchors.centerIn: parent
                    text: qsTr('✓ Accept  ⌘↵')
                    color: root.t.accentText
                    font.family: root.t.font
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: acceptMouse

                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: inlineEdit.accept()
                }
            }
        }
    }
}
