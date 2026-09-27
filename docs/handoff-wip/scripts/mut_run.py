# -*- coding: utf-8 -*-
# 通用变异：python .tmp_test/mut_run.py <muts模块名>；模块里定义 MUTS = [(名, 文件, [(原文, 替换)], 用例过滤)]
# 逐个改 → 只建 quartz_tests → 跑过滤 → 还原（原文按规范化行尾匹配，写回保留 BOM 与行尾）
import io, re, subprocess, sys, importlib
sys.stdout.reconfigure(encoding="utf-8")   # 变异名是中文：重定向到文件时按 UTF-8 写（缺省 GBK 读出来是乱码）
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
        # sf: 前缀 = 按源文件过滤（中文用例名会被转码吃掉）。doctest 的 -sf 按**完整路径**匹配：不带通配符的
        # 「TestNodeRefCheck.cpp」一个用例都选不中（09-27 云端那两份清单就是这样全部空跑的）——没写 * 就两边补上
        if flt.startswith("sf:"):
            pat = flt[3:]
            if "*" not in pat:
                pat = "*" + pat + "*"
            arg = "-sf=" + pat
        else:
            arg = "-tc=" + flt
        out = subprocess.run(["./build/Debug/quartz_tests.exe", arg], capture_output=True).stdout.decode("utf-8", "replace")
        line = " ".join(l.strip() for l in out.splitlines() if "test cases" in l)
        # 一个用例都没跑 = 这条变异什么也没证明，不能算「红」也不能算「绿」
        mCases = re.search(r"test cases:\s*(\d+)\s*\|", line)
        mFailed = re.search(r"\|\s*(\d+)\s+failed", line)
        nCases = int(mCases.group(1)) if mCases else 0
        nFailed = int(mFailed.group(1)) if mFailed else 0
        verdict = "INVALID(0 cases)" if nCases == 0 else ("RED" if nFailed > 0 else "SURVIVED")
        if rc != 0:
            verdict = "BUILD-FAIL"   # 编不过：变异原文替换出了语法错，也什么都没证明
        print(name, "| build", rc, "|", verdict, "|", line, flush=True)
    finally:
        io.open(path, "wb").write(raw_bytes)
print("restored")
