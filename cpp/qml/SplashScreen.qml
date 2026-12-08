// Màn khởi động (~4.5 s): drone nhìn từ trên xuống phong cách quân sự — lưới toạ độ,
// radar quét, khung ngắm khoá mục tiêu, dòng kiểm tra hệ thống, thanh tiến trình —
// rồi mờ dần vào thẳng giao diện chính. Chạm để bỏ qua.
//   --no-splash   tắt (chụp màn hình / phát triển)
import QtQuick
import GroundCtrl

Rectangle {
    id: splash
    signal finished()

    color: "#030504"
    readonly property color hud: "#9fd86a"        // lục phosphor kiểu kính ngắm
    readonly property color hudDim: "#3d5a2c"
    readonly property real cx: width / 2
    readonly property real cy: height / 2 - 14

    property real progress: 0      // 0..1 — thanh tiến trình + dòng log
    property int lines: 0          // số dòng log đã hiện
    property bool locked: false    // khung ngắm đã khoá

    readonly property var bootLog: [
        "DATALINK ........ MAVLINK 2.0",
        "RF MODULE ....... 900 MHz AES-256",
        "NAV ............. GNSS / INS",
        "RC INPUT ........ CRSF",
        "VIDEO ........... FPV",
        "FLIGHT CONTROL .. ONLINE"
    ]

    function finish() {
        if (fadeOut.running || !visible) return
        fadeOut.start()
    }

    MouseArea { anchors.fill: parent; onClicked: splash.finish() }

    // ── lưới toạ độ + khung viền ────────────────────────────────────────────
    Canvas {
        anchors.fill: parent
        opacity: 0.55
        onPaint: {
            const g = getContext("2d")
            g.reset()
            g.strokeStyle = "#13200f"
            g.lineWidth = 1
            for (let x = (width / 2) % 40; x < width; x += 40) {
                g.beginPath(); g.moveTo(x + 0.5, 0); g.lineTo(x + 0.5, height); g.stroke()
            }
            for (let y = (splash.cy) % 40; y < height; y += 40) {
                g.beginPath(); g.moveTo(0, y + 0.5); g.lineTo(width, y + 0.5); g.stroke()
            }
            // vạch chia trên trục ngang / dọc qua tâm
            g.strokeStyle = "#2b4220"
            for (let x = (width / 2) % 8; x < width; x += 8) {
                const l = (Math.round((x - width / 2) / 8) % 5 === 0) ? 6 : 3
                g.beginPath(); g.moveTo(x + 0.5, splash.cy - l); g.lineTo(x + 0.5, splash.cy + l); g.stroke()
            }
            for (let y = splash.cy % 8; y < height; y += 8) {
                const l = (Math.round((y - splash.cy) / 8) % 5 === 0) ? 6 : 3
                g.beginPath(); g.moveTo(width / 2 - l, y + 0.5); g.lineTo(width / 2 + l, y + 0.5); g.stroke()
            }
        }
    }

    // ── radar: vòng tròn + tia quét ─────────────────────────────────────────
    Item {
        id: radar
        width: 300; height: 300
        x: splash.cx - width / 2
        y: splash.cy - height / 2
        opacity: 0
        Canvas {
            anchors.fill: parent
            onPaint: {
                const g = getContext("2d")
                g.reset()
                const c = width / 2
                g.strokeStyle = splash.hudDim
                g.lineWidth = 1
                for (const r of [60, 100, 145]) { g.beginPath(); g.arc(c, c, r, 0, Math.PI * 2); g.stroke() }
                // vạch phương vị mỗi 10°
                for (let a = 0; a < 360; a += 10) {
                    const t = a * Math.PI / 180, r1 = a % 30 === 0 ? 136 : 141
                    g.beginPath()
                    g.moveTo(c + Math.cos(t) * r1, c + Math.sin(t) * r1)
                    g.lineTo(c + Math.cos(t) * 145, c + Math.sin(t) * 145)
                    g.stroke()
                }
            }
        }
        Canvas {
            id: sweep
            anchors.fill: parent
            onPaint: {
                const g = getContext("2d")
                g.reset()
                const c = width / 2
                const grd = g.createConicalGradient(c, c, 0)
                grd.addColorStop(0.0, Qt.rgba(0.62, 0.85, 0.42, 0.40))
                grd.addColorStop(0.12, Qt.rgba(0.62, 0.85, 0.42, 0.0))
                grd.addColorStop(1.0, Qt.rgba(0.62, 0.85, 0.42, 0.0))
                g.fillStyle = grd
                g.beginPath(); g.moveTo(c, c); g.arc(c, c, 145, 0, Math.PI * 2); g.fill()
                g.strokeStyle = Qt.rgba(0.62, 0.85, 0.42, 0.8)
                g.beginPath(); g.moveTo(c, c); g.lineTo(c + 145, c); g.stroke()
            }
            RotationAnimator on rotation {
                from: 360; to: 0; duration: 1800; loops: Animation.Infinite
                running: splash.visible
            }
        }
    }

    // ── drone (nhìn từ trên xuống, khung X, thân giáp) ──────────────────────
    Item {
        id: drone
        width: 190; height: 190
        x: splash.cx - width / 2
        y: splash.cy - height / 2
        opacity: 0
        scale: 0.55

        Canvas {
            anchors.fill: parent
            onPaint: {
                const g = getContext("2d")
                g.reset()
                const c = width / 2, arm = 62
                // tay đòn
                g.lineCap = "round"
                for (const a of [45, 135, 225, 315]) {
                    const t = a * Math.PI / 180
                    g.strokeStyle = "#1a2416"; g.lineWidth = 11
                    g.beginPath(); g.moveTo(c, c); g.lineTo(c + Math.cos(t) * arm, c + Math.sin(t) * arm); g.stroke()
                    g.strokeStyle = "#3a5130"; g.lineWidth = 7
                    g.beginPath(); g.moveTo(c, c); g.lineTo(c + Math.cos(t) * arm, c + Math.sin(t) * arm); g.stroke()
                }
                // thân giáp bát giác
                g.fillStyle = "#2a3a22"
                g.strokeStyle = splash.hud
                g.lineWidth = 1.5
                g.beginPath()
                const body = [[-14, -26], [14, -26], [24, -12], [24, 16], [14, 28], [-14, 28], [-24, 16], [-24, -12]]
                body.forEach((p, i) => i ? g.lineTo(c + p[0], c + p[1]) : g.moveTo(c + p[0], c + p[1]))
                g.closePath(); g.fill(); g.stroke()
                // tấm giáp + khe tản nhiệt
                g.fillStyle = "#1c271a"
                g.fillRect(c - 15, c - 6, 30, 22)
                g.strokeStyle = "#4f6b3e"; g.lineWidth = 1
                for (let i = 0; i < 4; ++i) { g.beginPath(); g.moveTo(c - 11, c - 1 + i * 5); g.lineTo(c + 11, c - 1 + i * 5); g.stroke() }
                // mũi: gimbal camera + đèn hướng
                g.fillStyle = "#0b100a"
                g.beginPath(); g.arc(c, c - 17, 6, 0, Math.PI * 2); g.fill()
                g.strokeStyle = splash.hud
                g.beginPath(); g.arc(c, c - 17, 6, 0, Math.PI * 2); g.stroke()
                g.fillStyle = "#ff3b3b"
                g.beginPath(); g.arc(c, c - 17, 2, 0, Math.PI * 2); g.fill()
                // ăng-ten
                g.strokeStyle = "#6f8f58"; g.lineWidth = 1.5
                g.beginPath(); g.moveTo(c - 9, c + 28); g.lineTo(c - 16, c + 40); g.stroke()
                g.beginPath(); g.moveTo(c + 9, c + 28); g.lineTo(c + 16, c + 40); g.stroke()
                // vỏ động cơ
                for (const a of [45, 135, 225, 315]) {
                    const t = a * Math.PI / 180
                    const mx = c + Math.cos(t) * arm, my = c + Math.sin(t) * arm
                    g.fillStyle = "#111810"
                    g.beginPath(); g.arc(mx, my, 9, 0, Math.PI * 2); g.fill()
                    g.strokeStyle = "#5a7a46"; g.lineWidth = 1.5
                    g.beginPath(); g.arc(mx, my, 9, 0, Math.PI * 2); g.stroke()
                }
            }
        }

        // cánh quạt quay (đĩa mờ + 2 lá)
        Repeater {
            model: [45, 135, 225, 315]
            Item {
                required property int modelData
                required property int index
                readonly property real t: modelData * Math.PI / 180
                width: 64; height: 64
                x: drone.width / 2 + Math.cos(t) * 62 - width / 2
                y: drone.height / 2 + Math.sin(t) * 62 - height / 2
                Rectangle {
                    anchors.fill: parent; radius: width / 2
                    color: Qt.rgba(0.62, 0.85, 0.42, 0.07)
                    border.color: Qt.rgba(0.62, 0.85, 0.42, 0.35); border.width: 1
                }
                Item {
                    anchors.fill: parent
                    Rectangle { anchors.centerIn: parent; width: 58; height: 4; radius: 2
                                color: Qt.rgba(0.75, 0.9, 0.6, 0.55) }
                    Rectangle { anchors.centerIn: parent; width: 4; height: 58; radius: 2
                                color: Qt.rgba(0.75, 0.9, 0.6, 0.18) }
                    RotationAnimator on rotation {
                        from: index % 2 ? 0 : 360; to: index % 2 ? 360 : 0
                        duration: 140; loops: Animation.Infinite
                        running: splash.visible
                    }
                }
                Rectangle { anchors.centerIn: parent; width: 6; height: 6; radius: 3; color: "#9fd86a" }
            }
        }
    }

    // ── khung ngắm khoá mục tiêu (4 góc thu vào quanh drone) ────────────────
    Item {
        id: lockBox
        property real sz: splash.locked ? 214 : 300
        width: sz; height: sz
        x: splash.cx - sz / 2
        y: splash.cy - sz / 2
        opacity: 0
        Behavior on sz { NumberAnimation { duration: 380; easing.type: Easing.OutCubic } }
        readonly property color col: splash.locked ? "#ff3b3b" : splash.hud
        Repeater {
            model: 4
            Item {
                required property int index
                width: 26; height: 26
                x: index % 2 ? lockBox.width - width : 0
                y: index < 2 ? 0 : lockBox.height - height
                Rectangle { width: 26; height: 2; color: lockBox.col
                            y: index < 2 ? 0 : 24 }
                Rectangle { width: 2; height: 26; color: lockBox.col
                            x: index % 2 ? 24 : 0 }
            }
        }
        Text {
            anchors.bottom: parent.top; anchors.bottomMargin: 4
            anchors.horizontalCenter: parent.horizontalCenter
            text: splash.locked ? "◆ TARGET LOCK · UAV-01" : "ACQUIRING…"
            color: lockBox.col
            font.family: Theme.mono; font.pixelSize: 10; font.bold: true; font.letterSpacing: 2
        }
    }

    // ── góc trên: tiêu đề + đồng hồ ─────────────────────────────────────────
    Column {
        id: header
        anchors.left: parent.left; anchors.top: parent.top
        anchors.leftMargin: 24; anchors.topMargin: 20
        spacing: 2
        opacity: 0
        Text {
            textFormat: Text.StyledText
            color: "#e9e7ee"
            text: "GROUND<font color='#ff3b3b'>CTRL</font>"
            font.family: Theme.ui; font.pixelSize: 22; font.bold: true; font.letterSpacing: 4
        }
        Text { text: "TACTICAL UAV GROUND CONTROL STATION"; color: splash.hud
               font.family: Theme.mono; font.pixelSize: 9; font.letterSpacing: 2.5 }
    }
    Column {
        anchors.right: parent.right; anchors.top: parent.top
        anchors.rightMargin: 24; anchors.topMargin: 22
        spacing: 3
        opacity: header.opacity
        Text {
            id: clock
            anchors.right: parent.right
            color: splash.hud; font.family: Theme.mono; font.pixelSize: 12; font.bold: true
            text: Qt.formatTime(new Date(), "hh:mm:ss") + " L"
            Timer { interval: 250; running: splash.visible; repeat: true
                    onTriggered: clock.text = Qt.formatTime(new Date(), "hh:mm:ss") + " L" }
        }
        Text { anchors.right: parent.right; text: "BUILD " + updater.version; color: splash.hudDim
               font.family: Theme.mono; font.pixelSize: 9; font.letterSpacing: 1 }
    }

    // ── dòng kiểm tra hệ thống (dưới-trái) ─────────────────────────────────
    Column {
        anchors.left: parent.left; anchors.bottom: bar.top
        anchors.leftMargin: 24; anchors.bottomMargin: 12
        spacing: 3
        Repeater {
            model: splash.bootLog
            Row {
                required property string modelData
                required property int index
                visible: index < splash.lines
                spacing: 8
                Text { text: "> " + modelData; color: splash.hud
                       font.family: Theme.mono; font.pixelSize: 10; font.letterSpacing: 0.5 }
                Text { text: "[ OK ]"; color: "#37e0a0"
                       font.family: Theme.mono; font.pixelSize: 10; font.bold: true }
            }
        }
    }

    // ── thanh tiến trình phân đoạn ─────────────────────────────────────────
    Item {
        id: bar
        anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
        anchors.leftMargin: 24; anchors.rightMargin: 24; anchors.bottomMargin: 22
        height: 26
        opacity: header.opacity
        Row {
            id: segs
            anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom
            height: 8
            spacing: 3
            readonly property int n: 40
            Repeater {
                model: segs.n
                Rectangle {
                    required property int index
                    width: (segs.width - (segs.n - 1) * segs.spacing) / segs.n
                    height: 8
                    color: index < Math.round(splash.progress * segs.n) ? splash.hud : "#16210f"
                }
            }
        }
        Text {
            anchors.left: parent.left; anchors.top: parent.top
            text: splash.progress >= 1 ? "SYSTEM READY" : "SYSTEM INITIALIZING"
            color: splash.progress >= 1 ? "#37e0a0" : splash.hud
            font.family: Theme.mono; font.pixelSize: 10; font.bold: true; font.letterSpacing: 2
        }
        Text {
            anchors.right: parent.right; anchors.top: parent.top
            text: Math.round(splash.progress * 100) + "%"
            color: splash.hud; font.family: Theme.mono; font.pixelSize: 10; font.bold: true
        }
    }

    // ── tia quét ngang (scanline) chạy dọc màn ──────────────────────────────
    Rectangle {
        width: parent.width; height: 2
        color: Qt.rgba(0.62, 0.85, 0.42, 0.10)
        NumberAnimation on y { from: 0; to: splash.height; duration: 2200; loops: Animation.Infinite
                               running: splash.visible }
    }

    // chớp sáng khi khoá
    Rectangle { id: flash; anchors.fill: parent; color: "#9fd86a"; opacity: 0 }

    // ── kịch bản ────────────────────────────────────────────────────────────
    SequentialAnimation {
        id: intro
        running: true
        ParallelAnimation {
            NumberAnimation { target: header; property: "opacity"; to: 1; duration: 350 }
            NumberAnimation { target: radar; property: "opacity"; to: 1; duration: 600 }
            NumberAnimation { target: splash; property: "progress"; to: 0.25; duration: 900 }
        }
        ParallelAnimation {
            NumberAnimation { target: drone; property: "opacity"; to: 1; duration: 700 }
            NumberAnimation { target: drone; property: "scale"; to: 1; duration: 900; easing.type: Easing.OutBack }
            NumberAnimation { target: lockBox; property: "opacity"; to: 1; duration: 300 }
            NumberAnimation { target: splash; property: "lines"; to: 3; duration: 900 }
            NumberAnimation { target: splash; property: "progress"; to: 0.6; duration: 900 }
        }
        ScriptAction { script: splash.locked = true }
        SequentialAnimation {
            NumberAnimation { target: flash; property: "opacity"; to: 0.18; duration: 60 }
            NumberAnimation { target: flash; property: "opacity"; to: 0; duration: 220 }
        }
        ParallelAnimation {
            NumberAnimation { target: splash; property: "lines"; to: 6; duration: 1000 }
            NumberAnimation { target: splash; property: "progress"; to: 1; duration: 1100 }
        }
        PauseAnimation { duration: 600 }
        ScriptAction { script: splash.finish() }
    }

    SequentialAnimation {
        id: fadeOut
        ScriptAction { script: intro.stop() }
        ParallelAnimation {
            NumberAnimation { target: drone; property: "scale"; to: 1.6; duration: 450; easing.type: Easing.InCubic }
            NumberAnimation { target: splash; property: "opacity"; to: 0; duration: 450 }
        }
        ScriptAction { script: { splash.visible = false; splash.finished() } }
    }
}
