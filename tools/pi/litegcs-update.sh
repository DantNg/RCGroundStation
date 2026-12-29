#!/bin/bash
# Tự cập nhật LiteGCS trên Raspberry Pi OS: lấy commit mới nhất của nhánh hiện
# tại, build lại cpp/build/LiteGCS. KHÔNG khởi động lại app — app thấy trạng
# thái "ready" trong ~/.lite_gcs/update.json và hỏi người dùng (khoá khi ARM).
#
# An toàn:
#   * chỉ fast-forward (không đè thay đổi local; nhánh lệch ⇒ báo, không làm gì)
#   * build lỗi ⇒ đưa mã nguồn về commit cũ (git reset --keep), binary cũ giữ nguyên
#   * flock: không chạy chồng
#
# Gọi bởi litegcs-session.sh (lúc khởi động + mỗi 30 phút) hoặc nút KIỂM TRA trong app.

set -u

REPO="$(cd "$(dirname "$0")/../.." && pwd)"
DIR="$HOME/.lite_gcs"
STATUS="$DIR/update.json"
LOG="$DIR/update.log"
BUILT="$REPO/cpp/build/.litegcs_built_commit"   # commit của lần build thành công gần nhất

mkdir -p "$DIR"
exec 9>"$DIR/update.lock"
flock -n 9 || exit 0

# log gọn: giữ ~200 KB cuối
[ -f "$LOG" ] && [ "$(stat -c %s "$LOG")" -gt 400000 ] && tail -c 200000 "$LOG" > "$LOG.tmp" && mv "$LOG.tmp" "$LOG"
echo "=== $(date '+%F %T')" >> "$LOG"

status() { # state commit message
	local msg="${3//\"/\'}"
	printf '{"state":"%s","commit":"%s","message":"%s","time":"%s"}\n' \
		"$1" "$2" "$msg" "$(date '+%F %T')" > "$STATUS.tmp" && mv "$STATUS.tmp" "$STATUS"
	echo "$1 $2 $msg" >> "$LOG"
}

cd "$REPO" || exit 1
# Ghi object/ref xuống thẻ nhớ ngay (fsync): mất điện giữa lúc tải không còn
# để lại file object rỗng làm hỏng kho.
git config core.fsync committed 2>/dev/null

OLD="$(git rev-parse HEAD)"
OLD_SHORT="$(git rev-parse --short=7 HEAD)"
BRANCH="$(git rev-parse --abbrev-ref HEAD)"

repo_ok() { # HEAD đọc được và object không rỗng
	git cat-file -e "HEAD^{commit}" 2>/dev/null &&
		[ -z "$(find .git/objects -type f -empty -print -quit)" ]
}

