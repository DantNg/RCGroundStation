// Xem lại một chuyến bay: video FPV (nếu có) + bản đồ đường bay + thông số theo
// thời gian, đồng bộ bằng một trục thời gian chung (t = ms từ lúc bắt đầu ghi).
import QtQuick
import QtQuick.Layouts
import QtLocation
import QtPositioning
import QtMultimedia
import GroundCtrl

Rectangle {
    id: root
    color: Theme.bg

    property var flight: null          // kết quả flightLog.load(id)
    property string title: ""
    signal closed()

    readonly property var rows: flight ? flight.rows : []
    readonly property var modes: flight ? flight.modes : []
    readonly property string videoUrl: flight && flight.video ? flight.video : ""
    readonly property real videoStart: flight ? flight.videoStartMs : -1
    readonly property real duration: rows.length > 0 ? rows[rows.length - 1][0] : 0
    readonly property var cols: flightLog.columns

    property real t: 0
    property bool playing: false
    property real speed: 1
    readonly property int idx: findIndex(t)
    readonly property var cur: rows.length > 0 ? rows[idx] : null

    function c(name) { return cols.indexOf(name) }
    function val(name) { return cur ? cur[c(name)] : 0 }
    function findIndex(tt) {
        let lo = 0, hi = rows.length - 1;
        if (hi < 0) return 0;
        while (lo < hi) {
            const mid = (lo + hi + 1) >> 1;
            if (rows[mid][0] <= tt) lo = mid; else hi = mid - 1;
        }
        return lo;
    }
    function fmtTime(ms) {
        const s = Math.max(0, Math.floor(ms / 1000));
        return String(Math.floor(s / 60)).padStart(2, "0") + ":" + String(s % 60).padStart(2, "0");
    }

    // đường bay
    readonly property var track: {
        const out = [], la = c("lat"), lo = c("lon");
        for (let i = 0; i < rows.length; i++)
            if (rows[i][la] !== 0 || rows[i][lo] !== 0)
                out.push(QtPositioning.coordinate(rows[i][la], rows[i][lo]));
        return out;
    }

    onFlightChanged: { t = 0; playing = false; speed = 1; fitLater.restart() }
    // thu khung bản đồ vừa đường bay (đợi bản đồ có kích thước thật)
    Timer {
        id: fitLater; interval: 150
        onTriggered: {
            if (root.track.length === 0) return;
            if (map.width <= 0) { restart(); return; }
            map.fitViewportToGeoShape(QtPositioning.rectangle(root.track), 40);
            if (map.zoomLevel > 18) map.zoomLevel = 18;
        }
    }

    // đồng hồ phát
    Timer {
        interval: 100; repeat: true; running: root.playing
        onTriggered: {
            root.t = Math.min(root.duration, root.t + 100 * root.speed);
            if (root.t >= root.duration) root.playing = false;
        }
    }

    // ── video ───────────────────────────────────────────────────────────────
    readonly property bool inVideo: videoUrl !== "" && videoStart >= 0 && t >= videoStart
                                    && (player.duration <= 0 || t - videoStart < player.duration)
    MediaPlayer {
        id: player
        source: root.videoUrl
        videoOutput: vout
        playbackRate: root.speed
    }
    function syncVideo() {
        if (videoUrl === "") return;
        if (!inVideo) { if (player.playbackState === MediaPlayer.PlayingState) player.pause(); return; }
        const want = t - videoStart;
        if (Math.abs(player.position - want) > 500) player.position = want;
        if (playing && player.playbackState !== MediaPlayer.PlayingState) player.play();
        if (!playing && player.playbackState === MediaPlayer.PlayingState) player.pause();
    }
    onTChanged: syncVideo()
    onPlayingChanged: syncVideo()

    ColumnLayout {
        anchors.fill: parent
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: Math.max(100, root.height - 46)
            spacing: 6

            // video
            Rectangle {
                visible: root.videoUrl !== ""
                Layout.fillHeight: true
                Layout.preferredWidth: parent.width * 0.55
                radius: 6; color: "#000000"; border.color: Theme.stroke; clip: true
                VideoOutput { id: vout; anchors.fill: parent; fillMode: VideoOutput.PreserveAspectFit }
                Text {
                    anchors.centerIn: parent
                    visible: !root.inVideo
                    text: root.t < root.videoStart ? "VIDEO BẮT ĐẦU LÚC " + root.fmtTime(root.videoStart) : "HẾT VIDEO"
                    color: Theme.dim; font.family: Theme.mono; font.pixelSize: 11
                }
            }

            // bản đồ đường bay (dùng chung bộ đệm tile offline)
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: 6; color: Theme.view; border.color: Theme.stroke; clip: true

                Plugin {
                    id: plug
                    name: "osm"
                    PluginParameter { name: "osm.mapping.providersrepository.address"; value: mapProvidersUrl }
                    PluginParameter { name: "osm.mapping.highdpi_tiles"; value: "false" }
                    PluginParameter { name: "osm.useragent"; value: "LiteGCS-QML/1.0 (ground station)" }
                    PluginParameter { name: "osm.mapping.cache.directory"; value: mapCache.directory }
                    PluginParameter { name: "osm.mapping.cache.disk.cost_strategy"; value: "bytesize" }
                    PluginParameter { name: "osm.mapping.cache.disk.size"; value: String(mapCacheDiskBytes) }
                }
                Map {
                    id: map
                    anchors.fill: parent
                    plugin: plug
                    copyrightsVisible: false
                    zoomLevel: 17
                    maximumZoomLevel: 19
                    center: root.track.length > 0 ? root.track[0] : QtPositioning.coordinate(21.0278, 105.8342)
                    function selectSatellite() {
                        for (let i = 0; i < supportedMapTypes.length; i++)
                            if (supportedMapTypes[i].style === MapType.SatelliteMapDay) { activeMapType = supportedMapTypes[i]; return; }
                    }
                    onSupportedMapTypesChanged: selectSatellite()
                    Component.onCompleted: selectSatellite()

                    DragHandler {
                        target: null
                        property real lx: 0
                        property real ly: 0
                        onActiveChanged: if (active) { lx = 0; ly = 0 }
                        onTranslationChanged: { map.pan(lx - translation.x, ly - translation.y); lx = translation.x; ly = translation.y }
                    }
                    PinchHandler {
                        target: null
                        property real z0: 0
                        onActiveChanged: if (active) z0 = map.zoomLevel
                        onActiveScaleChanged: map.zoomLevel = Math.max(2, Math.min(19, z0 + Math.log2(activeScale)))
                    }
                    WheelHandler {
                        onWheel: (ev) => map.zoomLevel = Math.max(2, Math.min(19, map.zoomLevel + (ev.angleDelta.y > 0 ? 0.5 : -0.5)))
                    }

                    MapPolyline {
                        line.width: 3
                        line.color: "#d9ff3b3b"
                        path: root.track
                    }
                    MapQuickItem {
                        visible: root.track.length > 0
                        coordinate: root.track.length > 0 ? root.track[0] : QtPositioning.coordinate()
                        anchorPoint.x: 7; anchorPoint.y: 7
                        sourceItem: Rectangle { width: 14; height: 14; rotation: 45; color: "#2937e0a0"; border.color: Theme.accent; border.width: 1.5 }
                    }
                    MapQuickItem {
                        visible: root.cur !== null && (root.val("lat") !== 0 || root.val("lon") !== 0)
                        coordinate: QtPositioning.coordinate(root.val("lat"), root.val("lon"))
                        anchorPoint.x: 12; anchorPoint.y: 12
                        // xoay item CON: MapQuickItem tự đặt transform cho sourceItem,
                        // xoay chính sourceItem làm mũi tên lệch khỏi toạ độ
                        sourceItem: Item {
                            width: 24; height: 24
                            Canvas {
                                anchors.fill: parent
                                rotation: root.val("heading")
                                onPaint: {
                                    const ctx = getContext("2d");
                                    ctx.beginPath(); ctx.moveTo(12, 1); ctx.lineTo(21, 21); ctx.lineTo(12, 16); ctx.lineTo(3, 21); ctx.closePath();
                                    ctx.fillStyle = "#37e0a0"; ctx.fill(); ctx.strokeStyle = "#ffffff"; ctx.lineWidth = 1.2; ctx.stroke();
                                }
                            }
                        }
                    }
                }
                Text {
                    anchors.centerIn: parent
                    visible: root.track.length === 0
                    text: "KHÔNG CÓ TOẠ ĐỘ GPS TRONG LOG"
                    color: Theme.dim; font.family: Theme.mono; font.pixelSize: 11
                }

                // thông số tại thời điểm t
                Column {
                    x: 8; y: 8; spacing: 3
                    Repeater {
                        model: [
                            ["MODE", () => (root.modes[root.idx] || "—") + (root.val("armed") ? " · ARMED" : "")],
                            ["ALT", () => root.val("altRel").toFixed(1) + " m"],
                            ["SPD", () => root.val("groundspeed").toFixed(1) + " m/s"],
                            ["HDG", () => Math.round(root.val("heading")) + "°"],
                            ["BAT", () => root.val("battVolt").toFixed(2) + " V · " + Math.round(root.val("battPct")) + "%"],
                            ["GPS", () => Math.round(root.val("satellites")) + " sat"],
                            ["LINK", () => Math.round(root.val("linkPct")) + "%" + (root.val("rssi") !== 0 ? " · " + Math.round(root.val("rssi")) + " dBm" : "")]
                        ]
                        delegate: Rectangle {
                            required property var modelData
                            width: rowTxt.implicitWidth + 12; height: 18; radius: 3; color: "#cc060a09"
                            Text {
                                id: rowTxt
                                anchors.centerIn: parent
                                text: modelData[0] + "  " + (root.cur ? modelData[1]() : "—")
                                color: Theme.text; font.family: Theme.mono; font.pixelSize: 10
                            }
                        }
                    }
                }
            }
        }

        // ── thanh điều khiển ───────────────────────────────────────────────
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            spacing: 8

            Btn { label: "◀ DANH SÁCH"; onClicked: { root.playing = false; player.stop(); root.closed() } }
            Btn { label: root.playing ? "❚❚" : "▶"; wide: 44; accent: true
                  onClicked: { if (root.t >= root.duration) root.t = 0; root.playing = !root.playing } }
            Btn { label: root.speed + "×"; wide: 44
                  onClicked: root.speed = root.speed >= 8 ? 1 : root.speed * 2 }
            Text { text: root.fmtTime(root.t); color: Theme.text; font.family: Theme.mono; font.pixelSize: 12 }

            // thanh thời gian (chạm / kéo để tua)
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width; height: 6; radius: 3; color: Theme.panel; border.color: Theme.stroke
                    // đoạn có video
                    Rectangle {
                        visible: root.videoUrl !== "" && root.duration > 0 && root.videoStart >= 0
                        x: parent.width * root.videoStart / Math.max(1, root.duration)
                        width: player.duration > 0 ? Math.min(parent.width - x, parent.width * player.duration / Math.max(1, root.duration))
                                                   : parent.width - x
                        height: parent.height; radius: 3; color: "#3337e0a0"
                    }
                    Rectangle {
                        width: parent.width * root.t / Math.max(1, root.duration)
                        height: parent.height; radius: 3; color: Theme.accent
                    }
                }
                Rectangle {
                    x: parent.width * root.t / Math.max(1, root.duration) - 8
                    anchors.verticalCenter: parent.verticalCenter
                    width: 16; height: 16; radius: 8; color: Theme.accent
                }
                MouseArea {
                    anchors.fill: parent
                    function seek(mx) { root.t = Math.max(0, Math.min(1, mx / width)) * root.duration }
                    onPressed: (m) => seek(m.x)
                    onPositionChanged: (m) => seek(m.x)
                }
            }
            Text { text: root.fmtTime(root.duration); color: Theme.dim; font.family: Theme.mono; font.pixelSize: 12 }
        }
    }

    component Btn: Rectangle {
        property string label
        property int wide: 0
        property bool accent: false
        signal clicked()
        implicitWidth: wide > 0 ? wide : bt.implicitWidth + 18
        implicitHeight: 34; radius: 6
        color: ma.pressed ? "#2637e0a0" : (accent ? "#1437e0a0" : Theme.panel)
        border.color: accent ? Theme.accent : Theme.strokeBtn
        Text { id: bt; anchors.centerIn: parent; text: parent.label; color: parent.accent ? Theme.accent : Theme.text
               font.family: Theme.mono; font.pixelSize: 11; font.bold: true }
        MouseArea { id: ma; anchors.fill: parent; onClicked: parent.clicked() }
    }
}
