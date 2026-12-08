// Icon pin nhỏ cho thanh trạng thái: biểu tượng nguồn (tay cầm / drone) + cục pin
// có vạch mức + "%". Màu: xanh > 50 %, vàng > 20 %, đỏ (nhấp nháy khi cạn).
//   kind   "rc" (tay điều khiển) | "drone"
//   pct    0..100, -1 = chưa biết
//   volt   V hiển thị thay % khi chỉ có điện áp (0 = không)
//   usb    đang chạy nguồn USB (không có pin)
//   crit   trạng thái pin cạn do thiết bị báo (nhấp nháy dù % chưa thấp)
import QtQuick
import GroundCtrl

Row {
    id: badge
    property string kind: "drone"
    property int pct: -1
    property real volt: 0
    property bool usb: false
    property bool crit: false

    readonly property bool known: pct >= 0
    readonly property color level: usb ? Theme.sub
                                   : !known ? Theme.dim
                                   : (crit || pct <= 20) ? Theme.danger
                                   : pct <= 50 ? Theme.warn : Theme.accent
    readonly property bool alarm: !usb && known && (crit || pct <= 20)

    spacing: 4
    height: 20

    // ── biểu tượng nguồn ───────────────────────────────────────────────────
    Canvas {
        id: glyph
        anchors.verticalCenter: parent.verticalCenter
        width: 16; height: 14
        property color ink: badge.known || badge.usb ? Theme.text : Theme.dim
        onInkChanged: requestPaint()
        onPaint: {
            const c = getContext("2d")
            c.reset()
            c.strokeStyle = ink
            c.fillStyle = ink
            c.lineWidth = 1.3
            if (badge.kind === "rc") {
                // tay cầm: thân bo góc + 2 cần lái + ăng-ten
                c.beginPath(); c.moveTo(12.5, 4); c.lineTo(14.5, 0.8); c.stroke()
                c.beginPath()
                c.moveTo(3, 4.5); c.lineTo(13, 4.5)
                c.arcTo(15, 4.5, 15, 6.5, 2); c.lineTo(15, 11.5)
                c.arcTo(15, 13.5, 13, 13.5, 2); c.lineTo(3, 13.5)
                c.arcTo(1, 13.5, 1, 11.5, 2); c.lineTo(1, 6.5)
                c.arcTo(1, 4.5, 3, 4.5, 2); c.closePath(); c.stroke()
                c.beginPath(); c.arc(5, 9, 1.7, 0, 2 * Math.PI); c.fill()
                c.beginPath(); c.arc(11, 9, 1.7, 0, 2 * Math.PI); c.fill()
            } else {
                // drone 4 cánh: chữ X + 4 vòng cánh quạt + thân
                c.beginPath(); c.moveTo(3.5, 3.5); c.lineTo(12.5, 10.5)
                c.moveTo(12.5, 3.5); c.lineTo(3.5, 10.5); c.stroke()
                const r = [[3.2, 3.2], [12.8, 3.2], [3.2, 10.8], [12.8, 10.8]]
                for (let i = 0; i < 4; ++i) {
                    c.beginPath(); c.arc(r[i][0], r[i][1], 2.6, 0, 2 * Math.PI); c.stroke()
                }
                c.fillRect(6.4, 5.4, 3.2, 3.2)
            }
        }
    }

    // ── cục pin ────────────────────────────────────────────────────────────
    Item {
        anchors.verticalCenter: parent.verticalCenter
        width: 25; height: 12
        Rectangle {
            id: body
            width: 22; height: 12; radius: 2.5
            color: "transparent"
            border.color: badge.known ? badge.level : "#4a534d"
            border.width: 1.2
            Rectangle {
                visible: badge.known && !badge.usb
                x: 2; y: 2; height: parent.height - 4; radius: 1
                width: Math.max(badge.pct > 0 ? 2 : 0, (parent.width - 4) * Math.min(100, badge.pct) / 100)
                color: badge.level
            }
            // chạy USB: tia sét
            Text {
                visible: badge.usb
                anchors.centerIn: parent
                text: "⚡"; color: Theme.sub; font.pixelSize: 9
            }
        }
        Rectangle { // núm pin
            anchors.left: body.right; anchors.leftMargin: 0.5
            anchors.verticalCenter: body.verticalCenter
            width: 2; height: 5; radius: 1
            color: badge.known ? badge.level : "#4a534d"
        }
        SequentialAnimation on opacity {
            running: badge.alarm
            loops: Animation.Infinite
            onStopped: parent.opacity = 1
            NumberAnimation { to: 0.3; duration: 450 }
            NumberAnimation { to: 1; duration: 450 }
        }
    }

    Text {
        anchors.verticalCenter: parent.verticalCenter
        text: badge.usb ? "USB"
              : badge.known ? badge.pct + "%"
              : badge.volt > 0 ? badge.volt.toFixed(1) + "V" : "—"
        color: badge.known ? (badge.alarm ? Theme.dangerSoft : Theme.text) : Theme.dim
        font.family: Theme.mono; font.pixelSize: 11
    }
}
