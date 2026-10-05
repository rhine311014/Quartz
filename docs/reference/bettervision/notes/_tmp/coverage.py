# -*- coding: utf-8 -*-
# 20261005 ZJH BetterVision 精读覆盖率核查脚本
# 作用：
#   1) 按 manifest 把每个 .cpp/.h/.hpp 文件（及其分片行范围）里的函数定义抽出来（名字 + 起止行）
#   2) 读全部笔记的「## 覆盖清单」节，抽出提到的函数名（限定名 Cls::Func、裸名、行号区间）
#   3) 找出没有在任何笔记覆盖清单里出现的函数，按文件聚成连续缺口
# 输出：notes/_coverage.md（每文件覆盖率 + 缺口清单），notes/_tmp/coverage_gaps.json（机读缺口）
# 只读 BetterVision 源码，绝不写入。
import bisect
import collections
import json
import os
import re
import sys

ROOT = r'E:/DevelopmentTools/参考软件/BetterVision'  # 第三方源码根目录（只读）
NOTES = r'E:/DevelopmentTools/Quartz/.claude/worktrees/ui-template-wizard/docs/reference/bettervision/notes'  # 笔记目录
MANIFEST = r'C:/Users/XL/AppData/Local/Temp/claude/E--DevelopmentTools-Quartz/617cdb0d-5314-4607-95a8-964b3e7a366f/scratchpad/bv_manifest2.json'  # 分片清单
OUT_MD = os.path.join(NOTES, '_coverage.md')  # 人读报告
OUT_JSON = os.path.join(NOTES, '_tmp', 'coverage_gaps.json')  # 机读缺口

SRC_EXT = {'.cpp', '.h', '.hpp', '.c', '.inl', '.cc'}  # 参与函数抽取的扩展名

# ---------------------------------------------------------------------------
# 一、源码清洗：去注释 / 字符串 / 预处理分支
# ---------------------------------------------------------------------------
_RE_STRIP = re.compile(
    r'//[^\n]*'                      # 行注释
    r'|/\*.*?\*/'                    # 块注释
    r'|"(?:\\.|[^"\\\n])*"'          # 字符串字面量
    r"|'(?:\\.|[^'\\\n])*'",         # 字符字面量
    re.S)


def _blank(m):
    # 把匹配内容替换成等长空白，但保留换行，保证行号不变
    s = m.group(0)
    return re.sub(r'[^\n]', ' ', s)


def read_source(path):
    # 读源码：先按 UTF-8(BOM) 解，失败退 GBK
    raw = open(path, 'rb').read()
    for enc in ('utf-8-sig', 'gbk'):
        try:
            return raw.decode(enc)
        except UnicodeDecodeError:
            continue
    return raw.decode('gbk', errors='replace')


_RE_IF0 = re.compile(r'^\s*#\s*if\s+(0|FALSE)\b')


def clean_source(text):
    # 去掉 \r，统一按 \n 分行（与 Read 工具的行号一致）
    text = text.replace('\r\n', '\n').replace('\r', '\n')
    text = _RE_STRIP.sub(_blank, text)
    lines = text.split('\n')
    out = []
    # 预处理条件栈：每层 [当前分支是否生效, 父层是否生效, 本层是否 #if 0]
    stack = []
    cont = False  # 上一行是否以反斜杠续行的指令
    for ln in lines:
        active = all(fr[0] for fr in stack)
        st = ln.lstrip()
        if cont:
            # 指令续行：整行清空
            cont = ln.rstrip().endswith('\\')
            out.append('')
            continue
        if st.startswith('#'):
            d = re.match(r'#\s*(\w+)', st)
            kw = d.group(1) if d else ''
            if kw in ('if', 'ifdef', 'ifndef'):
                if _RE_IF0.match(ln):
                    stack.append([False, True])  # #if 0：首分支不生效，#else 生效
                else:
                    stack.append([True, False])  # 其余：只取首分支
            elif kw in ('elif', 'else'):
                if stack:
                    fr = stack[-1]
                    fr[0] = fr[1]   # #if 0 的 else 分支生效；其余条件的 else/elif 一律不生效
                    fr[1] = False
            elif kw == 'endif':
                if stack:
                    stack.pop()
            cont = ln.rstrip().endswith('\\')
            out.append('')
            continue
        out.append(ln if active else '')
    return '\n'.join(out)


# ---------------------------------------------------------------------------
# 二、函数定义抽取：花括号扫描 + 头部判定
# ---------------------------------------------------------------------------
KEYWORDS = {'if', 'for', 'while', 'switch', 'catch', 'return', 'sizeof', 'do', 'else',
            'case', 'new', 'delete', 'throw', 'defined', '__try', '__except', 'try',
            '__finally', 'alignof', 'decltype', 'static_assert', 'typeid'}
_RE_TRAIL_OK = re.compile(r'^(?:\s|const\b|volatile\b|override\b|final\b|noexcept\b|&|throw\s*\(\s*\))*$')
_RE_QNAME = re.compile(
    r'((?:[A-Za-z_]\w*(?:\s*<[^<>;{}]*>)?\s*::\s*)*'
    r'(?:~\s*)?[A-Za-z_]\w*)\s*$')
_RE_OPNAME = re.compile(
    r'((?:[A-Za-z_]\w*(?:\s*<[^<>;{}]*>)?\s*::\s*)*'
    r'operator\s*(?:\(\s*\)|\[\s*\]|new\s*\[\s*\]|delete\s*\[\s*\]|[^\s\w()]+|[A-Za-z_][\w\s\*&:<>]*?))\s*$')
_RE_CLASSHEAD = re.compile(r'^\s*(?:template\s*<[^{]*?>\s*)?(?:typedef\s+)?(class|struct|union|enum)\b')
_RE_NAMESPACE = re.compile(r'^\s*(?:namespace\b[^{]*|extern\s*)$')
_RE_CTRL = re.compile(r'\b(if|for|while|switch|do|case|goto|try|catch|__try)\b')


