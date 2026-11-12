#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T8：模板制作页的控制器（设计 §7）。不是部件：页面三栏只摆与转发，全部决策在这里，用例离屏全驱动。
//
// 一条条目的生命周期：
//   选中 → 读线上建模键 / 查找期键 / 版本清单 → 按图像来源（训练图 / 当前帧 / 最近一张 NG 图）取图 → 用线上版本在这张图上评估一遍（作业线程）；
//   改模型框 / 掩模 / 原点 → 进草稿（「已改未训练」）；
//   训练 → 造候选（新文件）→ 回测作业（训练图 + 最近 ≤20 张生产图，线上 vs 候选）→ 判据 →
//     通过：（第一次时先把原有那份登记成 v1）→ 一批写参数（审计一条）→ 追加版本 → 清草稿；
//     不过 / 停止：删候选文件 → 记最近一次回测 → 审计「重训未生效」→ 草稿留着；
//   撤回到 vK：核文件在且指纹对 → 作业线程上按 vK 跑一遍它的训练图（模型不在就在离线实例里先建好）→ 一批写回 → 审计，不新增版本。
// 外部服务一律注入（TemplatePageHooks）；评估器由工厂给（产线 = LocalTemplateEvaluator，用例 = 假的）。
// 20261015 ZJH Q12c-T5（裁定 Q12c-R4）：训练分三段——界面线程校验、拍快照、立刻置「训练中」（busy 为真）→ 本控制器自己的 IO 线程
// 写候选（编 PNG，20 MP 约 0.4–0.6 s）并预算新旧文件指纹 → 回界面线程开始（或排着）回测。写候选的期间点停止 / 换方案 / 析构：
// 这次训练作废，候选文件由「后到的一方」删（写完的一方看见已作废就自己删、作废的一方看见已写完就删），一个不留、不删两遍。
// 「存进训练文件夹」同样在 IO 线程写 PNG（先写进训练文件夹下的 .saving 子目录、写完改名进去，「文件夹训练」读不到写了一半的图），
// 写成就在 IO 线程上记审计（记在点按钮的人头上），提示回界面线程；存图没落盘时计数器按钮拒（「文件夹训练」要先看得到刚存的那张）。
// IO 线程不与回测作业共用（几十秒的回测不挡写盘）。
// ============================================================================
#include "BackgroundIo.h"       // 20261015 ZJH Q12c-T5 写候选 / 存图的 IO 线程
#include "BacktestJudge.h"      // BacktestResult / EvalOutcome
#include "Frame.h"              // abi::FramePtr
#include "SetupImage.h"         // 20261101 ZJH P1-1：工位「调机当前图」（编辑器预览帧 / 运行格子帧 / 图像源自己的图）
#include "TemplateCandidate.h"  // TemplateDraft / CandidateBuild / CandidateImage
#include "TemplateEntries.h"    // TemplateEntry / TemplateEntryList
#include "TemplateParamRows.h"  // 20261026 ZJH P2-t1：右栏建模参数行表
#include "TemplateEffect.h"     // 20261026 ZJH P2-t2：图下沿效果条
#include "TemplateAuto.h"       // 20261026 ZJH P2-t3：查找期自动按实拍定、告警
#include "TemplateVersions.h"   // vision::TemplateVersion
#include "TrialComm.h"          // 20261111 ZJH S2：穴位会话试跑的通信安排（TrialDryRunFn）

#include <HalconCpp.h>
#include <QElapsedTimer>   // 20261112 ZJH 遗留修 3：坏清单自救的待确认计时
#include <QHash>
#include <QSet>
#include <QJsonObject>
#include <QTimer>   // 20261026 ZJH P2-t4：改了马上重训的防抖
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <functional>
#include <memory>

namespace quartz::vision {
class Solution;  // 20261031 ZJH 前置声明：方案（控制器读写它的节点参数）
class ToolRegistry;  // 20261031 ZJH 前置声明：工具注册表（查参数规格）
class Flow;          // 20261111 ZJH S2 修：钩子 fnPinFrames 的参数（工位的流程）
}

