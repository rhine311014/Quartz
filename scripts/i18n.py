# -*- coding: utf-8 -*-
# 20260929 ZJH P6a（设计 docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md §1 P6a、裁定 P6-a / P6-c / P6-i）：界面文字的翻译流水线。
#
# 源文字是中文（写在 tr() / QCoreApplication::translate() 里），英文译文在 resources/i18n/quartz_en.ts（lupdate 管，进库），
# 构建时 lrelease 成 .qm 嵌进程序。子命令：
#   python scripts/i18n.py update            用 lupdate 扫界面源码更新 .ts（-no-obsolete：源码里没了的条目删掉），再把「别处已有译文的同一句」自动补上
#   python scripts/i18n.py todo  [输出.json]  把还没译的条目列成 JSON（{"context", "source", "en": ""}），填好 en 再 fill
#   python scripts/i18n.py fill  <输入.json>  把 JSON 里 en 非空的条目写回 .ts（按 上下文 + 原文 对）
#   python scripts/i18n.py stats             各上下文的已译 / 未译条数
#   python scripts/i18n.py tools-update <导出.json>   20260930 ZJH P6g（裁定 P6-d）：重建插件显示串那份 tools_en.ts（上下文 Tools）。导出先跑平时跳过的用例：
#                                            QUARTZ_TOOLSTR_OUT=<导出.json> build/Debug/quartz_tests.exe -tc=P6g_dump_tool_strings --no-skip
#                                            （运行时装全部插件，导出显示名 / 类别 / 参数规格 / 输出字段），脚本再补插件源码里的检查项名 / 单位 / 叠加文字
#   python scripts/i18n.py --tools todo|fill|stats   同名子命令，作用在 tools_en.ts 上
#   python scripts/i18n.py check [路径 …]     扫源码：不在翻译调用里的中文字面量（注释、日志、审计、行尾「// i18n: skip」的不算）；有就退出码 1
#   python scripts/i18n.py selftest          check / wrap 的自检（几段 C++ 样例的判定），改了词法先跑它
#   python scripts/i18n.py wrap <文件> [上下文]  把这个文件里漏包的中文 QStringLiteral 包进翻译调用：带 Q_OBJECT 的类的成员函数（含其中的 lambda）
#                                            用 tr()，别处用 QCoreApplication::translate("<上下文>", …)（上下文缺省 = 文件名）；审计 / 日志 / skip 行不动。
#                                            包完**逐处过一眼**：与数据比对、当键用的中文要改回并在行尾标「// i18n: skip」
#   python scripts/i18n.py wrap-errors <文件> [上下文] [--also 行,行,…]   20260930 ZJH P6h（裁定 P6-e）：报错目录（ERROR_DIRS）用——只包流向报错 / 提示 /
#                                            说明 / 体检问题的（error_class = ERROR），--also 点名人工核过的行；插件显示串、检查项名、缺省值不动。
#                                            报错目录里 check 也只查这一类
# lupdate 位置：环境变量 QT_BIN，缺省 E:/DevelopmentTools/QT/6.10.1/msvc2022_64/bin
import io
import json
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TS_FILE = os.path.join(ROOT, "resources", "i18n", "quartz_en.ts")
# 20260930 ZJH P6g（裁定 P6-d）：插件给界面的显示串单放一份，上下文 "Tools"，由 tools-update 从运行时导出的 JSON（+ 插件源码里的检查项名）生成
TOOLS_TS = os.path.join(ROOT, "resources", "i18n", "tools_en.ts")
TOOLS_CTX = "Tools"
QT_BIN = os.environ.get("QT_BIN", "E:/DevelopmentTools/QT/6.10.1/msvc2022_64/bin")
# 20260930 ZJH P6h（裁定 P6-e）：报错原因在产生处译的目录。这些目录里 check / wrap-errors 只认「流向报错 / 提示 / 说明 / 体检问题」的中文字面量
#（error_class 判为 ERROR 的）；插件的显示串归 P6-d 在显示处译，检查项名、缺省值、结果键是数据，一律不动。P6h-1 内核；P6h-2 加相机 / 通信 / 主从；P6h-3 加检测工具
ERROR_DIRS = ["src/01视觉内核", "src/03相机", "src/04通信", "src/05主从", "src/06检测工具"]
# lupdate 扫的目录（界面、应用、适配层、权限 + 报错原因在产生处译的目录）
SCAN_DIRS = ["src/09界面", "src/10应用", "src/07适配层", "src/08权限"] + ERROR_DIRS
# check 的缺省范围：已经迁过的块（P6b 起逐块加进来；P6f 起就是 lupdate 扫的全部目录）
CHECK_DEFAULT = SCAN_DIRS   # 20260930 ZJH P6f：界面 / 应用 / 适配层 / 权限整块迁完（无头 / 评测那几个文件按 SKIP_PATHS 不查）

# 20260930 ZJH P6h：toolText（abi::toolText，插件显示串那份表）与 trTool 同一回事——里面的字面量按已译算
WRAP_CALLS = {"tr", "translate", "QT_TR_NOOP", "QT_TRANSLATE_NOOP", "QT_TR_N_NOOP", "QT_TRANSLATE_N_NOOP", "qtTrId", "trTool", "toolText"}
SKIP_CALLS = {"QZ_LOGI", "QZ_LOGW", "QZ_LOGE", "QZ_LOGD", "QZ_LOGF", "QZ_LOGT", "QZ_LOG", "qDebug", "qInfo", "qWarning", "qCritical", "qFatal",
              "Q_ASSERT_X", "static_assert"}
