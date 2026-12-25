// Tab HỆ THỐNG (CÀI ĐẶT): sức khoẻ của chính tay điều khiển — nhiệt độ CPU,
// tải CPU, xung nhịp, RAM, quạt, điện áp vào 5 V và cờ hạ xung của Pi.
// Dữ liệu từ sysmon (SystemMonitor, C++), cập nhật mỗi giây.
import QtQuick
import QtQuick.Layouts
import GroundCtrl

RowLayout {
    id: root
    spacing: 10

    // ngưỡng màu nhiệt độ: Pi 5 bắt đầu hạ xung ở 80 °C, tắt ở 85 °C
    function tempColor(t) { return t < 0 ? Theme.dim : t >= 80 ? Theme.danger : t >= 70 ? Theme.warn : Theme.accent }
    function cpuColor(c)  { return c < 0 ? Theme.dim : c >= 90 ? Theme.danger : c >= 70 ? Theme.warn : Theme.accent }
    function fmt(v, d, unit) { return v < 0 ? "—" : v.toFixed(d) + unit }

    // ── cột trái: nhiệt độ + CPU, kèm biểu đồ 2 phút ────────────────────────
    ColumnLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 1
        spacing: 10

        BigCard {
            title: "NHIỆT ĐỘ CPU"
            value: root.fmt(sysmon.cpuTemp, 1, "°C")
            tint: root.tempColor(sysmon.cpuTemp)
            sub: sysmon.maxTemp >= 0 ? "cao nhất " + sysmon.maxTemp.toFixed(1) + "°C · hạ xung từ 80°C" : "không đọc được cảm biến"
            history: sysmon.tempHistory
            lo: 30; hi: 90
        }
        BigCard {
            title: "TẢI CPU"
            value: root.fmt(sysmon.cpuPct, 0, "%")
            tint: root.cpuColor(sysmon.cpuPct)
            sub: (sysmon.cpuMHz > 0 ? sysmon.cpuMHz + " MHz · " : "") + sysmon.cores + " nhân"
                 + (sysmon.load1 >= 0 ? " · load " + sysmon.load1.toFixed(2) : "")
            history: sysmon.cpuHistory
            lo: 0; hi: 100
        }
    }

    // ── cột phải: thông số khác ────────────────────────────────────────────
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 1
        radius: 8
        color: Theme.panelSolid
        border.color: Theme.stroke

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 2
            Text { text: "TAY ĐIỀU KHIỂN"; color: Theme.dim
                   font.family: Theme.ui; font.pixelSize: 10; font.bold: true; font.letterSpacing: 1.4 }
            Row_ { label: "Thiết bị"; value: sysmon.model !== "" ? sysmon.model : "—"; small: true }
            Row_ {
                label: "RAM"
                value: sysmon.memTotalMB > 0 ? sysmon.memUsedMB + " / " + sysmon.memTotalMB + " MB" : "—"
                tint: sysmon.memTotalMB > 0 && sysmon.memUsedMB / sysmon.memTotalMB > 0.9 ? Theme.warn : Theme.text
            }
            Row_ { label: "Quạt"; value: sysmon.fanRpm >= 0 ? sysmon.fanRpm + " vòng/phút" : "—" }
            Row_ {
                label: "Điện áp vào 5V"
                value: root.fmt(sysmon.inputVolt, 2, " V")
                tint: sysmon.inputVolt > 0 && sysmon.inputVolt < 4.8 ? Theme.danger : Theme.text
            }
            Row_ {
                label: "Hạ xung / nguồn"
                value: sysmon.throttleText !== "" ? sysmon.throttleText : "—"
                tint: sysmon.throttled > 0 && (sysmon.throttled & 0xF) ? Theme.danger
                      : sysmon.throttled > 0 ? Theme.warn : Theme.accent
                small: true
            }
            Row_ { label: "Thời gian chạy"; value: sysmon.uptime !== "" ? sysmon.uptime : "—" }
            Item { Layout.fillHeight: true }
        }
    }

    component Row_: RowLayout {
        property string label
        property string value
        property color tint: Theme.text
        property bool small: false
        Layout.fillWidth: true
        Layout.preferredHeight: 34
        spacing: 8
        Text { text: label; color: Theme.sub; font.family: Theme.ui; font.pixelSize: 11 }
        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignRight
            elide: Text.ElideLeft
            text: value; color: tint
            font.family: Theme.mono; font.pixelSize: small ? 10 : 12; font.bold: true
        }
    }

    component BigCard: Rectangle {
        id: card
        property string title
        property string value
        property string sub
        property color tint: Theme.accent
        property var history: []
        property real lo: 0
        property real hi: 100
        Layout.fillWidth: true
        Layout.fillHeight: true
        radius: 8
        color: Theme.panelSolid
        border.color: Theme.stroke

        Column {
            x: 12; y: 10; spacing: 2
            Text { text: card.title; color: Theme.dim
                   font.family: Theme.ui; font.pixelSize: 10; font.bold: true; font.letterSpacing: 1.4 }
            Text { text: card.value; color: card.tint
                   font.family: Theme.mono; font.pixelSize: 30; font.bold: true }
            Text { text: card.sub; color: Theme.sub; font.family: Theme.mono; font.pixelSize: 9 }
        }

        // biểu đồ 2 phút gần nhất (phải → mới nhất)
        Canvas {
            id: plot
            anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.top: parent.top
            anchors.margins: 10
            width: parent.width * 0.5
            property var data: card.history
            onDataChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d");
                ctx.clearRect(0, 0, width, height);
                ctx.strokeStyle = "rgba(120,140,135,0.18)"; ctx.lineWidth = 1;
                for (let i = 0; i <= 4; i++) {
                    const y = Math.round(height * i / 4) + 0.5;
                    ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(width, y); ctx.stroke();
                }
                const d = data || [];
                if (d.length < 2) return;
                const n = 120, span = card.hi - card.lo;
                ctx.beginPath();
                for (let i = 0; i < d.length; i++) {
                    const x = width - (d.length - 1 - i) * width / (n - 1);
                    const v = Math.max(card.lo, Math.min(card.hi, d[i]));
                    const y = height - (v - card.lo) / span * height;
                    if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
                }
                ctx.strokeStyle = card.tint; ctx.lineWidth = 1.6; ctx.stroke();
            }
        }
    }
}
