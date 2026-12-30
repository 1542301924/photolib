import QtQuick
import QtQuick.Controls

GridView {
    id: grid
    property var win
    model: library.yearModel
    clip: true
    cacheBuffer: 800

    property int columns: Math.max(2, Math.min(4, Math.floor((width - 56) / 380)))
    property real sidePad: 26
    property real cardGap: 22
    property real cellW: (width - sidePad * 2 - cardGap * (columns - 1)) / columns
    property real cardH: cellW * 0.72

    cellWidth: cellW + cardGap
    cellHeight: cardH + 52
    leftMargin: sidePad
    rightMargin: sidePad
    topMargin: 22
    bottomMargin: 40

    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

    delegate: Item {
        required property int year
        required property int count
        required property var coverIds
        required property int index

        width: grid.cellW
        height: grid.cardH + 46

        Rectangle {
            id: card
            width: parent.width
            height: grid.cardH
            radius: 12
            color: Theme.cardBg
            clip: true
            border.color: ma.containsMouse ? Theme.accent : Theme.cardBorder
            border.width: ma.containsMouse ? 2 : 1

            Item {
                anchors.fill: parent
                anchors.margins: 2
                clip: true

                // 4-cover mosaic when >= 4 covers, otherwise 1 big cover
                Image {
                    visible: coverIds.length < 4
                    anchors.fill: parent
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    source: coverIds.length > 0 ? ("image://photo/" + coverIds[0] + "?s=720") : ""
                }
                Grid {
                    id: mosGrid
                    visible: coverIds.length >= 4
                    anchors.fill: parent
                    columns: 2
                    spacing: 2
                    Repeater {
                        model: coverIds.length >= 4 ? coverIds.slice(0, 4) : []
                        Item {
                            required property var modelData
                            width: (mosGrid.width - 2) / 2
                            height: (mosGrid.height - 2) / 2
                            clip: true
                            Image {
                                anchors.fill: parent
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                source: "image://photo/" + modelData + "?s=360"
                            }
                        }
                    }
                }
            }

            Rectangle {
                anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                height: 92
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#00000000" }
                    GradientStop { position: 1.0; color: "#70000000" }
                }
            }

            Text {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.leftMargin: 18
                anchors.bottomMargin: 14
                text: year + "年"
                color: "white"
                font.pixelSize: Theme.fs(28)
                font.bold: true
                font.family: Theme.fontFamily
                style: Text.Outline
                styleColor: "#33000000"
            }

            MouseArea {
                id: ma
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: library.openYear(year)
            }
        }

        Text {
            anchors.top: card.bottom
            anchors.topMargin: 9
            anchors.left: card.left
            anchors.leftMargin: 2
            text: count + " 张照片"
            color: Theme.textPrimary
            font.pixelSize: Theme.fs(14)
            font.bold: true
            font.family: Theme.fontFamily
        }
    }
}
