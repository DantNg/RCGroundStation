// Nút dùng chung cho các trang bo mạch (TAY CẦM / CÔNG TẮC / KÊNH / CẤU HÌNH).
import QtQuick
import GroundCtrl

Rectangle {
    id: b
    property string label
    property color tint: Theme.accent
    property bool hot: false
    property int fontSize: 11
    signal activated()
    implicitWidth: Math.max(56, bTxt.implicitWidth + 20); implicitHeight: 34; radius: 6
    color: Qt.rgba(tint.r, tint.g, tint.b, !enabled ? 0.05 : hot ? 0.30 : 0.14)
    border.color: enabled ? tint : Theme.strokeBtn
    border.width: hot && enabled ? 2 : 1
    Text { id: bTxt; anchors.centerIn: parent; text: b.label
           color: b.enabled ? b.tint : Theme.dim
           font.family: Theme.mono; font.pixelSize: b.fontSize; font.bold: true }
    MouseArea { anchors.fill: parent; enabled: b.enabled; onClicked: b.activated() }
}
