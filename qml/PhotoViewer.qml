import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: viewer
    property var win
    property var photoIds: []
    property int currentIndex: 0
    property var currentPhoto: null
    property bool fitMode: true
    property real userScale: 1.0
    property real panX: 0
    property real panY: 0
    property bool showInfo: false
    signal closed()

    color: "#f2101012"
    focus: true

    function refreshDetail() {
        if (currentIndex >= 0 && currentIndex < photoIds.length) {
            currentPhoto = library.photoDetail(photoIds[currentIndex]);
        } else {
            currentPhoto = null;
        }
    }

    onCurrentIndexChanged: {
        fitMode = true; userScale = 1.0; panX = 0; panY = 0;
        refreshDetail();
        filmStrip.positionViewAtIndex(currentIndex, ListView.Contain);
    }
    onPhotoIdsChanged: refreshDetail()
    onVisibleChanged: if (visible) forceActiveFocus()

    function step(delta) {
        var n = currentIndex + delta;
        if (n >= 0 && n < photoIds.length) currentIndex = n;
    }

    Keys.onPressed: function(event) {
        if (event.key === Qt.Key_Escape) { viewer.closed(); event.accepted = true; }
        else if (event.key === Qt.Key_Left) { viewer.step(-1); event.accepted = true; }
        else if (event.key === Qt.Key_Right) { viewer.step(1); event.accepted = true; }
    }

    // Central image stage
    Item {
        id: stage
        anchors.fill: parent
        anchors.leftMargin: 20
        anchors.rightMargin: viewer.showInfo ? 310 : 20
        anchors.topMargin: 84
        anchors.bottomMargin: 112
        clip: true

        property int srcW: viewImg.sourceSize.width > 0 ? viewImg.sourceSize.width : (currentPhoto && currentPhoto.width > 0 ? currentPhoto.width : 800)
        property int srcH: viewImg.sourceSize.height > 0 ? viewImg.sourceSize.height : (currentPhoto && currentPhoto.height > 0 ? currentPhoto.height : 600)
        property real fitScale: Math.min(width / Math.max(1, srcW), height / Math.max(1, srcH))
        property real totalScale: (fitMode ? fitScale : 1.0) * userScale

        // Standard / RAW / HEIC static viewer image
        Image {
            id: viewImg
            visible: !currentPhoto || !currentPhoto.isGif
            width: Math.max(1, stage.srcW * stage.totalScale)
            height: Math.max(1, stage.srcH * stage.totalScale)
            x: (stage.width - width) / 2 + viewer.panX
            y: (stage.height - height) / 2 + viewer.panY
            fillMode: Image.PreserveAspectFit
            smooth: userScale < 1.0
            asynchronous: true
            cache: false
            source: currentPhoto && currentPhoto.photoId
                    ? ("image://photo/full/" + currentPhoto.photoId + "?s=" + (viewer.fitMode ? 2560 : 0) + "&i=" + viewer.currentIndex) : ""
        }

        AnimatedImage {
            visible: !!(currentPhoto && currentPhoto.isGif)
            anchors.centerIn: parent
            width: Math.min(parent.width, parent.height * 1.5) * viewer.userScale
            height: width / (viewer.currentPhoto && viewer.currentPhoto.width > 0 && viewer.currentPhoto.height > 0 ? viewer.currentPhoto.width / viewer.currentPhoto.height : 1.5)
            fillMode: Image.PreserveAspectFit
            playing: viewer.visible
            source: (currentPhoto && currentPhoto.isGif) ? currentPhoto.fileUrl : ""
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            property real lastX: 0
            property real lastY: 0
            cursorShape: viewer.fitMode && viewer.userScale <= 1.01 ? Qt.ArrowCursor : Qt.ClosedHandCursor
            onPressed: function(m) { lastX = m.x; lastY = m.y; }
            onPositionChanged: function(m) {
                if (pressed) {
                    viewer.panX += (m.x - lastX);
                    viewer.panY += (m.y - lastY);
                    lastX = m.x; lastY = m.y;
                }
            }
            onDoubleClicked: function(m) {
                if (!viewer.fitMode || viewer.userScale !== 1.0) {
                    viewer.fitMode = true; viewer.userScale = 1.0; viewer.panX = 0; viewer.panY = 0;
                } else {
                    viewer.fitMode = false; viewer.userScale = 1.0; viewer.panX = 0; viewer.panY = 0;
                }
            }
            onWheel: function(w) {
                var factor = w.angleDelta.y > 0 ? 1.15 : (1 / 1.15);
                viewer.userScale = Math.max(0.25, Math.min(20, viewer.userScale * factor));
            }
        }
    }

    // Prev / Next floating buttons
    Rectangle {
        visible: viewer.currentIndex > 0
        width: 42; height: 42; radius: 21
        anchors.left: parent.left; anchors.leftMargin: 22
        anchors.verticalCenter: parent.verticalCenter
        color: prevMa.containsMouse ? "#cc3a3a40" : "#99252528"
        IconGlyph { name: "chevronL"; color: "white"; anchors.centerIn: parent }
        MouseArea { id: prevMa; anchors.fill: parent; hoverEnabled: true; onClicked: viewer.step(-1) }
    }
    Rectangle {
        visible: viewer.currentIndex >= 0 && viewer.currentIndex < viewer.photoIds.length - 1
        width: 42; height: 42; radius: 21
        anchors.right: parent.right; anchors.rightMargin: viewer.showInfo ? 328 : 22
        anchors.verticalCenter: parent.verticalCenter
        color: nextMa.containsMouse ? "#cc3a3a40" : "#99252528"
        IconGlyph { name: "chevronR"; color: "white"; anchors.centerIn: parent }
        MouseArea { id: nextMa; anchors.fill: parent; hoverEnabled: true; onClicked: viewer.step(1) }
    }

    // Top floating macOS style glass bar
    Rectangle {
        anchors.top: parent.top; anchors.topMargin: 14
        anchors.left: parent.left; anchors.leftMargin: 16
        anchors.right: parent.right; anchors.rightMargin: 16
        height: Math.max(56, Theme.fs(48))
        radius: 12
        color: "#e626262a"
        border.color: "#22ffffff"; border.width: 1

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12; anchors.rightMargin: 12
            spacing: 10

            Rectangle {
                width: vwBackTxt.implicitWidth + 32; height: Math.max(34, Theme.fs(29)); radius: 7; color: backMa.containsMouse ? "#3d3d44" : "#33333a"
                Row {
                    anchors.centerIn: parent; spacing: 2
                    IconGlyph { name: "chevronL"; color: "white"; width: 15; height: 15; anchors.verticalCenter: parent.verticalCenter }
                    Text { id: vwBackTxt; text: "返回"; color: "white"; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); anchors.verticalCenter: parent.verticalCenter }
                }
                MouseArea { id: backMa; anchors.fill: parent; hoverEnabled: true; onClicked: viewer.closed() }
            }

            ColumnLayout {
                Layout.fillWidth: true; spacing: 1
                Text {
                    text: viewer.currentPhoto ? viewer.currentPhoto.fileName : ""
                    color: "white"; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(14); font.bold: true
                    elide: Text.ElideRight; Layout.fillWidth: true
                }
                Text {
                    text: viewer.currentPhoto ? (viewer.currentPhoto.dateText + "  ·  " + viewer.currentPhoto.sizeText) : ""
                    color: "#a9a9b2"; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(11)
                    elide: Text.ElideRight; Layout.fillWidth: true
                }
            }

            Rectangle {
                width: fitBtnTxt.implicitWidth + 24; height: Math.max(32, Theme.fs(27)); radius: 7
                color: fitBtnMa.containsMouse ? "#3d3d44" : "#33333a"
                Text {
                    id: fitBtnTxt
                    anchors.centerIn: parent
                    text: viewer.fitMode ? "1:1 原图" : "适应窗口"
                    color: "white"; font.pixelSize: Theme.fs(12); font.family: Theme.fontFamily
                }
                MouseArea {
                    id: fitBtnMa; anchors.fill: parent; hoverEnabled: true
                    onClicked: {
                        viewer.fitMode = !viewer.fitMode;
                        viewer.userScale = 1.0; viewer.panX = 0; viewer.panY = 0;
                    }
                }
            }

            Text {
                text: viewer.currentIndex >= 0 && viewer.photoIds.length > 0 ? (viewer.currentIndex + 1) + " / " + viewer.photoIds.length : ""
                color: "#d0d0d8"; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(12)
            }

            Rectangle {
                width: Math.max(36, Theme.fs(30)); height: Math.max(32, Theme.fs(27)); radius: 7
                color: heartMa.containsMouse ? "#3d3d44" : "#33333a"
                IconGlyph {
                    name: (viewer.currentPhoto && viewer.currentPhoto.isFavorite) ? "heartFill" : "heart"
                    color: (viewer.currentPhoto && viewer.currentPhoto.isFavorite) ? Theme.favoriteRed : "white"
                    anchors.centerIn: parent
                }
                MouseArea {
                    id: heartMa; anchors.fill: parent; hoverEnabled: true
                    onClicked: {
                        if (viewer.currentPhoto) {
                            library.setFavorite([viewer.currentPhoto.photoId], !viewer.currentPhoto.isFavorite);
                            viewer.refreshDetail();
                        }
                    }
                }
            }

            Rectangle {
                width: Math.max(36, Theme.fs(30)); height: Math.max(32, Theme.fs(27)); radius: 7
                color: moreMa.containsMouse ? "#3d3d44" : "#33333a"
                Text { anchors.centerIn: parent; text: "•••"; color: "white"; font.pixelSize: Theme.fs(14) }
                MouseArea {
                    id: moreMa; anchors.fill: parent; hoverEnabled: true
                    onClicked: if (viewer.currentPhoto) viewer.win.openPhotoContextMenu(viewer.currentPhoto, this, width / 2, height + 4)
                }
            }

            Rectangle {
                width: Math.max(36, Theme.fs(30)); height: Math.max(32, Theme.fs(27)); radius: 7
                color: viewer.showInfo ? "#3d75d0" : (infoBtnMa.containsMouse ? "#3d3d44" : "#33333a")
                IconGlyph { name: "info"; color: "white"; anchors.centerIn: parent }
                MouseArea { id: infoBtnMa; anchors.fill: parent; hoverEnabled: true; onClicked: viewer.showInfo = !viewer.showInfo }
            }
        }
    }

    // Bottom filmstrip
    Rectangle {
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        height: 92
        color: "#ee1a1a1e"

        ListView {
            id: filmStrip
            anchors.fill: parent
            anchors.topMargin: 10
            anchors.leftMargin: 30; anchors.rightMargin: 30
            orientation: ListView.Horizontal
            spacing: 6
            clip: true
            model: viewer.photoIds
            highlightFollowsCurrentItem: false
            cacheBuffer: 1000

            delegate: Item {
                required property var modelData
                required property int index
                width: 68; height: 68
                Rectangle {
                    anchors.fill: parent
                    radius: 6
                    color: index === viewer.currentIndex ? Theme.accent : "transparent"
                }
                Image {
                    anchors.fill: parent; anchors.margins: index === viewer.currentIndex ? 3 : 2
                    source: "image://photo/" + modelData + "?s=110"
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    clip: true
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: { viewer.currentIndex = index; viewer.forceActiveFocus(); }
                }
            }
        }
    }

    // Optional right-hand info overlay inside viewer
    Rectangle {
        visible: viewer.showInfo
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.right: parent.right; anchors.topMargin: 0
        width: 290
        color: "#f026262a"
        border.color: "#2c2c32"

        InspectorContent {
            anchors.fill: parent
            anchors.topMargin: 80
            photoId: viewer.currentPhoto ? viewer.currentPhoto.photoId : 0
            win: viewer.win
            onCloseRequested: viewer.showInfo = false
        }
    }
}
