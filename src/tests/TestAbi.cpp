// 20260902 ZJH 指纹来自编译期宏：测试进程与插件 DLL 由同一工具链编出，这里的值就是主程序要求的值
#include <doctest/doctest.h>
#include "ToolPluginAbi.h"
#include "Foundation.h"
#include "FieldDesc.h"     // 20260929 ZJH 规范审查 P0-7：ABI 快照
#include "Frame.h"
#include "ITool.h"
#include "ParamSpec.h"
#include "RunContext.h"
#include "ToolContext.h"
#include <stdexcept>   // 20260929 ZJH 规范审查 P0-8：std::runtime_error
#include <type_traits>

using namespace quartz::abi;

namespace {
// 20260929 ZJH 规范审查 P0-7：ITool 的纯虚函数集合快照。本类把现有纯虚函数一个不落地实现掉——
// ITool 多出一个纯虚函数，本类就成了抽象类，下面的 static_assert 当场编不过。
// 编不过时要做三件事（缺一不可）：给本类补上新函数、kAbiVersion + 1、下面「指纹字段」用例里的版本号一并改掉。
// 只追加一个**带缺省实现**的虚函数它照不出——那种改动同样要升版（见 ITool.h 注释），靠评审把关
class IToolSnapshot final : public ITool {
public:
    QString typeName() const override { return {}; }
    QString displayName() const override { return {}; }
    QString category() const override { return {}; }
    const QVector<ParamSpec>& paramSpecs() const override { static const QVector<ParamSpec> s_vec; return s_vec; }
    QVector<FieldDesc> outputFields() const override { return {}; }
    bool applyParams(const ParamSet&, QString*) override { return true; }
    ToolStatus run(ToolContext&) override { return ToolStatus::Ok; }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
};
static_assert(!std::is_abstract_v<IToolSnapshot>,
              "ITool 的纯虚函数变了：补齐 IToolSnapshot、kAbiVersion + 1、更新 TestAbi 的快照（见 ITool.h 注释）");
}   // namespace

// 20260929 ZJH 规范审查 P0-8：插件注册入口（extern "C"）的异常屏障——接住一切，绝不外抛；正常注册体照常执行
TEST_CASE("Abi 规范审查 P0-8: guardRegistration 接住注册体抛出的一切，正常时照常执行") {
    int nRan = 0;   // 注册体执行了几次
    CHECK_NOTHROW(guardRegistration("test", [&nRan] { ++nRan; }));
    CHECK(nRan == 1);
    CHECK_NOTHROW(guardRegistration("test", [] { throw std::runtime_error("boom"); }));
    CHECK_NOTHROW(guardRegistration("test", [] { throw 42; }));
}

// 20260929 ZJH 规范审查 P0-7：跨 DLL 结构的尺寸快照。插件与宿主各按自己编译时的头文件布局读写这些结构，
// 尺寸一变而没升 kAbiVersion，旧插件就在未定义行为里跑（ToolPluginAbi.h 里 kAbiVersion 的 v3 注释记过一次漏升）。
// 这条红了：确认是有意改动 → 同一个提交里 kAbiVersion + 1、把新尺寸抄进来；不是有意的 → 去查谁动了布局
TEST_CASE("Abi 规范审查 P0-7: 跨 DLL 结构的尺寸快照（变了必须同时升 kAbiVersion）") {
    CHECK(kAbiVersion == 6u);   // 20260930 ZJH v4：Frame 追加设备时间戳与帧组数（合 main 时对上本快照）；20261026 ZJH v5：Frame 追加 vecPeers（P2-c1）；20261111 ZJH v6：RunContext 追加 pCalibs（标定 P4）
#if defined(_DEBUG)
    // 20260929 ZJH 以下尺寸取自 abi v3、MSVC x64 **Debug**（2026-09-29 实测）。只在 Debug 下核：MSVC 标准库容器
    // 在 Debug 下带迭代器调试字段，Release 尺寸不同；项目闸门（run_tests.ps1）跑的就是 Debug
    CHECK(sizeof(ToolPluginAbi) == 76u);
    CHECK(sizeof(FieldDesc) == 112u);
    CHECK(sizeof(ParamSpec) == 376u);
    CHECK(sizeof(ToolContext) == 80u);
    CHECK(sizeof(RunContext) == 104u);   // 20261111 ZJH v6：96 → 104（pCalibs，末尾追加）
    CHECK(sizeof(Frame) == 136u);   // 20260930 ZJH v4：88 → 104（nDeviceTsUs + nGroupFrames，末尾追加）；20261026 ZJH v5：104 → 136（vecPeers，末尾追加）
#else
    MESSAGE("Release 构建不核尺寸快照（标准库容器 Debug / Release 尺寸不同），以 Debug 闸门为准");
#endif
}

TEST_CASE("Abi: 指纹字段来自编译期宏") {
    const ToolPluginAbi fp = makeFingerprint("test", "0.1");
    CHECK(fp.nStructSize == static_cast<quint32>(sizeof(ToolPluginAbi)));
    CHECK(fp.nAbiVersion == kAbiVersion);
    CHECK(kAbiVersion == 6u);   // 20261111 ZJH v6（RunContext 追加 pCalibs，标定 P4）；20260903 ZJH 钉住本切片升版：abi v2（S0-b3 Task 1）；20260928 ZJH ⑤a：v3（FieldDesc 追加 nElemType / strAxis）；20260930 ZJH v4（Frame 追加两个字段）；20261026 ZJH v5（Frame 追加 vecPeers）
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
    CHECK(quartz::foundation::versionString() == QStringLiteral("1.0"));   // abi 导出的 foundation 符号可用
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
    // 20260930 ZJH v4：按 kAbiVersion 拼期望句，升版不必再改这里
    CHECK(fingerprintDiff(mine, theirs).contains(QStringLiteral("nAbiVersion %1 != 999").arg(kAbiVersion)));
    theirs = mine;
    theirs.nStructSize += 4;
    CHECK(fingerprintDiff(mine, theirs).startsWith(QStringLiteral("nStructSize")));
    theirs = mine;
    theirs.nDebugBuild ^= 1u;
    CHECK(fingerprintDiff(mine, theirs).contains(QStringLiteral("nDebugBuild")));
}