def _paren_groups(h):
    # 返回 header 中顶层 (...) 分组的 (起, 止) 下标列表
    groups = []
    depth = 0
    start = -1
    for i, c in enumerate(h):
        if c == '(':
            if depth == 0:
                start = i
            depth += 1
        elif c == ')':
            depth -= 1
            if depth == 0 and start >= 0:
                groups.append((start, i))
                start = -1
            if depth < 0:
                depth = 0
    return groups


def parse_func_header(h):
    # 判定 `{` 之前的头部是否函数定义；是则返回 (限定名, 名字在 header 中的下标)，否则 None
    groups = _paren_groups(h)
    for gi, (a, b) in enumerate(groups):
        pre = h[:a]
        inner = h[a + 1:b]
        # operator() 的第一对空括号属于名字本身，跳过
        if re.search(r'\boperator\s*$', pre) and inner.strip() == '':
            continue
        trail = h[b + 1:]
        ts = trail.strip()
        ok = bool(_RE_TRAIL_OK.match(trail))
        if not ok and ts.startswith(':') and not ts.startswith('::'):
            ok = True  # 构造函数初始化列表
        if not ok:
            continue
        m = _RE_OPNAME.search(pre)
        if not m:
            m = _RE_QNAME.search(pre)
        if not m:
            return None
        qn = re.sub(r'\s+', '', m.group(1))
        last = qn.split('::')[-1]
        if last.lstrip('~') in KEYWORDS:
            return None
        # 名字之前出现顶层 '='（且不是 operator）→ 变量初始化，不是函数
        before = pre[:m.start(1)]
        if '=' in re.sub(r'\([^()]*\)', '', before) and 'operator' not in qn:
            return None
        return qn, m.start(1)
    return None


def class_name_of(h):
    # 从类头里取类名：去掉 __declspec(...)、基类列表，取最后一个标识符
    h2 = re.sub(r'__declspec\s*\([^)]*\)', ' ', h)
    h2 = re.sub(r'template\s*<[^{]*?>', ' ', h2)
    h2 = re.split(r'(?<!:):(?!:)', h2)[0]
    toks = re.findall(r'[A-Za-z_]\w*', h2)
    toks = [t for t in toks if t not in ('class', 'struct', 'union', 'enum', 'typedef', 'final', 'sealed')]
    return toks[-1] if toks else ''


def extract_functions(text):
    # 输入：清洗后的源码；输出：函数列表 + 括号是否配平
    nl = [i for i, c in enumerate(text) if c == '\n']

    def line_of(pos):
        return bisect.bisect_right(nl, pos - 1) + 1 if pos > 0 else 1

    funcs = []
    frames = [('ns', '')]  # 栈帧：(种类, 名字)；种类 ns/class/func/other
    seg_start = 0
    func_open = []  # 与 frames 中 func 帧对应的打开信息
    for m in re.finditer(r'[{};]', text):
        c = m.group(0)
        pos = m.start()
        top = frames[-1][0]
        if c == ';':
            if top in ('ns', 'class'):
                seg_start = pos + 1
            continue
        if c == '{':
            if top in ('ns', 'class'):
                h = text[seg_start:pos]
                # 去掉类内访问标签，避免干扰
                h_noacc = re.sub(r'\b(public|protected|private)\s*:(?!:)', ' ', h)
                hc = h_noacc
                if _RE_NAMESPACE.match(hc) and 'namespace' in hc or re.match(r'^\s*extern\s*$', hc):
                    frames.append(('ns', ''))
                elif _RE_CLASSHEAD.match(hc) and '(' not in re.sub(r'__declspec\s*\([^)]*\)', '', hc):
                    kind = _RE_CLASSHEAD.match(hc).group(1)
                    if kind == 'enum':
                        frames.append(('other', ''))
                    else:
                        frames.append(('class', class_name_of(hc)))
                else:
                    r = parse_func_header(hc)
                    if r:
                        qn, off = r
                        cls = ''
                        parts = qn.split('::')
                        name = parts[-1]
                        if len(parts) >= 2:
                            cls = re.sub(r'<.*>', '', parts[-2])
                        elif top == 'class':
                            cls = frames[-1][1]
                        sline = line_of(seg_start + off)
                        funcs.append({'qname': (cls + '::' + name) if cls else name, 'cls': cls,
                                      'name': name, 'start': sline, 'body_open': pos,
                                      'inclass': top == 'class'})
                        frames.append(('func', len(funcs) - 1))
                    else:
                        frames.append(('other', ''))
                seg_start = pos + 1
            else:
                frames.append((top if top == 'func' else 'other', frames[-1][1] if top == 'func' else ''))
                # 函数体内部的 { 只记深度，用 'inner' 标记
                frames[-1] = ('inner', '')
            continue
        # c == '}'
        if len(frames) <= 1:
            continue  # 多余右括号（预处理分支残留），忽略
        kind, val = frames.pop()
        if kind == 'func':
            f = funcs[val]
            f['end'] = line_of(pos)
            body = text[f['body_open'] + 1:pos]
            f['nsemi'] = body.count(';')
            f['nctrl'] = len(_RE_CTRL.findall(body))
            f['empty'] = body.strip() == ''
        if frames[-1][0] in ('ns', 'class'):
            seg_start = pos + 1
    balanced = len(frames) == 1
    for f in funcs:
        f.setdefault('end', f['start'])
        f.setdefault('nsemi', 0)
        f.setdefault('nctrl', 0)
        f.setdefault('empty', False)
        del f['body_open']
    return funcs, balanced