namespace quartz::ui {

class UndoSession;   // 20261025 ZJH P2-b4b：方案会话的撤销栈
class ITemplateEvaluator;  // 20261031 ZJH 前置声明：评估器接口（作业线程上跑）
class TemplateBacktestJob;  // 20261031 ZJH 前置声明：回测作业
class CavitySession;         // 20261111 ZJH S2：模板页的穴位会话（模板制作/CavitySession.h；示教 / 补新穴 / 归位 / 核对 / 增删改写回）
struct BundleContent;         // 20261111 ZJH S3 修：模板包读进内存的内容（节点设置/TemplateBundle.h）
class TemplateExtras;        // 20261111 ZJH S3：模板页的「更多」会话（模板制作/TemplateExtras.h；模板包 / 标准形状 / 体检 / 自动建议 / 金字塔层）
struct BacktestInputs;      // 20261031 ZJH 前置声明：一次回测回来的输入与结果
struct BacktestRequest;     // 20261031 ZJH 前置声明：一次回测请求
struct EvalTarget;          // 20261031 ZJH 前置声明：一次评估目标

// 20261011 ZJH 图像来源
// 20261101 ZJH P1-2：加「本地文件」（「从文件打开…」选的、或「上一张 / 下一张」翻到的那张）；值 = 页面图像来源下拉的下标，只往后加
// 20261111 ZJH S3：加「标准形状图」（标准形状建模合成的那张，只存在内存里、不落盘，训练时才连同参考图一起写）；仍只往后加
enum class TplImageSource { Train, Current, LatestNg, LocalFile, Generated };
// 20261011 ZJH 图上工具 TplTool 在 TrainKinds.h（Q2c-T10 挪过去：训练统一入口的路由判定也要用）

// 20261011 ZJH 组合根注入的服务（任一为空：对应功能如实说做不了，不崩）
// 20261011 ZJH Q2c 评审 F13：最近的生产图连同来历——回测说明里要说清「样本没取到为什么」「有几张不是产线拍的」
struct RecentSamples {
    QStringList lstPaths;     // 绝对路径，新到旧
    int         nReplay = 0;  // 其中回放 / 仿真图（不是相机拍的）张数
    QString     strProblem;   // 取不到的原因（记录库没开 / 打不开）；空 = 没问题
};

// 20261031 ZJH 组合根注入给模板页控制器的外部服务
struct TemplatePageHooks {
    std::function<RecentSamples(const QString& strStation, int nMax, bool bNgOnly)> fnRecentImages;   // 最近的生产图（绝对路径，新到旧；带来历）
    std::function<abi::FramePtr(const QString& strStation)>                       fnCurrentFrame;   // 工位当前帧（没有给空）
    std::function<bool()>                                                         fnPermitEdit;     // 改参数权限（EditParams，可能弹登录提权）
    std::function<QString()>                                                      fnUser;           // 当前用户名（版本里记谁）
    std::function<std::unique_ptr<ITemplateEvaluator>()>                          fnMakeEvaluator;  // 评估器工厂（作业线程上用）
    QString                                                                       strRecipesDir;    // recipes 目录（资产相对它）
    // 20261101 ZJH P1-1：工位「调机当前图」（setupImageOf：编辑器预览帧与运行格子帧取新的，都没有就读图像源自己的图，带来源与文件名）。
    // 给了就用它当「当前帧」；没给（老用例）退回 fnCurrentFrame
    std::function<SetupImage(const QString& strStation)>                          fnSetupImage;
    // 20261101 ZJH P1-2：「从文件打开…」选一张图（strStartDir = 起始目录）；交回绝对路径，取消交回空。组合根弹文件框，用例注入不弹框
    std::function<QString(const QString& strStartDir)>                            fnPickImageFile;
    // 20261102 ZJH 钉图 P1（用户 11-02「模板之所以叫模板就是在固定的一张图上做所有工具」）：把这个工位的调机图换成 strFile（编辑器写进配方、
    // 进撤销栈、在新图上整条跑一遍）。给了：页上「从文件打开…」「上一张 / 下一张」换的就是工位的调机图（同一张图贯穿，编辑器那边也换），
    // 换完按「当前帧」重取；交回假 = 没换（*pWhy 说原因），页上退回只看这张本地文件。没给（老用例 / 无头）：照旧只在页上看
    std::function<bool(const QString& strStation, const QString& strFile, QString* pWhy)> fnPinSetupImage;
    // 20261106 ZJH 现场简化 P4（用户 11-06「去掉全部开始在模板界面中保留测试功能」）：「测试」拍一张——从这个工位的相机现拍一帧（产线在跑给最近一帧），
    // **不钉成调机图、不动平台**；在界面线程上经 fnDone 交回（拍不到交空帧、strMsg 说原因）。交回假 = 拍不了（*pErr 说原因：读盘来源 / 没相机 / 相机占着），
    // 页上退回用眼前这张图找。没给（老用例 / 无头）同拍不了
    std::function<bool(const QString& strStation, std::function<void(const abi::FramePtr& pFrame, const QString& strMsg)> fnDone, QString* pErr)> fnGrabFrame;
    // 20261111 ZJH S2（节点设置窗口退役：穴位搬进模板页）：穴位示教 / 核对那一轮本地试跑的通信安排——写 / 发按产线口径校验后一律拦下（同窗口 m_fnTrialDryRun）。
    // 没给（老用例 / 无头）：不注入通信（流程里没有通信节点时与原来一样）
    TrialDryRunFn fnTrialDryRun;
    // 20261111 ZJH S2 修（评审重要 2）：这个工位的流程里「第二个起的文件 / 文件夹来源图像源」各自钉住的帧（节点名 → 帧；同编辑器试跑的 secondaryPinFrames）。
    // 穴位示教 / 补新穴 / 归位按它填 LocalRunRequest::mapPinFrames：多图像源工位上，第二路上的匹配吃它自己那一路的图，不冒用第一路的调机图。没给 = 空表
    std::function<QHash<QString, abi::FramePtr>(const QString& strStation, const vision::Flow& flow)> fnPinFrames;
    // 20261111 ZJH S3（节点设置窗口退役：存 / 装模板包搬进模板页）：选模板包的目录——bSave 真 = 存（选 / 建一个目标文件夹），假 = 装（选一个已有的模板文件夹）；
    // strStartDir = 文件框起始目录。交回绝对路径，取消交回空。组合根弹系统文件框，用例注入不弹框。没给 = 做不了（如实说）
    std::function<QString(bool bSave, const QString& strStartDir)> fnPickBundleDir;
};

// 20261011 ZJH 右栏「版本」一行
struct TplVersionRow {
    int     nVersion = 0;      // 版本号
    QString strTime;           // 生效时刻（MM-dd HH:mm）
    QString strNote;           // 说明
    QString strUser;           // 谁
    bool    bOnline = false;   // 是不是线上那一版
    QString strEra;            // 20261112 ZJH 走查 D：时期小标（「单模板时期」；空 = 同一时期不标）
    QString strNoRevertWhy;    // 20261112 ZJH 走查 D：不能撤回到这一版的原因（空 = 能）：页面灰掉按钮、悬停写它
};

// 20261031 ZJH 模板制作页的控制器：清单与选中、取图评估、草稿、训练回测、版本撤回，全部决策在这里
class TemplatePageController : public QObject {
    Q_OBJECT
public:
    TemplatePageController(vision::Solution& solution, const vision::ToolRegistry& registry, TemplatePageHooks hooks, QObject* pParent = nullptr);  // 20261031 ZJH 构造：绑定方案与注册表，接上注入的服务
    ~TemplatePageController() override;              // 20261031 ZJH 析构：作废在写的候选、停 IO 线程与回测作业，删掉没生效的候选文件
    // 20261111 ZJH S2：穴位会话（模板页的「穴位」区：示教 / 补新穴 / 归位 / 核对 / 增删改 / 重新编号 / 容差；写参数走本控制器的撤销登记）
    CavitySession* cavity() const { return m_pCavity.get(); }
    // 20261111 ZJH S3：「更多」会话（存 / 装模板包、标准形状、体检、自动建议、金字塔层）；构造里建、随控制器销毁
    TemplateExtras* extras() const { return m_pExtras.get(); }
    // 20261111 ZJH S3 修（评审 B1 / I1 / I2 / I4，裁定 1「R1」）：装模板包 = 把包里的内容放进这一条的**草稿**并换图，之后由调用方走页面自己的训练（候选 → 回测 → 版本；
    // 资产按带版本号的新名落盘，不覆盖任何现有文件）。草稿整个换成包的内容（旧草稿作废，这一步记成一步可撤销的草稿步）：模型框；掩模 / 负区域（包里有就进草稿，没有而线上有就记成清空）；
    // 单份：包里其余建模参数（原点偏移、层数、对比度……）进草稿的建模键，这个工具不认的进 *plstNotApplied；多模板的某一份：只收模型框 / 掩模 / 负区域 / 原点
    //（原点由偏移换回参考图坐标），节点级建模参数不动。包里的参考图成为眼前的图（来源「合成 / 装入的图」，strLabel 是图的来历、strNote 是版本说明里的中文说法）。
    // 不是模板类 / 在途 / 现场改模板（只用当前帧）/ 包里没有可用的参考图交回假并说原因；权限由调用方先查（TemplateExtras::importBundle 的 permitEntry），这里不查；不起训练。
    // 20261111 ZJH S3c：草稿记下「来自模板包」（bFromGenerated，眼前的图不是包图时训练被拒）；定位点偏移非零时（单份 / 多模板）换算成图像坐标进草稿的原点——不被首训自动居中盖掉；
    // 多模板那一份偏移为零（包里没设原点）时记成「撤掉原点」；多模板那一份用不上的节点级建模参数（与节点现值不同的）进 *plstNotApplied
    bool installBundle(const BundleContent& content, const QString& strLabel, const QString& strNote, QStringList* plstNotApplied);
    // 20261111 ZJH S3 修（评审 I3）：文件框开着之前先停掉改了马上重训的防抖（到点开训练会被后来装入的草稿 / 图盖掉）；返回停掉时它是不是排着；框关了再 resumeRetrain 补上
    // 20261112 ZJH S3d（评审建议 2）：选中条目起一份**新的**草稿并记成「按合成图做的」（标准形状：合成图换成眼前的图之后调）——旧草稿（装包带进来的掩模 / 负区域 / 原点在包图的坐标系里）整个作废，
    // 这一步记成一步可撤销的草稿步（说法 strStep）。装模板包同样是起新草稿（installBundle）
    void beginGeneratedDraft(const QString& strStep);
    bool suspendRetrain();
    void resumeRetrain(bool bWasScheduled);   // 20261111 ZJH S3 修：框关了（取消 / 失败）：停掉时排着、条目没换、草稿还有改动、眼前还是能重训的图——重新排上
    // 20261111 ZJH S3 修（评审 I9）：「工作台此刻选的是哪个工位」的查询（就地做时是编辑区的工位，其余交空）。点训练 / 标准形状 / 装包自动训练时选中条目不在这个工位上就不训并说原因——
    // 换了工位模板页没跟上时，不至于把上一个工位的模板改掉。闸在控制器的训练入口（页面按钮与这几条路统一走）；改了马上重训的自动重训不过这道闸（同改前）
    void setContextStationFn(std::function<QString()> fn) { m_fnContextStation = std::move(fn); }
    // 20261112 ZJH 遗留修 1：同一资产目录下别的配方里，谁还按原名字看「工位/节点」的版本记录（交回配方名；组合根接配方库）。
    // 单模板转多模板时有人共用就复制清单、原名字下那份留给它们；没给 / 交回空 = 照旧搬走
    void setSharedHistoryFn(std::function<QStringList(const QString& strStation, const QString& strNode)> fn) { m_fnSharedHistory = std::move(fn); }
    QString contextMismatchWhy() const;   // 20261111 ZJH S3 修：选中条目与工作台工位对不上时的说法（对得上 / 没接查询交回空）；调用方在动图 / 草稿之前先问
    // 20261111 ZJH S3：把一张合成的图（标准形状）换成眼前的图并评估：来源变「标准形状图」；训练时它就是训练图。不是模板类 / 现场改模板（只用当前帧）/ 图没初始化交回假并说原因
    bool useGeneratedImage(const HalconCpp::HImage& hoImage, const QString& strLabel);
    quint64 imageSerial() const { return m_nImageSerial; }   // 20261111 ZJH S3：眼前这张图的换代号（每取一次图加一；体检缓存认它）
    QString modelStem() const { return currentStem(); }      // 20261111 ZJH S3：线上这份模型的资产主干名（没有空串；金字塔层读 <stem>.gshm）
    // 20261111 ZJH S3：多模板里选中的这一份改名 / 启用 / 停用（节点设置窗口里模板清单的改名与勾选搬来）。过权限、一步撤销、审计。
    // 20261111 ZJH S3 修（评审 I6 / I7，裁定 3）：改名把版本库从旧文件键迁到新文件键（清单里记的条目键一起改），连同方案改动登记成**一步撤销**（撤销把版本库迁回）；
    // 草稿、回测未过标记、防抖重训目标键、涂抹会话键、选中随改名 / 撤销 / 重做双向迁移。新名字下若还留着别人的版本清单（删掉模板遗留的）先收成 .orphan，不被当成自己的。
    // 名字查重 / 保留词 / 空名走 renameTemplateItem（同 validateList）。成了交回真；不合规 / 没权限 / 在忙交回假、*pErr 说原因（也发提示）
    bool renameTemplate(const QString& strNewName, QString* pErr = nullptr);
    // 20261112 ZJH S3e：按条目键改名（改的不一定是此刻选中的那一份）。名字框里打了字没回车、直接点别处时，失焦那一刻对着的是原来那一份、选中随后才换走——
    // 提交要落在打字时对着的那一份上。其余规则同 renameTemplate（它就是对选中那份调本函数）；键不在清单里 / 不是多模板的一份按「选中的不是多模板里的一份」拒
    bool renameTemplateOf(const QString& strKey, const QString& strNewName, QString* pErr = nullptr);
    bool setTemplateOn(bool bOn, QString* pErr = nullptr);
    // ---- 20261111 ZJH S2 修（评审建议 6）：穴位会话借用的窄口（原来是 friend，会话替控制器发信号，耦合太宽）----
    const vision::Solution& solution() const { return m_solution; }          // 20261111 ZJH 只读方案
    const vision::ToolRegistry& registry() const { return m_registry; }      // 20261111 ZJH 只读注册表
    const TemplatePageHooks& hooks() const { return m_hooks; }               // 20261111 ZJH 组合根注入的服务（调机图帧、通信校验件、多图像源钉图）
    bool permitEntry(const TemplateEntry& e) { return permitFor(e); }        // 20261111 ZJH 改这一条的权限（可能弹登录框；框后核这一条还在清单里）
    QString entryTitleOf(const TemplateEntry& e) const { return entryTitle(e); }   // 20261111 ZJH 撤销栈上的「工位/节点[·模板]」
    bool evaluatorReady() const { return m_pJob != nullptr; }                // 20261111 ZJH 接了评估器
    bool evalInFlight() const;                                               // 20261111 ZJH 评估在跑或欠着（核对结论「核对中…」用）
    void reevaluate() { startEvalCurrent(); }                                // 20261111 ZJH 用线上那份在眼前这张图上重评一次（「核对」按钮；写完参数时本控制器自己也会评）
    // 20261111 ZJH 节点此刻的穴位签名（穴位 + 容差 + 查找个数；没有穴位 = 空）：评估结果带的是发出那一刻的签名，对不上说明结论过期了
    QString cavitySigOf(const TemplateEntry& e) const;
    QString lastEvalCavitySig() const { return m_strLastEvalCavSig; }        // 20261111 ZJH 眼前这份评估结果按哪一版穴位评的
    // 20261111 ZJH 一次写一个节点的几个键并登记撤销：strMergeKey 空 = 一整步（示教 / 补 / 归位 / 表格改写）；非空 = 同键 1 s 内合并（容差箭头连点，照 setLive）。
    // 调用方先过 permitEntry；写完发 paramsWritten、重读线上参数、重评当前图、发 changed。键写不进（越界等）时交回假、*pErr 说原因、*pFailKey 说是哪个键（已写进去的键照实留着并登记）
    bool writeNodeParams(const TemplateEntry& e, const QVector<QPair<QString, QVariant>>& vecPlan, const QString& strUndoText, const QString& strMergeKey,
                         QString* pErr, QString* pFailKey = nullptr);

