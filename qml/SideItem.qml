import QtQuick

Rectangle {
    id: item
    property string iconName: "photo"
    property string label: ""
    property int count: -1
    property bool selected: false
    property color iconTint: selected ? Theme.accent : Theme.textSecondary
    property string avatarUrl: ""
    property bool showDot: false

    signal clicked()

    height: Math.max(30, Theme.fs(26))
    radius: 6
    color: selected ? Theme.sidebarSelected : (ma.containsMouse ? Theme.sidebarHover : "transparent")

    Row {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 9

        Item {
            width: 18
            height: 18
            anchors.verticalCenter: parent.verticalCenter
            IconGlyph {
                anchors.centerIn: parent
                width: 17; height: 17
                name: item.iconName
                color: item.iconTint
                visible: item.avatarUrl.length === 0
            }
            Image {
                anchors.centerIn: parent
                width: 22; height: 22
                visible: item.avatarUrl.length > 0
                source: item.avatarUrl
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(20, item.width - 58 - (item.count >= 0 ? countTxt.implicitWidth + 6 : 0))
            text: item.label
            color: item.selected ? Theme.textPrimary : Theme.textPrimary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fs(13)
            font.bold: item.selected
            elide: Text.ElideRight
        }

        Text {
            id: countTxt
            anchors.verticalCenter: parent.verticalCenter
            visible: item.count >= 0
            text: item.count
            color: Theme.textTertiary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fs(11)
        }
    }

    Rectangle {
        visible: item.showDot
        width: 6; height: 6; radius: 3
        color: Theme.accent
        anchors.right: parent.right; anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
    }

    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: item.clicked()
    }
}