SKIP_SUFFIXES = ("Audit::record", "Audit::setUser")   # 审计照旧中文（裁定 P6-g）：审计记录与审计的执行人
# 20260930 ZJH P6f：整个文件不迁的——只在无头 / 评测 / 长跑 / 命令行里跑，那几条路不装译文（写的是给脚本与闸门读的标准输出）
# 20260930 ZJH P6h（裁定 P6-l）：相机 / IO 插件是 C 边界、不链 Qt（cmake/QuartzCameraPlugin.cmake），调不了翻译，报错留中文
SKIP_PATHS = ("src/10应用/CommandLine.cpp", "src/10应用/HeadlessRunner.cpp", "src/10应用/SoakVerdict.cpp", "src/10应用/评测/", "src/03相机/插件/")


def skipped_path(path):
    try:
        rel = os.path.relpath(path, ROOT).replace("\\", "/")
    except ValueError:   # 不在同一个盘（自检的临时文件在系统盘）：不是仓库里的文件
        return False
    return any(rel == s or (s.endswith("/") and rel.startswith(s)) for s in SKIP_PATHS)


SKIP_MARK = "i18n: skip"             # 行尾标记：这一行的中文是数据（键、与数据比对的字），不是界面文字
SKIP_LINE_WORDS = ("ScopedAuditActor",)   # 这些词所在的行整行跳过：审计的执行人（声明式，调用链上看不到它的名字）


def skip_line_of(s):
    return SKIP_MARK in s or any(w in s for w in SKIP_LINE_WORDS)


def out(s):
    sys.stdout.buffer.write((s + "\n").encode("utf-8"))


def has_han(s):
    # \u6c49\u5b57\uff0c\u5916\u52a0\u4e2d\u6587\u6807\u70b9\uff08\u3001\u3002\u300c\u300d\u3010\u3011\u2026\uff09\u4e0e\u5168\u89d2\u7b26\u53f7\uff08\uff1a\uff0c\uff08\uff09\uff1f\uff01\u2026\uff09\u2014\u2014\u300cA\u3001B\u300d\u8fd9\u79cd\u53ea\u6709\u5206\u9694\u7b26\u7684\u4e32\u5728\u82f1\u6587\u754c\u9762\u91cc\u4e5f\u5f97\u6362
    # 20260930 ZJH P6h\uff1a\u4e2d\u6587\u6392\u7248\u7684\u53cc\u7834\u6298\u53f7\u300c\u2014\u2014\u300d\u4e0e\u7701\u7565\u53f7\u300c\u2026\u2026\u300d\u4e5f\u7b97\uff08TrialComm \u66fe\u6f0f\u4e00\u5904\u300c\u2014\u2014%1\u300d\uff1a\u5355\u770b\u5b57\u7b26\u4e0d\u662f\u6c49\u5b57\uff09
    return any("\u4e00" <= ch <= "\u9fff" or "\u3000" <= ch <= "\u303f" or "\uff01" <= ch <= "\uff5e" for ch in s) or "\u2014\u2014" in s or "\u2026\u2026" in s


# ---------------------------------------------------------------- check：C++ 词法（注释 / 字符串 / 原始字符串 / 字符 / 括号栈）
def scan_literals(text, with_pos=False):
    """逐个字符走一遍，给出每个字符串字面量：(行号, 内容, 所在调用链的名字列表, 这一行有没有 skip 标记)；
    with_pos 时再带第五项：字面量在 text 里的起点（20260930 ZJH P6h：error_class 要按位置找所在语句）。"""
    lines = text.split("\n")
    res = []
    stack = []          # 每层括号前面的名字（没有名字的括号记 ""）
    i = 0
    n = len(text)
    line = 1
    ident_end = -1      # 最近一个标识符（含 ::）结束的位置，用来认括号前的名字
    last_ident = ""
    while i < n:
        c = text[i]
        if c == "\n":
            line += 1
            i += 1
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "/":   # 行注释
            j = text.find("\n", i)
            i = n if j < 0 else j
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "*":   # 块注释
            j = text.find("*/", i + 2)
            seg = text[i:(n if j < 0 else j + 2)]
            line += seg.count("\n")
            i = n if j < 0 else j + 2
            continue
        m = re.match(r'(?:u8|u|U|L)?R"([^()\\ ]{0,16})\(', text[i:i + 24])
        if m and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == "_")):   # 原始字符串
            delim = ")" + m.group(1) + '"'
            start = i + m.end()
            j = text.find(delim, start)
            body = text[start:(n if j < 0 else j)]
            res.append((line, body, list(stack), skip_line_of(lines[line - 1])) + ((i,) if with_pos else ()))
            line += body.count("\n")
            i = n if j < 0 else j + len(delim)
            continue
        if c == '"':   # 普通字符串（处理转义）
            j = i + 1
            buf = []
            while j < n and text[j] != '"':
                if text[j] == "\\" and j + 1 < n:
                    buf.append(text[j:j + 2])
                    j += 2
                    continue
                if text[j] == "\n":
                    break
                buf.append(text[j])
                j += 1
            res.append((line, "".join(buf), list(stack), skip_line_of(lines[line - 1])) + ((i,) if with_pos else ()))
            i = j + 1
            continue
        if c == "'":   # 字符字面量（含 '\''）；数字分隔符 1'000 不当字符
            if i > 0 and text[i - 1].isdigit():
                i += 1
                continue
            j = i + 1
            while j < n and text[j] != "'":
                j += 2 if text[j] == "\\" else 1
            i = j + 1
            continue
        if c.isalpha() or c == "_" or (c == ":" and i + 1 < n and text[i + 1] == ":"):
            j = i
            while j < n and (text[j].isalnum() or text[j] == "_" or (text[j] == ":" and j + 1 < n and text[j + 1] == ":") or (text[j] == ":" and j > 0 and text[j - 1] == ":")):
                j += 1
            last_ident = text[i:j]
            ident_end = j
            i = j
            continue
        if c == "(":
            k = i - 1
            while k >= 0 and text[k] in " \t":
                k -= 1
            stack.append(last_ident if k + 1 == ident_end else "")
            i += 1
            continue
        if c == ")":
            if stack:
                stack.pop()
            i += 1
            continue
        i += 1
    return res