    // ---- 清单与选中 ----
    void refresh();                                  // 重列清单（方案变了 / 换型后调）；选中按键保留
    void reset();                                    // 换方案：草稿清空、重列
    const TemplateEntryList& entries() const { return m_list; }  // 20261031 ZJH 当前清单
    bool select(const QString& strKey);              // 选中一条（键不在返回假）
    const TemplateEntry* current() const;            // 选中的那条（没有空）
    QString pillOf(const QString& strKey) const;     // 清单行右侧的状态字（训练中 / 已改未训练 / 未训练 / vN / 未登记）

    // ---- 图像 ----
    void setImageSource(TplImageSource eSource);     // 换图：取图并用线上版本评估一遍
    TplImageSource imageSource() const { return m_eSource; }       // 20261031 ZJH 当前图像来源
    const HalconCpp::HImage& image() const { return m_hoImage; }   // 当前显示的图（可能未初始化）
    QString imageLabel() const { return m_strImageLabel; }         // 「训练图 v3」「当前帧」「最近一张 NG 图 NG_…」
    const EvalOutcome& lastEval() const { return m_lastEval; }      // 线上版本在这张图上的结果
    // 20261101 ZJH P1-2：「从文件打开…」——经钩子选一张图（起始目录 = 图像源的文件夹 / 图片所在目录），来源换成本地文件并评估；
    // 取消 / 没选中条目 / 现场改模板（只用当前帧）/ 没接钩子交回假
    bool openImageFile();
    // 20261101 ZJH P1-2：此刻能不能「上一张 / 下一张」——图来自某个文件（本地文件，或当前帧读的是图像源自己的图），且不在现场改模板
    bool canStepImage() const;
    // 20261101 ZJH P1-2：在同一目录里按图像源工具同样的排序前后翻（nDelta = −1 上一张、+1 下一张），到头循环；翻到的图按本地文件看。做不了交回假
    bool stepImage(int nDelta);
    QString imageFilePath() const { return m_strBrowseFile; }      // 20261101 ZJH P1-2：眼前这张图来自哪个文件（绝对路径；内存帧 / 没图为空）
    // 20261106 ZJH 现场简化 P4（用户 11-06「去掉全部开始在模板界面中保留测试功能」）：「测试」——能拍就现拍一张（宿主钩子，不钉调机图、不动平台），
    // 拍不了用眼前这张；拿线上那份找一次，结果画在图上，提示行说找没找到、分数与位置。不能测（没选条目 / 没训练 / 不是模板与定位 / 在忙）交回假、*pWhy 说原因
    bool testOnce(QString* pWhy);
    bool canTest(QString* pWhy) const;                  // 20261106 ZJH 此刻能不能「测试」（按钮亮灭与悬停用）
    bool testing() const { return m_bTestGrabbing || m_bTestReport; }   // 20261106 ZJH 在拍 / 在等结果
    void setTool(TplTool eTool) { m_eTool = eTool; emit changed(); }  // 20261031 ZJH 换图上工具并通知页面刷新
    TplTool tool() const { return m_eTool; }                        // 20261031 ZJH 当前图上工具

    // ---- 草稿（图上编辑）----
    void onRoiDrawn(const QVariantMap& roi);         // 模型框画好 / 改好
    void onMaskFinished(const HalconCpp::HRegion& hoMask);   // 掩模会话完成（空区域 = 清空）
    void onClutterFinished(const HalconCpp::HRegion& hoClutter);   // 20261011 ZJH Q2c-T10 负区域会话完成（空区域 = 清空）
    // 20261104 ZJH P5-6（用户 11-04「掩膜功能不好用」，照 VisionPro 三色涂抹）：两层一起进草稿——掩模（不关注）与负区域（不关注但计分），
    // 空区域 = 清空；没变不记步。一步撤销（strMergeKey 非空：同键 1 s 内合成一步——拖手柄再调最近一笔）；调机态眼前是训练图 / 调机图就马上重训（防抖）
    void setMaskLayers(const HalconCpp::HRegion& hoMask, const HalconCpp::HRegion& hoClutter, const QString& strStep, const QString& strMergeKey = QString());
    // 20261104 ZJH P5-6b（用户 11-04「每涂一笔就多一个版本」→「改成这样」）：一段涂抹只留一版——页面涂掩模时开着「涂抹段」：
    // 每笔停手 kRetrainDebounceMs 后只做预览训练（候选写成临时文件、在眼前这张图上评一次给页面画；线上、版本、撤销栈都不动），
    // 停手 kMaskCommitIdleMs 或段结束（离开掩模工具、换条目、换图）才正式训一次（候选 → 回测 → 一个版本 → 一步训练撤销），预览的临时文件随即删掉。
    // 撤 / 重做涂抹那几笔照样一笔一笔来（段里撤了也重新预览、停手再正式训）
    static constexpr int kMaskCommitIdleMs = 5000;
    void setMaskSession(bool bOn);                                  // 开 / 关涂抹段（关 = 有没正式训的就马上训）
    bool maskSession() const { return m_bMaskSession; }             // 涂抹段开着没有
    bool maskPreviewShown() const { return m_bPreviewShown; }       // 眼前画的是涂抹预览（还没正式训）
    bool maskPreviewPending() const;                                // 用例：预览排着 / 在写 / 在评
    bool maskCommitPending() const { return m_commitTimer.isActive(); }   // 用例：停手正式训的计时在走
    void setMaskCommitIdleForTest(int nMs) { m_nCommitIdleMs = nMs; }    // 用例：停手多久正式训
    bool maskCapable() const;      // 20261104 ZJH P5-6 选中的这一条有掩模键（不关注能涂）
    bool clutterCapable() const;   // 20261104 ZJH P5-6 选中的这一条有负区域键（不关注但计分能涂）
    void onOriginClicked(double dRow, double dCol);  // 20261102 ZJH 单击设原点（进草稿）
    // 草稿里的建模键（灰度匹配角度窗、形状匹配的层数 / 对比度…）。20261026 ZJH P2-t1：值回到线上那个数 = 从草稿里拿掉（勾回自动不留改动）
    void setDraftModelParam(const QString& strKey, const QVariant& value);
    void discardDraft();                             // 放弃改动
    const TemplateDraft& draft() const;              // 选中条目的草稿（没有给空草稿）
    QVariantMap displayRoi() const;                  // 图上该画的模型框（草稿里的，否则线上的）
    // 20261102 ZJH P3-1（用户 11-01 现场走查第 6 条）：选中条目还没有能拿去训练的模型框——没训练过、草稿里也没拖过框。
    // 这时线上那个框只是插进来时的规格缺省值（现场看到的左上角小红点），train() 也不认它；页面据此直接进拖框态，不在它上面挂手柄
    bool boxMissing() const;

    // ---- 训练 / 回测 / 版本 ----
    bool train();                                    // 训练：造候选、开回测（拒绝时 message 说原因）
    void stop();                                     // 停止回测
    bool busy() const;                               // 作业在跑
    bool revertTo(int nVersion);                     // 撤回到某一版
    QVector<TplVersionRow> versionRows() const;      // 右栏版本表（新到旧）
    QJsonObject lastBacktest() const;                // 最近一次回测摘要
    int onlineVersion() const { return m_nOnline; }  // 线上版本号（0 = 未登记 / 未训练）

