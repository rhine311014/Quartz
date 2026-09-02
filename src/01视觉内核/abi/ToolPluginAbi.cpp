#include "ToolPluginAbi.h"

namespace quartz::abi {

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
