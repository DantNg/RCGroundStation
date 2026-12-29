// Tab CẤU HÌNH cho firmware stm32_rc mới (bo v1_flip): vùng chết cần lái, tần số khung RC,
// đường CRSF, nguồn / pin, hiệu chỉnh áp pin. Đọc bằng "cfg", ghi bằng lệnh console,
// lưu flash bằng "save".
import QtQuick
import QtQuick.Layouts
import GroundCtrl

Item {
    id: page
    readonly property var cfg: board.config
    property var ask: null     // hộp xác nhận của RcSettings
    readonly property bool canEdit: board.hasConfig && !telemetry.armed
    function v(k, d) { return page.cfg[k] !== undefined ? page.cfg[k] : d }
    function send(c) { board.command(c); refresh.restart() }
    Timer { id: refresh; interval: 350; onTriggered: board.refreshConfig() }

    // áp pin đo bằng đồng hồ (mV) để hiệu chỉnh
    property int batTarget: 0
    property bool confirmDefaults: false
    property bool confirmOff: false
    Timer { id: confirmOffReset; interval: 3000; onTriggered: page.confirmOff = false }
    Timer { id: confirmReset; interval: 3000; onTriggered: page.confirmDefaults = false }

    ColumnLayout {
        anchors.fill: parent
        spacing: 4

        RowLayout {
            Layout.fillWidth: true
            Text { text: "CẤU HÌNH BO MẠCH · FW " + (board.fwVersion || "—"); color: Theme.dim
                   font.family: Theme.mono; font.pixelSize: 10; font.letterSpacing: 1 }
            Text { Layout.fillWidth: true; horizontalAlignment: Text.AlignRight; elide: Text.ElideRight
                   text: board.hasConfig ? "" : "chưa đọc được cấu hình từ bo (firmware cũ?)"
                   color: Theme.warn; font.family: Theme.mono; font.pixelSize: 10 }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 12
            rowSpacing: 4

            Stepper { label: "Vùng chết cần lái"; unit: "µs"; value: page.v("db", 10); lo: 0; hi: 100; step: 2
                      onChange: (x) => page.send("deadband " + x) }
            Stepper { label: "Khung RC gửi Pi"; unit: "Hz"; value: page.v("rate", 50); lo: 10; hi: 100; step: 10
                      onChange: (x) => page.send("rate " + x) }
            Toggle  { label: "Đảo đường CRSF tới E77"; note: "bật cho cổng JR (mặc định)"; on: page.v("crsfinv", 1) === 1
                      onChange: (o) => page.send("crsf inv " + (o ? "on" : "off")) }
            Toggle  { label: "Tự tắt khi pin cạn"; note: "theo ngưỡng cạn bên dưới"; on: page.v("autooff", 1) === 1
                      onChange: (o) => page.send("autooff " + (o ? "on" : "off")) }
            Stepper { label: "Ngưỡng pin yếu (mỗi cell)"; unit: "mV"; value: page.v("low", 3450); lo: 3000; hi: 4000; step: 50
                      onChange: (x) => page.send("bat low " + x) }
            Stepper { label: "Ngưỡng pin cạn (mỗi cell)"; unit: "mV"; value: page.v("crit", 3250); lo: 2800; hi: 3800; step: 50
                      onChange: (x) => page.send("bat crit " + x) }
            Toggle  { label: "Biến trở 1 là công tắc 3 vị trí"; note: "chân giữa bỏ lửng: rời GND / 3V3 là giữa"
                      on: (page.v("aux3", 0) & 1) !== 0
                      onChange: (o) => page.send("aux3 1 " + (o ? "on" : "off")) }
            Toggle  { label: "Biến trở 2 là công tắc 3 vị trí"; note: "1000 / 1500 / 2000 µs"
                      on: (page.v("aux3", 0) & 2) !== 0
                      onChange: (o) => page.send("aux3 2 " + (o ? "on" : "off")) }
            Toggle  { label: "Tắt nhanh khi không có Pi"; note: "chỉ dùng khi chạy bo không gắn Pi"; on: page.v("nopi", 0) === 1
                      onChange: (o) => page.send("nopi " + (o ? "on" : "off")) }
        }

        // hiệu chỉnh áp pin
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            radius: 6; color: Theme.panel; border.color: Theme.strokeBtn
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 8; spacing: 8
                ColumnLayout {
                    spacing: 0
                    Text { text: "Hiệu chỉnh áp pin"; color: Theme.text; font.family: Theme.ui; font.pixelSize: 11; font.bold: true }
                    Text { text: "bo đang đo " + (board.packMv > 0 ? (board.packMv / 1000).toFixed(2) + " V" : "—")
                                 + " · nhập số đo đồng hồ rồi ÁP DỤNG"
                           color: Theme.sub; font.family: Theme.ui; font.pixelSize: 10 }
                }
                Item { Layout.fillWidth: true }
                BoardButton { label: "−0.1"; tint: Theme.sub; fontSize: 10; enabled: page.canEdit
                              onActivated: page.batTarget = Math.max(3000, (page.batTarget || board.packMv) - 100) }
                BoardButton { label: "−.01"; tint: Theme.sub; fontSize: 10; enabled: page.canEdit
                              onActivated: page.batTarget = Math.max(3000, (page.batTarget || board.packMv) - 10) }
                Text { Layout.preferredWidth: 70; horizontalAlignment: Text.AlignHCenter
                       text: ((page.batTarget || board.packMv) / 1000).toFixed(2) + " V"
                       color: page.batTarget ? Theme.warn : Theme.text
                       font.family: Theme.mono; font.pixelSize: 14; font.bold: true }
                BoardButton { label: "+.01"; tint: Theme.sub; fontSize: 10; enabled: page.canEdit
                              onActivated: page.batTarget = Math.min(9000, (page.batTarget || board.packMv) + 10) }
                BoardButton { label: "+0.1"; tint: Theme.sub; fontSize: 10; enabled: page.canEdit
                              onActivated: page.batTarget = Math.min(9000, (page.batTarget || board.packMv) + 100) }
                BoardButton { label: "ÁP DỤNG"; enabled: page.canEdit && page.batTarget > 0
                              onActivated: { page.send("bat cal " + page.batTarget); page.batTarget = 0 } }
            }
        }

        RowLayout {
            spacing: 8
            BoardButton { label: page.confirmOff ? "BẤM LẦN NỮA ĐỂ TẮT" : "⏻ TẮT TAY ĐIỀU KHIỂN"; tint: Theme.danger
                          hot: page.confirmOff; fontSize: 10
                          onActivated: {
                              if (page.confirmOff) { page.confirmOff = false; board.powerOffController() }
                              else { page.confirmOff = true; confirmOffReset.restart() }
                          } }
            BoardButton { label: "⏻ THOÁT ỨNG DỤNG"; tint: Theme.danger; fontSize: 10
                          onActivated: {
                              const body = "Đóng ứng dụng trạm mặt đất: mất telemetry và bản đồ cho tới khi mở lại."
                                           + (telemetry.armed ? "\n\n⚠ Drone đang ARM — chỉ thoát khi thật cần." : "")
                              if (page.ask) page.ask("Thoát LiteGCS?", body, "THOÁT", Theme.danger, () => Qt.quit())
                              else Qt.quit()
                          } }
            BoardButton { label: page.confirmDefaults ? "BẤM LẦN NỮA ĐỂ XOÁ" : "VỀ MẶC ĐỊNH"; tint: Theme.danger
                          enabled: page.canEdit; fontSize: 10
                          onActivated: {
                              if (page.confirmDefaults) { page.send("defaults"); page.confirmDefaults = false }
                              else { page.confirmDefaults = true; confirmReset.restart() }
                          } }
            Text { Layout.fillWidth: true; wrapMode: Text.WordWrap
                   elide: Text.ElideRight; maximumLineCount: 2
                   text: telemetry.armed ? "⚠ Drone đang ARM — chỉ tắt tay điều khiển khi thật cần."
                         : "TẮT: Pi tắt máy an toàn rồi STM32 nhả pin. MẶC ĐỊNH xoá cả hiệu chỉnh và thứ tự kênh (tới khi LƯU)."
                   color: Theme.sub; font.family: Theme.ui; font.pixelSize: 10 }
        }

        Item { Layout.fillHeight: true }
        SoftwareRow { Layout.fillWidth: true; ask: page.ask }
        BoardSaveBar { Layout.fillWidth: true }
    }

    component Stepper: Rectangle {
        id: st
        property string label
        property string unit
        property int value: 0
        property int lo: 0
        property int hi: 100
        property int step: 1
        signal change(int x)
        Layout.fillWidth: true
        Layout.preferredHeight: 34
        radius: 6; color: Theme.panel; border.color: Theme.strokeBtn
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 6; spacing: 6
            Text { Layout.fillWidth: true; text: st.label; color: Theme.text; elide: Text.ElideRight
                   font.family: Theme.ui; font.pixelSize: 11; font.bold: true }
            BoardButton { label: "−"; implicitWidth: 40; enabled: page.canEdit && st.value > st.lo
                          onActivated: st.change(Math.max(st.lo, st.value - st.step)) }
            Text { Layout.preferredWidth: 74; horizontalAlignment: Text.AlignHCenter
                   text: st.value + " " + st.unit; color: Theme.text
                   font.family: Theme.mono; font.pixelSize: 12; font.bold: true }
            BoardButton { label: "+"; implicitWidth: 40; enabled: page.canEdit && st.value < st.hi
                          onActivated: st.change(Math.min(st.hi, st.value + st.step)) }
        }
    }

    component Toggle: Rectangle {
        id: tg
        property string label
        property string note
        property bool on: false
        signal change(bool o)
        Layout.fillWidth: true
        Layout.preferredHeight: 34
        radius: 6; color: Theme.panel; border.color: Theme.strokeBtn
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 6; spacing: 6
            ColumnLayout {
                Layout.fillWidth: true; spacing: 0
                Text { text: tg.label; color: Theme.text; font.family: Theme.ui; font.pixelSize: 11; font.bold: true }
                Text { text: tg.note; color: Theme.sub; font.family: Theme.ui; font.pixelSize: 9 }
            }
            BoardButton { label: tg.on ? "BẬT" : "TẮT"; hot: tg.on; tint: tg.on ? Theme.accent : Theme.sub
                          implicitWidth: 64; enabled: page.canEdit
                          onActivated: tg.change(!tg.on) }
        }
    }
}
