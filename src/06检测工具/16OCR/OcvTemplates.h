#pragma once
// 20260930 ZJH P8b（设计 docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md 裁定 P8-d / P8-d′ / P8-e）：OCV 字模——OCR 分割出的字逐个与示教字模比。
// 每字一张字模（外接框外扩 2 px 截下来，图的域 = 示教那一帧的字区域，落盘也带着——字的重心从文件里就读得回来）；
// 比的时候按字的重心对位（外接框边上的抖动、连着字的小点都几乎挪不动重心），截字模大小的窗口，
// 用 direct 变差模型出差异区域：容差图 = 字模的 sobel_amp 幅值（边上宽、平处严）。
// 一个 OcrTool 实例一份，只在该实例的工位线程上用；落盘文件跨实例共享，读写按文件路径互斥
#include <HalconCpp.h>
#include <QString>
#include <vector>

namespace quartz::tools {

class OcvTemplates {
public:
    // 20260930 ZJH 示教：chars 是已按阅读顺序排好的字区域（原图坐标），每个截一张字模；strFile 非空就落盘（相对路径按配方目录解，扩展名补成 .hobj）。
    // 返回 false 时 *pErr 说明（一个字也没有、写不了文件），且内存里原有的字模不动；HALCON 抛的异常由调用方的 catch 兜
    bool teach(const HalconCpp::HImage& img, const HalconCpp::HRegion& chars, const QString& strFile, QString* pErr);
    // 20260930 ZJH 装载：strFile 空 = 只认内存里示教的；非空 = 读文件（路径、修改时间、大小都没变就不重读）。没有可用的字模返回 false（*pErr 说明）
    bool ensureLoaded(const QString& strFile, QString* pErr);
    // 20260930 ZJH 这一帧与字模同位深吗（变差模型按字模的位深建，换了位深硬比 HALCON 只会报类型错）；不同返回 false（*pErr 说明要重教）
    bool sameDepth(const HalconCpp::HImage& img, QString* pErr) const;
    // 20260930 ZJH 比对：第 i 个字比第 i 张字模，只比前 min(字数, 字模数) 个（调用方先确认字数相符、位深相同）；阈值变了（或字模刚换）先重备模型。
    // 出每字差异面积（像素）与差异区域（原图坐标，所有字并在一起）
    void compare(const HalconCpp::HImage& img, const HalconCpp::HRegion& chars, double dAbsThreshold, double dVarThreshold,
                 std::vector<double>* pDiffs, HalconCpp::HRegion* pDiffRegion);
    int  count() const { return static_cast<int>(m_vecTpl.size()); }   // 字模张数
    // 20260930 ZJH 字模文件的实际路径：配方目录解相对路径、补 .hobj（HALCON 写对象时会自己补扩展名，不先补齐就会写一个名、找另一个名）
    static QString filePath(const QString& strFile);

private:
    // 20260930 ZJH 换一套字模（示教或装载）：图取整幅域备模型，重心取自图的域（= 字区域）；模型作废，下次比对时按当前阈值重备
    void adopt(const std::vector<HalconCpp::HImage>& vecWithDomain, const QString& strKey);
    std::vector<HalconCpp::HImage> m_vecTpl;                   // 字模图（整幅域，与示教帧同位深）
    std::vector<double> m_vecCenterRow, m_vecCenterCol;        // 每张字模里字的重心（字模坐标）：对位用
    std::vector<HalconCpp::HVariationModel> m_vecModel;        // 每张字模的 direct 变差模型（懒建）
    double  m_dPreparedAbs = -1.0, m_dPreparedVar = -1.0;      // 模型是按哪组阈值备的（-1 = 还没备）
    QString m_strLoadedKey;                                    // 内存里的字模来自哪个文件：绝对路径 + 修改时间 + 大小；空 = 只在内存里
};

}   // namespace quartz::tools
