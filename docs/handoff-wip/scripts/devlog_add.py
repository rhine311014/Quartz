# -*- coding: utf-8 -*-
# 用法：python .tmp_test/devlog_add.py <条目文件>；条目是「### HH:MM - 概述」开头的一段，插到今天日期标题下最上面
import io, sys, subprocess
entry = io.open(sys.argv[1], encoding="utf-8").read().strip("\n") + "\n"
today = subprocess.check_output(["date", "+%Y-%m-%d"]).decode().strip()
path = "DEVLOG.md"
raw_bytes = io.open(path, "rb").read()
bom = raw_bytes[:3] == b"\xef\xbb\xbf"
raw = raw_bytes.decode("utf-8-sig")
crlf = "\r\n" in raw
s = raw.replace("\r\n", "\n")
head = "## [%s]\n" % today
if head in s:
    i = s.index(head) + len(head)
    s = s[:i] + "\n" + entry + s[i:].lstrip("\n").join(["\n", ""]) if False else s[:i] + "\n" + entry + "\n" + s[i:].lstrip("\n")
else:
    first = s.index("## [")
    s = s[:first] + head + "\n" + entry + "\n" + s[first:]
if crlf:
    s = s.replace("\n", "\r\n")
io.open(path, "w", encoding="utf-8-sig" if bom else "utf-8", newline="").write(s)
print("DEVLOG inserted", today)
