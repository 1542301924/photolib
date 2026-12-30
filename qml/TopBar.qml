import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: bar
    property var win
    height: Math.max(64, Theme.fs(56))
    color: Theme.toolbarBg

    Rectangle {
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        height: 1; color: Theme.divider
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 12
        spacing: 8

        // Left: back button + title
        RowLayout {
            spacing: 8
            Layout.minimumWidth: 96
            Layout.preferredWidth: 170
            Layout.maximumWidth: 300
            Layout.fillWidth: true

            Rectangle {
                visible: library.hasDrill
                width: backLbl.implicitWidth + 34; height: Math.max(30, Theme.fs(26)); radius: 7
                color: backMa.containsMouse ? Theme.sidebarHover : Theme.segmentTrack
                Row {
                    anchors.centerIn: parent; spacing: 0
                    IconGlyph { name: "chevronL"; color: Theme.textPrimary; width: 15; height: 15; anchors.verticalCenter: parent.verticalCenter }
                    Text { id: backLbl; text: "返回"; color: Theme.textPrimary; font.pixelSize: Theme.fs(13); anchors.verticalCenter: parent.verticalCenter }
                }
                MouseArea { id: backMa; anchors.fill: parent; hoverEnabled: true; onClicked: library.popDrill() }
            }

            ColumnLayout {
                spacing: 1
                Layout.fillWidth: true
                Text {
                    text: library.drillLabel
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fs(21)
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    text: library.currentFilterCount + " 张照片"
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fs(12)
                }
            }
        }

        // Center: macOS segmented control
        Item {
            id: segRoot
            Layout.preferredWidth: segFixedW
            Layout.minimumWidth: segFixedW
            Layout.maximumWidth: segFixedW
            property real segFixedW: Math.min(262, Math.max(226, Theme.fs(192)))
            height: Math.max(32, Theme.fs(28))
            property var labels: ["年", "月", "日", "全部照片"]
            function segX(i) { return [0.0, 0.16, 0.32, 0.48][i] * width; }
            function segW(i) { return [0.16, 0.16, 0.16, 0.52][i] * width; }

            Rectangle {
                anchors.fill: parent
                radius: 8
                color: Theme.segmentTrack
            }
            Rectangle {
                id: segThumb
                width: segRoot.segW(library.timeGrouping) - 4
                height: parent.height - 6
                y: 3
                x: 2 + segRoot.segX(library.timeGrouping)
                radius: 6
                color: Theme.segmentThumb
                border.color: Theme.dark ? "#66ffffff" : "#12000000"
                border.width: 1
                Behavior on x { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
            }
            Repeater {
                model: segRoot.labels
                Item {
                    x: segRoot.segX(index)
                    width: segRoot.segW(index)
                    height: segRoot.height
                    Text {
                        anchors.centerIn: parent
                        text: modelData
                        color: library.timeGrouping === index ? Theme.textPrimary : Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fs(13)
                        font.bold: library.timeGrouping === index
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (library.hasDrill && index !== library.timeGrouping) {
                                // Switching grouping from drill preserves current date filter or clears to global?
                                // Keep current filter so switching to "全部照片" from an album works naturally
                            }
                            library.setTimeGrouping(index)
                        }
                    }
                }
            }
        }

        // Right: search, slider, inspector toggle
        Rectangle {
            Layout.preferredWidth: 148
            Layout.minimumWidth: 148
            Layout.maximumWidth: 148
            Layout.preferredHeight: Math.max(32, Theme.fs(27))
            radius: 8
            color: Theme.inputBg
            border.color: searchInput.activeFocus ? Theme.accent : Theme.hairline
            border.width: 1
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 9
                anchors.rightMargin: 6
                spacing: 6
                IconGlyph { name: "search"; color: Theme.textSecondary; width: 15; height: 15 }
                TextInput {
                    id: searchInput
                    Layout.fillWidth: true
                    color: Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fs(13)
                    clip: true
                    verticalAlignment: TextInput.AlignVCenter
                    Text {
                        anchors.fill: parent
                        verticalAlignment: Text.AlignVCenter
                        text: "搜索文件名、标签"
                        color: Theme.textTertiary
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fs(12)
                        visible: !parent.text && !parent.activeFocus
                    }
                    onTextChanged: library.setSearchText(text)
                }
                Item {
                    visible: searchInput.text.length > 0
                    width: 16; height: 16
                    IconGlyph { name: "close"; color: Theme.textSecondary; width: 13; height: 13; anchors.centerIn: parent }
                    MouseArea { anchors.fill: parent; onClicked: { searchInput.text = ""; } }
                }
            }
        }

        Rectangle {
            Layout.preferredWidth: 96
            Layout.minimumWidth: 96
            Layout.maximumWidth: 96
            Layout.preferredHeight: Math.max(32, Theme.fs(27))
            radius: 8
            color: "transparent"
            RowLayout {
                anchors.fill: parent
                spacing: 8
                IconGlyph { name: "photo"; color: Theme.textSecondary; width: 14; height: 14 }
                Slider {
                    id: zoomSlider
                    Layout.fillWidth: true
                    from: 96; to: 340
                    stepSize: 2
                    Binding on value { value: library.thumbnailSize; when: !zoomSlider.pressed }
                    onMoved: library.thumbnailSize = value
                    background: Rectangle {
                        x: zoomSlider.leftPadding
                        y: zoomSlider.topPadding + zoomSlider.availableHeight / 2 - height / 2
                        width: zoomSlider.availableWidth; height: 4; radius: 2
                        color: Theme.segmentTrack
                        Rectangle { width: zoomSlider.visualPosition * parent.width; height: parent.height; radius: 2; color: Theme.accent }
                    }
                    handle: Rectangle {
                        x: zoomSlider.leftPadding + zoomSlider.visualPosition * (zoomSlider.availableWidth - width)
                        y: zoomSlider.topPadding + zoomSlider.availableHeight / 2 - height / 2
                        width: 18; height: 18; radius: 9
                        color: Theme.segmentThumb
                        border.color: Theme.hairline; border.width: 1
                    }
                }
                IconGlyph { name: "zoom"; color: Theme.textSecondary; width: 17; height: 17 }
            }
        }

        // Font size quick control (Aa)
        Rectangle {
            id: fontBtnRect
            Layout.preferredWidth: Math.max(82, Theme.fs(68))
            Layout.minimumWidth: Math.max(82, Theme.fs(68))
            Layout.maximumWidth: Math.max(82, Theme.fs(68))
            Layout.preferredHeight: Math.max(32, Theme.fs(27))
            radius: 8
            color: fontPopup.opened ? Theme.accentSoft : (fontBtnMa.containsMouse ? Theme.sidebarHover : "transparent")
            Row {
                anchors.centerIn: parent
                spacing: 4
                Text {
                    text: "Aa"
                    color: fontPopup.opened ? Theme.accent : Theme.textPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fs(14)
                    font.bold: true
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: Math.round(library.fontScale * 100) + "%"
                    color: Theme.textSecondary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fs(11)
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
            MouseArea {
                id: fontBtnMa
                anchors.fill: parent; hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: fontPopup.opened ? fontPopup.close() : fontPopup.open()
            }
            Popup {
                id: fontPopup
                objectName: "fontSizePopup"
                y: parent.height + 8
                x: {
                    var bx = fontBtnRect.mapToItem(null, 0, 0).x;
                    var maxX = (win && win.width ? win.width : 1380) - width - 20 - bx;
                    return Math.min(-60, maxX);
                }
                width: Math.max(280, Theme.fs(236))
                padding: 14
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                background: Rectangle {
                    radius: 12
                    color: Theme.dialogBg
                    border.color: Theme.cardBorder; border.width: 1
                }
                contentItem: ColumnLayout {
                    spacing: 12
                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "界面字体大小"; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); font.bold: true; Layout.fillWidth: true }
                        Text { text: Math.round(library.fontScale * 100) + "%"; color: Theme.accent; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12); font.bold: true }
                    }
                    Slider {
                        id: fontScaleSlider
                        Layout.fillWidth: true
                        from: 0.8; to: 1.5; stepSize: 0.05
                        Binding on value { value: library.fontScale; when: !fontScaleSlider.pressed }
                        onMoved: library.setFontScale(Math.round(value * 100) / 100)
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: 3; rowSpacing: 6; columnSpacing: 6
                        Repeater {
                            model: [
                                {"t": "紧凑 85%", "v": 0.85},
                                {"t": "标准 100%", "v": 1.0},
                                {"t": "舒适 115%", "v": 1.15},
                                {"t": "较大 130%", "v": 1.3},
                                {"t": "特大 150%", "v": 1.5}
                            ]
                            delegate: Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                height: Math.max(28, Theme.fs(24)); radius: 6
                                property bool active: Math.abs(library.fontScale - modelData.v) < 0.02
                                color: active ? Theme.accent : (fPresetMa.containsMouse ? Theme.sidebarHover : Theme.segmentTrack)
                                Text { anchors.centerIn: parent; text: modelData.t; color: parent.active ? "white" : Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11) }
                                MouseArea { id: fPresetMa; anchors.fill: parent; hoverEnabled: true; onClicked: library.setFontScale(modelData.v) }
                            }
                        }
                    }
                    Text {
                        text: "实时生效并自动保存。快捷键：Ctrl + 加号 / 减号 缩放，Ctrl + 0 恢复默认。"
                        color: Theme.textTertiary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11)
                        wrapMode: Text.WordWrap; Layout.fillWidth: true
                    }
                }
            }
        }

        Rectangle {
            Layout.preferredWidth: 32
            Layout.minimumWidth: 32
            Layout.maximumWidth: 32
            Layout.preferredHeight: Math.max(32, Theme.fs(27))
            radius: 7
            color: (win && win.inspectorVisible) ? Theme.accentSoft : (infoMa.containsMouse ? Theme.sidebarHover : "transparent")
            IconGlyph { name: "info"; color: (win && win.inspectorVisible) ? Theme.accent : Theme.textSecondary; anchors.centerIn: parent; width: 19; height: 19 }
            MouseArea {
                id: infoMa
                anchors.fill: parent; hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: if (win) win.inspectorVisible = !win.inspectorVisible
            }
        }
    }
}
