// Tab NẠP FW trong trang cài đặt: nạp firmware cho E77 (mLRS) và STM32 của tay
// điều khiển qua SWD bằng GPIO của Pi (openocd). File lấy từ ~/firmware/e77 và
// ~/firmware/stm32 trên Pi. Chọn file → NẠP → xác nhận; theo dõi giai đoạn + log.
// Dữ liệu từ context property `flasher` (FirmwareFlasher). Khoá khi drone đang ARM.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GroundCtrl

Item {
    id: page

    property string e77Sel: ""
    property string stmSel: ""

    // file RX của mLRS dành cho drone; tay điều khiển cần bản TX
    function looksRx(name) { return /(^|[-_.])rx([-_.]|$)/i.test(name) }
    function nameOf(path) { return path.substring(path.lastIndexOf("/") + 1) }

    function askFlash(target) {
        const path = target === "e77" ? e77Sel : stmSel
        const name = nameOf(path)
        let body = target === "e77"
            ? "Ghi " + name + " vào E77 (mLRS) qua SWD (GPIO26/6, NRST GPIO13). "
              + "Trong lúc nạp, radio mLRS ngừng: drone mất RC và telemetry. Mất khoảng 10–40 giây."
            : "Ghi " + name + " vào STM32 (" + (flasher.stm32Family === "f4" ? "STM32F4" : "STM32F7")
              + ") qua SWD (GPIO24/25). Trong lúc nạp, cần lái / công tắc / đo pin ngừng hoạt động."
        if (target === "e77" && looksRx(name))
            body += "\n\n⚠ Tên file có \"rx\" — đây có vẻ là bản cho ĐẦU THU trên drone. Tay điều khiển cần bản TX."
        body += "\n\nKhông rút nguồn khi đang nạp."
        confirm.ask("Nạp firmware " + (target === "e77" ? "E77" : "STM32") + "?", body,
                    "NẠP", target === "e77" && looksRx(name) ? Theme.danger : Theme.warn,
                    () => flasher.flash(target, path))
    }

    Component.onCompleted: flasher.refresh()
    onVisibleChanged: if (visible) flasher.refresh()

    // chọn sẵn file mới nhất khi danh sách đổi và lựa chọn cũ không còn
    Connections {
        target: flasher
        function onFilesChanged() {
            if (!flasher.e77Files.some(f => f.path === page.e77Sel))
                page.e77Sel = flasher.e77Files.length ? flasher.e77Files[0].path : ""
            if (!flasher.stm32Files.some(f => f.path === page.stmSel))
                page.stmSel = flasher.stm32Files.length ? flasher.stm32Files[0].path : ""
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        // ── không nạp được trên máy này ─────────────────────────────────────
        Rectangle {
            visible: !flasher.supported
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            radius: 6
            color: "#26ffb020"; border.color: Theme.warn
            Text { anchors.centerIn: parent; text: "⚠ " + flasher.unsupportedReason
                   color: Theme.warn; font.family: Theme.ui; font.pixelSize: 12 }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8

            FwCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                target: "e77"
                title: "E77 · mLRS (radio)"
                pins: "SWCLK 26 · SWDIO 6 · NRST 13"
                dir: flasher.e77Dir
                files: flasher.e77Files
                selected: page.e77Sel
                onPicked: p => page.e77Sel = p
            }
            FwCard {
                Layout.fillWidth: true
                Layout.fillHeight: true
                target: "stm32"
                title: "STM32 · tay điều khiển"
                pins: "SWCLK 24 · SWDIO 25"
                dir: flasher.stm32Dir
                files: flasher.stm32Files
                selected: page.stmSel
                onPicked: p => page.stmSel = p
            }
        }

        // ── tiến trình + log ────────────────────────────────────────────────
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 112
            radius: 8
            color: Theme.panelSolid
            border.color: flasher.result === "ok" ? Theme.accent
                          : flasher.result === "fail" ? Theme.danger : Theme.stroke

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 5

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Text {
                        text: flasher.target === "" ? "SẴN SÀNG"
                              : (flasher.target === "e77" ? "E77" : "STM32")
                                + (flasher.busy ? " · ĐANG NẠP" : flasher.result === "ok" ? " · XONG"
                                   : flasher.result === "fail" ? " · LỖI" : flasher.result === "cancel" ? " · ĐÃ HUỶ" : "")
                        color: flasher.result === "ok" ? Theme.accent
                               : flasher.result === "fail" ? Theme.dangerSoft
                               : flasher.busy ? Theme.warn : Theme.dim
                        font.family: Theme.mono; font.pixelSize: 11; font.bold: true; font.letterSpacing: 1
                    }
                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: flasher.phase
                        color: Theme.sub; font.family: Theme.ui; font.pixelSize: 11
                    }
                    FwBtn {
                        visible: flasher.busy
                        label: "HUỶ"
                        tint: Theme.danger
                        onActivated: confirm.ask("Huỷ nạp firmware?",
                                                 "Dừng giữa chừng có thể để chip không có firmware chạy được. "
                                                 + "Khi đó cần nạp lại.", "DỪNG", Theme.danger, () => flasher.cancel())
                    }
                }
                // thanh tiến trình
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 6
                    radius: 3
                    color: Theme.panel
                    Rectangle {
                        height: parent.height; radius: 3
                        width: parent.width * flasher.progress / 100
                        color: flasher.result === "fail" ? Theme.danger
                               : flasher.result === "ok" ? Theme.accent : Theme.warn
                        Behavior on width { NumberAnimation { duration: 200 } }
                    }
                }
                ScrollView {
                    id: logView
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    TextArea {
                        id: logText
                        readOnly: true
                        wrapMode: TextEdit.WrapAnywhere
                        text: flasher.log !== "" ? flasher.log
                              : "Chép file .hex / .elf / .bin vào hai thư mục trên Pi rồi bấm ↻ trên từng thẻ.\n"
                                + "E77: " + flasher.e77Dir + "\nSTM32: " + flasher.stm32Dir
                        color: flasher.log !== "" ? Theme.sub : Theme.dim
                        font.family: Theme.mono; font.pixelSize: 9
                        padding: 2
                        background: null
                        onTextChanged: cursorPosition = length // luôn cuộn xuống dòng mới
                    }
                }
            }
        }
    }

    // ── thẻ một chip: danh sách file + nút NẠP ──────────────────────────────
    component FwCard: Rectangle {
        id: card
        property string target
        property string title
        property string pins
        property string dir
        property var files: []
        property string selected
        signal picked(string path)

        readonly property bool mine: flasher.target === target
        radius: 8
        color: Theme.panelSolid
        border.color: mine && flasher.busy ? Theme.warn : Theme.stroke

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 8
            spacing: 5

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                ColumnLayout {
                    spacing: 0
                    Layout.fillWidth: true
                    Text { text: card.title; color: Theme.text; Layout.fillWidth: true; elide: Text.ElideRight
                           font.family: Theme.ui; font.pixelSize: 13; font.bold: true }
                    Text { text: "SWD · GPIO " + card.pins; color: Theme.dim; Layout.fillWidth: true
                           font.family: Theme.mono; font.pixelSize: 9 }
                }
                // STM32: chọn dòng chip cho openocd
                Row {
                    visible: card.target === "stm32"
                    spacing: 4
                    Repeater {
                        model: [ { k: "f7", t: "F7" }, { k: "f4", t: "F4" } ]
                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool sel: flasher.stm32Family === modelData.k
                            width: 34; height: 26; radius: 5
                            color: sel ? "#143327" : Theme.panel
                            border.color: sel ? Theme.accent : Theme.strokeBtn
                            Text { anchors.centerIn: parent; text: modelData.t
                                   color: parent.sel ? Theme.accent : Theme.sub
                                   font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
                            MouseArea { anchors.fill: parent; enabled: !flasher.busy
                                        onClicked: flasher.stm32Family = modelData.k }
                        }
                    }
                }
                Rectangle {
                    width: 30; height: 26; radius: 5
                    color: rfMa.pressed ? "#1d2520" : "transparent"
                    border.color: Theme.strokeBtn
                    Text { anchors.centerIn: parent; text: "↻"; color: Theme.text; font.pixelSize: 14 }
                    MouseArea { id: rfMa; anchors.fill: parent; onClicked: flasher.refresh() }
                }
            }

            // danh sách file
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: 6
                color: Theme.bg
                border.color: Theme.strokeSoft

                ListView {
                    id: list
                    anchors.fill: parent
                    anchors.margins: 3
                    clip: true
                    spacing: 3
                    model: card.files
                    boundsBehavior: Flickable.StopAtBounds
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool sel: card.selected === modelData.path
                        readonly property bool rx: card.target === "e77" && page.looksRx(modelData.name)
                        width: list.width
                        height: 34
                        radius: 5
                        color: sel ? "#143327" : (fMa.pressed ? "#18201b" : "transparent")
                        border.color: sel ? Theme.accent : "transparent"
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8; anchors.rightMargin: 8
                            spacing: 0
                            Text {
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                                text: modelData.name
                                color: parent.parent.sel ? Theme.accent : Theme.text
                                font.family: Theme.mono; font.pixelSize: 11; font.bold: parent.parent.sel
                            }
                            Text {
                                text: modelData.size + " · " + modelData.time + (parent.parent.rx ? " · ⚠ bản RX (drone)" : "")
                                color: parent.parent.rx ? Theme.warn : Theme.dim
                                font.family: Theme.mono; font.pixelSize: 9
                            }
                        }
                        MouseArea { id: fMa; anchors.fill: parent; enabled: !flasher.busy
                                    onClicked: card.picked(modelData.path) }
                    }
                }
                Text {
                    visible: card.files.length === 0
                    anchors.centerIn: parent
                    width: parent.width - 20
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WrapAnywhere
                    text: "Chưa có file .hex / .elf / .bin trong\n" + card.dir
                    color: Theme.dim; font.family: Theme.ui; font.pixelSize: 11
                }
            }

            FwBtn {
                Layout.fillWidth: true
                label: telemetry.armed ? "ĐANG ARM — KHOÁ NẠP"
                       : card.mine && flasher.busy ? "ĐANG NẠP… " + flasher.progress + "%"
                       : card.selected === "" ? "CHỌN FILE ĐỂ NẠP"
                       : "⚡ NẠP " + page.nameOf(card.selected)
                tint: Theme.warn
                enabled: flasher.supported && !flasher.busy && !telemetry.armed && card.selected !== ""
                onActivated: page.askFlash(card.target)
            }
        }
    }

    component FwBtn: Rectangle {
        property string label
        property color tint: Theme.accent
        signal activated()
        implicitWidth: Math.max(70, fbTxt.implicitWidth + 22); implicitHeight: 34; radius: 6
        color: Qt.rgba(tint.r, tint.g, tint.b, enabled ? 0.16 : 0.05)
        border.color: enabled ? tint : Theme.strokeBtn
        Text { id: fbTxt; anchors.centerIn: parent; width: Math.min(implicitWidth, parent.width - 12)
               elide: Text.ElideMiddle; horizontalAlignment: Text.AlignHCenter
               text: parent.label; color: parent.enabled ? parent.tint : Theme.dim
               font.family: Theme.mono; font.pixelSize: 12; font.bold: true }
        MouseArea { anchors.fill: parent; enabled: parent.enabled; onClicked: parent.activated() }
    }

    // ── hộp xác nhận ────────────────────────────────────────────────────────
    Popup {
        id: confirm
        property string title
        property string body
        property string okText
        property color okTint: Theme.accent
        property var okAction: null
        function ask(t, b, ok, tint, action) {
            title = t; body = b; okText = ok; okTint = tint; okAction = action
            open()
        }
        parent: page
        anchors.centerIn: parent
        width: Math.min(page.width - 40, 540)
        modal: true
        padding: 16
        background: Rectangle { radius: 10; color: "#fa0e1210"; border.color: confirm.okTint }
        contentItem: ColumnLayout {
            spacing: 12
            Text { text: confirm.title; color: Theme.text; font.family: Theme.ui; font.pixelSize: 15; font.bold: true }
            Text { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: confirm.body
                   color: Theme.sub; font.family: Theme.ui; font.pixelSize: 12 }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Item { Layout.fillWidth: true }
                FwBtn { label: "HUỶ"; tint: Theme.sub; onActivated: confirm.close() }
                FwBtn { label: confirm.okText; tint: confirm.okTint
                        onActivated: { confirm.close(); if (confirm.okAction) confirm.okAction() } }
            }
        }
    }
}
