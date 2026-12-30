import QtQuick
import QtQuick.Controls

Item {
    id: root
    property var win
    property bool largeMode: false

    ListView {
        id: list
        anchors.fill: parent
        anchors.leftMargin: 20
        anchors.rightMargin: 8
        anchors.topMargin: 8
        clip: true
        model: library.sectionModel
        spacing: largeMode ? 24 : 16
        cacheBuffer: 700

        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
            contentItem: Rectangle {
                implicitWidth: 8
                radius: 4
                color: Theme.textTertiary
                opacity: 0.6
            }
        }

        footer: Item { height: 44 }

        delegate: Item {
            id: sectionItem
            required property string sectionKey
            required property string title
            required property int count
            required property var items
            required property var photoIds
            required property int index

            width: ListView.view.width
            property real headerH: Math.max(40, Theme.fs(36))
            property real gap: root.largeMode ? 6 : 4
            property real availW: Math.max(80, width - 14)
            property real desired: library.thumbnailSize * (root.largeMode ? 1.25 : 1.0)
            property int cols: Math.max(1, Math.floor((availW + gap) / (desired + gap)))
            property real cell: Math.floor((availW - (cols - 1) * gap) / cols)
            property int rows: Math.ceil(items.length / cols)
            property real sectionW: availW

            height: headerH + rows * (cell + gap) + 8

            // Day header row
            Row {
                id: hdr
                height: sectionItem.headerH
                spacing: 10

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: title
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fs(root.largeMode ? 19 : 15)
                    font.bold: root.largeMode
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: count + " 张"
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fs(12)
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: dayMa.containsMouse
                    text: "聚焦这一天 ›"
                    color: Theme.accent
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fs(12)
                }
            }
            MouseArea {
                id: dayMa
                x: 0; y: 0
                width: Math.min(availW, hdr.implicitWidth + 120)
                height: headerH
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    var parts = sectionKey.split("-");
                    if (parts.length === 3) {
                        var dt = new Date(Number(parts[0]), Number(parts[1]) - 1, Number(parts[2]), 0, 0, 0);
                        library.openDay(dt.getTime(), title);
                    }
                }
            }

            Repeater {
                model: sectionItem.items
                PhotoTile {
                    id: pTile
                    required property var modelData
                    required property int index
                    x: (index % sectionItem.cols) * (sectionItem.cell + sectionItem.gap)
                    y: sectionItem.headerH + Math.floor(index / sectionItem.cols) * (sectionItem.cell + sectionItem.gap)
                    width: sectionItem.cell
                    height: sectionItem.cell
                    tileSize: sectionItem.cell
                    photo: modelData
                    win: root.win
                    selected: root.win ? root.win.isSelected(modelData.photoId) : false
                    onTileClicked: function(mods) { if (root.win) root.win.photoClicked(modelData.photoId, mods); }
                    onTileDoubleClicked: if (root.win) root.win.openViewer(modelData.photoId)
                    onTileMenu: function(lx, ly) { if (root.win) root.win.openPhotoContextMenu(modelData, pTile, lx, ly); }
                }
            }
        }
    }
}
