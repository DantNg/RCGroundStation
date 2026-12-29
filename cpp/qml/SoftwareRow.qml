// Dòng PHẦN MỀM: phiên bản đang chạy + tự cập nhật (Raspberry Pi OS). Dùng ở tab CẤU HÌNH
// của cả bo RC cũ lẫn bo mạch stm32_rc. `ask` = hộp xác nhận của RcSettings.
import QtQuick
import QtQuick.Layouts
import GroundCtrl

Rectangle {
    id: sw
    property var ask: null     // function(title, body, okText, color, okAction)
    implicitHeight: 40
    radius: 8
    color: updater.updateAvailable ? "#0f2a1f" : Theme.panelSolid
    border.color: updater.updateAvailable ? Theme.accent : Theme.stroke
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12; anchors.rightMargin: 4
        spacing: 8
        Text { text: "PHẦN MỀM"; color: Theme.dim
               font.family: Theme.mono; font.pixelSize: 10; font.letterSpacing: 1 }
        Text { text: updater.version; color: Theme.text
               font.family: Theme.mono; font.pixelSize: 12; font.bold: true }
        Text {
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: !updater.supported ? "· tự cập nhật chỉ có trên Raspberry Pi OS"
                  : updater.updateAvailable ? "· bản " + updater.newVersion + " đã sẵn sàng"
                  : updater.message !== "" ? "· " + updater.message
                    + (updater.checkedAt !== "" && updater.state !== "building" ? " (" + updater.checkedAt + ")" : "")
                  : ""
            color: updater.updateAvailable ? Theme.accent
                   : (updater.state === "failed" ? Theme.dangerSoft : Theme.sub)
            font.family: Theme.ui; font.pixelSize: 11
        }
        BoardButton {
            visible: updater.supported && !updater.updateAvailable
            implicitHeight: 32
            label: updater.state === "checking" ? "ĐANG KIỂM TRA…"
                   : updater.state === "building" ? "ĐANG BUILD…" : "KIỂM TRA"
            tint: Theme.sub
            enabled: updater.state !== "checking" && updater.state !== "building"
            onActivated: updater.checkNow()
        }
        BoardButton {
            visible: updater.updateAvailable
            implicitHeight: 32
            label: telemetry.armed ? "⬆ CẬP NHẬT (ĐANG ARM)" : "⬆ CẬP NHẬT"
            hot: true
            enabled: !telemetry.armed && updater.canRestart
            onActivated: {
                const go = () => updater.restartToUpdate()
                if (sw.ask)
                    sw.ask("Cập nhật lên bản " + updater.newVersion + "?",
                           "Raspberry Pi khởi động lại (~30–60 giây) rồi tự mở bản mới. Link MAVLink và "
                           + "tay cầm kết nối lại tự động; bản đồ / telemetry gián đoạn trong lúc đó.",
                           "KHỞI ĐỘNG LẠI PI", Theme.accent, go)
                else
                    go()
            }
        }
    }
}
