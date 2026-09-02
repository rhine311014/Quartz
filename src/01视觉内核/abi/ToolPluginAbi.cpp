#include "ToolPluginAbi.h"
#include "Foundation.h"   // 20260903 ZJH versionString()：自指纹的版本串与主程序、插件用的是同一个来源

namespace quartz::abi {

// 20260903 ZJH 必须编在本 .cpp 里（终审 I5）：makeFingerprint 是 inline，在谁的编译单元里展开就取谁的宏值；
// 只有在 quartz_abi.dll 自己的编译单元展开，拿到的才是这个 DLL 文件的 MSVC/Qt/HALCON/Debug 组合
ToolPluginAbi abiSelfFingerprint() {
    return makeFingerprint("quartz_abi", foundation::versionString());
}

QString fingerprintDiff(const ToolPluginAbi& mine, const ToolPluginAbi& theirs) {
    // 20260902 ZJH 先比结构大小：对方结构更大说明它是新版本，字段含义都对不上，其它字段不必再看
    if (mine.nStructSize != theirs.nStructSize)
        return QStringLiteral("nStructSize %1 != %2").arg(mine.nStructSize).arg(theirs.nStructSize);
    const auto diff = [](const char* szField, quint32 a, quint32 b) {
        return QStringLiteral("%1 %2 != %3").arg(QLatin1String(szField)).arg(a).arg(b);
    };
    if (mine.nAbiVersion  != theirs.nAbiVersion)  return diff("nAbiVersion",  mine.nAbiVersion,  theirs.nAbiVersion);
    if (mine.nMsvcVersion != theirs.nMsvcVersion) return diff("nMsvcVersion", mine.nMsvcVersion, theirs.nMsvcVersion);
    if (mine.nQtVersion   != theirs.nQtVersion)   return diff("nQtVersion",   mine.nQtVersion,   theirs.nQtVersion);
    if (mine.nHalconMajor != theirs.nHalconMajor) return diff("nHalconMajor", mine.nHalconMajor, theirs.nHalconMajor);
    if (mine.nHalconMinor != theirs.nHalconMinor) return diff("nHalconMinor", mine.nHalconMinor, theirs.nHalconMinor);
    if (mine.nDebugBuild  != theirs.nDebugBuild)  return diff("nDebugBuild",  mine.nDebugBuild,  theirs.nDebugBuild);
    return QString();
}

}