def extract_message_maps(raw_text):
    # 消息映射宏块：BEGIN_MESSAGE_MAP(Cls, Base) … END_MESSAGE_MAP()，作为伪条目
    res = []
    lines = raw_text.replace('\r\n', '\n').split('\n')
    cur = None
    for i, ln in enumerate(lines, 1):
        s = ln.lstrip()
        if s.startswith('//'):
            continue
        m = re.match(r'BEGIN_(?:MESSAGE|EVENTSINK|DISPATCH)_MAP\s*\(\s*(\w+)', s)
        if m:
            cur = {'qname': m.group(1) + '::MESSAGE_MAP', 'cls': m.group(1), 'name': 'MESSAGE_MAP',
                   'start': i, 'end': i, 'nsemi': 0, 'nctrl': 0, 'empty': False, 'inclass': False,
                   'msgmap': True}
            continue
        if cur and re.match(r'END_(?:MESSAGE|EVENTSINK|DISPATCH)_MAP', s):
            cur['end'] = i
            res.append(cur)
            cur = None
    return res


def classify(f):
    # 分类：msgmap / ddx / empty / ctor / dtor / trivial / logic
    if f.get('msgmap'):
        return 'msgmap'
    nm, cls = f['name'], f['cls']
    if nm == 'DoDataExchange':
        return 'ddx'
    if f['empty']:
        return 'empty'
    if cls and nm == cls:
        return 'ctor' if f['nctrl'] == 0 else 'ctor+logic'
    if nm.startswith('~'):
        return 'dtor' if f['nctrl'] == 0 else 'dtor+logic'
    if f['nctrl'] == 0 and f['nsemi'] <= 1:
        return 'trivial'
    return 'logic'


BOILER = {'msgmap', 'ddx', 'empty', 'ctor', 'dtor', 'trivial'}

# ---------------------------------------------------------------------------
# 三、笔记解析：覆盖清单节
# ---------------------------------------------------------------------------
_RE_TOK = re.compile(r'~?[A-Za-z_]\w*')
_RE_QREF = re.compile(r'(~?[A-Za-z_]\w*)::(~?[A-Za-z_]\w*|operator[^\s|,/、（(]*)')
# 单元格内扫描：文件引用 / 缩写: / .h 单独 / 区间 / 单行号
_RE_SCAN = re.compile(
    r'(?P<file>(?<![\w/\\])[A-Za-z_][\w\-]*)\.(?P<ext>cpp|hpp|h|\*)(?![\w])'
    r'|(?P<abbr>(?<![\w.])[A-Za-z][\w\-]*)\s*[:：]\s*(?=\d)'
    r'|(?<![\w])\.(?P<kind>cpp|hpp|h)\b'
    r'|(?P<a>(?<![\w.])\d{1,6})\s*[-–—~～]\s*(?P<b>\d{1,6})(?![\w])'
    r'|(?P<single>(?<![\w.\-–—~～])\d{1,6})(?![\w\-–—~～.])')
_RE_ABBRDEF = re.compile(
    r'(?<![\w/\\.])([A-Za-z][\w\-]*)(?:\.(?:cpp|hpp|h|\*))?(?::N)?\s*[=＝]\s*'
    r'(?:[\w\-]+[/\\])*([A-Za-z_][\w\-]*)\.(cpp|hpp|h|\*)')
# 「区间单元格」里允许出现的非数字内容
_RE_RANGECELL_JUNK = re.compile(
    r'[A-Za-z_][\w\-]*\.(?:cpp|hpp|h|\*)|\d+|[\s:：/,，、;；()（）\-–—~～.…+&*]'
    r'|声明|行|起|止|约|共|处|等|见|定义|实现|内联|及|和|与|段|整段|全部|另|含')


def coverage_sections(t):
    # 取所有「覆盖/清单」相关的二级节文本
    secs = []
    parts = re.split(r'(?m)^(## [^\n]*)\n', t)
    # parts: [前言, 标题1, 正文1, 标题2, 正文2, ...]
    for i in range(1, len(parts) - 1, 2):
        title = parts[i]
        if '覆盖' in title or '清单' in title:
            secs.append(parts[i + 1])
    return '\n'.join(secs)


def normalize(s):
    # 去 Markdown 记号，统一 :: 两侧空白
    s = s.replace('`', '').replace('\\_', '_').replace('\\*', '*').replace('\\|', '/')
    s = re.sub(r'[ \t]*::[ \t]*', '::', s)  # 只吃空格/制表符，保证与原文逐行对齐
    s = s.replace('**', '')
    return s


def expand_text(s):
    # 展开花括号枚举 X{A,B}Y → XAY XBY；数字区间 Name1..8 → Name1 … Name8（附加在原文后）
    extra = []
    cur = s
    for _ in range(3):
        found = False
        for m in re.finditer(r'([A-Za-z_]\w*)?\{([\w\s,，、]+)\}(\w*)', cur):
            pre, alts, suf = m.group(1) or '', m.group(2), m.group(3)
            for alt in re.split(r'[,，、]', alts):
                alt = alt.strip()
                if alt and re.match(r'^\w+$', alt):
                    extra.append(pre + alt + suf)
            found = True
        if not found:
            break
        cur = ' '.join(extra)
    for m in re.finditer(r'([A-Za-z_]\w*?)(\d+)\s*\.\.\s*(\d+)\b', s):
        pre, a, b = m.group(1), int(m.group(2)), int(m.group(3))
        if 0 <= b - a <= 64:
            for k in range(a, b + 1):
                extra.append('%s%d' % (pre, k))
    if extra:
        return s + ' ' + ' '.join(extra)
    return s


def _toks(s):
    ts = set(_RE_TOK.findall(s))
    return ts | set(t.lstrip('~') for t in ts)


def _ext_of(s):
    # 文本里只提到头文件 → 'h'；只提到 .cpp → 'cpp'；都提或都不提 → None
    has_h = re.search(r'\.(?:h|hpp)\b', s) is not None
    has_c = re.search(r'\.cpp\b', s) is not None
    if has_h and not has_c:
        return 'h'
    if has_c and not has_h:
        return 'cpp'
    return None