# Kho hỏng (thường do mất điện lúc đang fetch/merge): xoá object rỗng + pack
# dở dang rồi tải lại; vẫn hỏng thì clone mới thay .git. Giữ file chưa theo dõi,
# đưa file đang theo dõi về đúng commit (thay đổi tay trên Pi sẽ mất).
repair_repo() {
	echo "--- repair: kho git hỏng, đang sửa" >> "$LOG"
	find .git/objects -type f -empty -delete 2>/dev/null
	rm -f .git/objects/pack/tmp_* .git/*.lock .git/refs/heads/*.lock 2>/dev/null
	if timeout 120 git fetch -q origin "$BRANCH" >> "$LOG" 2>&1 &&
		git cat-file -e "origin/$BRANCH^{commit}" 2>/dev/null; then
		git cat-file -e "HEAD^{commit}" 2>/dev/null ||
			git update-ref HEAD "origin/$BRANCH" >> "$LOG" 2>&1
	else
		local url tmp="$REPO/.git-repair-tmp"
		url="$(git config --get remote.origin.url)"
		rm -rf "$tmp"
		timeout 600 git clone -q --no-checkout -b "$BRANCH" "$url" "$tmp" >> "$LOG" 2>&1 || {
			rm -rf "$tmp"; return 1; }
		rm -rf "$REPO/.git.broken" && mv "$REPO/.git" "$REPO/.git.broken" &&
			mv "$tmp/.git" "$REPO/.git" && rm -rf "$tmp" || return 1
		git config core.fsync committed
	fi
	git reset -q --hard HEAD >> "$LOG" 2>&1 || return 1
	repo_ok || return 1
	rm -rf "$REPO/.git.broken"
	# đổi mốc rollback sang bản build tốt gần nhất (nếu còn trong kho)
	local built; built="$(cat "$BUILT" 2>/dev/null)"
	if [ -n "$built" ] && git cat-file -e "$built^{commit}" 2>/dev/null; then OLD="$built"; else OLD="$(git rev-parse HEAD)"; fi
	OLD_SHORT="$(git rev-parse --short=7 "$OLD")"
	echo "--- repair: xong, HEAD $(git rev-parse --short=7 HEAD)" >> "$LOG"
}

status checking "$OLD_SHORT" "Đang kiểm tra bản mới"
if ! repo_ok; then
	status checking "$OLD_SHORT" "Kho git hỏng — đang tự sửa"
	repair_repo || { status failed "$OLD_SHORT" "Kho git hỏng, tự sửa không được (xem ~/.lite_gcs/update.log)"; exit 0; }
fi
if ! timeout 60 git fetch -q origin "$BRANCH" >> "$LOG" 2>&1; then
	# fetch lỗi chưa chắc là mất mạng: hỏi thẳng máy chủ
	if ! timeout 20 git ls-remote -q origin "$BRANCH" > /dev/null 2>> "$LOG"; then
		status offline "$OLD_SHORT" "Không tới được máy chủ git (chưa có mạng?)"
		exit 0
	fi
	status checking "$OLD_SHORT" "Kho git hỏng — đang tự sửa"
	repair_repo && timeout 60 git fetch -q origin "$BRANCH" >> "$LOG" 2>&1 ||
		{ status failed "$OLD_SHORT" "Kho git hỏng, tự sửa không được (xem ~/.lite_gcs/update.log)"; exit 0; }
fi

NEW="$(git rev-parse "origin/$BRANCH")"
NEW_SHORT="$(git rev-parse --short=7 "origin/$BRANCH")"

if [ "$NEW" != "$OLD" ]; then
	if ! git merge-base --is-ancestor HEAD "origin/$BRANCH"; then
		status failed "$OLD_SHORT" "Nhánh local đã lệch origin/$BRANCH — cần cập nhật tay"
		exit 0
	fi
	status building "$NEW_SHORT" "Đang tải bản $NEW_SHORT"
	if ! git merge --ff-only -q "origin/$BRANCH" >> "$LOG" 2>&1; then
		status failed "$OLD_SHORT" "git không cập nhật được (file sửa tay trên Pi bị trùng?)"
		exit 0
	fi
fi

# Firmware có sẵn trong repo → thư mục tab NẠP FW đọc (~/firmware/e77). Chỉ chép file
# mới / đã đổi, không xoá file người dùng tự bỏ vào.
sync_firmware() {
	local dst="$HOME/firmware/e77" f n=0
	mkdir -p "$dst"
	for f in "$REPO"/firmware/E77/*/*.hex "$REPO"/firmware/E77/*.hex; do
		[ -f "$f" ] || continue
		if ! cmp -s "$f" "$dst/$(basename "$f")"; then
			cp -f "$f" "$dst/" && n=$((n + 1))
		fi
	done
	[ "$n" -gt 0 ] && echo "$(date '+%F %T') firmware E77: chép $n file vào $dst" >> "$LOG"
	return 0
}
sync_firmware

HEAD_FULL="$(git rev-parse HEAD)"
HEAD_SHORT="$(git rev-parse --short=7 HEAD)"
if [ -x "$REPO/cpp/build/LiteGCS" ] && [ "$(cat "$BUILT" 2>/dev/null)" = "$HEAD_FULL" ]; then
	status uptodate "$HEAD_SHORT" "Đang dùng bản mới nhất"
	exit 0
fi

status building "$HEAD_SHORT" "Đang build bản $HEAD_SHORT"
cd "$REPO/cpp"
if [ ! -f build/CMakeCache.txt ]; then
	cmake -S . -B build -DCMAKE_BUILD_TYPE=Release >> "$LOG" 2>&1
fi
# nice + -j3: app đang chạy vẫn mượt trong lúc build
if nice -n 15 cmake --build build -j3 >> "$LOG" 2>&1; then
	echo "$HEAD_FULL" > "$BUILT"
	status ready "$HEAD_SHORT" "Bản $HEAD_SHORT đã sẵn sàng"
else
	cd "$REPO"
	if [ "$HEAD_FULL" != "$OLD" ]; then
		git reset -q --keep "$OLD" >> "$LOG" 2>&1
	fi
	status failed "$OLD_SHORT" "Build bản $HEAD_SHORT lỗi — giữ bản cũ (xem ~/.lite_gcs/update.log)"
fi
