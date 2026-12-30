import QtQuick
import QtQuick.Controls

GridView {
    id: grid
    property var win
    model: library.monthModel
    clip: true
    cacheBuffer: 600

    property int columns: Math.max(2, Math.min(4, Math.floor((width - 56) / 300)))
    property real sidePad: 26
    property real cardGap: 20
    property real cellW: (width - sidePad * 2 - cardGap * (columns - 1)) / columns
    property real cardH: cellW * 0.75

    cellWidth: cellW + cardGap
    cellHeight: cardH + 52
    leftMargin: sidePad
    rightMargin: sidePad
    topMargin: 22
    bottomMargin: 40

    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

    delegate: Item {
        required property int year
        required property int month
        required property string monthTitle
        required property int count
        required property var coverIds
        required property int index

        width: grid.cellW
        height: grid.cardH + 48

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

                Image {
                    visible: coverIds.length < 2
                    anchors.fill: parent
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    source: coverIds.length > 0 ? ("image://photo/" + coverIds[0] + "?s=720") : ""
                }
                Row {
                    visible: coverIds.length >= 2
                    anchors.fill: parent
                    spacing: 2
                    Image {
                        width: coverIds.length >= 3 ? parent.width * 0.64 : parent.width
                        height: parent.height
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true
                        source: coverIds.length > 0 ? ("image://photo/" + coverIds[0] + "?s=640") : ""
                    }
                    Column {
                        visible: coverIds.length >= 3
                        width: parent.width - (parent.width * 0.64) - 2
                        height: parent.height
                        spacing: 2
                        Image {
                            width: parent.width
                            height: (parent.height - 2) / 2
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            source: coverIds.length > 1 ? ("image://photo/" + coverIds[1] + "?s=300") : ""
                        }
                        Image {
                            width: parent.width
                            height: (parent.height - 2) / 2
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            source: coverIds.length > 2 ? ("image://photo/" + coverIds[2] + "?s=300") : ""
                        }
                    }
                }
            }

            Rectangle {
                anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
                height: 70
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "#00000000" }
                    GradientStop { position: 1.0; color: "#55000000" }
                }
            }
            Text {
                anchors.left: parent.left; anchors.bottom: parent.bottom
                anchors.leftMargin: 14; anchors.bottomMargin: 10
                text: monthTitle
                color: "white"; font.pixelSize: Theme.fs(23); font.bold: true; font.family: Theme.fontFamily
            }

            MouseArea {
                id: ma
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: library.openMonth(year, month)
            }
        }

        Text {
            anchors.top: card.bottom; anchors.topMargin: 9
            anchors.left: card.left; anchors.leftMargin: 2
            text: count + " 张照片"
            color: Theme.textPrimary
            font.pixelSize: Theme.fs(13)
            font.bold: true
            font.family: Theme.fontFamily
        }
    }
}
