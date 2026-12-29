// Tab TAY CẦM — cần lái, biến trở, công tắc đọc từ MCU bo mạch (firmware/stm32_rc,
// bo v1.5 Black Pill F401) qua context property `board` (BoardLink): khung RC 50 Hz
// + hiệu chỉnh bằng lệnh console của firmware (cal start → cal center → save).
//
// Thứ tự kênh firmware: JL_H JL_V JR_H JR_V AUX1 AUX2 SW1 SW2. crsf_bridge.py mặc
// định gửi drone theo AETR mode 2: CH1 ROLL=JR_H, CH2 PITCH=JR_V, CH3 THR=JL_V,
// CH4 YAW=JL_H, CH5 SW1, CH6 SW2, CH7 AUX1, CH8 AUX2.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GroundCtrl

Item {
    id: page

    readonly property var names: ["CẦN TRÁI ↔", "CẦN TRÁI ↕", "CẦN PHẢI ↔", "CẦN PHẢI ↕",
                                  "BIẾN TRỞ 1", "BIẾN TRỞ 2", "CÔNG TẮC 1", "CÔNG TẮC 2"]
    // kênh CRSF nhận từng nguồn, theo thứ tự "map" của firmware (mặc định AETR)
    readonly property var chShort: ["ROLL", "PITCH", "THR", "YAW", "", "", "", ""]
    readonly property var chMap: board.config.map || [3, 4, 2, 1, 7, 8, 5, 6]
    readonly property var funcs: [0, 1, 2, 3, 4, 5, 6, 7].map(i => {
        const k = page.chMap.indexOf(i + 1)
        return k < 0 ? "—" : ("CH" + (k + 1) + " " + page.chShort[k]).trim()
    })
    readonly property bool live: board.rcConnected
    readonly property int aux3: board.config.aux3 !== undefined ? board.config.aux3 : 0
    readonly property var names3: [0, 1, 2, 3, 4, 5, 6, 7].map(i =>
        i >= 4 && i < 6 && (page.aux3 & (1 << (i - 4))) ? "CÔNG TẮC 3VT " + (i - 3) : page.names[i])
    function ch(i) { return live ? board.channels[i] : 1500 }
    function rawOf(i) { return live && i < 6 ? board.raw[i] : -1 }
    function swOn(bit) { return live && (board.switches & (1 << bit)) !== 0 }

    // bước hiệu chỉnh đang ở (chỉ để hướng dẫn): 0 chưa bắt đầu · 1 đang quét · 2 đã chụp tâm
    property int calStep: 0

    // ── chưa có dữ liệu ─────────────────────────────────────────────────────
    Column {
        anchors.centerIn: parent
        visible: !page.live
        spacing: 8
        width: Math.min(560, parent.width - 40)
        Text {
            width: parent.width; horizontalAlignment: Text.AlignHCenter
            text: "○ CHƯA NHẬN ĐƯỢC CẦN LÁI TỪ BO MẠCH"
            color: Theme.dangerSoft; font.family: Theme.mono; font.pixelSize: 13; font.bold: true
        }
        Text {
            width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
            text: board.viaBridge
                  ? "Đang nghe dịch vụ rc-crsf-bridge (UDP 14660). Kiểm tra: systemctl status rc-crsf-bridge"
                  : (board.portName === "" ? "Chưa cấu hình cổng bo mạch."
                     : board.blocked ? "Cổng " + board.portName + " đang dùng cho MAVLink."
                     : "Cổng " + board.portName + (board.portOpen ? " đã mở, chưa có khung RC." : " chưa mở được."))
            color: Theme.sub; font.family: Theme.ui; font.pixelSize: 11
        }
    }

    ColumnLayout {
        anchors.fill: parent
        visible: page.live
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 14

            // ── hai cần lái + công tắc ──────────────────────────────────────
            ColumnLayout {
                Layout.alignment: Qt.AlignTop
                spacing: 8
                RowLayout {
                    spacing: 12
                    StickPad { title: "CẦN TRÁI"; hv: page.ch(0); vv: page.ch(1) }
                    StickPad { title: "CẦN PHẢI"; hv: page.ch(2); vv: page.ch(3) }
                }
                RowLayout {
                    spacing: 6
                    SwChip { label: "CÔNG TẮC 1"; on: page.swOn(0) }
                    SwChip { label: "CÔNG TẮC 2"; on: page.swOn(1) }
                    SwChip { label: "NGUỒN"; on: page.swOn(3) }
                }
            }

            // ── 8 kênh ─────────────────────────────────────────────────────
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: 5
                RowLayout {
                    Layout.fillWidth: true
                    Text { text: "FW " + (board.fwVersion || "—") + " · " + board.rcFps + " Hz"
                                 + (board.viaBridge ? " · qua bridge CRSF" : " · " + board.portName)
                           color: Theme.accent; font.family: Theme.mono; font.pixelSize: 10; font.bold: true }
                    Item { Layout.fillWidth: true }
                    Text { text: board.calibrated ? "● ĐÃ HIỆU CHỈNH" : "● CHƯA HIỆU CHỈNH"
                           color: board.calibrated ? Theme.accent : Theme.warn
                           font.family: Theme.mono; font.pixelSize: 10; font.bold: true }
                }
                Repeater {
                    model: 8
                    ChannelBar {
                        required property int index
                        Layout.fillWidth: true
                        name: page.names3[index]
                        func: page.funcs[index]
                        us: page.ch(index)
                        raw: page.rawOf(index)
                    }
                }
            }
        }

        // ── hiệu chỉnh ─────────────────────────────────────────────────────
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 92
            radius: 8
            color: Theme.panelSolid
            border.color: Theme.stroke
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 6
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Text { text: "HIỆU CHỈNH"; color: Theme.dim
                           font.family: Theme.mono; font.pixelSize: 10; font.letterSpacing: 1 }
                    Btn { label: "① BẮT ĐẦU"; tint: Theme.accent; hot: page.calStep === 0
                          enabled: !telemetry.armed
                          onActivated: { board.command("cal start"); page.calStep = 1 } }
                    Btn { label: "② CHỤP TÂM"; tint: Theme.accent; hot: page.calStep === 1
                          enabled: page.calStep === 1
                          onActivated: { board.command("cal center"); page.calStep = 2 } }
                    Btn { label: "③ LƯU"; tint: Theme.accent; hot: page.calStep === 2
                          onActivated: { board.command("save"); page.calStep = 0 } }
                    Btn { label: "HUỶ"; tint: Theme.warn; enabled: page.calStep > 0
                          onActivated: { board.command("cal cancel"); page.calStep = 0 } }
                    Item { Layout.fillWidth: true }
                    Btn { label: "XEM"; tint: Theme.sub; onActivated: board.command("cal show") }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 8
                    Text {
                        Layout.preferredWidth: 300
                        Layout.fillHeight: true
                        wrapMode: Text.WordWrap
                        text: page.calStep === 1 ? "Gạt MỌI cần lái và biến trở hết cỡ hai phía, rồi thả cần lái về giữa và bấm ② CHỤP TÂM."
                              : page.calStep === 2 ? "Kiểm tra các thanh: giữa ≈ 1500, hết cỡ ≈ 1000 / 2000. Đúng thì bấm ③ LƯU."
                              : "Bấm ① BẮT ĐẦU khi drone chưa ARM. Thay đổi chỉ ghi vào STM32 khi bấm ③ LƯU."
                        color: page.calStep > 0 ? Theme.warn : Theme.sub
                        font.family: Theme.ui; font.pixelSize: 10
                    }
                    // trả lời của firmware (3 dòng cuối)
                    Text {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        verticalAlignment: Text.AlignBottom
                        text: board.console.trim().split("\n").slice(-3).join("\n")
                        color: Theme.text; font.family: Theme.mono; font.pixelSize: 9
                    }
                }
            }
        }
    }

    // ── phần tử phụ ─────────────────────────────────────────────────────────
    component StickPad: ColumnLayout {
        id: sp
        property string title
        property int hv: 1500
        property int vv: 1500
        spacing: 3
        Text { text: sp.title; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 9; font.letterSpacing: 1 }
        Rectangle {
            Layout.preferredWidth: 150; Layout.preferredHeight: 150
            radius: 8; color: Theme.panel; border.color: Theme.strokeBtn
            readonly property real nx: Math.max(-1, Math.min(1, (sp.hv - 1500) / 500))
            readonly property real ny: Math.max(-1, Math.min(1, (sp.vv - 1500) / 500))
            Rectangle { x: parent.width / 2; y: 6; width: 1; height: parent.height - 12; color: Theme.stroke }
            Rectangle { y: parent.height / 2; x: 6; height: 1; width: parent.width - 12; color: Theme.stroke }
            Rectangle {
                width: 18; height: 18; radius: 9
                color: Theme.accent
                // cần đẩy lên (µs lớn) → chấm đi lên
                x: parent.width / 2 + parent.nx * (parent.width / 2 - 14) - width / 2
                y: parent.height / 2 - parent.ny * (parent.height / 2 - 14) - height / 2
            }
            Text { anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter
                   anchors.bottomMargin: 3
                   text: sp.hv + " · " + sp.vv; color: Theme.sub; font.family: Theme.mono; font.pixelSize: 9 }
        }
    }

    component SwChip: Rectangle {
        property string label
        property bool on: false
        implicitWidth: swTxt.implicitWidth + 18; implicitHeight: 28; radius: 5
        color: on ? "#2637e0a0" : Theme.panel
        border.color: on ? Theme.accent : Theme.strokeBtn
        Text { id: swTxt; anchors.centerIn: parent; text: (parent.on ? "● " : "○ ") + parent.label
               color: parent.on ? Theme.accent : Theme.sub
               font.family: Theme.mono; font.pixelSize: 10; font.bold: true }
    }

    component ChannelBar: RowLayout {
        id: cb
        property string name
        property string func
        property int us: 1500
        property int raw: -1
        spacing: 6
        Text { Layout.preferredWidth: 84; text: cb.name; color: Theme.text
               font.family: Theme.ui; font.pixelSize: 10; elide: Text.ElideRight }
        Text { Layout.preferredWidth: 62; text: cb.func; color: Theme.dim
               font.family: Theme.mono; font.pixelSize: 9 }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 14
            radius: 3; color: Theme.panel; border.color: Theme.strokeBtn
            readonly property real f: Math.max(0, Math.min(1, (cb.us - 1000) / 1000))
            Rectangle { // tâm 1500
                x: parent.width / 2; width: 1; height: parent.height; color: Theme.stroke
            }
            Rectangle {
                x: Math.min(parent.width / 2, parent.f * parent.width)
                width: Math.abs(parent.f - 0.5) * parent.width
                height: parent.height - 4; y: 2; radius: 2
                color: cb.us < 1000 || cb.us > 2000 ? Theme.warn : Theme.accent
                opacity: 0.85
            }
        }
        Text { Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight
               text: cb.us; color: Theme.text; font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
        Text { Layout.preferredWidth: 34; horizontalAlignment: Text.AlignRight
               text: cb.raw >= 0 ? cb.raw : ""; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 9 }
    }

    component Btn: Rectangle {
        property string label
        property color tint: Theme.accent
        property bool hot: false
        signal activated()
        implicitWidth: Math.max(64, bTxt.implicitWidth + 20); implicitHeight: 34; radius: 6
        color: Qt.rgba(tint.r, tint.g, tint.b, !enabled ? 0.05 : hot ? 0.30 : 0.14)
        border.color: enabled ? tint : Theme.strokeBtn
        border.width: hot && enabled ? 2 : 1
        Text { id: bTxt; anchors.centerIn: parent; text: parent.label
               color: parent.enabled ? parent.tint : Theme.dim
               font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
        MouseArea { anchors.fill: parent; enabled: parent.enabled; onClicked: parent.activated() }
    }
}