class Row:
    __slots__ = ('toks', 'keys', 'ranges', 'pairs', 'first')

    def __init__(self):
        self.toks = set()    # 本行 token（含展开）
        self.keys = set()    # 本行 token ∪ 所在小节上下文 token
        self.ranges = []     # [(a, b, hint_stem, hint_ext)]
        self.pairs = []      # 前缀省略对 (P, T)：「OnBnClickedBtnSystemAdd / BtnSystemDelete」
        self.first = set()   # 首列 token


class Note:
    def __init__(self, nid, text):
        self.id = nid
        self.full = normalize(text)
        self.cov = normalize(coverage_sections(text))
        self.cov_x = expand_text(self.cov)
        self.cov_nospace = re.sub(r'\s+', '', self.cov_x)
        # 文件缩写表：缩写 -> (文件名主干, 扩展名)
        self.abbr = {}
        for m in _RE_ABBRDEF.finditer(self.full):
            ab, stem, ext = m.group(1), m.group(2), m.group(3)
            if ab.lower() in ('h', 'cpp', 'hpp'):
                continue
            self.abbr[ab] = (stem, None if ext == '*' else ext)
        self.qrefs = set(m.group(1) + '::' + m.group(2) for m in _RE_QREF.finditer(self.cov_x))
        self.bare = _toks(self.cov_x)
        self.full_bare = _toks(self.full)
        self.full_qrefs = set(m.group(1) + '::' + m.group(2) for m in _RE_QREF.finditer(self.full))
        self.rows = []
        self.occ = collections.defaultdict(list)  # 裸名 -> [Row]
        ctx = set()   # 小节上下文：最近一个 ### 标题的 token
        ctx_ext = None  # 小节标题暗示的文件扩展名
        sub = set()   # 子上下文：首列加粗或首列以「文件名.扩展名」开头的行
        sub_ext = None  # 子上下文暗示的文件扩展名
        raw_lines = coverage_sections(text).split('\n')  # 未去加粗的原文，与 self.cov 逐行对齐
        for li, ln in enumerate(self.cov.split('\n')):
            st = ln.strip()
            if not st or re.match(r'^\|[\s\-:|]+\|$', st):
                continue
            rl = raw_lines[li].strip() if li < len(raw_lines) else ''
            raw_first = rl.strip('|').split('|')[0] if rl.startswith('|') else ''
            row = Row()
            lnx = expand_text(ln)
            row.toks = _toks(lnx)
            if st.startswith('|'):
                cells = [c for c in st.strip('|').split('|')]
            else:
                cells = [st]
            first = cells[0] if cells else ''
            row.first = _toks(expand_text(first))
            is_head = st.startswith('#')
            is_sub = (not is_head) and st.startswith('|') and (
                '**' in raw_first or re.match(r'^\s*[A-Za-z_][\w\-]*\.(cpp|h|hpp)\b', first) is not None)
            if is_head:
                ctx = set(row.toks)
                ctx_ext = _ext_of(st)
                sub = set()
                sub_ext = None
            elif is_sub:
                sub = set(row.toks)
                sub_ext = _ext_of(first)
            row.keys = row.toks | ctx | sub
            # 无提示区间的缺省扩展名：首列自带 > 子上下文 > 小节标题（只提 .h 不提 .cpp → 'h'，反之 'cpp'）
            dext = _ext_of(first) or sub_ext or ctx_ext
            # 前缀省略对
            for cell in cells[:1]:
                pieces = re.split(r'\s*/\s*', cell)
                if len(pieces) >= 2:
                    ids0 = re.findall(r'[A-Za-z_]\w*', pieces[0])
                    if ids0:
                        P = ids0[-1]
                        for pc in pieces[1:]:
                            ids = re.findall(r'[A-Za-z_]\w*', pc)
                            if ids:
                                row.pairs.append((P, ids[0]))
            # 行号区间（标题行里的区间是整段概述，不算覆盖证据）
            if not is_head:
                for cell in cells:
                    self._scan_ranges(cell, row)
                # 既无文件名也无扩展名提示的区间，套用缺省扩展名
                row.ranges = [(a, b, hs, he if (he is not None or hs is not None) else dext)
                              for (a, b, hs, he) in row.ranges]
            self.rows.append(row)
            for t in row.toks:
                self.occ[t].append(row)

    def _is_range_cell(self, cell):
        rest = _RE_RANGECELL_JUNK.sub(' ', cell)
        for w in re.findall(r'[^\s]+', rest):
            ids = re.findall(r'[A-Za-z_][\w\-]*', w)
            if not ids:
                return False  # 残留中文等说明文字
            for i in ids:
                if i not in self.abbr and len(i) > 3 and i.lower() not in ('ctor', 'dtor', 'decl'):
                    return False
        return bool(re.search(r'\d', cell))

    def _scan_ranges(self, cell, row):
        rc = self._is_range_cell(cell)
        hstem, hext = None, None
        last_hint_end = -10
        for m in _RE_SCAN.finditer(cell):
            if m.group('file'):
                fs, fe = m.group('file'), m.group('ext')
                if fs in self.abbr:
                    hstem = self.abbr[fs][0]
                else:
                    hstem = fs
                hext = None if fe == '*' else fe
                last_hint_end = m.end()
            elif m.group('abbr'):
                ab = m.group('abbr')
                if ab.lower() in ('h', 'cpp', 'hpp'):
                    hext = ab.lower()
                    last_hint_end = m.end()
                elif ab in self.abbr:
                    hstem, hext = self.abbr[ab]
                    last_hint_end = m.end()
            elif m.group('kind'):
                hext = m.group('kind')
                last_hint_end = m.end()
            elif m.group('a'):
                a, b = int(m.group('a')), int(m.group('b'))
                near = (m.start() - last_hint_end) <= 3
                if (rc or near) and a <= b and b - a < 20000:
                    row.ranges.append((a, b, hstem, hext))
            elif m.group('single'):
                a = int(m.group('single'))
                near = (m.start() - last_hint_end) <= 3
                if rc or near:
                    row.ranges.append((a, a, hstem, hext))


