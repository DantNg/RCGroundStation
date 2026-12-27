// Tab NHẬT KÝ BAY (CÀI ĐẶT): bật/tắt tự ghi khi ARM, ghi tay, danh sách các
// chuyến bay đã ghi (telemetry + video FPV) và mở lại để xem (FlightReplay.qml).
import QtQuick
import QtQuick.Layouts
import GroundCtrl

Item {
    id: root

    property string confirmDelete: ""

    function fmtDur(ms) {
        const s = Math.round((ms || 0) / 1000);
        return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0");
    }
    function fmtStart(iso) {
        const d = new Date(iso);
        if (isNaN(d.getTime())) return iso;
        const p = (n) => String(n).padStart(2, "0");
        return p(d.getDate()) + "/" + p(d.getMonth() + 1) + "  " + p(d.getHours()) + ":" + p(d.getMinutes());
    }

    Component.onCompleted: {
        flightLog.refresh();
        // --log-replay (thử nghiệm / chụp màn hình): mở luôn chuyến mới nhất
        if (Qt.application.arguments.indexOf("--log-replay") >= 0 && flightLog.flights.length > 0) {
            replay.flight = flightLog.load(flightLog.flights[0].id);
            replay.visible = true;
            replay.t = replay.duration / 2;
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8
        visible: !replay.visible

        // ── điều khiển ghi ─────────────────────────────────────────────────
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Rectangle {
                implicitWidth: autoRow.implicitWidth + 20; implicitHeight: 36; radius: 6
                color: flightLog.autoRecord ? "#1437e0a0" : Theme.panel
                border.color: flightLog.autoRecord ? Theme.accent : Theme.strokeBtn
                Row {
                    id: autoRow
                    anchors.centerIn: parent; spacing: 8
                    Rectangle {
                        width: 30; height: 16; radius: 8; anchors.verticalCenter: parent.verticalCenter
                        color: flightLog.autoRecord ? Theme.accent : "#2a312b"
                        Rectangle { width: 12; height: 12; radius: 6; y: 2; x: flightLog.autoRecord ? 16 : 2; color: "#ffffff" }
                    }
                    Text { text: "TỰ GHI KHI ARM"; color: Theme.text; anchors.verticalCenter: parent.verticalCenter
                           font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
                }
                MouseArea { anchors.fill: parent; onClicked: flightLog.autoRecord = !flightLog.autoRecord }
            }

            Rectangle {
                implicitWidth: recTxt.implicitWidth + 22; implicitHeight: 36; radius: 6
                color: recMa.pressed ? "#33ff3b3b" : (flightLog.recording ? "#26ff3b3b" : Theme.panel)
                border.color: Theme.danger
                Text {
                    id: recTxt
                    anchors.centerIn: parent
                    text: flightLog.recording ? "■ DỪNG GHI  " + flightLog.elapsed : "● GHI NGAY"
                    color: Theme.danger; font.family: Theme.mono; font.pixelSize: 11; font.bold: true
                }
                MouseArea { id: recMa; anchors.fill: parent
                            onClicked: flightLog.recording ? flightLog.stop() : flightLog.start("manual") }
            }

            Text {
                Layout.fillWidth: true
                text: flightLog.recording
                      ? (flightLog.videoActive ? "đang ghi telemetry + VIDEO" : "đang ghi telemetry" + (VideoSource.present ? " (chờ hình…)" : " · không có thiết bị quay"))
                      : "Video ghi khi có card capture / webcam · lưu ở " + flightLog.directory
                color: Theme.sub; font.family: Theme.mono; font.pixelSize: 9
                elide: Text.ElideMiddle
            }
        }

        // ── danh sách chuyến bay ───────────────────────────────────────────
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 8; color: Theme.panelSolid; border.color: Theme.stroke; clip: true

            Text {
                anchors.centerIn: parent
                visible: flightLog.flights.length === 0
                text: "CHƯA CÓ CHUYẾN BAY NÀO ĐƯỢC GHI"
                color: Theme.dim; font.family: Theme.mono; font.pixelSize: 11
            }

            ListView {
                id: list
                anchors.fill: parent
                anchors.margins: 6
                spacing: 4
                model: flightLog.flights
                boundsBehavior: Flickable.StopAtBounds

                delegate: Rectangle {
                    required property var modelData
                    width: list.width; height: 44; radius: 6
                    color: Theme.panel; border.color: Theme.strokeBtn

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10; anchors.rightMargin: 6
                        spacing: 10
                        Text { text: root.fmtStart(modelData.start); color: Theme.text
                               font.family: Theme.mono; font.pixelSize: 12; font.bold: true }
                        Text { text: "⏱ " + root.fmtDur(modelData.durationMs); color: Theme.sub
                               font.family: Theme.mono; font.pixelSize: 10 }
                        Text { text: "▲ " + (modelData.maxAlt || 0).toFixed(0) + " m"; color: Theme.sub
                               font.family: Theme.mono; font.pixelSize: 10 }
                        Text { text: "↔ " + ((modelData.distance || 0) >= 1000 ? ((modelData.distance / 1000).toFixed(2) + " km")
                                                                              : ((modelData.distance || 0).toFixed(0) + " m"))
                               color: Theme.sub; font.family: Theme.mono; font.pixelSize: 10 }
                        Text { text: modelData.hasVideo ? "🎥 VIDEO" : ""; color: Theme.accent
                               font.family: Theme.mono; font.pixelSize: 10; font.bold: true }
                        Text { text: modelData.complete === false ? "⚠ chưa đóng" : ""; color: Theme.warn
                               font.family: Theme.mono; font.pixelSize: 9 }
                        Item { Layout.fillWidth: true }
                        Text { text: (modelData.sizeMB || 0).toFixed(1) + " MB"; color: Theme.dim
                               font.family: Theme.mono; font.pixelSize: 9 }

                        Rectangle {
                            implicitWidth: 64; implicitHeight: 32; radius: 6
                            color: viewMa.pressed ? "#2637e0a0" : "#1437e0a0"; border.color: Theme.accent
                            Text { anchors.centerIn: parent; text: "▶ XEM"; color: Theme.accent
                                   font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
                            MouseArea {
                                id: viewMa; anchors.fill: parent
                                onClicked: {
                                    replay.title = root.fmtStart(modelData.start);
                                    replay.flight = flightLog.load(modelData.id);
                                    replay.visible = true;
                                }
                            }
                        }
                        Rectangle {
                            readonly property bool armed: root.confirmDelete === modelData.id
                            implicitWidth: armed ? 64 : 32; implicitHeight: 32; radius: 6
                            color: armed ? "#33ff3b3b" : "transparent"; border.color: armed ? Theme.danger : Theme.stroke
                            Text { anchors.centerIn: parent; text: parent.armed ? "XOÁ?" : "✕"; color: Theme.danger
                                   font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    if (parent.armed) { flightLog.remove(modelData.id); root.confirmDelete = ""; }
                                    else { root.confirmDelete = modelData.id; confirmReset.restart(); }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    Timer { id: confirmReset; interval: 3000; onTriggered: root.confirmDelete = "" }

    FlightReplay {
        id: replay
        anchors.fill: parent
        visible: false
        onClosed: { visible = false; flight = null }
    }
}
