import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    property int photoId: 0
    property var win
    property var detail: ({})
    signal closeRequested()

    function reload() {
        detail = photoId > 0 ? library.photoDetail(photoId) : ({});
    }
    onPhotoIdChanged: reload()
    Component.onCompleted: reload()

    Flickable {
        anchors.fill: parent
        anchors.margins: 14
        clip: true
        contentWidth: width
        contentHeight: col.height + 20
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        Column {
            id: col
            width: parent.width - 10
            spacing: 12

            Item {
                width: parent.width
                visible: root.photoId <= 0
                height: 200
                Column {
                    anchors.centerIn: parent; spacing: 10
                    IconGlyph { name: "info"; color: Theme.textTertiary; width: 36; height: 36; anchors.horizontalCenter: parent.horizontalCenter }
                    Text {
                        text: "选择照片查看详细信息"
                        color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13)
                        anchors.horizontalCenter: parent.horizontalCenter
                    }
                }
            }

            Column {
                width: parent.width
                spacing: 12
                visible: root.photoId > 0 && detail && detail.photoId > 0

                Rectangle {
                    width: parent.width
                    height: 170
                    radius: 10
                    color: Theme.cardBg
                    clip: true
                    Image {
                        anchors.fill: parent
                        anchors.margins: 4
                        source: root.photoId > 0 ? ("image://photo/" + root.photoId + "?s=520") : ""
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                    }
                }

                Column {
                    width: parent.width; spacing: 3
                    Text {
                        width: parent.width
                        text: detail.fileName || ""
                        color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(14); font.bold: true
                        wrapMode: Text.WrapAnywhere
                    }
                    Text {
                        text: (detail.dateText || "") + (detail.dateCustom ? "（自定义）" : "")
                        color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12)
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Theme.divider }

                GridLayout {
                    width: parent.width
                    columns: 2
                    columnSpacing: 10
                    rowSpacing: 7

                    Text { text: "尺寸"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12) }
                    Text {
                        Layout.fillWidth: true
                        text: (detail.width > 0 ? detail.width + " × " + detail.height : "—") + (detail.sizeText ? "  ·  " + detail.sizeText : "")
                        color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12)
                        horizontalAlignment: Text.AlignRight; wrapMode: Text.WordWrap
                    }

                    Text { text: "格式"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12) }
                    Text { Layout.fillWidth: true; text: detail.extUpper || ""; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12); horizontalAlignment: Text.AlignRight }

                    Text { text: "相机"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12); visible: !!(detail.cameraMake || detail.cameraModel) }
                    Text {
                        Layout.fillWidth: true
                        visible: !!(detail.cameraMake || detail.cameraModel)
                        text: ((detail.cameraMake || "") + " " + (detail.cameraModel || "")).trim()
                        color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12)
                        horizontalAlignment: Text.AlignRight; wrapMode: Text.WordWrap
                    }

                    Text { text: "镜头"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12); visible: !!(detail.lens && detail.lens.length > 0) }
                    Text {
                        Layout.fillWidth: true; visible: !!(detail.lens && detail.lens.length > 0)
                        text: detail.lens || ""; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12)
                        horizontalAlignment: Text.AlignRight; wrapMode: Text.WordWrap
                    }

                    Text { text: "曝光参数"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12); visible: detail.focal > 0 || detail.aperture > 0 || detail.iso > 0 }
                    Text {
                        Layout.fillWidth: true
                        visible: detail.focal > 0 || detail.aperture > 0 || detail.iso > 0
                        text: {
                            var parts = [];
                            if (detail.focal > 0) parts.push(Math.round(detail.focal) + " mm");
                            if (detail.aperture > 0) parts.push("f/" + detail.aperture);
                            if (detail.shutter && detail.shutter.length) parts.push(detail.shutter);
                            if (detail.iso > 0) parts.push("ISO " + detail.iso);
                            return parts.join("  ");
                        }
                        color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12)
                        horizontalAlignment: Text.AlignRight; wrapMode: Text.WordWrap
                    }
                }

                Rectangle { width: parent.width; height: 1; color: Theme.divider }

                // Albums membership
                Column {
                    width: parent.width; spacing: 6
                    Text { text: "所属相簿"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11); font.bold: true }
                    Flow {
                        width: parent.width; spacing: 6
                        Repeater {
                            model: detail.albums ? detail.albums : []
                            delegate: Rectangle {
                                required property var modelData
                                width: chipTxt.implicitWidth + 20; height: chipTxt.implicitHeight + 10; radius: height / 2
                                color: chipMa.containsMouse ? Theme.accent : Theme.accentSoft
                                Text {
                                    id: chipTxt; anchors.centerIn: parent
                                    text: modelData.name
                                    color: chipMa.containsMouse ? "white" : Theme.accent
                                    font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11)
                                }
                                MouseArea {
                                    id: chipMa; anchors.fill: parent; hoverEnabled: true
                                    onClicked: library.selectAlbum(modelData.id, modelData.name, false)
                                }
                            }
                        }
                    }
                }

                // Tags membership with remove x
                Column {
                    width: parent.width; spacing: 6
                    Text { text: "标签"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11); font.bold: true }
                    Flow {
                        width: parent.width; spacing: 6
                        Repeater {
                            model: detail.tags ? detail.tags : []
                            delegate: Rectangle {
                                required property var modelData
                                width: tRow.implicitWidth + 16; height: tRow.implicitHeight + 10; radius: height / 2
                                color: Theme.cardBg
                                border.color: Theme.cardBorder; border.width: 1
                                Row {
                                    id: tRow; anchors.centerIn: parent; spacing: 5
                                    Text { text: modelData; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11); anchors.verticalCenter: parent.verticalCenter }
                                    Text { text: "×"; color: Theme.textTertiary; font.pixelSize: Theme.fs(12); anchors.verticalCenter: parent.verticalCenter }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: {
                                        library.removeTagByName([root.photoId], modelData);
                                        root.reload();
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        width: parent.width; height: Math.max(28, Theme.fs(24)); radius: 6
                        color: Theme.inputBg
                        border.color: tagInput.activeFocus ? Theme.accent : Theme.hairline; border.width: 1
                        TextInput {
                            id: tagInput
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                            color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12)
                            verticalAlignment: TextInput.AlignVCenter
                            Text { anchors.verticalCenter: parent.verticalCenter; text: "输入标签后回车添加…"; color: Theme.textTertiary; font.pixelSize: Theme.fs(11); visible: !tagInput.text }
                            onAccepted: {
                                if (tagInput.text.trim().length > 0) {
                                    library.addTag([root.photoId], tagInput.text.trim());
                                    tagInput.text = "";
                                    root.reload();
                                }
                            }
                        }
                    }
                }

                // File path
                Column {
                    width: parent.width; spacing: 6
                    Text { text: "文件位置"; color: Theme.textSecondary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11); font.bold: true }
                    Text {
                        width: parent.width
                        text: detail.path || ""
                        color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11)
                        wrapMode: Text.WrapAnywhere
                    }
                    Row {
                        width: parent.width; spacing: 8
                        Rectangle {
                            width: (parent.width - 8) / 2; height: Math.max(28, Theme.fs(24)); radius: 6
                            color: revMa.containsMouse ? Theme.sidebarHover : Theme.segmentTrack
                            Text { anchors.centerIn: parent; text: "资源管理器"; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11) }
                            MouseArea { id: revMa; anchors.fill: parent; hoverEnabled: true; onClicked: library.revealInExplorer(detail.path) }
                        }
                        Rectangle {
                            width: (parent.width - 8) / 2; height: Math.max(28, Theme.fs(24)); radius: 6
                            color: opMa.containsMouse ? Theme.sidebarHover : Theme.segmentTrack
                            Text { anchors.centerIn: parent; text: "默认程序打开"; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11) }
                            MouseArea { id: opMa; anchors.fill: parent; hoverEnabled: true; onClicked: library.openWithSystem(detail.path) }
                        }
                    }
                }
            }
        }
    }
}
