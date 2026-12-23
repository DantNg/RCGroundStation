// Nguồn video FPV dùng chung (singleton): tự tìm thiết bị quay USB (UVC) — ví dụ
// card capture HDMI UGREEN nối HDMI-out của kính FPV — và theo dõi cắm/rút nóng.
//
// Trên Pi 5 / CM5, /dev/video* còn có nhiều node nội bộ (pispbe, rpi-hevc-dec,
// rp1-cfe…) mà Qt cũng liệt kê là "camera"; nếu lấy defaultVideoInput có thể
// trúng node đó và màn đen. Vì vậy ta lọc bỏ các node nội bộ và ưu tiên tên
// giống thiết bị USB.
pragma Singleton
import QtQuick
import QtMultimedia

QtObject {
    id: vs

    // CameraView đặt cờ này khi khung hình đầu tiên tới (đang phát thật)
    property bool streaming: false
    // lỗi gần nhất của Camera (rỗng nếu ổn)
    property string error: ""

    property MediaDevices devices: MediaDevices {}

    readonly property var _skip: /pispbe|hevc|codec|isp|unicam|rp1-cfe|bcm2835|m2m|scaler|decoder|encoder/i
    readonly property var _usb: /usb|uvc|capture|ugreen|hdmi|cam|ms2109|macrosilicon/i

    // thiết bị được chọn (QCameraDevice) hoặc null
    readonly property var device: {
        const list = devices.videoInputs;
        let best = null, bestScore = -1;
        for (let i = 0; i < list.length; i++) {
            const d = list[i];
            const name = d.description + " " + d.id;
            if (_skip.test(name))
                continue;
            let score = 1;
            if (_usb.test(name)) score += 2;
            if (d.videoFormats.length > 0) score += 1;
            if (d.isDefault) score += 1;
            if (score > bestScore) { best = d; bestScore = score; }
        }
        return best;
    }
    readonly property bool present: device !== null
    readonly property string name: present ? device.description : ""

    // Chọn định dạng: ≥ 25 fps, rộng ≤ 1280 (giải mã MJPEG 1080p trên Pi tốn CPU),
    // ưu tiên độ phân giải lớn nhất, rồi fps cao hơn.
    function bestFormat(d) {
        if (!d || d.videoFormats.length === 0)
            return null;
        let best = null, bestScore = -1;
        for (let i = 0; i < d.videoFormats.length; i++) {
            const f = d.videoFormats[i];
            const w = f.resolution.width, h = f.resolution.height;
            const fps = f.maxFrameRate;
            let score = 0;
            if (fps >= 25) score += 1e7;
            if (w <= 1280) score += 5e6;
            score += Math.min(w * h, 1920 * 1080) + fps;
            if (score > bestScore) { best = f; bestScore = score; }
        }
        return best;
    }
}