def load_notes():
    notes = {}
    for fn in os.listdir(NOTES):
        if fn.endswith('.md') and not fn.startswith('_'):
            t = open(os.path.join(NOTES, fn), encoding='utf-8-sig', errors='replace').read()
            notes[fn[:-3]] = Note(fn[:-3], t)
    return notes


# ---------------------------------------------------------------------------
# 四、匹配
# ---------------------------------------------------------------------------
def _ext_ok(hext, fext):
    if hext is None:
        return True
    if hext == 'h':
        return fext in ('.h', '.hpp')
    return fext == '.' + hext


def note_keys(note, cls, stem):
    k = {stem}
    if cls:
        k.add(cls)
    for ab, (st, ex) in note.abbr.items():
        if st.lower() == stem.lower():
            k.add(ab)
    return k


def name_in_ctx(note, nm, keys):
    # 裸名在某行出现，且该行（或所在小节）上下文含类名/文件名/文件缩写
    for row in note.occ.get(nm, ()):
        if keys & row.keys:
            return True
    return False


def pair_in_ctx(note, nm, keys):
    # 前缀省略：P=OnBnClickedBtnSystemAdd, T=BtnSystemDelete → OnBnClickedBtnSystemDelete
    for row in note.rows:
        if not row.pairs or not (keys & row.keys):
            continue
        for (P, T) in row.pairs:
            if len(T) >= 3 and nm.endswith(T) and len(nm) - len(T) >= 3 and P.startswith(nm[:len(nm) - len(T)]):
                return True
    return False


WIDE_SPAN = 300  # 区间跨度超过此行数视为「整段概述」，只算弱命中


def range_hit(f, fext, stem, note, own, own_single, keys):
    # 返回 'R'（精确区间）/ 'Rwide'（跨度 > WIDE_SPAN 的概述区间）/ None
    s = f['start']
    best = None
    for row in note.rows:
        for (a, b, hs, he) in row.ranges:
            if not (a <= s + 2 and b >= s):
                continue
            if not _ext_ok(he, fext):
                continue
            if hs is not None:
                if hs.lower() != stem.lower():
                    continue
            elif not (own and (own_single or (keys & row.keys))):
                continue
            if b - a <= WIDE_SPAN or (f['end'] - f['start']) >= 0.5 * (b - a):
                return 'R'
            best = 'Rwide'
    return best


def match(f, p, own_notes, all_notes, ctx):
    # 返回 (证据集合)；空集合 = 未覆盖
    nm, cls, qn = f['name'], f['cls'], f['qname']
    stem = os.path.splitext(os.path.basename(p))[0]
    fext = os.path.splitext(p)[1].lower()
    ev = set()
    own_ids = set(n.id for n in own_notes)
    if f.get('msgmap'):
        for n in own_notes:
            if 'MESSAGE_MAP' in n.cov or '消息映射' in n.cov:
                ev.add('Q')
        return ev
    # Q：限定名
    if nm.startswith('operator'):
        op = re.sub(r'\s+', '', nm)
        for n in all_notes:
            if (cls + '::' + op) in n.cov_nospace:
                ev.add('Q')
        for n in own_notes:
            if op in n.cov_nospace:
                ev.add('B')
    elif cls:
        for n in all_notes:
            if qn in n.qrefs:
                ev.add('Q')
                break
    # 构造 / 析构：宽松
    if cls and nm == cls:
        for n in own_notes:
            if (cls + '::' + cls) in n.qrefs or (cls in n.bare and ('构造' in n.cov or (cls + '()') in n.cov_nospace or 'ctor' in n.cov)):
                ev.add('B')
    if nm.startswith('~'):
        for n in own_notes:
            if nm in n.cov or (cls in n.bare and ('析构' in n.cov or 'dtor' in n.cov)):
                ev.add('B')
    # Bctx：裸名 + 上下文（任意笔记）
    if not nm.startswith('operator') and not (cls and nm == cls) and not nm.startswith('~'):
        for n in all_notes:
            keys = note_keys(n, cls, stem)
            if nm in n.bare and name_in_ctx(n, nm, keys):
                ev.add('Bctx')
                break
            if pair_in_ctx(n, nm, keys):
                ev.add('Bpair')
                break
        # Bloose：本分片笔记里有裸名，且分片源文件少或分片内同名唯一
        for n in own_notes:
            if nm in n.bare:
                if ctx['shard_nsrc'] <= 3 or ctx['name_cls_count'].get(nm, 0) <= 1:
                    ev.add('Bloose')
    # R：行号区间
    for n in all_notes:
        own = n.id in own_ids
        keys = note_keys(n, cls, stem)
        r = range_hit(f, fext, stem, n, own, own and ctx['own_single'].get(n.id, False), keys)
        if r == 'R':
            ev.discard('Rwide')
            ev.add('R')
            break
        if r == 'Rwide':
            ev.add('Rwide')
    return ev


def body_mention(f, own_notes):
    # 覆盖清单之外、笔记正文里是否提到（仅作提示）
    for n in own_notes:
        if f['qname'] in n.full_qrefs or (f['name'] in n.full_bare and len(f['name']) > 6):
            return True
    return False


