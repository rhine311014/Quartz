#include "ToolPluginAbi.h"
#include "Foundation.h"   // 20260903 ZJH versionString()：自指纹的版本串与主程序、插件用的是同一个来源

namespace quartz::abi {

// 20260903 ZJH 必须编在本 .cpp 里（终审 I5）：makeFingerprint 是 inline，在谁的编译单元里展开就取谁的宏值；
// 只有在 quartz_abi.dll 自己的编译单元展开，拿到的才是这个 DLL 文件的 MSVC/Qt/HALCON/Debug 组合
ToolPluginAbi abiSelfFingerprint() {
    return makeFingerprint("quartz_abi", foundation::versionString());  // 20261031 ZJH 模块名固定为 quartz_abi，版本串与主程序同源
}

// 20261031 ZJH 逐项比两份指纹，返回第一处不同的说明，全同返回空串
QString fingerprintDiff(const ToolPluginAbi& mine, const ToolPluginAbi& theirs) {
    // 20260902 ZJH 先比结构大小：对方结构更大说明它是新版本，字段含义都对不上，其它字段不必再看
    if (mine.nStructSize != theirs.nStructSize)
        return QStringLiteral("nStructSize %1 != %2").arg(mine.nStructSize).arg(theirs.nStructSize);
    const auto diff = [](const char* szField, quint32 a, quint32 b) {  // 20261031 ZJH 拼出「字段 我方值 != 对方值」的说明
        return QStringLiteral("%1 %2 != %3").arg(QLatin1String(szField)).arg(a).arg(b);  // 20261031 ZJH 字段名加两边的数值
    };
    if (mine.nAbiVersion  != theirs.nAbiVersion)  return diff("nAbiVersion",  mine.nAbiVersion,  theirs.nAbiVersion);  // 20261031 ZJH ABI 版本不同：结构或接口契约不一致
    if (mine.nMsvcVersion != theirs.nMsvcVersion) return diff("nMsvcVersion", mine.nMsvcVersion, theirs.nMsvcVersion);  // 20261031 ZJH 编译器版本不同：C++ 运行库与对象布局可能不兼容
    if (mine.nQtVersion   != theirs.nQtVersion)   return diff("nQtVersion",   mine.nQtVersion,   theirs.nQtVersion);    // 20261031 ZJH Qt 版本不同
    if (mine.nHalconMajor != theirs.nHalconMajor) return diff("nHalconMajor", mine.nHalconMajor, theirs.nHalconMajor);  // 20261031 ZJH HALCON 主版本不同
    if (mine.nHalconMinor != theirs.nHalconMinor) return diff("nHalconMinor", mine.nHalconMinor, theirs.nHalconMinor);  // 20261031 ZJH HALCON 次版本不同
    if (mine.nDebugBuild  != theirs.nDebugBuild)  return diff("nDebugBuild",  mine.nDebugBuild,  theirs.nDebugBuild);   // 20261031 ZJH 一边是调试版一边是发行版：运行库不能混用
    return QString();  // 20261031 ZJH 各项都相同，返回空串表示兼容
}

}
