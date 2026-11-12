#pragma once
// 20260927 ZJH ① 结果落库与按条件存图（设计 docs/superpowers/specs/2026-09-27-quartz-result-storage-design.md §3–§4）：落盘出口的纯函数——
// 存不存这张图、存成什么、放在哪、叫什么名字、清盘时认不认这个文件。
// 纯函数、无 HALCON、无线程、不碰磁盘：工位线程上每条记录调一次，必须便宜；用例直接断言。
//
// 目录与命名是**固定的**，不做模板——清盘线程只删「日期目录 / 工位 / OK|NG / 符合本文件正则」的文件，
// 固定命名是「绝不误删」的前提（模板一放开，清盘就无从判断一个文件是不是自己写的）。
//   <数据根>/images/<yyyy-MM-dd>/<工位>/<OK|NG>/<HHmmss>_<zzz>_P<件号>_S<序号>.<扩展名>
// 打开 <日期>/<工位> 这一级即可当图集用（ImageSet 扫本层 + 一层子目录，按 OK / NG 目录名认判定）
// 20260927 ZJH 评审 v2（R1 / R4）：订正为
//   <数据根>/<images | images_replay>/<yyyy-MM-dd>/<工位>/<OK|NG>/<OK|NG>_<HHmmss>_<zzz>[_P<件号>]_S<序号>.<扩展名>
// 模拟 / 回放来源的图进 images_replay（与生产图分开、容量删时最先删）；文件名带判定前缀（拷出去也知道判定，ImageSet 认 OK_ / NG_ 前缀）；
// 件号未知（0）时省掉 _P 段（界面「件号 —」的约定，满屏 P0 没有意义）
#include "StorageConfig.h"
#include <QString>
#include <QtGlobal>

namespace quartz::vision {

// 20260927 ZJH 一条记录的存图决定
struct ImageDecision {
    bool    bSave = false;      // 20261031 ZJH 这条记录要不要存图
    QString strFormat;          // ImageWriter 的格式名
    int     nJpegQuality = 0;   // 20261031 ZJH JPEG 压缩质量，只在格式是 jpeg 时有意义
};

// 20260927 ZJH 存不存。bHasFrame=false（软触发超时）一律不存；NG = !bOk（含中止）。
// 20260927 ZJH 评审 v2（R2）：订正——**中止不存图**（bAborted：停线 / 换型打断的那一轮），只写库行。全界面都不把中止当 NG
// （NG 墙、历史「已停止」、报警都跳过它），存进 NG 目录只会让每次停线多一张假 NG、两边的数对不上
// pSampleCounter：该工位的抽样计数器（调用方按工位各持一个；只有「受抽样约束」的记录才让它前进——
// 抽样且 NG 全存时，NG 不占抽样名额）。抽样取第 1、N+1、2N+1… 件：开机第一件必存，现场一开机就看得到图
ImageDecision decideImage(const ImagePolicy& policy, bool bOk, bool bHasFrame, bool bAborted, quint64* pSampleCounter);

// 20260927 ZJH 评审 v2（R1）：图的两棵子树。生产来源进 images，模拟 / 回放 / 文件来源进 images_replay
inline const char* kImageTreeProd   = "images";
inline const char* kImageTreeReplay = "images_replay";  // 20261031 ZJH 模拟 / 回放 / 文件来源的图放这棵子树

// 20260927 ZJH 工位名做目录名：Windows 不许的字符 \/:*?"<>| 与控制字符换成 _；去掉尾部的点与空格（Windows 会悄悄吃掉，
// 库里的路径就与盘上对不上）；保留设备名（CON / NUL / COM1…）前面加 _；空串给 _
QString stationDirName(const QString& strStation);

// 20260927 ZJH 本地日期串 yyyy-MM-dd（图目录与库里 day 列同一口径）
QString dayString(qint64 nMsEpoch);

// 20260927 ZJH 相对数据根的图路径（正斜杠，**带扩展名**），例如 images/2026-09-27/工位1/NG/NG_142305_017_P42_S1234.bmp；
// strTree 是 kImageTreeProd 或 kImageTreeReplay
// 20261111 ZJH 多路存图：nRoute 是这一路在工位里的固定位置（0 = 第一路 / 主路，文件名与老版逐字相同；>= 1 的在扩展名前加 _C<nRoute+1>，
// 即第一条同组帧是 _C2）。**不**把相机名 / 路标签写进文件名（路标签含 /）：同一件各路的文件名前缀相同、按名排序时相邻，清盘一视同仁
QString imageRelPath(const QString& strTree, qint64 nMsEpoch, const QString& strStation, bool bOk, quint64 nPartNo, quint64 nRunSeq,
                     const QString& strExt, int nRoute = 0);
// 20261111 ZJH 由某一路的相对路径推同一件第 nRoute 路的相对路径（已带 _C<n> 的先去掉再按 nRoute 重加，0 不加；目录与扩展名原样）。
// 界面 / 追溯按它找同组帧的文件；认不出路径形状（空串、别人的文件）交回空串。
// 20261111 ZJH 评审：只按命名约定拼路径，扩展名沿用主路；16 位图改存 png 时同组帧的实际扩展名可能与主路不同，调用方需核对文件存在
// 20261112 ZJH 评审 B9：混合工位（相机来源 + 读盘图像源）的读盘路存在 images_replay 目录、按自己的路标签落盘，不是相机主路的「_C<n>」同组帧——不适用本函数
QString peerImageRelPath(const QString& strMainRel, int nRoute);

// 20260927 ZJH 清盘认不认：文件名是不是本出口写的（<OK|NG>_HHmmss_zzz[_P<n>]_S<n>[_C<n>].<bmp|png|tif|tiff|jpg|jpeg>，扩展名不分大小写）
bool isPersistImageName(const QString& strFileName);
// 20261111 ZJH 评审 G1：是不是**同组帧**文件（带 _C<n> 后缀的那种，第二路起）。文件夹回放 / 图集 / 编辑器列目录取图都跳过它们：
// 否则 …_S12.bmp 与 …_S12_C2.bmp 相邻，复跑时第一路会交替吃到第二路的图、件数翻 N 倍。
// 判据放在 abi/PeerImageName.h（算子 DLL 只链 abi，链不到内核）；这里是内核一侧的同名入口
bool isPersistPeerImageName(const QString& strFileName);
// 20260927 ZJH 目录名是不是一个真实的日期（yyyy-MM-dd 且是有效日历日）
bool isDayDirName(const QString& strName);

}
