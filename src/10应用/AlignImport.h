#pragma once
// ============================================================================
// 20261006 ZJH BetterVision 对位复刻 P1-5b（计划「P1-5 位置接入」）：BV 配置导入的组合根——一次调用把 BV 的 VSConfig 目录变成
// 可运行的 Quartz 对位：方案的 align / comm 段、每个拍照位置一个位置工位（图像源 → BV 粗定位）、各工位的运行数据、模板资产。
//
// 为什么在组合根（10应用）：导入器（01视觉内核/对位/导入）按分层不许含 06 的头，而 BV 模板 → 节点参数（bv::loadModelDir /
// bv::templatesToNodeParams）在 06检测工具/00公共；重训校验要从注册表造 BV 粗定位节点；停引擎 / 重新加载运行数据要对位接线。
// 三样只有组合根同时看得见（差异登记表 R-022）。
//
// 一次导入（importBvAlign）的步骤——「失败什么都不动」：①–⑤ 全在内存与旁路目录里做，⑥ 起才碰正式的东西，任何一步失败整批退回：
//   ① BvConfigImporter::importDir（只读 BV 目录）；
//   ② 20261006 ZJH P1-7（用户 10-06 裁定按品种切模板，D-102；撤销 P1-5b 的「只装来源品种」D-084）：每个 BV 工位里**每个有模板的品种**、
//      每个位置的目标 / 对象 / 标定模板（M0..M4）逐个 bv::loadModelDir → 造一个 BV 粗定位节点校参数 → 在训练图上重训一遍
//      （同一份内容——Model.xml 与 Model.bmp 都相同——只读、校、训一次）。
//      读不了 / 301 / 掩模模板 / 参数被节点拒绝 = 不可用（警告、不装：该品种这个槽运行时报未训练）；重训失败 = 警告、照装（节点运行时按未训练报 −12）；
//      20261007 ZJH P2-4a：工具类型 102 / 103 / 104 / 105 / 302（卡尺精定位）同 101 一样装进 BV 粗定位节点（参数 toolType + fine，训练图同样拷成资产、重训），
//      301 / 106 / 201 / 202 / 401 / 501 / 502 仍不可用（P3 以后）；品种的对位方式要辅助点而该位置节点的模板出不了时告警（同装配期的按品种口径）；
//      标定类的模板 0 不可用 = 这个品种的标定模板整类不可用（FCLB 只用模板 0，候补帮不上；评审 m4）；
//      20261007 ZJH P2-3 评审 m8：虚拟对象类同此口径（虚拟对象示教只用模板 0）；
//      某个位置有目标 / 对象 / 标定模板、却**全部品种合计**一个都不可用 = 失败（这个位置在 P1 什么都拍不了）；
//      节点参数：品种模板（products）= 每个有可用模板的品种一套；顶层模板（画布上编辑的那一套）取当前品种的（没有就取有模板的下标最小的品种）；
//   ③ 生成位置工位（名「<BV工位>-位置<k+1>」，节点「图像源」+「目标Mark」/「对象Mark」/「标定Mark」（20261006 ZJH P2-3 加「虚拟对象Mark」），
//      extra 带 bvGenerated = 真）：相机按 BV 位置 ↔ 相机号
//      （选项可指定方案里的相机；不指定按 BV 的 DeviceID 序列号生成 / 复用海康相机）、触发一律 Software、等帧 1000 ms（BV 软触发口径）；
//      工位名 / 节点名写回 AlignConfig 的位置映射；软件 Gamma 取 BV 位置的 CamDisp（GammaCorrectionEnable / Gamma）；
//      20261007 ZJH P2-4b：位置的取图变换（CamDisp 的 R / MH / MV / UsePreProcessParam / MorphType / MorphStructType / CustomCore*）写成
//      这个位置工位里每个定位节点的节点级参数（rotation / mirror / preProcess / morphType / morphStruct / customCore*；bayer 一律「不解」）；
//      值不是整数、自定义核真要用到而宽高越界 = 失败；R 越界、预处理类型越界、负结构元按 BV 处置并告警；
//      20261007 ZJH P2-4b 评审 M2（D-183 订正）：共用一台相机的位置按 BV 的实际规则算**有效变换**写进节点（没开搜索切曝光：后面的位置整套用第一个位置的；
//      开了：预处理与 Gamma 都与前面某个自己变换的位置相同就用它的，含旋转镜像），被忽略的值逐条告警；修正开关 bOwnPosTransfer 打开时各用各的（告警须重训重标）；
//   ④ 20261006 ZJH P1-7 撤销（原：模板与来源品种不同的品种登记进品种 extra、引擎拒拍，D-084 / D-098）：全部品种的模板都装进了节点，
//      引擎每拍按当前品种选用；没有模板的品种由定位节点报未训练（BV 同样报模板无效）。资产按内容命名，同内容的模板图只存一份；
//   ⑤ 新方案（align / comm / cameras / stations）在内存副本上组好并自检（结构往返、流程合法、位置引用、位置工位的相机不喂别的工位）；
//      重导入只删带 bvGenerated 的旧位置工位，旧 align 段引用的用户自建工位保留并点名（评审 M2）；
//      Model.bmp 先拷进旁路目录 <recipes>/<资产前缀>/.bvimport-assets-<随机>/；
//   ⑥ 正式位置上已有同名资产就核内容（名字里带内容摘要：一样 = 直接用，不一样 = 失败、不覆盖）→ 清掉上一次崩在半路留下的旁路目录 →
//      停对位引擎（给了对位接线时；拆工位同款收尾，在途指令先回失败，评审 m1）→ 资产从旁路改名进 <recipes>/<资产前缀>/<位置工位>/
//      （资产按内容命名，**从不覆盖**已有文件，评审 m8）→ BvConfigImporter::commit 落盘运行数据（失败：新放的资产与自建的空目录退回、引擎按原样起回来）；
//   ⑦ 成功：删旁路；方案的 align / comm / cameras / stations 整段换上、markDirty；各工位运行数据重新 load。
//      审计由界面模型记（AlignPageModel::runImport，带 nTemplates），这里不记（评审 m7）。
//      **不重装、不存盘**：调用方（P1-6b 的 fnImport）接着存方案、按自己的重装路径装配一次（工位与相机都变了）。
// 线程：全部在控制线程（界面线程）上调；会阻塞到导入完（读盘 + 每个模板训练一次）。
// ============================================================================
#include "AlignHooks.h"   // ui::AlignImportOutcome：导入结果（界面层 POD，组合根填）
#include <QHash>          // 相机映射
#include <QString>        // 路径与名字
#include <QStringList>    // 告警
#include <QVector>        // 20261007 ZJH P2-5b 共用相机位置表
#include <array>          // 20261007 ZJH P2-5b 预处理五项原值

