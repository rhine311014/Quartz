// 20260929 ZJH 规范审查 P1-3 / P1-4：源码规则扫描（与 TestFieldDecl 同一路数：用例直接读源码树，跑全量就一起跑）。
// 设计文档（docs/superpowers/specs/2026-09-02-quartz-architecture-design.md §3）写了分层，可原来没有任何构建或测试检查，
// 而且已经被违反（审查 A1：01↔03 目录成环、插件编别的插件的源文件、界面直读主从内部件）。用户 09-29 裁定以设计文档为准，
// 本文件只拦五类（20261007 ZJH P2-4b 评审加第 ⑤ 类）：
//   ① 模块依赖方向不合 §3（含：界面直接包含 02 引擎 / 05 主从的头、03 反向包含 01）；
//   ② 检测工具插件之间互相依赖（包含对方的头，或 CMake 里编对方的源文件）；
//   ③ 界面层（07 / 08 / 09）在白名单之外直接调 HALCON 绘图算子（§3「adapter + ui 禁止直接调 HALCON 绘图算子」）；
//   ④ 注释里写本项目文件的「文件:行号」——行号随增删漂移，审查逐条核过 64 处里 31 处已指错（P1-4 已全部改成引用符号名）；
//   ⑤ 20261007 ZJH P2-4b 评审 Minor 6：组合根（10 / 11）包含了带 HALCON 的 06/00公共 头（10应用/CMakeLists.txt 约定这条包含路径只用 QtCore 的头）。
//   （20261028 ZJH 其后陆续加的规则见各用例；P3-b：界面字符串字面量里不许拿 emoji / 符号字当图标）
// 现有违例逐条列在例外清单里；**例外一旦消掉，用例要求同时从清单删掉**——清单只会越收越短，不会悄悄变成白名单
#include <doctest/doctest.h>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QHash>
#include <QPair>     // 20261028 ZJH P3-b：字面量（起点, 原文）
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QVector>   // 20261028 ZJH P3-b：字面量表
#include <algorithm>   // std::remove_if
#include <functional>  // 20261007 ZJH std::function（P2-4b 评审 Minor 6 的传递包含查找）
#include <string>

namespace {

// 20260929 ZJH 仓库里的 src 目录（与 TestFieldDecl 同一取法：QUARTZ_REPO_RECIPES 指向仓库根的 recipes）
QString srcRoot() {
    return QDir(QString::fromUtf8(QUARTZ_REPO_RECIPES) + QStringLiteral("/../src")).absolutePath();
}

// 20260929 ZJH 一个源文件剥离后的三份文本，长度与原文相同、换行保留（行号照原文算）：
//   codeKeepStrings  注释换成空格、字符串照留（扫 #include 用）
//   codeNoStrings    注释与字符串都换成空格（扫算子调用用，免得日志文字里的「DispObj(」误报）
//   commentsOnly     只留注释，代码换成空格（扫注释里的行号引用用）
struct Lexed {
    QString codeKeepStrings;
    QString codeNoStrings;
    QString commentsOnly;
    QVector<QPair<qsizetype, QString>> vecStrings;   // 20261028 ZJH P3-b：每个字符串字面量（起点下标, 引号 / 原始串括号之间的原文，转义照原样）
};

bool isIdentChar(QChar c) { return c.isLetterOrNumber() || c == QLatin1Char('_'); }

Lexed lex(const QString& s) {
    enum class St { Code, LineComment, BlockComment, String, Char, RawString };
    Lexed out;
    out.codeKeepStrings.reserve(s.size());
    out.codeNoStrings.reserve(s.size());
    out.commentsOnly.reserve(s.size());
    St st = St::Code;       // 当前状态
    QString strRawEnd;      // 原始字符串的结束标记 )delim"
    qsizetype nLitStart = 0;   // 20261028 ZJH P3-b：正在读的字符串字面量内容从哪个下标起（引号 / 原始串左括号之后）
    const qsizetype n = s.size();   // 20260929 ZJH 源码字符数；下标一律 qsizetype，与 QString 同型
    // 20260929 ZJH 往三份输出各写一个字符：kind 0 = 代码、1 = 字符串、2 = 注释；换行在三份里都保留
    auto put = [&out](QChar c, int nKind) {
        const QChar blank = (c == QLatin1Char('\n')) ? c : QLatin1Char(' ');
        out.codeKeepStrings.append(nKind == 2 ? blank : c);
        out.codeNoStrings.append(nKind == 0 ? c : blank);
        out.commentsOnly.append(nKind == 2 ? c : blank);
    };
    for (qsizetype i = 0; i < n; ++i) {
        const QChar c = s[i];
        const QChar next = (i + 1 < n) ? s[i + 1] : QChar();
        switch (st) {
        case St::Code:
            if (c == QLatin1Char('/') && next == QLatin1Char('/')) { st = St::LineComment; put(c, 2); break; }
            if (c == QLatin1Char('/') && next == QLatin1Char('*')) { st = St::BlockComment; put(c, 2); put(next, 2); ++i; break; }
            // 20260929 ZJH 原始字符串 R"delim( ... )delim"
            if (c == QLatin1Char('R') && next == QLatin1Char('"') && (i == 0 || !isIdentChar(s[i - 1]))) {
                const qsizetype nOpen = s.indexOf(QLatin1Char('('), i + 2);   // 定界符后面那个左括号
                if (nOpen > 0 && nOpen - (i + 2) <= 16) {
                    strRawEnd = QLatin1Char(')') + s.mid(i + 2, nOpen - (i + 2)) + QLatin1Char('"');
                    for (qsizetype k = i; k <= nOpen; ++k) put(s[k], 1);
                    i = nOpen;
                    nLitStart = nOpen + 1;   // 20261028 ZJH P3-b：内容从左括号后面起
                    st = St::RawString;
                    break;
                }
            }
            if (c == QLatin1Char('"')) { st = St::String; nLitStart = i + 1; put(c, 1); break; }   // 20261028 ZJH P3-b：记下内容起点
            // 20260929 ZJH 数字分隔符 1'000'000 不是字符字面量：前一个是数字、后一个也是数字 / 字母就留在代码里
            if (c == QLatin1Char('\'') && i > 0 && s[i - 1].isDigit() && next.isLetterOrNumber()) { put(c, 0); break; }
            if (c == QLatin1Char('\'')) { st = St::Char; put(c, 1); break; }
            put(c, 0);
            break;
        case St::LineComment:
            if (c == QLatin1Char('\n')) st = St::Code;
            put(c, c == QLatin1Char('\n') ? 0 : 2);
            break;
        case St::BlockComment:
            if (c == QLatin1Char('*') && next == QLatin1Char('/')) { put(c, 2); put(next, 2); ++i; st = St::Code; break; }
            put(c, 2);
            break;
        case St::String:
            if (c == QLatin1Char('\\') && i + 1 < n) { put(c, 1); put(next, 1); ++i; break; }
            if (c == QLatin1Char('"') || c == QLatin1Char('\n')) {
                out.vecStrings.push_back({nLitStart, s.mid(nLitStart, i - nLitStart)});   // 20261028 ZJH P3-b：收下这个字面量的内容
                st = St::Code;   // 换行兜底：不让坏行把后面全吞掉
            }
            put(c, 1);
            break;
        case St::Char:
            if (c == QLatin1Char('\\') && i + 1 < n) { put(c, 1); put(next, 1); ++i; break; }
            if (c == QLatin1Char('\'') || c == QLatin1Char('\n')) st = St::Code;
            put(c, 1);
            break;
        case St::RawString:
            if (s.mid(i, strRawEnd.size()) == strRawEnd) {
                out.vecStrings.push_back({nLitStart, s.mid(nLitStart, i - nLitStart)});   // 20261028 ZJH P3-b：收下原始串的内容
                for (int k = 0; k < strRawEnd.size(); ++k) put(s[i + k], 1);
                i += static_cast<int>(strRawEnd.size()) - 1;
                st = St::Code;
                break;
            }
            put(c, 1);
            break;
        }
    }
    return out;
}

// 20260929 ZJH 相对 src 的路径 → 模块。01视觉内核/abi 单列（插件接口）；06检测工具 按子目录细分（每个插件一个模块）
QString moduleOf(const QString& strRel) {
    const QStringList parts = strRel.split(QLatin1Char('/'));
    if (parts.size() > 2 && parts[0] == QStringLiteral("01视觉内核") && parts[1] == QStringLiteral("abi")) return QStringLiteral("01abi");
    if (parts.size() > 2 && parts[0] == QStringLiteral("06检测工具")) return QStringLiteral("06/") + parts[1];
    return parts[0].left(2);
}

struct SrcFile {
    QString strRel;   // 相对 src 的路径
    Lexed   lexed;    // 剥离后的三份文本
};

// 20260929 ZJH 读 src 下全部源文件（bTests = 连 src/tests 一起）。全仓源文件名唯一（审查 A1 核过），include 按文件名解析
QVector<SrcFile> loadSources(bool bTests) {
    QVector<SrcFile> vec;
    const QString strRoot = srcRoot();
    QDirIterator it(strRoot, {QStringLiteral("*.h"), QStringLiteral("*.hpp"), QStringLiteral("*.cpp"), QStringLiteral("*.inl")},
                    QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString strPath = it.next();
        const QString strRel = QDir(strRoot).relativeFilePath(strPath);
        if (!bTests && strRel.startsWith(QStringLiteral("tests/"))) continue;
        QFile f(strPath);
        if (!f.open(QIODevice::ReadOnly)) continue;
        vec.push_back({strRel, lex(QString::fromUtf8(f.readAll()))});
    }
    return vec;
}

int lineAt(const QString& s, qsizetype nPos) { return static_cast<int>(s.left(nPos).count(QLatin1Char('\n'))) + 1; }

// 20260929 ZJH 例外清单的比对：多出来的是新违例（要改代码），少了的是已消掉的例外（要从清单删）
void checkAgainstExceptions(const QSet<QString>& setFound, const QSet<QString>& setAllowed, const char* szWhat) {
    QStringList lstNew = QStringList(setFound.values());
    lstNew.erase(std::remove_if(lstNew.begin(), lstNew.end(), [&](const QString& k) { return setAllowed.contains(k); }), lstNew.end());
    QStringList lstGone = QStringList(setAllowed.values());
    lstGone.erase(std::remove_if(lstGone.begin(), lstGone.end(), [&](const QString& k) { return setFound.contains(k); }), lstGone.end());
    lstNew.sort();
    lstGone.sort();
    INFO(szWhat, " 新违例（不在例外清单里，改代码）：\n", lstNew.join(QLatin1Char('\n')).toStdString());
    CHECK(lstNew.isEmpty());
    INFO(szWhat, " 已消掉的例外（从清单里删掉这几条）：\n", lstGone.join(QLatin1Char('\n')).toStdString());
    CHECK(lstGone.isEmpty());
}

}   // namespace