def literal_state(names, skip_line):
    """一个中文字面量的判定：wrapped（在翻译调用里）/ skipped（日志、审计、标了 skip）/ bare（漏包）。"""
    if skip_line:
        return "skipped"
    for name in names:
        base = name.split("::")[-1]
        if base in WRAP_CALLS:
            return "wrapped"
    for name in names:
        base = name.split("::")[-1]
        if base in SKIP_CALLS or name.endswith(SKIP_SUFFIXES):
            return "skipped"
    return "bare"


# ---------------------------------------------------------------- 20260930 ZJH P6h：报错目录里一个中文字面量流向哪里
# ERROR = 报错 / 提示 / 说明 / 体检问题（在产生处译）；DISPLAY = 插件显示串（P6-d，显示处 trTool）；KEY = 检查项名 / 单位 / 缺省值这类数据；
# REVIEW = 规则认不出（人工核：是给人看的句子就 wrap-errors --also 包，是数据就不动）。只看字面量所在语句：赋给谁、在哪个调用里、往哪个清单里 <<
# 赋给这些名字的是报错类：str…Error / …Err / …Reason / …Why / …Hint / …Note / …Problem / …Advice / …Cause / …Msg（含 m_ 成员，如 m_strLoadError、m_strNoModelReason）
ERR_TARGETS = re.compile(r"^((m_)?str\w*(Error|Err|Reason|Why|Hint|Note|Problem|Advice|Cause|Msg|Message)\w*|strDetail|strSummary|strFix|strTipText|"
                         r"p\w*(Err|Error|Why|Reason|Where|Detail|Msg|Hint|Note))$")
DISPLAY_TARGETS = re.compile(r"^(strTip|lstEnumText|strSuffix|strLabel|strGroup|strFileFilter|strDisplay|strCategory)$")
KEY_TARGETS = re.compile(r"^(strName|strUnit|strItemName|strKey|strField|strNode|strSource|strType|lstEnumValue|varDefault|strShape|strText)$")
ERR_CALLS = {"fail", "failConfig", "addIssue", "reject", "no", "finishNotFound", "settle", "setError", "notReady", "failed", "issue", "bad", "err",
             "makeError", "emitError", "addProblem", "problem", "whyNot", "refuse", "nak", "sendNak", "errorReply"}
DISPLAY_CALLS = {"spec", "field", "listField", "judge", "judgeSpec", "enumSpec"}
KEY_CALLS = {"item", "addItem", "makeItem", "checkItem", "pushItem"}
ERR_LISTS = re.compile(r"\b(lst\w*(?:Why|Hint|Problem|Advice|Multi|Issue|Error|Err|Reason|Note|Warn|Fail|Fix|Tip|Msg|Detail)\w*)\s*<<")


def in_error_dir(path):
    try:
        rel = os.path.relpath(path, ROOT).replace("\\", "/")
    except ValueError:   # 不在同一个盘（自检的临时文件）
        return False
    return any(rel.startswith(d + "/") for d in ERROR_DIRS)


def blank_comments(text):
    """注释换成等长空白（行号与位置不变），字符串原样——给 error_class 找语句边界用。"""
    out = list(text)
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == '"':
            j = i + 1
            while j < n and text[j] != '"' and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            i = j + 1
            continue
        if c == "'" and not (i > 0 and text[i - 1].isdigit()):
            j = i + 1
            while j < n and text[j] != "'" and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            i = j + 1
            continue
        if text.startswith("//", i) or text.startswith("/*", i):
            j = text.find("\n", i) if text.startswith("//", i) else text.find("*/", i + 2)
            j = n if j < 0 else (j if text.startswith("//", i) else j + 2)
            for k in range(i, j):
                if out[k] != "\n":
                    out[k] = " "
            i = j
            continue
        i += 1
    return "".join(out)


def statement_head(code, pos):
    """字面量之前、同一条语句里的文字：往回找到深度 0 的 ; { } 为止（所在调用的括号不算边界）。
    花括号初始化（`= {` / `({` / `, {` 后面的 {）不算语句边界，照括号往外走（20260930 ZJH P6h：lstEnumText = {…}）；
    字符串内容换成空白，免得句子里的「threshold=%1」「1e9 =」被当成赋值号。"""
    depth = 0
    i = pos - 1
    while i >= 0:
        c = code[i]
        if c in ")]":
            depth += 1
        elif c in "([" and depth > 0:
            depth -= 1
        elif c == "}":
            # 往回遇到 }：后面紧跟 , ) }（它是个实参 / 元素，如 f({1, 2}, "…")）或已在括号里 → 当括号；否则是前一个块的结尾 → 语句边界
            k = i + 1
            while k < pos and code[k] in " \t\n":
                k += 1
            if depth > 0 or (k < pos and code[k] in ",)}"):
                depth += 1
            else:
                break
        elif c == "{":
            if depth > 0:
                depth -= 1
            else:
                k = i - 1
                while k >= 0 and code[k] in " \t\n":
                    k -= 1
                if k >= 0 and code[k] in "=(,{":   # 初始化列表：继续往外找
                    i -= 1
                    continue
                break
        elif c == ";" and depth == 0:
            break
        elif c == '"':   # 跳过前面的字符串字面量
            j = i - 1
            while j >= 0 and not (code[j] == '"' and (j == 0 or code[j - 1] != "\\")):
                j -= 1
            i = j
        i -= 1
    head = code[i + 1:pos]
    return re.sub(r'"(?:[^"\\\n]|\\.)*"', lambda m: '"' + " " * (len(m.group(0)) - 2) + '"', head)


