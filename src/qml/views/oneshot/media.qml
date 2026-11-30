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

// The Oneshot media panel, laid out like the left column of docs/design/mockups/main.html:
// Media · References · Generated, one row per file, footer with totals.
// Click previews in the player; drag onto the timeline; ＋ adds it through the gateway.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: root

    readonly property var t: oneshotTheme
    property int tab: 0
    readonly property var rows: tab === 0 ? mediaPanel.media : tab === 1 ? mediaPanel.references : mediaPanel.generated
    readonly property var empty: [
        qsTr('Files you put on the timeline or import show up here.'),
        qsTr('Put reference images, style frames or voice samples in the project\'s references folder.'),
        qsTr('Images, video, music and voice the agent generates land here.')
    ]

    color: t.panel

    // Gradient thumbnails by type, as in the mockup (real thumbnails later).
    function swatch(kind) {
        switch (kind) {
        case 'audio':
            return ['#3b5e58', '#18272a'];
        case 'image':
            return ['#6b5a3a', '#2e2618'];
        case 'pending':
            return ['#232833', '#232833'];
        default:
            return ['#3a4d6b', '#1d2636'];
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 10
            Layout.bottomMargin: 4
            spacing: 4

            Repeater {
                model: [qsTr('Media'), qsTr('References'), qsTr('Generated')]
                delegate: Button {
                    id: tabButton

                    required property string modelData
                    required property int index

                    text: modelData
                    padding: 6
                    leftPadding: 10
                    rightPadding: 10
                    hoverEnabled: true
                    background: Rectangle {
                        radius: 6
                        color: root.tab === tabButton.index ? root.t.raised : tabButton.hovered ? Qt.rgba(1, 1, 1, 0.04) : 'transparent'
                    }
                    contentItem: Text {
                        text: tabButton.text
                        color: root.tab === tabButton.index ? root.t.text : root.t.muted
                        font.family: root.t.font
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }
                    onClicked: root.tab = index
                }
            }

            Item {
                Layout.fillWidth: true
            }

            ToolButton {
                text: '＋'
                visible: root.tab === 0
                font.pixelSize: 14
                ToolTip.visible: hovered
                ToolTip.text: qsTr('Import media')
                contentItem: Text {
                    text: parent.text
                    color: root.t.muted
                    font: parent.font
                    horizontalAlignment: Text.AlignHCenter
                }
                background: Item {}
                onClicked: mediaPanel.importFiles()
            }
        }

        ListView {
            id: list

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            clip: true
            spacing: 6
            model: root.rows
            flickableDirection: Flickable.VerticalFlick
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            Text {
                visible: list.count === 0
                width: list.width
                topPadding: 8
                text: root.empty[root.tab]
                color: root.t.muted
                font.family: root.t.font
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            delegate: Rectangle {
                id: row

                required property var modelData
                readonly property bool pending: !!modelData.pending

                width: list.width
                height: 44
                radius: 6
                color: pending ? '#171b23' : modelData.ai ? Qt.rgba(root.t.accent.r, root.t.accent.g, root.t.accent.b, 0.08) : mouse.containsMouse ? Qt.rgba(1, 1, 1, 0.04) : 'transparent'
                border.width: pending || modelData.ai ? 1 : 0
                border.color: pending ? '#2f3644' : Qt.rgba(root.t.accent.r, root.t.accent.g, root.t.accent.b, 0.35)

                // Shimmer for jobs in flight.
                Rectangle {
                    visible: row.pending
                    width: 120
                    height: parent.height
                    radius: 6
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: 'transparent' }
                        GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, 0.08) }
                        GradientStop { position: 1; color: 'transparent' }
                    }
                    NumberAnimation on x {
                        running: row.pending
                        from: -120
                        to: list.width
                        duration: 1800
                        loops: Animation.Infinite
                    }
                }

                MouseArea {
                    id: mouse

                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: !row.pending
                    cursorShape: Qt.PointingHandCursor
                    drag.target: dragProxy
                    onClicked: mediaPanel.preview(row.modelData.path)
                    onDoubleClicked: mediaPanel.addToTimeline(row.modelData.path)
                }

                // Drag a file onto Shotcut's timeline (it accepts file URLs).
                Item {
                    id: dragProxy

                    Drag.active: mouse.drag.active
                    Drag.dragType: Drag.Automatic
                    Drag.supportedActions: Qt.CopyAction
                    Drag.mimeData: ({'text/uri-list': row.modelData.url || ''})
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 10

                    Rectangle {
                        Layout.preferredWidth: 56
                        Layout.preferredHeight: 32
                        radius: 4
                        clip: true
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0; color: root.swatch(row.modelData.kind)[0] }
                            GradientStop { position: 1; color: root.swatch(row.modelData.kind)[1] }
                        }

                        Image {
                            id: thumb

                            anchors.fill: parent
                            source: row.modelData.thumb || ''
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            visible: status === Image.Ready
                        }

                        Text {
                            visible: !thumb.visible
                            anchors.centerIn: parent
                            text: row.modelData.kind === 'audio' ? '♪' : row.modelData.kind === 'image' ? '▣' : row.pending ? '…' : '▶'
                            color: Qt.rgba(1, 1, 1, 0.55)
                            font.pixelSize: 11
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        RowLayout {
                            spacing: 6
                            Layout.fillWidth: true

                            Text {
                                Layout.fillWidth: true
                                text: row.modelData.name
                                elide: Text.ElideMiddle
                                color: root.t.text
                                font.family: root.t.font
                                font.pixelSize: 13
                            }

                            Rectangle {
                                visible: !!row.modelData.ai
                                implicitWidth: aiText.implicitWidth + 8
                                implicitHeight: aiText.implicitHeight + 4
                                radius: 3
                                color: root.t.accent

                                Text {
                                    id: aiText

                                    anchors.centerIn: parent
                                    text: 'AI'
                                    color: root.t.accentInk
                                    font.family: root.t.mono
                                    font.pixelSize: 9
                                    font.weight: Font.Bold
                                }
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: row.modelData.detail
                            elide: Text.ElideRight
                            color: row.modelData.ai ? root.t.accentText : root.t.muted
                            font.family: root.t.mono
                            font.pixelSize: 11
                        }
                    }

                    ToolButton {
                        visible: mouse.containsMouse && !row.pending
                        text: '＋'
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr('Add to the end of the timeline')
                        contentItem: Text {
                            text: parent.text
                            color: root.t.text
                            horizontalAlignment: Text.AlignHCenter
                        }
                        background: Rectangle {
                            radius: 5
                            color: root.t.raised
                        }
                        onClicked: mediaPanel.addToTimeline(row.modelData.path)
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: root.t.line
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 12

            Text {
                text: mediaPanel.footer
                color: root.t.muted
                font.family: root.t.mono
                font.pixelSize: 11
            }

            Item {
                Layout.fillWidth: true
            }

            Text {
                text: qsTr('local')
                color: root.t.good
                font.family: root.t.mono
                font.pixelSize: 11
            }
        }
    }
}
