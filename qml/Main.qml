import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

ApplicationWindow {
    id: window
    width: 1380
    height: 880
    minimumWidth: 980
    minimumHeight: 640
    visible: true
    title: "PhotoLib — " + library.drillLabel
    color: Theme.windowBg
    font.family: Theme.fontFamily
    font.pixelSize: Theme.fs(13)

    property var selectedIds: ({})
    property int selectedCount: Object.keys(selectedIds).length
    property var focusedPhotoId: 0
    property var lastClickId: 0
    property bool selectMode: false
    property bool inspectorVisible: true
    property bool viewerOpen: false
    property var viewerIds: []
    property var contextPhoto: null

    Binding { target: Theme; property: "dark"; value: library.darkTheme }
    Binding { target: Theme; property: "fontScale"; value: library.fontScale }

    property alias dialogs: dialogsItem

    Connections {
        target: library
        function onDarkThemeChanged() {
            windowHelper.setDarkTitleBar(window, library.darkTheme);
        }
        function onToast(message) {
            toastText.text = message;
            toastTimer.restart();
            toastBox.visible = true;
        }
        function onPhotosShouldClearSelection() {
            window.clearSelection();
        }
    }

    Component.onCompleted: windowHelper.setDarkTitleBar(window, library.darkTheme)

    function isSelected(id) { return !!selectedIds[id]; }

    function selectedIdList() {
        var keys = Object.keys(selectedIds);
        var out = [];
        for (var i = 0; i < keys.length; ++i) out.push(Number(keys[i]));
        return out;
    }

    function clearSelection() {
        selectedIds = ({});
    }

    function selectSingle(id) {
        var o = ({});
        o[id] = true;
        selectedIds = o;
        focusedPhotoId = id;
        lastClickId = id;
    }

    function photoClicked(id, mods) {
        var isShift = (mods & Qt.ShiftModifier) !== 0;
        var isCtrl = (mods & Qt.ControlModifier) !== 0;
        if (isShift && lastClickId > 0) {
            var all = library.currentViewPhotoIds();
            var a = all.indexOf(lastClickId), b = all.indexOf(id);
            if (a >= 0 && b >= 0) {
                if (a > b) { var t = a; a = b; b = t; }
                var base = isCtrl ? Object.assign({}, selectedIds) : ({});
                for (var i = a; i <= b; ++i) base[all[i]] = true;
                selectedIds = base;
                focusedPhotoId = id;
                return;
            }
        }
        if (isCtrl) {
            var copy = Object.assign({}, selectedIds);
            if (copy[id]) delete copy[id]; else copy[id] = true;
            selectedIds = copy;
            focusedPhotoId = id;
            lastClickId = id;
        } else {
            selectSingle(id);
        }
    }

    function selectAllVisible() {
        var all = library.currentViewPhotoIds();
        var o = ({});
        for (var i = 0; i < all.length; ++i) o[all[i]] = true;
        selectedIds = o;
    }

    function openViewer(photoId) {
        var ids = library.currentViewPhotoIds();
        if (!ids || ids.length === 0) ids = [photoId];
        var idx = ids.indexOf(photoId);
        if (idx < 0) idx = 0;
        viewerIds = ids;
        viewerView.photoIds = ids;
        viewerView.currentIndex = idx;
        viewerView.refreshDetail();
        viewerOpen = true;
        focusedPhotoId = photoId;
        windowHelper.setDarkTitleBar(window, true);
    }

    function closeViewer() {
        viewerOpen = false;
        windowHelper.setDarkTitleBar(window, library.darkTheme);
        library.reloadModels();
    }

    function openPhotoContextMenu(photo, itemRef, lx, ly) {
        if (!photo) return;
        if (!isSelected(photo.photoId)) selectSingle(photo.photoId);
        contextPhoto = photo;
        var pos = itemRef.mapToItem(Overlay.overlay, lx, ly);
        photoMenu.x = pos.x;
        photoMenu.y = pos.y;
        photoMenu.popup();
    }

    Shortcut {
        sequences: ["Ctrl+A"]
        onActivated: if (!viewerOpen) window.selectAllVisible()
    }
    Shortcut {
        sequences: ["Escape"]
        onActivated: {
            if (window.viewerOpen) window.closeViewer();
            else if (dialogs.mode.length > 0) dialogs.close();
            else window.clearSelection();
        }
    }
    Shortcut {
        sequences: ["Space"]
        onActivated: {
            if (!window.viewerOpen && !dialogs.mode.length && window.focusedPhotoId > 0)
                window.openViewer(window.focusedPhotoId);
        }
    }
    Shortcut {
        sequences: ["Delete"]
        onActivated: {
            if (!window.viewerOpen && window.selectedCount > 0) window.confirmRemoveFromLibrary();
        }
    }
    Shortcut {
        sequences: ["Ctrl+=", "Ctrl++"]
        onActivated: window.stepFontScale(1)
    }
    Shortcut {
        sequences: ["Ctrl+-", "Ctrl+_"]
        onActivated: window.stepFontScale(-1)
    }
    Shortcut {
        sequences: ["Ctrl+0"]
        onActivated: {
            library.setFontScale(1.15);
            window.showAppToast("界面字体已恢复默认（115%）");
        }
    }

    function stepFontScale(dir) {
        var next = Math.max(0.8, Math.min(1.5, Math.round((library.fontScale + dir * 0.05) * 100) / 100));
        library.setFontScale(next);
        window.showAppToast("界面字体大小：" + Math.round(next * 100) + "%");
    }

    function showAppToast(msg) {
        toastText.text = msg;
        toastTimer.restart();
        toastBox.visible = true;
    }

    function confirmRemoveFromLibrary() {
        var ids = selectedIdList();
        dialogs.openConfirm("从图库移除索引？", "将从图库中移除这 " + ids.length + " 张照片的索引记录。本地文件夹、子文件夹和原图文件均不会被删除或移动。", "移除索引", false, function() {
            library.removeFromLibrary(ids);
            window.clearSelection();
        });
    }

    function confirmTrash() {
        var ids = selectedIdList();
        dialogs.openConfirm("移到 Windows 回收站？", "这会将 " + ids.length + " 个原始图片文件移入 Windows 回收站（可从回收站恢复）。确定继续吗？", "移到回收站", true, function() {
            library.trashPhotos(ids);
            window.clearSelection();
        });
    }

    Item {
        id: stage
        anchors.fill: parent

        RowLayout {
            anchors.fill: parent
            spacing: 0

            Sidebar {
                id: sidebar
                win: window
                Layout.fillHeight: true
                Layout.preferredWidth: Math.round(238 * (1 + (Theme.fontScale - 1) * 0.5))
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                TopBar {
                    win: window
                    Layout.fillWidth: true
                    Layout.preferredHeight: 64
                }

                // Context filter bar (album / tag / person / missing specific actions)
                Rectangle {
                    visible: library.filterKind === 1 || library.filterKind === 2 || library.filterKind === 3 || library.filterKind === 6 || library.showDuplicates
                    Layout.fillWidth: true
                    Layout.preferredHeight: visible ? Math.max(38, Theme.fs(32)) : 0
                    color: Theme.toolbarBg
                    Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.divider }
                    Row {
                        anchors.left: parent.left; anchors.leftMargin: 20
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8

                        Rectangle {
                            visible: library.filterKind === 1
                            height: Math.max(26, Theme.fs(23)); radius: 6; width: rAlbTxt.implicitWidth + 18; color: rAlbMa.containsMouse ? Theme.sidebarHover : Theme.segmentTrack
                            Text { id: rAlbTxt; anchors.centerIn: parent; text: "重命名相簿"; color: Theme.textPrimary; font.pixelSize: Theme.fs(12); font.family: Theme.fontFamily }
                            MouseArea { id: rAlbMa; anchors.fill: parent; hoverEnabled: true; onClicked: dialogs.openInput("重命名相簿", library.drillLabel, function(t) { library.renameAlbum(library.filterRefId, t); }) }
                        }
                        Rectangle {
                            visible: library.filterKind === 1
                            height: Math.max(26, Theme.fs(23)); radius: 6; width: dAlbTxt.implicitWidth + 18; color: dAlbMa.containsMouse ? Theme.sidebarHover : Theme.segmentTrack
                            Text { id: dAlbTxt; anchors.centerIn: parent; text: "删除相簿"; color: Theme.danger; font.pixelSize: Theme.fs(12); font.family: Theme.fontFamily }
                            MouseArea { id: dAlbMa; anchors.fill: parent; hoverEnabled: true; onClicked: library.deleteAlbum(library.filterRefId) }
                        }

                        Rectangle {
                            visible: library.filterKind === 2
                            height: Math.max(26, Theme.fs(23)); radius: 6; width: rTagTxt.implicitWidth + 18; color: Theme.segmentTrack
                            Text { id: rTagTxt; anchors.centerIn: parent; text: "重命名标签"; color: Theme.textPrimary; font.pixelSize: Theme.fs(12); font.family: Theme.fontFamily }
                            MouseArea { anchors.fill: parent; onClicked: dialogs.openInput("重命名标签", "", function(t) { library.renameTag(library.filterRefId, t); }) }
                        }
                        Rectangle {
                            visible: library.filterKind === 2
                            height: Math.max(26, Theme.fs(23)); radius: 6; width: dTagTxt.implicitWidth + 18; color: Theme.segmentTrack
                            Text { id: dTagTxt; anchors.centerIn: parent; text: "删除标签"; color: Theme.danger; font.pixelSize: Theme.fs(12); font.family: Theme.fontFamily }
                            MouseArea { anchors.fill: parent; onClicked: library.deleteTag(library.filterRefId) }
                        }

                        Rectangle {
                            visible: library.filterKind === 3
                            height: Math.max(26, Theme.fs(23)); radius: 6; width: rPerTxt.implicitWidth + 18; color: Theme.segmentTrack
                            Text { id: rPerTxt; anchors.centerIn: parent; text: "命名人物"; color: Theme.textPrimary; font.pixelSize: Theme.fs(12); font.family: Theme.fontFamily }
                            MouseArea { anchors.fill: parent; onClicked: dialogs.openInput("人物名称", "", function(t) { library.renamePerson(library.filterRefId, t); }) }
                        }
                        Rectangle {
                            visible: library.filterKind === 3
                            height: Math.max(26, Theme.fs(23)); radius: 6; width: mPerTxt.implicitWidth + 18; color: Theme.segmentTrack
                            Text { id: mPerTxt; anchors.centerIn: parent; text: "合并到其他人物"; color: Theme.textPrimary; font.pixelSize: Theme.fs(12); font.family: Theme.fontFamily }
                            MouseArea { anchors.fill: parent; onClicked: dialogs.openMergePerson(library.filterRefId) }
                        }

                        Row {
                            visible: library.filterKind === 6
                            spacing: 10
                            Text { text: "以下原文件已不在上次扫描的位置（移动文件后请点刷新自动找回）"; color: Theme.textSecondary; font.pixelSize: Theme.fs(12); font.family: Theme.fontFamily; anchors.verticalCenter: parent.verticalCenter }
                            Rectangle {
                                height: Math.max(26, Theme.fs(23)); radius: 6; width: cmTxt.implicitWidth + 16; color: Theme.segmentTrack
                                Text { id: cmTxt; anchors.centerIn: parent; text: "清除丢失记录"; color: Theme.textPrimary; font.pixelSize: Theme.fs(12); font.family: Theme.fontFamily }
                                MouseArea { anchors.fill: parent; onClicked: library.cleanMissingFromIndex() }
                            }
                        }

                        Rectangle {
                            visible: library.showDuplicates
                            height: Math.max(26, Theme.fs(23)); radius: 6; width: dupTxt.implicitWidth + 16; color: Theme.accentSoft
                            Text { id: dupTxt; anchors.centerIn: parent; text: "正在显示重复原图（点击关闭）"; color: Theme.accent; font.pixelSize: Theme.fs(11); font.family: Theme.fontFamily }
                            MouseArea { anchors.fill: parent; onClicked: library.setShowDuplicates(false) }
                        }
                    }
                }

                Item {
                    id: contentHolder
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true

                    // Empty state hero for first run
                    Item {
                        anchors.fill: parent
                        visible: library.totalCount === 0 && library.filterKind === 0 && library.isScanning === false

                        Canvas {
                            id: heroFlower
                            width: 110; height: 110
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.verticalCenterOffset: -115
                            onPaint: {
                                var ctx = getContext("2d");
                                ctx.reset();
                                var cols = ["#ff5f56", "#ff9500", "#ffcc00", "#28cd41", "#32d7c8", "#00beff", "#3c78ff", "#af52de"];
                                ctx.fillStyle = themeBg();
                                for (var i = 0; i < 8; i++) {
                                    ctx.save();
                                    ctx.translate(width / 2, height / 2);
                                    ctx.rotate(i * Math.PI / 4);
                                    ctx.globalAlpha = 0.82;
                                    ctx.beginPath();
                                    ctx.save(); ctx.scale(0.5, 1.0); ctx.arc(0, -32, 21, 0, Math.PI * 2); ctx.restore();
                                    ctx.fillStyle = cols[i];
                                    ctx.fill();
                                    ctx.restore();
                                }
                            }
                            function themeBg() { return "#ffffff"; }
                            property bool darkRef: library.darkTheme
                            onDarkRefChanged: requestPaint()
                        }

                        Column {
                            anchors.centerIn: parent
                            anchors.verticalCenterOffset: 15
                            spacing: 12
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "欢迎来到 PhotoLib"
                                color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(28); font.bold: true
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: "原图留在本地原地，索引与分类全在你手中 · 支持 JPG / PNG / HEIC / RAW"
                                color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(14)
                            }
                            Item { width: 1; height: 14 }
                            Row {
                                anchors.horizontalCenter: parent.horizontalCenter
                                spacing: 14
                                Rectangle {
                                    width: 196; height: 44; radius: 10
                                    color: heroAddMa.containsMouse ? Theme.accentHover : Theme.accent
                                    Text { anchors.centerIn: parent; text: "＋ 添加照片文件夹"; color: "white"; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(15); font.bold: true }
                                    MouseArea { id: heroAddMa; anchors.fill: parent; hoverEnabled: true; onClicked: sidebar.openFolderDialog() }
                                }
                                Rectangle {
                                    width: 236; height: 44; radius: 10
                                    color: heroDemoMa.containsMouse ? Theme.sidebarHover : Theme.segmentTrack
                                    Text { anchors.centerIn: parent; text: "生成 20 张示例照片体验"; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(14) }
                                    MouseArea { id: heroDemoMa; anchors.fill: parent; hoverEnabled: true; onClicked: library.generateDemoPhotos() }
                                }
                            }
                        }
                    }

                    // No results for filter
                    Item {
                        anchors.fill: parent
                        visible: library.totalCount > 0 && library.currentFilterCount === 0 && !library.isScanning && library.timeGrouping >= 2
                        Column {
                            anchors.centerIn: parent; spacing: 8
                            IconGlyph { name: "search"; color: Theme.textTertiary; width: 40; height: 40; anchors.horizontalCenter: parent.horizontalCenter }
                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "这里还没有照片"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(16) }
                        }
                    }

                    StackLayout {
                        anchors.fill: parent
                        currentIndex: library.timeGrouping
                        visible: !(library.totalCount === 0 && library.filterKind === 0)

                        YearOverview { win: window }
                        MonthOverview { win: window }
                        SectionPhotoGrid { win: window; largeMode: true }
                        SectionPhotoGrid { win: window; largeMode: false }
                    }
                }

                // Bottom macOS style action bar when selection active
                Rectangle {
                    visible: window.selectedCount > 0
                    Layout.fillWidth: true
                    Layout.preferredHeight: visible ? Math.max(50, Theme.fs(42)) : 0
                    color: Theme.toolbarBg
                    Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: Theme.divider }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16; anchors.rightMargin: 16
                        spacing: 6

                        Text {
                            text: "已选 " + window.selectedCount + " 张"
                            color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); font.bold: true
                            Layout.rightMargin: 8
                        }

                        ListView {
                            id: selActionsList
                            orientation: ListView.Horizontal
                            Layout.fillWidth: true
                            Layout.minimumWidth: 80
                            Layout.preferredHeight: Math.max(30, Theme.fs(26))
                            spacing: 6
                            clip: true
                            boundsBehavior: Flickable.StopAtBounds
                            model: [
                                {"t": "全选", "a": "all"},
                                {"t": "加入相簿 ▾", "a": "album"},
                                {"t": "标签…", "a": "tag"},
                                {"t": "收藏/取消", "a": "fav"},
                                {"t": "导出副本…", "a": "export"},
                                {"t": "调整日期", "a": "date"},
                                {"t": "复制到图库", "a": "copyLib"},
                                {"t": "移动到图库", "a": "moveLib"},
                                {"t": "移除索引", "a": "removeIdx"},
                                {"t": "回收站", "a": "trash"}
                            ]
                            delegate: Rectangle {
                                required property var modelData
                                height: selActionsList.height
                                width: btnTxt.implicitWidth + 16
                                Layout.preferredWidth: width
                                radius: 6
                                color: modelData.a === "trash" ? (actMa.containsMouse ? "#ff3b3022" : "transparent") : (actMa.containsMouse ? Theme.sidebarHover : Theme.segmentTrack)
                                Text {
                                    id: btnTxt; anchors.centerIn: parent
                                    text: modelData.t
                                    color: modelData.a === "trash" ? Theme.danger : Theme.textPrimary
                                    font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12)
                                }
                                MouseArea {
                                    id: actMa; anchors.fill: parent; hoverEnabled: true
                                    onClicked: {
                                        var ids = window.selectedIdList();
                                        switch (modelData.a) {
                                        case "all": window.selectAllVisible(); break;
                                        case "album": {
                                            var leaves = library.listAllLeafAlbums();
                                            if (leaves.length === 0) dialogs.openNewAlbum(0);
                                            else { pickerDialog.items = leaves; pickerDialog.targetIds = ids; pickerDialog.open(); }
                                            break;
                                        }
                                        case "tag": dialogs.openAddTag(ids); break;
                                        case "fav": {
                                            var det = library.photoDetail(ids[0]);
                                            library.setFavorite(ids, !(det && det.isFavorite));
                                            break;
                                        }
                                        case "export": exportDialog.open(); break;
                                        case "date": dialogs.openAdjustDate(ids); break;
                                        case "copyLib": library.transferToLibrary(ids, false); break;
                                        case "moveLib":
                                            dialogs.openConfirm("移动原文件到软件图库？", "原文件将被移动到软件图库目录（按 YYYY/MM 归档），相簿与收藏记录会自动找回保留。建议先用「复制到图库」。", "移动", true, function() {
                                                library.transferToLibrary(ids, true);
                                            });
                                            break;
                                        case "removeIdx": window.confirmRemoveFromLibrary(); break;
                                        case "trash": window.confirmTrash(); break;
                                        }
                                    }
                                }
                            }
                        }

                        Rectangle {
                            width: Math.max(66, doneBtnTxt.implicitWidth + 22); height: Math.max(30, Theme.fs(26)); radius: 6
                            color: Theme.accent
                            Text { id: doneBtnTxt; anchors.centerIn: parent; text: "完成"; color: "white"; font.pixelSize: Theme.fs(12); font.bold: true; font.family: Theme.fontFamily }
                            MouseArea { anchors.fill: parent; onClicked: window.clearSelection() }
                        }
                    }
                }
            }

            InspectorPanel {
                visible: window.inspectorVisible && !window.viewerOpen
                win: window
                photoId: window.focusedPhotoId
                Layout.fillHeight: true
                Layout.preferredWidth: visible ? 280 : 0
            }
        }

        // Full-window photo viewer overlay
        PhotoViewer {
            id: viewerView
            anchors.fill: parent
            visible: window.viewerOpen
            win: window
            z: 200
            onClosed: window.closeViewer()
        }

        // Toast notification pill
        Rectangle {
            id: toastBox
            visible: false
            width: Math.min(parent.width - 60, toastText.implicitWidth + 36)
            height: Math.max(38, Theme.fs(32))
            radius: height / 2
            color: Theme.dark ? "#e83a3a40" : "#ee2b2b30"
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 68
            z: 400
            Text {
                id: toastText
                anchors.centerIn: parent
                color: "white"; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13)
                elide: Text.ElideMiddle; width: Math.min(implicitWidth, toastBox.width - 24)
            }
            Timer { id: toastTimer; interval: 3200; onTriggered: toastBox.visible = false }
        }

        // Context menu for photos
        Menu {
            id: photoMenu
            parent: Overlay.overlay

            MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
                text: "放大查看（Space）"
                onTriggered: if (window.contextPhoto) window.openViewer(window.contextPhoto.photoId)
            }
            MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
                text: (window.contextPhoto && window.contextPhoto.isFavorite) ? "取消收藏" : "加入收藏"
                onTriggered: if (window.contextPhoto) library.setFavorite(window.selectedIdList(), !window.contextPhoto.isFavorite)
            }
            MenuSeparator {}
            MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
                text: "加入相簿 / 新建相簿…"
                onTriggered: {
                    var ids = window.selectedIdList();
                    var leaves = library.listAllLeafAlbums();
                    if (leaves.length === 0) {
                        dialogs.openNewAlbum(0);
                    } else {
                        pickerDialog.items = leaves;
                        pickerDialog.targetIds = ids;
                        pickerDialog.open();
                    }
                }
            }
            MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
                text: "添加标签…"
                onTriggered: dialogs.openAddTag(window.selectedIdList())
            }
            MenuSeparator {}
            MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
                text: "复制到软件图库"
                onTriggered: library.transferToLibrary(window.selectedIdList(), false)
            }
            MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
                text: "移动到软件图库…"
                onTriggered: {
                    var ids = window.selectedIdList();
                    dialogs.openConfirm("移动原文件到软件图库？", "原文件将移动到软件图库目录，相簿记录会自动找回。", "移动", true, function() { library.transferToLibrary(ids, true); });
                }
            }
            MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); text: "导出副本到文件夹…"; onTriggered: exportDialog.open() }
            MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); text: "调整显示日期…"; onTriggered: dialogs.openAdjustDate(window.selectedIdList()) }
            MenuSeparator {}
            MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); text: "在资源管理器中显示"; onTriggered: if (window.contextPhoto) library.revealInExplorer(window.contextPhoto.path) }
            MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); text: "用系统默认程序打开"; onTriggered: if (window.contextPhoto) library.openWithSystem(window.contextPhoto.path) }
            MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); text: "复制图片到剪贴板"; onTriggered: if (window.contextPhoto) library.copyImageToClipboard(window.contextPhoto.path) }
            MenuSeparator {}
            MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13);
                text: window.contextPhoto && library.filterKind === 1 ? "从当前相簿移除" : "从图库移除索引（不删原图）"
                onTriggered: {
                    if (library.filterKind === 1 && window.contextPhoto) library.removeFromAlbum(library.filterRefId, window.selectedIdList());
                    else window.confirmRemoveFromLibrary();
                }
            }
            MenuItem { font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); text: "移到 Windows 回收站…"; onTriggered: window.confirmTrash() }
        }

        // Simple picker dialog for choosing an album (reliable without dynamic Menu manipulation)
        Dialog {
            id: pickerDialog
            parent: Overlay.overlay
            anchors.centerIn: parent
            title: "选择要加入的相簿"
            modal: true
            property var items: []
            property var targetIds: []
            property int pickedId: 0

            ColumnLayout {
                spacing: 8
                width: 320
                ListView {
                    Layout.preferredWidth: 320
                    Layout.preferredHeight: Math.min(260, pickerDialog.items.length * Theme.fs(30))
                    model: pickerDialog.items
                    clip: true
                    delegate: Rectangle {
                        required property var modelData
                        width: ListView.view.width; height: Math.max(32, Theme.fs(27)); radius: 6
                        color: pickerDialog.pickedId === modelData.id ? Theme.accentSoft : "transparent"
                        Text { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: 10; text: modelData.name; color: Theme.textPrimary; font.pixelSize: Theme.fs(13) }
                        MouseArea { anchors.fill: parent; onClicked: pickerDialog.pickedId = modelData.id }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Item { Layout.fillWidth: true }
                    Button { text: "取消"; onClicked: pickerDialog.close() }
                    Button {
                        text: "确定"
                        highlighted: true
                        onClicked: {
                            if (pickerDialog.pickedId > 0) library.addToAlbum(pickerDialog.pickedId, pickerDialog.targetIds);
                            pickerDialog.close();
                        }
                    }
                }
            }
        }

        Dialogs { id: dialogsItem }

        FolderDialog {
            id: exportDialog
            title: "选择导出副本的保存文件夹"
            onAccepted: library.exportCopies(window.selectedIdList(), selectedFolder.toString())
        }
    }
}