def error_class(code, pos, names):
    """code = blank_comments 过的全文，pos = 字面量起点，names = scan_literals 给的调用链。"""
    base = [nm.split("::")[-1] for nm in names]
    if any(nm in DISPLAY_CALLS for nm in base):
        return "DISPLAY"
    if any(nm in KEY_CALLS for nm in base):
        return "KEY"
    if any(nm in ERR_CALLS for nm in base):
        return "ERROR"
    head = statement_head(code, pos)
    if ERR_LISTS.search(head):
        return "ERROR"
    depth = 0   # 深度 0 的最后一个赋值号（== != <= >= 不算）左边的名字 = 赋给谁
    for i in range(len(head) - 1, -1, -1):
        c = head[i]
        if c in ")]}":
            depth += 1
        elif c in "([{":
            depth -= 1
        elif c == "=" and depth <= 0:
            if (i > 0 and head[i - 1] in "=!<>") or (i + 1 < len(head) and head[i + 1] == "="):
                continue
            m = re.search(r"([A-Za-z_]\w*)\s*(\[[^\]]*\])?$", head[:i].rstrip().rstrip("+").rstrip())
            if not m:
                break
            target = m.group(1)
            if ERR_TARGETS.match(target):
                return "ERROR"
            if DISPLAY_TARGETS.match(target):
                return "DISPLAY"
            if KEY_TARGETS.match(target):
                return "KEY"
            break
    return "REVIEW"


def check_file(path):
    text = io.open(path, encoding="utf-8-sig").read().replace("\r\n", "\n")
    bad = []
    errors_only = in_error_dir(path)   # 20260930 ZJH P6h：报错目录只查流向报错的
    code = blank_comments(text) if errors_only else ""
    for line, body, names, skip_line, pos in scan_literals(text, with_pos=True):
        if not has_han(body):
            continue
        if literal_state(names, skip_line) != "bare":
            continue
        if errors_only and error_class(code, pos, names) != "ERROR":
            continue
        bad.append((line, body))
    return bad


def iter_sources(paths):
    for p in paths:
        ap = os.path.join(ROOT, p) if not os.path.isabs(p) else p
        if os.path.isfile(ap):
            yield ap
            continue
        for dp, dn, fn in os.walk(ap):
            for f in sorted(fn):
                if f.endswith((".cpp", ".h")):
                    yield os.path.join(dp, f)


def cmd_check(paths):
    total = 0
    for path in iter_sources(paths or CHECK_DEFAULT):
        if skipped_path(path):
            continue
        bad = check_file(path)
        if not bad:
            continue
        total += len(bad)
        out("%s：%d 处" % (os.path.relpath(path, ROOT), len(bad)))
        for line, body in bad[:5]:
            out("  %d: %s" % (line, body[:60]))
    out("漏包的中文字面量 %d 处" % total)
    return 1 if total else 0


# ---------------------------------------------------------------- wrap：把一个文件里漏包的中文 QStringLiteral 包进翻译调用
def qobject_classes(cpp_path):
    """同名 .h 与 .cpp 里带 Q_OBJECT 的类名（这些类的成员函数里能直接用 tr()）。"""
    names = set()
    base = os.path.splitext(cpp_path)[0]
    for p in (base + ".h", cpp_path):
        if not os.path.exists(p):
            continue
        t = io.open(p, encoding="utf-8-sig").read()
        for m in re.finditer(r"\b(?:class|struct)\s+(?:[A-Z_]+\s+)?(\w+)\b[^;{]*\{", t):
            body = t[m.end():m.end() + 400]
            if re.match(r"\s*Q_OBJECT\b", body) or re.match(r"\s*(?://[^\n]*\n\s*)*Q_OBJECT\b", body):
                names.add(m.group(1))
    return names


