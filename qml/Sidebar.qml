import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs

Rectangle {
    id: sb
    property var win
    width: 238
    color: Theme.sidebarBg

    Rectangle {
        anchors.right: parent.right
        anchors.top: parent.top; anchors.bottom: parent.bottom
        width: 1; color: Theme.hairline
    }

    Column {
        anchors.fill: parent
        anchors.bottomMargin: 12

        // Brand header
        Item {
            id: brandHeader
            width: parent.width
            height: Math.max(58, Theme.fs(50))
            Row {
                anchors.left: parent.left; anchors.leftMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10
                Image { source: "qrc:/assets/icons/app_icon.png"; width: 30; height: 30; anchors.verticalCenter: parent.verticalCenter }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 0
                    Text { text: "PhotoLib"; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(15); font.bold: true }
                    Text { text: "本地照片图库"; color: Theme.textTertiary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(10) }
                }
            }
        }

        Flickable {
            id: flick
            width: parent.width
            height: parent.height - brandHeader.height - footerCol.height
            clip: true
            contentWidth: width
            contentHeight: col.height + 12
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.VerticalFlick
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            Column {
                id: col
                x: 10
                width: sb.width - 26
                spacing: 2

                Text { text: "图库"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11); font.bold: true; leftPadding: 8; topPadding: 6; bottomPadding: 4 }

                SideItem {
                    width: parent.width; iconName: "photo"; label: "图库"
                    count: library.totalCount
                    selected: library.filterKind === 0 && !searchActive()
                    onClicked: library.showTimeline()
                }
                SideItem {
                    width: parent.width; iconName: "heart"; label: "已收藏"
                    selected: library.filterKind === 4
                    onClicked: library.showFavorites()
                }
                SideItem {
                    width: parent.width; iconName: "clock"; label: "最近导入"
                    selected: library.filterKind === 5
                    onClicked: library.showRecent()
                }
                SideItem {
                    width: parent.width; iconName: "folder"; label: "位置丢失"
                    count: library.missingCount > 0 ? library.missingCount : -1
                    selected: library.filterKind === 6
                    onClicked: library.showMissing()
                }

                // Albums header
                Item {
                    width: parent.width; height: 32
                    Text { anchors.left: parent.left; anchors.leftMargin: 8; anchors.verticalCenter: parent.verticalCenter; text: "相簿"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11); font.bold: true }
                    Row {
                        anchors.right: parent.right; anchors.rightMargin: 2; anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        Rectangle {
                            width: 24; height: 24; radius: 5
                            color: plusAlbMa.containsMouse ? Theme.sidebarHover : "transparent"
                            IconGlyph { name: "plus"; color: Theme.textSecondary; anchors.centerIn: parent; width: 15; height: 15 }
                            MouseArea { id: plusAlbMa; anchors.fill: parent; hoverEnabled: true; onClicked: albumAddMenu.popup() }
                            Menu {
                                id: albumAddMenu
                                parent: Overlay.overlay
                                MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); text: "新建相簿"; onTriggered: sb.win.dialogs.openNewAlbum(0) }
                                MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); text: "新建相簿文件夹"; onTriggered: sb.win.dialogs.openNewFolder(0) }
                            }
                        }
                    }
                }

                ListView {
                    id: albumList
                    width: parent.width
                    property real rowH: Math.max(30, Theme.fs(26))
                    height: Math.min(count * rowH, 260)
                    model: library.albumModel
                    clip: true
                    interactive: contentHeight > height
                    spacing: 1
                    delegate: AlbumTreeDelegate {
                        width: albumList.width
                        win: sb.win
                    }
                }
                Text {
                    visible: albumList.count === 0
                    leftPadding: 12; topPadding: 2; bottomPadding: 6
                    text: "点击右上角 + 新建相簿"
                    color: Theme.textTertiary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11)
                }

                // Persons header
                Item {
                    width: parent.width; height: 34
                    Text { anchors.left: parent.left; anchors.leftMargin: 8; anchors.verticalCenter: parent.verticalCenter; text: "人物"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11); font.bold: true }
                    Rectangle {
                        anchors.right: parent.right; anchors.rightMargin: 2; anchors.verticalCenter: parent.verticalCenter
                        width: Theme.fs(38); height: Math.max(22, Theme.fs(20)); radius: 5
                        color: libFaceMa.containsMouse ? Theme.sidebarHover : Theme.segmentTrack
                        Text { anchors.centerIn: parent; text: library.faceService.running ? (library.faceService.paused ? "继续" : "暂停") : "扫描"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(10) }
                        MouseArea {
                            id: libFaceMa; anchors.fill: parent; hoverEnabled: true
                            onClicked: {
                                if (!library.faceService.running) library.faceService.startScan();
                                else if (library.faceService.paused) library.faceService.resume();
                                else library.faceService.pause();
                            }
                        }
                    }
                }
                Text {
                    visible: library.faceService.running || library.faceService.pendingCount > 0
                    leftPadding: 10; bottomPadding: 4
                    text: library.faceService.statusText + (library.faceService.pendingCount > 0 ? "（剩 " + library.faceService.pendingCount + " 张）" : "")
                    color: Theme.textTertiary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(10)
                    elide: Text.ElideRight; width: parent.width - 16
                }
                ListView {
                    id: personList
                    width: parent.width
                    property real rowH: Math.max(30, Theme.fs(26))
                    height: Math.min(count * rowH, 200)
                    model: library.personModel
                    clip: true
                    interactive: contentHeight > height
                    spacing: 1
                    delegate: SideItem {
                        required property int itemId
                        required property string name
                        required property int photoCount
                        required property int coverPhotoId
                        width: personList.width
                        iconName: "user"
                        avatarUrl: coverPhotoId > 0 ? ("image://photo/" + coverPhotoId + "?s=96") : ""
                        label: name.length > 0 ? name : "未命名人物"
                        count: photoCount
                        selected: library.filterKind === 3 && library.filterRefId === itemId
                        onClicked: library.selectPerson(itemId, label)
                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.RightButton
                            onClicked: pMenu.popup()
                            Menu {
                                id: pMenu
                                parent: Overlay.overlay
                                MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
                                    text: "命名/重命名人物…"
                                    onTriggered: sb.win.dialogs.openInput("人物名称", name, function(t) { library.renamePerson(itemId, t); })
                                }
                                MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
                                    text: "合并到其他人物…"
                                    onTriggered: sb.win.dialogs.openMergePerson(itemId)
                                }
                            }
                        }
                    }
                }
                Text {
                    visible: personList.count === 0
                    leftPadding: 12; bottomPadding: 6
                    text: "点击「扫描」本地识别人脸"
                    color: Theme.textTertiary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11)
                }

                // Tags header
                Item {
                    width: parent.width; height: 32
                    Text { anchors.left: parent.left; anchors.leftMargin: 8; anchors.verticalCenter: parent.verticalCenter; text: "标签"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11); font.bold: true }
                }
                Repeater {
                    model: library.tagModel
                    delegate: SideItem {
                        required property int itemId
                        required property string name
                        required property int count
                        width: col.width
                        iconName: "tag"
                        label: name
                        selected: library.filterKind === 2 && library.filterRefId === itemId
                        onClicked: library.selectTag(itemId, name)
                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.RightButton
                            onClicked: tagCtx.popup()
                            Menu {
                                id: tagCtx
                                parent: Overlay.overlay
                                MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
                                    text: "重命名标签…"
                                    onTriggered: sb.win.dialogs.openInput("重命名标签", name, function(t) { library.renameTag(itemId, t); })
                                }
                                MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); text: "删除标签"; onTriggered: library.deleteTag(itemId) }
                            }
                        }
                    }
                }
                Text {
                    visible: library.tagModel.rowCount() === 0
                    leftPadding: 12; bottomPadding: 6
                    text: "选中照片右键可添加标签"
                    color: Theme.textTertiary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11)
                }
            }
        }

        // Footer: sources + scan + theme/settings
        Column {
            id: footerCol
            x: 12
            width: sb.width - 24
            spacing: 6

            Repeater {
                model: library.sourceModel
                delegate: Item {
                    required property int itemId
                    required property string path
                    width: footerCol.width; height: Math.max(22, Theme.fs(19))
                    Row {
                        anchors.fill: parent
                        spacing: 6
                        IconGlyph { name: "folder"; color: Theme.textTertiary; width: 13; height: 13; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            width: parent.width - 44; anchors.verticalCenter: parent.verticalCenter
                            text: path; color: Theme.textTertiary; font.pixelSize: Theme.fs(10); elide: Text.ElideMiddle
                            ToolTip.visible: srcMa.containsMouse; ToolTip.text: path; ToolTip.delay: 600
                            MouseArea { id: srcMa; anchors.fill: parent; hoverEnabled: true }
                        }
                    }
                    Text {
                        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        text: "×"; color: removeSrcMa.containsMouse ? Theme.danger : Theme.textTertiary; font.pixelSize: Theme.fs(13)
                        MouseArea {
                            id: removeSrcMa
                            anchors.fill: parent; anchors.margins: -5
                            hoverEnabled: true
                            ToolTip.visible: containsMouse; ToolTip.text: "移除来源索引（保留文件夹与原图）"; ToolTip.delay: 500
                            onClicked: if (sb.win) sb.win.dialogs.openConfirm("移除来源文件夹索引？", "将从图库中移除该来源文件夹及其照片的索引记录：\n" + path + "\n\n磁盘上的文件夹、子文件夹和所有原图文件都不会被删除或移动。", "仅移除索引", false, function() { library.removeSource(itemId); })
                        }
                    }
                }
            }

            // Scan progress bar
            Item {
                visible: library.isScanning
                width: parent.width; height: 34
                Rectangle {
                    anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                    height: 3; radius: 1.5; color: Theme.segmentTrack
                    Rectangle {
                        height: parent.height; radius: 1.5; color: Theme.accent
                        width: library.scanTotal > 0 ? parent.width * library.scanProgress / library.scanTotal : parent.width * 0.3
                        Behavior on width { NumberAnimation { duration: 150 } }
                    }
                }
                Row {
                    anchors.top: parent.top; anchors.topMargin: 7
                    anchors.left: parent.left; anchors.right: parent.right
                    spacing: 6
                    Text {
                        width: parent.width - 40
                        text: "正在索引 " + library.scanProgress + (library.scanTotal > 0 ? "/" + library.scanTotal : "")
                        color: Theme.textSecondary; font.pixelSize: Theme.fs(10); elide: Text.ElideRight
                    }
                    Text {
                        text: "取消"; color: Theme.accent; font.pixelSize: Theme.fs(10)
                        MouseArea { anchors.fill: parent; onClicked: library.cancelScan() }
                    }
                }
            }

            Row {
                width: parent.width
                spacing: 6
                Rectangle {
                    width: parent.width * 0.62
                    height: Math.max(32, Theme.fs(27)); radius: 7
                    color: addFolderMa.containsMouse ? Theme.accentHover : Theme.accent
                    Row {
                        anchors.centerIn: parent; spacing: 5
                        IconGlyph { name: "plus"; color: "white"; width: 13; height: 13; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: "添加文件夹"; color: "white"; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12); font.bold: true; anchors.verticalCenter: parent.verticalCenter }
                    }
                    MouseArea { id: addFolderMa; anchors.fill: parent; hoverEnabled: true; onClicked: folderDialog.open() }
                }
                Rectangle {
                    width: parent.width * 0.38 - 6
                    height: Math.max(32, Theme.fs(27)); radius: 7
                    color: scanBtnMa.containsMouse ? Theme.sidebarHover : Theme.segmentTrack
                    Text { anchors.centerIn: parent; text: "刷新"; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12) }
                    MouseArea { id: scanBtnMa; anchors.fill: parent; hoverEnabled: true; onClicked: library.scanNow() }
                }
            }

            Row {
                width: parent.width
                spacing: 6
                Rectangle {
                    width: (parent.width - 6) / 2; height: Math.max(28, Theme.fs(24)); radius: 6
                    color: themeMa.containsMouse ? Theme.sidebarHover : "transparent"
                    Row {
                        anchors.centerIn: parent; spacing: 5
                        IconGlyph { name: library.darkTheme ? "sun" : "moon"; color: Theme.textSecondary; width: 14; height: 14; anchors.verticalCenter: parent.verticalCenter }
                        Text { text: library.darkTheme ? "浅色" : "深色"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11); anchors.verticalCenter: parent.verticalCenter }
                    }
                    MouseArea { id: themeMa; anchors.fill: parent; hoverEnabled: true; onClicked: library.darkTheme = !library.darkTheme }
                }
                Rectangle {
                    width: (parent.width - 6) / 2; height: Math.max(28, Theme.fs(24)); radius: 6
                    color: setMa.containsMouse ? Theme.sidebarHover : "transparent"
                    Text { anchors.centerIn: parent; text: "设置与存储"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11) }
                    MouseArea { id: setMa; anchors.fill: parent; hoverEnabled: true; onClicked: sb.win.dialogs.openSettings() }
                }
            }
        }
    }

    function searchActive() { return false; }

    function openFolderDialog() { folderDialog.open(); }

    FolderDialog {
        id: folderDialog
        title: "选择要加入图库的照片文件夹"
        onAccepted: library.addSourceFolder(selectedFolder.toString())
    }
}