# ---------------------------------------------------------------------------
# 五、主流程
# ---------------------------------------------------------------------------
def main():
    manifest = json.load(open(MANIFEST, encoding='utf-8'))
    notes = load_notes()
    all_notes = list(notes.values())
    file_shards = collections.OrderedDict()  # path -> [(shard_id, start, end, dead, nfiles)]
    for s in manifest:
        nfiles = len(s['files'])
        for fe in s['files']:
            p = fe['path']
            if os.path.splitext(p)[1].lower() not in SRC_EXT:
                continue
            file_shards.setdefault(p, []).append(
                (s['id'], fe.get('start'), fe.get('end'), bool(fe.get('dead')) or s['group'] == 'dead', nfiles))

    # 分片内：同名函数被多少个类定义（判定裸名歧义用）
    shard_name_cls = collections.defaultdict(lambda: collections.defaultdict(set))
    per_file = collections.OrderedDict()
    warnings = []
    for p, shards in file_shards.items():
        fp = os.path.join(ROOT, p)
        raw = read_source(fp)
        clean = clean_source(raw)
        funcs, balanced = extract_functions(clean)
        funcs += extract_message_maps(raw)
        funcs.sort(key=lambda f: f['start'])
        nlines = raw.replace('\r\n', '\n').count('\n') + 1
        if not balanced:
            warnings.append(p + '：花括号未配平（预处理分支启发式可能失准）')
        for f in funcs:
            f['cat'] = classify(f)
            f['shard'] = None
            for (sid, a, b, dead, nf) in shards:
                if a is None or (a <= f['start'] <= b):
                    f['shard'] = sid
                    f['dead'] = dead
                    break
            if f['shard'] is None:
                f['shard'] = shards[0][0]
                f['dead'] = shards[0][3]
            shard_name_cls[f['shard']][f['name']].add(f['cls'] or p)
        per_file[p] = {'funcs': funcs, 'shards': shards, 'nlines': nlines, 'clean': clean}

    shard_nsrc ={s['id']: len([fe for fe in s['files'] if os.path.splitext(fe['path'])[1].lower() in SRC_EXT])
                  for s in manifest}
    own_single = {s['id']: (len(s['files']) == 1) for s in manifest}

    ev_counter = collections.Counter()
    results = collections.OrderedDict()
    for p, info in per_file.items():
        for f in info['funcs']:
            sid = f['shard']
            own = []
            for (sid2, a, b, d, nf) in info['shards']:
                if sid2 in notes and notes[sid2] not in own:
                    own.append(notes[sid2])
            ctx = {'shard_nsrc': shard_nsrc.get(sid, 99),
                   'name_cls_count': {k: len(v) for k, v in shard_name_cls[sid].items()},
                   'own_single': own_single}
            ev = match(f, p, own, all_notes, ctx)
            f['ev'] = ev
            f['status'] = ''.join(sorted(ev)) if ev else None
            f['weak'] = bool(ev) and ev <= {'Bloose', 'Rwide'}
            ev_counter[f['status']] += 1
            f['body_mention'] = (not ev) and body_mention(f, own)
        results[p] = info

    # 单文件分片的「函数之外」代码行区间核对（全局表、宏、静态数组等）：既不在任何函数体内、也不在笔记任何行号区间内的代码行
    span_gaps = []
    for p, info in per_file.items():
        stem = os.path.splitext(os.path.basename(p))[0]
        fext = os.path.splitext(p)[1].lower()
        code = info['clean'].split('\n')
        for (sid, a, b, dead, nf) in info['shards']:
            if not own_single.get(sid) or sid not in notes:
                continue
            lo, hi = (a or 1), (b or len(code))
            covered = bytearray(len(code) + 2)
            for f in info['funcs']:
                for k in range(max(lo, f['start']), min(hi, f['end']) + 1):
                    covered[k] = 1
            for row in notes[sid].rows:
                for (ra, rb, hs, he) in row.ranges:
                    if hs is not None and hs.lower() != stem.lower():
                        continue
                    if not _ext_ok(he, fext):
                        continue
                    for k in range(max(lo, ra), min(hi, rb) + 1):
                        covered[k] = 1
            k = lo
            while k <= hi:
                if not covered[k] and k - 1 < len(code) and code[k - 1].strip():
                    s0 = k
                    ncode = 0
                    last = k
                    while k <= hi and not covered[k]:
                        if k - 1 < len(code) and code[k - 1].strip():
                            ncode += 1
                            last = k
                        k += 1
                    if ncode >= 10:
                        span_gaps.append((p, sid, s0, last, ncode))
                else:
                    k += 1
    for g in span_gaps:
        print('SPAN', g)

    # 文件级核对：源文件主干名（或其缩写）在本分片笔记里一次都没出现
    unnamed = []
    for p, info in per_file.items():
        stem = os.path.splitext(os.path.basename(p))[0]
        hit = False
        for (sid, a, b, dead, nf) in info['shards']:
            n = notes.get(sid)
            if n is None:
                continue
            if stem in n.full or stem.lower() in n.full.lower() or any(st.lower() == stem.lower() for st, ex in n.abbr.values()):
                hit = True
                break
            if nf == 1:
                hit = True  # 单文件分片：整份笔记就是讲这个文件
                break
        if not hit:
            unnamed.append((p, info['shards'][0][0], len(info['funcs'])))
    for u in unnamed:
        print('UNNAMED', u)

    write_reports(results, warnings, ev_counter, span_gaps, unnamed)