def block_owners(text):
    """每个位置属于哪个顶层函数：返回 [(起, 止, 类名或 "")]——函数体按「类名::函数名(」认成员函数，其余（自由函数、匿名命名空间里的）类名为空。"""
    spans = []
    depth_stack = []   # 每层 '{' 的种类：("ns" / "class" / "func" / "block", 类名)
    i = 0
    n = len(text)
    header_start = 0
    while i < n:
        c = text[i]
        if c == "/" and text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
            continue
        if c == "/" and text.startswith("/*", i):
            j = text.find("*/", i + 2)
            i = n if j < 0 else j + 2
            continue
        m = re.match(r'(?:u8|u|U|L)?R"([^()\\ ]{0,16})\(', text[i:i + 24])
        if m and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == "_")):
            j = text.find(")" + m.group(1) + '"', i + m.end())
            i = n if j < 0 else j + len(m.group(1)) + 2
            continue
        if c == '"':
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            i = j + 1
            continue
        if c == "'":
            if i > 0 and text[i - 1].isdigit():
                i += 1
                continue
            j = i + 1
            while j < n and text[j] != "'":
                j += 2 if text[j] == "\\" else 1
            i = j + 1
            continue
        if c == "{":
            # 块头 = 上一个 ; { } 之后到这个 { 之前；预处理行（#include / #define …）不算
            header = "\n".join(l for l in text[header_start:i].split("\n") if not l.lstrip().startswith("#")).strip()
            in_func = any(k == "func" for k, _o, _s in depth_stack)
            if re.search(r"\bnamespace\b[\w:\s]*$", header):                 # 以「namespace x」结尾：命名空间
                kind, owner = "ns", ""
            elif re.search(r"\b(class|struct|union|enum)\b[^()]*$", header):  # 以「class X : public Y」结尾：类体
                kind, owner = "class", ""
            elif not in_func and re.search(r"\)[\s\w&*]*$", header) and not re.search(r"=\s*$", header):
                # 以「)」结尾（后面可带 const / override / noexcept）：顶层函数体；构造函数带初始化列表时也以「)」结尾。
                # 归属取第一个「类名::函数名(」——最后一个可能是初始化列表里的 Theme::instance(
                mm = re.findall(r"(\w+)::~?\w+\s*\(", header)
                kind, owner = "func", (mm[0] if mm else "")
            else:
                kind, owner = "block", ""
            depth_stack.append((kind, owner, i))
            header_start = i + 1
            i += 1
            continue
        if c == "}":
            if depth_stack:
                kind, owner, start = depth_stack.pop()
                if kind == "func":
                    spans.append((start, i, owner))
            header_start = i + 1
            i += 1
            continue
        if c == ";":
            header_start = i + 1
        i += 1
    return spans


def cmd_wrap(path, ctx, errors_only=False, also_lines=()):
    """errors_only（20260930 ZJH P6h，wrap-errors）：只包 error_class 判为 ERROR 的，另加 also_lines 点名的行（人工核过的 REVIEW）。"""
    ap = os.path.join(ROOT, path) if not os.path.isabs(path) else path
    if skipped_path(ap):
        out("%s：整个文件不迁（SKIP_PATHS），包 0 处" % os.path.relpath(ap, ROOT))
        return 0
    raw = io.open(ap, "rb").read()
    bom = raw[:3] == b"\xef\xbb\xbf"
    text = raw.decode("utf-8-sig")
    crlf = "\r\n" in text
    text = text.replace("\r\n", "\n")
    qclasses = qobject_classes(ap)
    spans = block_owners(text)
    lines = text.split("\n")
    code = blank_comments(text) if errors_only else ""
    # 逐个找 QStringLiteral("…中文…")，用 check 的词法判它是不是漏包的
    edits = []   # (位置, 旧, 新)
    for m in re.finditer(r"QStringLiteral\(", text):
        pos = m.start()
        lit_start = m.end()
        tail = text[lit_start:]
        lm = re.match(r'\s*"((?:[^"\\\n]|\\.)*)"', tail)
        if not lm or not has_han(lm.group(1)):
            continue
        line_no = text.count("\n", 0, pos) + 1
        # 这一处的调用链：只扫到这个 QStringLiteral 的左括号为止
        lits = scan_literals(text[:lit_start] + tail[:lm.end()])
        names, skip_line = (lits[-1][2], lits[-1][3]) if lits else ([], False)
        if skip_line_of(lines[line_no - 1]):
            continue
        if literal_state(names, skip_line) != "bare":
            continue
        # 20260930 ZJH P6h：报错模式只包流向报错的（引号位置 = QStringLiteral( 之后第一个 "）
        if errors_only and line_no not in also_lines and error_class(code, lit_start + lm.start(1) - 1, names) != "ERROR":
            continue
        owner = ""
        for s, e, o in spans:
            if s < pos < e:
                owner = o
        if owner and owner in qclasses:
            edits.append((pos, "QStringLiteral(", "tr("))
        else:
            edits.append((pos, "QStringLiteral(", 'QCoreApplication::translate("%s", ' % ctx))
    for pos, old, new in sorted(edits, reverse=True):
        text = text[:pos] + new + text[pos + len(old):]
    # 用了 translate 却没带 <QCoreApplication>：补在最后一个 #include 之后（头文件里的内联函数也要）。
    # 20260930 ZJH P6f：只认代码里的调用——注释里提到 QCoreApplication::translate 的文件（I18n.h）曾被白补一行
    code = re.sub(r"/\*.*?\*/", "", re.sub(r"//[^\n]*", "", text), flags=re.S)
    if "QCoreApplication::translate(" in code and not re.search(r"#include\s*<QCoreApplication>", text):
        incs = list(re.finditer(r"^#include[^\n]*\n", text, re.M))
        at = incs[-1].end() if incs else 0
        text = text[:at] + "#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）\n" + text[at:]
    if crlf:
        text = text.replace("\n", "\r\n")
    io.open(ap, "wb").write((b"\xef\xbb\xbf" if bom else b"") + text.encode("utf-8"))
    n_tr = sum(1 for e in edits if e[2] == "tr(")
    try:
        shown = os.path.relpath(ap, ROOT)
    except ValueError:   # 不在同一个盘（自检用的临时目录）
        shown = ap
    out("%s：包 %d 处（tr %d、translate %d）" % (shown, len(edits), n_tr, len(edits) - n_tr))
    return 0


