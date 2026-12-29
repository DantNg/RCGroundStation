// Thanh dưới các trang bo mạch: tình trạng lưu flash + LƯU / TẢI LẠI + dòng trả lời firmware.
import QtQuick
import QtQuick.Layouts
import GroundCtrl

Rectangle {
    id: bar
    implicitHeight: 52
    radius: 8; color: Theme.panelSolid; border.color: board.dirty ? Theme.warn : Theme.stroke
    RowLayout {
        anchors.fill: parent; anchors.margins: 8; spacing: 8
        Text { text: board.dirty ? "● CHƯA LƯU VÀO BO" : "● ĐÃ LƯU"
               color: board.dirty ? Theme.warn : Theme.accent
               font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
        BoardButton { label: "LƯU VÀO BO"; hot: board.dirty; enabled: board.connected
                      onActivated: { board.command("save"); reload.restart() } }
        BoardButton { label: "TẢI LẠI"; tint: Theme.sub; enabled: board.connected
                      onActivated: board.refreshConfig() }
        Text {
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true; verticalAlignment: Text.AlignVCenter; elide: Text.ElideLeft
            text: board.console.trim().split("\n").slice(-2).join("   ")
            color: Theme.sub; font.family: Theme.mono; font.pixelSize: 9
        }
    }
    Timer { id: reload; interval: 600; onTriggered: board.refreshConfig() }
}
