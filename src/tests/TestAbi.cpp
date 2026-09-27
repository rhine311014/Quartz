// 20260902 ZJH 指纹来自编译期宏：测试进程与插件 DLL 由同一工具链编出，这里的值就是主程序要求的值
#include <doctest/doctest.h>
#include "ToolPluginAbi.h"
#include "Foundation.h"

using namespace quartz::abi;

TEST_CASE("Abi: 指纹字段来自编译期宏") {
    const ToolPluginAbi fp = makeFingerprint("test", "0.1");
    CHECK(fp.nStructSize == static_cast<quint32>(sizeof(ToolPluginAbi)));
    CHECK(fp.nAbiVersion == kAbiVersion);
    CHECK(kAbiVersion == 3u);   // 20260903 ZJH 钉住本切片升版：abi v2（S0-b3 Task 1）；20260928 ZJH ⑤a：v3（FieldDesc 追加 nElemType / strAxis）
    CHECK(fp.nMsvcVersion == static_cast<quint32>(_MSC_VER));
    CHECK(fp.nQtVersion == static_cast<quint32>(QT_VERSION));
    CHECK(fp.nHalconMajor == 26u);
    CHECK(fp.nHalconMinor == 5u);
#if defined(_DEBUG)
    CHECK(fp.nDebugBuild == 1u);
#else
    CHECK(fp.nDebugBuild == 0u);
#endif
    CHECK(QString::fromLatin1(fp.szPluginName) == QStringLiteral("test"));
    CHECK(QString::fromLatin1(fp.szPluginVersion) == QStringLiteral("0.1"));
    // 20260902 ZJH 31 个字符以上的名字截断且仍以 '\0' 结尾
    const ToolPluginAbi fpLong = makeFingerprint("0123456789012345678901234567890123456789", "1");
    CHECK(std::strlen(fpLong.szPluginName) == 31);
    CHECK(quartz::foundation::versionString() == QStringLiteral("0.1"));   // abi 导出的 foundation 符号可用
    // 20260903 ZJH 装着的 quartz_abi.dll 必须与本测试同一套编译环境（终审 I5）：这条一红就说明 DLL 是别的构建留下的，
    // 后面所有跨边界的结构布局都不能信了
    CHECK(fingerprintDiff(makeFingerprint("host", "0.1"), abiSelfFingerprint()).isEmpty());
}

TEST_CASE("Abi: 指纹比对逐字段报差异") {
    const ToolPluginAbi mine = makeFingerprint("host", "0.1");
    ToolPluginAbi theirs = makeFingerprint("plugin", "9.9");
    CHECK(fingerprintDiff(mine, theirs).isEmpty());          // 名字与版本不参与比对
    theirs.nQtVersion += 1;
    CHECK(fingerprintDiff(mine, theirs).contains(QStringLiteral("nQtVersion")));
    theirs = mine;
    theirs.nAbiVersion = 999;
    // 20260903 ZJH abi v2：mine.nAbiVersion 现在是 2（kAbiVersion 已升版），不再是 1；20260928 ZJH ⑤a：v3
    CHECK(fingerprintDiff(mine, theirs).contains(QStringLiteral("nAbiVersion 3 != 999")));
    theirs = mine;
    theirs.nStructSize += 4;
    CHECK(fingerprintDiff(mine, theirs).startsWith(QStringLiteral("nStructSize")));
    theirs = mine;
    theirs.nDebugBuild ^= 1u;
    CHECK(fingerprintDiff(mine, theirs).contains(QStringLiteral("nDebugBuild")));
}
