import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: dlg
    objectName: "dialogsRoot"
    property string mode: ""
    property string titleText: ""
    property string bodyText: ""
    property string okText: "确定"
    property bool isDanger: false
    property var handler: null
    property var targetIds: []
    property var parentAlbumId: 0
    property var sourcePersonId: 0
    property string initialText: ""

    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    visible: mode.length > 0
    z: 500

    function close() { mode = ""; handler = null; }

    function openInput(title, initial, cb) {
        titleText = title; okText = "确定"; isDanger = false;
        initialText = initial || "";
        handler = cb; mode = "input";
        loader.active = false; loader.active = true;
        forceFocus();
    }
    function openConfirm(title, body, okLabel, danger, cb) {
        titleText = title; bodyText = body; okText = okLabel || "确定";
        isDanger = !!danger; handler = cb; mode = "confirm";
        loader.active = false; loader.active = true;
    }
    function openNewAlbum(parentId) {
        parentAlbumId = parentId || 0;
        openInput("新建相簿", "新建相簿", function(t) {
            var id = library.createAlbum(t, dlg.parentAlbumId);
            if (id > 0) library.selectAlbum(id, t, false);
        });
    }
    function openNewFolder(parentId) {
        parentAlbumId = parentId || 0;
        openInput("新建相簿文件夹", "文件夹", function(t) {
            var id = library.createAlbumFolder(t, dlg.parentAlbumId);
            if (id > 0) library.albumModel.refresh();
        });
    }
    function openAddTag(ids) {
        targetIds = ids;
        openInput("为 " + ids.length + " 张照片添加标签", "", function(t) {
            library.addTag(dlg.targetIds, t);
        });
    }
    function openAdjustDate(ids) {
        targetIds = ids;
        mode = "date"; titleText = "调整显示日期"; okText = "应用日期"; isDanger = false;
        loader.active = false; loader.active = true;
    }
    function openMergePerson(sourceId) {
        sourcePersonId = sourceId;
        mode = "mergePerson"; titleText = "合并到其他人物"; okText = "合并"; isDanger = false;
        loader.active = false; loader.active = true;
    }
    function openSettings() {
        mode = "settings"; titleText = "设置与存储";
        loader.active = false; loader.active = true;
    }
    function forceFocus() {
        if (loader.item && loader.item.defaultFocusItem) loader.item.defaultFocusItem.forceActiveFocus();
    }

    component Btn: Button {
        property bool primary: false
        property bool danger: false
        implicitHeight: Math.max(32, Theme.fs(28))
        leftPadding: Theme.fs(14); rightPadding: Theme.fs(14)
        contentItem: Text {
            text: parent.text
            color: parent.primary || parent.danger ? "white" : Theme.textPrimary
            font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); font.bold: parent.primary
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 7
            color: parent.primary ? (parent.hovered ? Theme.accentHover : Theme.accent)
                                  : (parent.danger ? Theme.danger : (parent.hovered ? Theme.sidebarHover : Theme.segmentTrack))
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.scrim
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onClicked: dlg.close() }
    }

    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.round((dlg.mode === "settings" ? 540 : 430) * (1 + (Theme.fontScale - 1) * 0.5))
        radius: 14
        color: Theme.dialogBg
        border.color: Theme.cardBorder; border.width: 1
        height: contentCol.implicitHeight + 44

        ColumnLayout {
            id: contentCol
            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
            anchors.leftMargin: 24; anchors.rightMargin: 24; anchors.topMargin: 22
            spacing: 16

            Text {
                text: dlg.titleText
                color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(17); font.bold: true
                Layout.fillWidth: true
            }

            Loader {
                id: loader
                Layout.fillWidth: true
                Layout.preferredHeight: item ? item.implicitHeight : 0
                sourceComponent: {
                    if (dlg.mode === "input" || dlg.mode === "confirm") return simpleComp;
                    if (dlg.mode === "date") return dateComp;
                    if (dlg.mode === "mergePerson") return mergeComp;
                    if (dlg.mode === "settings") return settingsComp;
                    return null;
                }

                Component {
                    id: simpleComp
                    Item {
                        property Item defaultFocusItem: tf
                        implicitHeight: bodyTxt.visible ? bodyTxt.implicitHeight : (tf.visible ? tf.implicitHeight : 30)
                        height: implicitHeight
                        Text {
                            id: bodyTxt
                            visible: dlg.mode === "confirm"
                            text: dlg.bodyText
                            color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13)
                            wrapMode: Text.WordWrap
                            width: parent.width
                            lineHeight: 1.25
                        }
                        TextField {
                            id: tf
                            visible: dlg.mode === "input"
                            text: dlg.initialText
                            width: parent.width
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily; font.pixelSize: Theme.fs(14)
                            background: Rectangle { radius: 7; color: Theme.inputBg; border.color: tf.activeFocus ? Theme.accent : Theme.hairline; border.width: 1 }
                            Component.onCompleted: { forceActiveFocus(); selectAll(); }
                            Keys.onReturnPressed: okBtn.clicked()
                        }
                    }
                }

                Component {
                    id: dateComp
                    Item {
                        property alias yField: yIn
                        property alias mField: mIn
                        property alias dField: dIn
                        property alias hField: hIn
                        property alias minField: minIn
                        property Item defaultFocusItem: yIn
                        implicitHeight: grid.implicitHeight
                        height: implicitHeight
                        GridLayout {
                            id: grid
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            columns: 5; columnSpacing: 10; rowSpacing: 12
                            TextField { id: yIn; Layout.preferredWidth: Theme.fs(74); font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); placeholderText: "年"; color: Theme.textPrimary; background: Rectangle { color: Theme.inputBg; radius: 6; border.color: Theme.hairline } }
                            TextField { id: mIn; Layout.preferredWidth: Theme.fs(56); font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); placeholderText: "月"; color: Theme.textPrimary; background: Rectangle { color: Theme.inputBg; radius: 6; border.color: Theme.hairline } }
                            TextField { id: dIn; Layout.preferredWidth: Theme.fs(56); font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); placeholderText: "日"; color: Theme.textPrimary; background: Rectangle { color: Theme.inputBg; radius: 6; border.color: Theme.hairline } }
                            TextField { id: hIn; Layout.preferredWidth: Theme.fs(56); font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); placeholderText: "时"; color: Theme.textPrimary; background: Rectangle { color: Theme.inputBg; radius: 6; border.color: Theme.hairline } }
                            TextField { id: minIn; Layout.preferredWidth: Theme.fs(56); font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); placeholderText: "分"; color: Theme.textPrimary; background: Rectangle { color: Theme.inputBg; radius: 6; border.color: Theme.hairline } }
                            Text {
                                text: "从左到右依次填写：年、月、日、时、分。仅修改图库索引中的显示日期，不会修改原文件。"
                                color: Theme.textTertiary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11)
                                wrapMode: Text.WordWrap; Layout.columnSpan: 5; Layout.fillWidth: true
                            }
                            Component.onCompleted: {
                                var ids = dlg.targetIds;
                                if (ids && ids.length > 0) {
                                    var det = library.photoDetail(ids[0]);
                                    if (det && det.dateTaken) {
                                        var dt = new Date(det.dateTaken);
                                        yIn.text = dt.getFullYear(); mIn.text = dt.getMonth() + 1; dIn.text = dt.getDate();
                                        hIn.text = dt.getHours(); minIn.text = dt.getMinutes();
                                    }
                                }
                            }
                        }
                    }
                }

                Component {
                    id: mergeComp
                    Item {
                        id: mergeRoot
                        property int chosenTarget: 0
                        implicitHeight: mCol.implicitHeight
                        height: implicitHeight
                        ColumnLayout {
                            id: mCol
                            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                            spacing: 10
                            Text { text: "将该人物的所有照片合并到以下人物："; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12) }
                            ListView {
                                Layout.fillWidth: true; Layout.preferredHeight: Math.min(210, library.personModel.rowCount() * Math.max(30, Theme.fs(26)))
                                model: library.personModel
                                clip: true
                                spacing: 2
                                delegate: Rectangle {
                                    required property int itemId
                                    required property string name
                                    required property int photoCount
                                    width: ListView.view.width; height: Math.max(30, Theme.fs(26)); radius: 6
                                    visible: itemId !== dlg.sourcePersonId
                                    color: mergeRoot.chosenTarget === itemId ? Theme.accentSoft : "transparent"
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: 10
                                        text: (name.length > 0 ? name : "未命名人物") + "（" + photoCount + " 张）"
                                        color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13)
                                    }
                                    MouseArea { anchors.fill: parent; onClicked: mergeRoot.chosenTarget = itemId }
                                }
                            }
                        }
                    }
                }

                Component {
                    id: settingsComp
                    ColumnLayout {
                        width: parent.width; spacing: 12
                        property Item defaultFocusItem: null
                        Rectangle {
                            Layout.fillWidth: true
                            height: fontCardCol.implicitHeight + 30
                            color: Theme.cardBg; radius: 8; border.color: Theme.cardBorder
                            ColumnLayout {
                                id: fontCardCol
                                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                                anchors.margins: 12
                                spacing: 10
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text { text: "界面字体大小"; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); font.bold: true; Layout.fillWidth: true }
                                    Text { text: Math.round(library.fontScale * 100) + "%"; color: Theme.accent; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); font.bold: true }
                                }
                                RowLayout {
                                    Layout.fillWidth: true; spacing: 6
                                    Repeater {
                                        model: [
                                            {"t": "紧凑", "v": 0.85},
                                            {"t": "标准", "v": 1.0},
                                            {"t": "舒适", "v": 1.15},
                                            {"t": "较大", "v": 1.3},
                                            {"t": "特大", "v": 1.5}
                                        ]
                                        delegate: Rectangle {
                                            required property var modelData
                                            Layout.fillWidth: true
                                            height: Math.max(28, Theme.fs(24)); radius: 6
                                            property bool active: Math.abs(library.fontScale - modelData.v) < 0.02
                                            color: active ? Theme.accent : (sPresetMa.containsMouse ? Theme.sidebarHover : Theme.segmentTrack)
                                            Text { anchors.centerIn: parent; text: modelData.t; color: parent.active ? "white" : Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11) }
                                            MouseArea { id: sPresetMa; anchors.fill: parent; hoverEnabled: true; onClicked: library.setFontScale(modelData.v) }
                                        }
                                    }
                                }
                                Slider {
                                    id: sFontSlider
                                    Layout.fillWidth: true
                                    from: 0.8; to: 1.5; stepSize: 0.05
                                    Binding on value { value: library.fontScale; when: !sFontSlider.pressed }
                                    onMoved: library.setFontScale(Math.round(value * 100) / 100)
                                }
                                Text {
                                    text: "实时生效并自动保存。快捷键：Ctrl + 加号 / 减号 缩放，Ctrl + 0 恢复默认（115%）。"
                                    color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11)
                                    wrapMode: Text.WordWrap; Layout.fillWidth: true
                                }
                            }
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            height: stCol.implicitHeight + 24
                            color: Theme.cardBg; radius: 8; border.color: Theme.cardBorder
                            ColumnLayout {
                                id: stCol
                                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                                anchors.margins: 12
                                spacing: 8
                                Text { text: "数据目录（索引、缩略图缓存）：\n" + library.dataDir; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12); wrapMode: Text.WrapAnywhere; Layout.fillWidth: true }
                                Text { text: "软件图库目录（可选迁移存放位置）：\n" + library.libraryDir; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12); wrapMode: Text.WrapAnywhere; Layout.fillWidth: true }
                                Text {
                                    visible: library.isPortableFallback
                                    text: "注意：当前 exe 所在目录不可写，数据已自动回退到上述用户目录。"
                                    color: Theme.danger; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12); wrapMode: Text.WordWrap; Layout.fillWidth: true
                                }
                            }
                        }
                        CheckBox {
                            text: "显示完全重复的原始文件（默认按哈希合并显示 1 张）"
                            checked: library.showDuplicates
                            onToggled: library.setShowDuplicates(checked)
                            contentItem: Text { text: parent.text; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12); leftPadding: 4 }
                        }
                        RowLayout {
                            spacing: 8
                            Btn { text: "生成示例照片体验"; onClicked: { library.generateDemoPhotos(); dlg.close(); } }
                            Btn { text: "清除位置丢失记录"; onClicked: { library.cleanMissingFromIndex(); dlg.close(); } }
                            Btn { text: "打开图库目录"; onClicked: library.openWithSystem(library.libraryDir) }
                        }
                        Text {
                            text: "安全承诺：所有照片原文件默认保留在本地原地，不上传云端；删除操作默认只移除索引，物理删除必须二次确认并走 Windows 回收站。"
                            color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12); wrapMode: Text.WordWrap; Layout.fillWidth: true
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Btn { text: dlg.mode === "settings" ? "关闭" : "取消"; onClicked: dlg.close() }
                Btn {
                    id: okBtn
                    objectName: "dialogOkButton"
                    visible: dlg.mode !== "settings"
                    primary: !dlg.isDanger
                    danger: dlg.isDanger
                    text: dlg.okText
                    onClicked: {
                        if (dlg.mode === "input") {
                            var tfItem = loader.item && loader.item.defaultFocusItem ? loader.item.defaultFocusItem : null;
                            var val = tfItem ? tfItem.text : "";
                            var cb = dlg.handler;
                            dlg.close();
                            if (cb && val.trim().length > 0) cb(val.trim());
                        } else if (dlg.mode === "confirm") {
                            var cb2 = dlg.handler;
                            dlg.close();
                            if (cb2) cb2();
                        } else if (dlg.mode === "date") {
                            var it = loader.item;
                            if (it) {
                                var y = parseInt(it.yField.text), m = parseInt(it.mField.text), d = parseInt(it.dField.text);
                                var hh = parseInt(it.hField.text), mm = parseInt(it.minField.text);
                                if (!isNaN(y) && !isNaN(m) && !isNaN(d) && m >= 1 && m <= 12 && d >= 1 && d <= 31) {
                                    var dt = new Date(y, m - 1, d, isNaN(hh) ? 12 : hh, isNaN(mm) ? 0 : mm);
                                    library.adjustDate(dlg.targetIds, dt.getTime());
                                }
                            }
                            dlg.close();
                        } else if (dlg.mode === "mergePerson") {
                            var targetId = loader.item ? loader.item.chosenTarget : 0;
                            dlg.close();
                            if (targetId > 0) library.mergePersons(targetId, dlg.sourcePersonId);
                        }
                    }
                }
            }
        }
    }
}
