import QtQuick
import QtQuick.Controls

Item {
    id: tile
    property var photo: null
    property bool selected: false
    property var win: null
    property real tileSize: 180
    signal tileClicked(var modifiers)
    signal tileDoubleClicked()
    signal tileMenu(real localX, real localY)

    width: tileSize
    height: tileSize

    Rectangle {
        anchors.fill: parent
        color: tile.selected ? Theme.accent : "transparent"
        radius: 4
    }

    Item {
        id: inner
        anchors.fill: parent
        anchors.margins: tile.selected ? 4 : 0
        clip: true

        Rectangle {
            anchors.fill: parent
            color: Theme.cardBg
        }

        Image {
            id: thumb
            anchors.fill: parent
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            source: (tile.photo && tile.photo.photoId && !tile.photo.isMissing)
                    ? ("image://photo/" + tile.photo.photoId + "?s=" + Math.round(inner.width) + "&t=" + (tile.photo.mtime || 0)) : ""
            opacity: status === Image.Ready ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 150 } }
        }

        // Hover subtle dim
        Rectangle {
            anchors.fill: parent
            color: "#18000000"
            visible: hoverMa.containsMouse && !tile.selected
        }

        // Missing placeholder
        Column {
            anchors.centerIn: parent
            spacing: 4
            visible: tile.photo && tile.photo.isMissing
            IconGlyph { name: "folder"; color: Theme.textTertiary; anchors.horizontalCenter: parent.horizontalCenter }
            Text { text: "位置丢失"; color: Theme.textTertiary; font.pixelSize: Theme.fs(11); font.family: Theme.fontFamily; anchors.horizontalCenter: parent.horizontalCenter }
        }

        // Format pill (RAW / HEIC) top-left
        Rectangle {
            visible: tile.photo && !tile.photo.isMissing &&
                     (String(tile.photo.extUpper).indexOf("CR") === 0 || tile.photo.extUpper === "NEF" ||
                      tile.photo.extUpper === "ARW" || tile.photo.extUpper === "DNG" || tile.photo.extUpper === "RAF" ||
                      tile.photo.extUpper === "ORF" || tile.photo.extUpper === "RW2" || tile.photo.extUpper === "PEF" ||
                      tile.photo.extUpper === "HEIC" || tile.photo.extUpper === "HEIF")
            x: 6; y: 6
            height: 17
            width: fmtText.implicitWidth + 10
            radius: 4
            color: "#a0000000"
            Text {
                id: fmtText
                anchors.centerIn: parent
                text: (tile.photo && tile.photo.extUpper) ? tile.photo.extUpper : ""
                color: "white"
                font.pixelSize: Theme.fs(9)
                font.bold: true
            }
        }

        // Favorite heart bottom-left
        IconGlyph {
            visible: tile.photo && tile.photo.isFavorite
            name: "heartFill"
            color: Theme.favoriteRed
            width: 18; height: 18
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.leftMargin: 6
            anchors.bottomMargin: 6
        }

        // Selection circle top-right (visible on hover or selected)
        Rectangle {
            id: selCircle
            z: 10
            visible: tile.selected || hoverMa.containsMouse || (tile.win && tile.win.selectMode)
            width: 22; height: 22
            anchors.top: parent.top; anchors.right: parent.right
            anchors.topMargin: 6; anchors.rightMargin: 6
            radius: 11
            color: tile.selected ? Theme.accent : "#40000000"
            border.color: tile.selected ? "white" : "#d0ffffff"
            border.width: 1.6
            IconGlyph {
                visible: tile.selected
                name: "check"; color: "white"; width: 14; height: 14
                anchors.centerIn: parent
            }
            MouseArea {
                anchors.fill: parent
                anchors.margins: -5
                onClicked: function(m) { tile.tileClicked(m.modifiers); }
            }
        }

        MouseArea {
            id: hoverMa
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            property var selRef: null
            // Reference to selection circle avoidance is handled by z-order: selCircle placed after MouseArea in z
            onClicked: function(mouse) {
                if (mouse.button === Qt.RightButton) {
                    tile.tileMenu(mouse.x, mouse.y);
                } else {
                    tile.tileClicked(mouse.modifiers);
                }
            }
            onDoubleClicked: function(mouse) {
                if (mouse.button === Qt.LeftButton) tile.tileDoubleClicked();
            }
        }
    }
}
