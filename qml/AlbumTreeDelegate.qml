import QtQuick
import QtQuick.Controls

Rectangle {
    id: row
    required property int itemId
    required property string name
    required property bool isFolder
    required property int depth
    required property int count
    required property bool expanded
    required property bool hasChildren
    property var win

    width: ListView.view ? ListView.view.width : 200
    height: Math.max(30, Theme.fs(26))
    radius: 6
    color: selected ? Theme.sidebarSelected : (rowMa.containsMouse ? Theme.sidebarHover : "transparent")
    property bool selected: library.filterKind === 1 && library.filterRefId === itemId

    Row {
        anchors.fill: parent
        anchors.leftMargin: 6 + row.depth * 16
        anchors.rightMargin: 8
        spacing: 4

        Item {
            width: 16; height: 28
            anchors.verticalCenter: parent.verticalCenter
            IconGlyph {
                visible: row.isFolder || row.hasChildren
                name: "chevronR"
                color: Theme.textSecondary
                width: 13; height: 13
                anchors.centerIn: parent
                rotation: row.expanded ? 90 : 0
                Behavior on rotation { NumberAnimation { duration: 120 } }
            }
            MouseArea {
                anchors.fill: parent
                enabled: row.isFolder || row.hasChildren
                onClicked: library.albumModel.toggleExpanded(row.itemId)
            }
        }

        IconGlyph {
            name: row.isFolder ? "folder" : "album"
            color: row.selected ? Theme.accent : (row.isFolder ? Theme.textSecondary : Theme.accent)
            width: 17; height: 17
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(30, parent.width - 58)
            text: row.name
            color: Theme.textPrimary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fs(13)
            elide: Text.ElideRight
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: !row.isFolder
            text: row.count > 0 ? row.count : ""
            color: Theme.textTertiary
            font.pixelSize: Theme.fs(11)
        }
    }

    MouseArea {
        id: rowMa
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: function(m) {
            if (m.button === Qt.RightButton) {
                ctxMenu.popup(rowMa, m.x, m.y);
            } else {
                library.selectAlbum(row.itemId, row.name, row.isFolder);
            }
        }
    }

    Menu {
        id: ctxMenu
        parent: Overlay.overlay
        MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
            text: "新建子相簿"
            onTriggered: row.win.dialogs.openNewAlbum(row.itemId)
        }
        MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
            text: "新建子文件夹"
            onTriggered: row.win.dialogs.openNewFolder(row.itemId)
        }
        MenuSeparator {}
        MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
            text: "重命名…"
            onTriggered: row.win.dialogs.openInput(row.isFolder ? "重命名文件夹" : "重命名相簿", row.name, function(t) {
                library.renameAlbum(row.itemId, t);
            })
        }
        MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
            text: row.isFolder ? "删除文件夹（不删照片）" : "删除相簿（不删照片）"
            onTriggered: row.win.dialogs.openConfirm("确认删除？", "仅删除这个逻辑分类，磁盘上的原图不会被删除或移动。", "删除", true, function() {
                library.deleteAlbum(row.itemId);
            })
        }
    }
}