// 20260929 ZJH 规范审查 P1-3 ①：依赖方向。允许表按设计文档 §3（ui → adapter → vision → foundation）落到目录：
//   00 底座什么都不依赖；01abi 只依赖底座；vision（01 / 02 / 03 / 05）里 01 可用 02 / 03 / 05，02 / 03 只用底座与 abi；
//   04 通信只用底座与 abi；05 不依赖 04；界面 09 可用内核公共件（01 / 03）与 07 / 08，但**不直接包含 02 引擎、05 主从的头**
//   （用户 09-29 裁定）；10 应用、11 宿主是组合根，不限（11 依赖 10 由 P2-b 抽组合根库解决）
TEST_CASE("源码规则 规范审查 P1-3: 模块依赖按设计文档 §3 的方向（现有违例逐条列例外，消掉一条删一条）") {
    const QVector<SrcFile> vecSrc = loadSources(false);
    REQUIRE(vecSrc.size() > 500);   // 读到了整棵源码树
    QHash<QString, QSet<QString>> mapHeaderMods;   // 头文件名 → 所在模块
    for (const SrcFile& f : vecSrc) {
        const QString strBase = f.strRel.section(QLatin1Char('/'), -1);
        if (!strBase.endsWith(QStringLiteral(".cpp"))) mapHeaderMods[strBase].insert(moduleOf(f.strRel));
    }
    const QHash<QString, QSet<QString>> mapAllow = {
        {QStringLiteral("00"), {}},
        {QStringLiteral("01abi"), {QStringLiteral("00")}},
        {QStringLiteral("01"), {QStringLiteral("00"), QStringLiteral("01abi"), QStringLiteral("02"), QStringLiteral("03"), QStringLiteral("05")}},
        {QStringLiteral("02"), {QStringLiteral("00"), QStringLiteral("01abi")}},
        {QStringLiteral("03"), {QStringLiteral("00"), QStringLiteral("01abi")}},
        {QStringLiteral("04"), {QStringLiteral("00"), QStringLiteral("01abi")}},
        {QStringLiteral("05"), {QStringLiteral("00"), QStringLiteral("01abi"), QStringLiteral("01")}},
        {QStringLiteral("07"), {QStringLiteral("00"), QStringLiteral("01abi"), QStringLiteral("01"), QStringLiteral("02"), QStringLiteral("03"), QStringLiteral("05")}},
        {QStringLiteral("08"), {QStringLiteral("00"), QStringLiteral("01abi"), QStringLiteral("01")}},
        {QStringLiteral("09"), {QStringLiteral("00"), QStringLiteral("01abi"), QStringLiteral("01"), QStringLiteral("03"), QStringLiteral("07"), QStringLiteral("08")}},
        {QStringLiteral("12"), {}},   // 20261020 ZJH Q15a：通讯插件的 C 边界（纯 C，什么都不依赖；插件与组合根包含它）；Q15c：插件工具头与出厂插件也在这里，只用标准库与 Win32
    };
    static const QRegularExpression reInclude(QStringLiteral(R"re(^[ \t]*#[ \t]*include[ \t]*"([^"]+)")re"),
                                              QRegularExpression::MultilineOption);
    QSet<QString> setFound;   // 「文件|include 原文」
    for (const SrcFile& f : vecSrc) {
        const QString strMod = moduleOf(f.strRel);
        if (strMod == QStringLiteral("10") || strMod == QStringLiteral("11")) continue;   // 组合根不限
        for (auto it = reInclude.globalMatch(f.lexed.codeKeepStrings); it.hasNext();) {
            const QString strInc = it.next().captured(1);
            const auto itMods = mapHeaderMods.constFind(strInc.section(QLatin1Char('/'), -1));
            if (itMods == mapHeaderMods.cend()) continue;   // 外部头（Qt / HALCON / 标准库）或生成文件
            for (const QString& strTarget : *itMods) {
                if (strTarget == strMod) continue;
                bool bOk = false;
                if (strMod.startsWith(QStringLiteral("06/"))) {
                    // 20260929 ZJH 插件只许用底座、abi 与 06/00公共（设计文档 §3 tool 插件行）
                    bOk = strTarget == QStringLiteral("00") || strTarget == QStringLiteral("01abi") || strTarget == QStringLiteral("06/00公共");
                } else {
                    bOk = mapAllow.value(strMod).contains(strTarget);
                }
                if (!bOk) setFound.insert(f.strRel + QLatin1Char('|') + strInc);
            }
        }
    }
    // 20260929 ZJH 现有违例（2026-09-29 审查时的全部）。消掉一条就从这里删一条
    const QSet<QString> setAllowed = {
        // 03 → 01：LogThrottle 在 01，被 03 包含，造成 01↔03 目录成环。下沉到 00 要改这两个相机头文件里的成员声明，
        // 而设备线正在改相机文件——按用户 09-29 裁定（高冲突的重构等设备线合入 main 后再做）归入 P2-b
        QStringLiteral("03相机/CameraSupervisor.h|LogThrottle.h"),
        QStringLiteral("03相机/PluginCamera.h|LogThrottle.h"),
        // 界面直读主从内部件（主从状态条 / 状态文字）——待经 07 适配层转一道
        QStringLiteral("09界面/主从/LinkStatusStrip.h|LinkSession.h"),
        QStringLiteral("09界面/主从/LinkStatusStrip.h|PartAggregator.h"),
        QStringLiteral("09界面/主从/LinkStatusText.h|LinkSession.h"),
        QStringLiteral("09界面/主从/LinkStatusText.h|PartAggregator.h"),
        // 界面直读引擎：关于框读 HALCON 运行时与授权信息——待经 07 适配层转一道
        QStringLiteral("09界面/运行画面/AboutInfo.cpp|HalconEngine.h"),
    };
    checkAgainstExceptions(setFound, setAllowed, "依赖方向");
}

// 20261007 ZJH P2-4b 评审 Minor 6：组合根（10 / 11）只许包含 06/00公共 里不带 HALCON 的头——10应用/CMakeLists.txt 对这条包含路径的约定是
// 「header-only、只用 QtCore」（BV 模板模型、取图变换的参数与几何）。带 HALCON 的头（自己或经 06/00公共 里别的头间接包含 <HalconCpp.h>）
// 是插件与用例用的；例外逐条列在下面（消掉一条删一条）
TEST_CASE("源码规则 P2-4b 评审 Minor 6: 组合根只包含 06/00公共 里不带 HALCON 的头（例外逐条列）") {
    const QVector<SrcFile> vecSrc = loadSources(false);   // 20261007 ZJH 不含用例（用例本来就可以包含 HALCON 头）
    REQUIRE(vecSrc.size() > 500);   // 读到了整棵源码树
    // 20261007 ZJH 引号包含（项目内的头）与 <HalconCpp.h>；扫的是剥掉注释、保留字符串的代码
    static const QRegularExpression reInclude(QStringLiteral(R"re(^[ \t]*#[ \t]*include[ \t]*"([^"]+)")re"), QRegularExpression::MultilineOption);
    static const QRegularExpression reHalcon(QStringLiteral(R"re(^[ \t]*#[ \t]*include[ \t]*<HalconCpp\.h>)re"), QRegularExpression::MultilineOption);
    const QString strCommon = QStringLiteral("06检测工具/00公共/");   // 20261007 ZJH 公共件目录（相对 src）
    QSet<QString> setCommon;                   // 20261007 ZJH 06/00公共 的全部头文件名
    QHash<QString, QStringList> mapIncludes;   // 20261007 ZJH 06/00公共 的头文件名 → 它用引号包含的头文件名
    QSet<QString> setDirect;                   // 20261007 ZJH 06/00公共 里直接包含 <HalconCpp.h> 的头文件名
    // 20261007 ZJH 逐个公共件头文件：记名字、引号包含、是否直接含 HALCON
    for (const SrcFile& f : vecSrc) {
        if (!f.strRel.startsWith(strCommon) || f.strRel.endsWith(QStringLiteral(".cpp"))) continue;   // 20261007 ZJH 只看公共件的头
        const QString strBase = f.strRel.section(QLatin1Char('/'), -1);   // 20261007 ZJH 文件名（全仓唯一）
        setCommon.insert(strBase);                                        // 20261007 ZJH 记名字
        for (auto it = reInclude.globalMatch(f.lexed.codeKeepStrings); it.hasNext();) mapIncludes[strBase] << it.next().captured(1).section(QLatin1Char('/'), -1);
        if (reHalcon.match(f.lexed.codeKeepStrings).hasMatch()) setDirect.insert(strBase);   // 20261007 ZJH 直接含 HALCON
    }
    // 20261007 ZJH 间接：在 06/00公共 里沿引号包含往下找，碰到直接包含 HALCON 的就算（深度优先，setSeen 防环）
    std::function<bool(const QString&, QSet<QString>&)> fnPulls = [&](const QString& strBase, QSet<QString>& setSeen) -> bool {
        if (setDirect.contains(strBase)) return true;    // 20261007 ZJH 直接含
        if (setSeen.contains(strBase)) return false;     // 20261007 ZJH 走过了（环）
        setSeen.insert(strBase);                         // 20261007 ZJH 记下
        // 20261007 ZJH 往它包含的公共件头里找
        for (const QString& strInc : mapIncludes.value(strBase)) {
            if (setCommon.contains(strInc) && fnPulls(strInc, setSeen)) return true;   // 20261007 ZJH 间接含
        }
        return false;                                    // 20261007 ZJH 不含
    };
    QSet<QString> setFound;   // 「组合根文件|被包含的头」
    // 20261007 ZJH 逐个组合根源文件：它包含的公共件头带不带进 HALCON
    for (const SrcFile& f : vecSrc) {
        const QString strMod = moduleOf(f.strRel);       // 20261007 ZJH 所在模块
        if (strMod != QStringLiteral("10") && strMod != QStringLiteral("11")) continue;   // 只管组合根
        for (auto it = reInclude.globalMatch(f.lexed.codeKeepStrings); it.hasNext();) {
            const QString strInc = it.next().captured(1).section(QLatin1Char('/'), -1);   // 20261007 ZJH 被包含的文件名
            if (!setCommon.contains(strInc)) continue;   // 不是 06/00公共 的头
            QSet<QString> setSeen;                       // 20261007 ZJH 这一次查找走过的头
            if (fnPulls(strInc, setSeen)) setFound.insert(f.strRel + QLatin1Char('|') + strInc);   // 20261007 ZJH 带进了 HALCON
        }
    }
    // 20261007 ZJH 例外清单（20261102 ZJH 决定 U2 删 BV：唯一一条 10应用/BvTemplateWiring.cpp|BvImageTransfer.h 随文件删除，清单空了）
    const QSet<QString> setAllowed;
    checkAgainstExceptions(setFound, setAllowed, "组合根带进 HALCON 的 06/00公共 头");
}

// 20260929 ZJH 规范审查 P1-3 ②：插件的 CMakeLists 不许编别的插件的源文件（每个插件只依赖 abi 与 06/00公共）
TEST_CASE("源码规则 规范审查 P1-3: 检测工具插件之间不互相编译源文件") {
    const QString strTools = srcRoot() + QStringLiteral("/06检测工具");
    REQUIRE(QDir(strTools).exists());
    static const QRegularExpression reOther(QStringLiteral(R"re(\.\./([^/\s"]+)/)re"));
    QSet<QString> setFound;   // 「插件 -> 被编进来的插件」
    const QStringList lstDirs = QDir(strTools).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& strDir : lstDirs) {
        QFile f(strTools + QLatin1Char('/') + strDir + QStringLiteral("/CMakeLists.txt"));
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QString strText = QString::fromUtf8(f.readAll());
        for (auto it = reOther.globalMatch(strText); it.hasNext();) {
            const QString strOther = it.next().captured(1);
            if (strOther != strDir && strOther != QStringLiteral("00公共")) setFound.insert(strDir + QStringLiteral(" -> ") + strOther);
        }
    }
    // 20260929 ZJH 规范审查 P2-a：唯一一条存量（PLC 写编了 PLC 读的参数类源文件）已随编解码挪进 06/00公共 消掉，清单清空
    const QSet<QString> setAllowed;
    checkAgainstExceptions(setFound, setAllowed, "插件互相编译");
}

// 20260929 ZJH 规范审查 P1-3 ③：界面层（07 / 08 / 09）只有 HALCON 视图本身直接调 HALCON 绘图算子（设计文档 §3）。
// 扫的是剥掉注释与字符串之后的代码（ViewGeometry 的注释里提到 SetColor 不算）
TEST_CASE("源码规则 规范审查 P1-3: 界面层只有 HalconView 直接调 HALCON 绘图算子") {
    const QVector<SrcFile> vecSrc = loadSources(false);
    static const QRegularExpression reDraw(QStringLiteral(
        R"re(\b(DispObj|DispImage|DispColor|DispRegion|DispXld|DispCross|DispLine|DispCircle|DispEllipse|DispRectangle1|DispRectangle2|DispArrow|DispText|DispPolygon|SetColor|SetColored|SetDraw|SetLineWidth|SetLineStyle|SetPart|ClearWindow|FlushBuffer|OpenWindow|SetWindowParam|DumpWindowImage|SetDisplayFont|SetTposition|WriteString)\s*\()re"));
    QSet<QString> setFound;   // 调了绘图算子的界面层文件
    for (const SrcFile& f : vecSrc) {
        const QString strMod = moduleOf(f.strRel);
        if (strMod != QStringLiteral("07") && strMod != QStringLiteral("08") && strMod != QStringLiteral("09")) continue;
        if (reDraw.match(f.lexed.codeNoStrings).hasMatch()) setFound.insert(f.strRel);
    }
    const QSet<QString> setAllowed = {
        QStringLiteral("09界面/运行画面/HalconView.cpp"),   // HALCON 视图本身（HWindow 的唯一持有者）
    };
    checkAgainstExceptions(setFound, setAllowed, "界面层 HALCON 绘图");
}

// 20260929 ZJH 规范审查 P1-4：注释里不写本项目文件的行号。审查逐条核过：64 处「文件:行号」里 31 处已指错（代码一增删就漂），
// P1-4 已全部改成引用符号名。外部头（HALCON / Qt）的行号版本固定，不在此列
TEST_CASE("源码规则 规范审查 P1-4: 注释里不写本项目文件的「文件:行号」（改引符号名）") {
    const QVector<SrcFile> vecSrc = loadSources(true);
    QSet<QString> setNames;   // 本项目全部源文件名
    for (const SrcFile& f : vecSrc) setNames.insert(f.strRel.section(QLatin1Char('/'), -1));
    static const QRegularExpression reRef(QStringLiteral(
        R"re(([A-Za-z0-9_\x{4e00}-\x{9fff}]+\.(?:cpp|h|hpp|inl))\s*(?:[:：]\s*\d+|第\s*\d+\s*行))re"));
    QStringList lstHits;   // 「文件:行 引用原文」
    for (const SrcFile& f : vecSrc) {
        for (auto it = reRef.globalMatch(f.lexed.commentsOnly); it.hasNext();) {
            const QRegularExpressionMatch m = it.next();
            if (!setNames.contains(m.captured(1))) continue;   // 外部头文件：不管
            lstHits << QStringLiteral("%1:%2  %3").arg(f.strRel).arg(lineAt(f.lexed.commentsOnly, m.capturedStart())).arg(m.captured(0));
        }
    }
    lstHits.sort();
    INFO("注释里的本项目文件行号引用（改成引用符号名）：\n", lstHits.join(QLatin1Char('\n')).toStdString());
    CHECK(lstHits.isEmpty());
}

// 20261012 ZJH Q7 评审 B-T8：组合根给装配钩子（AssemblyHooks）的每一个成员都接上了——漏接一个，真机上那颗按钮永远灰着，
// 界面子进程用例自带钩子照不出
TEST_CASE("源码规则 Q7 评审 B-T8: 组合根接上了装配钩子的每一个成员") {
    QFile fH(srcRoot() + QStringLiteral("/09界面/装配/AssemblyHooks.h"));
    REQUIRE(fH.open(QIODevice::ReadOnly));
    const QString strH = QString::fromUtf8(fH.readAll());
    QFile fM(srcRoot() + QStringLiteral("/10应用/main.cpp"));
    REQUIRE(fM.open(QIODevice::ReadOnly));
    const QString strM = QString::fromUtf8(fM.readAll());
    const qsizetype nBeg = strH.indexOf(QStringLiteral("struct AssemblyHooks"));   // 20261012 ZJH 钩子结构体
    REQUIRE(nBeg >= 0);
    const qsizetype nEnd = strH.indexOf(QStringLiteral("};"), nBeg);               // 20261012 ZJH 它的结尾（里面没有嵌套的大括号）
    REQUIRE(nEnd > nBeg);
    const QString strBody = strH.mid(nBeg, nEnd - nBeg);
    const QRegularExpression re(QStringLiteral(R"re(\b(fn[A-Za-z0-9_]+)\s*;)re"));   // 20261012 ZJH 成员：「fnXxx;」
    QStringList lstMembers;
    for (QRegularExpressionMatchIterator it = re.globalMatch(strBody); it.hasNext();) lstMembers << it.next().captured(1);
    REQUIRE(lstMembers.size() >= 12);
    for (const QString& strMember : lstMembers) {
        INFO(strMember.toStdString());
        CHECK(strM.contains(QStringLiteral("asmHooks.") + strMember + QStringLiteral(" =")));
    }
}

// 20261014 ZJH Q12a-T3 C1（裁定 Q12a-R10）：起程序就退出 Windows 节能调度——GUI（main.cpp）与无头（HeadlessRunner.cpp）两条启动路都在日志起来
// （Logger::instance().start）之后调了 applyStartupPowerThrottling（它返回一句日志要记下来）；Q12a 评审 A-m3 起 main.cpp 的非界面分支（评估、FFT 优化）
// 在进无头之前也调一次（结论打到标准输出）。组合根没有用例跑得到，靠源码核
TEST_CASE("source rule Q12a-T3: every startup path opts out of Windows power throttling, after the logger where there is one") {
    for (const QString& strRel : {QStringLiteral("10应用/main.cpp"), QStringLiteral("10应用/HeadlessRunner.cpp")}) {
        INFO(strRel.toStdString());
        QFile f(srcRoot() + QLatin1Char('/') + strRel);   // 20261014 ZJH 组合根源文件
        REQUIRE(f.open(QIODevice::ReadOnly));
        const QString strSrc = QString::fromUtf8(f.readAll());
        const qsizetype nLogger = strSrc.indexOf(QStringLiteral("Logger::instance().start("));   // 20261014 ZJH 日志起来（main.cpp 里是 GUI 路径那一处）
        REQUIRE(nLogger >= 0);
        CHECK(strSrc.indexOf(QStringLiteral("applyStartupPowerThrottling("), nLogger) > nLogger);   // 20261014 ZJH 日志起来之后有一处
    }
    QFile fMain(srcRoot() + QStringLiteral("/10应用/main.cpp"));   // 20261014 ZJH 非界面分支
    REQUIRE(fMain.open(QIODevice::ReadOnly));
    const QString strMain = QString::fromUtf8(fMain.readAll());
    const qsizetype nHeadless = strMain.indexOf(QStringLiteral("HeadlessRunner::run("));   // 20261014 ZJH 进无头
    REQUIRE(nHeadless >= 0);
    const qsizetype nFirstQos = strMain.indexOf(QStringLiteral("applyStartupPowerThrottling("));   // 20261014 ZJH 第一处调用
    CHECK(nFirstQos >= 0);
    CHECK(nFirstQos < nHeadless);   // 20261014 ZJH 评估、FFT 优化走的非界面分支在进无头之前就设了
}

// 20261015 ZJH Q13a 评审 B-V33：产线的生命周期只在产线运行时里改——main 的步骤必须是 makeLineSteps 造的那一份（用例测的就是它），
// 不得绕过运行时直接起装配器、直接给换型管理器接停 / 装 / 起，各条重装路都按策略表取策略、出错进报警台账。组合根没有用例跑得到，靠源码核
TEST_CASE("source rule Q13a: main builds the line steps with makeLineSteps and starts nothing behind the line runtime's back") {
    QFile f(srcRoot() + QStringLiteral("/10应用/main.cpp"));   // 20261015 ZJH 组合根
    REQUIRE(f.open(QIODevice::ReadOnly));
    // 20261015 ZJH 只扫代码：注释里讲历史时会提到旧的 assembleAndStart / ReassemblePolicy::Run（不算违规）
    const QString strSrc = lex(QString::fromUtf8(f.readAll())).codeNoStrings;
    CHECK(strSrc.count(QStringLiteral("makeLineSteps(")) == 1);                  // 20261015 ZJH 一份步骤
    CHECK_FALSE(strSrc.contains(QStringLiteral("assembler.startAll(")));        // 20261015 ZJH 不直接起装配器
    CHECK_FALSE(strSrc.contains(QStringLiteral("recipeMgr.setAssembler(")));    // 20261015 ZJH 换型的停 / 装 / 起由运行时接（attachRecipeManager）
    CHECK_FALSE(strSrc.contains(QStringLiteral("assembleAndStart")));           // 20261015 ZJH 旧的启停编排不复活
    CHECK(strSrc.contains(QStringLiteral("attachRecipeManager(")));
    // 20261015 ZJH 每条重装路都按策略表（B-V32）取策略
    const qsizetype nCalls = strSrc.count(QStringLiteral("lineRt.reassemble(")) + strSrc.count(QStringLiteral("lineRt.reassembleWhenIdle("));
    // 20261029 ZJH 全仓审核 A6-1：界面来源的五条重装（标定保存 / 撤销重做、改拍照位置表、改卡槽、fnReassembleAll）改走 LineSteps 的 reassembleFromUi，
    // 它在内部按路径查策略表——这几条也算按策略表取策略的重装路，一起计数（总数下限照旧 8）
    // 20261029 ZJH 审核 P3c（P2e 报）：BV 导入、撤销 / 重做的结构还原也改走 reassembleFromUi（共七条）——直调运行时重装的只剩自带欠装或闸的三条
    // 20261102 ZJH 决定 U2 删 BV：BV 导入那条随之删除，剩六条
    const qsizetype nUiCalls = strSrc.count(QStringLiteral("reassembleFromUi("));   // 20261029 ZJH main 里经 reassembleFromUi 的重装路
    CHECK(nCalls + nUiCalls >= 8);
    CHECK(strSrc.count(QStringLiteral("reassemblePolicyFor(")) == nCalls);   // 20261029 ZJH 直接调运行时的那几条各自查表（reassembleFromUi 的在 LineSteps 里查）
    // 20261029 ZJH 审核 P3c：直调 lineRt.reassemble 的只许这三条——编辑器应用（被拒时编辑器自己欠着，下一笔改动 / 回生产态 / 启动时再切）、
    // 20261029 ZJH 设备窗口重建（失败时退回原绑定再装，方案与运行对得上）、增删 / 改名工位（fnLineGate 先判忙，闸到重装之间没有事件循环）。
    // 20261029 ZJH BV 导入原来没有忙闸：导入写进方案后重装被「忙」拒、不记欠装，只在导入报告里告警；撤销的闸在切工位之前，切工位可能弹「没应用的改动」三选一，
    // 20261029 ZJH 模态框里产线照常推进（PLC 停止 / 换型让它变忙），之后的重装同样被拒、不记欠装
    CHECK(strSrc.count(QStringLiteral("lineRt.reassemble(")) == 3);   // 20261029 ZJH 直调的条数（修复前 5）
    CHECK(strSrc.count(QStringLiteral("reassembleFromUi(lineRt, quartz::app::ReassemblePath::ApplyTopology, &strErr)")) == 1);   // 20261029 ZJH 撤销 / 重做的结构还原（同编辑器应用的策略）
    {
        // 20261029 ZJH reassembleFromUi 本身必须按策略表取策略、走「忙就记欠装」的 reassembleWhenIdle——不许在里面手写策略或直接 reassemble
        QFile fSteps(srcRoot() + QStringLiteral("/10应用/LineSteps.cpp"));   // 20261029 ZJH 它的实现所在
        REQUIRE(fSteps.open(QIODevice::ReadOnly));
        const QString strSteps = lex(QString::fromUtf8(fSteps.readAll())).codeNoStrings;   // 20261029 ZJH 只扫代码
        const qsizetype nAt = strSteps.indexOf(QStringLiteral("bool reassembleFromUi("));    // 20261029 ZJH 函数定义起点
        REQUIRE(nAt >= 0);
        const qsizetype nEnd = strSteps.indexOf(QStringLiteral("makeLineSteps("), nAt);   // 20261029 ZJH 紧跟其后的下一个函数（体内的 LineCaller{…} 自带右花括号，不能按第一个 } 截）
        REQUIRE(nEnd > nAt);
        const QString strBody = strSteps.mid(nAt, nEnd - nAt);   // 20261029 ZJH 函数体
        CHECK(strBody.contains(QStringLiteral("reassemblePolicyFor(")));     // 20261029 ZJH 按策略表
        CHECK(strBody.contains(QStringLiteral("reassembleWhenIdle(")));      // 20261029 ZJH 忙时记欠装
        CHECK_FALSE(strBody.contains(QStringLiteral("ReassemblePolicy::")));  // 20261029 ZJH 不手写策略
    }
    CHECK_FALSE(strSrc.contains(QStringLiteral("ReassemblePolicy::")));         // 20261015 ZJH 不在 main 里手写策略
    // 20261015 ZJH 出错进报警台账
    CHECK(strSrc.contains(QStringLiteral("LineRuntime::errorRaised, &alarmCenter")));
}

// 20261029 ZJH 审核 P3c（P2e 报）：10应用 与 01视觉内核 的产品代码删目录树一律用 TreeNoFollow.h 的 removeTreeNoFollow，不许用 QDir::removeRecursively——
// 20261029 ZJH Windows 上它会钻进联接点（mklink /J），把链接指向的别处一并删掉（现场常把大目录挪到别的盘再链回来；审核 A6-2、DiskJanitor 同一条）。
// 20261029 ZJH 扫剥掉注释与字符串之后的代码（注释里讲历史会提到它）；键 =「文件 ×次数」，例外逐条写理由，消掉一条删一条
// 20261031 ZJH 审核 P3e：扫描范围扩到 09界面（部署模型拷了一半 / 换不上时删目标、模板页析构删离线评估临时目录，原来三处都用 removeRecursively）；
// 20261031 ZJH removeTreeNoFollow 随之从 10应用 下沉到 00工程底座（09界面 依赖不到 10应用）
TEST_CASE("source rule audit P3c: product code in 10应用, 01视觉内核 and 09界面 removes directory trees with removeTreeNoFollow, not QDir::removeRecursively") {
    const QVector<SrcFile> vecSrc = loadSources(false);   // 20261029 ZJH 产品源码（不含 src/tests）
    REQUIRE(vecSrc.size() > 500);                         // 20261029 ZJH 读到了整棵源码树
    QSet<QString> setFound;                               // 20261029 ZJH 用了 removeRecursively 的「文件 ×次数」
    // 20261029 ZJH 逐个文件数
    for (const SrcFile& f : vecSrc) {
        // 20261031 ZJH 审核 P3e：只扫这三个模块（10应用、01视觉内核、09界面），别的模块跳过
        if (!f.strRel.startsWith(QStringLiteral("10应用/")) && !f.strRel.startsWith(QStringLiteral("01视觉内核/"))
            && !f.strRel.startsWith(QStringLiteral("09界面/"))) continue;
        const qsizetype nUses = f.lexed.codeNoStrings.count(QStringLiteral("removeRecursively("));   // 20261029 ZJH 代码里调了几次
        if (nUses > 0) setFound.insert(QStringLiteral("%1 ×%2").arg(f.strRel).arg(nUses));   // 20261029 ZJH 有就记下
    }
    // 20261029 ZJH 例外清单（20261102 ZJH 决定 U2 删 BV：唯一一条 10应用/AlignImport.cpp ×1（导入旁路守卫）随文件删除，清单空了）
    const QSet<QString> setAllowed;
    checkAgainstExceptions(setFound, setAllowed, "removeRecursively");   // 20261029 ZJH 多出来的是新违例、少了的是已消掉的例外
}

// 20261015 ZJH Q13b 评审 B-I6：组合根的 Q13b 接线没有用例跑得到，靠源码核——开机候选顺序、装不上退回临时空方案（打标记、清路径、一步进出错 0x2202）、
// 从机关掉 2 / 3（角色按候选文件认）、B+18 / B+20 的来源与扫描后推送、换型预检与启动配置、本机告警进报警台账、临时空方案换型前不存
TEST_CASE("source rule Q13b: main resolves the boot recipe in order, falls back to a marked placeholder that boots into error, and wires the recipe commands") {
    QFile f(srcRoot() + QStringLiteral("/10应用/main.cpp"));   // 20261015 ZJH 组合根
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QString strSrc = lex(QString::fromUtf8(f.readAll())).codeNoStrings;   // 20261015 ZJH 只扫代码（注释、字符串换成空格）
    // 20261015 ZJH 开机候选：--solution → 缺省 / 上次 → recipes/default.json（按出现顺序）
    const qsizetype nOpt = strSrc.indexOf(QStringLiteral("!opt.strSolution.isEmpty() ? opt.strSolution"));
    const qsizetype nResolve = strSrc.indexOf(QStringLiteral("resolveStartupRecipe("));
    const qsizetype nDefault = strSrc.indexOf(QStringLiteral("strBootCandidate = quartz::vision::Solution::defaultPath()"));
    REQUIRE(nOpt >= 0);
    CHECK(nResolve > nOpt);
    CHECK(nDefault > nResolve);
    // 20261015 ZJH 装不上：打「临时空方案」标记（A-C2）、清路径（B+18 报 0）、一步进出错（A-M2）
    CHECK(strSrc.contains(QStringLiteral("quartz::vision::markBootFallback(solution)")));
    CHECK(strSrc.contains(QStringLiteral("strSolutionPath.clear()")));
    CHECK(strSrc.contains(QStringLiteral("lineRt.bootIntoError(strBootProblem, quartz::vision::linecode::kRecipeLoadFailed)")));
    CHECK_FALSE(strSrc.contains(QStringLiteral("raiseStartupError")));
    // 20261015 ZJH 角色按候选文件认（A-M8）；从机关掉 2 / 3（写成 bIsSlave 就是每台主机都回 0x2205）
    CHECK(strSrc.contains(QStringLiteral("peekSolutionLink(strSolutionPath")));
    CHECK(strSrc.contains(QStringLiteral("fromJson(linkForRole")));
    CHECK(strSrc.contains(QStringLiteral("lineRt.setRecipeCommandsAvailable(!bIsSlave")));
    // 20261015 ZJH B+18 = 已准备的配方号（卸载 / 停机 0）；B+20 = 配方数，每次扫描后推
    CHECK(strSrc.contains(QStringLiteral("lineRt.preparedRecipeNo()")));
    CHECK(strSrc.contains(QStringLiteral("pMgrForCtl->recipeCount()")));
    CHECK(strSrc.contains(QStringLiteral("RecipeManager::catalogChanged, &lineCtl")));
    // 20261015 ZJH 换型预检与启动配置；PLC 准备没成的本机告警；临时空方案换型前不存
    CHECK(strSrc.contains(QStringLiteral("recipeMgr.setPrecheck(")));
    CHECK(strSrc.contains(QStringLiteral("recipeMgr.setStartupStore(strRecipeStartupStore)")));
    CHECK(strSrc.contains(QStringLiteral("LineRuntime::warningRaised, &alarmCenter")));
    CHECK(strSrc.contains(QStringLiteral("quartz::vision::isBootFallback(solution)")));
}

// 20261024 ZJH P2-a2 评审：组合根「开机一份方案都没有」那条路没有用例跑得到（起整个 quartz.exe），靠源码核——
// 不再装内建示例线（makeDefault）、退回临时空方案并记下、窗口起来后库空才弹「新建方案」框、没建成不弹引导
TEST_CASE("P2-a2 source rule: with no boot candidate main boots a marked empty placeholder instead of the demo line and asks for a new solution before the guide") {
    QFile f(srcRoot() + QStringLiteral("/10应用/main.cpp"));   // 20261024 ZJH 组合根
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QString strSrc = lex(QString::fromUtf8(f.readAll())).codeNoStrings;   // 20261024 ZJH 只扫代码（注释、字符串换成空格）
    CHECK_FALSE(strSrc.contains(QStringLiteral("Solution::makeDefault()")));      // 20261024 ZJH 示例线退役
    CHECK(strSrc.contains(QStringLiteral("bNoSolutionAtBoot = true")));            // 20261024 ZJH 没候选：记下
    CHECK(strSrc.count(QStringLiteral("quartz::vision::markBootFallback(solution)")) == 2);   // 20261024 ZJH 装不上、没候选两处都打临时空方案标记
    const qsizetype nAsk = strSrc.indexOf(QStringLiteral("bNoSolutionAtBoot && recipeMgr.recipes().isEmpty()"));   // 20261024 ZJH 库空才弹
    const qsizetype nShow = strSrc.indexOf(QStringLiteral("window.showNewSolutionDialog()"));
    const qsizetype nGuide = strSrc.indexOf(QStringLiteral("FirstRunGuide guide(&window)"));
    REQUIRE(nAsk >= 0);
    CHECK(nShow > nAsk);                                                           // 20261024 ZJH 先建方案
    CHECK(nGuide > nShow);                                                         // 20261024 ZJH 再引导
    CHECK(strSrc.contains(QStringLiteral("(!bAskNewSolution || bCreated)")));      // 20261024 ZJH 该建没建成不弹引导
}

// 20261018 ZJH Q13e 评审 P2：组合根的 IO 控制线接线没有用例跑得到，靠源码核——换型预检与装配前都核 IO 冲突、报警台账接上、
// 开机前起（受控时开机不自动运行）、退出顺序（运行时 shutdown → IO 控制线停 → 产线控制块停：控制块停可能等通道超时数秒，Ready 不能还亮着）
TEST_CASE("source rule Q13e: main checks the IO conflict in the recipe precheck and before assembly, wires the alarms, starts before boot and stops the IO line before the control block") {
    QFile f(srcRoot() + QStringLiteral("/10应用/main.cpp"));   // 20261018 ZJH 组合根
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QString strSrc = lex(QString::fromUtf8(f.readAll())).codeNoStrings;   // 20261018 ZJH 只扫代码（注释、字符串换成空格）
    CHECK(strSrc.contains(QStringLiteral("lineIo.checkIoConflict(next.io")));   // 20261018 ZJH 换型预检
    CHECK(strSrc.contains(QStringLiteral("lineDeps.fnIoCheck")));               // 20261018 ZJH 装配前（开机、换型、重装）
    CHECK(strSrc.contains(QStringLiteral("lineIo.checkIoConflict(io")));
    CHECK(strSrc.contains(QStringLiteral("LineIoService::commandFailed, &alarmCenter")));
    CHECK(strSrc.contains(QStringLiteral("LineIoService::linkLost, &alarmCenter")));
    const qsizetype nStart = strSrc.indexOf(QStringLiteral("lineIo.start("));    // 20261018 ZJH 起 IO 控制线
    const qsizetype nBoot = strSrc.indexOf(QStringLiteral("lineRt.boot("));      // 20261018 ZJH 开机
    REQUIRE(nStart >= 0);
    REQUIRE(nBoot >= 0);
    CHECK(nStart < nBoot);
    const qsizetype nShutdown = strSrc.indexOf(QStringLiteral("lineRt.shutdown()"));
    const qsizetype nIoStop = strSrc.indexOf(QStringLiteral("lineIo.stop()"));
    const qsizetype nCtlStop = strSrc.indexOf(QStringLiteral("lineCtl.stop()"));
    REQUIRE(nShutdown >= 0);
    REQUIRE(nIoStop >= 0);
    REQUIRE(nCtlStop >= 0);
    CHECK(nShutdown < nIoStop);
    CHECK(nIoStop < nCtlStop);
}

// 20261020 ZJH Q15a-T4：组合根的通讯插件接线没有用例跑得到，靠源码核——开机之前起启用的实例（运行着的 control 实例算受控来源、开机不自动运行）、
// 配方表接换型管理器、退出顺序（运行时 shutdown → 通讯插件停 → IO 控制线停）
TEST_CASE("source rule Q15a: main starts the communication plugins before boot, feeds them the recipe list and stops them after the runtime and before the IO line") {
    QFile f(srcRoot() + QStringLiteral("/10应用/main.cpp"));   // 20261020 ZJH 组合根
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QString strSrc = lex(QString::fromUtf8(f.readAll())).codeNoStrings;   // 20261020 ZJH 只扫代码（注释、字符串换成空格）
    CHECK(strSrc.contains(QStringLiteral("commHost(&lineRt, &lineResults)")));   // 20261020 ZJH 接运行时与汇集器
    CHECK(strSrc.contains(QStringLiteral("commHost.loadAll(Paths::pluginsComm())")));
    CHECK(strSrc.contains(QStringLiteral("commHost.setRecipeSource(")));
    CHECK(strSrc.contains(QStringLiteral("commHost.refreshRecipes()")));
    const qsizetype nStart = strSrc.indexOf(QStringLiteral("commHost.startEnabled()"));   // 20261020 ZJH 起实例
    const qsizetype nBoot = strSrc.indexOf(QStringLiteral("lineRt.boot("));               // 20261020 ZJH 开机
    const qsizetype nBootErr = strSrc.indexOf(QStringLiteral("lineRt.bootIntoError("));   // 20261020 ZJH 开机配方装不上的那条
    REQUIRE(nStart >= 0);
    REQUIRE(nBoot >= 0);
    REQUIRE(nBootErr >= 0);
    CHECK(nStart < nBoot);
    CHECK(nStart < nBootErr);
    const qsizetype nShutdown = strSrc.indexOf(QStringLiteral("lineRt.shutdown()"));
    const qsizetype nCommStop = strSrc.indexOf(QStringLiteral("commHost.stopAll()"));
    const qsizetype nIoStop = strSrc.indexOf(QStringLiteral("lineIo.stop()"));
    REQUIRE(nShutdown >= 0);
    REQUIRE(nCommStop >= 0);
    REQUIRE(nIoStop >= 0);
    CHECK(nShutdown < nCommStop);
    CHECK(nCommStop < nIoStop);
    // 20261020 ZJH Q15b：设备窗口的通讯页接上钩子与两条推送，内置条目与运行画面同一份
    CHECK(strSrc.contains(QStringLiteral("installCommHooks(&devHooks.comm, &commHost, fnLineInfo")));
    CHECK(strSrc.contains(QStringLiteral("CommPluginHost::instancesChanged, &deviceWin")));
    CHECK(strSrc.contains(QStringLiteral("CommPluginHost::instanceLogChanged, &deviceWin")));
    CHECK(strSrc.contains(QStringLiteral("window.setLineControlInfoFn(fnLineInfo)")));
}

// 20261018 ZJH Q13f-T3（设计 R3 / R4）：组合根的从机接线没有用例跑得到，靠源码核——开机之前置受主机控制（开机不自动运行、等主机发启动）、
// 主机的 Control 投到运行时（来源 Link）、产线状态一变写进心跳快照
TEST_CASE("source rule Q13f: main makes a slave controlled by the master before boot, posts the master's control to the runtime and pushes the line status") {
    QFile f(srcRoot() + QStringLiteral("/10应用/main.cpp"));   // 20261018 ZJH 组合根
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QString strSrc = lex(QString::fromUtf8(f.readAll())).codeNoStrings;   // 20261018 ZJH 只扫代码（注释、字符串换成空格）
    const qsizetype nRemote = strSrc.indexOf(QStringLiteral("if (bIsSlave) lineRt.setRemoteControlled(quartz::vision::LineSource::Link, true)"));
    const qsizetype nBoot = strSrc.indexOf(QStringLiteral("lineRt.boot("));
    const qsizetype nBootErr = strSrc.indexOf(QStringLiteral("lineRt.bootIntoError("));
    REQUIRE(nRemote >= 0);
    REQUIRE(nBoot >= 0);
    REQUIRE(nBootErr >= 0);
    CHECK(nRemote < nBoot);      // 20261018 ZJH 开机之前（不然开机就自动运行了）
    CHECK(nRemote < nBootErr);
    CHECK(strSrc.contains(QStringLiteral("linkAsm.setControl(")));
    CHECK(strSrc.contains(QStringLiteral("quartz::vision::LineCaller{quartz::vision::LineSource::Link, QString()}, quartz::vision::LineArgs{}")));
    // 20261019 ZJH Q13f 评审 A-M3：状态码报不含接管的那一份
    CHECK(strSrc.contains(QStringLiteral("linkAsm.setLineStatus(quartz::vision::lineStateCode(lineRt.state(), false), lineRt.statusBits()")));
    CHECK(strSrc.contains(QStringLiteral("LineRuntime::stateChanged, &lineRt, pushLineStatus")));
    // 20261019 ZJH Q13f 评审 B-I5：Control 回调——映射走 slaveControlCommand（有用例）、投递到界面线程再交运行时（链路线程绝不直接调 submit）
    const qsizetype nCtl = strSrc.indexOf(QStringLiteral("linkAsm.setControl("));
    const qsizetype nCtlEnd = strSrc.indexOf(QStringLiteral("const auto pushLineStatus"), nCtl);
    REQUIRE(nCtl >= 0);
    REQUIRE(nCtlEnd > nCtl);
    const QString strCtl = strSrc.mid(nCtl, nCtlEnd - nCtl);   // 20261019 ZJH 回调那一段
    CHECK(strCtl.contains(QStringLiteral("quartz::app::slaveControlCommand(strAction, &eCmd, pErr)")));
    const qsizetype nPost = strCtl.indexOf(QStringLiteral("QMetaObject::invokeMethod(&lineRt"));
    const qsizetype nSubmit = strCtl.indexOf(QStringLiteral("lineRt.submit(eCmd"));
    REQUIRE(nPost >= 0);
    REQUIRE(nSubmit >= 0);
    CHECK(nPost < nSubmit);   // 20261019 ZJH submit 在投递的那个 lambda 里
    CHECK(strCtl.contains(QStringLiteral("Qt::QueuedConnection")));
    // 20261019 ZJH Q13f 评审 A-M6 / B-M4：受主机控制跟着装上的方案的角色走（状态一变对一次）
    CHECK(strSrc.contains(QStringLiteral("lineRt.setRemoteControlled(quartz::vision::LineSource::Link, linkAsm.role() == quartz::link::LinkRole::Slave)")));
}

// 20261018 ZJH Q13f-T4（设计 R6 / R8）：主机退出时停链路之前给从机发 Stop；tick 定时器无条件建
TEST_CASE("source rule Q13f: main sends Stop to the slaves before stopping the links on exit, and always runs the link tick timer") {
    QFile f(srcRoot() + QStringLiteral("/10应用/main.cpp"));   // 20261018 ZJH 组合根
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QString strSrc = lex(QString::fromUtf8(f.readAll())).codeNoStrings;   // 20261018 ZJH 只扫代码（注释、字符串换成空格）
    const qsizetype nSend = strSrc.indexOf(QStringLiteral("linkAsm.sendControlToSlaves("));
    const qsizetype nStop = strSrc.indexOf(QStringLiteral("linkAsm.stop()"));
    REQUIRE(nSend >= 0);
    REQUIRE(nStop >= 0);
    CHECK(nSend < nStop);
    const qsizetype nTimer = strSrc.indexOf(QStringLiteral("QObject::connect(&aggregateTimer"));
    REQUIRE(nTimer >= 0);
    CHECK_FALSE(strSrc.mid(qMax<qsizetype>(0, nTimer - 200), 200).contains(QStringLiteral("isActive")));   // 20261018 ZJH 不再包在 isActive 里
    // 20261019 ZJH Q13f 评审 B-I5：start 本身也不许带条件（原来只扫 connect 之前 200 个字，`if (...) aggregateTimer.start(100);` 照不出）
    const qsizetype nDecl = strSrc.indexOf(QStringLiteral("QTimer aggregateTimer;"));
    const qsizetype nTimerStart = strSrc.indexOf(QStringLiteral("aggregateTimer.start(100);"));
    REQUIRE(nDecl >= 0);
    REQUIRE(nTimerStart > nDecl);
    CHECK_FALSE(strSrc.mid(nDecl, nTimerStart - nDecl).contains(QStringLiteral("if (")));
    // 20261019 ZJH Q13f 评审 B-I5：退出时发的是 Stop（字符串在 codeNoStrings 里被抹成空格——这一句按留字符串的那一份核）
    QFile f2(srcRoot() + QStringLiteral("/10应用/main.cpp"));
    REQUIRE(f2.open(QIODevice::ReadOnly));
    const QString strKeep = lex(QString::fromUtf8(f2.readAll())).codeKeepStrings;   // 20261019 ZJH 注释换成空格、字符串照留
    const qsizetype nStopSend = strKeep.indexOf(QStringLiteral("linkAsm.sendControlToSlaves(QStringLiteral(\"Stop\"), 300);"));
    const qsizetype nLinkStop = strKeep.indexOf(QStringLiteral("linkAsm.stop()"));
    REQUIRE(nStopSend >= 0);
    REQUIRE(nLinkStop >= 0);
    CHECK(nStopSend < nLinkStop);
}

// 20261019 ZJH Q13f 评审 A-M4 / B-M3：无头主机的 tick 也对账带起从机——两处退出都要先给从机发 Stop 再停链路
TEST_CASE("source rule Q13f: the headless runner sends Stop to the slaves before stopping the links at both exits") {
    QFile f(srcRoot() + QStringLiteral("/10应用/HeadlessRunner.cpp"));
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QString strSrc = lex(QString::fromUtf8(f.readAll())).codeKeepStrings;   // 20261019 ZJH 注释换成空格、字符串照留
    const QRegularExpression re(QStringLiteral(R"re(linkAsm\.sendControlToSlaves\(QStringLiteral\("Stop"\), 300\);\s*linkAsm\.stop\(\);)re"));
    int nPairs = 0;   // 20261019 ZJH 「发 Stop 紧跟停链路」出现几处
    QRegularExpressionMatchIterator it = re.globalMatch(strSrc);
    while (it.hasNext()) {
        it.next();
        ++nPairs;
    }
    CHECK(nPairs == 2);
}

// 20261018 ZJH Q13f-T5（设计 R9）：主机侧从机出错 / 停机进报警台账、运行画面与产线步骤接上从机产线状态
TEST_CASE("source rule Q13f: the slave line status reaches the alarm list, the run window and the line steps") {
    const auto codeOf = [](const QString& strRel) {
        QFile f(srcRoot() + strRel);
        REQUIRE(f.open(QIODevice::ReadOnly));
        return lex(QString::fromUtf8(f.readAll())).codeNoStrings;   // 20261018 ZJH 只扫代码
    };
    CHECK(codeOf(QStringLiteral("/10应用/main.cpp")).contains(QStringLiteral("LinkBridge::slaveLineChanged, &alarmCenter")));
    CHECK(codeOf(QStringLiteral("/10应用/main.cpp")).contains(QStringLiteral("alarms.raiseOnChange(strLink, bKnown, nBits)")));   // 20261019 ZJH Q13f 评审 B-I5：去重走 SlaveLineAlarms（有用例）
    CHECK(codeOf(QStringLiteral("/09界面/运行画面/RunWindow.cpp")).contains(QStringLiteral("LinkBridge::slaveLineChanged, m_pLinkStrip, &LinkStatusStrip::setSlaveLine")));
    CHECK(codeOf(QStringLiteral("/10应用/LineSteps.cpp")).contains(QStringLiteral("deps.pLink->setSlaveLineFn(")));
}

// 20261026 ZJH 界面子进程的收尾与等待（tests/UiChildSupport.h）：三个 --*-ui-child 入口（20261102 ZJH 原第五个 TestBvTemplateUi、第四个 TestAlignUi 随 BV 删除）一律经 uiChildFinish 打结论行并直接终止本进程、
// 不直接调 std::_Exit（std::_Exit 仍跑各 DLL 的静态与 thread_local 析构：10-26 实抓，被杀的 WINMM 定时器线程攥着主线程投递队列的 QMutex，
// QAnimationTimer 的 thread_local 析构去拿它，永久卡住）；父进程一侧一律经共用的两段等待，不再各写一份 waitForFinished
TEST_CASE("source rule ui-child-exit: UI child processes finish through uiChildFinish and their parents wait through the shared two-stage runner") {
    const QStringList lstFiles{QStringLiteral("TestAsmUi.cpp"), QStringLiteral("TestToolFlowUi.cpp"), QStringLiteral("TestUiDesignerUi.cpp")};   // 20261102 ZJH 三个界面子进程用例文件
    // 20261026 ZJH 会走 ExitProcess（DLL 卸载、thread_local 析构）的几种退法，入口文件里一律不许直接调
    const QStringList lstExits{QStringLiteral("_Exit("), QStringLiteral("std::exit("), QStringLiteral("quick_exit("), QStringLiteral("ExitProcess(")};
    // 20261026 ZJH 逐个文件核四条：不走 ExitProcess 的退法、入口经 uiChildFinish、父进程经共用 runner、不自己 waitForFinished
    for (const QString& strName : lstFiles) {
        INFO(strName.toStdString());
        QFile f(srcRoot() + QStringLiteral("/tests/") + strName);   // 20261026 ZJH 用例源文件
        REQUIRE(f.open(QIODevice::ReadOnly));
        const QString strSrc = lex(QString::fromUtf8(f.readAll())).codeNoStrings;   // 20261026 ZJH 只扫代码（注释里讲历史会提到 std::_Exit）
        // 20261026 ZJH 每一种退法都不许出现
        for (const QString& strExit : lstExits) {
            INFO(strExit.toStdString());
            CHECK_FALSE(strSrc.contains(strExit));
        }
        CHECK(strSrc.contains(QStringLiteral("quartz::test::uiChildFinish(")));        // 20261026 ZJH 入口经它打结论行、收尾
        CHECK(strSrc.contains(QStringLiteral("quartz::test::runUiChildProcess(")));    // 20261026 ZJH 父进程经共用的两段等待
        CHECK_FALSE(strSrc.contains(QStringLiteral("waitForFinished(")));             // 20261026 ZJH 不再各写一份等待
    }
}

// 20261028 ZJH P3-b 视觉体系（设计 2026-10-28-quartz-p3-visual-system-design.md §2）：界面代码（src/09界面 下的 .cpp）的字符串字面量里
// 不再拿 emoji 和符号字当图标——图标一律走 Icons.h（Lucide SVG，按主题着色、按缩放比渲染；符号字随字体走样、150% 屏发糊、切主题不变色）。拦两类：
//   (a) 任何 emoji（码位 ≥ U+1F300）或 U+2600–U+27BF 的杂项符号 / 装饰符号（⚡ ⚠ ★ ✓ ✕ ☀ ☾ ……），出现在字面量任何位置都算；
//   (b) 整个字面量就是、或以「符号 + 空格」开头的当图标用的几何符号 / 箭头（＋ ‹ › ↳ ✓ ✕ × ◆ ◇ □ ○ ◯ ◎ △ ▶ ◀ ▸ ●）。
// 句子里的排版符号（数里的负号 −、占位 —、「A → B」、尺寸 640×480）不拦。故意留着的逐条列在例外清单里（文件 | 字面量 → 理由），
// 消掉一条删一条（checkAgainstExceptions 同时报「新违例」与「已消掉的例外」）
TEST_CASE("P3-b no emoji or glyph icons in UI string literals") {
    // 20261028 ZJH 例外清单：键 = 相对 src/09界面 的路径 +「|」+ 字面量原文；值 = 为什么留着（只给人看，比对只用键）
    // 20261028 ZJH P3-z：原来的六条例外（LineStateView 的 ● ○ ✕、TopBar 的 ● ○ 与「 ▾」）都消掉了——运行 chip 的状态改挂左边图标、
    // 菜单箭头改挂右边的 chevron-down 图标（ElidedChip::setChipTrailingIcon），字里不再有符号。清单现在是空的，新加的要写清理由
    const QHash<QString, QString> mapAllowed{};
    // 20261028 ZJH (b) 类：当图标用的前导符号（评审补了 ↶ ↷ ⟳ ■ ◉）
    const QString strLead = QStringLiteral("＋‹›↳✓✕×◆◇□○◯◎△▶◀▸●↶↷⟳■◉");
    // 20261028 ZJH 把 \uXXXX / \UXXXXXXXX 转义还原成字（免得写成转义绕过规则）；别的转义照原样
    auto fnDecode = [](const QString& strRaw) {
        QString strOut;   // 20261028 ZJH 还原后的文字
        for (qsizetype i = 0; i < strRaw.size(); ++i) {   // 20261028 ZJH 逐字扫
            const qsizetype nRest = strRaw.size() - i - 2;   // 20261028 ZJH 转义字母后面还剩几个字
            if (strRaw[i] == QLatin1Char('\\') && nRest >= 0) {   // 20261028 ZJH 反斜杠且后面还有字：看是不是 \u / \U
                const QChar cEsc = strRaw[i + 1];   // 20261028 ZJH 转义字母
                const int nLen = cEsc == QLatin1Char('u') ? 4 : (cEsc == QLatin1Char('U') ? 8 : 0);   // 20261028 ZJH 十六进制位数（0 = 不是）
                bool bOk = false;   // 20261028 ZJH 十六进制解析成没成
                const uint nCode = (nLen > 0 && nRest >= nLen) ? strRaw.mid(i + 2, nLen).toUInt(&bOk, 16) : 0u;   // 20261028 ZJH 码位
                if (bOk) {   // 20261028 ZJH 是 \u / \U：换成那个字
                    const char32_t c32 = static_cast<char32_t>(nCode);   // 20261028 ZJH fromUcs4 要 char32_t
                    strOut += QString::fromUcs4(&c32, 1);
                    i += 1 + nLen;   // 20261028 ZJH 跳过转义字母与十六进制位
                    continue;
                }
                strOut += strRaw[i];   // 20261028 ZJH 别的转义：反斜杠与转义字母照原样
                strOut += cEsc;
                ++i;
                continue;
            }
            strOut += strRaw[i];   // 20261028 ZJH 普通字
        }
        return strOut;   // 20261028 ZJH 还原后的字面量
    };
    // 20261028 ZJH 一个字面量违不违规：(a) emoji / 杂项符号在任何位置，(b) 整个就是或以「前导符号 + 空格」开头
    auto fnBad = [&strLead](const QString& strLit) {
        const QList<uint> lstCodes = strLit.toUcs4();   // 20261028 ZJH 按码位看（emoji 是代理对）
        for (const uint nCode : lstCodes) {   // 20261028 ZJH (a) 类
            if (nCode >= 0x1F300u || (nCode >= 0x2600u && nCode <= 0x27BFu)) return true;   // 20261028 ZJH emoji / 杂项与装饰符号
        }
        for (const QChar cLead : strLead) {   // 20261028 ZJH (b) 类
            if (strLit == QString(cLead) || strLit.startsWith(QString(cLead) + QLatin1Char(' '))) return true;   // 20261028 ZJH 就是它 / 它 + 空格开头
        }
        // 20261028 ZJH P3-b2 评审：(c) 类——结尾挂一个方向 / 展开符号当图标（「下一页 ▶」「高级（3 项）▸」），换回去照样拦
        for (const QChar cTrail : QStringLiteral("▶◀▸▾▴▲▼")) {
            if (strLit.size() > 1 && strLit.endsWith(cTrail)) return true;
        }
        return false;   // 20261028 ZJH 不违规
    };
    // 20261028 ZJH 判据自检（变异复核：仓里已经没有违例时，判据被改坏了整条用例照样绿——拿已知的好坏样本钉住它）
    CHECK(fnBad(QStringLiteral("🖼")));            // 20261028 ZJH emoji
    CHECK(fnBad(QStringLiteral("⚡ 触发器")));     // 20261028 ZJH 杂项符号当前导图标
    CHECK(fnBad(QStringLiteral("＋ 加工位")));     // 20261028 ZJH 前导「＋ 」
    CHECK(fnBad(QStringLiteral("✕")));             // 20261028 ZJH 整个字面量就是一个符号
    CHECK_FALSE(fnBad(QStringLiteral("配方 A → B")));   // 20261028 ZJH 句中箭头是排版，不算
    CHECK_FALSE(fnBad(QStringLiteral("−1")));           // 20261028 ZJH 数字的负号不算
    CHECK_FALSE(fnBad(QStringLiteral("3×2")));          // 20261028 ZJH 乘号不在开头、后面没空格：不算
    CHECK(fnBad(QStringLiteral("下一页 ▶")));           // 20261028 ZJH 评审：结尾挂符号
    CHECK(fnBad(QStringLiteral("高级（%1 项）▸")));      // 20261028 ZJH 评审：结尾挂符号（无空格）
    CHECK(fnBad(QStringLiteral("↶ 撤销")));             // 20261028 ZJH 评审：补进前导集合的
    const QString strUiRoot = srcRoot() + QStringLiteral("/09界面");   // 20261028 ZJH 界面层源码目录
    QSet<QString> setFound;   // 20261028 ZJH 扫到的违例（键同例外清单）
    int nFiles = 0;           // 20261028 ZJH 扫了几个文件（防目录读空了假绿）
    QDirIterator it(strUiRoot, {QStringLiteral("*.cpp"), QStringLiteral("*.h")}, QDir::Files, QDirIterator::Subdirectories);   // 20261028 ZJH 评审：头文件里的内联字面量也扫
    while (it.hasNext()) {   // 20261028 ZJH 逐个源文件
        const QString strPath = it.next();   // 20261028 ZJH 绝对路径
        QFile f(strPath);
        if (!f.open(QIODevice::ReadOnly)) continue;   // 20261028 ZJH 读不了：跳过（下面按文件数兜底）
        ++nFiles;
        const QString strRel = QDir(strUiRoot).relativeFilePath(strPath);   // 20261028 ZJH 相对 09界面 的路径
        for (const auto& lit : lex(QString::fromUtf8(f.readAll())).vecStrings) {   // 20261028 ZJH 逐个字符串字面量
            const QString strLit = fnDecode(lit.second);   // 20261028 ZJH 还原转义
            if (fnBad(strLit)) setFound.insert(strRel + QLatin1Char('|') + strLit);   // 20261028 ZJH 记下违例
        }
    }
    REQUIRE(nFiles > 100);   // 20261028 ZJH 读到了整个界面层
    const QStringList lstAllowedKeys = mapAllowed.keys();   // 20261028 ZJH 例外的键
    checkAgainstExceptions(setFound, QSet<QString>(lstAllowedKeys.cbegin(), lstAllowedKeys.cend()), "P3-b 界面字面量里的图标字");
}

// 20261028 ZJH P3-e 视觉体系（设计 2026-10-28-quartz-p3-visual-system-design.md §1.2 §5，审核 V8）：界面代码（src/09界面 下、主题/ 以外）不写颜色字面量——
// 状态色、横幅色、叠加色一律从令牌取（ThemeTokens：colorOk / colorNg / colorOkText / colorNgText / colorWarnText / colorBanner* / colorOverlay* ……）。
// 原来设备页一套 GitHub / Bootstrap 色、设计器控件缺省 MERLIC 色、区域编辑写死的红黄，各管各的，切深浅也不跟。拦两类（注释里的不算）：
//   (a) 代码或字符串里的 #rrggbb / #rrggbbaa 十六进制颜色；
//   (b) Qt 的具名颜色 Qt::red / green / blue / magenta / cyan / yellow / darkGreen / darkRed。
// 故意留着的逐条列在例外清单里（文件 | 原文 → 理由），消掉一条删一条
// 20261028 ZJH P3-e 评审：本规则的范围只到上面两类。不拦：HALCON 颜色名字符串（SetColor("yellow") 回落、"black" 衬边）、
// QColor(r, g, b[, a]) 数字构造（如叠加黑衬 QColor(0, 0, 0, 230)）、样式串里的 rgb() / rgba()（目前仓里没有）——这几类靠评审看
TEST_CASE("P3-e no colour literals in UI code outside the theme") {
    // 20261028 ZJH 例外清单：键 = 相对 src/09界面 的路径 +「|」+ 命中的原文；值 = 为什么留着（只给人看，比对只用键）。新加的要写清理由
    const QHash<QString, QString> mapAllowed{
        {QStringLiteral("布局/UiEditSession.cpp|#1e88e5"), QStringLiteral("颜色写错时的提示语里举的格式示例（「颜色要写成 #rrggbb（如 #1e88e5）」），是给人看的字，不是界面配色")},
    };
    static const QRegularExpression s_reHex(QStringLiteral("#[0-9A-Fa-f]{6}(?:[0-9A-Fa-f]{2})?(?![0-9A-Za-z_])"));   // 20261028 ZJH (a) 类：6 / 8 位十六进制，后面不能再接字母数字
    static const QRegularExpression s_reNamed(QStringLiteral("\\bQt::(?:red|green|blue|magenta|cyan|yellow|darkGreen|darkRed)\\b"));   // 20261028 ZJH (b) 类：具名颜色
    // 20261028 ZJH 一段代码里命中的原文（a 类扫保留字符串的那份、b 类扫纯代码那份；注释两份里都已换成空格）
    auto fnHits = [](const Lexed& lx) {
        QStringList lst;   // 20261028 ZJH 命中的原文
        for (auto it = s_reHex.globalMatch(lx.codeKeepStrings); it.hasNext();) lst << it.next().captured(0);   // 20261028 ZJH 十六进制颜色（多在字符串里）
        for (auto it = s_reNamed.globalMatch(lx.codeNoStrings); it.hasNext();) lst << it.next().captured(0);   // 20261028 ZJH 具名颜色（只认代码）
        return lst;   // 20261028 ZJH 交回
    };
    // 20261028 ZJH 判据自检（变异复核：仓里没有违例时判据被改坏了用例照样绿——拿已知样本钉住它）
    CHECK(fnHits(lex(QStringLiteral("p->setStyleSheet(\"color: #d9534f;\");"))) == QStringList{QStringLiteral("#d9534f")});   // 20261028 ZJH 字符串里的 6 位
    CHECK(fnHits(lex(QStringLiteral("return QStringLiteral(\"#ff3b3080\");"))) == QStringList{QStringLiteral("#ff3b3080")});   // 20261028 ZJH 带 alpha 的 8 位
    CHECK(fnHits(lex(QStringLiteral("pen.setColor(Qt::magenta);"))) == QStringList{QStringLiteral("Qt::magenta")});              // 20261028 ZJH 具名颜色
    CHECK(fnHits(lex(QStringLiteral("x = 1;   // 原来是 #6e7681 与 Qt::red"))).isEmpty());                                       // 20261028 ZJH 注释里的不算
    CHECK(fnHits(lex(QStringLiteral("#include \"Theme.h\"\nQFrame#wsPanel{} tr(\"#rrggbb\"); Qt::redirect;"))).isEmpty());   // 20261028 ZJH 预处理、对象名、格式说明、更长的标识符都不算
    const QString strUiRoot = srcRoot() + QStringLiteral("/09界面");   // 20261028 ZJH 界面层源码目录
    QSet<QString> setFound;   // 20261028 ZJH 扫到的违例（键同例外清单）
    int nFiles = 0;           // 20261028 ZJH 扫了几个文件（防目录读空了假绿）
    QDirIterator it(strUiRoot, {QStringLiteral("*.cpp"), QStringLiteral("*.h")}, QDir::Files, QDirIterator::Subdirectories);   // 20261028 ZJH 头文件里的内联代码也扫
    while (it.hasNext()) {   // 20261028 ZJH 逐个源文件
        const QString strPath = it.next();   // 20261028 ZJH 绝对路径
        const QString strRel = QDir(strUiRoot).relativeFilePath(strPath);   // 20261028 ZJH 相对 09界面 的路径
        if (strRel.startsWith(QStringLiteral("主题/"))) continue;   // 20261028 ZJH 主题目录就是定义令牌值的地方：不扫
        QFile f(strPath);
        if (!f.open(QIODevice::ReadOnly)) continue;   // 20261028 ZJH 读不了：跳过（下面按文件数兜底）
        ++nFiles;
        for (const QString& strHit : fnHits(lex(QString::fromUtf8(f.readAll())))) setFound.insert(strRel + QLatin1Char('|') + strHit);   // 20261028 ZJH 记下违例
    }
    REQUIRE(nFiles > 100);   // 20261028 ZJH 读到了整个界面层
    const QStringList lstAllowedKeys = mapAllowed.keys();   // 20261028 ZJH 例外的键
    checkAgainstExceptions(setFound, QSet<QString>(lstAllowedKeys.cbegin(), lstAllowedKeys.cend()), "P3-e 界面代码里的颜色字面量");
}

// 20261028 ZJH P3-i（设计 docs/superpowers/specs/2026-10-28-quartz-p3-visual-system-design.md §9，审核 V10：边距 25 种组合、间隔 9 种）：
// 界面代码里布局的边距 / 间隔只许写 0 或刻度令牌（uiTokens().nSpace1..5 = 4 / 8 / 12 / 16 / 24、nRegionGapPx），不许再写 2 / 6 / 10 这类数字。
// 扫 setContentsMargins / setSpacing / setHorizontalSpacing / setVerticalSpacing / setMargin / setIndent（20261028 ZJH 评审 1 补后两种）调用的实参（去掉注释与字符串），里面出现非 0 的整数字面量就算违例；
// 有意不走刻度的几处列在例外清单里，写清理由（键 = 相对 src/09界面 的路径 +「|」+ 调用原文（空白规整））
TEST_CASE("P3-i layout margins and spacing in UI code are 0 or spacing tokens") {
    const QHash<QString, QString> mapAllowed{
        {QStringLiteral("运行画面/StationTile.cpp|setContentsMargins(2, 2, 2, 2)"),
         QStringLiteral("选中外框与状态条画在 HalconView 原生窗口外面这一圈 2 px 里（见 StationTile.h），放大会让每格的图缩小、外框变粗")},
        {QStringLiteral("运行画面/ExposeWidgets.cpp|setContentsMargins(2, 2, 2, 2)"),
         QStringLiteral("界面设计器控件按现场画的设计矩形摆，2 px 只为不压边框；放到 4 px 会让 20 px 高的小控件放不下内容")},
        {QStringLiteral("运行画面/InteractWidgets.cpp|setContentsMargins(2, 2, 2, 2)"),
         QStringLiteral("同上（设计器的滑条 / 单选组 / 文本框）")},
        // 20261028 ZJH P3-h：原来这里还有 SystemSettingsPage 说明文字缩进 22 px 那一条——说明收进 ⓘ 之后那段标签没了，不再是例外
        {QStringLiteral("工具流程/ToolWorkspace.cpp|setContentsMargins(uiTokens().nSpace2, 2, uiTokens().nSpace2, 2)"),
         QStringLiteral("工具面板的参数 / 结果 / 触发页签竖向只留 2 px：调机态这一列竖向吃紧（12 个后续卡片时整窗最小高度贴着 900），放到 4 px 两排页签就多 8 px")},
        // 20261028 ZJH 评审 6：原来这里还有 ToolWorkspace 卡片行的 setContentsMargins(36, 0, 0, 0)——改成按几何算（cardRowIndent()，与参数列对齐），不再是例外
        {QStringLiteral("运行画面/ElidedChip.cpp|setIndent(m_strIconName.isEmpty() ? -1 : iconPad())"),
         QStringLiteral("−1 是 QLabel 的缺省缩进（按字宽自动），没有图标时还原缺省，不是留边；有图标时让出图标位按图标算")},
    };
    // 20261028 ZJH 评审 1：QLabel::setMargin / setIndent 也是留边——「图像源」说明的 setMargin(10) 没被收口，与下面收成 12 的相机区错开 2 px
    static const QRegularExpression s_reCall(QStringLiteral("\\b(setContentsMargins|setSpacing|setHorizontalSpacing|setVerticalSpacing|setMargin|setIndent)\\s*\\("));   // 20261028 ZJH 六种调用
    static const QRegularExpression s_reLit(QStringLiteral("(?<![\\w.])\\d+(?![\\w.])"));   // 20261028 ZJH 独立的整数字面量（nSpace1 里的 1、0.5 里的数字都不算）
    // 20261028 ZJH 一段代码里违例的调用（调用名 + 实参原文，空白规整）
    auto fnHits = [](const Lexed& lx) {
        QStringList lst;                            // 20261028 ZJH 违例
        const QString& s = lx.codeNoStrings;        // 20261028 ZJH 去掉注释与字符串的代码
        for (auto it = s_reCall.globalMatch(s); it.hasNext();) {   // 20261028 ZJH 逐个调用
            const QRegularExpressionMatch m = it.next();
            qsizetype i = m.capturedEnd();   // 20261028 ZJH 左括号之后
            int nDepth = 1;                  // 20261028 ZJH 括号层数（实参里可能有嵌套调用）
            while (i < s.size() && nDepth > 0) {   // 20261028 ZJH 找配对的右括号
                if (s[i] == QLatin1Char('(')) ++nDepth;
                else if (s[i] == QLatin1Char(')')) --nDepth;
                ++i;
            }
            if (nDepth != 0) continue;   // 20261028 ZJH 括号没配上（不会发生）：跳过
            const QString strArgs = s.mid(m.capturedEnd(), i - 1 - m.capturedEnd());   // 20261028 ZJH 实参原文
            bool bBad = false;   // 20261028 ZJH 有没有非 0 的字面量
            for (auto it2 = s_reLit.globalMatch(strArgs); it2.hasNext();) {
                if (it2.next().captured(0).toInt() != 0) bBad = true;
            }
            if (bBad) lst << m.captured(1) + QLatin1Char('(') + strArgs.simplified() + QLatin1Char(')');   // 20261028 ZJH 记下（空白规整，与例外清单的键同写法）
        }
        return lst;   // 20261028 ZJH 交回
    };
    // 20261028 ZJH 判据自检（变异复核：仓里没有违例时判据被改坏了用例照样绿——拿已知样本钉住它）
    CHECK(fnHits(lex(QStringLiteral("pL->setContentsMargins(6, 2, 6, 2);"))) == QStringList{QStringLiteral("setContentsMargins(6, 2, 6, 2)")});   // 20261028 ZJH 字面量边距
    CHECK(fnHits(lex(QStringLiteral("pL->setSpacing(bCompact ? 3 : n);"))) == QStringList{QStringLiteral("setSpacing(bCompact ? 3 : n)")});      // 20261028 ZJH 三目里的字面量
    CHECK(fnHits(lex(QStringLiteral("g->setHorizontalSpacing(\n  10);"))) == QStringList{QStringLiteral("setHorizontalSpacing(10)")});           // 20261028 ZJH 折行的调用
    CHECK(fnHits(lex(QStringLiteral("pLabel->setMargin(10); pLabel->setIndent(6);"))) == QStringList{QStringLiteral("setMargin(10)"), QStringLiteral("setIndent(6)")});   // 20261028 ZJH 评审 1：标签的留边
    CHECK(fnHits(lex(QStringLiteral("pL->setContentsMargins(0, 0, 0, 0); pL->setSpacing(0);"))).isEmpty());                                      // 20261028 ZJH 0 照写
    CHECK(fnHits(lex(QStringLiteral("pL->setContentsMargins(hvMargins(uiTokens().nSpace3, 0)); pL->setSpacing(uiTokens().nSpace1);"))).isEmpty());   // 20261028 ZJH 令牌
    CHECK(fnHits(lex(QStringLiteral("x = 1;   // 原来 setSpacing(4)\nauto s = QStringLiteral(\"setSpacing(6)\");"))).isEmpty());                // 20261028 ZJH 注释与字符串里的不算
    const QString strUiRoot = srcRoot() + QStringLiteral("/09界面");   // 20261028 ZJH 界面层源码目录（主题目录也扫：部件底座同样走刻度）
    QSet<QString> setFound;   // 20261028 ZJH 扫到的违例（键同例外清单）
    int nFiles = 0;           // 20261028 ZJH 扫了几个文件（防目录读空了假绿）
    int nCalls = 0;           // 20261028 ZJH 扫到几处调用（防判据把调用整个漏掉了假绿）
    QDirIterator it(strUiRoot, {QStringLiteral("*.cpp"), QStringLiteral("*.h")}, QDir::Files, QDirIterator::Subdirectories);   // 20261028 ZJH 头文件里的内联代码也扫
    while (it.hasNext()) {   // 20261028 ZJH 逐个源文件
        const QString strPath = it.next();   // 20261028 ZJH 绝对路径
        const QString strRel = QDir(strUiRoot).relativeFilePath(strPath);   // 20261028 ZJH 相对 09界面 的路径
        QFile f(strPath);
        if (!f.open(QIODevice::ReadOnly)) continue;   // 20261028 ZJH 读不了：跳过（下面按文件数兜底）
        ++nFiles;
        const Lexed lx = lex(QString::fromUtf8(f.readAll()));   // 20261028 ZJH 拆出纯代码
        nCalls += static_cast<int>(s_reCall.globalMatch(lx.codeNoStrings).hasNext() ? 1 : 0);   // 20261028 ZJH 这个文件里有没有调用
        for (const QString& strHit : fnHits(lx)) setFound.insert(strRel + QLatin1Char('|') + strHit);   // 20261028 ZJH 记下违例
    }
    REQUIRE(nFiles > 100);   // 20261028 ZJH 读到了整个界面层
    REQUIRE(nCalls > 50);    // 20261028 ZJH 有调用的文件够多（约 70 个）
    const QStringList lstAllowedKeys = mapAllowed.keys();   // 20261028 ZJH 例外的键
    checkAgainstExceptions(setFound, QSet<QString>(lstAllowedKeys.cbegin(), lstAllowedKeys.cend()), "P3-i 界面代码里布局边距 / 间隔的数字字面量");
}

// 20261028 ZJH P3-h（设计 docs/superpowers/specs/2026-10-28-quartz-p3-visual-system-design.md §8，审核 V13：约 150 个常驻折行说明标签，页面像说明书）：
// 解释 / 原理 / 注意事项收进紧跟在它解释的东西后面的 ⓘ（InfoTip），界面上只留短的下一步提示（一行、次要字色）。留下来的折行（setWordWrap(true)）
// 都是运行时会变的状态 / 结果 / 出错行、数据值、空状态，或部件底座自己。本用例给 src/09界面 下每个文件的 setWordWrap(true) 个数定预算（表里没有的文件 = 0）：
//   超预算 = 新加了常驻折行段落 → 先想能不能收进 ⓘ；真要常驻（动态状态行之类）就有意识地提预算、写清理由；
//   低于预算 = 又收掉了几处 → 把预算一起降下来（表只会越收越紧，同 checkAgainstExceptions「消掉一条删一条」的取向）
TEST_CASE("P3-h resident explanation labels are budgeted") {
    struct Budget {
        int nMax;            // 20261028 ZJH 这个文件里最多几处 setWordWrap(true)
        const char* szWhy;   // 20261028 ZJH 为什么还留着（只给人看，比对只用个数）
    };
    // 20261028 ZJH 预算表：键 = 相对 src/09界面 的路径
    const QHash<QString, Budget> mapBudget{
        {QStringLiteral("主题/ThemedWidgets.cpp"), {3, "部件底座自己：行内横幅的字、空状态的标题与说明（P3-e / g 的部件，不是说明标签）"}},
        {QStringLiteral("图集/ImageSetPanel.cpp"), {1, "模拟运行的汇总行（载入 / 跑完才填）"}},
        {QStringLiteral("工具流程/ExposePage.cpp"), {1, "说明行：数量、问题数与拒绝原因（setHint 随操作换）"}},
        {QStringLiteral("工具流程/ToolFlowView.cpp"), {1, "「被哪个工位触发」来源行（工位名长度不可控）"}},
        {QStringLiteral("工具流程/ToolWorkspace.cpp"), {1, "快速信息页（选中工具的说明与结果，随选中换）；20261103 ZJH 位置修正黄条随位置修正删掉，2 → 1"}},
        {QStringLiteral("标定页/CalibWizard.cpp"), {6, "每步提示行（随步骤与进度换）、「已有标定会被覆盖」的警示、保存页摘要（模式说明已收进 ⓘ）；"
                                                     "20261108 ZJH 板型方向行（随板型换：原点在哪、转 180° 认不认得出——紧挨下面「世界原点相对板原点」两行，填偏移时要看着它）；"
                                                     "20261111 ZJH 4 → 6：① 已有层说明（随已有标定 / 所选模式 / 标哪台相机 / 读不出换）；② 比例页「按去畸变像素理解」两句（用户 11-11 裁定：手填像素当量 / 手敲像素长度旁要有这句，"
                                                     "按有没有内参层显隐，必须紧挨着输入框——收进 ⓘ 就是没人看的那种说明）"}},
        {QStringLiteral("模板制作/TemplatePage.cpp"), {4, "右栏键值（路径）、训练状态行、提示行、右栏标题（模板名），都随选中项 / 训练进度变"}},
        {QStringLiteral("登录/ChangePasswordDialog.cpp"), {1, "口令不合格的原因行"}},
        {QStringLiteral("登录/LoginDialog.cpp"), {2, "调用方给的登录原因（每次不同）、登录失败原因行"}},
        {QStringLiteral("登录/SetupGateDialog.cpp"), {2, "开头一句（点名这次要过什么，带参数）、拒绝原因行（接管说明已收进 ⓘ）"}},
        {QStringLiteral("登录/UserManagerPanel.cpp"), {1, "结果 / 提醒行（十几处 setText）；「只有管理员能看」那句改成一行次要字色"}},
        {QStringLiteral("精度体检/PrecisionCheckPage.cpp"), {1, "wrapLabel 帮手：右栏逐项的层 / 测法 / 原因 / 结果（随选中项重建的数据）"}},
        {QStringLiteral("系统页/AddStationDialog.cpp"), {3, "对位按点分到的相机（随拍照位置数变）、检测多台时列出的全部相机（随台数变，20261103 ZJH 单工位多相机）、拒绝原因红字（说明已收进「类型」后的 ⓘ）"}},
        {QStringLiteral("系统页/FirstRunGuide.cpp"), {1, "向导正文（每页换，是向导的内容本身）"}},
        {QStringLiteral("系统页/NewRecipeDialog.cpp"), {1, "makeText 帮手：配方号格里的值、组合根给的 PLC 换型说法、拒绝原因（方案层说明已收进「起点」后的 ⓘ）"}},
        {QStringLiteral("系统页/NewSolutionDialog.cpp"), {1, "makeNote 帮手：工位表标题（带个数）、产线在跑的提醒、拒绝原因、对位按点分到的相机（说明已收进「方案名」后的 ⓘ）"}},
        {QStringLiteral("系统页/RenameStationDialog.cpp"), {1, "拒绝原因红字（说明已收进「改成」后的 ⓘ）"}},
        {QStringLiteral("系统页/StorageSettingsPanel.cpp"), {3, "结果行（生效 / 被拒原因）、导出进度与结论、状态页（四段说明已收进 ⓘ）"}},
        {QStringLiteral("系统页/SystemSettingsPage.cpp"), {2, "常规页结果行、诊断包导出结论（路径）（逐项说明已收进 ⓘ）"}},
        {QStringLiteral("统计/SpcPanel.cpp"), {1, "过程能力读数行（现场要抄数）"}},
        {QStringLiteral("编辑器/FieldPickerDialog.cpp"), {1, "列表空时的空状态说明（只在空时露；底部补的说明已收进 ⓘ）"}},
        {QStringLiteral("编辑器/FlowListView.cpp"), {1, "清单页脚（行数 / 问题）"}},
        {QStringLiteral("编辑器/NodeResultView.cpp"), {1, "结果视图的提示行（随试跑结果换）"}},
        {QStringLiteral("编辑器/SamplePanel.cpp"), {5, "样本面板的模型 / 张数 / 门槛 / 消息 / 训练状态（全由状态刷新）"}},
        {QStringLiteral("编辑器/SourceCameraPanel.cpp"), {2, "相机区页脚（写入结果 / 原因）、像素当量那一行（20261111 ZJH 两层共存：随标定变的状态说明——叠用 / 没叠用 / 映射要重做 / 比例 X ≠ Y，较长要折行）"}},
        {QStringLiteral("节点设置/CavityPage.cpp"), {1, "wrapLabel 帮手：模型改过的提醒、容差 / 核对结论、消息行（页顶说明已收进 ⓘ）"}},
        {QStringLiteral("节点设置/JudgePage.cpp"), {1, "提示 / 结果行（按「±」之后换成结论）"}},
        {QStringLiteral("节点设置/ModelPage.cpp"), {3, "五步各自的原因、建议消息、模型区体检结论"}},
        {QStringLiteral("节点设置/NodeSetupWindow.cpp"), {1, "试跑 / 训练失败原因行"}},
        {QStringLiteral("节点设置/OutputPage.cpp"), {1, "提示 / 结论行"}},
        {QStringLiteral("节点设置/RegionPage.cpp"), {1, "提示 / 结论行"}},
        {QStringLiteral("节点设置/RulesPage.cpp"), {1, "消息行（原文拆分的结论）"}},
        {QStringLiteral("节点设置/TemplatePane.cpp"), {1, "训练摘要 / 失败原因（含路径）"}},
        {QStringLiteral("装配/AsmDashboard.cpp"), {2, "wrapLabel 帮手（没有装配工位的空状态、金标结论、拍照行、提示、判定原因、运动说明、模板状态、残差、EWMA，全是运行数据）、运动格里非 XYθ 平台那一句"}},
        {QStringLiteral("装配/AsmInspector.cpp"), {1, "makeWrapLabel 帮手：检查器的抬头、名称、节点实现说明（随选中节点换）与各类结论"}},
        {QStringLiteral("装配/AsmMachinePanel.cpp"), {2, "状态行（原因）、缺项清单（机械手平台的说明已收进 ⓘ）"}},
        {QStringLiteral("装配/AsmMarkCards.cpp"), {1, "20261107 ZJH S2：① 组卡逐个位置一行（名字 · 用途 · 训没训：随位置表与训练变，位置名长度不可控；固定那句说明用会让路的条，不占预算）"}},
        {QStringLiteral("装配/AsmStageBoard.cpp"), {7, "卡片的逐行细节 / 原因 / 标题 / 位置挂法、门段标题（已译数据）、空卡槽占位（随定义）（主干说明已收进 ⓘ）"}},
        {QStringLiteral("装配/AsmWizardPage.cpp"), {2, "noteLabel 帮手（一键调优不可用的原因、② PLC 整数倍率的换算提示）、调优汇总（口径与步骤说明已收进 ⓘ；20261106 ZJH 试跑汇总随试跑撤了）"}},
        {QStringLiteral("设备页/CommPage.cpp"), {8, "配置读坏提示、运行中提示、页脚、内置条目状态、插件描述（插件给的）、访问等级警示、实例状态、插件没加载时的原样参数"}},
        {QStringLiteral("设备页/DeviceWindow.cpp"), {7, "预览状态、参数 / 工位 / IO / 运动 / 采集序列五页的页脚、运动设备状态行（页说明已收进 ⓘ）"}},
        {QStringLiteral("设置导航/SetupNavigator.cpp"), {1, "导航 chip 的提示语（还有几条没设，随方案变）"}},
        {QStringLiteral("运行画面/HistoryPanel.cpp"), {1, "NG 墙（QListWidget 的图名折行，不是标签）"}},
        {QStringLiteral("运行画面/LimitEditDialog.cpp"), {2, "写不进时的原因行、改限依据行（按两个数字框实时重算）（口径已收进 ⓘ）"}},
        {QStringLiteral("运行画面/LimitSheetPanel.cpp"), {1, "表头（工位 + 数据来源 + 只读原因）（口径已收进表头右端的 ⓘ）"}},
        {QStringLiteral("运行画面/RecipeDiffPanel.cpp"), {2, "表头（比的两份、差几项）、结果行（口径已收进表头右端的 ⓘ）"}},
        {QStringLiteral("运行画面/RecipeManagerPage.cpp"), {2, "当前在跑哪一份、操作结果行"}},
        {QStringLiteral("运行画面/RecipePushPanel.cpp"), {2, "表头、写入结果"}},
        {QStringLiteral("运行画面/RunWindow.cpp"), {1, "调机态占位提示（按页换）"}},
        {QStringLiteral("运行画面/SetupSideColumn.cpp"), {1, "20261104 ZJH P2b：步骤页开着时整页右栏上块那一句（随步骤页换：判定页说上下限在哪改、输出 / 运行页说没有工具参数；右栏只有两列宽，要折行）"}},
    };
    // 20261028 ZJH 一处 setWordWrap(true)：只认代码里的调用（注释、字符串里的不算；setWordWrap(false) / 传变量的不算）
    static const QRegularExpression s_reWrap(QStringLiteral("\\bsetWordWrap\\s*\\(\\s*true\\s*\\)"));
    // 20261028 ZJH 一段代码里有几处
    auto fnCount = [](const Lexed& lx) {
        int n = 0;   // 20261028 ZJH 个数
        for (auto it = s_reWrap.globalMatch(lx.codeNoStrings); it.hasNext(); it.next()) ++n;   // 20261028 ZJH 逐个数
        return n;   // 20261028 ZJH 交回
    };
    // 20261028 ZJH 判据自检（变异复核：判据被改坏了用例照样绿——拿已知样本钉住它）
    CHECK(fnCount(lex(QStringLiteral("p->setWordWrap(true); q->setWordWrap( true );"))) == 2);                                     // 20261028 ZJH 两处（带空格的也认）
    CHECK(fnCount(lex(QStringLiteral("// p->setWordWrap(true)\nauto s = \"setWordWrap(true)\"; p->setWordWrap(false); p->setWordWrap(b);"))) == 0);   // 20261028 ZJH 注释、字符串、false、变量都不算
    const QString strUiRoot = srcRoot() + QStringLiteral("/09界面");   // 20261028 ZJH 界面层源码目录
    QHash<QString, int> mapCount;   // 20261028 ZJH 每个文件实际几处
    int nFiles = 0;                 // 20261028 ZJH 扫了几个文件（防目录读空了假绿）
    QDirIterator it(strUiRoot, {QStringLiteral("*.cpp"), QStringLiteral("*.h")}, QDir::Files, QDirIterator::Subdirectories);   // 20261028 ZJH 头文件里的内联代码也扫
    while (it.hasNext()) {   // 20261028 ZJH 逐个源文件
        const QString strPath = it.next();   // 20261028 ZJH 绝对路径
        QFile f(strPath);
        if (!f.open(QIODevice::ReadOnly)) continue;   // 20261028 ZJH 读不了：跳过（下面按文件数兜底）
        ++nFiles;
        const int n = fnCount(lex(QString::fromUtf8(f.readAll())));   // 20261028 ZJH 这个文件几处
        if (n > 0) mapCount.insert(QDir(strUiRoot).relativeFilePath(strPath), n);   // 20261028 ZJH 有才记
    }
    REQUIRE(nFiles > 100);   // 20261028 ZJH 读到了整个界面层
    QStringList lstOver;    // 20261028 ZJH 超预算的文件
    QStringList lstUnder;   // 20261028 ZJH 预算没跟着收紧的文件
    for (auto itC = mapCount.cbegin(); itC != mapCount.cend(); ++itC) {   // 20261028 ZJH 实际有的
        const int nMax = mapBudget.contains(itC.key()) ? mapBudget.value(itC.key()).nMax : 0;   // 20261028 ZJH 不在表里 = 0
        if (itC.value() > nMax) lstOver << QStringLiteral("%1：%2 处 > 预算 %3").arg(itC.key()).arg(itC.value()).arg(nMax);
    }
    for (auto itB = mapBudget.cbegin(); itB != mapBudget.cend(); ++itB) {   // 20261028 ZJH 表里有的
        const int n = mapCount.value(itB.key(), 0);   // 20261028 ZJH 实际（文件没了 / 一处不剩 = 0）
        if (n < itB.value().nMax) lstUnder << QStringLiteral("%1：只剩 %2 处 < 预算 %3").arg(itB.key()).arg(n).arg(itB.value().nMax);
    }
    lstOver.sort();
    lstUnder.sort();
    INFO("P3-h 常驻折行超预算（说明收进 ⓘ；真是动态状态行就提预算并写理由）：\n", lstOver.join(QLatin1Char('\n')).toStdString());
    CHECK(lstOver.isEmpty());
    INFO("P3-h 预算没跟着收紧（把表里这几项降下来）：\n", lstUnder.join(QLatin1Char('\n')).toStdString());
    CHECK(lstUnder.isEmpty());
}
