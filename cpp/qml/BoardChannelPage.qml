// Tab KÊNH cho firmware stm32_rc mới (bo v1_flip): thứ tự 8 kênh CRSF gửi drone qua E77
// (lệnh "map a,b,…,h", nguồn 1..8 = JL_H JL_V JR_H JR_V AUX1 AUX2 SW1 SW2) và đảo chiều
// từng nguồn ("inv <1-8> on|off"). Thay đổi có hiệu lực ngay, ghi flash khi LƯU.
import QtQuick
import QtQuick.Layouts
import GroundCtrl

Item {
    id: page
    readonly property bool live: board.rcConnected
    readonly property var cfg: board.config
    readonly property var defMap: [3, 4, 2, 1, 7, 8, 5, 6]
    readonly property var map: cfg.map || defMap
    readonly property int inv: cfg.inv !== undefined ? cfg.inv : 0
    readonly property var srcNames: ["CẦN TRÁI ↔", "CẦN TRÁI ↕", "CẦN PHẢI ↔", "CẦN PHẢI ↕",
                                     "BIẾN TRỞ 1", "BIẾN TRỞ 2", "CÔNG TẮC 1", "CÔNG TẮC 2"]
    readonly property var chFuncs: ["ROLL", "PITCH", "THROTTLE", "YAW", "AUX1", "AUX2", "AUX3", "AUX4"]
    readonly property bool canEdit: board.hasConfig && !telemetry.armed
    property int picking: -1   // kênh CRSF (0..7) đang chọn nguồn

    function send(c) { board.command(c); refresh.restart() }
    Timer { id: refresh; interval: 350; onTriggered: board.refreshConfig() }
    function setSource(ch, src) {
        const m = page.map.slice()
        m[ch] = src
        page.send("map " + m.join(","))
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            Text { text: "KÊNH CRSF → DRONE (qua E77)"; color: Theme.dim
                   font.family: Theme.mono; font.pixelSize: 10; font.letterSpacing: 1 }
            Item { Layout.fillWidth: true }
            Text { visible: !board.hasConfig; text: "firmware chưa có lệnh map — nạp firmware mới"
                   color: Theme.warn; font.family: Theme.mono; font.pixelSize: 10 }
            BoardButton { label: "MẶC ĐỊNH AETR"; tint: Theme.sub; fontSize: 10; implicitHeight: 28
                          enabled: page.canEdit && page.map.join() !== page.defMap.join()
                          onActivated: page.send("map default") }
        }

        Repeater {
            model: 8
            delegate: Rectangle {
                id: row
                required property int index
                readonly property int src: page.map[index]          // 1..8
                readonly property int us: page.live ? board.channels[src - 1] : 0
                readonly property bool reversed: (page.inv & (1 << (src - 1))) !== 0
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                radius: 6; color: page.picking === index ? "#1a37e0a0" : Theme.panel
                border.color: page.picking === index ? Theme.accent : Theme.strokeBtn
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 8; spacing: 8
                    Text { Layout.preferredWidth: 40; text: "CH" + (row.index + 1); color: Theme.text
                           font.family: Theme.mono; font.pixelSize: 12; font.bold: true }
                    Text { Layout.preferredWidth: 72; text: page.chFuncs[row.index]; color: Theme.dim
                           font.family: Theme.mono; font.pixelSize: 10 }
                    // nguồn: chạm để đổi
                    Rectangle {
                        Layout.preferredWidth: 150; Layout.preferredHeight: 30; radius: 5
                        color: Theme.panelSolid; border.color: page.canEdit ? Theme.accent : Theme.strokeBtn
                        Text { anchors.centerIn: parent; text: page.srcNames[row.src - 1] + "  ▾"
                               color: Theme.text; font.family: Theme.ui; font.pixelSize: 11; font.bold: true }
                        MouseArea { anchors.fill: parent; enabled: page.canEdit
                                    onClicked: page.picking = page.picking === row.index ? -1 : row.index }
                    }
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: 14
                        radius: 3; color: Theme.panelSolid; border.color: Theme.strokeBtn
                        readonly property real f: Math.max(0, Math.min(1, (row.us - 1000) / 1000))
                        Rectangle { x: parent.width / 2; width: 1; height: parent.height; color: Theme.stroke }
                        Rectangle {
                            visible: row.us > 0
                            x: Math.min(parent.width / 2, parent.f * parent.width)
                            width: Math.abs(parent.f - 0.5) * parent.width
                            height: parent.height - 4; y: 2; radius: 2; color: Theme.accent; opacity: 0.85
                        }
                    }
                    Text { Layout.preferredWidth: 40; horizontalAlignment: Text.AlignRight
                           text: row.us > 0 ? row.us : "—"; color: Theme.text
                           font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
                    BoardButton { label: row.reversed ? "ĐẢO ✓" : "ĐẢO"; hot: row.reversed
                                  tint: row.reversed ? Theme.warn : Theme.sub; fontSize: 10; implicitHeight: 30
                                  enabled: page.canEdit
                                  onActivated: page.send("inv " + row.src + (row.reversed ? " off" : " on")) }
                }
            }
        }

        // chọn nguồn cho kênh đang chọn
        Flow {
            Layout.fillWidth: true
            visible: page.picking >= 0
            spacing: 6
            Text { text: "CH" + (page.picking + 1) + " lấy từ:"; color: Theme.sub; height: 30
                   verticalAlignment: Text.AlignVCenter; font.family: Theme.ui; font.pixelSize: 11 }
            Repeater {
                model: 8
                BoardButton {
                    required property int index
                    label: page.srcNames[index]; fontSize: 10; implicitHeight: 30
                    hot: page.picking >= 0 && page.map[page.picking] === index + 1
                    onActivated: { page.setSource(page.picking, index + 1); page.picking = -1 }
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: page.picking < 0
            wrapMode: Text.WordWrap
            text: "Thay đổi áp dụng ngay cho drone. Một nguồn có thể cấp cho nhiều kênh. Đảo chiều là theo nguồn (cần lái / biến trở / công tắc)."
            color: Theme.sub; font.family: Theme.ui; font.pixelSize: 10
        }
        Item { Layout.fillHeight: true }
        BoardSaveBar { Layout.fillWidth: true }
    }
}