    // ---- 参数 ----
    QVariantMap liveParams() const;                  // 查找期键当前值
    // ---- 20261105 ZJH P6-2 几何定位（对位位置工位 Mark 用找圆 / 找矩形 / 找顶点 / Blob：不训练，搜索框与参数改了就生效）----
    QStringList locatorRois() const;                 // 此刻露着的搜索框键（规格顺序；Blob 按 shape 露一个、找顶点两个；不是几何定位 = 空）
    QString locatorRoi() const;                      // 图上正在改的那个框键（没选过 / 不露了 = 第一个；不是几何定位 = 空）
    bool setLocatorRoi(const QString& strKey);       // 换改哪个框（不在露着的里 = 假）
    QStringList locatorParamKeys() const;            // 右栏就地改的参数键（规格顺序；框不算；按显示条件筛掉不露的）
    bool setLive(const QString& strKey, const QVariant& value);   // 改了就生效
    // 20261106 ZJH 现场简化 P1c：搜索框（只在框里找）。能不能画 = 选中条目的工具有 searchMode 与 searchRoi 两个查找期键；
    // 线上那个框（searchMode 不是 roi = 空）；写框 = searchMode=roi + 规整后的框（空 = 回整幅图 full），一步撤销、改了就生效、当场重评
    // 20261106 ZJH 现场简化 P2：定位点放到图形中心——按眼前这张图（点「训练」时用的就是它）在模型框里（扣掉掩模）的形状算中心，
    // 写进定位点草稿（一步撤销，点「训练」生效）；框里没有形状 / 这种工具没有定位点交回假并说原因
    // 20261106 ZJH 现场简化 P3（用户 11-06：双位置做完一个又要回去选另一个）：选中条目所在装配工位的全部位置（按拍照位置表顺序；
    // 选中的不是装配的位置 = 空）、某一条训没训过、同组里选中那条之后（绕回开头）第一个没训过的（都训过 = 空）
    QVector<TemplateEntry> groupEntries() const;
    bool                   entryTrained(const TemplateEntry& e) const;
    QString                nextUntrainedInGroup() const;
    bool        centerOrigin();
    // 20261106 ZJH 现场简化 P2：图上该画的定位点——草稿里设过的，否则线上那份（训练域重心 + 偏移，单份形状匹配）；都没有交回假
    bool        currentOriginPoint(double* pRow, double* pCol) const;
    bool        searchBoxCapable() const;
    QVariantMap searchBox() const;
    bool        setSearchBox(const QVariantMap& roi);
    // 20261111 ZJH 用户 11-11「匹配工具只有判定搜索个数没有设置搜索个数」：查找个数（numMatches）进模板页右栏——
    int         foundCount() const;               // 20261111 ZJH 这一帧「找到几个」：查找个数 ≠ 1 时 = 过门限的实例数；= 1 时 = 找到 1 / 0
    bool        numMatchesHintDue() const;        // 20261111 ZJH 要不要在查找个数那行下面提示「下游只量排第 1 的」：个数 ≠ 1、工具有逐个检测、且它还没开
    bool        setPerInstance(bool bOn, QString* pErr);   // 20261111 ZJH 就地打开 / 关掉节点的「逐个检测」（写方案、进撤销栈、重评）
    void        onNodeParamsElsewhere(const QString& strStation, const QString& strNode, const QString& strKey);   // 20261111 ZJH 别处（下面的参数面板）改了这个节点的参数：页面跟上
    QVariantMap onlineModel() const { return m_onlineModel; }      // 线上建模键

    // ---- 多模板 / 训练集 ----
    bool addTemplate();                              // 形状匹配新增一份停用的空模板（产线不训它），选中它；训练通过时一并启用
    bool removeTemplate();                           // 删掉选中的那份（至少留一份）
    bool counterAction(const QString& strCounterKey);   // 训练集类：计数器 +1
    bool saveImageToTrainFolder();                   // 训练集类：当前图存进训练文件夹

    QString statusText() const;                      // 中栏状态行
    // 20261025 ZJH P2-b4b（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md「b4 细则」）：方案会话的撤销栈——本页写进方案的动作
    // 登记进去（训练 / 撤回生效、查找期参数、加 / 删模板、计数器）；fnRecording 此刻要不要登记（调机态）。
    // nullptr = 不登记。训练生效这一步撤销时连训练用掉的草稿一起放回
    void setUndoSession(UndoSession* pSession, std::function<bool()> fnRecording);
    // 20261025 ZJH P2-b4b：此刻不能撤 / 重做的原因（训练 / 回测 / 撤回 / 存图在途——回来的结果按撤之前的参数算，会落在撤之后的方案上）；空 = 可以
    QString undoBlockReason() const;
    // 20261025 ZJH P2-b4b 评审 1 / 2：撤 / 重做把方案换回去之后（会话的还原监听叫）——在途的评估作废、重列、重取图重评，喊别处（模板状态、手柄重挂）
    void afterUndoRestored();
    TemplateBacktestJob* job() const { return m_pJob.get(); }   // 用例等结果用
    // ---- 20261015 ZJH Q12c-T5 训练写候选 / 存图在 IO 线程上 ----
    bool writingCandidate() const { return m_pending.bActive && m_pending.pWrite != nullptr; }   // 20261015 ZJH 训练在「写候选」那一段（还没开始回测）
    bool savingImage() const { return m_nSaving > 0; }   // 20261015 ZJH 「存进训练文件夹」有在写的
    bool ioIdle() const { return m_io.idle(); }          // 20261015 ZJH IO 线程空了（连收尾一起；用例等它——作废的候选可能还在由 IO 线程删）
    // 20261015 ZJH 用例：写的那一段多睡这么久（开写之后睡——模拟编 PNG 那半秒；bIgnoreCancel = 不看取消，模拟编码中途停不下来）；存图同样适用
    void setWriteDelayForTest(int nMs, bool bIgnoreCancel = false) { m_nTestWriteDelayMs = nMs; m_bTestWriteDelayIgnoresCancel = bIgnoreCancel; }
    enum class TestWriteFault { None, Fail, Throw };   // 20261015 ZJH 用例：写候选照常 / 当没写成交回 / 抛异常
    void setWriteFaultForTest(TestWriteFault eFault) { m_eTestWriteFault = eFault; }  // 20261031 ZJH 用例：设写候选的故障方式
    bool candidateLandedForTest() const;   // 20261015 ZJH 用例：IO 线程已交回写候选的结果（收尾可能还排着）
    bool queuedBacktestForTest() const { return m_pQueuedBacktest != nullptr; }   // 20261015 ZJH 用例：回测排在评估后面

