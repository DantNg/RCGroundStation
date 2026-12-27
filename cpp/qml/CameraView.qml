// Vùng xem CAM — hình FPV từ thiết bị quay USB (card capture HDMI cắm HDMI-out
// của kính FPV, hoặc webcam), tự nhận qua VideoSource; phủ overlay theo mockup:
// reticle 4 góc, REC + đồng hồ, badge SPD/ALT hai bên, hướng dưới.
import QtQuick
import QtMultimedia
import GroundCtrl

Item {
    id: root
    property bool active: true
    clip: true

    // thiết bị quay USB (card capture HDMI / webcam) — tự nhận, cắm/rút nóng
    readonly property bool hasCamera: VideoSource.present

    // nền sọc khi không có feed
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#0c100e" }
            GradientStop { position: 0.5; color: "#0a0d0b" }
            GradientStop { position: 1.0; color: "#0c100e" }
        }
    }

    CaptureSession {
        camera: Camera {
            id: cam
            cameraDevice: VideoSource.present ? VideoSource.device : mediaDefault.defaultVideoInput
            // chạy cả khi đang ở MAP/HUD nếu đang ghi chuyến bay (để ghi video)
            active: (root.active || root.wantRec) && root.hasCamera
            onCameraDeviceChanged: root.applyFormat()
            onErrorOccurred: (err, msg) => {
                VideoSource.error = msg;
                console.warn("camera:", msg);
                retry.restart();
            }
            onActiveChanged: if (!active) VideoSource.streaming = false
        }
        videoOutput: view
        // ghi video FPV cùng nhật ký bay (FlightRecorder: flightLog.videoPath)
        recorder: MediaRecorder {
            id: rec
            quality: MediaRecorder.NormalQuality
            encodingMode: MediaRecorder.ConstantQualityEncoding
            mediaFormat {
                fileFormat: MediaFormat.MPEG4
                videoCodec: MediaFormat.VideoCodec.H264
            }
            onRecorderStateChanged: {
                if (recorderState === MediaRecorder.RecordingState)
                    flightLog.videoStarted(actualLocation.toString());
                else if (recorderState === MediaRecorder.StoppedState)
                    flightLog.videoStopped();
            }
            onErrorOccurred: (err, msg) => console.warn("recorder:", msg)
        }
    }
    MediaDevices { id: mediaDefault }

    // đang ghi chuyến bay + có thiết bị quay → ghi video khi đã có hình
    readonly property bool wantRec: flightLog.recording && root.hasCamera
    function syncRec() {
        if (wantRec && VideoSource.streaming && rec.recorderState === MediaRecorder.StoppedState) {
            const p = flightLog.videoPath;
            rec.outputLocation = (p.startsWith("/") ? "file://" : "file:///") + p;
            rec.record();
        } else if (!wantRec && rec.recorderState !== MediaRecorder.StoppedState) {
            rec.stop();
        }
    }
    onWantRecChanged: syncRec()
    Connections { target: VideoSource; function onStreamingChanged() { root.syncRec() } }

    function applyFormat() {
        const f = VideoSource.bestFormat(cam.cameraDevice);
        if (f) cam.cameraFormat = f;
    }
    Component.onCompleted: applyFormat()

    // lỗi (rút cáp, thiết bị bận…) → thử mở lại sau 2 s
    Timer {
        id: retry
        interval: 2000
        onTriggered: {
            if (!(root.active || root.wantRec) || !root.hasCamera) return;
            cam.active = false;
            root.applyFormat();
            cam.active = Qt.binding(() => (root.active || root.wantRec) && root.hasCamera);
        }
    }

    // có khung hình tới → đang phát; quá 1.5 s không có khung → coi như mất hình
    Connections {
        target: view.videoSink
        function onVideoFrameChanged() {
            if (!VideoSource.streaming) { VideoSource.streaming = true; VideoSource.error = ""; }
            frameWatch.restart();
        }
    }
    Timer { id: frameWatch; interval: 1500; onTriggered: VideoSource.streaming = false }

    VideoOutput {
        id: view
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectFit
        visible: root.hasCamera && root.active
    }

    // placeholder khi chưa có camera
    Column {
        anchors.centerIn: parent
        spacing: 6
        visible: !view.visible
        Text { text: "◉ CAMERA FEED"; color: "#5c6560"; font.family: Theme.mono; font.pixelSize: 12; font.letterSpacing: 4
               anchors.horizontalCenter: parent.horizontalCenter }
        Text { text: "NO INPUT · CẮM CARD CAPTURE HDMI / WEBCAM USB"; color: "#454d49"; font.family: Theme.mono; font.pixelSize: 9; font.letterSpacing: 1
               anchors.horizontalCenter: parent.horizontalCenter }
    }

    // có thiết bị nhưng chưa có hình (đang mở / mất tín hiệu HDMI)
    Text {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: 60
        visible: root.hasCamera && root.active && !VideoSource.streaming
        text: VideoSource.error !== "" ? "⚠ " + VideoSource.error : "◌ ĐANG MỞ " + VideoSource.name.toUpperCase() + "…"
        color: VideoSource.error !== "" ? Theme.warn : "#8a938d"
        font.family: Theme.mono; font.pixelSize: 10; font.letterSpacing: 1
    }

    // ── reticle giữa ────────────────────────────────────────────────────────
    Item {
        anchors.centerIn: parent
        width: 80; height: 80
        property color rc: "#d9ff3b3b"
        Repeater {
            model: [ [0,0,1,1], [1,0,-1,1], [0,1,1,-1], [1,1,-1,-1] ]
            delegate: Item {
                required property var modelData
                width: 16; height: 16
                x: modelData[0] * (parent.width - 16)
                y: modelData[1] * (parent.height - 16)
                Rectangle { width: 16; height: 2; color: parent.parent.rc
                            y: modelData[3] > 0 ? 0 : parent.height - 2 }
                Rectangle { width: 2; height: 16; color: parent.parent.rc
                            x: modelData[2] > 0 ? 0 : parent.width - 2 }
            }
        }
        Rectangle { anchors.centerIn: parent; width: 5; height: 5; radius: 2.5; color: Theme.danger }
    }

    // ── REC + đồng hồ (trên-trái) ───────────────────────────────────────────
    Row {
        x: 10; y: 10; spacing: 6
        visible: flightLog.recording
        Rectangle {
            width: 8; height: 8; radius: 4; color: "#ff4d4d"; anchors.verticalCenter: parent.verticalCenter
            SequentialAnimation on opacity {
                loops: Animation.Infinite
                NumberAnimation { to: 0.2; duration: 550 }
                NumberAnimation { to: 1.0; duration: 550 }
            }
        }
        Text { text: "REC " + flightLog.elapsed + (rec.recorderState === MediaRecorder.RecordingState ? " · VIDEO" : ""); color: "#ff6b6b"
               font.family: Theme.mono; font.pixelSize: 10; anchors.verticalCenter: parent.verticalCenter }
    }

    // ── badge SPD (trái) ────────────────────────────────────────────────────
    SideBadge {
        anchors.left: parent.left; anchors.leftMargin: 10; anchors.verticalCenter: parent.verticalCenter
        caption: "SPD"; value: telemetry.groundspeed.toFixed(1); valueColor: Theme.accent
    }
    // ── badge ALT (phải) ────────────────────────────────────────────────────
    SideBadge {
        anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
        caption: "ALT"; value: telemetry.altRel.toFixed(0); valueColor: Theme.text
    }

    // ── hướng (dưới-giữa) ───────────────────────────────────────────────────
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 10
        width: hdgTxt.implicitWidth + 24; height: 20; radius: 4
        color: "#b8060c0a"; border.color: "#24ffffff"
        Text {
            id: hdgTxt; anchors.centerIn: parent
            text: Math.round(telemetry.heading) + "° " + root.cardinal(telemetry.heading)
            color: Theme.text; font.family: Theme.mono; font.pixelSize: 11
        }
    }

    function cardinal(h) {
        const dirs = ["N","NE","E","SE","S","SW","W","NW"];
        return dirs[Math.round((((h % 360) + 360) % 360) / 45) % 8];
    }

    component SideBadge: Rectangle {
        property string caption
        property string value
        property color valueColor: Theme.text
        width: 58; height: 44; radius: 5
        color: "#b8060c0a"; border.color: "#24ffffff"
        Column {
            anchors.centerIn: parent; spacing: 1
            Text { text: caption; color: "#8a938d"; font.family: Theme.mono; font.pixelSize: 8
                   anchors.horizontalCenter: parent.horizontalCenter }
            Text { text: value; color: valueColor; font.family: Theme.mono; font.pixelSize: 16; font.bold: true
                   anchors.horizontalCenter: parent.horizontalCenter }
        }
    }
}