def cmd_selftest():
    cases = [
        ('auto s = tr("界面语言");', "wrapped"),
        ('x(QCoreApplication::translate("Ctx", "名称"));', "wrapped"),
        ('x(QCoreApplication::translate("Ctx",\n    "跨行的原文"));', "wrapped"),
        ('auto s = QStringLiteral("没包的");', "bare"),
        ('QZ_LOGW("main", QStringLiteral("日志里的中文"));', "skipped"),
        ('foundation::Audit::record(QStringLiteral("设置/语言"), a, b);', "skipped"),
        ('const QString k = QStringLiteral("数据键");   // i18n: skip', "skipped"),
        ('// 注释里的 "中文" 不算\nint a = 1;', None),
        ('/* 块注释 "中文" */ int b = 2;', None),
        ('auto r = QStringLiteral(R"js({"name": "规则"})js");', "bare"),
        ('auto t = tr(R"(原始字符串)");', "wrapped"),
        ("int n = 1'000; auto s = tr(\"数字分隔符之后\");", "wrapped"),
        ('setText(tr("第 %1 条").arg(QStringLiteral("里面没包")));', "bare"),
        ('const ScopedAuditActor actor(QStringLiteral("系统"));', "skipped"),
        ('QZ_LOGF("x", QStringLiteral("致命日志"));', "skipped"),
        ('foundation::Audit::setUser(QStringLiteral("系统"));', "skipped"),
    ]
    ok = True
    for src, want in cases:
        lits = [(ln, b, names, sk) for ln, b, names, sk in scan_literals(src) if has_han(b)]
        got = literal_state(lits[-1][2], lits[-1][3]) if lits else None
        if got != want:
            ok = False
            out("FAIL %r → %s（要 %s）" % (src, got, want))
    # wrap：成员函数（含其中的 lambda）用 tr()，自由函数用 translate，审计（跨行也算）/ 日志 / skip 行不动，英文的不动
    import tempfile
    tmp = tempfile.mkdtemp()
    hdr = "#pragma once\nnamespace q {\nclass Page : public QWidget {\n    Q_OBJECT\npublic:\n    Page(QWidget* p);\n    void f();\n};\n}\n"
    src = ("#include \"Page.h\"\n#define X(a) (a)\nQ_DECLARE_METATYPE(q::Thing)\nnamespace q {\nnamespace {\nQString helper() { return QStringLiteral(\"自由函数\"); }\n}\n"
           "Page::Page(QWidget* p) : QWidget(p), m_n(Theme::instance().n()) {\n    setWindowTitle(QStringLiteral(\"构造函数\"));\n}\n"
           "void Page::f() {\n    setText(QStringLiteral(\"成员函数\"));\n    connect(a, b, [this] { x(QStringLiteral(\"成员里的 lambda\")); });\n"
           "    foundation::Audit::record(QStringLiteral(\"设置/x\"), a,\n        b ? QStringLiteral(\"开\") : QStringLiteral(\"关\"));\n"
           "    QZ_LOGW(\"x\", QStringLiteral(\"日志\"));\n    const QString k = QStringLiteral(\"数据键\");   // i18n: skip\n"
           "    const ScopedAuditActor actor(QStringLiteral(\"系统\"));\n"
           "    y(QStringLiteral(\"ascii\"));\n}\n}\n")
    io.open(os.path.join(tmp, "Page.h"), "w", encoding="utf-8").write(hdr)
    io.open(os.path.join(tmp, "Page.cpp"), "w", encoding="utf-8").write(src)
    cmd_wrap(os.path.join(tmp, "Page.cpp"), "q::Page")
    got = io.open(os.path.join(tmp, "Page.cpp"), encoding="utf-8").read()
    want_parts = ['QCoreApplication::translate("q::Page", "自由函数")', 'tr("构造函数")', 'tr("成员函数")', 'tr("成员里的 lambda")',
                  'QStringLiteral("开") : QStringLiteral("关")', 'QStringLiteral("日志")', 'QStringLiteral("数据键")', 'QStringLiteral("ascii")',
                  'Audit::record(QStringLiteral("设置/x")', 'ScopedAuditActor actor(QStringLiteral("系统"))']
    for part in want_parts:
        if part not in got:
            ok = False
            out("FAIL wrap 结果里没有 %s" % part)
    # 20260930 ZJH P6h：报错目录里字面量的去向（error_class）与 wrap-errors 只包报错
    err_cases = [
        ('ctx.strError = QStringLiteral("没有输入图：%1").arg(x);', "ERROR"),
        ('if (pErr) *pErr = QStringLiteral("越界");', "ERROR"),
        ('ctx.strError = b ? QStringLiteral("甲")\n    : QStringLiteral("乙");', "ERROR"),
        ('lstWhy << QStringLiteral("穴位外 %1 个").arg(n);', "ERROR"),
        ('return fail(QStringLiteral("目标路径为空"));', "ERROR"),
        ('s.strTip = QStringLiteral("提示");', "DISPLAY"),
        ('v.push_back(spec("k", "标签", T::Field, "组", P::Double, 1.0));', "DISPLAY"),
        ('ci.strName = QStringLiteral("直径");', "KEY"),
        ('x = QStringLiteral("别的");', "REVIEW"),
        ('if (a == QStringLiteral("比较")) f();', "REVIEW"),
        ('t.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮")};', "DISPLAY"),   # 花括号初始化不是语句边界
        ('s.strTip = QStringLiteral("阈值 threshold=%1 时 "\n                          "续行");', "DISPLAY"),   # 句子里的 = 不是赋值号
        ('return failConfig(QStringLiteral("缺右括号"));', "ERROR"),
        ('m_strLoadError = QStringLiteral("文件夹不存在：%1").arg(p);', "ERROR"),
        ('if (a) { lstWhy << x; }\nci.strName = QStringLiteral("直径");', "KEY"),   # 前一个块的 } 是语句边界
        ('f({1, 2}, QStringLiteral("实参后面"));', "REVIEW"),
    ]
    for src, want in err_cases:
        code = blank_comments(src)
        lits = [t for t in scan_literals(src, with_pos=True) if has_han(t[1])]
        got = error_class(code, lits[-1][4], lits[-1][2]) if lits else None
        if got != want:
            ok = False
            out("FAIL error_class %r → %s（要 %s）" % (src, got, want))
    src2 = ("namespace q {\nvoid run(Ctx& ctx) {\n    ctx.strError = QStringLiteral(\"报错\");\n    ci.strName = QStringLiteral(\"直径\");\n"
            "    s.strTip = QStringLiteral(\"提示\");\n    x = QStringLiteral(\"人工核过\");\n    y = QStringLiteral(\"没点名\");\n}\n}\n")
    io.open(os.path.join(tmp, "Run.cpp"), "w", encoding="utf-8").write(src2)
    cmd_wrap(os.path.join(tmp, "Run.cpp"), "Run", errors_only=True, also_lines=(6,))
    got2 = io.open(os.path.join(tmp, "Run.cpp"), encoding="utf-8").read()
    for part in ['QCoreApplication::translate("Run", "报错")', 'QStringLiteral("直径")', 'QStringLiteral("提示")',
                 'QCoreApplication::translate("Run", "人工核过")', 'QStringLiteral("没点名")']:
        if part not in got2:
            ok = False
            out("FAIL wrap-errors 结果里没有 %s" % part)
    out("selftest " + ("PASS" if ok else "FAIL"))
    return 0 if ok else 1


