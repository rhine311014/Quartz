#pragma once
// ============================================================================
// 20261101 ZJH P1-1（用户 11-01 现场走查「别人家点进去就有图，不用每次跑一帧」）：工位的「调机当前图」——一处规则，模板制作页、标定向导都问它。
// 规则：
//   1. 编辑器预览条那一帧（只在编辑器当前工位 == 这个工位时算数）与运行画面格子里的帧，取 nTsUs 较新的那张；只有一张就用那张；
//   2. 两张都没有、且图像源是单张图片 / 图片文件夹：直接读图像源节点 imageFile 指的图（文件夹：imageFile 是存在的文件就用它，
//      是目录就取目录里按图像源工具同样规则排序的第一张；${VAR} 照图像源工具展开；多通道且 toGray 真时转灰度）——不开线、不发通信、不动相机；
//   3. 相机来源且两张都没有：给空。
// 纯函数（只读方案与盘上的图），用例直接调（TestTemplatePageController.cpp）
// ============================================================================
#include "Frame.h"     // abi::FramePtr
#include "Station.h"   // vision::StationDef

#include <QString>
#include <QStringList>

namespace quartz::ui {

// 20261101 ZJH 调机当前图从哪来
enum class SetupImageOrigin {
    None,        // 20261101 ZJH 没有图
    Editor,      // 20261101 ZJH 编辑器预览条那一帧
    RunGrid,     // 20261101 ZJH 运行画面格子里的帧
    SourceFile,  // 20261101 ZJH 图像源自己指的那张图（文件 / 文件夹来源）
    Pinned       // 20261102 ZJH 钉图 P1：编辑器给这个工位钉住的调机图（只往后加，既有取值不动）
};

// 20261101 ZJH 一次取图的结果
struct SetupImage {
    abi::FramePtr    pFrame;                              // 20261101 ZJH 图（没有 = 空）；读图像源的图时是现做的一帧（只有像素，元数据全缺省）
    SetupImageOrigin eOrigin = SetupImageOrigin::None;   // 20261101 ZJH 从哪来
    QString          strFile;                             // 20261101 ZJH SourceFile 时图的绝对路径（翻图、来源说明用）；帧来的为空
    bool             bConverted = false;                  // 20261101 ZJH SourceFile 时读进来后转过灰度（像素与盘上文件不再一致：训练别拿文件当训练图拷）
    QString          strProblem;                          // 20261101 ZJH 图像源的图读不出的原因（路径空 / 不存在 / 文件夹没图 / 读坏）；空 = 没问题或不是文件来源
    QString          strLabel;                            // 20261102 ZJH 钉图 P1：给人看的说法（Pinned 时 = 编辑器调机图芯片上那句）；空 = 页面按来源自己说
    // 20261103 ZJH U4 评审 2：Pinned 时这张是不是定下来的（配方里记下的调机图、图像源自己的那张图 = 真；没记下、自动取的最近一张相机帧 = 假，
    // 可能是一件 NG）——模板页只在定下来的那张上「改了就重训」，自动取的那张只进草稿
    bool             bStable = false;
};

// 20261101 ZJH 规则本体（见头注）。strEditorStation = 编辑器此刻的工位，pEditorFrame = 编辑器预览条那一帧，pRunFrame = 运行画面这个工位格子的帧
// 20261102 ZJH 钉图 P1：bKeepColor 真 = 读图像源自己的图时不转灰度（编辑器钉调机图要原图，「转灰度」留给流程里做）；缺省照图像源的「转灰度」
SetupImage setupImageOf(const vision::StationDef& def, const QString& strEditorStation, const abi::FramePtr& pEditorFrame, const abi::FramePtr& pRunFrame,
                        bool bKeepColor = false);

// 20261101 ZJH 一个目录里的图，排序与认的扩展名同图像源工具的文件夹回放（QDir::Name 自然序、扩展名按小写认 png/bmp/jpg/jpeg/tif/tiff）；目录不在给空
QStringList sourceFolderImages(const QString& strDir);

// 20261101 ZJH 工位第一个图像源节点的「转灰度」（缺键按缺省真；没有图像源也按真）
bool sourceToGray(const vision::StationDef& def);

// 20261101 ZJH 图像源的文件夹 / 图片所在目录（展开 ${VAR}；相机来源或路径空给空）——模板页「从文件打开…」的起始目录
QString sourceImageDir(const vision::StationDef& def);

// 20261101 ZJH 读一张盘上的图做成一帧：bToGray 且多通道时转灰度（*pbConverted 回写转没转）；读不出交回空并在 *pErr 说原因
abi::FramePtr frameFromImageFile(const QString& strFile, bool bToGray, bool* pbConverted, QString* pErr);

// 20261102 ZJH 钉图 P1：同一目录里按 sourceFolderImages 的排序从 strFile 往前（nDelta < 0）/ 往后（nDelta > 0）挪，到头循环；
// strFile 不在表里（扩展名不认 / 被删了）时往后翻从第一张、往前翻从最后一张。目录里一张图都没有、或 nDelta 为 0：交回空
// （模板页与编辑器的「上一张 / 下一张」共用这一处）
QString steppedImageFile(const QString& strFile, int nDelta);

}   // namespace quartz::ui