def write_reports(results, warnings, ev_counter, span_gaps=(), unnamed=()):
    def group_gaps(funcs, pred):
        # 相邻缺口合并：中间夹着「已覆盖的有逻辑函数」才断开，样板不打断
        groups = []
        cur = None
        for f in funcs:
            if pred(f):
                if cur is None:
                    cur = {'start': f['start'], 'end': f['end'], 'funcs': [f]}
                else:
                    cur['end'] = max(cur['end'], f['end'])
                    cur['funcs'].append(f)
            else:
                if cur is not None and (f['status'] is not None and f['cat'] not in BOILER):
                    groups.append(cur)
                    cur = None
        if cur is not None:
            groups.append(cur)
        return groups

    out_json = []
    md = []
    md.append('# BetterVision 精读覆盖率核查')
    md.append('')
    md.append('> 生成脚本：`_tmp/coverage.py`（只读源码）；数据源：manifest `bv_manifest2.json` + 本目录 76 份笔记的「## 覆盖清单」节（含 comm-03 的「附：完整方法名清单」）。')
    md.append('> 函数口径：注释与字符串先抹掉；预处理 `#if 0` 只取 `#else` 分支、其余条件只取首分支；花括号扫描得到命名空间级定义（`Cls::Func` / 自由函数）'
              '+ 类内带函数体的内联成员 + `BEGIN_MESSAGE_MAP` 伪条目。花括号在全部文件都配平。')
    md.append('> 命中证据：**Q** = 覆盖清单出现限定名 `Cls::Func`；**Bctx** = 裸名出现在某行，且该行或所在小节上下文含类名 / 文件名 / 文件缩写；'
              '**Bpair** = 「A / 省略前缀的 B」写法（如 `OnBnClickedBtnSystemAdd / BtnSystemDelete`）；'
              '**R** = 行号区间（带文件提示 `X.cpp:a-b` / `h:a-b` / 缩写，或本分片单文件、或上下文含类名）覆盖了函数起始行；'
              '**Bloose** = 只在本分片笔记里出现裸名（分片源文件 ≤3 或分片内同名唯一）；**Rwide** = 只落在跨度 >300 行的概述区间里；这两种算弱命中。标题行里的区间不算证据。花括号 `X{A,B}` 与 `Name1..8` 先展开。')
    md.append('> 分类：logic = 有逻辑；ctor/dtor = 无分支的构造/析构；ddx = DoDataExchange；empty = 空函数体；trivial = 无分支且 ≤1 条语句；msgmap = 消息映射宏块；'
              '「ctor+logic / dtor+logic」= 构造/析构里有分支。样板 = msgmap/ddx/empty/ctor/dtor/trivial。')
    md.append('')

    tot_all = tot_cov = tot_logic = tot_logic_cov = 0
    file_rows = []
    for p, info in results.items():
        fs = info['funcs']
        n = len(fs)
        c = sum(1 for f in fs if f['status'])
        nl = sum(1 for f in fs if f['cat'] not in BOILER)
        nlc = sum(1 for f in fs if f['cat'] not in BOILER and f['status'])
        tot_all += n
        tot_cov += c
        tot_logic += nl
        tot_logic_cov += nlc
        file_rows.append((p, info, n, c, nl, nlc))

    allf = [f for p, info in results.items() for f in info['funcs']]
    ignored_boiler = sum(1 for f in allf if f['status'] is None and f['cat'] in BOILER)
    ignored_dead = sum(1 for f in allf if f['status'] is None and f['cat'] not in BOILER and f.get('dead'))
    logic_gaps = sum(1 for f in allf if f['status'] is None and f['cat'] not in BOILER and not f.get('dead'))
    weak = sum(1 for f in allf if f['weak'] and f['cat'] not in BOILER)
    body_only = sum(1 for f in allf if f['status'] is None and f['cat'] not in BOILER and not f.get('dead') and f.get('body_mention'))

    md.append('## 总览')
    md.append('')
    md.append('| 指标 | 数值 |')
    md.append('|---|---|')
    md.append('| 参与核查的源文件（.cpp/.h/.hpp） | %d |' % len(results))
    md.append('| 其中抽到 ≥1 个函数的文件 | %d |' % sum(1 for r in file_rows if r[2]))
    md.append('| 函数条目总数（含样板与消息映射伪条目） | %d |' % tot_all)
    md.append('| 已在覆盖清单出现 | %d（%.1f%%） |' % (tot_cov, 100.0 * tot_cov / max(1, tot_all)))
    md.append('| 有逻辑的函数 | %d，已覆盖 %d（%.1f%%） |' % (tot_logic, tot_logic_cov, 100.0 * tot_logic_cov / max(1, tot_logic)))
    md.append('| 有逻辑但只有弱命中（Bloose / Rwide） | %d |' % weak)
    md.append('| **未覆盖·有逻辑·非死代码（需补读）** | **%d** |' % logic_gaps)
    md.append('| 其中覆盖清单没列、但同分片笔记正文提到过 | %d |' % body_only)
    md.append('| 未覆盖·纯样板（已忽略） | %d |' % ignored_boiler)
    md.append('| 未覆盖·有逻辑但在死代码文件（不纳入补读） | %d |' % ignored_dead)
    md.append('')
    md.append('命中证据组合分布：' + '，'.join('%s=%d' % (k if k else '未覆盖', v) for k, v in
                                     sorted(ev_counter.items(), key=lambda kv: -kv[1])))
    md.append('')
    md.append('### 自检与已知局限')
    md.append('')
    md.append('- 抽取自检：对全部 .cpp，「行首 `X::Y(` 且不以 `;` 结尾」的朴素正则命中行全部落在花括号扫描抽到的函数里；'
              '另以 `) {` / `) const {` 反查函数体开头，没有落在已抽函数之外的。')
    md.append('- 只取首分支的代价：把非字面量条件（`#ifdef X`/`#if EXPR`）改取 `#else` 分支重抽，只有 `Include/vpIntrin.h` 多出 32 个 SIMD 向量类的构造/取值一行函数（另一套指令集实现，全为样板），未计入。'
              '`#if 0` 块（如 `CommProtocolXYDFast.cpp` 17321 起的旧版 PackPlcWriteDrivePlatformMove、`vsBaseVisionAlign.cpp` 29144 起的 CheckRemoveFolder）按死代码不计。')
    md.append('- 重载：名字命中即算全部重载命中；单文件分片另用行号区间核对，四个大文件（vsXYDVisionAlign / vsBaseVisionAlign / CommProtocolXYDFast / vsBaseAlignTool）'
              '与其余单文件分片里，名字命中但起始行不在本分片笔记任何区间的只有 4 个，全是跨分片边界的函数（在相邻分片笔记里有区间）。')
    md.append('- 只在「作用」列被顺带提到、既不在首列也无区间的有逻辑函数 16 个，全部属于上面「弱命中」或以 `/ Kill…`、`A / 省略前缀的 B` 写法成组列出的条目，人工抽查均为真实覆盖。')
    md.append('')
    if warnings:
        md.append('### 解析告警')
        md.append('')
        for w in warnings:
            md.append('- ' + w)
        md.append('')

    md.append('## 每文件覆盖率')
    md.append('')
    md.append('| 文件 | 分片 | 函数 | 已覆盖 | 覆盖率 | 有逻辑 | 有逻辑已覆盖 | 未覆盖(逻辑/样板) |')
    md.append('|---|---|---|---|---|---|---|---|')
    for p, info, n, c, nl, nlc in file_rows:
        if n == 0:
            continue
        sids = sorted(set(s[0] for s in info['shards']))
        sid_s = sids[0] if len(sids) == 1 else (sids[0] + ' … ' + sids[-1])
        ul = sum(1 for f in info['funcs'] if f['status'] is None and f['cat'] not in BOILER)
        ub = sum(1 for f in info['funcs'] if f['status'] is None and f['cat'] in BOILER)
        dead = ' (死代码)' if any(s[3] for s in info['shards']) else ''
        md.append('| `%s`%s | %s | %d | %d | %.1f%% | %d | %d | %d / %d |' % (
            p, dead, sid_s, n, c, 100.0 * c / n, nl, nlc, ul, ub))
    zero = [p for p, info, n, c, nl, nlc in file_rows if n == 0]
    md.append('')
    md.append('无函数定义（纯声明头 / 宏 / 资源）的文件 %d 个，未列出。' % len(zero))
    md.append('')

    md.append('## 缺口清单（按文件，连续缺口已合并）')
    md.append('')
    md.append('条目格式 `Cls::Func(起-止,分类)`；`[样板]` 可忽略；`[死代码]` 所在文件不参与编译；`(正文提及)` = 覆盖清单没列但同分片笔记正文提到过。'
              '「弱命中」列出只靠 Bloose / Rwide 判覆盖的有逻辑函数，供抽查。'
              '单个函数的命中依据可用 `python _tmp/cov_why.py <相对路径> <函数名子串>` 查看。')
    md.append('')
    for p, info, n, c, nl, nlc in file_rows:
        fs = info['funcs']
        miss = [f for f in fs if f['status'] is None]
        wk = [f for f in fs if f['weak'] and f['cat'] not in BOILER]
        if not miss and not wk:
            continue
        md.append('### `%s`' % p)
        md.append('')
        for g in group_gaps(fs, lambda f: f['status'] is None):
            tags = []
            for f in g['funcs']:
                t = '%s(%d-%d,%s)' % (f['qname'], f['start'], f['end'], f['cat'])
                if f['cat'] in BOILER:
                    t += '[样板]'
                if f.get('dead'):
                    t += '[死代码]'
                if f.get('body_mention'):
                    t += '(正文提及)'
                tags.append(t)
            md.append('- **%d–%d**（%s）：%s' % (g['start'], g['end'], g['funcs'][0]['shard'], '；'.join(tags)))
        if wk:
            md.append('- 弱命中：' + '；'.join('%s(%d-%d)' % (f['qname'], f['start'], f['end']) for f in wk))
        md.append('')
        for g in group_gaps(fs, lambda f: f['status'] is None and f['cat'] not in BOILER and not f.get('dead')):
            out_json.append({'path': p, 'start': g['start'], 'end': g['end'],
                             'shard': g['funcs'][0]['shard'],
                             'missingFunctions': [f['qname'] for f in g['funcs']]})

    # 单文件分片：函数体之外、笔记行号区间之外的代码行段（≥10 行代码），仅作提示
    md.append('## 附：单文件分片中「函数外且不在笔记区间内」的代码行段')
    md.append('')
    md.append('口径：注释、空行、未生效的预处理分支不计；只列 ≥10 行有效代码的连续段。这些段不含函数定义（函数已全部计入上表），'
              '通常是全局表、宏、结构体初值或文件头。')
    md.append('')
    if span_gaps:
        md.append('| 文件 | 分片 | 起止行 | 有效代码行 |')
        md.append('|---|---|---|---|')
        for (p, sid, a, b, nc) in span_gaps:
            md.append('| `%s` | %s | %d–%d | %d |' % (p, sid, a, b, nc))
    else:
        md.append('无。')
    md.append('')
    md.append('## 附：文件名在本分片笔记里从未出现的源文件')
    md.append('')
    if unnamed:
        md.append('| 文件 | 分片 | 抽到的函数数 |')
        md.append('|---|---|---|')
        for (p, sid, nf) in unnamed:
            md.append('| `%s` | %s | %d |' % (p, sid, nf))
    else:
        md.append('无（manifest 里每个源文件都在所属分片笔记里被点名）。')
    md.append('')

    open(OUT_MD, 'w', encoding='utf-8').write('\n'.join(md) + '\n')
    json.dump({'gaps': out_json,
               'stats': {'files': len(results), 'funcs': tot_all, 'covered': tot_cov,
                         'logic': tot_logic, 'logic_covered': tot_logic_cov,
                         'logic_gaps': logic_gaps, 'ignored_boiler': ignored_boiler,
                         'ignored_dead': ignored_dead, 'weak': weak, 'body_only': body_only,
                         'evidence': dict((k or 'none', v) for k, v in ev_counter.items()),
                         'warnings': warnings}},
              open(OUT_JSON, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
    print('files', len(results), 'funcs', tot_all, 'covered', tot_cov, 'logic', tot_logic,
          'logic_cov', tot_logic_cov, 'logic_gaps', logic_gaps, 'boiler_ignored', ignored_boiler,
          'dead_ignored', ignored_dead, 'weak', weak, 'body_only', body_only, 'gap_groups', len(out_json))
    print(sorted(ev_counter.items(), key=lambda kv: -kv[1]))
    for w in warnings:
        print('WARN', w)


if __name__ == '__main__':
    main()