# ---------------------------------------------------------------- .ts 读写
def load_ts(path=None):
    return ET.parse(path or TS_FILE)


def save_ts(tree, path=None):
    path = path or TS_FILE
    root = tree.getroot()
    ET.indent(tree, space="    ")
    data = ET.tostring(root, encoding="unicode")
    io.open(path, "w", encoding="utf-8", newline="\n").write('<?xml version="1.0" encoding="utf-8"?>\n<!DOCTYPE TS>\n' + data + "\n")


def messages(tree):
    for ctx in tree.getroot().iter("context"):
        name = ctx.findtext("name") or ""
        for msg in ctx.iter("message"):
            yield name, msg


def is_unfinished(msg):
    tr = msg.find("translation")
    return tr is None or tr.get("type") in ("unfinished",) or not (tr.text or "").strip()


def set_translation(msg, text):
    tr = msg.find("translation")
    if tr is None:
        tr = ET.SubElement(msg, "translation")
    tr.text = text
    if "type" in tr.attrib:
        del tr.attrib["type"]


def reuse(tree):
    """同一句原文在别的上下文已经有译文：没译的这一条照抄（上下文不同、意思相同的界面字很多）。"""
    known = {}
    for name, msg in messages(tree):
        if not is_unfinished(msg):
            known.setdefault(msg.findtext("source"), msg.find("translation").text)
    n = 0
    for name, msg in messages(tree):
        src = msg.findtext("source")
        if is_unfinished(msg) and src in known:
            set_translation(msg, known[src])
            n += 1
    return n


def tools_sources(dump_path):
    """插件显示串的全集：运行时导出（显示名 / 类别 / 参数规格 / 输出字段）+ 插件源码里赋给检查项名与说明的中文字面量。"""
    dump = json.loads(io.open(dump_path, encoding="utf-8").read())
    found = set()
    def add(s):
        if s and has_han(s):
            found.add(s)
    for t in dump:
        add(t.get("display", ""))
        add(t.get("category", ""))
        for s in t.get("specs", []):
            for k in ("label", "group", "tip", "suffix", "fileFilter"):
                add(s.get(k, ""))
            for e in s.get("enumText", []):
                add(e)
        for f in t.get("fields", []):
            add(f.get("display", ""))
            add(f.get("unit", ""))
    for s in tools_source_scan():
        add(s)
    return sorted(found)


def tools_source_scan():
    """插件源码里运行时才定的显示串（运行时导出拿不到的）：检查项名 / 单位 / 叠加文字。
    认三种写法：① strName / strItemName / strUnit / strText 赋值那一行里的中文字面量（含三目两支）；
    ② 局部构造糖 addItem( / item( 的第一个实参；③ 同一行里有 CheckItem 的初始化。说明（strNote）多带参数、归 P6h 在产生处译，不收。"""
    lit = re.compile(r'QStringLiteral\("((?:[^"\\\n]|\\.)*)"\)')
    assign = re.compile(r'\b(?:strName|strItemName|strUnit|strText)\s*=')
    helper = re.compile(r'\b(?:addItem|item)\s*\(\s*QStringLiteral\("((?:[^"\\\n]|\\.)*)"\)')
    out_set = set()
    base = os.path.join(ROOT, "src", "06检测工具")
    for dp, dn, fn in os.walk(base):
        for f in fn:
            if not f.endswith((".cpp", ".h")):
                continue
            pending = ""   # 赋值语句跨行（三目分两行写）时攒到分号为止
            for line in io.open(os.path.join(dp, f), encoding="utf-8-sig"):
                if "QZ_LOG" in line or "strError" in line or "pErr" in line:
                    pending = ""
                    continue   # 日志与报错不在这里收（报错归 P6h）
                if pending or assign.search(line):
                    pending += line
                    if ";" in line:
                        for m in lit.finditer(pending):
                            if "%" not in m.group(1):   # 带占位符的是拼出来的句子，按原文找不到译文
                                out_set.add(m.group(1))
                        pending = ""
                for m in helper.finditer(line):
                    out_set.add(m.group(1))
    return out_set


