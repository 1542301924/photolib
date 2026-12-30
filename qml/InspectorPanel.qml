import QtQuick

Rectangle {
    id: panel
    property var win
    property int photoId: 0
    width: 280
    color: Theme.sidebarBg

    Rectangle {
        anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom
        width: 1; color: Theme.hairline
    }

    Row {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.topMargin: 12; anchors.leftMargin: 14
        spacing: 6
        Text { text: "信息"; color: Theme.textPrimary; font.family: Theme.fontFamily; font.pixelSize: Theme.fs(13); font.bold: true; anchors.verticalCenter: parent.verticalCenter }
    }

    InspectorContent {
        anchors.top: parent.top; anchors.topMargin: 36
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        photoId: panel.photoId
        win: panel.win
    }
}