    // ---- 20261011 ZJH Q2c-T9：页面要的只读口 ----
    bool selectNode(const QString& strStation, const QString& strNode);   // 按节点选中（多模板选平键那份）
    bool canFocus(const QString& strStation, const QString& strNode) const;   // 20261011 ZJH Q2c 评审 F21：清单里有没有这个节点（按方案现算）
    // 20261011 ZJH Q3-T6 现场改模板：清单只列这个工位的条目（空 = 全部）。选中的被滤掉就清掉；重列清单
    void setStationFilter(const QString& strStation);
    QString stationFilter() const { return m_strStationFilter; }              // 20261031 ZJH 当前只列的工位，空表示全部
    // 20261011 ZJH Q3-T6 现场改模板：图像只用当前帧（选中时也看当前帧、换来源不理）；关掉回到缺省（有训练图看训练图）
    void setCurrentFrameOnly(bool bOn);
    bool currentFrameOnly() const { return m_bCurrentFrameOnly; }             // 20261031 ZJH 图像是否只用当前帧
    // 20261103 ZJH U4（11-02 裁定「模板就地、用调机图」）：选中一条时先看工位钉住的调机图（模板 = 在固定的一张图上做），
    // 没有调机图再看训练图；工作台上就地做模板时页面打开它。只记开关，下一次 select 生效
    void setPreferSetupImage(bool bOn);
    bool preferSetupImage() const { return m_bPreferSetup; }                  // 20261103 ZJH 选中时是否先看调机图
    bool imageIsPinnedSetup() const { return m_bCurrentPinned; }             // 20261103 ZJH 眼前这张是不是工位定下来的调机图（能在它上面改了就重训；用例读）
    QStringList draftModelKeys() const;              // 20261011 ZJH Q2c 评审 F23：右栏能进草稿的建模键（灰度匹配的角度窗）
    QStringList modelSummaryKeys() const;            // 20261011 ZJH Q2c 评审 F23：右栏「建模参数」列哪些键（文件、框、原点这类另有地方说的不列）
    // 20261026 ZJH P2-t1：线上这份模型的训练摘要（<stem>.model.json；没训练过 / 不是形状匹配交回空对象；按文件戳缓存）
    QJsonObject currentModelJson() const;
    // 20261026 ZJH P2-t1：右栏「建模参数」的行（名称 | 值 | ☑自动 | 自动值）
    QVector<TplParamRow> modelRows() const;
    // 20261026 ZJH P2-t1：场景（纹理模板 / 从轮廓 / 常规；没训练过空串）
    QString sceneText() const;
    // 20261026 ZJH P2-t2：效果条（线上版本在这张图上的结果 + 查找期角度窗 + 训练摘要）
    TemplateEffect currentEffect() const;
    // 20261026 ZJH P2-t3（裁定 P2t-5）：回测变差时生不生效——真 = 不生效（门，生产态 / 缺省）；假 = 照用、标红（调机态，D-p）
    void setGateWorse(bool bGate) { m_bGateWorse = bGate; }
    // 20261026 ZJH P2-t4（D-p，裁定 P2t-6）：建模参数改了马上重训（调机态开；生产态关，留「用当前帧重训」）。
    // 改了 → 防抖 kRetrainDebounceMs → 训练（同「训练」那条路：候选 → 回测 → 版本）；忙时等；草稿没改动（值回到线上）不训
    static constexpr int kRetrainDebounceMs = 600;
    void setLiveRetrain(bool bOn);  // 20261031 ZJH 开关改了马上重训
    bool liveRetrain() const { return m_bLiveRetrain; }                   // 20261031 ZJH 改了马上重训开着没有
    bool retrainScheduled() const { return m_retrainTimer.isActive(); }   // 20261026 ZJH 用例：防抖排着
    bool gateWorse() const { return m_bGateWorse; }                       // 20261031 ZJH 回测变差时是否不生效
    // 20261026 ZJH P2-t3（裁定 P2t-3）：查找期的「自动」（kTplAutoScore 最低分数 / kTplAutoAngle 角度）——这条能不能开、开着没有、开 / 关（存节点附加键 tplAuto，进撤销栈）
    bool liveAutoCapable(const QString& strFlag) const;
    bool liveAuto(const QString& strFlag) const;  // 20261031 ZJH 这一条查找期自动标志此刻开着没有
    bool setLiveAuto(const QString& strFlag, bool bOn);                        // 20261031 ZJH 开或关这一条自动标志，存进节点附加键并登记撤销，返回是否写成
private:
    bool nodeLiveAuto(const TemplateEntry& e, const QString& strFlag) const;   // 20261026 ZJH 某条目的节点附加键里这个标志开着没有
public:
    // 20261026 ZJH P2-t3：告警带建议（单图、金字塔少、对比度偏高、角度只查正方向）
    QStringList warnings() const;
    // 20261026 ZJH P2-t5（裁定 P2t-7）：训练图上点模型轮廓擦掉那一段——并进掩模草稿、对比度三个自动键锁成读回值、钉住原点；
    // 调机态马上重训。dPickRadius = 点中半径（图像像素）。拒绝时 message 说原因、交回假
    bool eraseContourAt(double dRow, double dCol, double dPickRadius);
    bool eraseCapable() const;   // 20261026 ZJH 这一条能不能擦边（单份形状匹配、训练过）
    // 20261026 ZJH P2-t2：线上模型的轮廓摆在参考位置（没找到时页面按红画；按主干名 + 训练时刻缓存）
    QVector<abi::OverlayItem> referenceContours() const;
    bool currentMaskRegion(HalconCpp::HRegion* pOut) const;   // 该画的掩模：草稿里的，否则线上那份；没有交回假
    bool currentClutterRegion(HalconCpp::HRegion* pOut) const;   // 20261011 ZJH Q2c-T10 该画的负区域：同上
    // 20261110 ZJH Mark 工具链走查：几何定位条目跟着的基准每换一次加一（页面据此重挂手柄：图上的框要按新基准摆）；0 = 还没到过
    quint64 locatorBaseSerial() const { return m_nLocBaseSerial; }
    // 20261110 ZJH 用户 11-10「测试时搜索成功或者失败都不要显示自己绘制的 ROI，只显示找到的线或者模型轮廓」：点了「测试」起图上只画结果
    //（页面收起手柄、不画框），直到人再点工具按钮 / 重新框 / 换条目 / 换图
    bool testView() const { return m_bTestView; }
    void endTestView();   // 回到调框（没在测试显示里 = 什么都不做）
    QString currentRoiShape() const;                 // 模型框形状（rect1 / rect2，按参数规格）
    TrainKeys currentKeys() const;                   // 选中条目的键集
    QString specLabel(const QString& strKey) const;  // 参数的中文名（规格里的）
    // 20261026 ZJH P2-f2a（裁定 P2f2-3 / P2f2-4）：条目所在工位是方案级的（装配标定点）——资产写共享 assets
    bool entryScoped(const TemplateEntry& e) const;
    abi::ParamSpec specOf(const QString& strKey) const;   // 参数规格（没有给空规格）

signals:
    void changed();                                  // 任何显示要刷新
    void imageReady();                               // 图或评估结果变了
    void progress(int nDone, int nTotal);            // 回测进度
    void message(const QString& strText, int nLevel);   // 提示（0 普通、1 成功、2 警告、3 错误）
    void trainFinished(bool bPass);                  // 一次训练结束（用例等它）
    void revertFinished(bool bOk);                   // 一次撤回结束
    void solutionReset();                            // 20261011 ZJH Q2c 评审 F1：换了方案（reset）——页面收掉图上编辑、清图
    void paramsWritten(const QString& strStation, const QString& strNode);   // 20261011 ZJH Q2c 评审 F17：写了这个节点的参数（别的参数视图跟上）
    void restoredByUndo();                           // 20261025 ZJH P2-b4b：撤 / 重做换回了方案（模板状态重算、页面手柄重挂）
    void undoRestoring();                            // 20261112 ZJH 走查修复二项 4c：撤 / 重做换回方案**之前**发（页面清掉提示行里已经不成立的话；排在重列、重取图之前，那些过程里新发的提示不被误清）
    void draftRestoredByUndo();                      // 20261025 ZJH P2-b4b2：撤 / 重做换回了某条草稿（方案没动：只模板页跟上——手柄重挂、掩模 / 原点重画）
    void entrySwitched();                            // 20261111 ZJH S3c：选中的条目换了（「更多」区装包留下的警告据此清掉）

private:
    // 20261015 ZJH Q12c-T5 一次写候选（界面线程与 IO 线程共用，定义在 .cpp）：谁后到谁删候选文件
    struct CandidateWrite;
    // 20261011 ZJH 一次在途的训练
    struct Pending {
        bool           bActive = false;  // 20261031 ZJH 这次训练在途
        TemplateEntry  entry;            // 训练的是哪条（选中可能已换）
        CandidateBuild build;            // 候选（20261015 ZJH 写候选那一段还没有）
        std::shared_ptr<CandidateWrite> pWrite;   // 20261015 ZJH Q12c-T5 在写候选（非空 = 还在写；写完回界面线程时清掉）
        TemplateDraft  draft;            // 20261015 ZJH Q12c-T5 点训练那一刻的草稿（回测请求的掩模用）
        QVariantMap    roi;              // 20261015 ZJH Q12c-T5 点训练那一刻的模型框（草稿里的，否则线上的；之后选中可能换了，不能回头再取）
        bool           bTrained = false;  // 20261015 ZJH Q12c-T5 点训练时线上有没有模型（回测要不要跑线上那一批）
        HalconCpp::HImage hoTrain;       // 20261015 ZJH Q12c-T5 训练图（回测先跑它）
        QString        strTrainFile;     // 20261015 ZJH Q12c-T5 训练图来自哪个文件（样本里去掉它）
        QHash<QString, QString> hashMd5;  // 20261015 ZJH Q12c-T5 写候选时预算的指纹（相对路径 → MD5；登记版本时不再在界面线程现算）
        QString        strTrainLabel;    // 训练图来源（界面那份，随语言）
        QString        strTrainNote;     // 20261011 ZJH Q2c 评审 F15：训练图来源的中文说法（版本说明用，数据照旧中文）
        int            nVersion = 0;     // 生效后的版本号
        bool           bLegacy = false;  // 生效前先登记原有那份
        QVariantMap    onlineModel;      // 训练前的线上建模键（登记原有用）
        int            nGeneration = 0;  // 20261011 ZJH Q2c 评审 F1：发起时的方案代号（换了方案回来的结果作废）
        QString        strUser;          // 20261011 ZJH Q2c 评审 F14：点「训练」的人（版本与审计记他）
        bool           bLive = false;    // 20261026 ZJH P2-t4 评审 I6：改了马上重训触发的（撤销时不把草稿放回）
        bool           bGateWorse = true;   // 20261026 ZJH P2-t3 评审：点训练那一刻门开没开（中途换生产 / 调机不改判法）
        bool           bDraftMoved = false;  // 20261104 ZJH P5-6 训练开始后这一条的草稿又改过（边训边涂）：回来的结果作废、按最新的再训
        bool           bFromGenerated = false;   // 20261111 ZJH S3c（评审建议 1）：点训练那一刻用的是「合成 / 装入的图」——训练生效后来源切回训练图，之后改框能马上重训
    };
    // 20261111 ZJH S3c（评审 N2）：改名 / 删除的撤销与重做里，被挤走的版本清单（收成 .orphan 的路径）要跟着搬回——两头各记一份
    struct ManifestTrace {
        QString strArchivedNew;   // 20261111 ZJH 新位置上被挤走的清单（撤销时放回新位置）
        QString strArchivedOld;   // 20261111 ZJH 旧位置上被挤走的清单（重做时放回旧位置）
    };
    // 20261011 ZJH 一次在途的撤回
    struct PendingRevert {
        bool                   bActive = false;     // 20261031 ZJH 这次撤回在途
        TemplateEntry          entry;               // 20261031 ZJH 撤回的是哪条
        vision::TemplateVersion version;            // 20261031 ZJH 要撤回到的那一版
        int                    nGeneration = 0;     // 20261011 ZJH Q2c 评审 F1：发起时的方案代号
        bool                   bCancelled = false;  // 20261011 ZJH Q2c 评审 F3：点了停止——回来的结果作废
        QString                strUser;             // 20261011 ZJH Q2c 评审 F14：点「撤回」的人
    };
    void loadSelection();                             // 读选中条目的线上参数、版本、草稿
    void loadSelectionFailedMark();                   // 20261011 ZJH Q2c 评审 F23：选中那条「回测未过」跟上最近一次回测
    void loadImage();                                 // 按来源取图并评估
    // 20261102 ZJH 钉图 P1：页上选到 / 翻到一张盘上的图——接了钉图钩子就换工位的调机图、按「当前帧」重取；没接或被拒就按本地文件看（被拒时说原因）
    void showPickedFile(const QString& strStation, const QString& strFile);
    void startEvalCurrent();                          // 线上版本评估当前图（作业空闲时）
    bool wantsWideRetry(const EvalOutcome& o) const;  // 20261102 ZJH 第 1 刀 A5：这次没找到要不要按全角度再找一次（形状匹配、跑成了、没找到、查找范围不满一圈）
    void startWideRetry();                            // 20261102 ZJH 第 1 刀 A5：按上一次的评估目标、角度窗放到整圈再评一次（作业空闲时；忙就作罢）
    // 20261106 ZJH 现场简化 P1b：这次找到了要不要多找一次看图上有没有别处也过门限（三种匹配、节点只找 1 个）；多找那一次按上一次的目标放宽查找个数
    bool wantsMultiCheck(const EvalOutcome& o) const;
    int  nodeNumMatches(const TemplateEntry& e) const;   // 20261111 ZJH 节点此刻的查找个数（三种匹配以外 = 1；0 = 全部）
    void startMultiCheck();
    bool permit();                                    // 权限（没有就提示）
    // 20261011 ZJH Q2c 评审 F11：权限（框可能开嵌套事件循环，期间回测回来会重列清单）——调用方框前拷好条目，框后核这一条还在
    bool permitFor(const TemplateEntry& e);
    bool isTrained(const QVariantMap& model) const;   // 线上有没有模型（参考图非空，或指定的模型文件读得到）
    QVariantMap withOriginCleared(const TemplateEntry& e, QVariantMap model) const;   // 20261011 ZJH Q2c 评审 F4：多模板快照缺原点补空
    // 20261111 ZJH S3c（评审 N1 / N2）：版本清单位置的腾空与对调
    bool isLiveEntryKey(const QString& strKey) const;   // 这个条目键是不是清单里现在的某个活条目
    // 把 eAt 版本清单位置腾空：那里有清单且不属于任何活条目就收成 .orphan（路径写进 *pArchivedTo，没收 = 空）；属于活条目拒绝、*pWhy 说原因
    bool clearManifestSlot(const TemplateEntry& eAt, QString* pArchivedTo, QString* pWhy);
    // 版本清单从 eFrom 搬到 eTo（先腾空 eTo；搬完把 *pRestoreAtFrom 那份之前被挤走的清单放回 eFrom 的位置并清空它）；失败交回假、*pWhy 说原因、已做的收走原样放回
    bool swapManifest(const TemplateEntry& eFrom, const TemplateEntry& eTo, QString* pArchivedAtTo, QString* pRestoreAtFrom, QString* pWhy);
    QString entryTitle(const TemplateEntry& e) const;  // 审计里的「工位/节点[·模板]」
    QString assetPrefix() const;                      // 资产前缀
    // 20261026 ZJH P2-f2a 评审次要 5：版本库跟条目的资产前缀走（方案级工位用共享 assets：版本历史、撤回、回测参照不按配方分开）
    vision::TemplateVersionStore store(const TemplateEntry& e) const;
    QString assetPrefixFor(const TemplateEntry& e) const;   // 20261026 ZJH 条目的资产前缀（方案级 = assets，否则配方的）
    // 20261025 ZJH P2-b4b：撤销登记——写之前取改前（先核栈外写入；不登记时交回空），写完登记一步（空 = 不登记、方案没变不压）
    QByteArray undoBegin();
    void undoCommit(const QString& strText, const QByteArray& baBefore);  // 20261031 ZJH 写完登记一步：strText 是撤销栈上的说法，baBefore 是改前快照
    // 20261025 ZJH P2-b4b：训练生效这一步——撤销 = 方案对齐回训练前、训练用掉的草稿放回；重做 = 对齐到训练后、草稿清掉
    // 20261112 ZJH 现象 B / P1c S5：bDraftFromGenerated 真 = 这次训练用掉的那份草稿**本身**是按合成 / 装入图做的（草稿带 bFromGenerated；不是看图来源）。
    // 那份草稿的框 / 掩模 / 原点在合成图的坐标系里，撤销训练时**不放回**（放回就是「已改，还没训练」、训练图上训不了）；放回的是起草稿之前的草稿
    //（见 GenDefer，起草稿之前那份本身也是合成图草稿时不放回）。假（手拖框、掩模，在训练图 / 调机图上做的）= 原行为：把 draftUsed（训练用掉的那份）放回
    void undoCommitTrain(const QString& strText, const QByteArray& baBefore, const QString& strKey, const TemplateDraft& draftUsed, bool bDraftFromGenerated = false);
    // 20261112 ZJH P1b 现象 B（「标准形状」「装模板包」训练生效后撤销一次要整步回去）——延迟登记：这两条路上「起草稿（合成 / 装入图）+ 放框」当时**不压**撤销步，
    // 只记住「起草稿之前的草稿」（可能没有）；训练生效只压训练这一步（撤销它：线上回前一版、草稿回起草稿之前那份；重做：新版本、草稿干净）；
    // 训练没生效（被拒 / 没开训 / 被停 / 没通过 / 训练期间草稿又动过 / 写版本失败）当场补压**一条**草稿步（起草稿之前 → 此刻的草稿），之后行为同原来「草稿步留着」。
    // 每条出口要么压了训练步（undoCommitTrain 消化）、要么补压了草稿步（flushGenDefer），不会两样都没有或都有：出口只有 train() 提前返回（作用域守卫）、
    // 写候选没成、回测发不出、onBacktestFinished 的各个分支；换方案 / 换撤销会话直接丢弃（栈跟着清）。不按栈下标 / 命令地址认命令，不拨栈
    struct GenDefer {
        bool          bValid = false;       // 20261112 ZJH 有一段起草稿还没收尾（训练在途或刚起草稿）
        QString       strKey;               // 20261112 ZJH 条目键
        bool          bHadBefore = false;   // 20261112 ZJH 起草稿之前这条有没有草稿
        TemplateDraft before;               // 20261112 ZJH 起草稿之前那份草稿
        QString       strText;              // 20261112 ZJH 补压草稿步时的说法
    };
    GenDefer m_gen;                          // 20261112 ZJH 见 GenDefer
    int      m_nGenSerial = 0;               // 20261112 ZJH 合成 / 装入图的换代号（每放一张新的加一）：带 bFromGenerated 的草稿只能放回它那张图
    void beginGenDefer(const QString& strKey, bool bHadBefore, const TemplateDraft& before, const QString& strText);   // 20261112 ZJH 起草稿时调：开始延迟登记（先把上一段没收尾的补压掉）
    void flushGenDefer();                    // 20261112 ZJH 训练没生效：补压一条草稿步（起草稿之前 → 此刻），结束延迟登记；没有延迟中的什么都不做
    void dropGenDefer() { m_gen = GenDefer(); }   // 20261112 ZJH 换方案 / 换撤销会话：直接丢弃（栈跟着清了，不补压）
    UndoSession*          m_pUndoSession = nullptr;   // 20261025 ZJH P2-b4b：方案会话的撤销栈（没接 = 不登记）
    UndoSession*          m_pHookedSession = nullptr;  // 20261025 ZJH P2-b4b：闸与还原监听挂在哪个会话上了（只挂一次）
    // 20261025 ZJH P2-b4b2：草稿改了一下——登记成不碰方案的反向命令（撤销把这一条的草稿换回改之前；strMergeKey 非空：同键 1 s 内合成一步）
    void recordDraftStep(const QString& strText, const QString& strKey, bool bHadBefore, const TemplateDraft& before, const QString& strMergeKey = QString());
    // 20261112 ZJH P1c R2：草稿在眼前这张「合成 / 装入图」上被改了（拖框、涂掩模、设原点、改建模键……）——把它记成「按这张合成图做的」（bFromGenerated + 当前换代号）。
    // 所有改草稿的入口都过这里；眼前不是合成图时什么都不做（训练图上拖的框不带标记，撤销放回照旧）
    void markDraftPicture(TemplateDraft& d) const;
    std::function<bool()> m_fnUndoRecording;          // 20261025 ZJH P2-b4b：此刻要不要登记
    void onBacktestFinished(const BacktestInputs& in);   // 作业回来：判、生效 / 丢弃
    void onCandidateWritten(const std::shared_ptr<CandidateWrite>& pWrite);   // 20261015 ZJH Q12c-T5 写候选回来（界面线程）：开始 / 排着回测，或按没生效收尾
    void discardWrite(const std::shared_ptr<CandidateWrite>& pWrite);         // 20261015 ZJH Q12c-T5 作废在写的候选（已写完就当场删文件，没写完由 IO 线程写完后删）
    void onImageSaved(bool bOk, const QString& strErr, const QString& strFile);   // 20261015 ZJH Q12c-T5 存图回来（审计已在 IO 线程上记了）
    void onEvalFinished(int nToken, const EvalOutcome& o);                        // 20261031 ZJH 评估作业回来：撤回那次去写回，最新那次记下，更早的丢掉
    void finishRevert(const EvalOutcome& o);          // 20261031 ZJH 撤回那次评估回来：没作废且跑成了就一批写回那一版并记审计
    void startQueued();                               // 作业空了：先开排着的回测 / 撤回，再补欠着的评估
    QStringList modelFiles(const TemplateEntry& e, const QVariantMap& model) const;   // 建模键里的文件

