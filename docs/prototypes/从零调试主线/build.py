# -*- coding: utf-8 -*-
# 20261022 ZJH 「从零调试主线」原型的本地构建脚本
# 用法：python build.py            —— 生成 index.html（双击就能在浏览器里打开）
#       python build.py --check    —— 先用 node --check 查内联脚本的语法，再生成
# quartz-zero-commission.html 是唯一源文件（也是发布成 Artifact 的那一份，没有 <html>/<head> 外壳）；
# index.html 只是给它包上 doctype / charset / viewport 的外壳，别直接改 index.html
import io
import os
import re
import subprocess
import sys
import tempfile

BASE = os.path.dirname(os.path.abspath(__file__))       # 本脚本所在目录
SRC = os.path.join(BASE, 'quartz-zero-commission.html')  # 原型源文件
OUT = os.path.join(BASE, 'index.html')                   # 生成的可双击打开的页面


def check_syntax(src):
    """20261022 ZJH 抽出全部 <script> 内联脚本，交给 node --check；没装 node 就跳过并提示"""
    js = '\n'.join(re.findall(r'<script>(.*?)</script>', src, re.S))   # 只取内联脚本
    fd, path = tempfile.mkstemp(suffix='.js')                          # 临时文件放系统临时目录，不落进仓库
    os.close(fd)
    try:
        io.open(path, 'w', encoding='utf-8').write(js)
        try:
            r = subprocess.run(['node', '--check', path], capture_output=True, text=True, encoding='utf-8')
        except FileNotFoundError:
            print('没找到 node，跳过语法检查')
            return True
        if r.returncode != 0:
            print(r.stderr)
            return False
        print('语法检查通过')
        return True
    finally:
        os.remove(path)


def main():
    # 20261022 ZJH 输出统一按 UTF-8：经管道 / 编辑器的终端跑时不至于按 GBK 解成乱码（真控制台走宽字符输出，不受影响）
    if hasattr(sys.stdout, 'reconfigure'):
        sys.stdout.reconfigure(encoding='utf-8')
    src = io.open(SRC, encoding='utf-8').read()
    if '--check' in sys.argv and not check_syntax(src):
        sys.exit(1)   # 语法不过不生成，免得双击打开一个白屏
    html = ('<!doctype html>\n<html lang="zh-CN"><head><meta charset="utf-8">'
            '<meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover"></head><body>\n'
            + src + '\n</body></html>\n')
    io.open(OUT, 'w', encoding='utf-8', newline='\n').write(html)
    print('已生成', OUT, len(html), '字节')


if __name__ == '__main__':
    main()
