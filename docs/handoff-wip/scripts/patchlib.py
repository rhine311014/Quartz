# -*- coding: utf-8 -*-
# 通用补丁：保 BOM、保行尾；每处原文必须恰好出现一次
import io


def patch(path, pairs, append=None, insert_after_first=None):
    raw_bytes = io.open(path, "rb").read()
    bom = raw_bytes[:3] == b"\xef\xbb\xbf"
    raw = raw_bytes.decode("utf-8-sig")
    crlf = "\r\n" in raw
    s = raw.replace("\r\n", "\n")
    for a, b in pairs:
        assert s.count(a) == 1, (path, a[:80], s.count(a))
        s = s.replace(a, b)
    if append:
        s = s.rstrip("\n") + "\n" + append
    if crlf:
        s = s.replace("\n", "\r\n")
    io.open(path, "w", encoding="utf-8-sig" if bom else "utf-8", newline="").write(s)