    vision::Solution&                    m_solution;            // 20261031 ZJH 当前方案，组合根那一份
    const vision::ToolRegistry&          m_registry;            // 20261031 ZJH 工具注册表，只读
    TemplatePageHooks                    m_hooks;         // 20261031 ZJH 组合根注入的服务
    std::unique_ptr<TemplateBacktestJob> m_pJob;          // 回测作业（自带线程）
    TemplateEntryList                    m_list;          // 清单
    QString                              m_strSelected;   // 选中条目的键
    // 20261110 ZJH Mark 工具链走查：选中的几何定位条目最近一次评估看到的输入基准（六元组；空 = 还没到）与它的换代号
    QVariantList                         m_lstLocBase;
    bool                                 m_bTestView = false;   // 20261110 ZJH 「测试」之后图上只画结果（见 testView）
    quint64                              m_nLocBaseSerial = 0;
    // 20261110 ZJH 选中的几何定位条目此刻要不要按基准换算：0 = 不换（不跟基准 / 还没到 / 单位阵 / 形状认不得），1 = 换（*pOut 交回基准），
    // -1 = 上游这一帧没定到（基准是坏的：框换算不了）
    int locatorBaseState(HalconCpp::HHomMat2D* pOut) const;
    // 20261110 ZJH 用户 11-10「模板匹配结果和 ROI 框是错开的」：线上模型框是训练图上的坐标；眼前这张图上件挪了位置，框还摆在老地方、
    // 匹配结果在别处（这时点「训练」训的是框下面随便什么东西）。线上那份在这张图上找到了，就把框与定位点平移到找到的地方（只平移、不转）。
    // 交回要不要挪与挪多少（行、列）；草稿里拖过框 / 没找到 / 多模板 / 挪不到半个像素（就是训练图）= 不挪。
    // 20261112 ZJH 用户走查现象 E（最重）：另有三种情况也不挪——眼前就是训练图（来源 = 训练图）、节点示教过穴位、这次评估找到不止一个实例（含多找那一次发现别处还有一件）：
    // 这时「第一个结果」可能是别的件，框平移过去后拖框 / 直接点训练会静默把模型换成另一个件。不挪时红框画在线上模型区原位，train 也不会采用平移后的框（只有草稿里拖过的框才用）
    bool matchShift(double* pRow, double* pCol) const;
    bool evalShift(const EvalOutcome& o, double* pRow, double* pCol) const;   // 同上，只看评估结果与线上摘要（不看草稿）
    // 20261112 ZJH P1b B3：此刻红框该不该平移。多找（看别处有没有同款件）还没回来时 evalShift 交回假——别处那件要靠多找才发现，窗口里点训练 / 拖框会用平移后的坐标；
    // 改参数重评时沿用上一次已确认的结论（m_confirmedShift），直到新结论（多找回来 / 不用多找）到手，框不先跳走再跳回来；多找发不出（bMultiFailed）按「不知道」不平移
    struct ShiftState {
        bool   bShift = false;   // 要不要平移
        double dRow = 0.0;       // 平移多少（行）
        double dCol = 0.0;       // 平移多少（列）
    };
    ShiftState currentShiftState() const;               // 20261112 ZJH 此刻该显示的挪法
    void settleShift(const ShiftState& before);         // 20261112 ZJH 评估结果刚变完：挪法变了就换代（页面重挂手柄），结论到手就记成「已确认」
    ShiftState m_confirmedShift;                        // 20261112 ZJH 上一次已确认的挪法（多找回来 / 不用多找时记）
    bool       m_bShiftConfirmed = false;               // 20261112 ZJH m_confirmedShift 有效（换图 / 换条目 / 换方案 / 训练生效清掉）
    QString                              m_strLocatorRoi;   // 20261105 ZJH P6-2 几何定位正在改的框键（空 = 第一个）
    QString                              m_strStationFilter;   // 20261011 ZJH Q3-T6 只列这个工位（空 = 全部）
    bool                                 m_bCurrentFrameOnly = false;   // 20261011 ZJH Q3-T6 图像只用当前帧
    QHash<QString, TemplateDraft>        m_mapDraft;      // 草稿（按条目键）
    QHash<QString, int>                  m_mapOnline;     // 各条目线上版本号（清单状态字用）
    QSet<QString>                        m_setBacktestFailed;   // 20261011 ZJH Q2c 评审 F23：最近一次回测没过（不算停止）的条目（清单「回测未过」）
    QVariantMap                          m_onlineModel;   // 选中条目的线上建模键
    QVector<vision::TemplateVersion>     m_vecVersions;   // 选中条目的版本
    QJsonObject                          m_lastBacktest;  // 选中条目的最近一次回测
    int                                  m_nOnline = 0;   // 选中条目的线上版本号
    TplImageSource                       m_eSource = TplImageSource::Train;  // 20261031 ZJH 当前图像来源，缺省训练图
    TplTool                              m_eTool = TplTool::Box;             // 20261031 ZJH 当前图上工具，缺省模型框
    HalconCpp::HImage                    m_hoImage;       // 当前显示的图
    QString                              m_strImageLabel;  // 图的来源说明
    QString                              m_strImageFile;  // 图来自盘上哪个文件（空 = 内存帧）
    // 20261101 ZJH P1-2：眼前这张图来自哪个文件（翻图、来源说明用）。与 m_strImageFile 的差别：转过灰度的图像素与文件不一致，
    // m_strImageFile 留空（训练时不把原文件当训练图拷），这里照记
    QString                              m_strBrowseFile;
    QString                              m_strLocalFile;  // 20261101 ZJH P1-2：「本地文件」来源指的那张（「从文件打开…」选的 / 翻到的；绝对路径）
    EvalOutcome                          m_lastEval;      // 线上版本在当前图上的结果
    QString                              m_strLastEvalCavSig;   // 20261111 ZJH S2 修：眼前这份结果（m_lastEval）按哪一版穴位评的（cavitySigOf；换图 / 换条目清空）
    QString                              m_strEvalCavSig;       // 20261111 ZJH S2 修：最新发出的那次评估带的穴位签名（回来时它就是结果的签名）
    bool                                 m_bGateWorse = true;  // 20261026 ZJH P2-t3：变差不生效（缺省 = 门；页面调机态关掉）
    bool                                 m_bLiveRetrain = false;   // 20261026 ZJH P2-t4：改了马上重训（页面调机态开）
    bool                                 m_bPreferSetup = false;   // 20261103 ZJH U4：选中时先看调机图
    bool                                 m_bCurrentPinned = false; // 20261103 ZJH U4：眼前是工位钉住的调机图（改了就生效能在它上面重训）
    bool liveRetrainImageOk() const;   // 20261103 ZJH 眼前这张能不能拿来自动重训：训练图，或工位钉住的调机图
    bool                                 m_bTrainFromLive = false;  // 20261026 ZJH P2-t4 评审 I6：这次 train() 是防抖到点发的
    int                                  m_nRecentCount = 0;       // 20261026 ZJH P2-t3 评审 I5：最近生产图张数（选条目 / 重列时问一次，告警用；不在每次重建右栏时开库）
    QTimer                               m_retrainTimer;           // 20261026 ZJH P2-t4：防抖（单发）
    QString                              m_strRetrainKey;          // 20261026 ZJH P2-t4：排着重训的那条（换了条目就不训）
    void scheduleRetrain();                                        // 20261026 ZJH P2-t4：（重新）开始防抖
    void onRetrainTimer();                                         // 20261026 ZJH P2-t4：防抖到点
    // ---- 20261104 ZJH P5-6b 涂抹段（见 setMaskSession）
    bool                                 m_bMaskSession = false;   // 涂抹段开着
    QString                              m_strSessionKey;          // 涂抹段在哪一条上
    bool                                 m_bSessionUncommitted = false;   // 段里有还没正式训的笔
    bool                                 m_bPreviewShown = false;  // m_lastEval 来自预览（线上那份的评估回来就清）
    QTimer                               m_previewTimer;           // 预览的防抖（单发）
    QTimer                               m_commitTimer;            // 停手正式训（单发）
    int                                  m_nCommitIdleMs = kMaskCommitIdleMs;   // 停手多久正式训
    quint64                              m_nMaskSerial = 1;        // 涂抹草稿的序号（每涂 / 撤一笔加一；预览回来对不上就丢）
    int                                  m_nPreviewSeq = 0;        // 预览候选的序号（文件标签 p<序号>-<时刻>）
    std::shared_ptr<CandidateWrite>      m_pPreviewWrite;          // 在写的预览候选
    CandidateBuild                       m_previewBuild;           // 画着的那份预览的候选（换新的 / 段结束时删）
    CandidateBuild                       m_previewEvalBuild;       // 在评的那份
    quint64                              m_nPreviewEvalSerial = 0; // 在评的那份按哪一刻的草稿做的
    bool                                 m_bPreviewEvalStale = false;   // 在评的那份已作废（回来就删：评估还在读它的文件）
    int                                  m_nPreviewToken = 0;      // 在评的预览的请求号（0 = 没在评）
    std::unique_ptr<EvalTarget>          m_pQueuedPreview;         // 作业忙时排着的预览评估
    CandidateBuild                       m_queuedPreviewBuild;     // 排着的那份的候选
    quint64                              m_nQueuedPreviewSerial = 0;   // 排着的那份按哪一刻的草稿做的
    void onMaskDraftChanged(bool bFromUndo = false);   // 涂抹段里草稿变了：排预览；涂了一笔才重新计停手（撤 / 重做只预览，段结束再补训——不截断重做）
    void dropPreviewDisplay();           // 画面上是预览：换回线上那份（没训练过的清掉评估）
    void onPreviewTimer();               // 预览防抖到点
    void startPreview();                 // 写预览候选（IO 线程）
    void onPreviewWritten(const std::shared_ptr<CandidateWrite>& pWrite, quint64 nSerial);   // 预览候选写回来：交评估（忙就排着）
    void startPreviewEval(const EvalTarget& t, const CandidateBuild& build, quint64 nSerial); // 发预览评估
    void discardPreview();               // 预览全收：在写的作废、排着的丢、画着的删；在评的回来再删
    void onCommitTimer();                // 停手到点：正式训一次
    EvalTarget evalTargetFor(const TemplateEntry& e, const QVariantMap& model) const;   // 按某份建模键拼当前图的评估目标（同 startEvalCurrent）
    mutable QString                      m_strRefContourKey;   // 20261026 ZJH P2-t2：参考轮廓缓存的键（节点 + 主干名 + 摘要文件戳）
    mutable QString                      m_strJsonKey;         // 20261026 ZJH P2-t1 评审 M2：训练摘要缓存的键（主干名 + 修改时刻 + 大小）
    mutable QJsonObject                  m_jsonCache;          // 20261026 ZJH 缓存的训练摘要
    QString currentStem() const;                               // 20261026 ZJH 线上这份模型的资产主干名（规则同算子 assetStem；没有空串）
    mutable QVector<abi::OverlayItem>    m_vecRefContours;     // 20261026 ZJH P2-t2：缓存的参考轮廓
    int                                  m_nEvalToken = 0;   // 评估请求号（回来的不是最新那次就丢）
    int                                  m_nGeneration = 0;  // 20261011 ZJH Q2c 评审 F1：方案代号（reset 加一；在途回测 / 撤回回来时对不上就作废）
    int                                  m_nRevertToken = 0;  // 撤回那次评估的请求号
    bool                                 m_bEvalPending = false;   // 作业忙时欠着一次评估
    bool                                 m_bTestGrabbing = false;  // 20261106 ZJH 现场简化 P4：「测试」在拍
    bool                                 m_bTestReport = false;    // 20261106 ZJH 现场简化 P4：下一次评估回来要在提示行说结果（「测试」发的）
    QString                              m_strTestKey;             // 20261106 ZJH 「测试」对着哪一条（拍回来条目换了就不用）
    void finishTestGrab(const abi::FramePtr& pFrame, const QString& strMsg);   // 20261106 ZJH 「测试」拍回来了：换图、评估
    void reportTest(const EvalOutcome& o);              // 20261106 ZJH 「测试」那次评估回来：提示行说结果
    std::unique_ptr<EvalTarget>          m_pLastEvalTarget;         // 20261102 ZJH 第 1 刀 A5：最近一次发出的线上评估目标（全角度再找一次照它改角度窗；空 = 没记过）
    int                                  m_nWideToken = 0;          // 20261102 ZJH 第 1 刀 A5：全角度那一次的请求号（0 = 没在跑）
    bool                                 m_bWideWanted = false;     // 20261102 ZJH 第 1 刀 A5：刚回来的那次要补全角度（等排着的作业开完再发）
    int                                  m_nEvalNum = 1;            // 20261111 ZJH 最近一次评估发出时节点的查找个数（回来时按它判「找到几个」，期间用户改了也不串）
    int                                  m_nMultiToken = 0;         // 20261106 ZJH 现场简化 P1b：多找那一次的请求号（0 = 没在跑）
    bool                                 m_bMultiWanted = false;    // 20261106 ZJH 现场简化 P1b：刚回来的那次要多找一次（等排着的作业开完再发）
    Pending                              m_pending;       // 在途训练
    PendingRevert                        m_revert;        // 在途撤回
    // 20261011 ZJH 作业正在评估当前图时，训练 / 撤回先排着（评估一回来就开跑），不拿「作业忙」拒用户
    std::unique_ptr<BacktestRequest>     m_pQueuedBacktest;   // 排着的回测
    std::unique_ptr<EvalTarget>          m_pQueuedRevert;     // 排着的撤回评估
    HalconCpp::HImage                    m_hoRevertImage;     // 撤回评估用的训练图
    int                                  m_nProgressDone = 0;    // 回测进度：已做
    int                                  m_nProgressTotal = 0;   // 回测进度：总数
    int                                  m_nSaving = 0;          // 20261015 ZJH Q12c-T5 在写的「存进训练文件夹」件数
    int                                  m_nTestWriteDelayMs = 0;   // 20261015 ZJH 用例：写的那一段多睡
    bool                                 m_bTestWriteDelayIgnoresCancel = false;   // 20261015 ZJH 用例：多睡时不看取消
    TestWriteFault                       m_eTestWriteFault = TestWriteFault::None;  // 20261015 ZJH 用例：写候选失败 / 抛异常
    std::unique_ptr<CavitySession>       m_pCavity;              // 20261111 ZJH S2：穴位会话（构造里建；析构时执行器等工作线程收尾）
    std::unique_ptr<TemplateExtras>      m_pExtras;              // 20261111 ZJH S3：「更多」会话（构造里建）
    std::function<QString()>             m_fnContextStation;     // 20261111 ZJH S3 修：工作台此刻的工位（空 = 不限），训练前比对（见 setContextStationFn）
    std::function<QStringList(const QString&, const QString&)> m_fnSharedHistory;   // 20261112 ZJH 遗留修 1：谁共用这份版本记录（见 setSharedHistoryFn）
    // 20261112 ZJH 遗留修 3：旧版本清单坏了时「新增模板」的自救——第一次点说明原因并进待确认，10 秒内对同一条再点一次：把坏清单改名收到一边（不删）后继续
    QString       m_strRepairArmedKey;   // 待确认的条目键（空 = 没有）
    QElapsedTimer m_repairArmedAt;       // 进待确认的时刻
    QString                              m_strGeneratedNote;     // 20261111 ZJH S3 修：合成 / 装入的图在版本说明里的中文说法（标准形状图 / 模板包参考图）
    // 20261111 ZJH S3 修（评审 S7③）：灰度 / 形变匹配的训练摘要（参考点方言）的缓存——效果条信息行补「模型区 W×H · 参考点」用
    mutable QString                      m_strOtherJsonKey;
    mutable QJsonObject                  m_jsonOtherCache;
    // 20261111 ZJH S3 修（评审 I6）：改名 / 撤销 / 重做把一条的键 strFrom 换成 strTo：草稿、回测未过标记、防抖重训目标、涂抹会话键、选中、清单状态字缓存各自迁过去
    void migrateEntryKey(const QString& strFrom, const QString& strTo);
    // 20261111 ZJH S3 修：改名对应的版本库迁移（旧文件键 → 新文件键，条目键一起改）；撤销 / 重做时两头对调再调一次。失败交回假并说原因
    bool migrateVersions(const TemplateEntry& eFrom, const TemplateEntry& eTo, QString* pErr);
    HalconCpp::HImage                    m_hoGenerated;          // 20261111 ZJH S3：标准形状合成的那张图（来源「标准形状图」读它；换条目 / 换方案清掉）
    QString                              m_strGeneratedLabel;    // 20261111 ZJH S3：那张图的说法
    quint64                              m_nImageSerial = 0;     // 20261111 ZJH S3：图换代号（loadImage / 测试拍回 / reset 各加一）
    BackgroundIo                         m_io;                   // 20261015 ZJH Q12c-T5 写候选 / 存图的 IO 线程（最后声明 = 最先析构；析构里也先显式停）
};

}   // namespace quartz::ui
