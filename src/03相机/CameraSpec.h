#pragma once
// 20260904 ZJH 相机段解析（S2 设计 §9、S2-a Task 3）：把方案 cameras 段里松散的 QJsonObject（相机名 → 对象）解析成
// 强类型 CameraSpec，供装配层（Task 6）按 brand 分发——缺省或 "Sim" 走既有 SimCamera，其它品牌走插件相机。
// S1 的模拟相机键（folder/fps/loop/startIndex/width/height/poolBlocks）读取语义与 SolutionAssembler::build() 现有
// 实现逐键对齐（键名、缺省值一致，见该函数 §5.1 附近注释），本类只管解析，不做池块数那类要看方案全局才能算的
// 推导（那仍在装配层，见 SolutionAssembler.cpp 里 nPoolBlocks 的公式注释）
#include <QJsonObject>
#include <QMap>
#include <QPair>     // 20260929 ZJH M9 C4：orderedFeatures
#include <QString>
#include <QVector>   // 20260929 ZJH M9 C4：orderedFeatures

namespace quartz::vision {

// 20260904 ZJH 单台相机的解析结果（S2 设计 §1 D-S2-4）：真相机字段（brand/serial/triggerLine/poolBlocks/
// expectedFps/features）与模拟相机字段（folder/loop/startIndex/width/height/fps）共用一个结构体，isSim() 判断
// 走哪条路，装配层按它分发。mapFeatures 打开相机后按序下发给插件，值一律转成字符串——插件 C-ABI（CameraAbi.h）
// 的 setFeature 只认字符串，不认 QVariant 那一套跨 DLL 边界的类型系统
struct CameraSpec {
    QString strName;                                            // 相机名（方案 cameras 段里这台相机的键）
    QString strBrand;                                           // 空或 "Sim" 表示内建模拟相机，其它是插件品牌名（如 "Hik"）
    QString strSerial;                                          // 真相机 open() 用的序列号，模拟相机不用
    QString strTriggerLine = QStringLiteral("Line0");           // 硬触发用哪条线，只对 Hardware 触发工位有意义
    int     nPoolBlocks    = 8;                                 // S2 设计 D-S2-4 的缺省档；方案显式给了以方案为准
    double  dExpectedFps   = 0.0;                                // 0 = 未配，S2-b 的掉线判据按 features.AcquisitionFrameRate 再兜底
    QMap<QString, QString> mapFeatures;                          // 打开后按序下发；QMap 天然按键排序，下发顺序可复现、可回归
    // 20261014 ZJH Q10c-T1 备选参数集（MERLIC 的 AlternativeParameterSet）：集名 → {参数 → 值}，值的转换口径同 mapFeatures。
    // 打开相机时不下发；采集序列的通道引用它时在通道开头写入、执行完回滚（裁定 Q10c-R2，不做「激活」常驻）
    QMap<QString, QMap<QString, QString>> mapParamSets;
    // 20260904 ZJH 以下六个字段仅模拟相机用，名字/默认值与 SimCameraConfig（SimCamera.h）逐一对齐，S1 行为不能变
    QString strFolder;                                          // 回放目录，空则退回合成图（缺省行为，S1 §4.1）
    bool    bLoop = true;                                       // 放完是否从头循环；false 则放完只停产帧、folderDone() 转真
    int     nStartIndex = 0;                                    // 回放起始文件下标
    int     nWidth = 640, nHeight = 480;                        // 合成图幅；回放模式下会被第一张图的实际尺寸覆盖
    double  dFps = 30.0;                                        // 产帧帧率（20260929 ZJH M9 C5：通用 GenICam 相机走文件接口时也用它定连续取图的节拍）
    // 20260929 ZJH M9 C5：以下三个字段仅通用 GenICam 相机（品牌 GenICam）用，走 HALCON 采集接口（设计 §1「C5 细化」）
    QString strInterface  = QStringLiteral("GenICamTL");        // 采集接口名；用例用 File（文件接口）
    QString strDevice;                                          // 设备名（info_framegrabber 'device' 列出的那种）；空 = 用 serial
    QString strCameraType = QStringLiteral("default");          // 文件接口 = 图 / 目录 / 序列文件路径；其余接口一般用缺省

    bool isSim() const;   // 20260904 ZJH strBrand 空或等于 "Sim"（忽略大小写）即模拟相机
    bool isGenICam() const;   // 20260929 ZJH M9 C5：strBrand 等于 "GenICam"（忽略大小写）即通用 GenICam 相机（内置，走 HALCON 采集接口）
    // 20260929 ZJH M9 C4（裁定 M9-g）：打开相机时参数的下发顺序——PixelFormat →（方案里有 ROI 键时）OffsetX / OffsetY 先归 0 →
    // Width → Height → OffsetX → OffsetY → 其余按字母序。GenICam 的 ROI 约束（Width + OffsetX ≤ WidthMax）要求先缩后移：
    // 按 QMap 的字母序会先写 OffsetX 再写 Width，「小宽度 + 大偏移」这种合法配置在先写偏移那一步就被拒
    QVector<QPair<QString, QString>> orderedFeatures() const;
    // 20260904 ZJH 解析方案 cameras 段里 strName 对应的一个相机对象；成功返回 true 并把结果整体写进 *pOut，
    // 失败返回 false，*pErr 里点名是哪个键出的问题；失败时 *pOut 的内容不作保证，调用方不该用、不必回滚
    static bool fromJson(const QString& strName, const QJsonObject& o, CameraSpec* pOut, QString* pErr);
};

// 20260929 ZJH M9 C4b：参数分类的唯一出处（原在 SolutionAssembler，界面层的设备窗口也要用、又不能依赖装配层，挪到这里）。
// 结构参数 = 改负载大小或成像区域的（像素格式、ROI、合并 / 抽样）：池只建一次，改了要存方案后重建相机对象；
// 触发参数 = TriggerMode / TriggerSource / TriggerActivation / TriggerDelay：归工位触发配置，装配层起流时统一下发
bool isStructuralFeature(const QString& strKey);
bool isTriggerFeature(const QString& strKey);

}
