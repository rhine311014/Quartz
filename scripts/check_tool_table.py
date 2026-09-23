# -*- coding: utf-8 -*-
# 20260923 ZJH 核对 src/06检测工具/README.md 的算子总表与**实际目录**是否一致。
#
# 为什么要有它：那张表是手抄的，而手抄的表一定会过期——09-23 核对时它停在 30 号、
# 缺 11 行、还挂着一个早就删掉的 `09存图`，并且「共 7 类、暂无通信分类」那句在通信节点
# 落地（2026-09-13）之后就不成立了。补的时候我自己还一次性抄重了三行。
#
# 用法（从仓库根跑）：
#     python scripts/check_tool_table.py
# 退出码 0 = 一致；非 0 = 有重复/遗漏/多余，输出里逐个点名。
#
# 刻意**不**接进 CTest：这是一份文档核对，红了不该挡住构建；
# 新增算子时按 README 的「新增一个算子的检查清单」跑一次就够。
import io
import os
import re
import sys

BASE = os.path.join("src", "06检测工具")


def main():
    if not os.path.isdir(BASE):
        print(u"找不到 %s——请从仓库根目录运行" % BASE)
        return 2

    # 实际目录：带 CMakeLists.txt 的才算一个算子（别的子目录不是）
    dirs = [d for d in sorted(os.listdir(BASE))
            if os.path.isdir(os.path.join(BASE, d))
            and os.path.exists(os.path.join(BASE, d, "CMakeLists.txt"))]

    readme = os.path.join(BASE, "README.md")
    s = io.open(readme, encoding="utf-8").read()
    # 算子行的形状：| `目录名` | `类型名` | ...
    listed = re.findall(r"^\| `([^`]+)` \| `", s, re.M)
    # 文件结构那张表里也有同样形状的行，按"目录名以数字开头"筛掉
    listed = [x for x in listed if x and x[0].isdigit()]

    nBad = 0
    dup = sorted({x for x in listed if listed.count(x) > 1})
    if dup:
        nBad += 1
        print(u"重复的行：" + u"、".join(dup))
    missing = [d for d in dirs if d not in listed]
    if missing:
        nBad += 1
        print(u"**表里漏掉的算子**：" + u"、".join(missing))
    extra = [x for x in listed if x not in dirs]
    if extra:
        nBad += 1
        print(u"表里有、目录却没有（算子被删了没同步）：" + u"、".join(extra))

    if nBad == 0:
        print(u"一致：实际 %d 个算子目录，表里 %d 行" % (len(dirs), len(listed)))
    return 1 if nBad else 0


if __name__ == "__main__":
    sys.exit(main())
