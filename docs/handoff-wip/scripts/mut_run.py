# -*- coding: utf-8 -*-
# 通用变异：python .tmp_test/mut_run.py <muts模块名>；模块里定义 MUTS = [(名, 文件, [(原文, 替换)], 用例过滤)]
# 逐个改 → 只建 quartz_tests → 跑过滤 → 还原（原文按规范化行尾匹配，写回保留 BOM 与行尾）
import io, subprocess, sys, importlib
sys.path.insert(0, ".tmp_test")
sys.path.insert(0, "docs/handoff-wip/scripts")   # 交接目录里的变异清单（muts_r1）也找得到
MUTS = importlib.import_module(sys.argv[1]).MUTS

for name, path, reps, flt in MUTS:
    raw_bytes = io.open(path, "rb").read()
    bom = raw_bytes[:3] == b"\xef\xbb\xbf"
    raw = raw_bytes.decode("utf-8-sig")
    crlf = "\r\n" in raw
    s = raw.replace("\r\n", "\n")
    for a, b in reps:
        assert s.count(a) == 1, (name, a[:60], s.count(a))
        s = s.replace(a, b)
    if crlf:
        s = s.replace("\n", "\r\n")
    try:
        io.open(path, "w", encoding="utf-8-sig" if bom else "utf-8", newline="").write(s)
        rc = subprocess.call("cmake --build build --config Debug --target quartz_tests > .tmp_test/mut.log 2>&1", shell=True)
        arg = ("-sf=" + flt[3:]) if flt.startswith("sf:") else ("-tc=" + flt)   # sf: 前缀 = 按源文件过滤（中文用例名会被转码吃掉）
        out = subprocess.run(["./build/Debug/quartz_tests.exe", arg], capture_output=True).stdout.decode("utf-8", "replace")
        print(name, "| build", rc, "|", " ".join(l.strip() for l in out.splitlines() if "test cases" in l))
    finally:
        io.open(path, "wb").write(raw_bytes)
print("restored")
