// Thanh trạng thái trên (38px) — logo, ARM, MODE, T+, RF, GPS, RC, pin tay cầm + drone, ↻ LINK, ⚙.
// Bám mockup: nền gradient, viền dưới, chữ Chakra Petch + số JetBrains Mono.
import QtQuick
import QtQuick.Layouts
import GroundCtrl

Rectangle {
    id: root

    property bool settingsOpen: false
    signal settingsRequested()
    signal updateRequested()   // chạm chip ⬆ BẢN MỚI → mở CÀI ĐẶT › CẤU HÌNH
    signal linkRequested()     // chạm ↻ LINK → mở hộp chọn cổng / đường truyền

    gradient: Gradient {
        GradientStop { position: 0.0; color: Theme.topbar1 }
        GradientStop { position: 1.0; color: Theme.topbar2 }
    }

    // viền dưới
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.strokeSoft }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        // lề phải rộng hơn: viền màn Pi che mất vài px mép phải
        anchors.rightMargin: 22
        spacing: 6

        // ── logo ────────────────────────────────────────────────────────────
        Row {
            spacing: 7
            Layout.alignment: Qt.AlignVCenter
            Rectangle {
                width: 9; height: 9; color: Theme.danger; rotation: 45
                anchors.verticalCenter: parent.verticalCenter
                layer.enabled: true
            }
            Text {
                // màn 800–853 px không đủ chỗ cho chữ logo + 2 icon pin + ⚙ → chỉ giữ hình thoi
                visible: root.width >= 960
                anchors.verticalCenter: parent.verticalCenter
                font.family: Theme.ui; font.pixelSize: 13; font.bold: true; font.letterSpacing: 1.5
                textFormat: Text.StyledText
                text: "<span style='color:" + Theme.text + "'>GROUND</span><span style='color:"
                      + Theme.danger + "'>CTRL</span>"
            }
        }

        // ── nút ARM / DISARM ────────────────────────────────────────────────
        Rectangle {
            Layout.alignment: Qt.AlignVCenter
            implicitHeight: 22
            implicitWidth: armTxt.implicitWidth + 20
            radius: 5
            color: telemetry.armed ? "#2a1113" : "#0e2018"
            border.color: telemetry.armed ? Theme.danger : Theme.accent
            opacity: telemetry.connected ? 1 : 0.5
            Text {
                id: armTxt
                anchors.centerIn: parent
                text: telemetry.armLabel
                color: telemetry.armed ? Theme.dangerSoft : Theme.accent
                font.family: Theme.mono; font.pixelSize: 11; font.bold: true; font.letterSpacing: 0.6
            }
            MouseArea {
                anchors.fill: parent
                enabled: telemetry.connected
                cursorShape: Qt.PointingHandCursor
                onClicked: telemetry.armed ? backend.disarm(false) : backend.arm(false)
            }
        }

        // ── MODE ────────────────────────────────────────────────────────────
        Row {
            spacing: 6
            Layout.alignment: Qt.AlignVCenter
            Text { anchors.verticalCenter: parent.verticalCenter
                   text: "MODE"; color: Theme.dim; font.family: Theme.ui; font.pixelSize: 9; font.letterSpacing: 1.5 }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: telemetry.connected && telemetry.heartbeat ? telemetry.modeLabel : "—"
                color: telemetry.modeLabel === "GUIDED" ? Theme.danger
                       : (telemetry.modeLabel === "LAND" ? Theme.warn : Theme.accent)
                font.family: Theme.mono; font.pixelSize: 14; font.bold: true; font.letterSpacing: 0.6
            }
        }

        Item { Layout.fillWidth: true }

        // ── T+ (thời gian từ khi ARM) ───────────────────────────────────────
        MiniStat { label: "T+"; value: telemetry.armElapsed; valueColor: Theme.text }

        VSep {}

        // ── DRONE: heartbeat của chính drone (không tính heartbeat module radio) ─
        Rectangle {
            readonly property bool up: telemetry.connected && telemetry.linkPct > 0
            readonly property color tint: !up ? Theme.danger : telemetry.linkPct >= 60 ? Theme.accent : Theme.warn
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: drTxt.implicitWidth + 12; implicitHeight: 20; radius: 4
            color: Qt.rgba(tint.r, tint.g, tint.b, 0.14)
            border.color: tint
            Text {
                id: drTxt
                anchors.centerIn: parent
                text: parent.up ? "DRONE ✓ " + telemetry.linkPct + "%" : "DRONE ✗"
                color: parent.tint
                font.family: Theme.mono; font.pixelSize: 10; font.bold: true
            }
        }

        // ── CAM: thiết bị quay USB (card capture HDMI) đã nhận / đang có hình ──
        Rectangle {
            readonly property color tint: flightLog.recording ? Theme.danger
                                          : VideoSource.streaming ? Theme.accent
                                          : VideoSource.present ? Theme.warn : Theme.dim
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: camRow.implicitWidth + 10; implicitHeight: 20; radius: 4
            readonly property bool lit: VideoSource.present || flightLog.recording
            color: lit ? Qt.rgba(tint.r, tint.g, tint.b, 0.14) : "transparent"
            border.color: lit ? tint : Theme.stroke
            Row {
                id: camRow
                anchors.centerIn: parent; spacing: 3
                Rectangle {
                    width: 6; height: 6; radius: 3; color: parent.parent.tint
                    anchors.verticalCenter: parent.verticalCenter
                    SequentialAnimation on opacity {
                        running: VideoSource.streaming || flightLog.recording; loops: Animation.Infinite
                        NumberAnimation { to: 0.25; duration: 600 }
                        NumberAnimation { to: 1.0; duration: 600 }
                    }
                }
                Text { text: flightLog.recording ? "REC" : "CAM"; color: parent.parent.tint
                       font.family: Theme.mono; font.pixelSize: 9; font.bold: true }
            }
        }

        // ── GPS ─────────────────────────────────────────────────────────────
        MiniStat {
            label: "GPS"
            value: telemetry.satellites + "·" + telemetry.fixLabel
            valueColor: Theme.accent
        }

        // ── tay điều khiển RC (STM32) ───────────────────────────────────────
        MiniStat {
            label: "RC"
            // RC_STATE cũ (rc) hoặc khung RC của bo v1.5 (board)
            value: rc.connected ? rc.fps + "Hz" : board.rcConnected ? board.rcFps + "Hz" : "OFF"
            valueColor: rc.connected || board.rcConnected ? Theme.accent : Theme.danger
        }

        VSep {}

        // ── pin: tay điều khiển (MCU bo mạch) + drone (SYS_STATUS) ──────────
        BatteryBadge {
            Layout.alignment: Qt.AlignVCenter
            kind: "rc"
            pct: board.connected ? board.batteryPct : -1
            usb: board.connected && board.batteryState === 0
            crit: board.connected && board.batteryState === 3
        }
        BatteryBadge {
            Layout.alignment: Qt.AlignVCenter
            kind: "drone"
            pct: telemetry.connected ? telemetry.battPct : -1
            volt: telemetry.connected ? telemetry.battVolt : 0
        }

        // ── có bản mới đã build sẵn (tools/pi/litegcs-update.sh) ───────────
        Rectangle {
            visible: updater.updateAvailable
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: upTxt.implicitWidth + 16; implicitHeight: 26; radius: 4
            color: upMa.pressed ? "#2637e0a0" : "#1437e0a0"
            border.color: Theme.accent
            Text { id: upTxt; anchors.centerIn: parent; text: "⬆ BẢN MỚI"
                   color: Theme.accent; font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
            MouseArea { id: upMa; anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                        onClicked: root.updateRequested() }
        }

        // ── đổi / kết nối lại đường truyền MAVLink: mở hộp chọn cổng ───────
        Rectangle {
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: reTxt.implicitWidth + 16; implicitHeight: 26; radius: 4
            color: reMa.pressed ? "#2637e0a0" : "transparent"
            border.color: telemetry.connected && telemetry.linkPct > 0 ? Theme.stroke : Theme.warn
            Text { id: reTxt; anchors.centerIn: parent; text: "↻ LINK"
                   color: telemetry.connected && telemetry.linkPct > 0 ? Theme.text : Theme.warn
                   font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
            MouseArea {
                id: reMa
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.linkRequested()
            }
        }

        // ── cài đặt RC (công tắc / hiệu chỉnh / kênh) ───────────────────────
        Rectangle {
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: 30; implicitHeight: 26; radius: 4
            color: root.settingsOpen ? "#2637e0a0" : "transparent"
            border.color: root.settingsOpen ? Theme.accent : Theme.stroke
            Text { anchors.centerIn: parent; text: "⚙"; color: root.settingsOpen ? Theme.accent : Theme.text
                   font.pixelSize: 15 }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.settingsRequested()
            }
        }
    }

    // ── phần tử phụ ─────────────────────────────────────────────────────────
    component MiniStat: Row {
        property string label
        property string value
        property color valueColor: Theme.text
        spacing: 5
        Layout.alignment: Qt.AlignVCenter
        Text { anchors.verticalCenter: parent.verticalCenter
               text: label; color: Theme.dim; font.family: Theme.mono; font.pixelSize: 9; font.letterSpacing: 1 }
        Text { anchors.verticalCenter: parent.verticalCenter
               text: value; color: valueColor; font.family: Theme.mono; font.pixelSize: 11 }
    }

    component VSep: Rectangle {
        Layout.alignment: Qt.AlignVCenter
        width: 1; height: 16; color: Theme.stroke
    }
}
