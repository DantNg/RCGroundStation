// Tab CÔNG TẮC cho firmware stm32_rc mới (bo v1_flip): trạng thái công tắc, kênh CRSF
// nhận công tắc, đảo chiều (lệnh "inv 7|8 on|off"), lưu flash ("save").
import QtQuick
import QtQuick.Layouts
import GroundCtrl

Item {
    id: page
    readonly property bool live: board.rcConnected
    readonly property var cfg: board.config
    readonly property var map: cfg.map || [3, 4, 2, 1, 7, 8, 5, 6]
    readonly property int inv: cfg.inv !== undefined ? cfg.inv : 0

    function send(c) { board.command(c); refresh.restart() }
    Timer { id: refresh; interval: 350; onTriggered: board.refreshConfig() }

    // kênh CRSF (1..8) đang lấy nguồn src (1..8), 0 = không gửi
    function crsfOf(src) { return page.map.indexOf(src) + 1 }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            Text { text: "CÔNG TẮC · bo mạch STM32"; color: Theme.dim
                   font.family: Theme.mono; font.pixelSize: 10; font.letterSpacing: 1 }
            Text { Layout.fillWidth: true; horizontalAlignment: Text.AlignRight; elide: Text.ElideRight
                   text: board.hasConfig ? "" : "chưa đọc được cấu hình từ bo (firmware cũ?)"
                   color: Theme.warn; font.family: Theme.mono; font.pixelSize: 10 }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Repeater {
                model: [ { n: "CÔNG TẮC 1", bit: 0, src: 7 }, { n: "CÔNG TẮC 2", bit: 1, src: 8 } ]
                delegate: Rectangle {
                    id: card
                    required property var modelData
                    readonly property bool closed: page.live && (board.switches & (1 << modelData.bit)) !== 0
                    readonly property bool reversed: (page.inv & (1 << (modelData.src - 1))) !== 0
                    readonly property int us: page.live ? board.channels[modelData.src - 1] : 0
                    readonly property int crsf: page.crsfOf(modelData.src)
                    Layout.fillWidth: true
                    Layout.preferredHeight: 190
                    radius: 8; color: Theme.panelSolid; border.color: Theme.stroke
                    ColumnLayout {
                        anchors.fill: parent; anchors.margins: 12; spacing: 8
                        RowLayout {
                            Text { text: card.modelData.n; color: Theme.text
                                   font.family: Theme.ui; font.pixelSize: 14; font.bold: true }
                            Item { Layout.fillWidth: true }
                            Text { text: card.crsf > 0 ? "→ CRSF CH" + card.crsf : "không gửi drone"
                                   color: card.crsf > 0 ? Theme.accent : Theme.warn
                                   font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
                        }
                        RowLayout {
                            spacing: 10
                            Rectangle {
                                implicitWidth: 120; implicitHeight: 56; radius: 8
                                color: card.closed ? "#2637e0a0" : Theme.panel
                                border.color: card.closed ? Theme.accent : Theme.strokeBtn
                                Text { anchors.centerIn: parent; text: !page.live ? "—" : card.closed ? "● ĐÓNG" : "○ MỞ"
                                       color: card.closed ? Theme.accent : Theme.sub
                                       font.family: Theme.mono; font.pixelSize: 16; font.bold: true }
                            }
                            ColumnLayout {
                                spacing: 2
                                Text { text: "GIÁ TRỊ GỬI"; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 9 }
                                Text { text: card.us > 0 ? card.us + " µs" : "—"; color: Theme.text
                                       font.family: Theme.mono; font.pixelSize: 20; font.bold: true }
                            }
                        }
                        RowLayout {
                            spacing: 8
                            BoardButton {
                                label: card.reversed ? "⇅ ĐẢO CHIỀU: BẬT" : "⇅ ĐẢO CHIỀU: TẮT"
                                hot: card.reversed
                                enabled: board.hasConfig && !telemetry.armed
                                onActivated: page.send("inv " + card.modelData.src + (card.reversed ? " off" : " on"))
                            }
                            Text { Layout.fillWidth: true; wrapMode: Text.WordWrap
                                   text: "Đóng = " + (card.reversed ? "1000" : "2000") + " µs, mở = " + (card.reversed ? "2000" : "1000") + " µs"
                                   color: Theme.sub; font.family: Theme.ui; font.pixelSize: 10 }
                        }
                    }
                }
            }
        }

        RowLayout {
            spacing: 8
            Text { text: "NÚT NGUỒN"; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 10 }
            Text { text: page.live && (board.switches & 8) ? "● ĐANG BẤM" : "○ nhả"
                   color: page.live && (board.switches & 8) ? Theme.accent : Theme.sub
                   font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
            Item { Layout.fillWidth: true }
            Text { text: "Đổi kênh CRSF của công tắc ở tab KÊNH"; color: Theme.sub
                   font.family: Theme.ui; font.pixelSize: 10 }
        }

        Item { Layout.fillHeight: true }
        BoardSaveBar { Layout.fillWidth: true }
    }
}
