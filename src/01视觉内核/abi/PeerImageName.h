#pragma once
// 20261111 ZJH 评审 G1：「同组帧文件名」的判据。多路存图把第二路起的帧写成 …_S<轮次>_C<n>.<扩展名>（n >= 2），
// 与主路文件 …_S<轮次>.<扩展名> 名字相邻。文件夹回放 / 图集 / 编辑器列目录取图都要跳过它们，否则复跑时第一路交替吃到第二路的图、件数翻 N 倍。
// 判据放在 abi（header-only、不进导出表）：图像源算子 DLL 只链 abi、链不到视觉内核，两边共用这一份、不抄两份。
// 内核一侧的入口是 vision::isPersistPeerImageName（PersistPolicy.h），内部就是调它
#include <QRegularExpression>
#include <QString>

namespace quartz::abi {

// 20261111 ZJH 文件名（不含目录）是不是本出口写的同组帧：<OK|NG>_HHmmss_zzz[_P件号]_S轮次_C路号.<图片扩展名>，整串锚定、扩展名不分大小写
inline bool isPeerImageFileName(const QString& strFileName) {
    // 20261111 ZJH 只建不毁：与 expandEnv 同理，后台线程可能在静态析构后还来判名字；用具名定界符避开 MSVC 对 ")" 的 raw string 误判
    static const QRegularExpression& s_re = *new QRegularExpression(
        QStringLiteral(R"re(^(OK|NG)_\d{6}_\d{3}(_P\d+)?_S\d+_C\d+\.(?i:bmp|png|tif|tiff|jpg|jpeg)$)re"));
    return s_re.match(strFileName).hasMatch();   // 20261111 ZJH 整串匹配才算
}

}   // namespace quartz::abi
