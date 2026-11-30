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

// The storyboard strip above the timeline: one card per shot. Click to select (⌘K then edits
// that shot); hover for Keyframe · Draft · Final. Status: planned → keyframed → drafted → final.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id: root

    readonly property var t: oneshotTheme

    function statusColor(s) {
        return s === 'final' ? t.good : s === 'drafted' ? t.accentText : s === 'keyframed' ? t.link : t.muted;
    }

    color: '#101318'

    ListView {
        id: strip

        anchors.fill: parent
        anchors.margins: 8
        orientation: ListView.Horizontal
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        spacing: 8
        clip: true
        model: storyboardStrip.cards
        ScrollBar.horizontal: ScrollBar {}

        delegate: Rectangle {
            id: card

            required property var modelData
            readonly property bool sel: modelData.selected
            readonly property string busy: modelData.busy || ''

            width: 168
            height: strip.height - 4
            radius: 8
            color: '#151920'
            border.width: sel ? 2 : 1
            border.color: sel ? root.t.accent : hover.hovered ? root.t.line2 : root.t.line

            HoverHandler {
                id: hover
            }

            TapHandler {
                onTapped: storyboardStrip.select(card.modelData.id)
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 6
                spacing: 4

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 24
                    radius: 5
                    color: root.t.raised
                    clip: true

                    Image {
                        anchors.fill: parent
                        source: card.modelData.thumb || ''
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        visible: status === Image.Ready
                    }

                    Text {
                        visible: !card.modelData.thumb
                        anchors.centerIn: parent
                        width: parent.width - 12
                        horizontalAlignment: Text.AlignHCenter
                        text: card.modelData.title
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        color: root.t.muted
                        font.family: root.t.font
                        font.pixelSize: 11
                    }

                    // Paid work in flight on this shot.
                    Rectangle {
                        visible: card.busy !== ''
                        anchors.fill: parent
                        color: Qt.rgba(0, 0, 0, 0.45)

                        Text {
                            anchors.centerIn: parent
                            text: card.busy + '…'
                            color: root.t.accentText
                            font.family: root.t.mono
                            font.pixelSize: 11

                            SequentialAnimation on opacity {
                                running: card.busy !== ''
                                loops: Animation.Infinite
                                NumberAnimation { to: 0.35; duration: 600 }
                                NumberAnimation { to: 1; duration: 600 }
                            }
                        }
                    }

                    // Quick actions on hover.
                    Row {
                        visible: hover.hovered && card.busy === ''
                        anchors.bottom: parent.bottom
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottomMargin: 4
                        spacing: 3

                        Repeater {
                            model: [['Keyframe', 'keyframe'], ['Draft', 'draft'], ['Final', 'final']]
                            delegate: Rectangle {
                                required property var modelData

                                width: label.implicitWidth + 10
                                height: label.implicitHeight + 6
                                radius: 4
                                color: actionMouse.containsMouse ? root.t.line2 : Qt.rgba(0.07, 0.08, 0.1, 0.9)

                                Text {
                                    id: label

                                    anchors.centerIn: parent
                                    text: parent.modelData[0]
                                    color: root.t.text
                                    font.family: root.t.font
                                    font.pixelSize: 10
                                }

                                MouseArea {
                                    id: actionMouse

                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: parent.modelData[1] === 'keyframe'
                                               ? storyboardStrip.keyframe(card.modelData.id)
                                               : storyboardStrip.generate(card.modelData.id, parent.modelData[1])
                                }
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    Text {
                        Layout.fillWidth: true
                        text: card.modelData.number + ' · ' + card.modelData.title
                        elide: Text.ElideRight
                        color: root.t.text
                        font.family: root.t.font
                        font.pixelSize: 11
                        font.weight: Font.Medium
                    }

                    Text {
                        text: Number(card.modelData.duration).toFixed(1).replace('.0', '') + 's'
                        color: root.t.muted
                        font.family: root.t.mono
                        font.pixelSize: 10
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    Text {
                        text: card.modelData.status
                        color: root.statusColor(card.modelData.status)
                        font.family: root.t.mono
                        font.pixelSize: 10
                    }

                    Text {
                        visible: card.modelData.hasReference
                        text: 'REF'
                        color: root.t.chipText
                        font.family: root.t.mono
                        font.pixelSize: 9
                    }

                    Item {
                        Layout.fillWidth: true
                    }

                    // Takes: click a dot to show that take.
                    Repeater {
                        model: card.modelData.takes
                        delegate: Rectangle {
                            required property int index

                            width: 7
                            height: 7
                            radius: 4
                            color: index === card.modelData.chosen ? root.t.accent : root.t.line2

                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -3
                                cursorShape: Qt.PointingHandCursor
                                onClicked: storyboardStrip.chooseTake(card.modelData.id, parent.index)
                            }
                        }
                    }
                }
            }
        }
    }
}