def cmd_tools_update(dump_path):
    """重建 tools_en.ts：原文取 tools_sources()，已有译文原样保留，新的记「未完成」，源里没了的删掉。"""
    old = {}
    if os.path.exists(TOOLS_TS):
        for name, msg in messages(load_ts(TOOLS_TS)):
            if not is_unfinished(msg):
                old[msg.findtext("source")] = msg.find("translation").text
    root = ET.Element("TS", {"version": "2.1", "language": "en", "sourcelanguage": "zh_CN"})
    ctx = ET.SubElement(root, "context")
    ET.SubElement(ctx, "name").text = TOOLS_CTX
    n_new = 0
    for src in tools_sources(dump_path):
        msg = ET.SubElement(ctx, "message")
        ET.SubElement(msg, "source").text = src
        tr = ET.SubElement(msg, "translation")
        if src in old:
            tr.text = old[src]
        else:
            tr.set("type", "unfinished")
            n_new += 1
    save_ts(ET.ElementTree(root), TOOLS_TS)
    out("tools_en.ts：%d 条，其中新的 %d 条" % (len(ctx.findall("message")), n_new))
    return 0


def cmd_update():
    exe = os.path.join(QT_BIN, "lupdate.exe" if os.name == "nt" else "lupdate")
    dirs = [os.path.join(ROOT, d) for d in SCAN_DIRS]
    args = [exe, "-extensions", "cpp,h", "-locations", "none", "-no-obsolete", "-source-language", "zh_CN", "-target-language", "en"] + dirs + ["-ts", TS_FILE]
    os.makedirs(os.path.dirname(TS_FILE), exist_ok=True)
    r = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    sys.stdout.buffer.write(r.stdout)
    if r.returncode != 0:
        return r.returncode
    tree = load_ts()
    n = reuse(tree)
    save_ts(tree)
    out("按原文复用译文 %d 条" % n)
    return cmd_stats()


def cmd_todo(path):
    tree = load_ts()
    items = [{"context": name, "source": msg.findtext("source"), "en": ""} for name, msg in messages(tree) if is_unfinished(msg)]
    target = path or os.path.join(ROOT, ".tmp_test", "i18n_todo.json")
    os.makedirs(os.path.dirname(target), exist_ok=True)
    io.open(target, "w", encoding="utf-8").write(json.dumps(items, ensure_ascii=False, indent=1))
    out("没译的 %d 条 → %s" % (len(items), target))
    return 0


def cmd_fill(path):
    items = json.loads(io.open(path, encoding="utf-8").read())
    table = {(it["context"], it["source"]): it["en"] for it in items if it.get("en", "").strip()}
    tree = load_ts()
    n = 0
    for name, msg in messages(tree):
        key = (name, msg.findtext("source"))
        if key in table:
            set_translation(msg, table[key])
            n += 1
    n += reuse(tree)
    save_ts(tree)
    out("写回 %d 条" % n)
    return cmd_stats()


def cmd_stats():
    tree = load_ts()
    done = {}
    todo = {}
    for name, msg in messages(tree):
        (todo if is_unfinished(msg) else done)[name] = (todo if is_unfinished(msg) else done).get(name, 0) + 1
    names = sorted(set(done) | set(todo))
    for name in names:
        out("%-48s 已译 %4d  未译 %4d" % (name, done.get(name, 0), todo.get(name, 0)))
    out("合计 已译 %d  未译 %d" % (sum(done.values()), sum(todo.values())))
    return 0


def main(argv):
    if len(argv) < 2:
        out(__doc__ or "用法见文件头")
        return 2
    cmd = argv[1]
    if cmd == "--tools":   # 20260930 ZJH P6g：后面的 todo / fill / stats 作用在插件显示串那份 tools_en.ts 上
        global TS_FILE
        TS_FILE = TOOLS_TS
        return main(argv[1:])
    if cmd == "tools-update":
        return cmd_tools_update(argv[2])
    if cmd == "update":
        return cmd_update()
    if cmd == "todo":
        return cmd_todo(argv[2] if len(argv) > 2 else None)
    if cmd == "fill":
        return cmd_fill(argv[2])
    if cmd == "stats":
        return cmd_stats()
    if cmd == "check":
        return cmd_check(argv[2:])
    if cmd == "selftest":
        return cmd_selftest()
    if cmd == "wrap":
        return cmd_wrap(argv[2], argv[3] if len(argv) > 3 and not argv[3].startswith("--") else os.path.splitext(os.path.basename(argv[2]))[0])
    if cmd == "wrap-errors":   # 20260930 ZJH P6h：wrap-errors <文件> [上下文] [--also 行,行,…]
        rest = argv[3:]
        also = ()
        if "--also" in rest:
            k = rest.index("--also")
            also = tuple(int(x) for x in rest[k + 1].split(",") if x.strip())
            rest = rest[:k] + rest[k + 2:]
        ctx = rest[0] if rest else os.path.splitext(os.path.basename(argv[2]))[0]
        return cmd_wrap(argv[2], ctx, errors_only=True, also_lines=also)
    out("认不出的子命令：" + cmd)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
