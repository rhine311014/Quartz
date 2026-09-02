// 20260902 ZJH 指纹来自编译期宏：测试进程与插件 DLL 由同一工具链编出，这里的值就是主程序要求的值
#include <doctest/doctest.h>
#include "ToolPluginAbi.h"
#include "Foundation.h"

using namespace quartz::abi;

TEST_CASE("Abi: 指纹字段来自编译期宏") {
    const ToolPluginAbi fp = makeFingerprint("test", "0.1");
    CHECK(fp.nStructSize == static_cast<quint32>(sizeof(ToolPluginAbi)));
    CHECK(fp.nAbiVersion == kAbiVersion);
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
}

TEST_CASE("Abi: 指纹比对逐字段报差异") {
    const ToolPluginAbi mine = makeFingerprint("host", "0.1");
    ToolPluginAbi theirs = makeFingerprint("plugin", "9.9");
    CHECK(fingerprintDiff(mine, theirs).isEmpty());          // 名字与版本不参与比对
    theirs.nQtVersion += 1;
    CHECK(fingerprintDiff(mine, theirs).contains(QStringLiteral("nQtVersion")));
    theirs = mine;
    theirs.nAbiVersion = 999;
    CHECK(fingerprintDiff(mine, theirs).contains(QStringLiteral("nAbiVersion 1 != 999")));
    theirs = mine;
    theirs.nStructSize += 4;
    CHECK(fingerprintDiff(mine, theirs).startsWith(QStringLiteral("nStructSize")));
    theirs = mine;
    theirs.nDebugBuild ^= 1u;
    CHECK(fingerprintDiff(mine, theirs).contains(QStringLiteral("nDebugBuild")));
}