namespace quartz::vision {
class Solution;       // 20261006 ZJH 前置声明：只改它的几段
class ToolRegistry;   // 20261006 ZJH 前置声明：造节点做重训校验、查流程类型
}

namespace quartz::app {

class AlignAssembler;   // 20261006 ZJH 前置声明：停引擎、重新加载运行数据

// 20261006 ZJH 生成的位置工位与节点的名字（数据：进方案文件与结果表键，不随界面语言变）
inline constexpr const char* kAlignImportSourceNode = "图像源";    // 20261006 ZJH 图像源节点（BV 粗定位缺省 imageFrom = 图像源.image）  // i18n: skip
inline constexpr const char* kAlignImportTargetNode = "目标Mark";  // 20261006 ZJH 目标 Mark 节点  // i18n: skip
inline constexpr const char* kAlignImportObjectNode = "对象Mark";  // 20261006 ZJH 对象 Mark 节点  // i18n: skip
inline constexpr const char* kAlignImportCalibNode = "标定Mark";   // 20261006 ZJH 标定 Mark 节点  // i18n: skip
inline constexpr const char* kAlignImportVirtualObjectNode = "虚拟对象Mark";   // 20261006 ZJH P2-3 虚拟对象 Mark 节点（虚拟对象示教拍它）  // i18n: skip
inline constexpr int kAlignImportTriggerTimeoutMs = 1000;          // 20261006 ZJH 位置工位等帧上限（BV 软触发 T = 1000 ms，S-RT-04）
// 20261006 ZJH 评审 M2：生成的位置工位在 StationDef::extra 里带这个键（值 = 真）。重导入只删带它的旧位置工位；
// 旧 align 段引用的、不带它的工位（用户自建、或标记之前的版本导入的）保留并点名（数据：进方案文件，定了不改）
inline constexpr const char* kAlignImportGeneratedKey = "bvGenerated";

// 20261006 ZJH 导入选项
struct AlignImportOptions {
    bool bAllowUnsupported = false;    // 20261006 ZJH 交给 BvConfigImporter：真 = 有「P1 不支持」项照样导入、只标记（迁移预演）
    bool bMergeSameEndpoint = false;   // 20261006 ZJH 交给 BvConfigImporter：同一 PLC 端点合为一条通道（Quartz 形态，PLC 可见差别）
    // 20261006 ZJH 运行数据与资产的根（空 = Paths::recipes()）。节点运行时按 Paths::recipes() 解资产的相对路径，所以生产上只能留空；
    // 用例改 Paths::setRoot 后留空即可
    QString strRecipesDir;
    // 20261006 ZJH BV 相机 → 方案里的相机名：键「<BV工位名>#<相机号>」（如 "WS0#0"）。给了就用它（不建相机条目，模拟相机可以不在 cameras 段里）；
    // 没给的按 BV 工位 CamParam<i>/DeviceID（「型号(序列号)」）生成海康相机条目，序列号与方案里已有的相机相同就复用那一台
    QHash<QString, QString> mapCameras;
    // 20261007 ZJH P2-4b 评审 M2（D-183【兼】，10 章 §4.1 第 4 条）：修正开关「共用相机的位置各用自己的取图变换」。缺省关 = 照 BV：同一台相机的
    // 后一个位置按 BV 采集回调的实际规则沿用前面某个位置的变换（没开搜索切曝光：整套用第一个位置的；开了：预处理与 Gamma 都相同时用那个位置的，
    // 含旋转镜像），被忽略的值逐条告警。打开 = 各位置写自己 CamDisp 的变换——从 BV 导入的模板图与标定是在沿用的那个变换坐标系里做的，须重训重标（告警点名）
    bool bOwnPosTransfer = false;
};

// 20261006 ZJH 相机映射的键（"WS0#0"）
QString alignImportCameraKey(const QString& strWorkstation, int nCamIndex);

// 20261007 ZJH P2-5b（P2-4b 评审修正交来）：共用一台相机的几个位置在 BV 里实际用谁变换好的图（采集回调 ImageProcess，B:35024-35176；
// GetSameTransferPosIndex，B:35642-35660；规则见差异登记表 R-127）。从 importBvAlign 里拆出的纯函数，三个以上位置共用一台相机那一支有用例
struct AlignPosTransferKey {
    int nPos = 0;                                  // 20261007 ZJH 位置号（0 起）
    int nCam = 0;                                  // 20261007 ZJH 相机号
    std::array<int, 5> arrPreRaw{0, 0, 0, 1, 1};   // 20261007 ZJH 预处理五项原值（UsePreProcessParam / MorphType / MorphStructType / CustomCoreWidth / CustomCoreHeight）
    bool bGammaOn = false;                         // 20261007 ZJH GammaCorrectionEnable 非 0
    double dGamma = 1.0;                           // 20261007 ZJH Gamma 原值
};
struct AlignTransferSource {
    int nSource = 0;            // 20261007 ZJH BV 里这个位置实际用哪个位置的变换（自己变换 = 自己）
    bool bByShutter = false;    // 20261007 ZJH 沿用的原因：真 = 开了「搜索切曝光」且预处理与 Gamma 相同；假 = 没开切曝光（自己变换时无意义）
};
// 20261007 ZJH 两个位置在 BV IsCamTransferSame 的口径下相同：预处理五项原值逐项相同，且 Gamma 都关、或都开且 |Δγ| ≤ 0.001（不比旋转 / 镜像）
bool alignCamTransferSame(const AlignPosTransferKey& a, const AlignPosTransferKey& b);
// 20261007 ZJH 每个位置号 → 它的来源。规则：同一台相机的位置按位置号升序；第一个自己变换；没开切曝光的后面位置一律用第一个的；开了的在**本帧已自己变换过的**
// 位置里按位置号升序找第一个相同的，找到用它的、找不到自己变换（并成为后面位置可复用的对象）
QHash<int, AlignTransferSource> alignTransferSources(const QVector<AlignPosTransferKey>& vecPos, bool bSearchShutter);
// 20261006 ZJH 位置工位名（"WS0-位置1"：位置号 k 从 0 起，名字里 +1 与 BV 界面的「位置1」一致）
QString alignImportStationName(const QString& strWorkstation, int nPosition);

// 20261006 ZJH 导入（见文件头的步骤）。成功返回真：方案（*pSolution）已换上新段并置脏、运行数据已落盘；pAlign（可空）的引擎已停、
// 运行数据已重新 load，调用方接着存盘并重装。失败返回假：方案、运行数据目录、资产目录（连目录结构）都与导入前一样
// （引擎若被停过会按原样起回来；上一次崩在半路留下的旁路目录可能已被清掉——那本来就是垃圾），
// pOut->strError 是摘要、pOut->report 列出导入器的全部原因
bool importBvAlign(const QString& strVsConfigDir, const AlignImportOptions& opt, const vision::ToolRegistry& registry,
                   vision::Solution* pSolution, AlignAssembler* pAlign, ui::AlignImportOutcome* pOut);

}  // namespace quartz::app
