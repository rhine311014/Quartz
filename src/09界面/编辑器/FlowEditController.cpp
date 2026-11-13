#include "FlowEditController.h"
#include "CalibSet.h"   // 20261111 ZJH P4：calibCameraKeyOf（选中工具量的是哪台相机）
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气
#include "AsmSlots.h"   // 20261011 ZJH Q2a-T11 装配的位置工位 / 记录工位：固定节点与卡槽区节点加结构锁
#include "AsmMarkChain.h"   // 20261109 ZJH 对位 Mark 工具链：链的增删与取数（纯逻辑）
#include "CpkQuickAdd.h"    // 20261110 ZJH P3：读数右键「加入 CPK 统计」的状态
#include <QInputDialog>   // 20261011 ZJH Q2d-T10：改群组名
#include <QSet>   // 20260926 ZJH B5 后半：这一轮结果里有的图键
#include <chrono>   // 20261111 ZJH 目录缓存的单调钟（secondaryNowMs）
#include <QPair>  // 20261102 ZJH 改名搬键、触发来源两处的成对记录（原来经头文件间接带进来）
#include "ResultTable.h"   // 20261104 ZJH P2b：keyOf（读数小签点了换预览图，图键拼法与 nodeImageViews 同一处）

#include "RecipeManager.h"
#include "RecipeDoc.h"   // 20260922 ZJH 存盘要认配方，见 saveSolutionFile   // 20260922 ZJH vision::solutionSavePath
#include "PermGuard.h"   // 20260925 ZJH A2：应用拓扑前核「编辑流程」能力
#include "AppMode.h"            // 20261026 ZJH P2-c3：生产态改相机不登记撤销
#include "SourceCameraPanel.h"  // 20261026 ZJH P2-c3：「图像源」页的相机区
#include "SamplePanel.h"        // 20261027 ZJH A3-a3b：「样本」页
#include "SampleLibrary.h"      // 20261027 ZJH A3-a3b：样本库
#include "BatchRunner.h"        // 20261027 ZJH A3-a3b：从生产里挑图
#include "SampleCrop.h"         // 20261027 ZJH A3：从试跑结果裁「送进模型的那张图」（不靠工具交出裁图）
#include "TrainRunner.h"        // 20261027 ZJH A4：送去训练
#include "TrainJob.h"           // 20261027 ZJH A4：作业记录、交付包核对
#include <QDirIterator>         // 20261027 ZJH A4：拷交付包目录
#include "TreeNoFollow.h"       // 20261031 ZJH 审核 P3e：删拷了一半 / 换不上的模型目录不钻联接点（removeTreeNoFollow，00工程底座）
#include "Audit.h"              // 20261027 ZJH A3-a3b：加样本记审计
#include <QDesktopServices>     // 20261027 ZJH A3-a3b：打开样本文件夹
#include <QUrl>
#include "StationFrameSource.h"  // 20261026 ZJH P2-c3：stationTriggerCameras（页上列哪几台相机）
#include "NewSolution.h"         // 20261103 ZJH cleanCameraNames / nextFreeName：改工位相机表、新相机起名
#include "Station.h"             // 20261103 ZJH isAssemblyStation / assemblyOwnerOf：对位工位的相机不在图像源页改
#include "ScopedAuditActor.h"   // 20260927 ZJH ③ P3：系统复位「试跑真发」时审计记在「系统」名下
#include "Audit.h"              // 20260927 ZJH ③ P3：开关的开 / 关留痕；派工时抄操作人
#include <QElapsedTimer>        // 20260927 ZJH ③ P3：退出前等在途真发做完
#include <QThread>              // 20260927 ZJH ③ P3：同上（事件循环已停，只能睡着等）
#include "EditorKeys.h"  // 20260925 ZJH A4：快捷键的唯一出处
#include "PendingEdit.h"   // 20260925 ZJH P1 复查 R4：快捷键试跑前先提交输入框
#include "RunSummary.h"    // 20260925 ZJH A6：流程清单底部的本地试跑合计
#include "FieldPicker.h"   // 20260925 ZJH B2：scalarPreview
#include "FieldPickerDialog.h"   // 20261111 ZJH S1：规则表「插入字段…」的选字段窗（pickNodeRef）
#include "RulesPage.h"           // 20261111 ZJH S1：计算工具的规则表（节点设置窗口退役，搬进工作区）
#include <QScrollArea>          // 20261111 ZJH S1：规则表放在滚动区里（窄 / 矮工作区里内部滚动，不撑窗口）
#include <QScopedValueRollback>   // 20261111 ZJH S1：写回守卫标志的作用域还原
#include "NodeResultView.h"   // 20260925 ZJH B2：右栏「结果」页
#include "NodeRefs.h"         // 20260926 ZJH P3 复查 R14：改名钩子换试跑表前缀用 renamedResultKey
#include <QTabWidget>
#include "AppSettings.h"   // 20260925 ZJH A8：改参自动重跑与节点设置窗口共用「改参自动运行」开关
#include <QTimer>          // 20260925 ZJH A8：改参自动重跑的去抖
#include <QApplication>  // 20260925 ZJH A4：保存前让正在输入的编辑框先提交（focusWidget）
#include <QPointer>
#include <functional>
#include "ToolPicker.h"    // 20260914 ZJH M1-T3：按目的选工具的对话框
#include "ToolCatalog.h"   // 20260914 ZJH 加节点时的中文名来源，与拖放路径同一出处
#include "ToolWizard.h"    // 20260916 ZJH M8-T5：目的 → 骨架链
#include "FlowGroups.h"    // 20261011 ZJH Q2d-T10：群组规则
#include "ExposePage.h"   // 20261015 ZJH Q13c-T4：「配方参数和结果」页
#include "I18n.h"         // 20261015 ZJH Q13c-T3：trTool / trToolField（开放项的缺省名字按界面语言）
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T3：开放标记的读写、核对、起名、分位号、抄值
#include "FlowCommands.h"  // 20260916 ZJH M8-T5；20260927 ZJH P4 起骨架连线改走画布 connectWithBind，这里只剩 LiveParamsCommand
#include "ImageBinding.h"      // 20261011 ZJH Q2b-T3：imageInputIsMultiKey / effectiveImageFrom（工作区改接输入图）
#include "ToolConnect.h"       // 20261011 ZJH Q2b-T3：插入计划、连接候选、引用值改写、断开后边的去留
#include "ToolFlowGeometry.h"  // 20261011 ZJH Q2b-T3：连线分类（删触发连接只删不带数据的边）
#include "ToolFlowView.h"      // 20261011 ZJH Q2b-T4：工具流程视图
#include "ToolWorkspace.h"     // 20261011 ZJH Q2b-T5：工具工作区
#include "SideParamPanel.h"    // 20261104 ZJH P2a：整页右栏上块的参数面板
#include <QLabel>              // 20261011 ZJH Q2b-T6：「图像源」页
#include "ToolWorkspaceRows.h"  // 20261011 ZJH Q2b-T5：工作区显示模型
#include "CaliperWaveText.h"    // 20261104 ZJH P3c：卡尺波形标题行与图下读数说明的拼法
#include "UndoSession.h"       // 20261025 ZJH P2-b：方案会话的撤销栈
#include "RecipeDiff.h"    // 20260926 ZJH D1-A2：paramPushable——粘贴参数到已应用节点时哪些键能搬

#include "EditorToolBar.h"
#include "FlowCanvas.h"
#include "HalconView.h"
#include "TouchSample.h"   // 20261012 ZJH Q5 easyTouch：取样与一键调优的算法
#include "RoiBase.h"       // 20261026 ZJH P2-d2：画框 / 摆柄按定位基准换算（roiFromBase / roiToBase）
#include "BaseTransform.h"  // 20261012 ZJH Q5 评审 A-5：试跑记下的基准六元组 → 矩阵
#include "CheckItem.h"     // 20261012 ZJH Q5 评审 A-5：abi::kFieldBase（谁发基准）
#include <algorithm>       // 20261012 ZJH Q5：std::clamp（拾取半径按缩放换算）
#include <cmath>           // 20261012 ZJH Q5：std::hypot（单击与悬停是不是同一处）
#include <QScopeGuard>     // 20261104 ZJH P3a：refreshWorkspace 进出层数
#include <limits>          // 20261101 ZJH F2：没试跑过的值当 NaN
#include "PlcDialogs.h"    // 20261101 ZJH P2-2：「新建 PLC 通道」对话框（钩子没接时真弹）
#include "Clock.h"         // 20261102 ZJH 钉图 P1：foundation::nowUs（盘上读的调机图盖采集时刻）
#include <HalconCpp.h>     // 20261102 ZJH 钉图 P1：帧深拷贝、转灰度、存资产图
#include <QDateTime>       // 20261102 ZJH 钉图 P1：资产文件名里的时刻、各钉各的缓存键（文件修改时刻）
#include <QDir>            // 20261102 ZJH 钉图 P1：调机图路径是不是相对（配方资产）
#include <QFile>           // 20261102 ZJH 钉图 P1：资产文件撞名、没写进参数时删掉
#include <QTime>           // 20261102 ZJH 钉图 P1：芯片上相机帧的时刻
#include <QJsonDocument>   // 20261102 ZJH 钉图 P2：节点参数拼进「结果来历」（紧凑 JSON）
#include "ToolStatus.h"    // 20261102 ZJH 钉图 P2：自动重算红字里算子没留原因时退回状态名（abi::toolStatusName）
#include "FramePick.h"     // 20261111 ZJH 评审①：「用最新一帧」按第一路相机从这一组帧里挑那台的（abi::frameOfCamera，与图像源算子同一个挑法）
// 20260909 ZJH U1-d Task 5：本地试跑提示区的三段文案逻辑（isNodeAbnormal / firstAbnormalText / localRunHint）
// 原本是本文件匿名命名空间里的文件静态函数，现整段搬到 07适配层/LocalRunHint.h/.cpp——Task 5 的独立节点设置
// 窗口要在自己的提示行里报同一件事，简报要求"与编辑器同口径"，靠复制维持同口径迟早分叉成两句话。
// （20261111 ZJH S5：节点设置窗口已撤，这份文案现在只有编辑器 / 图集批跑等主界面一侧在用，搬到适配层的分层照旧）
// 搬运逐字，本文件下面 onLocalRunFinished 里的调用点一个字都没改
#include "LocalRunHint.h"
#include "Logger.h"
// 20260909 ZJH U1-d Task 6：原本这里 include "NodeSetupController.h" 与 "PreviewStripSetupView.h"——Task 4 把
// 训练链/掩模-负区域会话/检视/ROI 收放搬进控制器之后，编辑器仍是它的宿主。本任务把宿主换成独立的
// NodeSetupWindow，编辑器改成只 emit nodeSetupRequested（设计 §5.3），两个头文件在本文件里再无使用点，删除。
// 两个类本身没有被删，只是不再由本窗口构造（20261111 ZJH S5 评审 S3：说的是 09-09 的过渡状态——09-30 起本类又持有它们，窗口已于 S5 整窗撤除；FlowEditController.h 里有现行说明）
// 20260930 ZJH 用户 09-30「在图上编辑不再弹出这个框」：ROI 框选回到本类的预览条上，两个头文件加回来（只用 ROI 这一条链）
#include "NodeSetupController.h"
#include "PreviewStripSetupView.h"
#include "ModelSetup.h"         // 20260930 ZJH 双击卡片：needsModeling / keyRefImage / keyModelRoi（没建过模就直接拖模型框）
#include "TrainKinds.h"         // 20261011 ZJH Q2c-T10：训练统一入口的路由判定（训练方式、模板页工具、框选条过滤）
#include "EditorStationList.h"  // 20261007 ZJH P1-收尾 B7：工位下拉随方案刷新的纯逻辑
#include "TemplateList.h"       // 20260930 ZJH 主界面改模板：多模板认目标 + 镜像回清单
#include "RegionEditSession.h"  // 20260930 ZJH 主界面掩模 / 负区域会话的种类
#include "PropertyModel.h"   // 20260930 ZJH 框选条要列出节点的 Roi 参数（面板不对外借模型，现建一份；原同 NodeSetupWindow::runAction，S5 窗口已撤）
#include "Paths.h"
#include "PreviewStrip.h"
#include "PropertyPanel.h"
#include "Theme.h"
#include "ToolBox.h"
#include "UiMetrics.h"      // 20261028 ZJH P3-gi 评审 1：「图像源」说明的边距取刻度令牌（与下面相机区对齐）
#include "ThemedWidgets.h"  // 20261103 ZJH S1a：「图像源」说明收进 ⓘ（InfoTip）
#include <QHBoxLayout>      // 20261103 ZJH S1a：说明那一行（摘要 + ⓘ）
#include "FlowListRows.h"   // 20260914 ZJH M1-T7c：向导视图的行表（纯函数）
#include "TriggerModeText.h"   // 20261103 ZJH U5：图像源页改触发的步名（触发方式的中文同顶栏 / 设备页）
// 20260909 ZJH U1-d Task 3：原本这里 include "TriggerModeText.h"，唯一的使用点是旧 onTrialRunClicked 里
// 「%1模式下画面即实时，不需要试跑」那句提示。试跑改成本地执行、不再挑触发模式之后没有第二个使用点，一并删掉
// 20260909 ZJH U1-d Task 4：Overlay.h / QJsonDocument / QJsonObject / QFile / <algorithm> 一并删除——它们的
// 唯一使用点（检视叠加、读 .model.json、读区域文件、算候选图形半径）都随四条链搬去 NodeSetupController.cpp 了

#include <QCloseEvent>
#include <QMessageBox>
#include "NodeRefCheck.h"   // 20260927 ZJH ②：应用前引用体检确认
#include <QShortcut>    // 20260914 ZJH M1-T7：Ctrl+Z/Y/S/A
#include <QUndoStack>   // 20260914 ZJH M1-T7：撤销/重做
#include <QFileDialog>   // 20260908 ZJH 图像源「浏览…」：由用户在系统文件框里挑图片
#include <QFileInfo>
#include "PathExpand.h"  // 20260908 ZJH 文件框起始目录用当前 imageFile 展开 ${VAR} 后的所在目录
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>
#include <QWidget>

namespace quartz::ui {

// 20261027 ZJH A3（评审 I2 / I3）：在挑的那一批——开始时记下工位 / 节点 / 配方 / 取图参数 / 样本库（逐张与完成时核对：中途换配方、
// 改工位名、删工位就整批作废），逐张当场落盘的结果（批跑器与本类都不留像素）
namespace {
// 20261027 ZJH A3 评审二：给 AI 工具供图的那个图像源——输入图键「节点.image」的节点是图像源就是它，否则取流程里第一个图像源
const vision::FlowNode* sampleImageSourceOf(const vision::Flow& flow, const QString& strImageFrom) {
    // 20261031 ZJH 输入图键「节点.image」里的节点
    const vision::FlowNode* pFrom = flow.node(strImageFrom.section(QLatin1Char('.'), 0, 0));
    if (pFrom && pFrom->strType == QLatin1String("ImageSource")) return pFrom;   // 20261027 ZJH 直接接在图像源上
    // 20261031 ZJH 否则找流程里第一个图像源
    for (const vision::FlowNode& n : flow.nodes) {
        if (n.strType == QLatin1String("ImageSource")) return &n;   // 20261027 ZJH 第一个图像源
    }
    return nullptr;   // 20261027 ZJH 没有图像源
}

// 20261027 ZJH A4：整个目录拷过去（只拷普通文件，子目录照建；不跟符号链接）；目标是新建的
bool copyDirTree(const QString& strFrom, const QString& strTo, QString* pWhy) {
    if (!QDir().mkpath(strTo)) {  // 20261031 ZJH 先建目标目录，建不了就失败
        if (pWhy) *pWhy = strTo;  // 20261031 ZJH 原因：建不了的目标路径
        return false;   // 20261027 ZJH 建不了目标
    }
    const QDir dFrom(strFrom);    // 20261031 ZJH 源目录，用来算相对路径
    // 20261031 ZJH 递归遍历源目录下的普通文件（含隐藏，不跟符号链接）
    QDirIterator it(strFrom, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
    // 20261031 ZJH 逐个文件拷过去
    while (it.hasNext()) {
        const QString strSrc = it.next();  // 20261031 ZJH 下一个源文件
        const QString strDst = strTo + QLatin1Char('/') + dFrom.relativeFilePath(strSrc);  // 20261031 ZJH 目标路径：目标根加相对路径
        // 20261031 ZJH 建好所在子目录再拷，任一步失败就停
        if (!QDir().mkpath(QFileInfo(strDst).absolutePath()) || !QFile::copy(strSrc, strDst)) {
            if (pWhy) *pWhy = strDst;      // 20261031 ZJH 原因：拷不过去的那个目标
            return false;   // 20261027 ZJH 拷不过去（盘满、占用）
        }
    }
    return true;   // 20261027 ZJH 拷完了
}

// 20261027 ZJH A3 评审二：这一轮第一个没跑成的节点的原因（「节点：原因」；都跑成了 = 空）
QString firstNodeFailure(const vision::RunReport& report) {
    // 20261031 ZJH 逐个看这一轮的节点报告
    for (const vision::NodeReport& n : report.nodes) {
        // 20261031 ZJH OK、没找到、跳过都算能用的结论
        const bool bUsable = n.status == abi::ToolStatus::Ok || n.status == abi::ToolStatus::NotFound || n.status == abi::ToolStatus::Skipped;
        // 20261031 ZJH 第一个没跑成且有报错的：返回「节点：原因」
        if (!bUsable && !n.strErr.isEmpty()) return FlowEditController::tr("%1：%2").arg(n.strName, n.strErr);
    }
    return QString();  // 20261031 ZJH 都跑成了：返回空
}
}   // namespace

// 20261031 ZJH 一次从生产里挑样本的批状态
struct FlowEditController::SamplePick {
    QString          strStation;   // 工位
    QString          strNode;      // 节点（方案名）
    QString          strRecipe;    // 配方名
    bool             bOk = true;   // 挑 OK 还是 NG
    SampleCropParams crop;         // 取图参数（开始时的）
    SampleLibrary    lib;          // 样本库（开始时读一次，逐张加；目录 = 开始时的）
    QStringList      lstNew;       // 这一批写下的图
    QStringList      lstFailed;    // 写不进去的原因
    int              nSkipped = 0;  // 开始前筛掉的（已在库里 / 批内重复 / 文件没了）
    QString          strMissWhy;   // 第一张取不到图的原因
    QString          strDrift;     // 非空 = 中途变了（或提交时没了调机态 / 权限），整批作废
    explicit SamplePick(const QString& strDir) : lib(strDir) {}  // 20261031 ZJH 构造：样本库指向这个目录
};

namespace {
// 20261026 ZJH 评审：来回换算的舍入（像素，远小于界面显示的位数）
constexpr double kRoiSameTol = 1e-6;
// 20261026 ZJH P2-d2：两个框的各个数值键相差都在 dTol 以内（来回换算只差舍入）——一样就不写
bool sameRoiValue(const QVariantMap& a, const QVariantMap& b, double dTol) {
    if (a.size() != b.size()) return false;   // 20261026 ZJH 键数不同（形状变了）
    // 20261031 ZJH 逐个键比较
    for (auto it = b.cbegin(); it != b.cend(); ++it) {
        if (!a.contains(it.key())) return false;   // 20261026 ZJH 少了键
        const QVariant& va = a.value(it.key());     // 20261026 ZJH 原来的值
        bool bNumA = false, bNumB = false;          // 20261026 ZJH 是不是数
        const double dA = va.toDouble(&bNumA);      // 20261031 ZJH 原来的值转成数
        const double dB = it.value().toDouble(&bNumB);    // 20261031 ZJH 新值转成数
        // 20261031 ZJH 两边都是数：按容差比
        if (bNumA && bNumB) {
            if (std::abs(dA - dB) > dTol) return false;   // 20261026 ZJH 数值差得多
        } else if (va != it.value()) {                    // 20261031 ZJH 不是数：直接比值
            return false;   // 20261026 ZJH 别的（字符串等）不同
        }
    }
    return true;   // 20261026 ZJH 一样
}

// 20261112 ZJH 评审 B1：图像源「来源」键规整——只有 file / folder 读盘，别的（缺键、空串、拼错）一律按 camera（同 frameSourceOf 的判法）。
// 新建工位的图像源参数整个留空，Solution::setParam 里的 validate 会把缺的键补成缺省值 camera：拿原样字符串做签名 / 比较会在第一次写参数时凭空「变了」
QString normalizedSourceKind(const QString& strKind) {
    return (strKind == QLatin1String("file") || strKind == QLatin1String("folder")) ? strKind : QStringLiteral("camera");   // 20261112 ZJH file / folder 原样，其余按 camera
}
}   // namespace

// 20261031 ZJH 构造：建版面、接全部信号、装计时器与快捷键，最后填工位下拉触发第一次载入
FlowEditController::FlowEditController(vision::Solution& solution, const vision::ToolRegistry& registry,
                            const QString& strSolutionPath, QWidget* pParent)
    : QWidget(pParent), m_solution(solution), m_registry(registry), m_strSolutionPath(strSolutionPath) {
    // 20260922 ZJH 窗口收敛第③步：原先这里还有 setWindowTitle 与 resize(1500,900)——
    // 本类已不是窗口（部件交给运行画面的调机态摆），标题栏与窗口尺寸都不再有落点，删掉。
    // 版面尺寸那件事转由 RunWindow 的 12×8 网格决定，下面分割器那几行 setSizes 只在
    // "没被接管"的退化路径上还有意义
    // 20260907 ZJH 关闭 = 隐藏（简报 Step 6）：main.cpp 把本窗口当单例持有，用户每次点「编辑流程」都回到
    // 同一个对象。WA_DeleteOnClose 本来就默认为假，这里显式写出来是为了让"关窗不会析构本对象"成为一条
    // 读代码时看得见的约定——closeEvent 里丢弃草稿后重载、保存方案那些收尾动作全都建立在"对象还活着"之上
    setAttribute(Qt::WA_DeleteOnClose, false);

    // ============================================================================
    // E1 版面（简报 Step 1）：顶栏 EditorToolBar（固定高 44，与运行画面 TopBar 同高）+
    // 水平分割器{ ToolBox | 竖向分割器{ FlowCanvas | PreviewStrip } | PropertyPanel }。
    // 与 RunWindow 一样用"中央部件 + QVBoxLayout"而不是 QMainWindow::setMenuWidget()：两个窗口的顶栏
    // 摆法保持同一种，将来调高度/间距只需看一处；menuWidget 还会被 QMainWindow 当菜单区特殊对待
    // （与 dock / 工具条区互相影响），这里不需要那些行为
    // ============================================================================

    m_pToolBar = new EditorToolBar(this);
    m_pToolBar->setFixedHeight(44);   // 20260907 ZJH 同 RunWindow：控件自己不设高度，固定高由窗口按版面表钉死

    m_pToolBox = new ToolBox(this);     // 20261031 ZJH 左栏工具箱
    m_pToolBox->setMinimumWidth(160);   // 20260907 ZJH 简报硬指标：工具箱最小 160（再窄类别名 + 中文工具名就要截断）
    // 20260914 ZJH M1-T7c：向导视图放工具箱底下——左栏上半"有哪些工具可加"、下半"流程里已经有哪些、跑得怎么样"，
    // 两件事都是"看名单"，同一列上下相邻；中间那张画布一个像素都没让出去
    m_pFlowList = new FlowListView(this);

    m_pCanvas  = new FlowCanvas(this);  // 20261031 ZJH 节点画布
    m_pPreview = new PreviewStrip(this);  // 20261031 ZJH 画布下面的预览条
    m_pPreview->installEventFilter(this);   // 20261102 ZJH 钉图 P3：盯它露面（切进调机时补跑，见 eventFilter）
    // 20260907 ZJH 属性面板**不调** setReadOnly(true)：PropertyPanel 缺省即可编辑（见其头文件 m_bReadOnly 处
    // 注释"缺省可编辑…只读是显式选择"）。运行画面那一份是只读的，编辑器这一份是唯一能改配方的地方
    m_pProps = new PropertyPanel(m_solution, m_registry, this);
    // 20260927 ZJH ②：面板在方案名空间里体检；引用了编辑器里改名 / 新拖、还没应用的名字时要说「还没应用」，不能只说「不在流程里」
    m_pProps->setDraftNameProbe([this](const QString& strStation, const QString& strName) {
        // 20261031 ZJH 是当前工位且草稿里有这个名字
        return strStation == m_strStation && m_model.flow().node(strName) != nullptr;
    });
    // 20260925 ZJH B2：「选…」的值取上一次本地试跑。
    // 20260925 ZJH P3 复查 R7：上游候选**不再**按草稿算——面板写的是正在跑的方案（setParam 当场热更新），
    // 候选却来自草稿，就能选到一个只在草稿里、还没应用的节点：产线判定引用一个不存在的节点，应用之前每件都判 NG。
    // 不注入流程提供者，面板退回用方案现行流程（候选与写入同一个命名空间）；代价：刚连还没应用的线不算上游
    // 20260926 ZJH P3 复查 R11：候选按方案名列（R7 改的），试跑值表按草稿名存——改过名的节点先换成草稿名再查
    m_pProps->setFieldValueProvider([this](const QString& strKey) {
        // 20261031 ZJH 键里最后一个点的位置：前面是节点名，后面是字段
        const qsizetype nDot = strKey.lastIndexOf(QLatin1Char('.'));
        // 20261031 ZJH 节点名换成草稿名再拼回字段
        const QString strCur = nDot > 0 ? m_model.curNameOf(strKey.left(nDot)) + strKey.mid(nDot) : strKey;
        return scalarPreview(m_mapLastScalars.value(strCur));  // 20261031 ZJH 取这一轮试跑的值，转成预览文字
    });
    // 20260925 ZJH B2 第三段：右栏包成「参数｜结果」两页。「结果」列选中节点的全部输出与上一次试跑值——
    // 用「选…」引用它之前先看一眼它都产出了什么
    m_pResult = new NodeResultView(this);
    m_pPropsTabs = new QTabWidget(this);  // 20261031 ZJH 右栏页签容器：参数与结果
    m_pPropsTabs->addTab(m_pProps, tr("参数"));   // 20261102 ZJH 「参数」页签直接就是属性面板
    m_pPropsTabs->addTab(m_pResult, tr("结果"));  // 20261031 ZJH 「结果」页签

    m_pMidSplit = new QSplitter(Qt::Vertical, this);  // 20261031 ZJH 中列竖向分割器：画布在上、预览条在下
    m_pMidSplit->addWidget(m_pCanvas);                // 20261031 ZJH 上：画布
    m_pMidSplit->addWidget(m_pPreview);     // 20261031 ZJH 下：预览条
    m_pMidSplit->setSizes({520, 220});      // 简报硬指标：画布 520 / 预览 220
    m_pMidSplit->setStretchFactor(0, 1);     // 窗口拉高时多出来的高度全给画布——预览条是"看一眼"的辅助区，节点越多越需要画布
    m_pMidSplit->setStretchFactor(1, 0);     // 20261031 ZJH 预览条不吃增减
    // 20260908 ZJH 用户实测：拖预览分割条，画面留一排「预览/冻结」重影 + 白块。根因是预览条里嵌的是原生 HALCON
    // 窗口（HalconView 设了 WA_PaintOnScreen，不进 Qt 合成栈），而 QSplitter 默认"拖动即时重排"（opaque），拖动
    // 途中原生窗口与它上沿那条标题被反复搬位却擦不干净。关掉即时重排：拖动时只画一条橡皮筋，松手才真正重排+重绘，
    // 原生窗口就不会在拖动途中留下轨迹。横向主分割条同理（它也会改变中列里那个原生视图的宽度），一并关
    // 20260907 ZJH 简报硬指标：画布不可被拖到 0 高。分割器默认允许把任意一块拖没，画布一旦拖没，两侧内容
    // 顶到一起就再没有可抓的边界能把它拉回来（同 RunWindow 对图像区 setCollapsible(1,false) 的既有理由）。
    // 预览条保持可折叠：它折没了还能从画布那一侧的手柄拖回来，而且"暂时不想看预览"是合理诉求
    m_pMidSplit->setCollapsible(0, false);
    m_pMidSplit->setCollapsible(1, false);   // 20260908 ZJH 预览条同样不许折叠到 0 高：里面是原生 HALCON 窗口，0 高既没意义又给 SetWindowExtents 喂非法尺寸（用户实测 #5154），与 RunWindow 图像区 setCollapsible(1,false) 同款

    auto* pMainSplit = new QSplitter(Qt::Horizontal, this);  // 20261031 ZJH 横向主分割器：左栏、中列、右栏
    // 20260930 ZJH 调机界面改版：留成员（原先是局部变量）——setPanelsDetached(false) 要把清单从页签里放回这里
    m_pLeftSplit = new QSplitter(Qt::Vertical, this);   // 20260914 ZJH M1-T7c：{ 工具箱 | 向导视图 }
    m_pLeftSplit->addWidget(m_pToolBox);                // 20261031 ZJH 上：工具箱
    m_pLeftSplit->addWidget(m_pFlowList);               // 20261031 ZJH 下：流程清单
    m_pLeftSplit->setSizes({420, 320});                 // 20261031 ZJH 初始份额
    m_pLeftSplit->setOpaqueResize(false);               // 20261031 ZJH 拖动时只画橡皮筋，松手才重排
    pMainSplit->addWidget(m_pLeftSplit);                // 20261031 ZJH 左栏
    pMainSplit->addWidget(m_pMidSplit);                 // 20261031 ZJH 中列
    // 20260925 ZJH B2：放的是「参数｜结果」页签容器——直接放 m_pProps 会把它从页签里抢出来，「参数」页就没了
    pMainSplit->addWidget(m_pPropsTabs);
    // 20260907 ZJH 三份合计 200+940+360 = 1500，与上面 resize(1500,900) 的宽度严丝合缝——不留超出量让分割器
    // 自己去压缩某一栏（RunWindow 评审修复轮 1 M1 就是被这个坑住的：合计超过窗口宽，右栏被压到放不下内容）
    pMainSplit->setSizes({200, 940, 360});
    pMainSplit->setStretchFactor(0, 0);   // 工具箱：内容驱动宽度，窗口变宽不该跟着变
    pMainSplit->setStretchFactor(1, 1);   // 中列：唯一"越大越有用"的区域，吃掉全部增减
    pMainSplit->setStretchFactor(2, 0);   // 属性面板：同工具箱
    m_pMidSplit->setOpaqueResize(false);   // 20260908 ZJH 见上：原生 HALCON 窗口 + 即时重排 = 拖动残留
    pMainSplit->setOpaqueResize(false);    // 20261031 ZJH 拖动时只画橡皮筋，松手才重排
    pMainSplit->setCollapsible(1, false);  // 20261031 ZJH 中列不许折没

    // 20260922 ZJH 窗口收敛第③步：不再有"中央部件"这个概念（本类已不是 QMainWindow），
    // 直接把版面摆在自己身上。这份版面**只在没被 RunWindow 接管时才看得见**——
    // 接管之后六个部件全被 reparent 走，这里剩下的是一个空布局，不占地方也不显示
    auto* pMainLayout = new QVBoxLayout(this);
    pMainLayout->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 版面贴边，不留外边距
    pMainLayout->setSpacing(0);                   // 20261031 ZJH 各块之间不留空隙
    pMainLayout->addWidget(m_pToolBar, 0);        // 20261031 ZJH 顶栏在上，不吃增减
    pMainLayout->addWidget(pMainSplit, 1);        // 20261031 ZJH 主分割器吃掉其余高度

    // 20260907 ZJH 画布认草稿模型：setModel 内部会 rebuildScene() 一次（此刻模型还是空的，画个空场景），
    // 真正的内容要等下面 setStations 触发的第一次 loadStation
    m_pCanvas->setRegistry(&m_registry);   // 20260918 ZJH P1「连线即数据」：连线时要查"谁吃图、谁出图"；必须排在 setModel 之前（它会 rebuildScene）
    m_pCanvas->setModel(&m_model);         // 20261031 ZJH 画布认草稿模型，并画一次空场景

    // 20260907 ZJH 评审修复轮 1（M3）：把方案名填进工具栏的 chip。Task 4 摆出了这颗 chip 却没有 setter，
    // 于是它一直显示占位的「方案 —」；窗口标题虽然也带方案名，但顶栏一眼扫过去看到的是 chip
    m_pToolBar->setSolutionName(m_solution.strName);

    // ============================================================================
    // 连接：全部排在下面 setStations() 之前——setStations 对非空工位表会同步补发一次 stationChanged(首项)，
    // 那一条要能被 onStationChanged 接住，窗口才算从"刚构造完"就处在正确的初始态（同 RunWindow 构造函数
    // 里对 RailBar::setStations 的既有处理）
    // ============================================================================
    connect(m_pToolBar, &EditorToolBar::stationChanged,  this, &FlowEditController::onStationChanged);
    // 20261004 ZJH 用户 10-04「删除应用到运行按钮」：applyClicked 那条接线随按钮一起删了——画布改了就自动同步进方案
    // （scheduleSync → applyTopology），运行在合适的时候自己跟上（scheduleRuntimeFollow / flushRuntimeBeforeStart）
    connect(m_pToolBar, &EditorToolBar::trialRunClicked, this, &FlowEditController::onTrialRunClicked);
    // 20260914 ZJH M1-T3（学基恩士 K3）：「添加工具」→ 按目的选 → 加进流程。
    // 20261022 ZJH 界面 P1-c：原来加到画布可视区中心、不连线；改成与工具库双击同一条路（insertTool：插到选中工具下方、自动连好），见下面两支。
    // 中文名从目录取（与拖放路径 FlowCanvas::dropEvent 同一来源），addNode 内部会把重名自动编号
    connect(m_pToolBar, &EditorToolBar::addToolClicked, this, [this] {
        if (refuseIfStructLocked()) return;   // 20261010 ZJH Q1-13：装配主干锁定，不加节点（在弹选工具框之前拦）
        QString strType;                      // 20261031 ZJH 选中的工具类型
        ToolPurpose purpose = ToolPurpose::Presence;  // 20261031 ZJH 选中的目的，缺省是有无检测
        // 20261031 ZJH 弹选工具框：选一个工具或按目的搭骨架
        const ToolPicker::PickResult res = ToolPicker::pickOrWizard(this, &strType, &purpose);
        if (res == ToolPicker::PickResult::Cancel) return;  // 20261031 ZJH 取消：不加
        // 20261031 ZJH 选了一个工具
        if (res == ToolPicker::PickResult::Tool) {
            // 20261022 ZJH 界面 P1-c（docs/界面审核-2026-10-22.md）：原来走画布的 addNodeAt——加到画布可视区中心、不连线，还提示「把它连进流程」；
            // 可检测工位调机态是两栏免连线排法，画布根本不上屏，加出来的工具孤零零挂着。改走工具库双击同一条路（insertTool）：
            // 插到选中工具下方（没选中插到最后），自动接上前一个、连好图与基准，顶栏一句由 insertTool 说
            insertTool(strType, ToolCatalog::info(strType).strDisplay, currentNode(), nullptr);
            return;  // 20261031 ZJH 已加
        }
        // 20260916 ZJH M8-T5（U-05 向导）：按目的一键搭骨架。节点从可视区中心横向排开（间距 = 卡片宽 150 + 60），
        // 相邻两两连线——经画布 connectWithBind 进撤销栈并绑定输入图（20260927 ZJH P4：与手拖连线同一条路），最后 rebuildScene 把线画出来。
        // 整条链要按几次 Ctrl+Z 才撤干净是已知取舍：合成一个宏命令要动撤销栈的 begin/endMacro，这里先不做
        const QStringList lstTypes = wizardChainAvailable(purpose, m_registry.typeNames());
        // 20261031 ZJH 这台机器装的算子凑不齐这条骨架
        if (lstTypes.isEmpty()) {
            // 20261031 ZJH 顶栏红字说凑不齐
            m_pToolBar->setHint(tr("这台机器装的算子不够搭「%1」的骨架").arg(ToolCatalog::purposeName(purpose)), true);
            return;  // 20261031 ZJH 不搭
        }
        // 20261022 ZJH 界面 P1-c：骨架也逐个走 insertTool——第一个接在选中工具下方（没选中接最后），后一个接前一个，
        // 连线、连图、基准都由它做（原来在画布中心横排一串、只两两相连，整串与流程是断开的，两栏排法里看不见画布更没法接）
        QString strAnchor = currentNode();   // 20261022 ZJH 接在哪个工具后面（空 = 流程最后）
        // 20261031 ZJH 逐个插进流程，后一个接前一个
        for (const QString& strType2 : lstTypes) {
            QString strWhy;   // 20261022 ZJH 插不进的原因（insertTool 已在顶栏说过）
            // 20261031 ZJH 插到锚点后面，失败原因写进变量
            const QString strName = insertTool(strType2, ToolCatalog::info(strType2).strDisplay, strAnchor, &strWhy);
            if (strName.isEmpty()) return;   // 20261022 ZJH 插不进：停在这里（前面插好的留着，可撤销；原因顶栏已说）
            strAnchor = strName;             // 20261022 ZJH 下一个接在它后面
        }
        m_pToolBar->setHint(tr("已按「%1」搭好骨架：%2——逐个点开就能调参（改了就生效）")   // 20261004 ZJH 「应用到运行」已删
                                .arg(ToolCatalog::purposeName(purpose), wizardChainText(lstTypes)), false);
    });
    // 20261103 ZJH S1b（设计 2026-11-03-quartz-field-layout-design §4 P1）：工具库标题条上的「添加工具…」——转成顶栏那颗的信号，走上面同一条路（按目的选工具框）
    connect(m_pToolBox, &ToolBox::addToolClicked, m_pToolBar, &EditorToolBar::addToolClicked);
    // 20261031 ZJH 顶栏「保存」：存方案
    connect(m_pToolBar, &EditorToolBar::saveClicked,     this, &FlowEditController::onSaveClicked);
    // 20260907 ZJH 主题：工具栏只喊"有人点了"，本类才是认识 Theme 单例的那一层（同 RunWindow 对 TopBar 的既有接法）
    connect(m_pToolBar, &EditorToolBar::themeClicked, &Theme::instance(), &Theme::toggle);

    // 20260907 ZJH 画布三条信号：任何写模型的动作之后重算「应用到运行」的高亮；被拒的动作（成环/重名/
    // 锁定期）原样摆进提示区；单选变化转给属性面板与预览
    // 20260907 ZJH 修复轮 1（I5）：高亮取「草稿脏 || 运行待重建」两个事实的或，不再只看 dirty()
    connect(m_pCanvas, &FlowCanvas::modelChanged, this, [this] {
        scheduleSync();                          // 20261004 ZJH 改了就生效：排一次同步进方案（原来是刷「应用到运行」的高亮）
        refreshFlowList();                       // 20260914 ZJH M1-T7c：列表跟着模型
        m_pCanvas->refreshNodeBadges();   // 20260926 ZJH D1-R1：连线绑定 / 删节点回绑生效后撤掉「尚未设定」（有效 extra），角标跟上
        // 20261111 ZJH S5 评审 S2：正选中的那个工具被删了——画布删节点不发「取消选中」，预览 / 面板 / 工作区 / 「看第几个」下拉还按已经没有的节点摆着（悬空）。
        // 草稿里查不到它了就按「没选中」重摆一次（与点空白处取消选中同一条路）
        if (!m_strPreviewNode.isEmpty() && !m_model.flow().node(m_strPreviewNode)) onNodeSelected(QString());
    });
    // 20261031 ZJH 画布拒绝了一个动作：顶栏红字说原因
    connect(m_pCanvas, &FlowCanvas::rejected,     this, [this](const QString& strReason) { m_pToolBar->setHint(strReason, true); });
    connect(m_pCanvas, &FlowCanvas::hinted,       this, [this](const QString& strText) { m_pToolBar->setHint(strText, false); });   // 20260914 ZJH M1-T7b
    // 20261031 ZJH 画布单选变了：面板、预览、工作区跟上
    connect(m_pCanvas, &FlowCanvas::nodeSelected, this, &FlowEditController::onNodeSelected);
    // 20260923 ZJH 顺手转发给宿主：运行画面据此把「模板设置」按钮的可用性跟上（见头文件那段理由）
    connect(m_pCanvas, &FlowCanvas::nodeSelected, this, &FlowEditController::selectedNodeChanged);
    // 20260909 ZJH U1-d Task 3：第四条——卡片 ▶ / 右键「运行到此」。它与前三条不同，不写模型也不改选中，
    // 只是请本窗口派一次本地运行
    connect(m_pCanvas, &FlowCanvas::runToNodeRequested, this, &FlowEditController::onRunToNode);
    // 20260918 ZJH 用户 09-18「单个节点运行」：卡片 ▶ 与右键「只运行本节点」都走这条
    connect(m_pCanvas, &FlowCanvas::runOnlyNodeRequested, this, &FlowEditController::onRunOnlyNode);
    // 20260919 ZJH 用户 09-19：双击卡片体 → 打开节点设置窗口（20261111 ZJH S5 评审 S3：窗口已撤，下面一行 09-30 起早已改成就地做）。
    // 20260930 ZJH 用户 09-30「后面都用这种模式」：不再开窗口，改在主界面就地做（选中 + 没建过模就直接拖模型框），见 onNodeCardActivated
    connect(m_pCanvas, &FlowCanvas::nodeSetupRequested, this, &FlowEditController::onNodeCardActivated);
    // 20260918 ZJH 用户 09-18 节点勾选：勾掉/勾回一个节点之后，向导视图那一列要跟着变（下一次试跑才有新结论，
    // 但列表此刻就该显示这个节点已经不参与了）——统一走 refreshFlowList，与别的模型改动同款
    connect(m_pCanvas, &FlowCanvas::nodeEnableToggled, this, [this](const QString&, bool) { refreshFlowList(nullptr); });

    // 20260914 ZJH M1-T7c：向导视图 ⇄ 画布。选中双向同步（列表 setCurrentNode 不回发，不会互相触发）；
    // 列表的五个动作全部转给画布——改模型的仍然只有画布这一处
    connect(m_pCanvas, &FlowCanvas::nodeSelected, m_pFlowList, &FlowListView::setCurrentNode);
    // 20261031 ZJH 清单点了一行：画布选中它
    connect(m_pFlowList, &FlowListView::nodeSelected, this, [this](const QString& strNode) { if (!strNode.isEmpty()) m_pCanvas->selectNode(strNode); });
    // 20261031 ZJH 清单「运行到此」
    connect(m_pFlowList, &FlowListView::runToNodeRequested, this, &FlowEditController::onRunToNode);
    // 20260925 ZJH A4 修复：清单双击（与卡片 ▶ 同语义「只运行本节点」）原先**没接线**——
    // 信号一直在发（FlowListView.cpp 双击那段），只有画布那一路接了，双击清单什么都不发生
    // 20261104 ZJH S2：双击改成同画布双击（nodeActivated，见下面工具流程那段）；这条信号如今只由右键「只运行本节点」发
    //（20261104 ZJH P1 评审第 9 条：宿主接管时才改；独立编辑器左栏双击照旧发这条）
    connect(m_pFlowList, &FlowListView::runOnlyNodeRequested, this, &FlowEditController::onRunOnlyNode);
    // 20260925 ZJH A4：清单右键新增「停用/启用」，与卡片勾选框、画布右键走**同一个**画布方法（命令 + 重画 + 播报）
    // 20261010 ZJH Q1-13：停用 / 删除 / 改名先过装配主干的锁（锁着只在顶栏说原因，不改模型）
    connect(m_pFlowList, &FlowListView::enableToggleRequested, this, [this](const QString& strNode, bool bEnable) {
        if (!refuseIfStructLocked()) m_pCanvas->setNodeEnabledInteractive(strNode, bEnable);  // 20261031 ZJH 过结构锁才停用或启用
    });
    // 20261031 ZJH 清单「删除」
    connect(m_pFlowList, &FlowListView::deleteRequested, this, [this](const QString& strNode) {
        if (!refuseIfStructLocked()) m_pCanvas->deleteNode(strNode);  // 20261031 ZJH 过结构锁才删
    });
    // 20261031 ZJH 清单「改名」
    connect(m_pFlowList, &FlowListView::renameRequested, this, [this](const QString& strNode) {
        if (!refuseIfStructLocked()) m_pCanvas->renameNodeInteractive(strNode);  // 20261031 ZJH 过结构锁才改名
    });
    // 20260925 ZJH B2（Ruling B2）：改名前点名「其它配方里存着这个节点的参数」，让用户定。
    // 不替他去改那些没加载的配方文件（那是 Ruling 里明确不做的事）
    m_pCanvas->setRenameGuard([this](const QString& strOld, const QString& strNew) {
        if (!m_fnRecipesHoldingNode) return true;  // 20261031 ZJH 没接查询：直接放行
        const QStringList lst = m_fnRecipesHoldingNode(m_strStation, strOld);  // 20261031 ZJH 其它配方里存着这个节点参数的名单
        if (lst.isEmpty()) return true;            // 20261031 ZJH 没有：放行
        // 20261031 ZJH 名单最多列三份，多的说个数
        const QString strNames = lst.size() <= 3 ? lst.join(tr("、"))
                                                 : lst.mid(0, 3).join(tr("、")) + tr(" 等 %1 份").arg(lst.size());
        // 20261031 ZJH 弹框问仍然改名吗，缺省「否」
        return QMessageBox::question(this, tr("重命名节点"),
                   // 20260925 ZJH P3 复查 R7：名单里也有「别的节点引用了它」的配方，后果写全——不只是按缺省跑
                   // 20261024 ZJH P2-a5（评审次要 1）：连线归方案、改名时一起改好了——后果只剩配方里按名存的参数值与模板 / 规则里的引用
                   tr("还有 %1 份配方存着「%2」的参数、或其中的发送模板 / PLC 表 / 计算规则引用了它：%3。\n\n"
                                  "连线属于方案，改名时一起改好了；配方里的参数值与模板 / 规则里的引用按节点名对号，改成「%4」之后它们对不上："
                                  "切到那些配方时，这个节点按缺省参数跑（界面会提示「本配方尚未设定」），模板 / 规则里引用它的那几处取不到值。"
                                  "当前这份配方不受影响。\n\n仍然改名？")
                       .arg(lst.size()).arg(strOld, strNames, strNew),
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
    });
    connect(m_pFlowList, &FlowListView::moveUpRequested, this, [this](const QString& strNode) { if (!refuseIfStructLocked()) m_pCanvas->reorderInChain(strNode, true); });     // 20261010 ZJH Q1-13：过锁
    connect(m_pFlowList, &FlowListView::moveDownRequested, this, [this](const QString& strNode) { if (!refuseIfStructLocked()) m_pCanvas->reorderInChain(strNode, false); });  // 20261010 ZJH Q1-13：过锁

    // 20261011 ZJH Q2b-T4 工具流程视图（检测工位调机态替画布露面；画布藏着，仍是选中来源与业务逻辑的持有者）。
    // 写动作一律走与流程清单同一条带锁的路；选中双向同步：视图点了 → 画布选中 → nodeSelected → 视图高亮跟上（不回发）
    m_pToolFlow = new ToolFlowView(this);
    m_pToolFlow->hide();   // 20261011 ZJH 独立窗口老排法不摆它；运行画面接管时摆
    m_pToolFlow->setRegistry(&m_registry);  // 20261031 ZJH 工具流程要按算子规格认连线种类
    // 20261031 ZJH 工具流程按节点名问锁，与画布同一份判据
    m_pToolFlow->setNodeLockFn([this](const QString& strNode) { return m_pCanvas->nodeLockReasonOf(strNode); });
    // 20261031 ZJH 工具流程点了一个框：画布选中它（群组选焦点成员）
    connect(m_pToolFlow, &ToolFlowView::nodeClicked, this, [this](const QString& strNode) {
        // 20261011 ZJH Q2d-T10：点了群组框——画布选它的一个成员（属性面板有东西可看；工具流程按成员认回群组框）。
        // Q2d-T11：选拓扑序最后一个有图的成员（MERLIC：群组的图形窗口缺省显示最后加的工具的图；预览跟着画布选中走）
        const QString strFocus = groupFocusMember(strNode);
        m_pCanvas->selectNode(strFocus.isEmpty() ? strNode : strFocus);  // 20261031 ZJH 选焦点成员，不是群组就选它自己
    });
    // 20261031 ZJH 工具流程双击一个框：同双击卡片，群组框除外
    connect(m_pToolFlow, &ToolFlowView::nodeDoubleClicked, this, [this](const QString& strNode) {
        // 20261011 ZJH Q2d 评审 B-I2：双击群组框不当双击卡片——画布没有这个名字，原来会把选中整个清空（属性面板、工作区一片空白）
        if (!groupMembers(strNode).isEmpty()) return;
        onNodeCardActivated(strNode);   // 20261011 ZJH Q2c-T10 双击工具 = 双击卡片
    });
    // 20261011 ZJH Q2d-T8：点顶上「由…触发」的来源——走用户换工位那条路（草稿三选一、发 stationSwitched 让宿主跟上），换过去了再选中那个节点
    // 20261011 ZJH 按值收：换工位会重算视图里的来源表，引用参数可能指着被换掉的那份
    connect(m_pToolFlow, &ToolFlowView::incomingTriggerActivated, this, [this](QString strStation, QString strNode) {
        onStationChanged(strStation);             // 20261031 ZJH 走用户换工位那条路
        if (m_strStation != strStation) return;   // 20261011 ZJH 没换成（取消 / 应用失败）：留在原处
        m_pToolBar->setCurrentStation(strStation);  // 20261031 ZJH 下拉摆到这个工位
        focusNode(strStation, strNode);             // 20261031 ZJH 选中触发它的那个节点
    });
    // 20261031 ZJH 画布选中变了：工具流程高亮跟上
    connect(m_pCanvas, &FlowCanvas::nodeSelected, m_pToolFlow, &ToolFlowView::setSelectedNode);
    // 20261104 ZJH S2（设计 2026-11-03-quartz-field-layout-design §4 P1「左栏」）：宿主接管时清单是工具流程区的「列表」那一页——
    // 鼠标点一行 = 在工具流程上点它（发工具流程的 nodeClicked：点的就是已选中的那个时画布没有选中信号，宿主靠它从步骤页换回工作区）。
    // 选中本身仍走上面「清单 nodeSelected → 画布 selectNode」那条（画布是唯一的选中源与写入方）；独立编辑器版面里工具流程不露，不转
    connect(m_pFlowList, &FlowListView::rowClicked, this, [this](const QString& strNode) {
        if (m_bPanelsDetached) m_pToolFlow->clickFromList(strNode);   // 20261104 ZJH 只在宿主接管时
    });
    // 20261104 ZJH S2：清单双击一行 = 画布上双击卡片 / 工具流程上双击方框（选中它、没建过模的模板类直接进框选）；原来是只运行本节点，那件事留在右键
    connect(m_pFlowList, &FlowListView::nodeActivated, this, &FlowEditController::onNodeCardActivated);
    // 20261104 ZJH S2：从工具库拖到清单上 = 拖到工具流程画布上（插到落点那一行后面、接进链里；落在空白插到最后）——同 insertRequested 那条路
    connect(m_pFlowList, &FlowListView::toolDropped, this, [this](const QString& strType, const QString& strAnchor) {
        insertTool(strType, ToolCatalog::info(strType).strDisplay, strAnchor, nullptr);   // 20261104 ZJH 显示名从目录取（同画布拖放）；失败原因在顶栏
    });
    // 20261031 ZJH 工具流程插入工具：接在锚点后面
    connect(m_pToolFlow, &ToolFlowView::insertRequested, this, [this](const QString& strType, const QString& strDisplay, const QString& strAnchor) {
        insertTool(strType, strDisplay, strAnchor, nullptr);   // 20261011 ZJH 失败原因在顶栏
    });
    // 20261029 ZJH P3 终审修 F2：右键「插入并列分支」——从锚点再拉一支（不接管它原来的后继）
    connect(m_pToolFlow, &ToolFlowView::insertBranchRequested, this, [this](const QString& strType, const QString& strDisplay, const QString& strAnchor) {   // 20261029 ZJH 收右键请求
        insertTool(strType, strDisplay, strAnchor, nullptr, true);   // 20261029 ZJH 失败原因在顶栏
    });   // 20261029 ZJH 接线完
    // 20261031 ZJH 工具流程改名
    connect(m_pToolFlow, &ToolFlowView::renameRequested, this, [this](const QString& strNode) {
        if (refuseIfStructLocked()) return;  // 20261031 ZJH 结构锁着：不改
        if (!groupMembers(strNode).isEmpty()) promptRenameGroup(strNode);   // 20261011 ZJH Q2d-T10：群组框：改群组名
        else m_pCanvas->renameNodeInteractive(strNode);                     // 20261031 ZJH 工具：画布上改名
    });
    // 20261031 ZJH 工具流程删除
    connect(m_pToolFlow, &ToolFlowView::deleteRequested, this, [this](const QString& strNode) {
        // 20261031 ZJH 是群组框
        if (!groupMembers(strNode).isEmpty()) {
            deleteGroup(strNode, nullptr);   // 20261011 ZJH Q2d-T10：群组框：删群组（它自己过锁、不成顶栏说原因）
            return;  // 20261031 ZJH 已处理
        }
        if (!refuseIfStructLocked()) m_pCanvas->deleteNode(strNode);  // 20261031 ZJH 工具：过结构锁才删
    });
    // 20261011 ZJH Q2d-T10：组合 / 取消组合（不成顶栏说原因）；右键「组合」灰不灰按同一套规则预查
    connect(m_pToolFlow, &ToolFlowView::groupRequested, this, [this](const QStringList& lstNodes) { groupNodes(lstNodes, nullptr); });
    // 20261031 ZJH 工具流程取消组合
    connect(m_pToolFlow, &ToolFlowView::ungroupRequested, this, [this](const QString& strGroup) { ungroupGroup(strGroup, nullptr); });
    connect(m_pToolFlow, &ToolFlowView::deleteManyRequested, this, [this](const QStringList& lstNodes) { deleteNodes(lstNodes, nullptr); });   // 20261011 ZJH Q2d 评审 B-I3
    // 20261031 ZJH 工具流程预查能不能组合：能为空，否则为原因
    m_pToolFlow->setGroupCheckFn([this](const QStringList& lstNodes) {
        QString strWhy;   // 20261011 ZJH 不能组的原因
        return groupCheck(lstNodes, &strWhy) ? QString() : strWhy;  // 20261031 ZJH 能组返回空，否则返回原因
    });
    // 20261031 ZJH 工具流程停用或启用
    connect(m_pToolFlow, &ToolFlowView::enableRequested, this, [this](const QString& strNode, bool bEnable) {
        if (!refuseIfStructLocked()) m_pCanvas->setNodeEnabledInteractive(strNode, bEnable);  // 20261031 ZJH 过结构锁才改
    });
    // 20261031 ZJH 工具流程上移或下移：过结构锁才挪
    connect(m_pToolFlow, &ToolFlowView::moveRequested, this, [this](const QString& strNode, bool bUp) { if (!refuseIfStructLocked()) m_pCanvas->reorderInChain(strNode, bUp); });
    // 20261031 ZJH 工具流程「运行到此」
    connect(m_pToolFlow, &ToolFlowView::runToRequested, this, &FlowEditController::onRunToNode);
    // 20261031 ZJH 工具流程「只运行本节点」
    connect(m_pToolFlow, &ToolFlowView::runOnlyRequested, this, &FlowEditController::onRunOnlyNode);
    // 20261031 ZJH 工具流程撤销或重做
    connect(m_pToolFlow, &ToolFlowView::undoRedoRequested, this, &FlowEditController::undoRedo);
    // 20261011 ZJH Q2b-T6：工具流程面板第二个页签「图像源」（照 MERLIC 的图像源配置页；这里只读，改在设备窗口）
    // 20261021 ZJH Q17-P3：页本身是个容器——上面图像源说明，宿主可在下面挂图集（addSourcePanel）
    // 20261103 ZJH S1a（设计 2026-11-03-quartz-field-layout-design §4 P1）：不再是工具流程区的页签——宿主（运行画面）选中图像源时把它摆进整页右栏上块
    // （sourcePageWidget 交出去、换父一次），图集挪到中间工作区下方。没有宿主接（独立 / 用例）时认本对象作父、藏着（不进任何布局，不会浮在左上角）
    m_pSourceHost = new QWidget(this);
    m_pSourceHost->hide();                            // 20261103 ZJH 宿主摆它之前藏着
    auto* pSourceL = new QVBoxLayout(m_pSourceHost);  // 20261031 ZJH 图像源页的竖排布局
    pSourceL->setContentsMargins(0, 0, 0, 0);         // 20261031 ZJH 页边贴齐，不留空
    // 20261103 ZJH S1a：说明收短成一行（右栏只有 2 列宽，原来六七行折行说明挤成一长条）——一行摘要 + ⓘ，全文（相机、触发、超时、同步线、去哪改）在 ⓘ 的悬停里
    auto* pNoteRow = new QHBoxLayout();               // 20261103 ZJH 摘要一行：字在左、ⓘ 紧跟
    pNoteRow->setContentsMargins(uiTokens().nSpace3, uiTokens().nSpace2, uiTokens().nSpace3, 0);   // 20261103 ZJH 左右 12 px 与下面相机区对齐（原 setMargin(12)），上 8
    pNoteRow->setSpacing(uiTokens().nSpace1);         // 20261103 ZJH 字与 ⓘ 之间 4 px
    m_pSourcePage = new QLabel(m_pSourceHost);        // 20261031 ZJH 图像源说明文字（20261103 ZJH S1a：只剩一行摘要）
    m_pSourcePage->setObjectName(QStringLiteral("srcNote"));   // 20261103 ZJH 用例按名字找
    m_pSourcePage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // 20261103 ZJH 横向不报最小宽：工位名长短不撑右栏
    m_pSourcePage->setTextInteractionFlags(Qt::TextSelectableByMouse);  // 20261031 ZJH 文字可用鼠标选中复制
    pNoteRow->addWidget(m_pSourcePage, 1);            // 20261103 ZJH 摘要吃满一行
    m_pSourceTip = new InfoTip(QString(), m_pSourceHost);   // 20261103 ZJH 全文的 ⓘ（refreshSourcePage 填；没打开工位时空着不摆）
    m_pSourceTip->setObjectName(QStringLiteral("srcNoteTip"));   // 20261103 ZJH 用例按名字找
    pNoteRow->addWidget(m_pSourceTip, 0);             // 20261103 ZJH ⓘ 紧跟在摘要后面
    pSourceL->addLayout(pNoteRow, 0);   // 20261021 ZJH 说明只占它要的高（20261104 ZJH P3a：相机区挪进工具面板卡片，这里只剩这一行）
    // 20261104 ZJH P3a（设计 2026-11-03-quartz-field-layout-design §4 P3「图像源」）：相机区改成图像源工具页图上方的卡片——
    // 先认本对象作父、藏着，工作区建好后交给它（选中图像源、按检测排法摆时代替通用卡片行）。改值 / 结构的信号接线照旧
    m_pSourceCams = new SourceCameraPanel(this);
    m_pSourceCams->hide();   // 20261104 ZJH 交给工作区之前藏着（不进任何布局，不会浮在左上角）
    connect(m_pSourceCams, &SourceCameraPanel::featureEdited, this, &FlowEditController::onSourceFeatureEdited);       // 20261026 ZJH 改了相机参数
    connect(m_pSourceCams, &SourceCameraPanel::addCameraRequested, this, &FlowEditController::onAddSourceCamera);         // 20261103 ZJH 加一台相机
    // 20261104 ZJH P3a：来源 / 图片路径 / 转灰度三张卡改值——同工作区页签那一条写入口（撤销、权限、锁、热更新、审计、自动重跑）
    connect(m_pSourceCams, &SourceCameraPanel::paramEdited, this, &FlowEditController::onWsParamEdited);
    // 20261104 ZJH P3a：三张卡右键开放 / 取消开放（同工作区页签：编辑器起名、分位号、进撤销栈）
    connect(m_pSourceCams, &SourceCameraPanel::exposeRequested, this, [this](const QString& strNode, const QString& strRef, bool bParam) { exposeTool(strNode, strRef, bParam, nullptr); });
    connect(m_pSourceCams, &SourceCameraPanel::unexposeRequested, this, [this](const QString& strNode, const QString& strRef, bool bParam) { unexposeTool(strNode, strRef, bParam, nullptr); });
    // 20261103 ZJH U5：「触发」选了一种（页过期——换了工位还没重摆——不做）
    connect(m_pSourceCams, &SourceCameraPanel::triggerChosen, this, [this](const QString& strStation, int nMode) {
        if (strStation == m_strStation) editStationTrigger(static_cast<vision::TriggerMode>(nMode));   // 20261103 ZJH 页没过期才改（数据 = 枚举值）
    });
    connect(m_pSourceCams, &SourceCameraPanel::removeCameraRequested, this, &FlowEditController::onRemoveSourceCamera);   // 20261103 ZJH 移除一台相机
    connect(m_pSourceCams, &SourceCameraPanel::calibRequested, this, [this](const QString& strStation, const QString& strCamera) {   // 20261026 ZJH 「去标定…」（20261111 ZJH P4：带上卡上指着的相机）
        if (m_srcHooks.fnOpenCalib) m_srcHooks.fnOpenCalib(strStation, strCamera);   // 20261026 ZJH 组合根走运行画面标定入口（调机态 + 标定权限两道闸）
    });
    // 20261026 ZJH P2-c3 评审 I7：切调机态 / 生产态——页上能不能改跟着变（生产态灰着：生产态的改动不进撤销、编辑区也不在屏上）
    connect(&AppMode::instance(), &AppMode::modeChanged, this, [this] { refreshSourcePageIfChanged(); });
    // 20261015 ZJH Q13c-T4：第三个页签「配方参数和结果」（照 MERLIC「MVApp 参数和结果」面板）；页面只发信号，写走下面带守卫的写入口
    // 20261103 ZJH S1b（设计 2026-11-03-quartz-field-layout-design §4 P1「左栏页签去掉」）：不再是工具流程区的页签——宿主（运行画面）把它换父进
    // 「输出」步骤页（步骤条点「输出」时中间那一格换成它）。没有宿主接（独立 / 用例）时认本对象作父、藏着（不进任何布局，不会浮在左上角）；信号接线照旧
    m_pExposePage = new ExposePage(this);
    m_pExposePage->hide();   // 20261103 ZJH 宿主摆它之前藏着
    connect(m_pExposePage, &ExposePage::addRequested, this, [this](const QString& strLive, bool bParam, const QString& strRef) {  // 20261015 ZJH 页面上「添加」选了一项
        exposeTool(m_model.curNameOf(strLive), strRef, bParam, nullptr);   // 20261015 ZJH 页面列的是方案名：换成草稿名
    });
    connect(m_pExposePage, &ExposePage::removeRequested, this, [this](const QString& strLive, bool bParam, const QString& strRef, int nItem) {  // 20261015 ZJH 页面上删了一项
        unexposeTool(m_model.curNameOf(strLive), strRef, bParam, nullptr, nItem);   // 20261015 ZJH 方案名换成草稿名；带节点内序号（A-M5）
    });
    connect(m_pExposePage, &ExposePage::renameRequested, this, [this](const QString& strLive, bool bParam, const QString& strRef, int nItem, const QString& strName) {  // 20261015 ZJH 页面上改了名
        renameExpose(strLive, bParam, strRef, strName, nullptr, nItem);  // 20261015 ZJH 改名入口直接收方案名（它自己按方案节点找）
    });
    connect(m_pExposePage, &ExposePage::slotRequested, this, [this](const QString& strLive, bool bParam, const QString& strRef, int nItem, int nSlot) {  // 20261015 ZJH 页面上改了位号
        setExposeSlot(strLive, bParam, strRef, nSlot, nullptr, nItem);  // 20261015 ZJH 同改名，收方案名；失败原因走提示栏
    });
    connect(m_pExposePage, &ExposePage::typeRequested, this, [this](const QString& strLive, bool bParam, const QString& strRef, int nItem, const QString& strType) {  // 20261015 ZJH Q13c 评审 B-I2：页面上改了类型
        setExposeType(strLive, bParam, strRef, strType, nullptr, nItem);  // 20261015 ZJH 收方案名与节点内序号；失败原因走提示栏
    });
    connect(m_pExposePage, &ExposePage::shown, this, &FlowEditController::refreshExposePage);   // 20261015 ZJH Q13c 评审 A-I2：露出来时按此刻的方案重出（别处改的参数值跟上）
    // 20261011 ZJH Q2b-T4 工具库：双击 / 回车 / 空格 = 插到选中工具下方（没选中插到最后）
    connect(m_pToolBox, &ToolBox::toolActivated, this, [this](const QString& strType, const QString& strDisplay) {
        // 20261031 ZJH 插到选中工具下方，没选中插到最后
        insertTool(strType, strDisplay, currentNode(), nullptr);
    });
    // 20261011 ZJH Q2b-T5 工具工作区：只发信号，写一律走上面那几个带守卫的写入口
    m_pWorkspace = new ToolWorkspace(this);
    m_pWorkspace->hide();   // 20261011 ZJH 独立窗口老排法不摆它；运行画面接管时摆
    // 20261104 ZJH P3a：图像源的专用卡片交给工作区（换父进面板这一次；选中图像源、按检测排法摆时代替通用卡片行，别的时候藏着）
    m_pWorkspace->setTypeCards(QStringLiteral("ImageSource"), m_pSourceCams);
    // 20261111 ZJH S1（节点设置窗口退役）：计算工具的规则表交给工作区（选中计算工具时占图像位，别的时候藏着）。
    // 表是节点设置窗口那同一个部件（RulesPage），写回 / 选字段 / 试算全靠注入——这里注入的与窗口等价：写回走 setParamValue（可撤销、写完自动重跑）、
    // 选字段同一份候选与弹框、试算值喂最近一次试跑的标量表
    m_pRulesPage = new RulesPage();   // 20261111 ZJH S1：规则表（下面装进滚动区）
    m_pRulesPage->setMinimumHeight(300);   // 20261111 ZJH S1：够摆 4～5 行规则 + 表达式编辑行 + 消息行；更矮时由外面的滚动区滚
    // 20261111 ZJH S1：写回 = 整张表写对了才调到这里（RulesPage::checkAndCommit）。走 setParamValue：权限 / 锁 / 引用闸 / 撤销 / 热更新 / 审计 / 自动重跑都在里面
    m_pRulesPage->setSaveFn([this](const QString& strJson, QString* pErr) {
        QString strWhy;               // 20261111 ZJH S1：被拒的原因
        // 20261111 ZJH S1 评审 建议 8：只在调机态写（生产态切过来时开着的编辑器失焦提交也走到这里，不许在生产态写进方案）
        if (AppMode::instance().mode() != AppMode::Mode::Setup) {
            if (pErr) *pErr = tr("改参数只在调机态");   // 20261111 ZJH S1：原因交给表的消息行
            return false;             // 20261111 ZJH S1：不写
        }
        QScopedValueRollback<bool> savingGuard(m_bRulesSaving, true);   // 20261111 ZJH S1：写方案途中 refreshWorkspace 不重喂表（我们就在表自己的信号里，重喂会删掉正在触发信号的控件）；出作用域（含异常）自动还原
        const bool bOk = setParamValue(m_strRulesNode, QStringLiteral("rules"), strJson, &strWhy);   // 20261111 ZJH S1：可撤销地写 rules
        if (bOk) m_strRulesPlan = strJson;                 // 20261111 ZJH S1：方案里的规则现在就是这一份（下次刷新判「方案没变」用）
        else if (pErr) *pErr = strWhy;                     // 20261111 ZJH S1：被拒：原因交给表的消息行
        return bOk;                   // 20261111 ZJH S1：成不成
    });
    // 20261111 ZJH S1：「插入字段…」= 窗口同一口径：候选按计算规则的需求收（数 / 文字 / 真假或它们的列表），值列是上一次试跑的
    m_pRulesPage->setPickFn([this](QWidget* pParent, QString* pstrNode, QString* pstrField) {
        const vision::Flow flowEff = m_model.effectiveFlow();   // 20261111 ZJH S1：草稿拓扑加方案参数的合并视图
        const QVector<FieldCand> vecFields = rulesPickCandidates();   // 20261111 ZJH S1：候选字段
        QString strPicked;   // 20261111 ZJH S1：用户选中的「节点.字段」
        // 20261111 ZJH S1：弹选字段窗，值列显示上一次试跑的结果，取消就不插入
        if (!pickNodeRef(pParent, tr("插入字段"), static_cast<int>(vision::NodeRefFormat::FieldRef), upstreamNodes(flowEff, m_strRulesNode), vecFields,
                         [this](const QString& strKey) { return scalarPreview(m_mapLastScalars.value(strKey)); }, QString(), &strPicked)) return false;
        const int nDot = static_cast<int>(strPicked.lastIndexOf(QLatin1Char('.')));   // 20261111 ZJH S1：切在最后一个点（节点名可含点，全仓口径）
        if (nDot <= 0) return false;       // 20261111 ZJH S1：没有点或点在最前面：不是合法的字段引用
        *pstrNode = strPicked.left(nDot);  // 20261111 ZJH S1：点前是节点名
        *pstrField = strPicked.mid(nDot + 1);   // 20261111 ZJH S1：点后是字段名
        return true;                       // 20261111 ZJH S1：选好了
    });
    auto* pRulesScroll = new QScrollArea();   // 20261111 ZJH S1：规则表的滚动区（矮 / 窄的工作区里内部滚动，不把整个窗口撑大）
    pRulesScroll->setObjectName(QStringLiteral("wsRulesPanel"));   // 20261111 ZJH S1：用例 / 样式按名字找
    pRulesScroll->setWidgetResizable(true);                        // 20261111 ZJH S1：内容随滚动区宽度伸缩
    pRulesScroll->setFrameShape(QFrame::NoFrame);                  // 20261111 ZJH S1：不画边框
    pRulesScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);   // 20261111 ZJH S1：窄了出横向滚动条
    pRulesScroll->setWidget(m_pRulesPage);                         // 20261111 ZJH S1：表装进滚动区
    pRulesScroll->viewport()->setAutoFillBackground(false);        // 20261111 ZJH S1：透明：底色跟着工作区面板走
    m_pRulesPage->setAutoFillBackground(false);                    // 20261111 ZJH S1：同上
    m_pRulesHost = pRulesScroll;                                   // 20261111 ZJH S1：记下
    m_pWorkspace->setTypePanel(QStringLiteral("Calc"), pRulesScroll);   // 20261111 ZJH S1：计算工具的专用面板
    // 20261111 ZJH S1 评审 建议 2：调机 / 生产态切换、换人登录：规则表的只读态跟上
    connect(&AppMode::instance(), &AppMode::modeChanged, this, [this] { refreshWorkspace(); });
    connect(&PermGuard::instance(), &PermGuard::userChanged, this, [this] { refreshWorkspace(); });
    m_pWsResult = new NodeResultView();   // 20261021 ZJH Q17-P2：说明栏第二页「全部结果」（含多值；与右栏「结果」页同源）
    m_pWsResult->setObjectName(QStringLiteral("wsAllResults"));  // 20261031 ZJH 对象名，用例与样式按它找
    m_pWorkspace->addSidePage(m_pWsResult, tr("全部结果"));          // 20261031 ZJH 挂到工作区说明栏
    // 20261027 ZJH A3-a3b：说明栏「样本」页（选中 AI 工具才露）
    m_pSamplePanel = new SamplePanel();
    m_pWorkspace->addSidePage(m_pSamplePanel, tr("样本"));         // 20261031 ZJH 挂到工作区说明栏
    m_pWorkspace->setSidePageShown(m_pSamplePanel, false);       // 20261031 ZJH 缺省藏着，选中 AI 工具才露
    // 20261031 ZJH 「当前图加为 OK / NG」
    connect(m_pSamplePanel, &SamplePanel::addCurrentRequested, this, &FlowEditController::onSampleAddCurrent);
    // 20261031 ZJH 「从生产里挑 OK / NG」
    connect(m_pSamplePanel, &SamplePanel::pickRequested, this, &FlowEditController::onSamplePick);
    connect(m_pSamplePanel, &SamplePanel::cancelRequested, this, [this] {   // 20261027 ZJH 评审 I6：停止挑图（当前这张跑完就停，已存的照收）
        if (m_pPick && m_pSampleRunner) m_pSampleRunner->cancel();          // 20261031 ZJH 正在挑：让批跑器停
    });
    // 20261027 ZJH 评审次要项：切调机态 / 生产态、换人登录——「样本」页按钮跟着灰 / 亮
    connect(&AppMode::instance(), &AppMode::modeChanged, this, [this] { syncSamplePage(); });
    // 20261031 ZJH 换人登录：样本页按钮跟着灰或亮
    connect(&PermGuard::instance(), &PermGuard::userChanged, this, [this] { syncSamplePage(); });
    // 20261027 ZJH A4：「样本」页下半截「训练」
    connect(m_pSamplePanel, &SamplePanel::sendRequested, this, &FlowEditController::onTrainSend);
    // 20261031 ZJH 「部署」
    connect(m_pSamplePanel, &SamplePanel::deployRequested, this, &FlowEditController::onTrainDeploy);
    // 20261031 ZJH 「放弃」
    connect(m_pSamplePanel, &SamplePanel::abandonRequested, this, &FlowEditController::onTrainAbandon);
    // 20261031 ZJH 「退回上一版」
    connect(m_pSamplePanel, &SamplePanel::rollbackRequested, this, &FlowEditController::onTrainRollback);
    // 20261031 ZJH 「导入交付包」
    connect(m_pSamplePanel, &SamplePanel::importRequested, this, &FlowEditController::onTrainImport);
    // 20261031 ZJH 选姊妹程序
    connect(m_pSamplePanel, &SamplePanel::sisterExeRequested, this, [this] { onTrainPickPath(true); });
    // 20261031 ZJH 选训练机共享目录
    connect(m_pSamplePanel, &SamplePanel::sharedRootRequested, this, [this] { onTrainPickPath(false); });
    connect(m_pSamplePanel, &SamplePanel::whereChanged, this, [this](int nWhere) {   // 20261027 ZJH 训练在哪：存这台机器的设置
        QString strWhy;                      // 20261031 ZJH 不能改时的原因
        if (!sampleEditAllowed(&strWhy)) {   // 20261027 ZJH 评审 I2：生产态 / 没权限不改（下拉摆回去）
            m_strSampleMsg = strWhy;         // 20261031 ZJH 原因写进样本页消息
        } else {  // 20261031 ZJH 能改
            // 20261031 ZJH 存训练位置：0 本机，其余训练机
            AppSettings::setTrainWhere(nWhere == 0 ? QStringLiteral("local") : QStringLiteral("shared"));
        }
        syncSamplePage();  // 20261031 ZJH 样本页按新设置重摆
    });
    // 20261031 ZJH 「打开目录」：用系统文件管理器打开这个工具的样本目录
    connect(m_pSamplePanel, &SamplePanel::openFolderRequested, this, [this] {
        const QString strNode = sampleNodeNow(nullptr);  // 20261031 ZJH 样本页对着的工具
        // 20261031 ZJH 有工具才打开它的样本目录
        if (!strNode.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(sampleDirFor(m_strStation, strNode)));
    });
    // 20261031 ZJH 工作区「连接自…」：把参数连到上游字段
    connect(m_pWorkspace, &ToolWorkspace::connectRequested, this, [this](const QString& strNode, const QString& strKey, const QString& strSrc, const QString& strField) {
        connectParam(strNode, strKey, strSrc, strField, nullptr);                    // 20261031 ZJH 连接，失败原因在顶栏
        refreshWorkspace();   // 20261011 ZJH 只改了参数时不经画布的 modelChanged：这里补一次
    });
    // 20261031 ZJH 工作区断开一条引用
    connect(m_pWorkspace, &ToolWorkspace::disconnectRequested, this, [this](const QString& strNode, const QString& strKey, const QString& strSrc) {
        disconnectParam(strNode, strKey, strSrc, nullptr);  // 20261031 ZJH 断开，失败原因在顶栏
        refreshWorkspace();  // 20261031 ZJH 工作区页签按方案重摆
    });
    // 20261021 ZJH Q17-P1：工作区的信号按值接——发信号时给的是它模型里页签字段的引用，写值之后工作区重建、旧模型没了，引用随之悬空
    // 20261104 ZJH P2a：两个改值入口抽成成员（按值收参数），整页右栏的参数行接同一对（同一条写路）
    connect(m_pWorkspace, &ToolWorkspace::valueEdited, this, &FlowEditController::onWsValueEdited);
    // 20261021 ZJH Q17-P1（设计 R1）：下拉 / 开关 / 文字 / 路径页签改值——与数值同一条写路（撤销、权限、锁、热更新、审计、自动重跑）
    connect(m_pWorkspace, &ToolWorkspace::paramEdited, this, &FlowEditController::onWsParamEdited);
    // 20261021 ZJH Q17-P1：训练区——区域进图上框选、按钮（训练 / 编辑掩模……）走属性面板按钮同一条路；都以面板承载的节点为准（取舍 D-c）
    connect(m_pWorkspace, &ToolWorkspace::roiRequested, this, [this](QString strNode, QString strKey) {
        if (!ensurePanelOn(strNode)) return;          // 20261031 ZJH 面板对不准这个节点：不框
        if (routeRoiToTemplatePage(strKey)) return;   // 20261021 ZJH Q17 评审 B-F7：模型框归模板页（同训练按钮）
        onRoiToolClicked(strKey);                     // 20261031 ZJH 就地框选这个区域
    });
    // 20261021 ZJH Q17 评审 B-F8：属性面板不上屏时，它的提交反馈（拒绝 / 修正 / 被引用闸拦下）转到顶栏；拦下的挂「仍然写入」= 点面板那颗
    connect(m_pProps, &PropertyPanel::hintShown, this, [this](QString strText, bool bError, bool bCanForce) {
        if (!m_bPanelsDetached) return;   // 20261021 ZJH 独立窗口版面：面板自己就在屏上
        m_pToolBar->setHint(strText.simplified(), bError);   // 20261021 ZJH 顶栏一行：换行压成空格
        // 20261031 ZJH 被引用闸拦下：顶栏挂「仍然写入」
        if (bCanForce) m_pToolBar->setHintAction(tr("仍然写入"), [this] {
            // 20261031 ZJH 点了但那次已作废：说一句
            if (!m_pProps->clickForceWrite()) m_pToolBar->setHint(tr("那次被拦下的改动已作废（工位或方案变过）：要改请重新操作"), false);
        });
    });
    // 20261031 ZJH 工作区训练区的按钮：训练、编辑掩模等
    connect(m_pWorkspace, &ToolWorkspace::buttonRequested, this, [this](QString strNode, QString strKey) {
        if (ensurePanelOn(strNode)) onPropButton(strKey);  // 20261031 ZJH 面板对准了才按
    });
    // 20261031 ZJH 工作区加触发连接
    connect(m_pWorkspace, &ToolWorkspace::triggerAddRequested, this, [this](const QString& strSrc, const QString& strNode) { addTrigger(strSrc, strNode, nullptr); });
    // 20261031 ZJH 工作区去掉触发连接
    connect(m_pWorkspace, &ToolWorkspace::triggerRemoveRequested, this, [this](const QString& strSrc, const QString& strNode) { removeTrigger(strSrc, strNode, nullptr); });
    // 20261011 ZJH Q2d：条件工具两个分支页签的菜单
    connect(m_pWorkspace, &ToolWorkspace::branchAddRequested, this,
            [this](const QString& strGate, const QString& strTarget, bool bElse) { addBranch(strGate, strTarget, bElse, nullptr); });
    // 20261031 ZJH 工作区去掉条件的一支
    connect(m_pWorkspace, &ToolWorkspace::branchRemoveRequested, this, [this](const QString& strGate, const QString& strTarget) { removeBranch(strGate, strTarget, nullptr); });
    // 20261031 ZJH 工作区里点了一个工具：画布选中它
    connect(m_pWorkspace, &ToolWorkspace::nodeActivated, this, [this](const QString& strNode) { m_pCanvas->selectNode(strNode); });
    // 20261031 ZJH 工作区上的删除
    connect(m_pWorkspace, &ToolWorkspace::deleteRequested, this, [this](const QString& strNode) {
        // 20261031 ZJH 是群组
        if (!groupMembers(strNode).isEmpty()) {
            deleteGroup(strNode, nullptr);   // 20261011 ZJH Q2d-T11：工作区上的群组：× = 删群组（它自己过锁）
            return;  // 20261031 ZJH 已处理
        }
        if (!refuseIfStructLocked()) m_pCanvas->deleteNode(strNode);  // 20261031 ZJH 工具：过结构锁才删
    });
    // 20261021 ZJH Q17-P1（取舍 D-b）：「+」加的 / 收起的页签存进方案（节点附加键 wsTabs），下次打开还在
    connect(m_pWorkspace, &ToolWorkspace::extraParamAdded, this, [this](QString strNode, QString strKey) { changeWsTabs(strNode, strKey, QString(), true); });
    // 20261031 ZJH 「+」加了结果页签：存进节点
    connect(m_pWorkspace, &ToolWorkspace::extraResultAdded, this, [this](QString strNode, QString strField) { changeWsTabs(strNode, QString(), strField, true); });
    // 20261031 ZJH 收起参数页签：从节点里去掉
    connect(m_pWorkspace, &ToolWorkspace::extraParamRemoved, this, [this](QString strNode, QString strKey) { changeWsTabs(strNode, strKey, QString(), false); });
    // 20261031 ZJH 收起结果页签：从节点里去掉
    connect(m_pWorkspace, &ToolWorkspace::extraResultRemoved, this, [this](QString strNode, QString strField) { changeWsTabs(strNode, QString(), strField, false); });
    // 20261031 ZJH 工作区撤销或重做
    connect(m_pWorkspace, &ToolWorkspace::undoRedoRequested, this, &FlowEditController::undoRedo);
    // 20261028 ZJH P3-g：工具面板「还没试跑」空状态上的「试跑一帧」= 顶栏那颗「试跑一帧」（同一个槽：先交半截输入、本地整条跑）
    connect(m_pWorkspace, &ToolWorkspace::trialRunRequested, this, &FlowEditController::onTrialRunClicked);   // 20261028 ZJH 空状态的主按钮走同一个槽
    // 20261101 ZJH P2-1：PLC 读 / 写的通道下拉选了一个（失败原因在顶栏）
    connect(m_pWorkspace, &ToolWorkspace::plcChannelChosen, this, [this](const QString& strNode, const QString& strChannel) { choosePlcChannel(strNode, strChannel, nullptr); });
    // 20261101 ZJH P2-2：通道下拉最后一项「新建 PLC 通道…」（失败原因在顶栏；取消什么都不说）
    connect(m_pWorkspace, &ToolWorkspace::plcChannelCreateRequested, this, [this](const QString& strNode) { createPlcChannel(strNode, nullptr); });
    // 20261102 ZJH P3-2：「未标定」提示上的「去标定」——与图像源页「去标定…」同一条路（组合根走运行画面标定入口：调机态 + 标定权限两道闸）
    connect(m_pWorkspace, &ToolWorkspace::calibRequested, this, [this] {
        if (m_srcHooks.fnOpenCalib) m_srcHooks.fnOpenCalib(m_strStation, selectedToolCamera());   // 20261102 ZJH 这个工位的标定（20261111 ZJH P4：选中工具量的那台相机）
    });
    // 20261102 ZJH P3-3：结果页签右键「设上下限…」——草稿名换成方案名（总表按方案认节点；方案里还没有它就照原名，宿主照实说找不到）再交宿主
    connect(m_pWorkspace, &ToolWorkspace::limitsRequested, this, [this](const QString& strNode, const QString& strField) {
        const QString strLive = m_model.liveNameOf(strNode);   // 20261102 ZJH 方案名（空 = 方案里还没有它）
        emit limitSheetRequested(m_strStation, strLive.isEmpty() ? strNode : strLive, strField);   // 20261102 ZJH 交宿主开上下限页
    });
    // 20261110 ZJH P3 一键进 CPK：右键「加入 CPK 统计」——草稿名换成方案名（方案里还没有它 = 同步没完成，顶栏说一句不发）再交宿主写统计项
    connect(m_pWorkspace, &ToolWorkspace::cpkAddRequested, this, [this](const QString& strNode, const QString& strField) {
        const QString strLive = m_model.liveNameOf(strNode);   // 20261110 ZJH P3：方案名（空 = 方案里还没有它）
        if (strLive.isEmpty()) { m_pToolBar->setHint(tr("「%1」还没同步进方案：稍等一下再加入 CPK 统计").arg(strNode), true); return; }   // 20261110 ZJH P3：没进方案不发
        emit cpkAddRequested(m_strStation, strLive, strField);   // 20261110 ZJH P3：交宿主一步写方案
    });
    // 20261110 ZJH P3：菜单项的状态（能加 / 已加入 / 没有）——按方案现读，菜单每次弹出现算
    m_pWorkspace->setCpkStateFn([this](const QString& strNode, const QString& strField) {
        const QString strLive = m_model.liveNameOf(strNode);   // 20261110 ZJH P3：方案名
        const vision::StationDef* pLiveSt = m_solution.station(m_strStation);   // 20261111 ZJH 方案里的当前工位
        if (!strLive.isEmpty() && pLiveSt && pLiveSt->flow.node(strLive)) return cpkQuickState(m_solution, m_registry, m_strStation, strLive, strField);   // 20261110 ZJH P3：方案里有它：按方案现读
        // 20261111 ZJH 方案里还没有它（刚插进来、同步没完成；或名字被改走）：能统计的数值输出出一项置灰的「稍等」（原来整项消失，用户以为没有这个功能）；
        // 不能统计的（ok、列表、图）照旧不出。能不能统计看草稿里这个节点的类型对应的输出声明（与方案里的同一个判据 cpkFieldEligible）
        const vision::FlowNode* pDraft = m_model.flow().node(strNode);   // 20261111 ZJH 草稿里的节点
        if (!pDraft) return CpkQuickState::Unavailable;                  // 20261111 ZJH 草稿里也没有：没有这一项
        for (const abi::FieldDesc& fd : m_registry.outputFields(pDraft->strType)) {   // 20261111 ZJH 它声明的输出
            if (fd.strName == strField) return cpkFieldEligible(fd) ? CpkQuickState::NotSynced : CpkQuickState::Unavailable;   // 20261111 ZJH 能统计：稍等；否则没有
        }
        return CpkQuickState::Unavailable;   // 20261111 ZJH 没有这个字段
    });
    // 20261015 ZJH Q13c-T3：页签右键开放 / 取消开放
    connect(m_pWorkspace, &ToolWorkspace::exposeRequested, this, [this](const QString& strNode, const QString& strRef, bool bParam) { exposeTool(strNode, strRef, bParam, nullptr); });
    connect(m_pWorkspace, &ToolWorkspace::unexposeRequested, this, [this](const QString& strNode, const QString& strRef, bool bParam) { unexposeTool(strNode, strRef, bParam, nullptr); });  // 20261015 ZJH 取消开放：工作区给的已是草稿名
    // 20261104 ZJH P2b（设计 2026-11-03-quartz-field-layout-design §4 P2）：工作区的排法变了（宿主开 / 关检测排法、装配模式进出）——按新出法重出模型
    connect(m_pWorkspace, &ToolWorkspace::fieldLayoutChanged, this, [this](bool bOn) {
        m_pPreview->setWaveShare(bOn);   // 20261104 ZJH P3c（设计 §4 P3「卡尺」）：检测排法里卡尺波形与大图按 1:2 分高；装配排法 / 独立编辑器照旧
        refreshWorkspace();              // 20261104 ZJH 按新出法重出模型
    });
    // 20261104 ZJH P2b：左栏工具流程「列表 / 画布」切了——工具页的连接部件（前后卡片、放置区、触发页签、输出端口条）跟着露 / 藏（检测排法才看它）
    connect(m_pToolFlow, &ToolFlowView::flowModeChanged, m_pWorkspace, [this](ToolFlowMode eMode) { m_pWorkspace->setCanvasMode(eMode == ToolFlowMode::Canvas); });
    m_pWorkspace->setCanvasMode(m_pToolFlow->flowMode() == ToolFlowMode::Canvas);   // 20261104 ZJH 先抄一遍此刻的（建好时都是画布）
    // 20261104 ZJH P2b：点了图像类读数小签——预览条显示那张图（同人在预览条上选「输出」那一张；这一轮没有这张就落回底图并说一句）
    connect(m_pWorkspace, &ToolWorkspace::resultImageRequested, this, [this](const QString& strNode, const QString& strField) {
        const NodeImageViews views = currentImageViews();                          // 20261104 ZJH 选中的工具此刻能看的几张
        const QString strKey = abi::ResultTable::keyOf(strNode, strField);         // 20261104 ZJH 这一张的图键（与 nodeImageViews 同一写法）
        for (const NodeImageOutput& out : views.vecOutputs) {                      // 20261104 ZJH 在这一轮的输出图里找
            if (out.strKey != strKey) continue;                                    // 20261104 ZJH 不是它
            m_nViewWanted = static_cast<int>(PreviewStrip::ImageView::Output);     // 20261104 ZJH 想看输出（下一轮自动重跑回来还按它摆）
            m_strOutputWanted = strKey;                                            // 20261104 ZJH 想看这一张
            applyImageView();                                                      // 20261104 ZJH 换画面
            return;                                                                // 20261104 ZJH 换好了
        }
        m_nViewWanted = static_cast<int>(PreviewStrip::ImageView::Base);           // 20261104 ZJH 不在输出里：图像源自己的图就是底图（其余是这一轮还没有）
        applyImageView();                                                          // 20261104 ZJH 落回底图
        const vision::FlowNode* pNode = m_model.flow().node(strNode);              // 20261104 ZJH 那个工具（看是不是图像源）
        if (!pNode || pNode->strType != QLatin1String("ImageSource")) m_pToolBar->setHint(tr("「%1」这一轮还没有这张图：先试跑一帧").arg(strNode), false);   // 20261104 ZJH 说一句
    });
    // 20261104 ZJH P2a（设计 2026-11-03-quartz-field-layout-design §4 P2「判定档、专家档进右栏，按分组一行一项，改了就生效」）：整页右栏上块的参数面板。
    // 图像源页住进它（选中图像源才露，P3 才重排）；改值、开放、去标定接工作区页签那同一套入口（撤销、钳位提示、权限、锁、热更新都同一份）
    m_pSideParams = new SideParamPanel(this);
    m_pSideParams->hide();                          // 20261104 ZJH 宿主摆它之前藏着（独立编辑器 / 用例不摆）
    m_pSideParams->setSourcePage(m_pSourceHost);    // 20261104 ZJH 图像源页换父进面板（普通部件，没有原生窗口）
    // 20261104 ZJH 面板会被宿主换父摆走：宿主先没的话面板跟着没——指针当场清掉，之后 refreshWorkspace 不再碰它
    connect(m_pSideParams, &QObject::destroyed, this, [this] { m_pSideParams = nullptr; });
    // 20261104 ZJH P2 评审第 5 条：有效流程（同 refreshWorkspace 交工作区的那一份）只在右键开放判定、选引用时现取——不随每次重给拷一份
    // 20261104 ZJH 面板被宿主换父摆走后可能比编辑器活得久：编辑器先没了就给空流程（守卫指针，不悬空）
    m_pSideParams->setFlowSource([pSelf = QPointer<FlowEditController>(this)] { return pSelf ? pSelf->m_model.effectiveFlow() : vision::Flow(); });
    // 20261104 ZJH 数值行：同工作区数值页签（20261104 ZJH P3a：工位属性的行——等帧超时——先截下走工位写路）
    connect(m_pSideParams, &SideParamPanel::valueEdited, this, &FlowEditController::onSideValueEdited);
    // 20261104 ZJH 别的种类：同工作区页签（20261104 ZJH P3a：图像源「读哪台」先截下——选方案里别的相机 / 新增一台是结构改动）
    connect(m_pSideParams, &SideParamPanel::paramEdited, this, &FlowEditController::onSideParamEdited);
    // 20261104 ZJH 行上右键开放 / 取消开放：同工作区页签（编辑器起名、分位号、进撤销栈）
    connect(m_pSideParams, &SideParamPanel::exposeRequested, this, [this](const QString& strNode, const QString& strRef, bool bParam) { exposeTool(strNode, strRef, bParam, nullptr); });
    connect(m_pSideParams, &SideParamPanel::unexposeRequested, this, [this](const QString& strNode, const QString& strRef, bool bParam) { unexposeTool(strNode, strRef, bParam, nullptr); });
    // 20261104 ZJH 「去标定」：同工作区快速信息页那一颗（组合根走运行画面标定入口：调机态 + 标定权限两道闸）
    connect(m_pSideParams, &SideParamPanel::calibRequested, this, [this] {
        if (m_srcHooks.fnOpenCalib) m_srcHooks.fnOpenCalib(m_strStation, selectedToolCamera());   // 20261104 ZJH 这个工位的标定（20261111 ZJH P4：选中工具量的那台相机）
    });
    // 20261104 ZJH 「未标定」提示该不该露：判据只在工作区算一份（wsCalibHintDue），右栏跟着露 / 藏
    connect(m_pWorkspace, &ToolWorkspace::calibHintDueChanged, m_pSideParams, &SideParamPanel::setCalibHint);
    m_pSideParams->setCalibHint(m_pWorkspace->calibHintDue());   // 20261104 ZJH 先抄一遍此刻的

    // 20260914 ZJH M1-T7：快捷键。撤销/重做/全选挂在**画布**上（WidgetWithChildrenShortcut）：焦点在属性面板的
    // 数值框或工具箱搜索框里时，Ctrl+Z/Ctrl+A 该归那个文本框，不该越过它去撤销画布——用户刚拖完节点，焦点本来就在画布。
    // 保存挂窗口级：哪里按都是存这份方案。锁定期（ROI 编辑中）拒绝撤销/重做：场景在浮层底下被换掉，框会画到错的位置上
    auto undoRedo = [this](bool bUndo) { this->undoRedo(bUndo); };   // 20261011 ZJH Q2b-T3：抽成成员（工具流程与工作区的快捷键、用例同一条路）
    // 20260925 ZJH A4：按键一律从 EditorKeys.h 取（菜单与提示里标的也是那一份），不在这里写字面量
    for (const QKeySequence& seq : {keys::undo()}) {
        auto* pSc = new QShortcut(seq, m_pCanvas);                   // 20261031 ZJH 撤销快捷键挂在画布上
        pSc->setContext(Qt::WidgetWithChildrenShortcut);             // 20261031 ZJH 焦点在画布或其子控件里才响
        connect(pSc, &QShortcut::activated, this, [undoRedo] { undoRedo(true); });  // 20261031 ZJH 按下：撤销一步
        m_vecUndoShortcuts << pSc;   // 20261025 ZJH P2-b：接了方案会话就停掉
    }
    // 重做：Windows 上 QKeySequence::Redo 是 Ctrl+Y；Ctrl+Shift+Z 是另一半人的肌肉记忆，两个都认
    for (const QKeySequence& seq : {keys::redo(), keys::redoAlt()}) {
        auto* pSc = new QShortcut(seq, m_pCanvas);  // 20261031 ZJH 重做快捷键挂在画布上
        pSc->setContext(Qt::WidgetWithChildrenShortcut);  // 20261031 ZJH 焦点在画布或其子控件里才响
        connect(pSc, &QShortcut::activated, this, [undoRedo] { undoRedo(false); });  // 20261031 ZJH 按下：重做一步
        m_vecUndoShortcuts << pSc;   // 20261025 ZJH P2-b：接了方案会话就停掉
    }
    {
        auto* pSc = new QShortcut(keys::selectAll(), m_pCanvas);  // 20261031 ZJH 全选快捷键挂在画布上
        pSc->setContext(Qt::WidgetWithChildrenShortcut);          // 20261031 ZJH 焦点在画布或其子控件里才响
        connect(pSc, &QShortcut::activated, m_pCanvas, &FlowCanvas::selectAll);  // 20261031 ZJH 按下：画布全选
    }
    // 20260925 ZJH A4 修复：这里原先有一条挂在 this 上的 Ctrl+S（WindowShortcut）。窗口收敛后本控件
    // 从不显示（部件交给运行画面摆），一个从不显示的窗口不可能是活动窗口——Ctrl+S **永远不触发**。
    // 已挪到编辑器顶栏的「保存」按钮上（EditorToolBar::setShortcut），调机态看得见就生效
    // 20260914 ZJH M1-T7b：Ctrl+C / Ctrl+V 整节点复制粘贴，同样挂画布（文本框里的复制粘贴归文本框）
    {
        auto* pSc = new QShortcut(keys::copyNodes(), m_pCanvas);  // 20261031 ZJH 复制节点快捷键挂在画布上
        pSc->setContext(Qt::WidgetWithChildrenShortcut);          // 20261031 ZJH 焦点在画布或其子控件里才响
        connect(pSc, &QShortcut::activated, m_pCanvas, &FlowCanvas::copySelection);  // 20261031 ZJH 按下：复制选中的节点
    }
    {
        auto* pSc = new QShortcut(keys::pasteNodes(), m_pCanvas);                    // 20261031 ZJH 粘贴节点快捷键挂在画布上
        pSc->setContext(Qt::WidgetWithChildrenShortcut);  // 20261031 ZJH 焦点在画布或其子控件里才响
        // 20261031 ZJH 按下：从剪贴板粘贴节点
        connect(pSc, &QShortcut::activated, m_pCanvas, [this] { m_pCanvas->pasteFromClipboard(); });
    }
    // 20260925 ZJH A4：F2 重命名 / F6 运行到此 / F7 只运行本节点——画布与流程清单**各挂一份**
    //（WidgetWithChildrenShortcut：焦点在谁里面谁的生效，两份不会同时响）。作用对象都是当前选中的节点：
    // 画布与清单的选中是双向同步的（见上面那组 connect），currentNode() 取的就是那一个。
    // 没选中时说一句，而不是静悄悄什么都不做——按了没反应是最坏的反馈
    auto onKeyForNode = [this](const std::function<void(const QString&)>& fn) {
        const QString strNode = currentNode();  // 20261031 ZJH 当前选中的节点
        // 20261031 ZJH 没选中：顶栏说先选一个
        if (strNode.isEmpty()) { m_pToolBar->setHint(tr("先选中一个节点"), false); return; }
        fn(strNode);  // 20261031 ZJH 对选中的节点做这件事
    };
    // 20261031 ZJH 画布与流程清单各挂一份：改名、运行到此、只运行本节点
    for (QWidget* pHost : {static_cast<QWidget*>(m_pCanvas), static_cast<QWidget*>(m_pFlowList)}) {
        auto* pScRename = new QShortcut(keys::rename(), pHost);  // 20261031 ZJH 改名快捷键
        pScRename->setContext(Qt::WidgetWithChildrenShortcut);   // 20261031 ZJH 焦点在它里面才响
        // 20261031 ZJH 按下：对选中节点改名（过结构锁）
        connect(pScRename, &QShortcut::activated, this, [this, onKeyForNode] {
            onKeyForNode([this](const QString& s) { if (!refuseIfStructLocked()) m_pCanvas->renameNodeInteractive(s); });   // 20261010 ZJH Q1-13：过锁
        });
        auto* pScRunTo = new QShortcut(keys::runTo(), pHost);  // 20261031 ZJH 运行到此快捷键
        pScRunTo->setContext(Qt::WidgetWithChildrenShortcut);  // 20261031 ZJH 焦点在它里面才响
        // 20261031 ZJH 按下：运行到选中节点
        connect(pScRunTo, &QShortcut::activated, this, [this, onKeyForNode] {
            onKeyForNode([this](const QString& s) { onRunToNode(s); });  // 20261031 ZJH 跑到这个节点为止
        });
        auto* pScRunOnly = new QShortcut(keys::runOnly(), pHost);        // 20261031 ZJH 只运行本节点快捷键
        pScRunOnly->setContext(Qt::WidgetWithChildrenShortcut);          // 20261031 ZJH 焦点在它里面才响
        // 20261031 ZJH 按下：只跑选中节点
        connect(pScRunOnly, &QShortcut::activated, this, [this, onKeyForNode] {
            onKeyForNode([this](const QString& s) { onRunOnlyNode(s); });  // 20261031 ZJH 只跑这一个
        });
    }
    // 20260925 ZJH 清单上的 Del：画布那边的 Del 由 FlowCanvas::keyPressEvent 自己处理（删选中集），
    // 清单这边补一份，删当前那一行——菜单上标了 Del，按下去就得是真的
    {
        auto* pScDel = new QShortcut(keys::remove(), m_pFlowList);  // 20261031 ZJH 删除快捷键挂在流程清单上
        pScDel->setContext(Qt::WidgetWithChildrenShortcut);         // 20261031 ZJH 焦点在清单里才响
        // 20261031 ZJH 按下：删选中节点（过结构锁）
        connect(pScDel, &QShortcut::activated, this, [this, onKeyForNode] {
            onKeyForNode([this](const QString& s) { if (!refuseIfStructLocked()) m_pCanvas->deleteNode(s); });   // 20261010 ZJH Q1-13：过锁
        });
    }

    // 20260909 ZJH U1-d Task 3：本地执行器。父对象给 this，随窗口析构（它的析构会 requestStop + quit + wait
    // 等工作线程收尾）。finished 是队列连接投回主线程的，槽里可以放心碰部件
    m_pLocalRunner = new LocalFlowRunner(m_registry, this);
    // 20261031 ZJH 试跑结果回来：上色、刷新、进本地结果态
    connect(m_pLocalRunner, &LocalFlowRunner::finished, this, &FlowEditController::onLocalRunFinished);

    // 20260909 ZJH U1-d Task 6：Task 4 在这里 new 出 PreviewStripSetupView + NodeSetupController 并给三个钩子
    // （锁界面 / ROI 提交打到属性面板 / 写提示区）的那一整段整体删除——两个对象的宿主换成了独立的
    // NodeSetupWindow（设计 §5.3；20261111 ZJH S5 评审 S3：09-09 当时的状态，09-30 起 m_pSetupView / m_pSetup 又回到本类，窗口已撤）。编辑器一次图上交互都不发起，也就不需要控制器、不需要视图适配器、
    // 不需要那三个钩子，连带 loadStation/showNodeIfApplied 里"控制器目标与面板同步"的三处 setTarget 一并消失

    // 20260909 ZJH U1-d Task 6：预览条在编辑器里是纯"看一眼"的——ROI 的确定/取消按钮显式藏起来。
    // 它们缺省本来就隐藏（PreviewStrip 构造时 setRoiButtonsVisible(false)），这一句是**把约定写成代码**：
    // 本窗口从此不接 roiAccept/roiCancel 两条信号，按钮若因为别处的改动冒出来就会变成按了没反应的死键。
    // 区域编辑条同理保持缺省的 Hidden（本窗口一次都不调 setRegionBarMode）
    m_pPreview->setRoiButtonsVisible(false);
    // 20260926 ZJH P3 复查 R13：改名（含撤销改名）后，按跑那一刻的草稿名存键的试跑值表与图表换前缀——
    // 「选…」的值列（R11 起按方案名 → 草稿名换名再查）、结果页、预览切换器都按当前草稿名查，前缀不换全查不到
    // 20260926 ZJH P3 复查 R14：归属按 renamedResultKey 判（最后一个点切、节点名整词比较）。原先 startsWith(旧名 + '.')
    // 会把「卡尺.左.edgePos」也当成「卡尺」的键搬走——节点名可以带点，「卡尺.左」的结果页 / 值列 / 切换器全空
    m_model.setRenameHook([this](const QString& strOld, const QString& strNew) {
        // 20261031 ZJH 把一张按节点名前缀存键的表里属于旧名的键换成新名
        auto rekey = [&](auto& map) {
            QVector<QPair<QString, QString>> vecMoves;   // 旧键 → 新键；先收齐再搬，边遍历边插入会让迭代器失效
            // 20261031 ZJH 先收齐要搬的键
            for (auto it = map.cbegin(); it != map.cend(); ++it) {
                const QString strNewKey = vision::renamedResultKey(it.key(), strOld, strNew);  // 20261031 ZJH 这个键换名后的样子，不属于旧名为空
                if (!strNewKey.isEmpty()) vecMoves.push_back({it.key(), strNewKey});           // 20261031 ZJH 属于旧名才搬
            }
            // 20261031 ZJH 再逐个搬过去
            for (const auto& mv : vecMoves) map.insert(mv.second, map.take(mv.first));
        };
        rekey(m_mapLastScalars);  // 20261031 ZJH 试跑值表换前缀
        rekey(m_mapFullScalars);  // 20261111 ZJH S4 评审 I3：整组那一份也换
        rekey(m_mapLastImages);   // 20261031 ZJH 试跑图表换前缀
        if (m_setTrialStale.remove(strOld)) m_setTrialStale.insert(strNew);   // 20261112 ZJH 复审 N3：「来历不新鲜」记号跟着换名
        // 20261112 ZJH 走查修复二评审建议 2（名字复用）：工位「最近一次」检查项里属于旧名的项也跟着换名——名字只是标签，值不变；
        // 不换的话 A→B 后再把 C 改叫 A，旧 A 的项（现在属于 B）会被算到新 A 头上。新名下原有的项（同名被删掉的旧节点留下的）先清掉，免得「复活」
        m_vecTrialItems.erase(std::remove_if(m_vecTrialItems.begin(), m_vecTrialItems.end(), [&strNew](const abi::CheckItem& ci) { return ci.strNode == strNew; }), m_vecTrialItems.end());
        m_setTrialNoValue.remove(strNew);   // 20261112 ZJH 新名下的缺值记号一并清
        for (abi::CheckItem& ci : m_vecTrialItems) {
            if (ci.strNode == strOld) ci.strNode = strNew;                                      // 20261112 ZJH 节点名换成新名
            const QString strNewSource = vision::renamedResultKey(ci.strSource, strOld, strNew);   // 20261112 ZJH 来源「节点.字段」按结果键口径换名（不属于旧名为空）
            if (!strNewSource.isEmpty()) ci.strSource = strNewSource;
        }
        if (m_setTrialNoValue.remove(strOld)) m_setTrialNoValue.insert(strNew);   // 20261112 ZJH 缺值记号跟着换
        // 20260926 ZJH P3 复查 R15：跑的途中改名——这次运行是按派工那一刻的旧名组装的，结果回来会把刚换好前缀的两张表
        // 整份盖回旧名键（改名后的节点查不到值，旧名若被新拖入的节点占了，还会把旧节点的值算到它头上）。作废在途结果
        // （与换工位 / 应用同一个世代机制），并记下是改名作废的，结果回来时提示区说一句（见 onLocalRunFinished）。
        // busy() 在主线程上一直为真到 finished 送达为止（LocalFlowRunner 先清忙态再 emit），不会漏过「已跑完、结果在排队」
        // 20260926 ZJH P3 复查 R16：只在改名碰到**这次在跑的节点名**时作废——旧名在里面（在跑的节点被改了名），或新名在里面
        // （新名占了在跑结果里某个节点的名字，例如删掉在跑的 X、拖入新节点改名成 X，结果回来 X 的值会算到新节点头上）。
        // 派工之后才拖进来的节点改名，两头都不在里面，结果照常有效（新节点不在结果表里，按「没跑到」置灰）
        if (m_pLocalRunner->busy() && (m_setRunNames.contains(strOld) || m_setRunNames.contains(strNew))) {
            ++m_nLocalEpoch;  // 20261031 ZJH 世代号加一：在途结果作废
            m_nRenameStaleEpoch = m_nLocalEpoch;        // 20261031 ZJH 记下是改名作废的，回来时说一句
        }
        m_pCanvas->rewriteCopiedRefs(strOld, strNew);   // 20260926 ZJH D1-A2：「复制参数」剪贴内容里的引用跟着换名
        refreshResultView();  // 20261031 ZJH 结果页按新名字重摆
        applyImageView();     // 20261031 ZJH 画面切换器按新名字重摆
    });
    // 20261112 ZJH 走查修复二复审 N4：节点删掉（含撤销添加、重做删除）时，工位「最近一次」检查项、缺值记号、结果来历里按这个名字存的东西一并去掉——
    // 再拖一个同名新节点不会「复活」旧项（代价：撤销删除后这一项要等下一次运行才回来）
    m_model.setRemoveHook([this](const QString& strName) {
        m_vecTrialItems.erase(std::remove_if(m_vecTrialItems.begin(), m_vecTrialItems.end(), [&strName](const abi::CheckItem& ci) { return ci.strNode == strName; }), m_vecTrialItems.end());   // 20261112 ZJH 它的检查项
        m_setTrialNoValue.remove(strName);   // 20261112 ZJH 缺值记号
        m_setTrialStale.remove(strName);     // 20261112 ZJH 「来历不新鲜」记号
        m_mapRunSig.remove(strName);         // 20261112 ZJH 结果来历（同名新节点没有来历 = 不新鲜）
        m_mapPartialSig.remove(strName);     // 20261112 ZJH 部分结果来历
    });
    // 20260926 ZJH D1-A1：模型要知道**当前工位的方案流程**才算得出有效值（草稿对已有节点是装载时的旧值）。
    // 每次现取：换工位、换型之后 m_strStation / 方案都变了，拿指针存着会指错
    m_model.setLiveFlowProvider([this]() -> const vision::Flow* {
        // 20261031 ZJH 当前工位在方案里的那一份
        const vision::StationDef* pDef = m_solution.station(m_strStation);
        return pDef ? &pDef->flow : nullptr;  // 20261031 ZJH 返回它的流程，工位不在为空
    });
    // 20260926 ZJH D1-A2：画布把参数粘到已应用的节点上 → 直写方案（见 pasteParamsToLive）
    connect(m_pCanvas, &FlowCanvas::liveParamsPasteRequested, this, &FlowEditController::pasteParamsToLive);
    // 20260926 ZJH B5 后半：用户点了预览条的「底图 / 输入 / 输出」。记下想看哪张（下一轮自动重跑回来还按它摆），再换画面
    connect(m_pPreview, &PreviewStrip::imageViewChosen, this, [this](PreviewStrip::ImageView view, int nOutput) {
        m_nViewWanted = static_cast<int>(view);  // 20261031 ZJH 记下想看底图、输入还是输出
        const NodeImageViews views = currentImageViews();  // 20261031 ZJH 选中节点此刻能看的几张
        // 20261031 ZJH 想看输出时记下是哪个输出键，下标越界为空
        m_strOutputWanted = (nOutput >= 0 && nOutput < views.vecOutputs.size()) ? views.vecOutputs[nOutput].strKey : QString();
        applyImageView();                        // 20261031 ZJH 按想看的那张换画面
    });

    // 20260907 ZJH 属性面板三条信号：ROI 在图编辑、Button 参数（训练）、参数提交转发
    // 20260909 ZJH U1-d Task 6：第一条改为转交——「在图上编辑」不再由编辑器的预览条承接（那需要一整套图上
    // 会话），而是请设置窗口用它那张静态工作图去编辑（S5：窗口已撤，下面 09-30 的说法才是现状）。形状与当前值两个参数在这里**丢掉**是有意的：设置窗口
    // 自己会用同一份 PropertyModel 现查一遍（NodeSetupWindow::runAction 的 "roi" 分支），信号里带着一份可能
    // 已经过期的快照跨窗口传反而多一处会分叉的事实来源
    // 20260930 ZJH 用户 09-30：「在图上编辑不再弹出这个框」——改回在本类的预览条（调机态中央那张大图）上直接框，
    // 与框选条上点参数按钮走同一个 beginInlineRoiEdit。形状与当前值用面板发来的这份：它就是面板此刻显示着的那一行
    connect(m_pProps, &PropertyPanel::roiEditRequested, this,
            [this](const QString& strKey, const QString& strShape, const QVariantMap& roi) {
                beginInlineRoiEdit(strKey, strShape, roi);  // 20261031 ZJH 与框选条同一条路挂手柄
            });

    // 20260930 ZJH 大图框选的控制器与适配器（NodeSetupController 只用它的 ROI 链）。挂在 this 底下，随本类析构
    m_pSetupView = new PreviewStripSetupView(m_pPreview, this);
    // 20261102 ZJH 钉图 P2（P1 留下的）：训练存参考图（画区域即训练、「训练」按钮）取这个工位的调机图（按图像源转灰度），不取预览条当前帧——
    // 后者会跟着记录流变。大图上摆着图集那张的结果时交空：退回预览条当前帧（眼前那张）；没有调机图（相机还没出图）同样退回老路
    m_pSetupView->setWorkingImageFn([this]() -> HalconCpp::HImage {
        if (m_bOverrideShown || m_strStation.isEmpty()) return HalconCpp::HImage();   // 20261102 ZJH 图集那张 / 没有工位：走老路
        const vision::StationDef* pDef = m_solution.station(m_strStation);           // 20261102 ZJH 方案里的当前工位
        if (!pDef) return HalconCpp::HImage();                                        // 20261102 ZJH 工位没了：走老路
        // 20261111 ZJH G2：面板此刻指着的节点（训练按钮 / 画区域即训练 / 掩模参考图都为它存图）在第 2 路起的文件来源那一路时，存这一路钉住的图——
        // 原来一律存第一路的调机图，第 2 路的模板 / 掩模就画在第一路的图上、「全图」区域按第一路图幅算
        const QString strPanelNode = m_pProps ? m_pProps->node() : QString();         // 20261111 ZJH 面板上的节点（方案名）
        const QString strPanelDraft = strPanelNode.isEmpty() ? QString() : m_model.curNameOf(strPanelNode);   // 20261111 ZJH 草稿名
        const QString strRoute = routeSourceOf(strPanelDraft.isEmpty() ? m_strPreviewNode : strPanelDraft);   // 20261111 ZJH 这一路的图像源（空 = 第一路）
        if (!strRoute.isEmpty()) {
            const vision::Flow flowRoute = m_model.effectiveFlow();                   // 20261111 ZJH 草稿拓扑 + 方案现行参数
            const vision::FlowNode* pRouteNode = flowRoute.node(strRoute);            // 20261111 ZJH 这一路的图像源节点
            const PinnedImage pinRoute = pRouteNode ? secondaryPin(*pRouteNode) : PinnedImage();   // 20261111 ZJH 这一路钉住的图
            if (pinRoute.pFrame && pinRoute.pFrame->hoImage.IsInitialized()) {
                HalconCpp::HImage hoRoute = pinRoute.pFrame->hoImage;                 // 20261111 ZJH 原图（句柄）
                try {                                                                 // 20261111 ZJH 数通道、转灰度可能抛
                    // 20261111 ZJH 这一路的图像源开了「转灰度」（缺键按真）且多通道：转（同 pinSourceFrame / 图像源工具）
                    if (pRouteNode->params.value(QStringLiteral("toGray"), true).toBool() && hoRoute.CountChannels().L() > 1) hoRoute = hoRoute.Rgb1ToGray();
                } catch (HalconCpp::HException&) {                                    // 20261111 ZJH 转不了：照原图交
                }
                return hoRoute;                                                       // 20261111 ZJH 这一路的图
            }
            return HalconCpp::HImage();   // 20261111 ZJH 这一路取不到钉住的图（目录空 / 还没钉）：交空，调用方退回预览条当前帧的老路，不拿第一路的调机图顶替
        }
        const abi::FramePtr pFrame = pinSourceFrame(*pDef, ensurePinned(m_strStation), nullptr);   // 20261102 ZJH 调机图（图像源输出的那张）
        return pFrame ? pFrame->hoImage : HalconCpp::HImage();                        // 20261102 ZJH 有就交它
    });
    m_pSetup     = new NodeSetupController(m_solution, m_registry, *m_pSetupView, this);  // 20261031 ZJH 框选用的节点设置控制器，只用它的 ROI 链
    // 20261031 ZJH 给控制器装三个钩子：锁界面、提交 ROI、写提示（弹框父窗口在下面单独设）
    m_pSetup->setHooks(
        // 锁 / 解宿主界面：框的时候锁画布选中、禁工位下拉（换了节点或工位再点「确定」会把框写到别处）
        [this](bool bLock) { lockEditorUiForRoi(bLock); },
        // ROI 提交：只有 PropertyPanel::applyRoi 这一条路（钳制、拒绝提示、摘要回显、paramCommitted 全在那条线上）。
        // 控制器交回发起时钉住的工位 / 节点：面板此刻若指着别处（理论上锁住了不会发生），先指回去再提交——
        // 同名键（两把卡尺都叫 measureRoi）按「当前选中」提交会写错节点，而且不报错
        [this](const QString& strStation, const QString& strNode, const QString& strKey, const QVariantMap& roi) {
            // 20261031 ZJH 面板此刻没指着发起时的节点
            if (m_pProps->station() != strStation || m_pProps->node() != strNode) {
                QZ_LOGW("FlowEditController", QStringLiteral("ROI 提交目标与面板当前节点不一致，按发起时的 %1/%2 提交").arg(strStation, strNode));  // 20261031 ZJH 日志记下目标不一致
                showPanelNode(strStation, strNode);  // 20261031 ZJH 面板先指回发起时的节点
            }
            // 20261026 ZJH P2-d2：跟着上游基准走的工具——图上的框换回参考系再写（「完成」那一下写在会话收尾之后，所以按钉住的工位 / 节点 / 键认，不看 m_roiLive）
            if (!(m_roiBaseCtx.bActive && m_roiBaseCtx.strStation == strStation && m_roiBaseCtx.strNode == strNode && m_roiBaseCtx.strKey == strKey)) {
                m_pProps->applyRoi(strKey, roi);   // 20261026 ZJH 不换算：原样写
                return;            // 20261031 ZJH 已写
            }
            bool bBoxed = false;   // 20261026 ZJH 按外接框写的
            const QVariantMap roiWrite = vision::roiToBase(m_roiBaseCtx.strParamShape, vision::RoiShown{m_roiBaseCtx.strShownShape, roi}, m_roiBaseCtx.hoBase, &bBoxed);   // 20261026 ZJH 写进参数的那一份
            m_roiBaseCtx.bLastBoxed = bBoxed;   // 20261026 ZJH 提示要说
            PropertyModel model;   // 20261026 ZJH 参数此刻的值
            model.setNode(m_solution, m_registry, strStation, strNode);  // 20261031 ZJH 按方案与规格建行
            // 20261026 ZJH 来回换算只差舍入：不写（不白记一步审计、不白重跑）
            if (!sameRoiValue(model.value(strKey).toMap(), roiWrite, kRoiSameTol)) m_pProps->applyRoi(strKey, roiWrite);
            // 20261026 ZJH 评审 3：拖柄 / 改数字时按外接框写了（rect1 被转了）——不论这回写没写，柄与数值框都摆回存值、顶栏说一句（画完那条在 roiDrawn 里自己摆：那时柄还没挂上）
            if (bBoxed && m_roiLive.bActive && !m_roiLive.bDrawing && m_pPreview->view()->roiEditing()) resyncRoiToStored(strStation, strNode, strKey);
        },
        // 提示区：控制器的每句人话都落在编辑区顶栏
        [this](const QString& strText, bool bError) { m_pToolBar->setHint(strText, bError); });
    // 控制器弹框（极少：画模型区即训练时参考图写盘失败之类）的父窗口：预览条所在的顶层窗口，弹框跟着它在同一块屏
    m_pSetup->setParentWidgetFn([this]() -> QWidget* { QWidget* pScreen = setupScreenWidget(); return pScreen ? pScreen->window() : nullptr; });   // 20261111 ZJH S1 评审 I1：选中计算工具时预览条藏着，父窗口取规则面板所在的
    // 20261031 ZJH 会话开始或结束：互斥取样、锁按钮、收尾摆画面
    connect(m_pSetup, &NodeSetupController::sessionStateChanged, this, &FlowEditController::onRoiSessionStateChanged);
    // 20261031 ZJH 控制器改过参数：面板重读
    connect(m_pSetup, &NodeSetupController::paramsChanged, m_pProps, &PropertyPanel::refresh);
    // 20260930 ZJH 主界面就地编辑掩模 / 负区域（用户 09-30「后面都用这种模式」）：预览条自带的编辑条（新图形 / 加入 / 擦除 /
    // 还原 / 撤销 / 清空 / 完成 / 取消）接到控制器——与当时模板设置窗口那份逐条相同的接法（NodeSetupWindow 构造函数；S5 窗口已撤）
    connect(m_pPreview, &PreviewStrip::regionNewShape, m_pSetup, &NodeSetupController::onRegionNewShape);
    // 20261031 ZJH 编辑条「加入」：接下来的笔并进区域
    connect(m_pPreview, &PreviewStrip::regionAdd,      m_pSetup, &NodeSetupController::onRegionAdd);
    // 20261031 ZJH 编辑条「擦除」：接下来的笔从区域里减掉
    connect(m_pPreview, &PreviewStrip::regionErase,    m_pSetup, &NodeSetupController::onRegionErase);
    // 20261031 ZJH 编辑条「还原」：丢掉这一轮画的笔
    connect(m_pPreview, &PreviewStrip::regionRestore,  m_pSetup, &NodeSetupController::onRegionRestore);
    // 20261031 ZJH 编辑条「撤销」：撤掉上一笔
    connect(m_pPreview, &PreviewStrip::regionUndo,     m_pSetup, &NodeSetupController::onRegionUndo);
    // 20261031 ZJH 编辑条「清空」：连原有的一起清
    connect(m_pPreview, &PreviewStrip::regionClear,    m_pSetup, &NodeSetupController::onRegionClear);
    // 20261025 ZJH P2-b4a（评审 2）：掩模 / 负区域会话「完成」之前什么都不写——撤销那一步的括号就在点「完成」的那一刻开（接在控制器之前），
    // 控制器写完（成功那条路发 regionSessionFinished、在那边镜像之后收）；半成功、写不成弹框返回的，接在控制器之后的那一条当场收
    connect(m_pPreview, &PreviewStrip::regionFinish, this, [this] {
        if (!m_pSetup->regionSessionActive() || m_regionTarget.strNode.isEmpty()) return;   // 20261025 ZJH 不是本类开的会话
        // 20261031 ZJH 打开撤销括号，步名按掩模或负区域
        openUndoBracket(UndoBracketKind::Region, m_regionTarget.strStation, m_regionTarget.strNode,
                        m_regionTarget.bClutter ? tr("改「%1」的负区域").arg(m_regionTarget.strNode) : tr("改「%1」的掩模").arg(m_regionTarget.strNode));
    });
    // 20261031 ZJH 编辑条「完成」：控制器写盘并提交重训
    connect(m_pPreview, &PreviewStrip::regionFinish,   m_pSetup, &NodeSetupController::onRegionFinish);
    connect(m_pPreview, &PreviewStrip::regionFinish, this, [this] { closeUndoBracket(UndoBracketKind::Region); });   // 20261025 ZJH 见上
    // 20261031 ZJH 编辑条「取消」：控制器丢掉这一轮
    connect(m_pPreview, &PreviewStrip::regionCancel,   m_pSetup, &NodeSetupController::onRegionCancel);
    // 「完成」写盘并提交重训之后：镜像回多模板清单、通知别处刷新、自动运行到此看新掩模下的结果
    connect(m_pSetup, &NodeSetupController::regionSessionFinished, this, &FlowEditController::onRegionSessionFinished);
    // 预览条的「确定 / 取消」（框选条那两颗，与标题行那两颗同一对信号）→ 视图收尾；视图的结论 → 控制器
    // 20260930 ZJH 方案 G：「完成 / 取消」不再直接收视图——画框态还没有手柄（视图的 endRoiEdit 在那时什么都不做），
    // 「取消」还要退回开始前的值（松手就生效，中途已经写过），这两件事只有本类知道
    connect(m_pPreview, &PreviewStrip::roiAccept, this, &FlowEditController::onRoiAcceptClicked);
    // 20261031 ZJH 预览条「取消」：收掉并退回开始前的值
    connect(m_pPreview, &PreviewStrip::roiCancel, this, &FlowEditController::onRoiCancelClicked);
    // 20260930 ZJH 方案 G 松手就生效：视图定时读手柄，停住 / 松手时报「停住」→ 写进参数；还在拖时只刷数值框
    m_pPreview->view()->setRoiLiveReport(true);
    // 20261031 ZJH 手柄被拖动：数值框跟着走，停住或松手时写进参数
    connect(m_pPreview->view(), &HalconView::roiLiveChanged, this, [this](const QVariantMap& roi, bool bSettled) {
        if (!m_roiLive.bActive || m_roiLive.bDrawing) return;   // 不是本类发起的框选（兜底）
        m_pPreview->setRoiFields(m_roiLive.strShape, roi);      // 数值框跟着手柄走
        if (bSettled) commitRoiLive(roi);                        // 停住 / 松手：写进参数
    });
    // 20260930 ZJH 方案 G 拖拽画框：松手画成了 → 立刻写进参数（松手就生效），再挂手柄让用户微调
    connect(m_pPreview->view(), &HalconView::roiDrawn, this, [this](const QVariantMap& roi) {
        if (!m_roiLive.bActive || !m_roiLive.bDrawing) return;  // 20261031 ZJH 不在拖新框：不是这一路
        m_roiLive.bDrawing = false;                   // 20261031 ZJH 新框画成了，转成调手柄
        commitRoiLive(roi);  // 20261031 ZJH 松手就写进参数
        // 20261026 ZJH P2-d2：跟着定位走的工具——柄按写进去的值（参考系）换回这一帧摆（rect1 跟着转过的定位摆成转框：运行时就是那个框）
        QString strShownShape = m_roiLive.strShape;   // 20261026 ZJH 摆柄的形状
        QVariantMap roiShown = roi;                   // 20261026 ZJH 摆柄的值
        // 20261031 ZJH 跟着定位走：按写进去的值换回这一帧摆柄
        if (m_roiBaseCtx.bActive) {
            const vision::RoiShown shown = storedRoiShown(m_roiLive.strStation, m_roiLive.strNode, m_roiLive.strKey);   // 20261026 ZJH 写进去的值换到这一帧
            strShownShape = shown.strShape;               // 20261031 ZJH 换算后的形状
            roiShown = shown.roi;  // 20261031 ZJH 换算后的值
            m_roiBaseCtx.strShownShape = strShownShape;   // 20261026 ZJH 之后拖柄 / 改数字按这个形状换回去
            m_roiLive.strShape = strShownShape;           // 20261026 ZJH 数值框跟着这个形状
        }
        // 挂手柄：控制器钉目标、自动冻结（已冻就不重复）、亮完成 / 取消、锁界面（已锁，幂等）
        m_pSetup->setTarget(m_roiLive.strStation, m_roiLive.strNode);
        m_pSetup->onRoiEditRequested(m_roiLive.strKey, strShownShape, roiShown);  // 20261031 ZJH 挂手柄、冻结、亮完成与取消
        if (!m_pPreview->view()->roiEditing()) {   // 挂不上（窗口没就绪等）：框已经写进去了，就此收尾
            finishRoiLive();                       // 20261031 ZJH 挂不上：就此收尾
            return;  // 20261031 ZJH 不往下摆
        }
        m_pPreview->setRoiFields(strShownShape, roiShown);          // 20261031 ZJH 数值框填上摆柄的值
        QString strHint = tr("已写进「%1」。拖手柄或改上面的数字微调，松手就生效；好了点「完成」，「取消」退回框之前").arg(m_roiLive.strLabel);   // 20261026 ZJH 提示
        if (m_roiBaseCtx.bActive) strHint += roiBaseHintSuffix();   // 20261026 ZJH P2d-4：说一句框跟着定位（按外接框写了也说）
        m_pToolBar->setHint(strHint, false, true);                  // 20261031 ZJH 顶栏挂着操作说明，收尾前不自清
    });
    // 20260930 ZJH 方案 G 数值框：用户改了数 → 把手柄挪过去并写进参数
    connect(m_pPreview, &PreviewStrip::roiFieldsEdited, this, [this](const QVariantMap& roi) {
        if (!m_roiLive.bActive || m_roiLive.bDrawing) return;  // 20261031 ZJH 不在调手柄：不写
        if (!m_pPreview->view()->setCurrentRoi(roi)) return;   // 挪不了（多边形 / 不在编辑态）：不写
        m_roiBaseCtx.bResynced = false;   // 20261026 ZJH 评审 3：钩子按外接框写了会自己摆回存值
        commitRoiLive(roi);               // 20261031 ZJH 写进参数
        if (!m_roiBaseCtx.bResynced) m_pPreview->setRoiFields(m_roiLive.strShape, roi);   // 按写进去的值重摆（小数位数等；钩子摆过了就不再按输入盖回去）
    });
    // 20261031 ZJH 视图交出最后的框：控制器提交
    connect(m_pPreview->view(), &HalconView::roiEdited,        m_pSetup, &NodeSetupController::onRoiEdited);
    // 20261031 ZJH 视图取消了编辑：控制器收尾
    connect(m_pPreview->view(), &HalconView::roiEditCancelled, m_pSetup, &NodeSetupController::onRoiEditCancelled);
    // 框选条：常驻（没有可框的参数也在，版面不跳）；点参数按钮 = 开始框它
    m_pPreview->setRoiBarEnabled(true);
    // 20261031 ZJH 框选条点了区域：开始框它
    connect(m_pPreview, &PreviewStrip::roiToolClicked, this, &FlowEditController::onRoiToolClicked);
    // 20261102 ZJH 钉图 P1：调机图条常驻（芯片 +「‹ 上一张」「下一张 ›」「从文件打开…」「用最新一帧」）；做不成的原因各自写在顶栏
    m_pPreview->setSetupBarEnabled(true);
    // 20261111 ZJH S4b：「看第几个」（同条上、芯片右边）：用户选了第 k 个 → 记下并只重跑那一个
    connect(m_pPreview, &PreviewStrip::instanceChosen, this, &FlowEditController::onInstanceChosen);
    // 20261102 ZJH 上一张 / 下一张
    connect(m_pPreview, &PreviewStrip::setupStepRequested, this, [this](int nDelta) {
        QString strWhy;                      // 20261102 ZJH 换不了的原因（顶栏已写）
        stepSetupImage(nDelta, &strWhy);     // 20261102 ZJH 同目录前后翻
    });
    // 20261102 ZJH 从文件打开…
    connect(m_pPreview, &PreviewStrip::setupOpenRequested, this, [this] {
        QString strWhy;                      // 20261102 ZJH 换不了的原因（顶栏已写；取消不写）
        openSetupImageFile(&strWhy);         // 20261102 ZJH 选一张钉上
    });
    // 20261102 ZJH 用最新一帧
    connect(m_pPreview, &PreviewStrip::setupLatestRequested, this, [this] {
        QString strWhy;                      // 20261102 ZJH 换不了的原因（顶栏已写）
        pinLatestFrame(&strWhy);             // 20261102 ZJH 钉最新一帧、存成配方资产
    });
    // 20261102 ZJH 钉图 P4b（用户 11-02「我的曲线图你怎么搞没了」）：大图下面幅值曲线上拖阈值线松手——走工作区同一条写口
    // （校验 / 钳位 / 热更新 / 审计、一步撤销、改了就重算）；写不进去 setParamValue 自己红字说原因，曲线下一轮按方案里的值摆回
    connect(m_pPreview, &PreviewStrip::profileThresholdChanged, this, [this](double dThreshold) {
        if (m_strPreviewNode.isEmpty()) return;   // 20261102 ZJH 没有选中的工具：无处可写
        setParamValue(m_strPreviewNode, QStringLiteral("threshold"), dThreshold, nullptr);   // 20261102 ZJH 写阈值
    });
    // 20261103 ZJH 卡尺波形图上单击一个峰：锁定那条边（同 DEMO lockCaliperToEdge），一步撤销、改了就跑
    connect(m_pPreview, &PreviewStrip::waveClicked, this, [this](double dT) {
        QString strWhy;   // 20261103 ZJH 没锁成的原因（顶栏已写）
        lockCaliperEdge(m_strPreviewNode, dT, &strWhy);
    });
    // 20261012 ZJH Q5 easyTouch：「取样」开关、「调优」按钮；视图的悬停 / 离开 / 单击；Esc 退出
    connect(m_pPreview, &PreviewStrip::touchToggled, this, [this](bool bOn) {
        QString strWhy;          // 20261012 ZJH 开不了的原因（顶栏已写、按钮已摆回）
        setTouch(bOn, &strWhy);  // 20261031 ZJH 开或关取样
    });
    // 20261031 ZJH 「调优」按钮：一键调优当前工具
    connect(m_pPreview, &PreviewStrip::tuneClicked, this, [this] {
        QString strWhy;          // 20261012 ZJH 没调成的原因（顶栏已写）
        tuneCurrent(&strWhy);    // 20261031 ZJH 调优选中的工具
    });
    // 20261031 ZJH 视图上悬停：算建议并画预览
    connect(m_pPreview->view(), &HalconView::touchHover, this, &FlowEditController::onTouchHover);
    // 20261031 ZJH 光标离开大图：建议作废、预览清掉
    connect(m_pPreview->view(), &HalconView::touchHoverLeft, this, [this] {
        if (!m_touch.bActive) return;                                            // 20261012 ZJH 不是本类开的取样
        m_touch.last = vision::touch::TouchProposal();                           // 20261012 ZJH 光标离开：建议作废
        m_pPreview->view()->setTouchPreview({}, HalconView::TouchShade::None);   // 20261012 ZJH 预览清掉
    });
    // 20261031 ZJH 视图上单击：写进建议
    connect(m_pPreview->view(), &HalconView::touchClicked, this, &FlowEditController::onTouchClicked);
    // 20261012 ZJH Q5-T6：取样 / 一键调优写过的键高亮几秒——工作区页签按草稿名、属性面板按方案名
    connect(this, &FlowEditController::paramsTuned, this, [this](const QString& strStation, const QString& strNode, const QStringList& lstKeys) {
        if (m_pWorkspace) m_pWorkspace->setTunedKeys(strNode, lstKeys);    // 20261031 ZJH 工作区页签按草稿名高亮
        const vision::StationDef* pDef = m_solution.station(strStation);   // 20261012 ZJH 方案里这个工位
        const QString strLive = pDef ? m_model.liveTargetOf(strNode, pDef->flow, nullptr) : QString();   // 20261012 ZJH 草稿名换方案名
        if (!strLive.isEmpty()) m_pProps->setTunedKeys(strStation, strLive, lstKeys);                    // 20261031 ZJH 属性面板按方案名高亮
    });
    m_pTouchEsc = new QShortcut(QKeySequence(Qt::Key_Escape), m_pPreview);   // 20261012 ZJH 挂在预览条上：随它进主窗口
    m_pTouchEsc->setObjectName(QStringLiteral("touchEscShortcut"));          // 20261012 ZJH 用例按名字找
    m_pTouchEsc->setContext(Qt::WindowShortcut);                             // 20261012 ZJH 焦点在主窗口哪里都算（大图不拿焦点）
    m_pTouchEsc->setEnabled(false);                                          // 20261012 ZJH 取样开着才启用
    // 20261031 ZJH Esc：退出取样
    connect(m_pTouchEsc, &QShortcut::activated, this, [this] { endTouch(tr("已退出取样")); });
    // 20261031 ZJH 属性面板的按钮参数被点：训练、掩模等
    connect(m_pProps, &PropertyPanel::buttonPressed,    this, &FlowEditController::onPropButton);
    // 20260907 ZJH 简报 Step 6：面板只知道"哪个键提交了"，工位/节点要由本类补上——补的是面板此刻的
    // station()/node()，那正是刚被改的那个节点（提交是同步发生的，中间没有机会切换选中）
    connect(m_pProps, &PropertyPanel::paramCommitted, this, [this](const QString& strKey) {
        emit paramCommitted(m_pProps->station(), m_pProps->node(), strKey);  // 20261031 ZJH 补上工位与节点再通知外面
        afterParamWritten(m_pProps->station(), m_pProps->node(), strKey);   // 20261021 ZJH Q17：善后抽成一份（工作区写口同用；原来几步的注释随它搬过去）
        // 20261025 ZJH P2-b：右栏面板直写方案——事后登记成撤销栈里的一步（改前 = 会话上一次认得的方案）。评审 5：排在善后之后——
        // 善后里若也写方案，算进这一步的「改后」，不然下一次撤销会当成栈外写入清栈。
        // 20261025 ZJH P2-b4a：就地框选 / 训练 / 掩模会话开着——收尾时整个会话一起登记，这一下不单独登记；
        // 评审 6：但当场认下来——是这一步自己的写入，别处这时登记 / 核对既不把它当成栈外写入，也不把它吞进它们那一步
        if (m_pUndoSession && m_undoBracket.eKind != UndoBracketKind::None) {
            m_pUndoSession->acknowledge();  // 20261031 ZJH 当场认下：是这一步自己的写入
        } else if (m_pUndoSession) {        // 20261031 ZJH 没开括号
            // 20261031 ZJH 登记成一步，同一个键连着改合成一步
            m_pUndoSession->recordApplied(tr("改「%1」的 %2").arg(m_pProps->node(), strKey),
                                          m_pProps->station() + QLatin1Char('/') + m_pProps->node() + QLatin1Char('/') + strKey);   // 20261025 ZJH 同一个键连着改合成一步
        }
        // 20260925 ZJH A8：本地结果态下改参自动重跑本节点（见 scheduleAutoRun）。
        // 20260925 ZJH P3 复查 R7：本地试跑跑的是草稿（flowForApply），要草稿里的名字；面板上的是方案名，改过名时两者不同
        scheduleAutoRun(m_strPreviewNode.isEmpty() ? m_pProps->node() : m_strPreviewNode);
        refreshWorkspace();   // 20261011 ZJH Q2b-T5：面板改了参数，工作区的页签值跟上
    });
    // 20260925 ZJH A8：改参自动重跑的去抖。300 ms（总体计划 M1-T4；原与节点设置窗口同一个数，S5 窗口已撤）：
    // 拖一个数字框会连发几十次提交，停手 0.3 秒才跑，手感上就是"松手即刷新"
    // 20261004 ZJH 改了就生效：画布同步（0 ms，合并同一轮事件里的几次改动）与运行跟上（产线在跑时停手 1.5 s）两个单发计时器
    m_pSyncTimer = new QTimer(this);
    m_pSyncTimer->setSingleShot(true);  // 20261031 ZJH 单发：起一次只到点响一次
    m_pSyncTimer->setInterval(0);       // 20261031 ZJH 0 毫秒：事件循环转回来就同步
    connect(m_pSyncTimer, &QTimer::timeout, this, [this] { applyTopology(); });   // 失败原因 applyTopology 自己写在顶栏
    m_pRebuildTimer = new QTimer(this);  // 20261031 ZJH 运行跟上的停手计时器
    m_pRebuildTimer->setSingleShot(true);  // 20261031 ZJH 单发：起一次只到点响一次
    m_pRebuildTimer->setInterval(1500);    // 20261031 ZJH 停手 1.5 秒再重装
    // 20261031 ZJH 到点：产线仍在跑就重装运行
    connect(m_pRebuildTimer, &QTimer::timeout, this, &FlowEditController::onRuntimeFollowTimer);
    m_pAutoRunTimer = new QTimer(this);    // 20261031 ZJH 改参自动重跑的去抖计时器
    m_pAutoRunTimer->setSingleShot(true);  // 20261031 ZJH 单发：起一次只到点响一次
    m_pAutoRunTimer->setInterval(300);     // 20261031 ZJH 停手 0.3 秒再跑
    // 20261031 ZJH 到点：还在本地结果态且节点还在才跑
    // 20261102 ZJH 钉图 P2：到点做的事搬进 runAutoNow（门槛从「本地结果态」放宽到「调机画面露着且有调机图」，忙时记「跑完再跑一次」）
    connect(m_pAutoRunTimer, &QTimer::timeout, this, &FlowEditController::runAutoNow);
    // 20261102 ZJH 钉图 P2：自动重算 300 ms 还没回来才在顶栏挂忙态那句（跑得快就不出，免得每改一下都把别的提示顶掉）
    m_pQuietHintTimer = new QTimer(this);        // 20261102 ZJH 忙态提示的延时计时器
    m_pQuietHintTimer->setSingleShot(true);      // 20261102 ZJH 单发
    m_pQuietHintTimer->setInterval(300);         // 20261102 ZJH 300 ms
    // 20261102 ZJH 到点：这一轮自动重算还在跑才挂
    connect(m_pQuietHintTimer, &QTimer::timeout, this, [this] {
        if (!m_bLocalQuiet || !m_pLocalRunner->busy()) return;   // 20261102 ZJH 已经回来了 / 跑的不是自动重算：不挂
        m_strQuietHint = m_strQuietRunning;                       // 20261102 ZJH 记下这句（回来时没错就撤掉它）
        m_pToolBar->setHint(m_strQuietRunning, false, true);      // 20261102 ZJH 挂着，跑完收
    });

    // 20260927 ZJH ③ P3：「试跑真发」。开关只发「想要」，状态由这里回写；10 分钟没有真发自动关（与闲置登出设置无关——
    // 那个缺省是关的，工程师走开留下的开关不能一直待发）；开着时每秒刷一次芯片上的链路状态
    connect(m_pToolBar, &EditorToolBar::liveToggleRequested, this, &FlowEditController::onLiveToggleRequested);
    // 20261102 ZJH 钉图 P4a（用户 11-02「开关保持开，调机画面放个可见开关」）：顶栏「改了就跑」——起始按设置摆，点了走 onAutoRunToggled
    m_pToolBar->setAutoRunState(AppSettings::autoRunOnChange());
    connect(m_pToolBar, &EditorToolBar::autoRunToggled, this, &FlowEditController::onAutoRunToggled);
    m_pLiveDisarm = new QTimer(this);  // 20261031 ZJH 试跑真发的自动关闭计时器
    m_pLiveDisarm->setSingleShot(true);                    // 20261031 ZJH 单发：起一次只到点响一次
    m_pLiveDisarm->setInterval(10 * 60 * 1000);            // 20261031 ZJH 10 分钟没有真发就关
    // 20261031 ZJH 到点：按超时撤防关掉真发
    connect(m_pLiveDisarm, &QTimer::timeout, this, [this] {
        resetTrialSend(QStringLiteral("超时撤防：10 分钟没有真发"),   // 进审计（i18n: skip）
                       tr("超时撤防：10 分钟没有真发"));
    });
    m_pLiveStatusTimer = new QTimer(this);                 // 20261031 ZJH 真发状态芯片的刷新计时器
    m_pLiveStatusTimer->setInterval(1000);                 // 20261031 ZJH 每秒刷一次
    // 20261031 ZJH 到点：刷新芯片上的链路状态
    connect(m_pLiveStatusTimer, &QTimer::timeout, this, &FlowEditController::refreshLiveStatus);
    m_pToolBar->setLiveSwitchAvailable(false, tr("这台机器没有接通试跑真发"));   // setTrialComm 注入之后才可用

    // 20260909 ZJH U1-d Task 6：预览条在编辑器里只剩「冻结」这一条信号。删掉的是三组：
    //   ① roiAccept / roiCancel（确定/取消按钮 → endRoiEdit）——按钮已藏，本窗口也不再有 ROI 编辑可结束；
    //   ② HalconView::roiEdited / roiEditCancelled → 控制器两个槽——编辑器不再发起 ROI 编辑，这两条永不触发；
    //   ③ 区域编辑条六个动作按钮 → 控制器六个槽——区域条在编辑器里保持隐藏，同样永不触发。
    // 三组的落点当时全部转移到 NodeSetupWindow（那边逐条重新接了同样的信号），编辑器留着只会是死连接（20261111 ZJH S5 评审 S3：窗口已撤；09-30 起这几组连接又接回了本类，见上面 beginInlineRegion 一带）

    // 20260907 ZJH 工位表只装本地执行的工位（strExecutor=="local"）：从机工位不在本机跑，编辑它的拓扑之后
    // 本机既无法应用也无法试跑（同 RunWindow 给 RailBar 喂工位表的既有口径）。空方案时表为空，
    // EditorToolBar::setStations 内部处理成"下拉留空、不发 stationChanged"，m_strStation 就一直是空串
    QStringList lstStations;
    // 20261031 ZJH 只收本机执行的工位
    for (const vision::StationDef& station : m_solution.stations) {
        if (station.strExecutor == QStringLiteral("local")) lstStations << station.strName;  // 20261031 ZJH 执行者是本机才收
    }
    m_pToolBar->setStations(lstStations);  // 20261031 ZJH 工位下拉按这张表填
}

// 20260922 ZJH 窗口收敛第②步：把部件交给宿主（运行画面调机态）去摆。见头文件那段理由。
// 返回裸 QWidget* 而不是具体类型——宿主只需要"把它放进某个格子"，不需要认识 FlowCanvas 是什么；
// 真正会用到具体类型的操作（选中节点、重建场景、装行）全都还在本类里
// 20260922 ZJH 「把自己摆到用户眼前」。窗口收敛第②步之前这里就是 show+raise+activateWindow 三句，
// openStation 里出现四次。收成一个壳是为了**让"部件已交出去就别再摆窗口"只写一处**——
// 交出去之后本窗口是个不露面的控制器，show() 它会凭空弹出一个空壳窗口（部件都不在里面了），
// 那比不摆更糟。四个出口漏掉任何一个都会漏出这个空壳
void FlowEditController::surfaceSelf() {
    if (m_bPanelsDetached) return;   // 部件归宿主摆，本窗口不再露面
    show();  // 20261031 ZJH 显示窗口
    raise();  // 20261031 ZJH 提到最前
    activateWindow();                // 20261031 ZJH 激活拿焦点
}

QWidget* FlowEditController::toolBoxWidget()  const { return m_pToolBox; }  // 20261031 ZJH 工具箱部件
QWidget* FlowEditController::canvasWidget()   const { return m_pCanvas; }   // 20261031 ZJH 节点画布部件
QWidget* FlowEditController::previewWidget()  const { return m_pPreview; }  // 20261031 ZJH 预览条部件
// 20260925 ZJH B2：交出页签容器（参数｜结果）。20260930 ZJH 调机界面改版：交出去之后还多一页「流程」（见 setPanelsDetached）
// 20261104 ZJH S2：「流程」那一页撤了（清单进工具流程区），这里只剩「参数｜结果」
QWidget* FlowEditController::propsWidget()    const { return m_pPropsTabs; }
QWidget* FlowEditController::toolBarWidget()  const { return m_pToolBar; }    // 20261031 ZJH 编辑器顶栏部件
QWidget* FlowEditController::toolFlowWidget() const { return m_pToolFlow; }   // 20261011 ZJH Q2b-T4
QWidget* FlowEditController::workspaceWidget() const { return m_pWorkspace; }  // 20261011 ZJH Q2b-T5

// 20261031 ZJH 画布当前单选的节点，多选或没选为空
QString FlowEditController::currentNode() const {
    // 20260923 ZJH 画布的单选就是答案；多选或没选一律返回空串（FlowCanvas::selectedNode 的既有约定）
    return m_pCanvas ? m_pCanvas->selectedNode() : QString();
}

// 20261031 ZJH 画布缩放到装得下全部节点
void FlowEditController::fitCanvas() {
    if (m_pCanvas) m_pCanvas->fitAll();  // 20261031 ZJH 画布在才缩放
}

// 20261031 ZJH 参数写进方案之后的善后：输入图待应用撤掉、角标、框选条、调机图跟上
void FlowEditController::afterParamWritten(const QString& strStation, const QString& strNode, const QString& strKey) {
    // 20260926 ZJH D1-A1：明确改了输入图键 = 后写者，撤掉画布对它的「待应用」绑定（这里是方案名，按方案名撤：D1-R1）
    if (strKey == QStringLiteral("imageFrom")) m_model.dropImagePendingLive(strNode);
    if (strKey == QLatin1String("unit") && strStation == m_strStation) noteUnitChanged(strStation, strNode);   // 20261111 ZJH G4：几何运算输出单位改了：已在 CPK 统计里就在顶栏提示（不拦写）
    m_pCanvas->refreshNodeBadges();   // 20260926 ZJH D1-A1：改参撤掉了方案里的「尚未设定」标记，角标跟上
    refreshRoiTools();   // 20260930 ZJH 改的若是形状枚举这类开关，哪几个区域参数可框跟着变
    if (strKey == QLatin1String("method")) refreshTouchState();   // 20261103 ZJH 卡尺换了找边方法：自动档「调优」灰着、阈值档放开，当场重摆
    // 20261102 ZJH 钉图 P4b：阈值改了（框里输入 / 拖曲线上的线 / 撤销）——曲线上的阈值线当场挪过去（候选过不过阈值的配色跟着变，不等重算）
    // 20261104 ZJH P3c：不只阈值——卡尺波形顶上的标题写着找边方法、σ、信噪比门槛、量测模式，改了哪个都当场跟上（不等重算；重算回来再按新结果写一遍）
    if (strStation == m_strStation) refreshProfileChart();
    // 20261102 ZJH 钉图 P1：当前工位图像源的调机图参数写了（换图按钮那一下；撤销 / 重做把它换回去也走这里）——
    // 调机图按参数重定（换图按钮那一下事先已钉好、签名对得上，不重读），上一张图上的试跑结果作废，大图换上新图、在它上面整条跑一遍
    if (strKey == QLatin1String("setupImage") && strStation == m_strStation) {
        const vision::StationDef* pDef = m_solution.station(strStation);       // 20261102 ZJH 方案里这个工位
        // 20261102 ZJH 只认认定来源的那个图像源（第二个起的图像源的调机图只在跑的时候各钉各的）
        if (pDef && strNode == primarySourceNode(*pDef)) {
            const PinnedImage pin = ensurePinned(strStation);                   // 20261102 ZJH 此刻的调机图
            leaveLocalResult();                                                 // 20261102 ZJH 旧图上的结果作废（在途那一轮也作废：它跑的是旧图）
            showPinOnPreview(pin);                                              // 20261102 ZJH 大图先换上新图（跑完结果再盖上来）
            refreshSetupBar();                                                  // 20261102 ZJH 芯片与按钮
            queuePinnedRun(pinName(pin));                                       // 20261102 ZJH 排一次整条跑（通信只拦截）
        } else if (pDef) {
            // 20261111 ZJH 多图像源调机图：第 2 路起的文件 / 文件夹来源图像源的 setupImage 写了（第 2 路换图那一下；撤销 / 重做把它换回去也走这里）——
            // 那一路按参数重定（secondaryPin 现读），旧图上的结果作废、大图换上新图（选中节点在这一路时）、整条跑一遍
            const vision::FlowNode* pRouteNode = pDef->flow.node(strNode);      // 20261111 ZJH 方案里这个图像源节点
            bool bSecondFile = false;                                           // 20261111 ZJH 它是不是第 2 路起的文件 / 文件夹来源
            if (pRouteNode && pRouteNode->strType == QLatin1String("ImageSource")) {
                const QString strKind = pRouteNode->params.value(QStringLiteral("source")).toString();   // 20261111 ZJH 来源键
                const bool bDiskKind = strKind == QLatin1String("file") || strKind == QLatin1String("folder");   // 20261111 ZJH 读盘来源
                // 20261111 ZJH 第一路 = 第一个启用的图像源（同 secondaryPinFrames 的口径，enabledImageSourcesOf）；它自己要是启用着、又不是第一个，才是第 2 路起的
                const QStringList lstSources = vision::enabledImageSourcesOf(pDef->flow);   // 20261111 ZJH 启用着的图像源
                bSecondFile = bDiskKind && lstSources.contains(strNode) && lstSources.first() != strNode;
                // 20261111 ZJH 相机路（多相机工位第 2 路起的相机来源）也各有自己的调机图：它的 setupImage 写了（用最新一帧 / 从文件打开 / 撤销 / 重做）同样善后
                if (!bSecondFile) bSecondFile = isCameraRoute(pDef->flow, strNode);
                // 20261111 ZJH 这个键本身不进第一路分支（上面的 primarySourceNode 认的就是第一个启用的）
            }
            if (bSecondFile) {
                const PinnedImage pinRoute = secondaryPin(*pRouteNode);             // 20261111 ZJH 这一路此刻的调机图
                leaveLocalResult();                                                 // 20261111 ZJH 旧图上的结果作废（内部把大图摆回底图：选中的是这一路的节点时已是这一路的新图）
                refreshSetupBar();                                                  // 20261111 ZJH 芯片与按钮
                queuePinnedRun(pinName(pinRoute));                                  // 20261111 ZJH 排一次整条跑（通信只拦截）
            }
        }
    }
}

// 20261111 ZJH G4：几何运算（GeoCalc）的输出单位改了（见头文件）。strNode 是方案里的节点名。
// 条件：度量值已在本工位的 CPK 统计项里——统计项里的数据与规格是按旧单位记的，单位一变像素与毫米会混在同一统计项里；不自动改用户在 CPK 页填的规格，只提示。
// 顶栏提示（几秒自清），不弹框、不拦写、运算照算。
// 注：原来还有 G3「切到毫米而节点不在第一路、毫米值按工位那一份标定换算、可能不可信」那一条——检测工位每台相机各一份标定落地后，毫米值按这一路自己的标定换算，
// 没标定 / 跨相机由几何运算运行时报错说清（ConfigError + 宿主给的原因），不在改单位的那一下提示，已撤
void FlowEditController::noteUnitChanged(const QString& strStation, const QString& strNode) {
    const vision::StationDef* pDef = m_solution.station(strStation);               // 20261111 ZJH 方案里的这个工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;     // 20261111 ZJH 方案里的这个节点
    if (!pNode || pNode->strType != QLatin1String("GeoCalc")) return;              // 20261111 ZJH 只管几何运算
    // 20261111 ZJH G4：度量值已在 CPK 统计项里
    if (cpkQuickState(m_solution, m_registry, strStation, strNode, QStringLiteral("value")) != CpkQuickState::Added) return;   // 20261111 ZJH 不在统计项里：没有要说的
    // 20261111 ZJH 红字：要核对规格
    m_pToolBar->setHint(tr("「%1」已在 CPK 统计里，单位变了：请到 CPK 页核对规格并清掉旧数据").arg(strNode), true);
}

// 20261101 ZJH P1-3 后续（主控 11-01）：strCur 这一路上游此刻与记下试跑基准那一刻是不是同一条——上游节点集合、每一跳的前驱（含先后：首前驱给基准）、
// 类型、启用、参数都没变才算。插入 / 删除 / 换位 / 改连线 / 改名，或改了上游（定位工具及它读的图）的参数，都会让那一轮记的基准不再是现在这条链给的。
// 只看 strCur 自己的上游：并列支路上加工具、改自己的参数（画自己的框）不作废
bool FlowEditController::baseChainSame(const vision::Flow& flowNow, const QString& strCur) const {
    const QSet<QString> setUp = flowNow.ancestorsOf(strCur);           // 20261101 ZJH 此刻的上游
    if (setUp != m_flowBases.ancestorsOf(strCur)) return false;        // 20261101 ZJH 上游换了人（插入 / 删除 / 改连线）：不是同一条
    QSet<QString> setCheck = setUp;                                     // 20261101 ZJH 要逐个核的节点：上游全部……
    setCheck.insert(strCur);                                           // 20261101 ZJH ……加它自己（前驱、类型、启用；参数不核）
    // 20261101 ZJH 逐个核
    for (const QString& strName : setCheck) {
        const vision::FlowNode* pNow = flowNow.node(strName);         // 20261101 ZJH 此刻的
        const vision::FlowNode* pThen = m_flowBases.node(strName);    // 20261101 ZJH 记基准那一刻的
        if (!pNow || !pThen) return false;                            // 20261101 ZJH 有一边没有：不是同一条
        if (pNow->strType != pThen->strType || pNow->bEnabled != pThen->bEnabled) return false;   // 20261101 ZJH 换了类型 / 停用启用：基准接力变了
        if (flowNow.predecessors(strName) != m_flowBases.predecessors(strName)) return false;     // 20261101 ZJH 前驱换了或换了先后（首前驱给基准）
        if (strName != strCur && pNow->params.toJson() != pThen->params.toJson()) return false;   // 20261101 ZJH 上游参数改了：定位可能不一样了
    }
    return true;   // 20261101 ZJH 同一条
}

// 20261031 ZJH 部件交给宿主摆或收回：顶栏收品牌字，流程清单装进右栏页签（20261104 ZJH S2：改装进工具流程区「列表」那一页）
void FlowEditController::setPanelsDetached(bool bDetached) {
    m_bPanelsDetached = bDetached;  // 20261031 ZJH 记下部件归不归宿主
    // 20260922 ZJH 部件交出去 = 工具栏从"独立窗口的顶栏"变成"主窗口里的一条"，
    // 品牌字与主题按钮就重复了，收掉。见 EditorToolBar::setEmbedded
    if (m_pToolBar) m_pToolBar->setEmbedded(bDetached);
    // 20260930 ZJH 调机界面改版（用户 09-30 效果图：左 判定+五步+工具｜中 图像+画布｜右 属性通高）：
    // 交出去之后「流程」清单不再单独占格子，装进右栏页签当第三页「参数｜结果｜流程」。
    // 为什么进右栏而不是左栏：它是四列表（序/节点/结果/耗时），左栏只有 2 列宽，结果与耗时会被挤掉，
    // 而调参时要盯的恰恰是耗时那一列；右栏 3 列宽，与它原先在底带里占的宽度一样。
    // 清单是普通部件（不含原生窗口），换父无妨——「只许启动期换一次父」那条约束只管预览条里的 HALCON 窗口
    // 20261104 ZJH S2（设计 2026-11-03-quartz-field-layout-design §4 P1「左栏」：工具流程缺省显示 FlowListView，标题栏可切「列表 / 画布」）：
    // 上面那段 09-30 的去处作废——右栏页签容器早就不上屏了（Q17-P3），清单一直躺在看不见的「流程」页里。交出去时改装进工具流程区当「列表」那一页，
    // 缺省就看它（左栏 3 列宽：清单行改成小卡片，状态 / 名字 / 类别 / 一行结果 / 耗时两行摆得下）；收回来照旧放回左栏工具箱底下，独立编辑器的样子不变
    if (!m_pToolFlow || !m_pFlowList) return;   // 构造期之前被调到（不会发生）：什么都不动
    // 20261031 ZJH 交出去
    if (bDetached) {
        // 交出去：没装过才装（setListView 同一个清单重复交不会多出一页）
        if (m_pToolFlow->listView() != m_pFlowList) {
            m_pToolFlow->setListView(m_pFlowList);            // 20261104 ZJH 换父进工具流程区（普通部件，换父无妨）
            m_pToolFlow->setFlowMode(ToolFlowMode::List);     // 20261104 ZJH 宿主接管时缺省「列表」（只在第一次交出去时定，之后用户切的看法留着）
        }
        m_pFlowList->setHosted(true);                         // 20261104 ZJH 「流程」标题与底部合计让给工具流程区
    } else if (m_pToolFlow->listView() == m_pFlowList) {      // 20261031 ZJH 收回来且清单在工具流程区里
        // 收回来（独立窗口版面）：从工具流程区摘下，放回左栏工具箱底下原来那格
        m_pToolFlow->setListView(nullptr);                    // 20261104 ZJH 摘下（工具流程退回画布）
        m_pFlowList->setHosted(false);                        // 20261104 ZJH 标题与合计回来
        if (m_pLeftSplit) m_pLeftSplit->addWidget(m_pFlowList);  // 20261031 ZJH 放回左栏工具箱底下
        m_pFlowList->show();                                  // 20261104 ZJH 叠放摘下时藏了它：分割器里要露
    }
}

// 20261031 ZJH 组合根注入的运行重装回调
void FlowEditController::setApplyTopology(ApplyTopologyFn fn) {
    // 20260907 ZJH std::move 而不是拷贝：闭包可能捕获了装配器的引用，拷一份没有意义（同 RunWindow::setRunControl）
    m_fnApplyTopology = std::move(fn);
}

// 20261031 ZJH 预览条当前显示的那一帧（可空）
abi::FramePtr FlowEditController::previewFrame() const {
    // 20260909 ZJH U1-d Task 3：预览条当前显示的那一帧（可空）。转调 HalconView::currentFrame() 而不是自己
    // 另存一份——多存一份就多一处会和视图分叉的地方（冻结、清空、ROI 静态图都会改视图那一份）
    return m_pPreview->view()->currentFrame();
}

// 20261102 ZJH P3-4：这个工位最近一次本地试跑的检查项，节点名与来源换成方案名（上下限总表按方案里的流程认节点）
QVector<abi::CheckItem> FlowEditController::trialCheckItems(const QString& strStation) const {
    // 20261102 ZJH 没试跑过、不是那次试跑的工位、或编辑器已不在这个工位：没有
    if (!m_pTrialDisplay || strStation.isEmpty() || strStation != m_strTrialStation || strStation != m_strStation) return {};
    QVector<abi::CheckItem> vecOut;   // 20261102 ZJH 交回的检查项
    // 20261102 ZJH 逐项换名
    for (abi::CheckItem ci : m_vecTrialItems) {   // 20261112 ZJH 走查修复二评审：读合并后的那份（不读 m_pTrialDisplay->items：那是最近一轮的原包）
        if (!m_model.flow().node(ci.strNode)) continue;           // 20261112 ZJH 走查修复二项 1：草稿里已经没有这个节点（删掉了 / 改过名）：不交（并入单节点重跑的新项之后，旧整组里留着的这一项不能把已删节点的旧行带回总表）
        const QString strLive = m_model.liveNameOf(ci.strNode);   // 20261102 ZJH 草稿名 → 方案名（没改过名就是它自己）
        if (strLive.isEmpty()) continue;                          // 20261102 ZJH 方案里还没有它（刚插、还没同步）：总表认不出，不交
        if (strLive != ci.strNode) {                              // 20261102 ZJH 改过名：来源「节点.字段」的节点部分跟着换
            const QString strPrefix = ci.strNode + QLatin1Char('.');   // 20261102 ZJH 来源里的草稿名前缀
            if (ci.strSource.startsWith(strPrefix)) ci.strSource = strLive + QLatin1Char('.') + ci.strSource.mid(strPrefix.size());   // 20261102 ZJH 换成方案名
            ci.strNode = strLive;                                 // 20261102 ZJH 节点名换成方案名
        }
        vecOut.push_back(ci);   // 20261102 ZJH 收下
    }
    return vecOut;   // 20261102 ZJH 交回
}

// 20261112 ZJH 走查修复二评审 B1：上面那份检查项里「没有这一轮的值」的节点，换成方案名（见头文件）
QSet<QString> FlowEditController::trialNoValueNodes(const QString& strStation) const {
    if (!m_pTrialDisplay || strStation.isEmpty() || strStation != m_strTrialStation || strStation != m_strStation) return {};   // 20261112 ZJH 条件同 trialCheckItems
    QSet<QString> setOut;   // 20261112 ZJH 交回的方案名集合
    for (const QString& strNode : m_setTrialNoValue) {
        if (!m_model.flow().node(strNode)) continue;           // 20261112 ZJH 草稿里已经没有它：不交
        const QString strLive = m_model.liveNameOf(strNode);   // 20261112 ZJH 草稿名 → 方案名
        if (!strLive.isEmpty()) setOut.insert(strLive);        // 20261112 ZJH 方案里有它才交
    }
    return setOut;   // 20261112 ZJH 交回
}

// 20261104 ZJH P1 评审第 2 条：工具流程此刻的简报是不是这个工位那一次试跑的（见头文件）
bool FlowEditController::briefsFromTrial(const QString& strStation) const {
    // 20261104 ZJH 置着标志、有那一次的显示包、问的就是那次试跑的工位、编辑器此刻也在这个工位
    return m_bBriefsFromTrial && m_pTrialDisplay && !strStation.isEmpty() && strStation == m_strTrialStation && strStation == m_strStation;
}

// 20261104 ZJH P3d：这个工位最近一次本地试跑的显示包（判定页的图画叠加用；条件同 trialCheckItems）
std::shared_ptr<const vision::DisplayPack> FlowEditController::trialDisplay(const QString& strStation) const {
    // 20261104 ZJH 没试跑过、不是那次试跑的工位、或编辑器已不在这个工位：没有
    if (!m_pTrialDisplay || strStation.isEmpty() || strStation != m_strTrialStation || strStation != m_strStation) return {};
    return m_pTrialDisplay;   // 20261104 ZJH 隐式共享（不拷图元）
}

// 20261031 ZJH 别处改过参数之后：面板、框选条、图像源页、工作区标定提示重读
void FlowEditController::refreshParams() {
    // 20260909 ZJH U1-d Task 6：别处（原来是设置窗口，S5 起是模板页 / 判定总表 / 运行画面）改过参数（面板提交 / 训练两连击 / 区域会话写盘）之后，main.cpp 把
    // paramCommitted 接到这里。右栏面板是同一份方案的另一个视图，PropertyModel 不会自己感知外部写入，
    // 重读一遍即可——不比对"改的是不是我正显示的这个节点"：PropertyPanel::refresh() 自己认它 showNode() 定住
    // 的是哪一个，重读一份没变的值代价可忽略，比对反而多一处可能漏判的分支（与 RunWindow::refreshParams 同款）
    m_pProps->refresh();
    refreshRoiTools();   // 20260930 ZJH 别处若切了形状枚举，框选条的那组按钮跟着变（S5：原写「设置窗口」）
    refreshSourcePageIfChanged();   // 20261026 ZJH P2-c3 评审 S1：设备窗口改了相机参数 / 标定换了像素当量：「图像源」页跟上
    refreshWorkspaceCalib();   // 20261102 ZJH P3-2：标定向导写完方案后组合根调这里——工作区「未标定」提示跟上
}

// 20261102 ZJH P3-2（用户 11-01 现场走查第 9 条「测量只给 px」）：把这个工位标没标定（StationDef::strCalibration 非空 = 标定过）交给工作区——
// 没标定且选中的工具有像素结果时，工作区在结果说明处露一条「未标定：结果是像素（px）」+「去标定」
void FlowEditController::refreshWorkspaceCalib() {
    if (!m_pWorkspace) return;   // 20261102 ZJH 没建工作区：不摆
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261102 ZJH 方案里的这个工位
    // 20261102 ZJH 装配工位与它的位置 / 记录工位用装配自己的标定（不走 strCalibration）：按标定过，不说「未标定」
    const bool bAsmCalib = pDef && (vision::isAssemblyStation(*pDef) || !vision::assemblyOwnerOf(*pDef).isEmpty());
    // 20261111 ZJH P4（每台相机各自一份标定）：按选中工具量的那台相机判——这一路没标定就露「未标定」（别的路标过也不算）
    const bool bCalibrated = !pDef || !pDef->calibrationOf(selectedToolCamera()).isEmpty();
    m_pWorkspace->setStationCalibrated(bCalibrated || bAsmCalib);   // 20261102 ZJH 工位不在方案里按标定过（不露提示）
}

// 20261111 ZJH P4：选中工具量的是哪台相机（沿数值 / 图的来源上溯到图像源；空 = 主相机 / 单相机 / 没选工具 / 跨相机）
QString FlowEditController::selectedToolCamera() const {
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261111 ZJH 工位
    if (!pDef || pDef->lstCameras.size() < 2) return QString();          // 20261111 ZJH 单相机：没有「哪一路」
    const QString strKey = vision::calibCameraKeyOf(m_model.effectiveFlow(), currentNode(), pDef->lstCameras.value(0), vision::paramSpecsOf(m_registry));   // 20261111 ZJH 相机键（空 = 主相机）
    return strKey.isEmpty() ? pDef->lstCameras.value(0) : strKey;       // 20261111 ZJH 主相机也给真名（向导标题写哪台）
}

// 20261031 ZJH 别的窗口提交了参数：输入图待应用撤掉、角标与图像源页跟上，再重摆面板与工作区
void FlowEditController::onExternalParamCommitted(const QString& strStation, const QString& strNode, const QString& strKey) {
    // 20261031 ZJH 改的是当前工位
    if (strStation == m_strStation) {
        // 20260926 ZJH D1-A1：信号带的是方案名，按方案名撤（模型里换草稿名并核对它确实是这个方案节点，D1-R1）
        if (strKey == QStringLiteral("imageFrom")) m_model.dropImagePendingLive(strNode);
        m_pCanvas->refreshNodeBadges();   // 改参会撤掉方案里的「尚未设定」标记
        refreshSourcePageIfChanged();     // 20261026 ZJH P2-c3 评审 S1：别处改了图像源的「相机」/「来源」：页上跟上
    }
    refreshParams();      // 20261031 ZJH 面板等重读一遍
    refreshWorkspace();   // 20261011 ZJH Q2b-T5：别处改了参数，工作区页签值跟上
    // 20261111 ZJH S4 评审 I4（窗口 JudgePage::limitChanged → scheduleAutoRun 的主界面等价物）：判定总表（格子直改 / ± 公差 / 按图集）写完限值后，
    // 当前工位、调机态、「改了就跑」开着时对该节点排一次自动重算（走既有的去抖与门槛：autoRunReady；生产态不跑），判定列等才会按新限值重判。开关关着 = 照旧不跑
    if (strStation == m_strStation && AppMode::instance().mode() == AppMode::Mode::Setup) scheduleAutoRun(m_model.curNameOf(strNode));
}

// ============================================================================
// 20260930 ZJH 大图框选 ROI（用户 09-30：「在图上编辑不再弹出这个框，在我红色标注的地方像猫头鹰一样增加框选功能」）
// ============================================================================

void FlowEditController::cancelImageEdits() {
    m_pendingDraw = PendingDraw();   // 20261101 ZJH P1-3：被打断（换工位 / 关闭 / 切生产态）：挂着的「试跑后框选」一起作废
    endTouch(QString());   // 20261012 ZJH Q5：被打断（换工位 / 关闭 / 切生产态）连取样一起收
    // 20260930 ZJH 方案 G：被打断（换工位 / 关闭 / 切生产态）= 收起，**不退回**——松手就生效，写过的框已经是用户认可的；
    // 只有用户亲手点「取消」才退回开始前的值（onRoiCancelClicked）
    if (m_roiLive.bDrawing) {   // 还在「按住拖出新框」那一步：没有手柄、也还没写过，退出画框态即可
        m_pPreview->view()->cancelRoiDraw();  // 20261031 ZJH 视图退出画框态
        finishRoiLive();                      // 20261031 ZJH 框选收尾
    }
    if (m_pSetup) m_pSetup->cancelAll();   // 挂着手柄：按取消收掉（不再写），界面（锁、冻结、按钮）成对还原
    // 兜底：视图自己的事实。万一有别的路径开了编辑态而控制器不知道，也按取消收掉，不留孤儿手柄
    if (m_pPreview->view()->roiEditing()) m_pPreview->view()->endRoiEdit(false);
    if (m_roiLive.bActive) finishRoiLive();   // 兜底：状态一定清干净（控制器没报收尾的情况）
}

// 20261031 ZJH 面板换到某个节点（空为清空），框选条、取样按钮跟着换
void FlowEditController::showPanelNode(const QString& strStation, const QString& strNode) {
    m_pProps->showNode(strStation, strNode);   // 面板换节点（空 = 清空）
    refreshRoiTools();                         // 框选条跟着换成这个节点的区域参数
    refreshTouchState();                       // 20261012 ZJH Q5：「取样」「调优」跟着选中摆；取样开着时跟着走
}

// 20261031 ZJH 框选条重列：面板节点的区域参数，模板页管的模型框不列，同组换形状的也列出来
void FlowEditController::refreshRoiTools() {
    QVector<PreviewStrip::RoiTool> vecTools;    // 20261031 ZJH 要交给预览条的按钮表
    const QString strNode = m_pProps->node();   // 面板指着的（已应用的）节点——框出来的值写进它
    // 只读面板（降权等）不给按钮：框了也写不进去；面板空着（没选节点 / 节点还没应用）同样没有可框的
    if (!strNode.isEmpty() && !m_pProps->readOnly()) {
        PropertyModel model;                    // 20261031 ZJH 面板节点的参数行模型
        model.setNode(m_solution, m_registry, m_pProps->station(), strNode);  // 20261031 ZJH 按方案与规格建行
        const QVector<PropertyRow> vecRows = model.rows();                    // 20261031 ZJH 全部参数行
        // 20261011 ZJH Q2c-T10：接了模板制作页时，模板类节点的模型框类区域不在这里列（模型框只在模板页画，改了要训练、回测）
        QStringList lstHide;
        if (routesToTemplatePage(m_pProps->station(), strNode)) {   // 20261011 ZJH Q2c 评审 F21：模板页接不住的节点，模型框照旧在这里框
            const vision::StationDef* pDef = m_solution.station(m_pProps->station());  // 20261031 ZJH 面板节点所在工位
            const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;  // 20261031 ZJH 方案里的这个节点
            // 20261031 ZJH 节点在：算出归模板页的区域键
            if (pNode) {
                const QVector<abi::ParamSpec> vecSpecs = m_registry.paramSpecs(pNode->strType);  // 20261031 ZJH 这类工具的参数规格
                // 20261031 ZJH 按训练种类算出要藏的模型框键
                lstHide = templatePageRoiKeys(trainKindOf(pNode->strType, vecSpecs), trainKeysOf(pNode->strType, vecSpecs));
            }
        }
        // 20261031 ZJH 逐行挑出区域参数
        for (const PropertyRow& row : vecRows) {
            if (row.type != abi::ParamType::Roi) continue;   // 只列区域参数
            if (lstHide.contains(row.strKey)) continue;      // 20261011 ZJH Q2c-T10 模型框归模板制作页
            const bool bVisible = model.isVisible(row);      // 20261031 ZJH 此刻显不显示
            // 20261031 ZJH 此刻不显示的区域参数
            if (!bVisible) {
                // 此刻不显示的区域参数：只有「同组换形状」那一种才列出来（它依赖的是一个枚举，比如斑点的「区域形状」），
                // 点它会先把形状切过去再框。依赖别的开关（比如没勾「启用」）的不列——那不是换形状的事
                bool bShapeAlternative = false;
                // 20261031 ZJH 找它依赖的那一行，看是不是枚举
                for (const PropertyRow& dep : vecRows) {
                    if (dep.strKey == row.strDependKey) { bShapeAlternative = (dep.type == abi::ParamType::Enum); break; }  // 20261031 ZJH 依赖枚举才算换形状
                }
                if (!bShapeAlternative || row.lstShowWhen.isEmpty()) continue;  // 20261031 ZJH 不是换形状或没有可切的值：不列
            }
            PreviewStrip::RoiTool tool;  // 20261031 ZJH 一个框选按钮
            tool.strKey = row.strKey;    // 20261031 ZJH 区域参数的键
            tool.strLabel = row.strLabel;  // 20261031 ZJH 按钮文字
            tool.strShape = row.strRoiShape.isEmpty() ? QStringLiteral("rect1") : row.strRoiShape;   // 缺省形状同 ViewGeometry::roiShapeOf
            tool.bActive = bVisible;       // 20261031 ZJH 在用的形状亮着，换形状的灰显
            vecTools.push_back(tool);      // 20261031 ZJH 加进按钮表
        }
    }
    m_pPreview->setRoiTools(vecTools);     // 20261031 ZJH 交给预览条摆
}

// 20261031 ZJH 框选条点了一个区域：收掉手上的框，必要时先切形状，再开一次可撤销的拖框
void FlowEditController::onRoiToolClicked(const QString& strKey) {
    // 20260930 ZJH 掩模 / 负区域会话占着大图与 drawing object：按钮已锁（setRoiToolsLocked），双击卡片也会走到这里，兜底再挡一次
    if (m_pSetup->regionSessionActive()) {
        m_pToolBar->setHint(tr("正在编辑掩模 / 负区域，先点编辑条上的「完成」或「取消」"), true);  // 20261031 ZJH 顶栏红字说先收掉掩模会话
        return;  // 20261031 ZJH 不开始
    }
    // 20261101 ZJH P1-3：又点了一次框选（别的区域 / 同一个）：挂着的「试跑后框选」作废（这一下自己会重新判要不要试跑）
    m_pendingDraw = PendingDraw();
    // 20260930 ZJH 方案 G：正在画 / 调着别的框时再选一个区域——先把手上这个按「完成」收掉（它已经写进去了），再画新的
    wrapUpActiveRoi();
    const QString strStation = m_pProps->station();   // 面板此刻指着的工位 / 节点：ROI 表就是按它列的
    const QString strNode = m_pProps->node();         // 20261031 ZJH 面板此刻指着的节点
    if (strNode.isEmpty()) return;                    // 20261031 ZJH 面板空着：不做
    PropertyModel model;  // 20261031 ZJH 面板节点的参数行模型
    model.setNode(m_solution, m_registry, strStation, strNode);  // 20261031 ZJH 按方案与规格建行
    PropertyRow rowRoi;   // 选的那个区域参数
    bool bFound = false;  // 20261031 ZJH 找没找到这个区域参数
    // 20261031 ZJH 按键找区域参数那一行
    for (const PropertyRow& row : model.rows()) {
        if (row.strKey == strKey && row.type == abi::ParamType::Roi) { rowRoi = row; bFound = true; break; }  // 20261031 ZJH 找到就记下
    }
    if (!bFound) {   // 方案刚被别处改过、这个参数没了：按现状重给一张表
        refreshRoiTools();  // 20261031 ZJH 按现状重列框选条
        return;             // 20261031 ZJH 不开始
    }
    // 20261026 ZJH P2-d 评审：跟着定位走的工具没有这一帧的基准——在切形状（会写参数、记审计）之前就拒
    flushSync();   // 20261026 ZJH 评审 1：排着的草稿同步先做掉（刚改名的节点按新名字对得上）
    {
        RoiBaseCtx ctxPre;    // 20261026 ZJH 只核不用
        QString strWhyPre;    // 20261026 ZJH 拒的原因
        bool bNeedTrial = false;   // 20261101 ZJH P1-3：拒的原因是不是「还没有这一帧的试跑结果」
        // 20261031 ZJH 核这一帧有没有能换算的基准，拿不到就拒
        if (!roiBaseFor(strStation, strNode, strKey, rowRoi.strRoiShape.isEmpty() ? QStringLiteral("rect1") : rowRoi.strRoiShape, &ctxPre, &strWhyPre, &bNeedTrial)) {
            // 20261101 ZJH P1-3：只是缺试跑结果、且这一下不是「试跑回来再框」那一次：自动试跑一帧，回来再进框选（不拒、不让用户自己去点顶栏）
            if (bNeedTrial && !m_bDrawRetry && trialThenDraw(strStation, strNode, strKey)) return;
            m_pToolBar->setHint(strWhyPre, true);  // 20261031 ZJH 顶栏红字说原因（试跑回来仍没基准：上游哪个没定到）
            return;           // 20261031 ZJH 不开始
        }
    }
    // 20261025 ZJH P2-b4a：这一次框选（连同下面切形状、画区域即训练顺带存的参考图、模板清单镜像）算撤销栈里的一步——改前在动手前取
    openUndoBracket(UndoBracketKind::Box, strStation, strNode, tr("框「%1」的%2").arg(strNode, rowRoi.strLabel));
    // 20261031 ZJH 选的是同组另一种形状：先切过去
    if (!model.isVisible(rowRoi) && !rowRoi.strDependKey.isEmpty() && !rowRoi.lstShowWhen.isEmpty()) {
        // 同组的另一种形状：先把形状枚举切过去（Solution::setParam：热更新 + 置脏 + 审计，与面板改枚举同一条写路），
        // 再按切过去之后的方案开始画。切成功了才往下走——切不过去就别让用户在一个不生效的参数上白画
        QString strErr;
        QStringList lstFixes;  // 20261031 ZJH 钳位说明
        // 20261031 ZJH 把形状枚举写成能显示这个区域的值
        if (!model.commit(m_solution, m_registry, rowRoi.strDependKey, rowRoi.lstShowWhen.first(), &strErr, &lstFixes)) {
            m_pToolBar->setHint(tr("切不过去形状：%1").arg(strErr), true);  // 20261031 ZJH 顶栏红字说切不过去
            closeUndoBracket(UndoBracketKind::Box);   // 20261025 ZJH P2-b4a：什么都没写（没变不压）
            return;  // 20261031 ZJH 不开始
        }
        m_pProps->refresh();                                               // 面板上的形状下拉跟着变
        emit paramCommitted(strStation, strNode, rowRoi.strDependKey);    // 运行画面的面板跟着刷新
        refreshRoiTools();                                                 // 表里的「在用 / 换形状」跟着变
        if (m_pUndoSession) m_pUndoSession->acknowledge();                 // 20261025 ZJH P2-b4a 评审 6：这一步自己的写入：认下来
    }
    startRoiDraw(strKey);   // 方案 G：像猫头鹰那样——选了区域就在图上按住拖出新框
    // 20261025 ZJH P2-b4a：开始不了（键不是这个节点的区域）：切形状那一下（若切过）就是这一步；开始了：模板这时才认出来，补抓它的文件
    if (!m_roiLive.bActive) closeUndoBracket(UndoBracketKind::Box);
    else captureBracketFiles();  // 20261031 ZJH 开始了：补抓模板认出后的文件
}

// 20261031 ZJH 属性面板「在图上编辑」：给现有的框挂手柄，松手就生效，作为一次可撤销的调框
void FlowEditController::beginInlineRoiEdit(const QString& strKey, const QString& strShape, const QVariantMap& roi) {
    m_pendingDraw = PendingDraw();   // 20261101 ZJH P1-3：点了别的（「在图上编辑」）：挂着的「试跑后框选」作废
    endTouch(QString());   // 20261012 ZJH Q5：与取样互斥
    // 属性面板「在图上编辑」：不画新框，直接给现有的框挂手柄（同样松手就生效）
    if (m_pSetup->regionSessionActive()) {   // 20260930 ZJH 掩模会话占着 drawing object：挂上去会顶掉正在画的那一笔
        m_pToolBar->setHint(tr("正在编辑掩模 / 负区域，先点编辑条上的「完成」或「取消」"), true);  // 20261031 ZJH 顶栏红字说先收掉掩模会话
        return;  // 20261031 ZJH 不开始
    }
    wrapUpActiveRoi();  // 20261031 ZJH 手上的框先收掉
    if (!beginRoiLive(strKey, false)) return;   // 面板空着 / 键不在节点里：不知道框的是谁
    // 20261025 ZJH P2-b4a：这一次调框算一步（beginRoiLive 什么都没写；模板已认出，文件按它抓）
    openUndoBracket(UndoBracketKind::Box, m_roiLive.strStation, m_roiLive.strNode, tr("调「%1」的%2").arg(m_roiLive.strNode, m_roiLive.strLabel));
    // 20261026 ZJH P2-d2：跟着定位走的工具——参数里的框（参考系）换到这一帧再摆柄、填数值框
    QString strShownShape = strShape;   // 20261026 ZJH 摆柄的形状
    QVariantMap roiShown = roi;         // 20261026 ZJH 摆柄的值
    // 20261031 ZJH 跟着定位走：参考系里的框换到这一帧
    if (m_roiBaseCtx.bActive) {
        const vision::RoiShown shown = vision::roiFromBase(strShape, roi, m_roiBaseCtx.hoBase);  // 20261031 ZJH 换算到这一帧
        strShownShape = shown.strShape;                 // 20261031 ZJH 换算后的形状
        roiShown = shown.roi;  // 20261031 ZJH 换算后的值
        m_roiBaseCtx.strParamShape = strShape;          // 20261026 ZJH 面板那一行的形状
        m_roiBaseCtx.strShownShape = strShownShape;     // 20261026 ZJH 之后按它换回去
    }
    m_roiLive.strShape = strShownShape;         // 面板那一行给的形状（与规格同源；20261026 ZJH 跟着定位转过的 rect1 摆成 rect2）
    // 钉住作用目标：面板此刻显示的节点就是发起框选的节点，控制器按它提交（防同名键串台）
    m_pSetup->setTarget(m_roiLive.strStation, m_roiLive.strNode);
    prepareRoiBase();                                                // 20261111 ZJH 多图像源：第 2 路起的节点大图先摆成这一路的图（别让视图撤回第一路的底图）
    m_pSetup->onRoiEditRequested(strKey, strShownShape, roiShown);   // 挂手柄、自动冻结、亮完成 / 取消、锁界面
    if (!m_pPreview->view()->roiEditing()) {   // 挂不上（同步失败，控制器已复原界面）：状态清掉
        m_roiLive = RoiLive();                 // 20261031 ZJH 框选状态清掉
        m_pPreview->view()->setRoiKeepsOverride(false);   // 20261111 ZJH L2：prepareRoiBase 设过的「画框不撤替身」标志放回（这条路没走 finishRoiLive，别残留成真）
        closeUndoBracket(UndoBracketKind::Box);   // 20261025 ZJH P2-b4a：什么都没写（没变不压）
        return;  // 20261031 ZJH 不往下摆
    }
    m_pPreview->setRoiToolEditing(strKey);                      // 20261031 ZJH 预览条上这个区域按钮按下
    m_pPreview->setRoiFields(strShownShape, roiShown);          // 20261031 ZJH 数值框填上这个框
    QString strHint = tr("拖「%1」的手柄或改上面的数字，松手就生效；好了点「完成」，「取消」退回改之前").arg(m_roiLive.strLabel);   // 20261026 ZJH 提示
    if (m_roiBaseCtx.bActive) strHint += roiBaseHintSuffix();   // 20261026 ZJH P2d-4：数值框是这一帧的坐标
    m_pToolBar->setHint(strHint, false, true);                  // 20261031 ZJH 顶栏挂着操作说明，收尾前不自清
}

// 20261031 ZJH 框选期间锁住画布选中与工位下拉，收尾还回去
void FlowEditController::lockEditorUiForRoi(bool bLock) {
    // 框的时候：画布选中锁住（换节点再点「确定」会把框写到别的节点）、工位下拉禁用（换工位会把整张画面换掉）。
    // 两件事都幂等，收尾传 false 原样还回去（EditorToolBar::setStationEnabled 内部与「工位数 > 1」取与，不必记原值）
    m_pCanvas->setSelectionLocked(bLock);
    m_pToolBar->setStationEnabled(!bLock);  // 20261031 ZJH 工位下拉跟着锁
}

// 20261031 ZJH 图上编辑会话开始或结束：互斥取样；开始时锁掩模会话期间的框选按钮，结束时收尾并摆回画面
void FlowEditController::onRoiSessionStateChanged(bool bActive) {
    if (bActive) endTouch(QString());   // 20261012 ZJH Q5：掩模 / 负区域 / 手柄会话与取样互斥
    refreshTouchState();                // 20261012 ZJH Q5：掩模会话开着时「取样」灰着，收尾放开
    // 20261031 ZJH 会话开始
    if (bActive) {
        // 开始时控制器已经把界面收拾好了（冻结、按钮、锁）。20260930 ZJH 掩模 / 负区域会话另要两件：
        // ① ROI 按钮锁住——会话自己占着 drawing object 与静态底图，这时再拖一个框会互相顶掉；
        // ② 画面归会话：输入 / 输出替身撤掉、切换器置灰（会话画在参考图上，applyImageView 按 imageBusy 处理）。
        // 普通框选（调手柄）不锁 ROI 按钮：框选中再点别的区域本来就是「收掉这个、画那个」（wrapUpActiveRoi）
        if (m_pSetup->regionSessionActive()) {
            // 20261031 ZJH 锁住框选按钮并说原因
            m_pPreview->setRoiToolsLocked(true, tr("正在编辑掩模 / 负区域，先点编辑条上的「完成」或「取消」"));
            applyImageView();  // 20261031 ZJH 画面归会话
        }
        return;                // 20261031 ZJH 开始时只做这些
    }
    m_pPreview->setRoiToolsLocked(false, QString());   // 20260930 ZJH 掩模会话收尾：ROI 按钮放开（没锁过是 no-op）
    finishRoiLive();       // 20260930 ZJH 方案 G：数值框、ROI 按钮、本流程加的冻结、提示一起收
    // 画面被框选临时占用时撤掉过「输入 / 输出」替身（ROI 一律画在底图上），收尾按「想看哪张」摆回去
    applyImageView();
    // 本地结果态下画面本该冻在试跑那一帧上；若冻结已经没了（控制器解了它自己加的那次），说明这一态名存实亡——
    // 按回实时处理，不让 onFlushed 一直被 m_bLocalResult 挡着、画面停在那里像卡死（09-09 之前本类就有这一句）
    // 20261102 ZJH 钉图 P2：有调机图时本地结果就是这张图上的（框选期间重算回来的边线也画在它上面），记录流也不再顶它——不退出，冻回去
    if (m_bLocalResult && !m_pPreview->frozen()) {
        if (m_mapPinned.value(m_strStation).pFrame) m_pPreview->setFrozen(true);   // 20261102 ZJH 钉着调机图：留着结果
        else leaveLocalResult();                                                  // 20261102 ZJH 没有调机图：照旧回实时
    }
}

// ---- 20260930 ZJH 方案 G：松手就生效（用户 09-30 选 A）----

// 20261031 ZJH 开始一次框选：认目标节点与区域参数，记下开始前的值、模板份与这一帧的换算。开始不了返回假
bool FlowEditController::beginRoiLive(const QString& strKey, bool bDrawing) {
    m_roiBaseCtx = RoiBaseCtx();   // 20261026 ZJH 评审：上一次的换算作废（它「完成」那一下在 wrapUpActiveRoi 里已经写过了）
    const QString strStation = m_pProps->station();   // 面板此刻指着的工位 / 节点：框出来的值写进它
    const QString strNode = m_pProps->node();         // 20261031 ZJH 面板此刻指着的节点
    if (strNode.isEmpty()) return false;              // 20261031 ZJH 面板空着：开始不了
    PropertyModel model;  // 20261031 ZJH 面板节点的参数行模型
    model.setNode(m_solution, m_registry, strStation, strNode);  // 20261031 ZJH 按方案与规格建行
    // 20261031 ZJH 按键找区域参数那一行
    for (const PropertyRow& row : model.rows()) {
        if (row.strKey != strKey || row.type != abi::ParamType::Roi) continue;  // 20261031 ZJH 不是这个键或不是区域：看下一行
        RoiLive live;  // 20261031 ZJH 这一次框选的状态
        live.bActive = true;  // 20261031 ZJH 框选中
        live.bDrawing = bDrawing;  // 20261031 ZJH 是拖新框还是调手柄
        live.strStation = strStation;  // 20261031 ZJH 框写进哪个工位
        live.strNode = strNode;        // 20261031 ZJH 框写进哪个节点
        live.strKey = strKey;          // 20261031 ZJH 框写进哪个键
        live.strShape = row.strRoiShape.isEmpty() ? QStringLiteral("rect1") : row.strRoiShape;   // 缺省形状同 ViewGeometry::roiShapeOf
        live.strLabel = row.strLabel;           // 20261031 ZJH 提示里用的显示名
        live.varBefore = model.value(strKey);   // 开始前的值：「取消」退回它
        // 20260930 ZJH 模型区是模板的一部分：多模板时先认出框的是哪一份（认不出就不开始，顶栏已说原因），
        // 每次写完镜像回它；控制器「画区域即训练」存参考图时文件名也按这一份起。别的区域参数与模板无关
        if (strKey == keyModelRoi() && !resolveInlineTemplate(strStation, strNode, &live.nTplIndex)) return false;
        // 20261026 ZJH P2-d2 P2d-1：跟着上游定位走的工具要这一帧的基准（没试跑 / 上游没定到：拒，顶栏说先试跑）
        RoiBaseCtx ctx;      // 20261026 ZJH 这一次的换算
        QString strWhyBase;  // 20261026 ZJH 拒的原因
        flushSync();         // 20261026 ZJH 评审 1：排着的草稿同步先做掉（刚改名的节点按新名字对得上；随后开步也要做）
        // 20261112 ZJH 评审 B4：框的节点在相机路上、这一路没有钉住的图——大图上没有这一路的图，框会画在第一路相机的图上、坐标落错位置：拒画并说明
        // （放在这里：画框 / 挂手柄两个入口都先过它，锁界面、冻结、开撤销步骤之前就挡掉）
        if (strStation == m_strStation) {                                 // 20261112 ZJH 只管编辑器此刻的工位（别的工位没有相机路钉图）
            const QString strDraftRoiNode = m_model.curNameOf(strNode);   // 20261112 ZJH 方案名 → 草稿名
            if (cameraRouteWithoutImage(strDraftRoiNode.isEmpty() ? m_strPreviewNode : strDraftRoiNode)) {
                m_pToolBar->setHint(tr("这一路还没有图（用最新一帧，或从文件打开）"), true);   // 20261112 ZJH 顶栏红字说
                return false;     // 20261112 ZJH 开始不了
            }
        }
        // 20261031 ZJH 核这一帧能不能换算，拿不到就拒
        if (!roiBaseFor(strStation, strNode, strKey, live.strShape, &ctx, &strWhyBase)) {
            m_pToolBar->setHint(strWhyBase, true);  // 20261031 ZJH 顶栏红字说原因
            return false;     // 20261031 ZJH 开始不了
        }
        m_roiBaseCtx = ctx;   // 20261026 ZJH 换上（不换算的工具清成不换）
        m_roiLive = live;     // 20261031 ZJH 记下这一次框选
        return true;          // 20261031 ZJH 开始了
    }
    return false;   // 这个键不是这个节点的区域参数
}

// 20261031 ZJH 跟着定位走的工具框选时：取这一帧的基准用来换算。不用换返回真且输出不换，拿不到或换不了返回假并带原因
bool FlowEditController::roiBaseFor(const QString& strStation, const QString& strNode, const QString& strKey, const QString& strShape, RoiBaseCtx* pOut, QString* pWhy,
                                    bool* pNeedTrial) const {
    *pOut = RoiBaseCtx();   // 20261026 ZJH 缺省不换
    if (pNeedTrial) *pNeedTrial = false;   // 20261101 ZJH P1-3：缺省不是「缺试跑」
    if (strKey == keyModelRoi()) return true;   // 20261026 ZJH P2d-2：模型区在参考图坐标里，永不跟定位
    if (strStation != m_strStation) return true;   // 20261026 ZJH 不是编辑器此刻的工位（试跑记下的基准属于它）：不换
    const vision::Flow flowEff = m_model.effectiveFlow();   // 20261026 ZJH 草稿拓扑 + 方案参数（与取样同一口径）
    // 20261026 ZJH 评审 1：strNode 是方案名，草稿流程与试跑记下的基准按草稿名——先换成草稿里现在的名字、再回核对得上
    const QString strCur = m_model.curNameOf(strNode);   // 20261026 ZJH 草稿名（没改过就是它自己）
    const vision::FlowNode* pNode = strCur.isEmpty() ? nullptr : flowEff.node(strCur);   // 20261026 ZJH 这个工具（草稿里）
    if (!pNode || m_model.liveNameOf(strCur) != strNode) {   // 20261026 ZJH 草稿里对不上（刚改名还没同步、或这名字被别的节点占了）
        if (pWhy) *pWhy = tr("「%1」在编辑区里的改动还没同步到方案（改了名或结构）：等同步完再框").arg(strNode);         // 20261031 ZJH 说先等同步完
        return false;   // 20261026 ZJH 拒（原来静默不换，写进去的可能是错的坐标）
    }
    // 20261026 ZJH 不跟定位、或上游没有发基准的：运行时就是这一帧的坐标，不换
    if (!vision::followsBase(pNode->strType, pNode->params, &m_registry) || !baseProducerUpstream(flowEff, strCur)) return true;
    const QVariantList lstBase = m_bLocalResult ? recordedBase(flowEff, strCur) : QVariantList();   // 20261026 ZJH 试跑记下的这一帧的基准
    bool bValid = lstBase.size() == 6;   // 20261026 ZJH 位姿六元组
    for (const QVariant& v : lstBase) bValid = bValid && std::isfinite(v.toDouble());   // 20261026 ZJH 坏位姿是六个 NaN（上游没定到）
    const HalconCpp::HHomMat2D hoBase = bValid ? abi::homFromTuple(lstBase) : HalconCpp::HHomMat2D();   // 20261026 ZJH 这一帧的基准
    if (bValid) bValid = abi::radiusScaleOfBase(hoBase) > 1e-9;   // 20261026 ZJH 评审：奇异的基准求不了逆（会抛），当没定到
    // 20261031 ZJH 没有有效基准
    if (!bValid) {
        // 20261101 ZJH P1-3：还没有这一帧的试跑结果（没试跑过，或这个工具这一轮没记基准——刚插进来的、上游没出基准时没真跑的）：调用方可以自动试跑一帧再来
        if (pNeedTrial) *pNeedTrial = !m_bLocalResult || lstBase.isEmpty();
        // 20261101 ZJH P1-3：试跑过、最近一次结论说得出上游为什么没定到（F1 的「上游「X」没出位置基准：<原因>」）：照实说
        const QString strGap = m_bLocalResult ? upstreamBaseGap(flowEff, strCur) : QString();
        if (pWhy && !strGap.isEmpty()) {
            // 20261101 ZJH 点名上游哪个工具没定到、为什么
            *pWhy = tr("「%1」跟着上游的定位走，试跑的这一帧上游没定到，框不了：%2").arg(strNode, strGap);
        } else if (pWhy) {
            // 20261031 ZJH 说先试跑一次，不换写进去的坐标是错的
            *pWhy = tr("「%1」跟着上游的定位走：先试跑一次（顶栏「试跑一帧」）再框——框要按这一帧的定位换算，不换写进去的是错的坐标").arg(strNode);
        }
        return false;   // 20261026 ZJH 拒
    }
    const bool bRotated = std::abs(abi::rotationOfBase(hoBase)) >= vision::kRoiRect1RotTolRad;   // 20261026 ZJH 基准带旋转
    // 20261026 ZJH 评审：只认 rect1 / rect2 / circle（别的形状换不了），基准不是单位阵时不让画
    if (!vision::roiBaseShapeKnown(strShape)) {
        // 20261031 ZJH 说这种形状换算不了
        if (pWhy) *pWhy = tr("「%1」跟着上游的定位走，这种形状的框换算不了：改用矩形 / 转框 / 圆").arg(strNode);
        return false;   // 20261026 ZJH 拒
    }
    // 20261026 ZJH 评审 2：矫正的裁剪框运行时取的是四角变换后的外接框（不是转框）——定位带着旋转时画了也落不准：拒、说用对齐模式
    if (pNode->strType == QLatin1String("Rectify") && strKey == QLatin1String("cropRoi") && bRotated) {
        // 20261031 ZJH 说带旋转的定位下裁剪框画不准
        if (pWhy) *pWhy = tr("「%1」的裁剪框跟着带旋转的定位取外接框，在这一帧上画不准：先关掉定位旋转或改用对齐模式再框").arg(strNode);
        return false;   // 20261026 ZJH 拒
    }
    pOut->bActive = true;               // 20261026 ZJH 要换
    pOut->strStation = strStation;      // 20261031 ZJH 记下工位
    pOut->strNode = strNode;            // 20261031 ZJH 记下节点
    pOut->strKey = strKey;              // 20261031 ZJH 记下区域键
    pOut->strParamShape = strShape;     // 20261026 ZJH 参数的形状
    pOut->strShownShape = strShape;     // 20261026 ZJH 新画先按参数的形状画（摆柄时再换）
    pOut->hoBase = hoBase;              // 20261026 ZJH 参考系 → 这一帧
    return true;   // 20261026 ZJH 要换
}

// 20261101 ZJH P1-3：这一帧上游为什么没给出位置基准——按最近一次试跑的结论（m_vecLastBriefs，草稿名）
QString FlowEditController::upstreamBaseGap(const vision::Flow& flow, const QString& strCur) const {
    // 20261101 ZJH ① 本工具这一轮没跑成且有原因：引擎写的就是「上游「X」没出位置基准：X 的原因」（F1），原样用
    for (const vision::NodeBrief& b : m_vecLastBriefs) {
        if (b.strNode == strCur && b.status != abi::ToolStatus::Ok && !b.strError.isEmpty()) return b.strError;   // 20261101 ZJH 找到就交回
    }
    // 20261101 ZJH ② 本工具没记（刚插进来、不在那一轮里）：看给它发基准的那个上游
    const QString strProvider = vision::baseProducerOf(flow, m_registry, strCur);   // 20261101 ZJH 沿首前驱往上第一个发基准的
    if (strProvider.isEmpty()) return QString();                                     // 20261101 ZJH 链上没有发基准的：说不出
    // 20261101 ZJH 那个上游这一轮有原因：同引擎的口径点名它
    for (const vision::NodeBrief& b : m_vecLastBriefs) {
        if (b.strNode == strProvider && !b.strError.isEmpty()) return tr("上游「%1」没出位置基准：%2").arg(strProvider, b.strError);   // 20261101 ZJH 带它自己的原因
    }
    return tr("上游「%1」这一帧没给出位置").arg(strProvider);   // 20261101 ZJH 没原因可带：至少点名是谁
}

// 20261101 ZJH P1-3：自动试跑一帧并挂上「回来再框」。真 = 已派工（或已有一轮在跑、等它回来），或试跑闸门拒了（原因已在顶栏）——调用方都别再写提示
bool FlowEditController::trialThenDraw(const QString& strStation, const QString& strNode, const QString& strKey) {
    if (strStation != m_strStation) return false;   // 20261101 ZJH 不是编辑器此刻的工位：试跑跑的不是它（roiBaseFor 那时也不换，走不到这里；兜底）
    m_pendingDraw.bActive = true;                   // 20261101 ZJH 挂上
    m_pendingDraw.strStation = strStation;          // 20261101 ZJH 记下工位
    m_pendingDraw.strNode = strNode;                // 20261101 ZJH 记下节点（方案名，面板指着的）
    m_pendingDraw.strKey = strKey;                  // 20261101 ZJH 记下区域键
    // 20261101 ZJH 已有一轮在跑（用户刚点过试跑 / 改参自动重跑）：不另派，等它回来再框（回来照样只重试一次）
    if (m_pLocalRunner->busy()) {
        // 20261101 ZJH 挂着说一句，跑完前不自清
        m_pToolBar->setHint(tr("「%1」跟着上游的定位走：等这一轮试跑回来就进框选").arg(strNode), false, true);
        return true;                                // 20261101 ZJH 已挂上
    }
    // 20261101 ZJH 与顶栏「试跑一帧」同一条整条本地跑；发起方记成自动（通信一律拦截——点的是「在图上画」，不该因为它真发到 PLC）。
    // 前缀说清为什么跑、跑完会怎样（跑的期间挂着，结论前也接着它）
    runLocal(QString(), QString(), false, TrialOrigin::Auto, tr("「%1」跟着上游的定位走：先试跑一帧取这一帧的定位，跑完就进框选；").arg(strNode));
    if (!m_pLocalRunner->busy()) m_pendingDraw = PendingDraw();   // 20261101 ZJH 被试跑的闸门拒了（装配工位 / 草稿校验不过 / 空流程）：不挂，原因 runLocal 已写在顶栏
    return true;                                    // 20261101 ZJH 派了，或已说了原因
}

// 20261101 ZJH P1-3：试跑回来（结果已画好）——挂着的框选还对得上就对同一节点同一个键再进一次（只这一次）
void FlowEditController::retryPendingDraw() {
    if (!m_pendingDraw.bActive) return;               // 20261101 ZJH 没挂
    const PendingDraw pend = m_pendingDraw;           // 20261101 ZJH 拷下来
    m_pendingDraw = PendingDraw();                    // 20261101 ZJH 先摘掉（不管成不成都只这一次）
    // 20261101 ZJH 换了工位、面板换了节点、手上正画着 / 编辑着别的（掩模会话、取样）：作废，不打扰
    if (pend.strStation != m_strStation || m_pProps->station() != pend.strStation || m_pProps->node() != pend.strNode) return;
    if (imageBusy() || m_pSetup->regionSessionActive() || m_touch.bActive) return;   // 20261101 ZJH 大图被别的编辑占着
    m_bDrawRetry = true;                              // 20261101 ZJH 这一次再拒就照实说原因，不再试跑
    onRoiToolClicked(pend.strKey);                    // 20261101 ZJH 与用户再点一次同一条路（切形状、撤销括号、换算都照旧）
    m_bDrawRetry = false;                             // 20261101 ZJH 还原
}

// 20261031 ZJH 写进去的框被改过（钳位、外接框）：把手柄与数值框摆回存下的值
void FlowEditController::resyncRoiToStored(const QString& strStation, const QString& strNode, const QString& strKey) {
    const vision::RoiShown shown = storedRoiShown(strStation, strNode, strKey);   // 20261026 ZJH 存值换到这一帧
    m_roiBaseCtx.strShownShape = shown.strShape;   // 20261026 ZJH 之后按它换回去
    m_roiLive.strShape = shown.strShape;           // 20261026 ZJH 数值框跟着这个形状
    m_roiBaseCtx.bResynced = true;                 // 20261026 ZJH 改数字那条别再按输入盖回去
    m_pPreview->view()->setCurrentRoi(shown.roi);  // 20261026 ZJH 柄摆过去（若再报一次停住：换算回来同值，不写）
    m_pPreview->setRoiFields(shown.strShape, shown.roi);   // 20261026 ZJH 数值框摆过去
    m_pToolBar->setHint(tr("调「%1」").arg(m_roiLive.strLabel) + roiBaseHintSuffix(), false, true);   // 20261026 ZJH 说一句（按外接框写了）
}

// 20261031 ZJH 存下的框换到这一帧的坐标
vision::RoiShown FlowEditController::storedRoiShown(const QString& strStation, const QString& strNode, const QString& strKey) const {
    PropertyModel model;   // 20261026 ZJH 参数此刻的值
    model.setNode(m_solution, m_registry, strStation, strNode);  // 20261031 ZJH 按方案与规格建行
    return vision::roiFromBase(m_roiBaseCtx.strParamShape, model.value(strKey).toMap(), m_roiBaseCtx.hoBase);   // 20261026 ZJH 换到这一帧
}

// 20261031 ZJH 跟着定位框选时提示后面接的那句：坐标按这一帧换算，按外接框写了另说一句
QString FlowEditController::roiBaseHintSuffix() const {
    // 20261026 ZJH P2d-4：框与数值框是这一帧的坐标；按外接框写了另说一句（rect1 只能是正的）
    QString str = tr("（框跟着定位：图上坐标按这一帧的定位换算后写进参数）");
    // 20261031 ZJH 写成外接框时补一句
    if (m_roiBaseCtx.bLastBoxed) str += tr("。定位带着旋转、这个框只能是正的：按能盖住画的那块写了，运行时跟着定位转");
    return str;   // 20261026 ZJH 交回
}

// 20261031 ZJH 开始拖一个新框：冻住画面、锁界面、按下按钮，大图进画框态
void FlowEditController::startRoiDraw(const QString& strKey) {
    endTouch(QString());   // 20261012 ZJH Q5：与取样互斥（视图进拖框也会收取样，这里让本类状态不分叉）
    if (!beginRoiLive(strKey, true)) return;  // 20261031 ZJH 开始不了：不做
    lockEditorUiForRoi(true);   // 画的时候不许换节点 / 工位（松手要写进钉住的那个节点）
    // 在动的图上画框没法对齐：没冻就冻住（本地结果态本来就冻着，那一份不归本流程解）
    if (!m_pPreview->frozen()) {
        m_pPreview->setFrozen(true);         // 20261031 ZJH 冻住预览，框才对得齐
        m_roiLive.bFroze = true;             // 20261031 ZJH 记下冻结是本流程加的
    }
    m_pPreview->setRoiToolEditing(strKey);   // ROI 按钮按下去
    m_pPreview->setRoiButtonsVisible(true);  // 画框态也给「完成 / 取消」：不想画了点它们退出
    prepareRoiBase();                                      // 20261111 ZJH 多图像源：第 2 路起的节点大图先摆成这一路的图（别让视图撤回第一路的底图）
    m_pPreview->view()->beginRoiDraw(m_roiLive.strShape);  // 20261031 ZJH 大图按这个形状进画框态
    m_pToolBar->setHint(tr("在图上按住拖出「%1」的框，松手就写进参数").arg(m_roiLive.strLabel), false, true);   // 挂着，直到收尾
}

// 20261031 ZJH 松手或改数字后提交这一框：写进参数，多模板镜像回清单
void FlowEditController::commitRoiLive(const QVariantMap& roi) {
    if (!m_roiLive.bActive || roi.isEmpty()) return;  // 20261031 ZJH 没在框选或框是空的：不写
    // 走控制器那条提交路：模型区域先核参考图（画区域即训练），再经 ApplyRoiFn → PropertyPanel::applyRoi（钳制、拒绝、审计、热更新）
    m_pSetup->commitRoi(m_roiLive.strStation, m_roiLive.strNode, m_roiLive.strKey, roi);
    m_roiLive.bCommitted = true;                      // 20261031 ZJH 记下这一次写过，取消时要退回
    // 20260930 ZJH 多模板：模型区（与画区域即训练顺带存的参考图）镜像回框的那一份——算子只读清单，不镜像等于没改
    syncTemplateList(m_roiLive.strStation, m_roiLive.strNode, m_roiLive.nTplIndex);   // 20261102 ZJH 单模板 no-op
    // 20261025 ZJH P2-b4a 评审 6：这一下（松手 / 停住 / 改数字）的写入是框选这一步自己的：认下来（收尾时整个会话登记成一步）
    if (m_pUndoSession && m_undoBracket.eKind == UndoBracketKind::Box) m_pUndoSession->acknowledge();
}

// 20261031 ZJH 打开撤销括号：同步草稿、核对栈外写入，记下改前快照、栈位与要管的文件
void FlowEditController::openUndoBracket(UndoBracketKind eKind, const QString& strStation, const QString& strNode, const QString& strText) {
    if (m_undoBracket.eKind != UndoBracketKind::None) closeUndoBracket(m_undoBracket.eKind);   // 20261025 ZJH 上一个没收（兜底）：先登记它
    if (!m_pUndoSession) return;   // 20261025 ZJH 没接会话：不登记
    flushSync();                   // 20261025 ZJH 排着的草稿同步先做掉（那是编辑器自己的命令，不并进这一步）
    m_pUndoSession->checkUntouched();   // 20261025 ZJH 开始之前的栈外写入：清栈（不然收尾登记会把它吞进这一步）
    m_undoBracket.eKind = eKind;        // 20261031 ZJH 括号的种类
    m_undoBracket.strText = strText;    // 20261031 ZJH 撤销栈里的步名
    m_undoBracket.strStation = strStation;                     // 20261031 ZJH 动手的工位
    m_undoBracket.strNode = strNode;    // 20261031 ZJH 动手的节点
    m_undoBracket.baBefore = m_pUndoSession->stepSnapshot();   // 20261025 ZJH 改前（带页签：同结构步的取法）
    m_undoBracket.nClearGen = m_pUndoSession->clearGeneration();   // 20261025 ZJH 评审 1 / 6：收的时候核对期间栈动过没有
    m_undoBracket.nIndex = m_pUndoSession->stack()->index();       // 20261031 ZJH 记下此刻栈顶位置
    m_undoBracket.vecFiles.clear();  // 20261031 ZJH 清掉上一次的文件快照
    captureBracketFiles();           // 20261031 ZJH 抓这次要管的文件
}

// 20261031 ZJH 抓括号要管的就地资产文件（参考图、掩模等）此刻的内容，已抓过的不再抓
void FlowEditController::captureBracketFiles() {
    if (m_undoBracket.eKind == UndoBracketKind::None) return;  // 20261031 ZJH 没开括号：不抓
    QStringList lstNew;   // 20261025 ZJH 还没抓过的
    // 20261031 ZJH 节点就地写的资产文件里挑出还没抓过的
    for (const QString& strPath : m_pSetup->inPlaceAssetFiles(m_undoBracket.strStation, m_undoBracket.strNode)) {
        // 20261031 ZJH 已经抓过没有
        const bool bHave = std::any_of(m_undoBracket.vecFiles.cbegin(), m_undoBracket.vecFiles.cend(), [&strPath](const FileSnap& fs) { return fs.strPath == strPath; });
        if (!bHave) lstNew << strPath;  // 20261031 ZJH 没抓过才收
    }
    QVector<FileSnap> vecNew = UndoSession::captureFiles(lstNew);   // 20261025 ZJH 读这些文件此刻的字节（不在 = 原来没有）
    // 20261031 ZJH 逐个标好文件快照的属性
    for (FileSnap& fs : vecNew) {
        fs.bRecipeFile = false;   // 20261025 ZJH 评审 9：模板资产（写回后不用重扫方案库）
        const QString strCache = NodeSetupController::modelCacheOf(fs.strPath);   // 20261025 ZJH 评审 3：写回旧内容后作废按新内容建的模型摘要
        // 20261031 ZJH 有模型摘要缓存的：写回后一并作废
        if (!strCache.isEmpty()) fs.lstDropAfterWrite << strCache;
    }
    m_undoBracket.vecFiles += vecNew;  // 20261031 ZJH 加进括号的文件快照
}

// 20261031 ZJH 关闭撤销括号：期间撤销记录没变才登记成一步（带文件快照）
void FlowEditController::closeUndoBracket(UndoBracketKind eKind) {
    if (eKind == UndoBracketKind::None || m_undoBracket.eKind != eKind) return;   // 20261025 ZJH 不是这一种开着
    UndoBracket b = std::move(m_undoBracket);  // 20261031 ZJH 取出括号
    m_undoBracket = UndoBracket();             // 20261031 ZJH 括号清空
    if (!m_pUndoSession) return;               // 20261031 ZJH 没接会话：不登记
    // 20261025 ZJH 评审 1 / 6：这一次期间撤销记录变了（清过栈、换了配方、别处登记了一步）——改前那份快照已经对不上，登记会在撤销时
    // 把别人的改动一起换掉：不登记（宁可这一步撤不了，不错撤；期间的写入已经当场认下来，不会被当成栈外写入）
    if (m_pUndoSession->clearGeneration() != b.nClearGen || m_pUndoSession->stack()->index() != b.nIndex) {
        QZ_LOGW("FlowEditController", QStringLiteral("%1：期间撤销记录变了，这一次不登记").arg(b.strText));  // 20261031 ZJH 日志记下不登记的原因
        // 20261031 ZJH 顶栏说这一次没进撤销记录
        m_pToolBar->setHint(tr("「%1」期间撤销记录变了（换型、清栈或别处记了一步），这一次没进撤销记录").arg(b.strText), false);
        return;                  // 20261031 ZJH 不登记
    }
    QStringList lstUnreadable;   // 20261025 ZJH 前后任一次读不开的（撤销时不会写回它）
    UndoSession::finishFiles(&b.vecFiles, &lstUnreadable);   // 20261025 ZJH 改后的字节；没变的去掉
    // 20261031 ZJH 有读不开的文件：日志记下
    if (!lstUnreadable.isEmpty()) {
        // 20261031 ZJH 撤销时不会写回这几份
        QZ_LOGW("FlowEditController", QStringLiteral("%1：这几份文件读不开，撤销时不会写回：%2").arg(b.strText, lstUnreadable.join(QStringLiteral("、"))));
    }
    m_pUndoSession->recordStep(b.strText, b.baBefore, b.vecFiles, true);   // 20261025 ZJH 方案没变且文件没变：不压；评审 4：认工位（撤之前先切回去）
}

// 20261031 ZJH 框选收尾：清状态、解锁、解本流程加的冻结、收起数值框与按钮、撤提示，再登记这一步
void FlowEditController::finishRoiLive() {
    m_pPreview->view()->setRoiKeepsOverride(false);   // 20261111 ZJH 多图像源：框选收尾，视图放回老规矩（之后任何 ROI 编辑开始仍撤回底图）
    const bool bWasActive = m_roiLive.bActive;  // 20261031 ZJH 收尾前是不是在框选
    const bool bFroze = m_roiLive.bFroze;       // 20261031 ZJH 冻结是不是本流程加的
    m_roiLive = RoiLive();   // 先清状态：下面这些调用可能再绕回本类，得看到「已经没在框」
    // 20261031 ZJH 本来就没在框选
    if (!bWasActive) {
        if (!m_bHoldBracket) closeUndoBracket(UndoBracketKind::Box);   // 20261025 ZJH P2-b4a：兜底（开了括号却没进框选）
        return;              // 20261031 ZJH 不往下收
    }
    lockEditorUiForRoi(false);                   // 画框态是本流程锁的（挂手柄后控制器也会解，幂等）
    if (bFroze && m_pPreview->frozen()) m_pPreview->setFrozen(false);   // 只解本流程加的那次冻结
    m_pPreview->clearRoiFields();                // 数值框收起，像素读数回来
    m_pPreview->setRoiToolEditing(QString());    // ROI 按钮弹起
    m_pPreview->setRoiButtonsVisible(false);     // 完成 / 取消收起
    m_pToolBar->setHint(QString(), false);       // 挂着的操作提示撤掉
    if (!m_bHoldBracket) closeUndoBracket(UndoBracketKind::Box);   // 20261025 ZJH P2-b4a：这一次框选收尾：登记成一步（「取消」那条路写回之后再登记）
}

// 20261031 ZJH 收掉手上的框选：拖新框时退出画框态，挂着手柄时按「完成」交出最后的框
void FlowEditController::wrapUpActiveRoi() {
    if (!m_roiLive.bActive) return;  // 20261031 ZJH 没在框选：不做
    if (m_roiLive.bDrawing) {   // 还没画出来：退出画框态就好
        m_pPreview->view()->cancelRoiDraw();  // 20261031 ZJH 视图退出画框态
        finishRoiLive();                      // 20261031 ZJH 框选收尾
        return;                 // 20261031 ZJH 已收完
    }
    // 挂着手柄：按「完成」收（视图读最后的框 → 控制器提交（没变就不写）→ 收尾经 onRoiSessionStateChanged）
    if (m_pPreview->view()->roiEditing()) m_pPreview->view()->endRoiEdit(true);
    if (m_roiLive.bActive) finishRoiLive();   // 兜底
}

// 20261031 ZJH 预览条「完成」：收掉手上的框选
void FlowEditController::onRoiAcceptClicked() {
    wrapUpActiveRoi();   // 「完成」= 收起：画框态直接退出；调手柄态把最后的框交出去（松手时多半已经写过）
}

// 20261031 ZJH 预览条「取消」：收掉框选，并把这一次已写进去的框退回开始前的值
void FlowEditController::onRoiCancelClicked() {
    const RoiLive live = m_roiLive;   // 收尾会清状态：退回要用的东西先拷一份
    if (!live.bActive) return;        // 20261031 ZJH 没在框选：不做
    // 20261025 ZJH P2-b4a：收尾之后还要写回开始前的值——写完（下面任何一条 return）再登记这一步（取消后方案没变就不压）
    m_bHoldBracket = true;
    // 20261031 ZJH 作用域守卫：函数退出时放开括号并把这一次登记成一步
    struct ReleaseBracket {
        FlowEditController* p;  // 20261031 ZJH 控制器自己
        // 20261031 ZJH 析构时执行
        ~ReleaseBracket() {
            p->m_bHoldBracket = false;  // 20261031 ZJH 不再压住括号
            p->closeUndoBracket(UndoBracketKind::Box);  // 20261031 ZJH 这一次框选登记成一步撤销
        }
    } release{this};                    // 20261031 ZJH 构造守卫
    // 20261031 ZJH 还在拖新框：退出画框态
    if (live.bDrawing) {
        m_pPreview->view()->cancelRoiDraw();  // 20261031 ZJH 视图退出画框
        finishRoiLive();                      // 20261031 ZJH 框选收尾
    } else {  // 20261031 ZJH 已挂着手柄
        // 按取消收掉手柄（控制器不再写）→ 收尾经 onRoiSessionStateChanged
        if (m_pPreview->view()->roiEditing()) m_pPreview->view()->endRoiEdit(false);
        if (m_roiLive.bActive) finishRoiLive();  // 20261031 ZJH 兜底收尾
    }
    if (!live.bCommitted) return;   // 这一次还没写过：没东西要退
    // 退回开始前的值。原来就没设过（空）：没有「之前」可退——写空表就是把区域清掉（HalconView 终审 I4），不写，说一句
    const QVariantMap roiBefore = live.varBefore.toMap();
    // 20261031 ZJH 原来没设过
    if (roiBefore.isEmpty()) {
        m_pToolBar->setHint(tr("「%1」原来没有设过，保留刚画的框").arg(live.strLabel), false);  // 20261031 ZJH 说保留刚画的框
        return;  // 20261031 ZJH 不退
    }
    // 20261031 ZJH 面板没对着这个节点：先换过去
    if (m_pProps->station() != live.strStation || m_pProps->node() != live.strNode) showPanelNode(live.strStation, live.strNode);
    m_pProps->applyRoi(live.strKey, roiBefore);   // 同一条提交路：审计里记一笔「从刚画的 → 回原来的」
    syncTemplateList(live.strStation, live.strNode, live.nTplIndex);   // 20260930 ZJH 多模板：退回的模型区也镜像回那一份
    m_pToolBar->setHint(tr("已把「%1」退回到框之前").arg(live.strLabel), false);  // 20261031 ZJH 顶栏说已退回
}

// ============================================================================
// 20260930 ZJH 训练 / 编辑掩模 / 编辑负区域 / 双击卡片在主界面就地做
// （用户 09-30「点训练有弹出面板了，不用弹出了，后面都用这种模式」）。链条仍是 NodeSetupController 那几条
// （原与模板设置窗口共用一份实现，S5 窗口已撤），本类只当宿主：定目标、拦会互相顶掉的操作、做完自动运行到此把结果摆到大图上
// ============================================================================

namespace {
// 节点参数的有效值：方案里写过就用写的，没写过是规格缺省（原与 NodeSetupWindow::effParamOf 同一口径，S5 窗口已撤——
// 直接读 params 会把「没写过」当成空，而算子按缺省在跑）
QVariant effectiveParam(const vision::Solution& solution, const vision::ToolRegistry& registry,
                        const QString& strStation, const QString& strNode, const QString& strKey) {
    const vision::StationDef* pDef = solution.station(strStation);            // 节点所在工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;   // 方案里的节点
    if (!pNode) return QVariant();                                             // 节点不在方案里：没有值可言
    if (pNode->params.contains(strKey)) return pNode->params.value(strKey);    // 写过：用写的
    return specDefault(registry.paramSpecs(pNode->strType), strKey);           // 没写过：规格缺省
}

// 此刻的「平键」——多模板时它只是编辑缓冲，四个字段与 TemplateItem 一一对应（原同 NodeSetupWindow::tplFlatNow，S5 窗口已撤）
TemplateItem flatTemplateOf(const vision::Solution& solution, const vision::ToolRegistry& registry,
                            const QString& strStation, const QString& strNode) {
    TemplateItem flat;   // 名字与勾选不在平键里，留缺省（镜像也不碰它们）
    flat.strRefImage    = effectiveParam(solution, registry, strStation, strNode, keyRefImage()).toString();  // 20261031 ZJH 参考图路径
    flat.roiModel       = effectiveParam(solution, registry, strStation, strNode, keyModelRoi()).toMap();     // 20261031 ZJH 模型区
    flat.strMaskFile    = effectiveParam(solution, registry, strStation, strNode, QStringLiteral("maskFile")).toString();  // 20261031 ZJH 掩模文件
    flat.strClutterFile = effectiveParam(solution, registry, strStation, strNode, QStringLiteral("clutterFile")).toString();  // 20261031 ZJH 负区域文件
    return flat;  // 20261031 ZJH 返回此刻的平键
}

// 20261102 ZJH 钉图 P2：两张图一样大（调手柄期间只换叠加的前提：叠加按试跑那张图的坐标画，底图要同几何）；有一张没有 / 读不出都算不一样
bool sameImageSize(const HalconCpp::HImage& hoA, const HalconCpp::HImage& hoB) {
    try {                                                                   // 20261102 ZJH 读图幅可能抛
        if (!hoA.IsInitialized() || !hoB.IsInitialized()) return false;    // 20261102 ZJH 有一张没有
        Hlong nWa = 0, nHa = 0, nWb = 0, nHb = 0;                           // 20261102 ZJH 两张的宽高
        hoA.GetImageSize(&nWa, &nHa);                                       // 20261102 ZJH 第一张
        hoB.GetImageSize(&nWb, &nHb);                                       // 20261102 ZJH 第二张
        return nWa == nWb && nHa == nHb;                                    // 20261102 ZJH 宽高都相同
    } catch (HalconCpp::HException&) {                                      // 20261102 ZJH 读不出（图像数组、空对象）
        return false;                                                       // 20261102 ZJH 当不一样
    }
}
}   // namespace

// 20261031 ZJH 大图此刻是不是归图上编辑（调框、拖框、掩模会话三者之一）
bool FlowEditController::imageBusy() const {
    // 三种「大图此刻归图上编辑」：挂着手柄调框、按住拖新框、掩模 / 负区域会话（铺着参考图、可能正在画一笔）。
    // 任一为真时实况帧、试跑结果、输入 / 输出替身都不许换画面——换了，手底下的图就不是要画的那张
    HalconView* pView = m_pPreview->view();   // 本类大图
    // 20261031 ZJH 三者任一为真即算忙
    return pView->roiEditing() || pView->roiDrawing() || (m_pSetup && m_pSetup->regionSessionActive());
}

// 20261031 ZJH 多模板节点：认出这次改的是哪一份，定好文件名标签。认不出时顶栏说原因并返回假
bool FlowEditController::resolveInlineTemplate(const QString& strStation, const QString& strNode, int* pIndex) {
    if (pIndex) *pIndex = -1;   // 缺省：单模板
    // 20261031 ZJH 按模板清单与此刻的平键认目标
    const InlineTemplateTarget target = inlineTemplateTarget(
        effectiveParam(m_solution, m_registry, strStation, strNode, keyTemplates()).toString(),
        flatTemplateOf(m_solution, m_registry, strStation, strNode));
    // 20261031 ZJH 认不出
    if (!target.strWhyNot.isEmpty()) {
        // 清单坏了 / 认不出改的是哪一份：不动手（猜错就把改动写进别的模板），原因摆在顶栏
        m_pToolBar->setHint(target.strWhyNot, true);
        return false;  // 20261031 ZJH 不动手
    }
    // 参考图 / 掩模文件名带上这一份的名字，各存各的；单模板为空串 = 老文件名一个字不变
    m_pSetup->setCurrentTemplate(target.strName);
    if (pIndex) *pIndex = target.nIndex;  // 20261031 ZJH 带回第几份
    return true;   // 可以动手
}

// 20261031 ZJH 多模板节点：把平键里的改动镜像回清单的那一份并写进方案
void FlowEditController::syncTemplateList(const QString& strStation, const QString& strNode, int nIndex) {
    if (nIndex < 0) return;   // 单模板：平键就是算子读的那份，没有清单要同步
    QString strNew;           // 镜像后的新清单
    // 20261031 ZJH 镜像出新清单，没变就不写
    if (!mirrorFlatJson(effectiveParam(m_solution, m_registry, strStation, strNode, keyTemplates()).toString(),
                        nIndex, flatTemplateOf(m_solution, m_registry, strStation, strNode), &strNew)) {
        return;   // 没变（或清单这时已经不是多模板了）：不写
    }
    QString strErr;          // 写不进去的原因
    QStringList lstFixes;    // setParam 的钳位说明（清单是文本参数，不会有）
    // 与面板改参同一条写路：热更新 + 置脏 + 审计。算子多模板时只读清单，这一步之后改动才真正生效
    if (!m_solution.setParam(strStation, strNode, keyTemplates(), strNew, m_registry, &strErr, &lstFixes)) {
        QZ_LOGW("FlowEditController", QStringLiteral("%1/%2：模板清单没同步上：%3").arg(strStation, strNode, strErr));  // 20261031 ZJH 日志记下没同步上的原因
        m_pToolBar->setHint(tr("改动写进了编辑缓冲，但模板清单没同步上：%1").arg(strErr), true);  // 20261031 ZJH 顶栏红字说清单没同步上
        return;  // 20261031 ZJH 不往下通知
    }
    m_pProps->refresh();                                        // 面板上的清单那一行跟上
    emit paramCommitted(strStation, strNode, keyTemplates());   // 运行画面跟上
}

// 20261031 ZJH 主界面就地训练：存大图这一帧为参考图并提交重训，做成一步撤销，再自动运行到此看结果
void FlowEditController::trainInline() {
    const QString strStation = m_pProps->station();   // 面板此刻显示的节点：「训练」按钮就长在它的参数里
    const QString strNode = m_pProps->node();          // 20261031 ZJH 面板此刻显示的节点
    if (strNode.isEmpty()) return;                     // 面板空着：没有要训的节点
    // 掩模会话占着大图（铺着参考图），此时训练会把会话底图当工作图存下去——先让用户收掉
    if (m_pSetup->regionSessionActive()) {
        // 20261031 ZJH 顶栏红字说先收掉掩模会话
        m_pToolBar->setHint(tr("正在编辑掩模 / 负区域，先点编辑条上的「完成」或「取消」再训练"), true);
        return;  // 20261031 ZJH 不训练
    }
    // 上一次试跑还在跑：训练完要自动跑一次看结果，执行器忙着会被拒，参考图却已经换了——先等它跑完
    // 20261102 ZJH 钉图 P2：上面那条拒绝去掉——改了就重算之后执行器常在忙（一次自动重算），训练被拒就成了常态；
    // 现在 runLocal 忙时把训练后的那一次记下、这一轮回来接着跑（见 runLocal 忙态那道闸），参考图换了也一定会在新图上跑到
    wrapUpActiveRoi();   // 正在框 ROI：先按「完成」收掉（松手时已经写过），训练完的结果才能摆到大图上
    int nTpl = -1;       // 多模板时训的是第几份
    if (!resolveInlineTemplate(strStation, strNode, &nTpl)) return;   // 认不出是哪一份：顶栏已说原因
    m_pSetup->setTarget(strStation, strNode);          // 训练链按控制器的目标写
    // 20261025 ZJH P2-b4a：这一次训练（参考图原地覆盖 + refImage + 训练计数 + 模板清单镜像）算一步；改前在动手前取（模板已认出，文件按它抓）
    openUndoBracket(UndoBracketKind::Train, strStation, strNode, tr("训练「%1」").arg(strNode));
    QString strErr;       // 失败原因（没有图 / 写盘失败 / 参数被拒）
    QString strRefPath;   // 存下来的参考图（绝对路径）
    // 存大图此刻那一帧（所见即所训）为参考图 + 递增训练计数；产线那边下一轮按它重建
    const bool bTrained = m_pSetup->trainCurrentNode(&strErr, &strRefPath);   // 20261102 ZJH 存图 + 递增训练计数
    if (!bTrained) {                                                                                // 20261007 ZJH 训练失败
        // 不弹框（用户 09-30：主界面上做的事不弹东西出来）：红字挂在顶栏，直到下一个动作
        QZ_LOGW("FlowEditController", QStringLiteral("主界面训练 %1/%2 失败：%3").arg(strStation, strNode, strErr));
        m_pToolBar->setHint(tr("训练失败：%1").arg(strErr), true, true);  // 20261031 ZJH 顶栏红字说训练失败，挂着
        closeUndoBracket(UndoBracketKind::Train);   // 20261025 ZJH P2-b4a：半截写进去的（参考图写了、计数没提交上）照样是一步
        return;  // 20261031 ZJH 不自动运行
    }
    QZ_LOGI("FlowEditController", QStringLiteral("主界面训练 %1/%2：参考图 %3").arg(strStation, strNode, strRefPath));  // 20261031 ZJH 日志记下训练与参考图
    syncTemplateList(strStation, strNode, nTpl);    // 多模板：新参考图镜像回那一份（算子只读清单）
    m_pCanvas->refreshNodeBadges();                 // 「尚未设定 / 没训练」角标跟上
    emit paramCommitted(strStation, strNode, QString());   // 运行画面重读（训练一次写多个键，键给空）
    closeUndoBracket(UndoBracketKind::Train);   // 20261025 ZJH P2-b4a：写的都做完了：登记（本地试跑不写方案）
    // 自动运行到此：本地实例当场按新参考图建模，匹配结果画在大图上（冻在训练用的那一帧）。
    // 本地试跑跑的是草稿，要草稿里的名字；预览节点就是它（同 scheduleAutoRun），没有才退回面板上的方案名
    const QString strRunNode = m_strPreviewNode.isEmpty() ? strNode : m_strPreviewNode;
    const QString strPrefix = tr("已保存参考图 %1；").arg(QFileInfo(strRefPath).fileName());   // 20261007 ZJH 结论前的那句
    runLocal(strRunNode, QString(), false, TrialOrigin::Auto, strPrefix);  // 20261031 ZJH 自动运行到此，结论前接上那一句
}

// 20261031 ZJH 主界面就地编辑掩模或负区域：大图铺参考图、出编辑条，画完「完成」保存并重训
void FlowEditController::beginInlineRegion(bool bClutter) {
    const QString strStation = m_pProps->station();   // 面板此刻显示的节点
    const QString strNode = m_pProps->node();         // 20261031 ZJH 面板此刻显示的节点
    if (strNode.isEmpty()) return;                    // 20261031 ZJH 面板空着：不做
    if (m_pSetup->regionSessionActive()) {            // 已经在编辑掩模 / 负区域：不叠第二个（会顶掉累计的笔）
        m_pToolBar->setHint(tr("已经在编辑了：先点编辑条上的「完成」或「取消」"), true);  // 20261031 ZJH 顶栏红字说已经在编辑
        return;          // 20261031 ZJH 不叠第二个
    }
    wrapUpActiveRoi();   // 正在框 ROI：先收掉（两者抢同一个 drawing object）
    // 掩模画在参考图上：没训练过就在顶栏说。控制器那条路遇到这种情况会弹框，主界面先拦下，不弹东西
    const QString strRef = abi::resolveRecipePath(m_pSetup->nodeParam(strStation, strNode, keyRefImage()));
    // 20261031 ZJH 还没有参考图
    if (strRef.isEmpty() || !QFileInfo::exists(strRef)) {
        // 20261031 ZJH 顶栏红字说先训练
        m_pToolBar->setHint(tr("「%1」还没有参考图：先点「训练」，掩模 / 负区域是画在参考图上的").arg(strNode), true);
        return;      // 20261031 ZJH 不开会话
    }
    int nTpl = -1;   // 多模板时编辑的是第几份
    if (!resolveInlineTemplate(strStation, strNode, &nTpl)) return;  // 20261031 ZJH 认不出是哪一份：顶栏已说原因
    m_pSetup->setTarget(strStation, strNode);                   // 20261031 ZJH 会话按控制器的目标写
    m_regionTarget = RegionTarget{strStation, strNode, nTpl};   // 「完成」之后镜像与自动运行按它走
    // 20261031 ZJH 负区域还是掩模
    const RegionEditSession::Kind kind = bClutter ? RegionEditSession::Kind::Clutter : RegionEditSession::Kind::Mask;
    m_regionTarget.bClutter = bClutter;   // 20261025 ZJH P2-b4a：「完成」时开括号用（步名）
    // 大图换成参考图（压在当前画面之上，收尾弹回）、冻结、锁界面、出编辑条。失败只剩参考图文件读不出来一种
    if (!m_pSetup->beginRegionSession(kind)) return;
    // 20261031 ZJH 顶栏说正在编辑哪一种、画在哪、怎么收尾
    m_pToolBar->setHint(bClutter ? tr("正在编辑「%1」的负区域（画在参考图上）：画完点编辑条上的「完成」保存并重训").arg(strNode)
                                 : tr("正在编辑「%1」的掩模（画在参考图上）：画完点编辑条上的「完成」保存并重训").arg(strNode),
                        false);
}

// 20261031 ZJH 掩模或负区域会话「完成」之后：镜像回清单、角标与别处跟上，再自动运行到此
void FlowEditController::onRegionSessionFinished(const QString& strKindLabel) {
    const RegionTarget target = m_regionTarget;   // 这次会话的目标（开始时记下的）
    m_regionTarget = RegionTarget();               // 20261031 ZJH 目标用过就清
    if (target.strNode.isEmpty()) return;          // 不是本类开的会话（兜底）
    syncTemplateList(target.strStation, target.strNode, target.nTplIndex);   // 多模板：新掩模镜像回那一份
    m_pCanvas->refreshNodeBadges();                // 20261031 ZJH 「尚未设定 / 没训练」角标跟上
    emit paramCommitted(target.strStation, target.strNode, QString());       // 运行画面重读
    // 20261025 ZJH P2-b4a：这一步在接在控制器「完成」之后的那个槽里登记（镜像已在上面写完；所有路径都走那里）
    if (target.strStation != m_strStation) return;   // 会话期间工位下拉锁着，理论上不会；换过就不跑别的工位
    // 自动运行到此：本地实例按新掩模重训，结果画在大图上（控制器已把画面弹回会话前那张）
    const QString strRunNode = m_strPreviewNode.isEmpty() ? target.strNode : m_strPreviewNode;
    // 20261031 ZJH 自动运行到此，结论前说已保存
    runLocal(strRunNode, QString(), false, TrialOrigin::Auto, tr("已保存%1并提交重训；").arg(strKindLabel));
}

// 20261031 ZJH 双击画布卡片：选中它；没建过模的模板节点直接拖模型框，接了模板页的转过去
void FlowEditController::onNodeCardActivated(const QString& strNode) {
    // 20260919 ZJH 双击卡片体原本是开节点设置窗口（「我要给这个节点做模板」是画布上最自然的一个动作）。
    // 20260930 ZJH 不开窗口了：选中它（右栏、框选条跟着走），模板类节点还没建过模就直接进入拖模型框——
    // 松手即建模（画区域即训练），与窗口开窗时「替用户摆好模型框」（maybeStartModeling）是同一个意图
    m_pCanvas->selectNode(strNode);   // 框选 / 掩模编辑中画布选中锁着，会被原地退回（锁的那一方已经说过原因）
    flushSync();                      // 20261004 ZJH 改了就生效：刚拖进来、同步还排着的节点当场写进方案
    // 20260926 ZJH D1-P2 的口径：画布上是草稿名，方案里认的是映射后的名字（liveTargetOf：映射换名 + 核类型）
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    // 20261031 ZJH 草稿名换成方案里的名字
    const QString strTarget = pDef ? m_model.liveTargetOf(strNode, pDef->flow, nullptr) : QString();
    // 同步了还找不到：画布上的改动没能写进方案（校验不过 / 身份不够），原因 applyTopology 已经写在顶栏——
    // 参数、框、模板都无处可写，什么都不做（20261004 ZJH 原来这里提示「先点应用到运行」，那个按钮已经删了）
    if (strTarget.isEmpty()) return;
    // 选中被拒（锁着）或面板没跟上：什么都不做
    if (m_pProps->station() != m_strStation || m_pProps->node() != strTarget || imageBusy()) return;
    const vision::FlowNode* pNode = pDef->flow.node(strTarget);   // 方案里的这个节点
    const bool bTemplate = pNode && needsModeling(m_registry.paramSpecs(pNode->strType));   // 模板类（有参考图要建模）
    // 20261031 ZJH 有参考图算建过模
    const bool bModeled = !effectiveParam(m_solution, m_registry, m_strStation, strTarget, keyRefImage()).toString().isEmpty();
    // 20261011 ZJH Q2c-T10 训练统一入口：接了模板制作页时，没训练的模板类 / 训练集节点双击 → 模板页那一条；训练过的说一句去哪改
    if (pNode && routesToTemplatePage(m_strStation, strTarget)) {   // 20261011 ZJH Q2c 评审 F21
        // 20261031 ZJH 按类型与规格认出训练种类
        const TrainKind eKind = trainKindOf(pNode->strType, m_registry.paramSpecs(pNode->strType));
        bool bTrained = bModeled;   // 20261011 ZJH 模板类：有参考图 = 训练过
        if (eKind == TrainKind::Counter) {   // 20261011 ZJH 训练集：完成过训练（计数 > 0）或有模型文件 = 训练过
            // 20261031 ZJH 计数读「finishRequest」，模型文件读「modelFile」，两者有一个就算训练过
            bTrained = effectiveParam(m_solution, m_registry, m_strStation, strTarget, QStringLiteral("finishRequest")).toInt() > 0
                       || !effectiveParam(m_solution, m_registry, m_strStation, strTarget, QStringLiteral("modelFile")).toString().isEmpty();
        }
        // 20261031 ZJH 模板页上有对应工具：转过去
        if (const std::optional<TplTool> optTool = templateToolForCard(eKind, bTrained)) {
            emit templatePageRequested(m_strStation, strTarget, static_cast<int>(*optTool));  // 20261031 ZJH 请模板页选中并按下工具
            return;  // 20261031 ZJH 已转去模板页
        }
        // 20261031 ZJH 训练过的模板类：说去哪改
        if (eKind == TrainKind::Template || eKind == TrainKind::Counter) {
            // 20261031 ZJH 顶栏说参数在右侧、重训去模板页
            m_pToolBar->setHint(tr("「%1」的模板就在工作区里改：框、掩模、训练、版本都在那里；连线与结果点「工具面板」").arg(strTarget), false);   // 20261103 ZJH U4：模板就地做
            return;  // 20261031 ZJH 不就地做
        }
    }
    // 20261031 ZJH 没建过模的模板节点、面板可编辑
    if (bTemplate && !bModeled && !m_pProps->readOnly()) {
        // 没建过模：直接开始在大图上拖模型框（与框选条上选「模型区」同一条路）
        onRoiToolClicked(keyModelRoi());
        return;  // 20261031 ZJH 已开始拖模型框
    }
    // 20261031 ZJH 顶栏说参数在右侧、怎么重建模或框区域
    m_pToolBar->setHint(bTemplate ? tr("「%1」：参数在右侧；重新建模点「训练」，或点图像上方的「ROI」重框模型区").arg(strTarget)
                                  : tr("「%1」：参数在右侧；要框区域点图像上方的「ROI」").arg(strTarget),
                        false);
}

// 20261031 ZJH 把剪贴的参数粘进方案里的这个节点：只粘能搬的键，引用不同整次不粘，作为一步可撤销
void FlowEditController::pasteParamsToLive(const QString& strCur, const abi::ParamSet& params) {
    const vision::StationDef* pDef = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位在方案里的那一份
    const QString strLive = pDef ? m_model.liveTargetOf(strCur, pDef->flow, nullptr) : QString();  // 20261031 ZJH 草稿名换成方案名
    if (strLive.isEmpty()) return;   // 20260926 ZJH 画布判的时候还是已应用、此刻不是了（不该发生）：什么都不做
    // 20260926 ZJH D1-R1：直写方案 = 改产线参数，与属性面板同一道权限闸（画布右键菜单在降权后可能还开着）
    if (!PermGuard::instance().can(Capability::EditParams)) {
        m_pToolBar->setHint(tr("当前身份不能改参数，粘贴没有写入"), true);  // 20261031 ZJH 顶栏红字说身份不够
        return;  // 20261031 ZJH 不粘
    }
    // 20260926 ZJH 能搬的键才粘（planParamTransplant，规则见 RecipeDiff.h）：文件类不搬；节点引用不写，且剪贴内容的引用必须与
    // 目标此刻的有效引用相同——不同就整次不粘（D1-R3：单挡引用会拼出自相矛盾的一组，写引用又会在跨应用撤销 / 重做时写回悬空的旧名）
    const QString strType = pDef->flow.node(strLive)->strType;
    const QVector<abi::ParamSpec> vecSpecs = m_registry.paramSpecs(strType);  // 20261031 ZJH 这类工具的参数规格
    // 20261031 ZJH 按规则挑出能搬的键，并核引用是否相同
    const ParamTransplant plan = planParamTransplant(strType, vecSpecs, params, m_model.effectiveParams(strCur));
    // 20261031 ZJH 引用与复制来源不同
    if (!plan.lstRefMismatch.isEmpty()) {
        // 20261031 ZJH 顶栏红字说不粘的原因与怎么换上游
        m_pToolBar->setHint(tr("「%1」读的上游与复制来源不同（%2）——整份粘过去会拼出对不上的参数，没有粘贴；要换上游请连线或用「选…」")
                                .arg(strCur, plan.lstRefMismatch.join(tr("、"))), true);
        return;  // 20261031 ZJH 不粘
    }
    // 20261031 ZJH 没有可粘的键
    if (plan.params.keys().isEmpty()) {
        m_pToolBar->setHint(tr("没有可粘的参数（文件 / 区域 / 模板类不在节点间搬，节点引用随连线定）"), true);  // 20261031 ZJH 顶栏红字说哪些类不搬
        return;  // 20261031 ZJH 不粘
    }
    // 20260926 ZJH D1-R1：方案里没写的键（稀疏配方）按规格缺省在跑——「粘贴之前的值」就是缺省值，撤销要把它写回来，
    // 不能当成「原先没有这个键」不还原（那样产线一直留着粘贴值）
    QHash<QString, QVariant> mapDefaults;
    // 20261031 ZJH 铺好各键的规格缺省
    for (const abi::ParamSpec& spec : vecSpecs) mapDefaults.insert(spec.strKey, spec.varDefault);
    // 20260926 ZJH 读写每次按草稿名现找方案节点：之后改名、应用过，撤销 / 重做仍写对节点
    auto fnRead = [this, strCur, mapDefaults](const QString& strKey) -> QVariant {
        const vision::StationDef* p = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位在方案里的那一份
        const QString strL = p ? m_model.liveTargetOf(strCur, p->flow, nullptr) : QString();  // 20261031 ZJH 草稿名换成方案名
        const vision::FlowNode* pNode = strL.isEmpty() ? nullptr : p->flow.node(strL);        // 20261031 ZJH 方案里的节点
        if (!pNode) return QVariant();  // 20261031 ZJH 节点不在：无效值
        // 20261031 ZJH 写了用写的，没写取规格缺省
        return pNode->params.contains(strKey) ? pNode->params.value(strKey) : mapDefaults.value(strKey);
    };
    // 20261031 ZJH 写一个键：写进方案，面板与别处跟上
    auto fnWrite = [this, strCur](const QString& strKey, const QVariant& value, QString* pErr) -> bool {
        const vision::StationDef* p = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位在方案里的那一份
        const QString strL = p ? m_model.liveTargetOf(strCur, p->flow, nullptr) : QString();           // 20261031 ZJH 草稿名换成方案名
        if (strL.isEmpty()) { if (pErr) *pErr = tr("节点不在方案里"); return false; }  // 20261031 ZJH 节点不在方案里：写不了
        if (!m_solution.setParam(m_strStation, strL, strKey, value, m_registry, pErr)) return false;   // 校验 / 钳位 / 热更新 / 审计
        m_pProps->refresh();                              // 与面板提交同一套后续：刷新面板与另外两个窗口（引用键从不经这里写）
        emit paramCommitted(m_strStation, strL, strKey);  // 20261031 ZJH 通知外面这个键已提交
        return true;  // 20261031 ZJH 写成了
    };
    // 20261031 ZJH 造一条粘贴参数的可撤销命令
    auto* pCmd = new LiveParamsCommand(strCur, plan.params, fnRead, fnWrite);
    // 20260927 ZJH D1-R5：重做 = 再粘一次，按同一条规则再核（撤销之后目标的上游可能已在面板里改掉——那条路直写方案、不清重做栈）。
    // 剪贴内容整份留着，比较用同一个 planParamTransplant；权限也再核一次。必须在 push 之前装上：push 立刻 redo
    pCmd->setGuard([this, strCur, strType, params]() -> QString {
        if (!PermGuard::instance().can(Capability::EditParams)) return tr("当前身份不能改参数");  // 20261031 ZJH 没有改参数权限：拒
        const vision::StationDef* p = m_solution.station(m_strStation);                  // 20261031 ZJH 当前工位在方案里的那一份
        const QString strL = p ? m_model.liveTargetOf(strCur, p->flow, nullptr) : QString();  // 20261031 ZJH 草稿名换成方案名
        const vision::FlowNode* pNode = strL.isEmpty() ? nullptr : p->flow.node(strL);  // 20261031 ZJH 方案里的节点
        if (!pNode || pNode->strType != strType) return tr("「%1」已不在方案里").arg(strCur);   // 删了 / 换了类型
        // 20261031 ZJH 按同一条规则再核一次
        const ParamTransplant planNow = planParamTransplant(strType, m_registry.paramSpecs(strType), params, m_model.effectiveParams(strCur));
        // 20261031 ZJH 引用已与复制来源不同
        if (!planNow.lstRefMismatch.isEmpty()) {
            // 20261031 ZJH 说不能再粘的原因
            return tr("「%1」读的上游已与复制来源不同（%2）").arg(strCur, planNow.lstRefMismatch.join(tr("、")));
        }
        return QString();   // 能粘
    });
    m_model.pushCommand(pCmd);   // push 立刻 redo：逐键写方案（值没变的键不写）
    // 20260926 ZJH 说清楚写了几项、跳过什么、哪些被拒（push 之后同一语句里读一次结果，命令归撤销栈所有）
    QString strHint = pCmd->writtenKeys().isEmpty()
                          ? tr("「%1」的参数本来就是这些值，没有写入").arg(strCur)
                          : tr("已把 %1 项参数写进「%2」（立即生效，Ctrl+Z 可撤）").arg(pCmd->writtenKeys().size()).arg(strCur);
    // 20261031 ZJH 补一句不粘的文件、区域、模板类
    if (!plan.lstFileLike.isEmpty()) strHint += tr("；文件 / 区域 / 模板类不粘：%1").arg(plan.lstFileLike.join(tr("、")));
    // 20261031 ZJH 补一句被拒的那几行
    if (!pCmd->failedLines().isEmpty()) strHint += tr("；被拒：%1").arg(pCmd->failedLines().join(tr("；")));
    m_pToolBar->setHint(strHint, !pCmd->failedLines().isEmpty());  // 20261031 ZJH 顶栏说结果，有被拒的标红
    m_pCanvas->refreshNodeBadges();  // 20261031 ZJH 角标跟上
    scheduleAutoRun(strCur);   // 本地结果态下改参自动重跑本节点（与面板改参同款）
}

// ============================================================================
// 20261011 ZJH Q2b-T3 工具流程 / 工具工作区的写入口（设计 §3、§4.3）。名字一律是草稿名；拓扑经画布（图元、锁、成环检查同一条路），
// 已应用节点的参数经 LiveParamsCommand 直写方案（与面板同一口径：校验、钳位、热更新、审计），二者包进一个宏——一步撤销
// ============================================================================

// 20261011 ZJH Q2b-T3：撤销 / 重做一步（原为构造函数里的 lambda，挂在画布的快捷键上；画布在检测工位上藏着，工具流程与工作区也挂这一个）
// 20261031 ZJH 此刻能不能撤销 / 重做：框选或掩模编辑中、正在挑图时都不行
bool FlowEditController::undoAllowed(QString* pWhy) const {
    if (m_pCanvas->selectionLocked()) {   // 20261025 ZJH 框选 / 掩模编辑中：场景在浮层底下被换掉，框会画到错的位置上
        if (pWhy) *pWhy = tr("正在编辑 ROI，已锁定，无法撤销/重做");  // 20261031 ZJH 说正在编辑 ROI
        return false;                     // 20261031 ZJH 不能撤
    }
    if (m_pPick) {   // 20261027 ZJH A3 评审二：挑图那一批收尾时整份写索引，中途撤掉别的样本步会写回幽灵条目
        if (pWhy) *pWhy = tr("正在从生产里挑图：挑完再撤销 / 重做");  // 20261031 ZJH 说挑完再撤
        return false;  // 20261031 ZJH 不能撤
    }
    return true;       // 20261031 ZJH 能撤
}

// 20261031 ZJH 接上（或摘掉）方案撤销会话：草稿命令推到会话栈，停掉自带的撤销快捷键，挂上收尾、守卫、换工位与重画钩子
void FlowEditController::setUndoSession(UndoSession* pSession) {
    m_pUndoSession = pSession;  // 20261031 ZJH 记下会话
    m_model.setUndoStack(pSession ? pSession->stack() : nullptr);   // 20261025 ZJH 草稿命令推到会话栈
    // 20261025 ZJH 编辑器自己挂的撤销 / 重做快捷键：接了会话就停（运行窗口挂全窗口那一份；工具流程、工作区里自带的同样停掉）
    QVector<QShortcut*> vecAll = m_vecUndoShortcuts;
    // 20261031 ZJH 在工具流程与工作区里找自带的撤销 / 重做快捷键
    for (QWidget* pHost : {static_cast<QWidget*>(m_pToolFlow), static_cast<QWidget*>(m_pWorkspace)}) {
        if (!pHost) continue;  // 20261031 ZJH 没建：跳过
        // 20261031 ZJH 逐个看它们的快捷键
        for (QShortcut* pSc : pHost->findChildren<QShortcut*>()) {
            const QKeySequence seq = pSc->key();  // 20261031 ZJH 这个快捷键的按键
            if (seq == keys::undo() || seq == keys::redo() || seq == keys::redoAlt()) vecAll << pSc;  // 20261031 ZJH 是撤销 / 重做的就收进来
        }
    }
    for (QShortcut* pSc : vecAll) pSc->setEnabled(pSession == nullptr);  // 20261031 ZJH 接了会话就停掉，摘了就恢复
    if (!pSession) return;            // 20261031 ZJH 摘会话：不挂钩子
    if (m_pCloserFor != pSession) {   // 20261025 ZJH P2-b4a：撤 / 重做之前先把手上的框按「完成」收掉、登记上（撤的就是它）；同一个会话只挂一次
        m_pCloserFor = pSession;      // 20261031 ZJH 记下已为这个会话挂过
        const QPointer<FlowEditController> pSelf(this);  // 20261031 ZJH 钩子里用的弱引用
        // 20261026 ZJH P2-c3 评审 I2：「图像源」页上停手 0.3 s 里的曝光 / 增益先交掉、登记上（撤的就是它）
        pSession->addFlushFn([pSelf, pSession] {
            // 20261031 ZJH 编辑器还在且仍接着这个会话：交掉相机区停手中的改动
            if (pSelf && pSelf->m_pUndoSession == pSession && pSelf->m_pSourceCams) pSelf->m_pSourceCams->flushPending();
            // 20261104 ZJH P3 评审第 2 条：右栏工位级数值行（等帧超时）停手中的那一下同理先交（撤的就是它）
            if (pSelf && pSelf->m_pUndoSession == pSession && pSelf->m_pSideParams) pSelf->m_pSideParams->flushPending();
        });
        // 20261031 ZJH 撤 / 重做之前先把手上的框收掉
        pSession->addStepCloser([pSelf, pSession] {
            if (pSelf && pSelf->m_pUndoSession == pSession) pSelf->wrapUpActiveRoi();   // 20261025 ZJH 评审 11：摘了会话之后不替旧会话收
        });
    }
    pSession->setCurrentStationFn([this] { return m_strStation; });   // 20261025 ZJH 推命令那一刻的工位
    pSession->setEnsureStationFn([this](const QString& strStation, QString* pWhy) {   // 20261025 ZJH 撤哪一步前先回那个工位
        if (strStation == m_strStation) return true;                  // 20261031 ZJH 就是当前工位：不用切
        // 20261031 ZJH 那个工位已不在方案里
        if (!m_solution.station(strStation)) {
            if (pWhy) *pWhy = tr("这一步是在工位「%1」上做的，它已经不在方案里了").arg(strStation);         // 20261031 ZJH 说工位不在了
            return false;  // 20261031 ZJH 切不了
        }
        openStation(strStation);  // 20261031 ZJH 走打开工位的草稿仲裁
        // 20261031 ZJH 没切过去
        if (m_strStation != strStation) {
            if (pWhy) *pWhy = tr("切不到工位「%1」：先把这里没应用的改动处理掉").arg(strStation);  // 20261031 ZJH 说先处理没应用的改动
            return false;                   // 20261031 ZJH 切不了
        }
        emit stationSwitched(strStation);   // 20261025 ZJH 评审 3：编辑器自己换的工位，运行窗口左栏、判定块跟上
        return true;                        // 20261031 ZJH 切过去了
    });
    pSession->setSettleFn([this] {   // 20261025 ZJH 撤 / 重做前后：按模型重画、排着的同步当场做掉
        m_pCanvas->rebuildScene();   // 20261031 ZJH 画布按模型重建
        refreshFlowList();           // 20261031 ZJH 流程清单重排
        flushSync();         // 20261031 ZJH 排着的同步当场做掉
        refreshWorkspace();  // 20261031 ZJH 工作区按撤销后的方案重摆
    });
}

// 20261031 ZJH 经方案撤销会话撤 / 重做一步：掩模会话里撤的是会话的上一笔。返回是否干净地做成，消息带回给调用方
bool FlowEditController::undoRedoStep(bool bUndo, QString* pMsg) {
    if (pMsg) pMsg->clear();             // 20261031 ZJH 先清空消息
    if (!m_pUndoSession) return false;   // 20261025 ZJH 没接会话（调用方走老路）
    // 20261025 ZJH P2-b4a：掩模 / 负区域会话里——Ctrl+Z 撤会话里的上一笔（会话自己的撤销），不动撤销栈；重做说先收掉会话
    if (m_pSetup->regionSessionActive()) {
        // 20261031 ZJH 撤：撤掉会话里的上一笔
        if (bUndo) {
            const bool bUndone = m_pSetup->onRegionUndo();   // 20261025 ZJH 评审 10：一笔都没有时如实说
            // 20261031 ZJH 撤成了说怎么整个不要，没得撤就如实说
            if (pMsg) *pMsg = bUndone ? tr("撤掉了上一笔（整个不要了点编辑条上的「取消」）") : tr("这一次还没有画过笔可撤（整个不要了点编辑条上的「取消」）");
            return bUndone;  // 20261031 ZJH 返回撤没撤成
        }
        // 20261031 ZJH 重做：说先收掉会话
        if (pMsg) *pMsg = tr("正在编辑掩模 / 负区域：先点编辑条上的「完成」或「取消」再重做");
        return false;                    // 20261031 ZJH 不重做
    }
    ++m_nGateGen;                        // 20261021 ZJH Q17 评审 A-4：撤销 / 重做之后「仍然写入」核的不再是用户看到的那一条
    m_pToolBar->clearHintAction();       // 20261031 ZJH 顶栏挂着的动作按钮作废
    QString strWhy;   // 20261025 ZJH 没撤的原因 / 撤成了的告警
    const bool bDone = bUndo ? m_pUndoSession->undo(&strWhy) : m_pUndoSession->redo(&strWhy);   // 20261025 ZJH 走会话（闸、切工位、核对、审计都在那边）
    // 20261025 ZJH P2-b3 评审 2：真正撤 / 重做的那一步（撤之前取栈顶不准：设备窗口防抖中的改动会先落盘压一条，撤的是它）
    const QString strText = m_pUndoSession->lastStepText();
    bool bClean = bDone && strWhy.isEmpty();   // 20261025 ZJH 撤成了、没有告警
    if (bClean) {   // 20261025 ZJH 评审 4：直写方案的命令被拒了（下标照走、方案没变）——说原因，不说「已撤销 / 已重做」
        const QString strRefused = liveStepRefusal(bUndo, strText);  // 20261031 ZJH 直写方案的命令有没有被拒
        // 20261031 ZJH 被拒了：说原因
        if (!strRefused.isEmpty()) {
            if (pMsg) *pMsg = strRefused;  // 20261031 ZJH 原因作为消息
            return false;                  // 20261031 ZJH 不算做成
        }
    }
    // 20261031 ZJH 干净做成说已撤销或已重做，否则说会话给的原因
    if (pMsg) *pMsg = bClean ? (bUndo ? tr("已撤销：%1").arg(strText) : tr("已重做：%1").arg(strText)) : strWhy;
    syncSamplePage();   // 20261027 ZJH A3-a3b：撤 / 重做了加样本那一步，计数跟上
    if (bDone) queueAfterUndo();   // 20261102 ZJH 钉图 P3：撤 / 重做了（带告警也是撤了）：调机图上补跑结果旧了的
    return bClean;      // 20261031 ZJH 返回是否干净做成
}

// 20261031 ZJH 刚撤 / 重做的那一步若是直写方案的命令且被拒：返回原因，没被拒返回空
QString FlowEditController::liveStepRefusal(bool bUndo, const QString& strText) const {
    const QUndoStack* pStack = m_model.undoStack();  // 20261031 ZJH 草稿的撤销栈
    // 20260927 ZJH D1-R5：粘贴直写方案的重做被核验拦下（上游此刻已不同等）：说出原因，不能说「已重做」。刚重做的命令在 index()-1
    if (!bUndo && pStack->index() > 0) {
        // 20261031 ZJH 刚重做的是批量写参命令吗
        const auto* pLive = dynamic_cast<const LiveParamsCommand*>(pStack->command(pStack->index() - 1));
        // 20261031 ZJH 被核验拦下：说没有重做与原因
        if (pLive && !pLive->refusedReason().isEmpty()) return tr("没有重做「%1」：%2，一项都没写").arg(strText, pLive->refusedReason());
        // 20261015 ZJH Q13c-T3：开放标记的重做被核对拒了（撤销之后别处占了那个名字 / 位号）：说原因
        const auto* pExp = dynamic_cast<const LiveExposesCommand*>(pStack->command(pStack->index() - 1));
        // 20261031 ZJH 开放标记的重做被拒：说原因
        if (pExp && !pExp->refusedReason().isEmpty()) return tr("没有重做「%1」：%2").arg(strText, pExp->refusedReason());
    }
    // 20261015 ZJH Q13c-T3：开放标记的撤销没写回（之后被别处改过 / 写回被核对拒）：说原因。刚撤销的命令在 index()
    if (bUndo && pStack->index() < pStack->count()) {
        // 20261031 ZJH 刚撤销的是开放标记命令吗
        const auto* pExp = dynamic_cast<const LiveExposesCommand*>(pStack->command(pStack->index()));
        // 20261031 ZJH 撤销没写回：说原因
        if (pExp && !pExp->undoRefusedReason().isEmpty()) return tr("「%1」没有撤回：%2").arg(strText, pExp->undoRefusedReason());
    }
    return QString();   // 20261025 ZJH 没被拒
}

// 20261031 ZJH 撤销 / 重做入口：接了会话走会话，否则走草稿撤销栈并重建画布与同步
void FlowEditController::undoRedo(bool bUndo) {
    if (m_pUndoSession) {   // 20261025 ZJH P2-b：走方案会话，结果写编辑器顶栏
        QString strMsg;     // 20261031 ZJH 结果消息
        const bool bOk = undoRedoStep(bUndo, &strMsg);  // 20261031 ZJH 走方案会话撤 / 重做
        m_pToolBar->setHint(strMsg, !bOk);              // 20261031 ZJH 顶栏说结果，没干净做成标红
        return;             // 20261031 ZJH 已处理
    }
    if (m_pCanvas->selectionLocked()) { m_pToolBar->setHint(tr("正在编辑 ROI，已锁定，无法撤销/重做"), true); return; }  // 20261031 ZJH 图上正在编辑 ROI：不撤
    QUndoStack* pStack = m_model.undoStack();  // 20261031 ZJH 草稿的撤销栈
    // 20261031 ZJH 没有可撤或可重做的
    if (bUndo ? !pStack->canUndo() : !pStack->canRedo()) {
        // 20261031 ZJH 顶栏说没有可撤销或可重做的
        m_pToolBar->setHint(bUndo ? tr("没有可撤销的操作") : tr("没有可重做的操作"), false);
        return;    // 20261031 ZJH 不做
    }
    flushSync();   // 20261012 ZJH Q5：上一步撤销 / 重做排着的同步当场做掉（连按两次重做时，写参那一步要找得到刚重做出来的工具）
    ++m_nGateGen;                    // 20261021 ZJH Q17 评审 A-4：撤销 / 重做之后「仍然写入」核的不再是用户看到的那一条
    m_pToolBar->clearHintAction();   // 20261031 ZJH 顶栏挂着的动作按钮作废
    const QString strText = bUndo ? pStack->undoText() : pStack->redoText();  // 20261031 ZJH 记下这一步的说明文字
    if (bUndo) pStack->undo(); else pStack->redo();  // 20261031 ZJH 撤或重做一步
    m_pCanvas->rebuildScene();   // 命令只碰模型；场景整体按模型重建（自动布局早就是这么走的，少一条平行代码）
    refreshFlowList();           // 20260914 ZJH M1-T7c
    scheduleSync();              // 20261004 ZJH 撤销 / 重做同样改了就生效（这条路不经画布的 modelChanged）
    queueAfterUndo();            // 20261102 ZJH 钉图 P3：调机图上补跑结果旧了的（被拒的那一步方案没变：到点核出全新就不跑）
    // 20261025 ZJH 直写方案的命令被拒了：说原因（判据抽成 liveStepRefusal，会话那条路同用）
    const QString strRefused = liveStepRefusal(bUndo, strText);
    // 20261031 ZJH 被拒了：顶栏红字说原因
    if (!strRefused.isEmpty()) {
        m_pToolBar->setHint(strRefused, true);  // 20261031 ZJH 顶栏红字说原因
        return;  // 20261031 ZJH 不说已撤销
    }
    // 20261031 ZJH 顶栏说已撤销或已重做哪一步
    m_pToolBar->setHint((bUndo ? tr("已撤销：%1") : tr("已重做：%1")).arg(strText), false);
}

// 20261031 ZJH 编辑失败的统一出口：原因交给调用方并在顶栏红字说，返回假
bool FlowEditController::failEdit(const QString& strWhy, QString* pWhy) {
    if (pWhy) *pWhy = strWhy;          // 20261011 ZJH 交给调用方（工作区写在自己的提示里）
    m_pToolBar->setHint(strWhy, true);  // 20261011 ZJH 顶栏红字（不弹框）
    return false;                      // 20261011 ZJH 一律返回假
}

// 20261031 ZJH 造一条单键写参的可撤销命令（多键版的特例）
LiveParamsCommand* FlowEditController::makeLiveParamCommand(const QString& strCur, const QString& strKey, const QVariant& value) {
    abi::ParamSet params;   // 20261012 ZJH Q5：只这一个键（多键版的特例）
    params.set(strKey, value);                      // 20261031 ZJH 放进要写的键值
    LiveParamsCommand* pCmd = makeLiveParamsCommand(strCur, params);   // 20261012 ZJH 同一条路
    // 20261102 ZJH 钉图 P3（真界面走查：改的是阈值，撤销后底栏却说「已撤销：粘贴参数到「卡尺」」）：单键改参的撤销说法
    // 照右栏面板那一路写「改「工具」的 参数名」，参数名取界面显示名（连接 / 断开外面包着宏，用的是宏的说法，不受影响）
    QString strLabel = strKey;   // 20261102 ZJH 缺省用键名
    if (const vision::FlowNode* pNode = m_model.flow().node(strCur)) {   // 20261102 ZJH 草稿里的节点
        // 20261102 ZJH 在规格里找这个键的显示名
        for (const abi::ParamSpec& spec : m_registry.paramSpecs(pNode->strType)) {
            if (spec.strKey == strKey && !spec.strLabel.isEmpty()) strLabel = trTool(spec.strLabel);   // 20261102 ZJH 按界面语言
        }
    }
    pCmd->setText(tr("改「%1」的 %2").arg(strCur, strLabel));   // 20261102 ZJH 同面板那一路的句式
    return pCmd;                                               // 20261102 ZJH 交回
}

// 20261031 ZJH 造一条写参的可撤销命令：读写按草稿名现找方案节点，整批写进方案，重做时再核权限
LiveParamsCommand* FlowEditController::makeLiveParamsCommand(const QString& strCur, const abi::ParamSet& paramsIn) {
    const QStringList lstKeys = paramsIn.keys();   // 20261012 ZJH Q5：要写的键
    // 20261011 ZJH 规格缺省：方案里没写这个键时，「写之前的值」就是它（撤销要写回它，同粘贴参数 D1-R1）
    QHash<QString, QVariant> mapDefault;   // 20261012 ZJH Q5：多键各自的缺省
    // 20261031 ZJH 草稿里有这个节点：取各键的规格缺省
    if (const vision::FlowNode* pDraft = m_model.flow().node(strCur)) {
        // 20261031 ZJH 逐个看规格
        for (const abi::ParamSpec& spec : m_registry.paramSpecs(pDraft->strType)) {
            if (lstKeys.contains(spec.strKey)) mapDefault.insert(spec.strKey, spec.varDefault);  // 20261031 ZJH 是要写的键就记下缺省
        }
    }
    // 20261011 ZJH 读写每次按草稿名现找方案节点：之后改名、应用过，撤销 / 重做仍写对节点（同粘贴参数）
    auto fnRead = [this, strCur, mapDefault](const QString& strK) -> QVariant {
        const vision::StationDef* p = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位在方案里的那一份
        const QString strL = p ? m_model.liveTargetOf(strCur, p->flow, nullptr) : QString();  // 20261031 ZJH 草稿名换成方案名
        const vision::FlowNode* pNode = strL.isEmpty() ? nullptr : p->flow.node(strL);        // 20261031 ZJH 方案里的节点
        if (!pNode) return QVariant();   // 20261031 ZJH 节点不在：无效值
        if (pNode->params.contains(strK)) return pNode->params.value(strK);                   // 20261031 ZJH 方案里写了就用它
        return mapDefault.value(strK);   // 20261012 ZJH Q5：没写的取规格缺省（不是要写的键 = 无效值）
    };
    // 20261031 ZJH 单键写：写进方案、面板与别处跟上、做善后
    auto fnWrite = [this, strCur](const QString& strK, const QVariant& v, QString* pErr) -> bool {
        const vision::StationDef* p = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位在方案里的那一份
        const QString strL = p ? m_model.liveTargetOf(strCur, p->flow, nullptr) : QString();  // 20261031 ZJH 草稿名换成方案名
        if (strL.isEmpty()) { if (pErr) *pErr = tr("节点不在方案里"); return false; }                // 20261031 ZJH 节点不在方案里：写不了
        if (!m_solution.setParam(m_strStation, strL, strK, v, m_registry, pErr)) return false;   // 20261011 ZJH 校验 / 钳位 / 热更新 / 审计
        m_pProps->refresh();                       // 20261011 ZJH 面板与另外两个窗口跟上（同粘贴参数）
        emit paramCommitted(m_strStation, strL, strK);  // 20261031 ZJH 通知外面这个键已提交
        afterParamWritten(m_strStation, strL, strK);   // 20261021 ZJH Q17：同面板提交的善后（撤销 / 重做也走这里）
        return true;  // 20261031 ZJH 写成了
    };
    auto* pCmd = new LiveParamsCommand(strCur, paramsIn, fnRead, fnWrite);   // 20261012 ZJH Q5：要写的几个键一起
    // 20261012 ZJH Q5 评审 B-4：多键整批写进方案（整批校验、工位只热更新一次）——逐键写时两键之间工位会拿「新框 + 旧极性」这种
    // 半新半旧的参数跑一件，σ 夹小的建议中间态还会被引擎整份拒收
    pCmd->setBatchWrite([this, strCur](const QVariantMap& values, QString* pErr) -> bool {
        const vision::StationDef* p = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位在方案里的那一份
        const QString strL = p ? m_model.liveTargetOf(strCur, p->flow, nullptr) : QString();  // 20261031 ZJH 草稿名换成方案名
        // 20261031 ZJH 节点不在方案里
        if (strL.isEmpty()) {
            if (pErr) *pErr = tr("节点不在方案里");  // 20261031 ZJH 说节点不在方案里
            return false;                     // 20261031 ZJH 写不了
        }
        if (!m_solution.setParams(m_strStation, strL, values, m_registry, pErr)) return false;   // 20261012 ZJH 一个不过一个字不写
        m_pProps->refresh();   // 20261012 ZJH 面板与另外两个窗口跟上（同单键写）
        // 20261031 ZJH 每个键各通知一次已提交
        for (auto it = values.cbegin(); it != values.cend(); ++it) emit paramCommitted(m_strStation, strL, it.key());
        for (auto it = values.cbegin(); it != values.cend(); ++it) afterParamWritten(m_strStation, strL, it.key());   // 20261021 ZJH Q17：善后
        return true;           // 20261031 ZJH 写成了
    });
    // 20261011 ZJH 重做时再核权限（降权之后不许重做出一次改参）
    pCmd->setGuard([]() -> QString {
        // 20261031 ZJH 有改参数权限放行（返回空），否则返回原因
        return PermGuard::instance().can(Capability::EditParams) ? QString() : QCoreApplication::translate("quartz::ui::FlowEditController", "当前身份不能改参数");
    });
    return pCmd;   // 20261011 ZJH 调用方 push（push 立刻 redo）
}

// 20261031 ZJH 插入一个工具：接在锚点后面（并列分支时不接管锚点的后继），自动连图，一个宏一步撤销。返回新节点名，失败返回空
QString FlowEditController::insertTool(const QString& strType, const QString& strDisplay, const QString& strAnchor, QString* pWhy, bool bBranch) {
    if (m_strStation.isEmpty()) { failEdit(tr("没有打开工位"), pWhy); return QString(); }        // 20261031 ZJH 没有打开工位：失败
    if (refuseIfStructLocked()) { if (pWhy) *pWhy = m_strStructLock; return QString(); }   // 20261011 ZJH 装配主干：顶栏已说原因
    if (!m_registry.has(strType)) { failEdit(tr("这台机器没装「%1」").arg(strDisplay), pWhy); return QString(); }  // 20261031 ZJH 这台机器没装这个算子：失败
    if (m_pCanvas->selectionLocked()) { failEdit(tr("正在编辑 ROI：先完成或取消再加工具"), pWhy); return QString(); }     // 20261031 ZJH 图上正在编辑 ROI：失败
    const ToolInsertPlan plan = planToolInsert(m_model.effectiveFlow(), m_registry, strType, strAnchor);   // 20261011 ZJH 接在哪、连哪张图
    QPointF pt(40.0, 40.0);   // 20261011 ZJH 画布坐标（画布在检测工位上藏着，只给它用）：放锚点下方
    // 20261031 ZJH 有锚点就放在它下方
    if (const vision::FlowNode* pA = m_model.flow().node(plan.strAnchor)) pt = QPointF(pA->dPosX, pA->dPosY + 120.0);
    // 20261103 ZJH 自成一支的图像源（流程不空）：摆在最右边一列的顶上（画布在检测工位上藏着，只为别和第一个图像源叠在一起）
    else if (strType == QLatin1String("ImageSource") && !m_model.flow().nodes.isEmpty()) {
        double dMaxX = 0.0;   // 20261103 ZJH 现有节点最靠右的横坐标
        for (const vision::FlowNode& n : m_model.flow().nodes) dMaxX = std::max(dMaxX, n.dPosX);   // 20261103 ZJH 逐个比
        pt = QPointF(dMaxX + 240.0, 40.0);   // 20261103 ZJH 再往右一列
    }
    // 20261103 ZJH 图像源自动配相机（用户 11-03 单工位 4 相机）：工位里还没有图像源在读的那台；都在读了交回空（插完再给工位加一台新相机）
    const QString strFreeCam = strType == QLatin1String("ImageSource") ? unusedSourceCamera() : QString();
    QUndoStack* pStack = m_model.undoStack();  // 20261031 ZJH 草稿的撤销栈
    pStack->beginMacro(tr("插入工具「%1」").arg(strDisplay));  // 20261031 ZJH 开一个宏：建节点、连线、接管后继合成一步
    const QString strName = m_pCanvas->addNodeAt(strType, strDisplay, pt, false);   // 20261011 ZJH 建节点（Q2b 评审 I1：先不选中——选中会同步，把还没连上的半截写进方案）
    bool bOk = !strName.isEmpty();                       // 20261031 ZJH 建成没有
    // 20261031 ZJH 有锚点：接上锚点
    if (bOk && !plan.strAnchor.isEmpty()) {
        bOk = m_pCanvas->connectWithBind(plan.strAnchor, strName);   // 20261011 ZJH 接上锚点 + 自动连图（基准沿第一个前驱）
    }
    // 20261110 ZJH P3：汇总类工具（判定 / 几何运算 / 计算）把锚点并列的兄弟也接进来——各一条边（保证执行顺序），同一个宏一次撤干净；
    // 兄弟接不上（锁着等）的跳过、不让整次插入失败。并列分支（bBranch）是用户明确要的摆法，不替他收兄弟
    QStringList lstJoined;   // 20261110 ZJH P3：真接上的兄弟
    if (bOk && !bBranch) {
        for (const QString& strSib : plan.lstSiblings) {   // 20261110 ZJH P3：按流程存放顺序逐个接
            if (m_pCanvas->connectWithBind(strSib, strName)) lstJoined << strSib;   // 20261110 ZJH P3：接上记下（连线审计由方案同步时按连线差异照常记）
        }
        // 20261110 ZJH P3：引用参数缺省——只写真接上的节点；进草稿撤销栈（宏里），新节点参数随结构同步带进方案（同上面图像源的相机参数）
        abi::ParamSet psFill;   // 20261110 ZJH P3：要写的缺省
        const QStringList lstJoinedAll = QStringList(plan.strAnchor) + lstJoined;   // 20261110 ZJH P3：全部接进来的（锚点 + 兄弟）
        const QStringList lstUseWant = plan.psDefaults.value(QStringLiteral("useNodes")).toString().split(QLatin1Char(';'), Qt::SkipEmptyParts);   // 20261110 ZJH P3：计划里的参与节点
        QStringList lstUse;   // 20261110 ZJH P3：留下真接上的
        for (const QString& s : lstUseWant) if (lstJoinedAll.contains(s)) lstUse << s;   // 20261110 ZJH P3：没接上的不列
        if (!lstUse.isEmpty()) psFill.set(QStringLiteral("useNodes"), lstUse.join(QLatin1Char(';')));   // 20261110 ZJH P3：判定的参与节点
        const QString strNodeA = plan.psDefaults.value(QStringLiteral("nodeA")).toString();   // 20261110 ZJH P3：几何运算的 A
        const QString strNodeB = plan.psDefaults.value(QStringLiteral("nodeB")).toString();   // 20261110 ZJH P3：几何运算的 B
        if (!strNodeA.isEmpty() && !strNodeB.isEmpty() && lstJoinedAll.contains(strNodeA) && lstJoinedAll.contains(strNodeB)) {   // 20261110 ZJH P3：两边都真接上才填
            psFill.set(QStringLiteral("nodeA"), strNodeA);   // 20261110 ZJH P3：A = 锚点
            psFill.set(QStringLiteral("nodeB"), strNodeB);   // 20261110 ZJH P3：B = 下一个兄弟
            // 20261110 ZJH B1：元素类型缺省（点到点）跟着 A / B 一起写——kindB 的规格缺省是线，只写节点名会算成点到线；
            // 只在这里（本次确实自动填了 nodeA / nodeB）写，不套「槽为空」的判断：类型的规格缺省本来就非空
            psFill.set(QStringLiteral("kindA"), plan.psDefaults.value(QStringLiteral("kindA")));   // 20261110 ZJH B1：A 的类型（计划里给的 point）
            psFill.set(QStringLiteral("kindB"), plan.psDefaults.value(QStringLiteral("kindB")));   // 20261110 ZJH B1：B 的类型（计划里给的 point）
        }
        if (!psFill.keys().isEmpty()) m_model.pushCommand(new SetParamsCommand(m_model, strName, psFill));   // 20261110 ZJH P3：写缺省（宏里）
    }
    // 20261029 ZJH P3 终审修 F2（用户 10-29「新加工具只能在末尾，不能在中插入」）：接进链里——锚点原来的后继改接在新工具后面（A→B 变 A→新→B），
    // 后继的输入图按换位同一规则跟上（用户 10-29 裁定：新工具出图就改读它的）。锚点是条件时不接管（新开一支）。同一个宏：一次 Ctrl+Z 全撤
    int nTaken = 0;     // 20261029 ZJH 接管了几条后继
    int nRebound = 0;   // 20261029 ZJH 改了几个后继的输入图
    // 20261111 ZJH 插的是汇总类工具时，锚点已有的汇总类下游不改挂（保持挂在原卡尺下，与新工具并列）；非汇总类下游的接管不变
    if (bOk && !bBranch && !plan.strAnchor.isEmpty()) nTaken = m_pCanvas->takeOverSuccessors(plan.strAnchor, strName, &nRebound, isSummaryTool(m_registry, strType));   // 20261029 ZJH 接进链里（并列分支不接管）
    // 20261103 ZJH 评审 Minor：空着的正是第一台就不写（参数空 = 第一台；写成显式名的话，设备页换掉第一台时它读不到帧）
    const vision::StationDef* pDefIns = m_solution.station(m_strStation);   // 20261103 ZJH 当前工位
    const bool bFirstCam = pDefIns && !strFreeCam.isEmpty() && cleanCameraNames(pDefIns->lstCameras).value(0) == strFreeCam;   // 20261103 ZJH 空着的是第一台
    if (bOk && !strFreeCam.isEmpty() && !bFirstCam) {   // 20261103 ZJH 新图像源读空着的那台：写进草稿（新节点还没进方案，参数随结构同步带进去；同一个宏）
        abi::ParamSet psCam;                                       // 20261103 ZJH 只写一个键
        psCam.set(QStringLiteral("camera"), strFreeCam);           // 20261103 ZJH 读这一台
        m_model.pushCommand(new SetParamsCommand(m_model, strName, psCam));   // 20261103 ZJH 进草稿撤销栈（宏里）
    }
    pStack->endMacro();              // 20261031 ZJH 收口：宏里的几步合成撤销栈的一步
    // 20261031 ZJH 没插进去：整宏撤回
    if (!bOk) {
        pStack->undo();              // 20261011 ZJH 整宏撤回：不留半截
        dropRedoTail();              // 20261011 ZJH Q2b 评审 I6：失败的宏不许被重做
        m_pCanvas->rebuildScene();   // 20261031 ZJH 画布按撤回后的草稿重建
        scheduleSync();              // 20261031 ZJH 同步进方案
        failEdit(tr("「%1」没插进去").arg(strDisplay), pWhy);  // 20261031 ZJH 顶栏红字说没插进去
        return QString();            // 20261031 ZJH 失败返回空
    }
    m_pCanvas->rebuildScene();       // 20261011 ZJH 连线图元跟上
    refreshFlowList();               // 20261011 ZJH Q2b 评审 I1：工具流程与工作区按连好的样子画（connectWithBind 不发 modelChanged）
    m_pCanvas->selectNode(strName);  // 20261011 ZJH 连好再选中（属性面板、工作区跟上）
    const QString strImg = plan.bTakesImage ? m_model.imageInputOf(strName) : QString();   // 20261011 ZJH 自动连上的图
    QString strHint;   // 20261011 ZJH 顶栏一句（5.3 节第 4 条：每次自动绑定说一句）
    if (plan.strAnchor.isEmpty() && strType == QLatin1String("ImageSource") && m_model.flow().nodes.size() > 1) {   // 20261103 ZJH 自成一支的图像源
        strHint = strFreeCam.isEmpty() ? tr("已加「%1」：自成一支（新的一张图），后面的工具接在它下面").arg(strName)
                                       : tr("已加「%1」：自成一支，读 %2（工位里空着的那台）；后面的工具接在它下面").arg(strName, strFreeCam);   // 20261103 ZJH 说读哪台
    } else if (plan.strAnchor.isEmpty()) strHint = tr("已加「%1」（流程原来是空的）").arg(strName);   // 20261031 ZJH 原来是空流程：只说加了
    // 20261031 ZJH 没自动连图：说接在谁后面
    else if (strImg.isEmpty()) strHint = tr("已插入「%1」：接在「%2」后面，基准沿它走").arg(strName, plan.strAnchor);
    else strHint = tr("已插入「%1」：接在「%2」后面，基准沿它走；输入图 ← %3").arg(strName, plan.strAnchor, strImg);  // 20261031 ZJH 自动连了图：也说读哪张图
    // 20261029 ZJH P3 终审修 F2：接进了链里——说清插在谁前面、几个后继改读了它的图（改了参数要说出来，同上移 / 下移）
    if (nTaken == 1) {   // 20261029 ZJH 接管了一个后继：点名
        QString strNext;   // 20261029 ZJH 新工具此刻的后继（就是接管来的那一个）
        for (const vision::FlowEdge& e : m_model.flow().edges) {   // 20261029 ZJH 找新工具的出线
            if (e.strFrom == strName) { strNext = e.strTo; break; }   // 20261029 ZJH 新工具的第一条出线
        }
        if (!strNext.isEmpty()) strHint += tr("；原来的「%1」改接在它后面").arg(strNext);   // 20261029 ZJH 说插在谁前面
    } else if (nTaken > 1) {   // 20261029 ZJH 接管了好几个：说个数
        strHint += tr("；原来的 %1 个后继改接在它后面").arg(nTaken);                // 20261031 ZJH 说接管了几个后继
    }
    if (nRebound > 0) strHint += tr("，%1 个后继改读它的输出图").arg(nRebound);   // 20261029 ZJH 改了参数要说出来
    if (!lstJoined.isEmpty()) strHint += tr("；并列的 %1 个也一并接进来了（%2）").arg(lstJoined.size()).arg(lstJoined.join(tr("、")));   // 20261110 ZJH P3：说清多接了谁
    m_pToolBar->setHint(strHint, false);  // 20261031 ZJH 顶栏说插在哪
    // 20261103 ZJH 图像源、工位相机都有图像源在读了：给工位加一台新相机、它读新的（结构，另一步撤销：先撤相机、再撤图像源）。
    // 不能改相机表（生产态、没权限、读文件的工位、对位工位、多帧采集）时不加：它读第一台，页上「读哪台」能再改
    if (strType == QLatin1String("ImageSource") && strFreeCam.isEmpty() && stationCamerasNoEditWhy().isEmpty() && sourceReadsCamera(strName)) {
        const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261103 ZJH 当前工位
        const QString strCam = freshCameraName();                            // 20261103 ZJH 新相机名
        QString strCamWhy;   // 20261103 ZJH 接新相机没成的原因
        if (pDef && editStationCameras(cleanCameraNames(pDef->lstCameras) << strCam, strName, strCam, tr("「%1」接新相机 %2").arg(strName, strCam), &strCamWhy)) {
            m_pToolBar->setHint(tr("已加「%1」：自成一支，接新相机 %2（先记成模拟相机，在顶栏「设备」里接真相机；撤销一步先拿掉相机）").arg(strName, strCam), false);   // 20261103 ZJH 顶栏说清
        } else if (pDef) {   // 20261103 ZJH 评审 Important：没接成（产线闸、产线忙、绑定冲突…）——顶栏说清，用户不在图像源页
            m_pToolBar->setHint(tr("已加「%1」，但没能给它接新相机：%2——它先读第一台，到图像源页「读哪台」里改").arg(strName, strCamWhy), true);
        }
    }
    return strName;   // 20261011 ZJH 新节点名
}

// 20261103 ZJH 当前工位里还没有图像源在读的那台相机（按工位相机表的顺序；参数空的图像源算读第一台）。
// 只认本机、相机来源、不是对位、没配多帧采集的工位；没有空着的交回空串
QString FlowEditController::unusedSourceCamera() const {
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261103 ZJH 当前工位
    if (!pDef || vision::isAssemblyStation(*pDef) || !vision::assemblyOwnerOf(*pDef).isEmpty()) return QString();   // 20261103 ZJH 没开 / 对位
    if (pDef->strExecutor != QLatin1String("local") || !pDef->vecCaptureSteps.isEmpty()) return QString();          // 20261103 ZJH 从机 / 多帧采集
    if (vision::frameSourceOf(*pDef).kind != vision::FrameSourceKind::Camera) return QString();                     // 20261103 ZJH 读文件
    const QStringList lstCams = cleanCameraNames(pDef->lstCameras);   // 20261103 ZJH 工位相机表
    if (lstCams.isEmpty()) return QString();                          // 20261103 ZJH 没相机
    QSet<QString> setUsed;   // 20261103 ZJH 有图像源在读的
    for (const vision::FlowNode& n : m_model.effectiveFlow().nodes) {   // 20261103 ZJH 草稿拓扑 + 方案参数
        if (n.strType != QLatin1String("ImageSource")) continue;        // 20261103 ZJH 只看图像源
        const QString strSrc = n.params.value(QStringLiteral("source")).toString();   // 20261103 ZJH 来源（缺键 = 相机）
        if (strSrc == QLatin1String("file") || strSrc == QLatin1String("folder")) continue;   // 20261103 ZJH 读文件的不占相机
        const QString strCam = n.params.value(QStringLiteral("camera")).toString().trimmed();   // 20261103 ZJH 读哪台
        setUsed.insert(strCam.isEmpty() ? lstCams.first() : strCam);   // 20261103 ZJH 空 = 第一台
    }
    for (const QString& strCam : lstCams) {   // 20261103 ZJH 按相机表顺序找空着的
        if (!setUsed.contains(strCam)) return strCam;   // 20261103 ZJH 第一台空着的
    }
    return QString();   // 20261103 ZJH 都在读
}

// 20261103 ZJH 这个图像源读不读相机（来源不是 file / folder；节点不在 = 假）
bool FlowEditController::sourceReadsCamera(const QString& strNode) const {
    const vision::Flow flowEff = m_model.effectiveFlow();   // 20261103 ZJH 有效值（按值拿住：直接对返回值取 node() 的指针在语句末就悬空）
    const vision::FlowNode* pNode = flowEff.node(strNode);   // 20261103 ZJH 这个图像源
    if (!pNode || pNode->strType != QLatin1String("ImageSource")) return false;   // 20261103 ZJH 不在 / 不是图像源
    const QString strSrc = pNode->params.value(QStringLiteral("source")).toString();   // 20261103 ZJH 来源（缺键 = 相机）
    return strSrc != QLatin1String("file") && strSrc != QLatin1String("folder");       // 20261103 ZJH 同 frameSourceOf
}

// 20261031 ZJH 把工具的一个参数连到上游的某个字段：必要时先加边，过引用闸，一个宏一步撤销
bool FlowEditController::connectParam(const QString& strNode, const QString& strKey, const QString& strSrc, const QString& strField, QString* pWhy) {
    const vision::Flow flowEff = m_model.effectiveFlow();   // 20261011 ZJH 草稿拓扑 + 方案参数（与候选同一份）
    const vision::FlowNode* pNode = flowEff.node(strNode);  // 20261031 ZJH 要连的工具
    // 20261031 ZJH 工具或上游不在：失败
    if (!pNode || !flowEff.node(strSrc)) return failEdit(tr("「%1」或「%2」不在流程里").arg(strNode, strSrc), pWhy);
    // 20261031 ZJH 参数锁定：失败
    if (pNode->paramLocked(strKey)) return failEdit(tr("「%1」的参数「%2」锁定，不能改接").arg(strNode, strKey), pWhy);
    if (!PermGuard::instance().can(Capability::EditParams)) return failEdit(tr("当前身份不能改参数"), pWhy);  // 20261031 ZJH 没有改参数权限：失败
    ParamConnector conn;   // 20261011 ZJH 这个参数连接器
    bool bFound = false;   // 20261031 ZJH 找没找到这个连接器
    // 20261031 ZJH 在工具的连接器里按键找
    for (const ParamConnector& c : paramConnectors(flowEff, m_registry, strNode)) {
        if (c.strKey == strKey) { conn = c; bFound = true; }  // 20261031 ZJH 找到就记下
    }
    // 20261031 ZJH 没有这个连接器：失败
    if (!bFound) return failEdit(tr("「%1」没有能在这里连的参数「%2」").arg(strNode, strKey), pWhy);
    // 20261031 ZJH 多张输入图：不在这里连
    if (conn.bImage && imageInputIsMultiKey(m_registry, pNode->strType)) {
        return failEdit(tr("「%1」要多张输入图：在输入图页签上右键「按顺序选输入图…」").arg(strNode), pWhy);   // 20261011 ZJH 层序有语义，不在这里猜（20261021 ZJH Q17：右栏拿掉，入口在页签上）
    }
    bool bCand = false;    // 20261011 ZJH 必须是候选（类型对、连上不成环）
    // 20261031 ZJH 这个上游字段在不在候选里
    for (const FieldCand& c : paramSources(flowEff, m_registry, strNode, strKey)) {
        if (c.strNode == strSrc && c.strField == strField) bCand = true;  // 20261031 ZJH 在就记下
    }
    const QString strSrcText = strField.isEmpty() ? strSrc : strSrc + QLatin1Char('.') + strField;   // 20261011 ZJH 提示里的「源.字段」
    // 20261031 ZJH 不是候选：失败
    if (!bCand) return failEdit(tr("「%1」接不到「%2」的「%3」上（类型不符或会成环）").arg(strSrcText, strNode, conn.strLabel), pWhy);
    const bool bNeedEdge = !flowEff.ancestorsOf(strNode).contains(strSrc);   // 20261011 ZJH 不在上游：先加边
    // 20261031 ZJH 要先加边：结构锁与工具锁都要核
    if (bNeedEdge) {
        if (refuseIfStructLocked()) { if (pWhy) *pWhy = m_strStructLock; return false; }         // 20261031 ZJH 结构锁着：失败
        // 20261031 ZJH 工具锁着：失败
        if (const QString strLock = m_pCanvas->nodeLockReasonOf(strNode); !strLock.isEmpty()) return failEdit(strLock, pWhy);
    }
    const QString strNew = refValueAfterConnect(conn.format, conn.strValue, strSrc, strField);   // 20261011 ZJH 参数的新值
    // 20261011 ZJH Q2b 评审 I7：先把排着的草稿同步进方案——新值按草稿名算，草稿没进方案时写进去就是悬空引用
    if (!flushSync()) return failEdit(tr("画布上的改动没能写进方案（看顶栏上一条提示）：先处理它再连接"), pWhy);
    // 20261011 ZJH Q2b 评审 I5：引用闸（输入图另走画布那条）——按「方案流程 + 这条要加的边」核新值会不会引入新的引用错误
    if (!conn.bImage) {
        const vision::StationDef* pDefNow = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位在方案里的那一份
        vision::Flow flowCheck = pDefNow ? pDefNow->flow : flowEff;   // 20261011 ZJH 同步成了：方案名 = 草稿名
        if (bNeedEdge) flowCheck.edges << vision::FlowEdge{strSrc, strNode};   // 20261031 ZJH 要加边就把它加进核对用的流程
        if (refGateRefuses(flowCheck, strNode, strKey, strNew, pWhy, [this, strNode, strKey, strSrc, strField] {   // 20261021 ZJH Q17-P1：「仍然写入」
                // 20261031 ZJH 「仍然写入」：同一条路再走一遍
                connectParam(strNode, strKey, strSrc, strField, nullptr);
                refreshWorkspace();  // 20261031 ZJH 重试后工作区重摆
            }))
            return false;
    }
    QUndoStack* pStack = m_model.undoStack();  // 20261031 ZJH 草稿的撤销栈
    pStack->beginMacro(tr("连接 %1 → %2").arg(strSrcText, strNode));  // 20261031 ZJH 开一个宏：加边与写参合成一步
    bool bOk = true;  // 20261031 ZJH 宏里各步都成没有
    QString strErr;   // 20261011 ZJH 失败原因
    // 20261011 ZJH 边加在末尾（不改它已有的第一个前驱，基准不变）；Q2b 评审 I6：撤销时方案里它还读这个源就不拆（输入图走草稿那条，照旧拆）
    if (bNeedEdge) bOk = m_pCanvas->connectPlain(strSrc, strNode, conn.bImage ? std::function<bool()>() : stillReadsFn(strNode, strSrc));
    // 20261031 ZJH 连的是输入图
    if (bOk && conn.bImage) {
        // 20261011 ZJH 输入图：走草稿「待应用」那条（同连线绑图），随拓扑一起同步
        if (m_model.imageInputOf(strNode) != strNew) {
            // 20261031 ZJH 换输入图键作为一条可撤销命令，旧值取此刻生效的那个
            m_model.pushCommand(new SetImageInputCommand(m_model, strNode, strNew, QVariant(effectiveImageFrom(m_registry, *pNode))));
        }
    } else if (bOk) {         // 20261031 ZJH 其余参数：写方案
        if (!flushSync()) {   // 20261011 ZJH 新边同步进方案：参数写方案时方案里源必须已在它上游
            bOk = false;      // 20261031 ZJH 失败
            strErr = tr("连线没同步进方案，参数没写（看顶栏上一条提示）");  // 20261031 ZJH 原因：连线没同步进方案
        } else {              // 20261031 ZJH 同步成了
            LiveParamsCommand* pCmd = makeLiveParamCommand(strNode, strKey, strNew);  // 20261031 ZJH 造一条单键写参命令
            m_model.pushCommand(pCmd);   // 20261011 ZJH push 立刻 redo：写方案
            // 20261031 ZJH 被拒或有写不进的行：失败
            if (!pCmd->refusedReason().isEmpty() || !pCmd->failedLines().isEmpty()) {
                bOk = false;             // 20261031 ZJH 失败
                // 20261031 ZJH 有拒绝原因说原因，否则列出写不进的那几行
                strErr = pCmd->refusedReason().isEmpty() ? pCmd->failedLines().join(tr("；")) : pCmd->refusedReason();
            }
        }
    }
    pStack->endMacro();    // 20261031 ZJH 收口：宏里的几步合成撤销栈的一步
    // 20261031 ZJH 没连上：整宏撤回
    if (!bOk) {
        pStack->undo();    // 20261011 ZJH 整宏撤回：边与参数都回去
        dropRedoTail();    // 20261011 ZJH Q2b 评审 I6：失败的宏不许被重做出半截
        m_pCanvas->rebuildScene();  // 20261031 ZJH 画布按撤回后的草稿重建
        scheduleSync();    // 20261011 ZJH Q2b 评审 I6：宏中途可能已同步过——撤回之后再同步一次，方案与草稿对齐
        // 20261031 ZJH 有原因说原因，否则说没连上
        return failEdit(strErr.isEmpty() ? tr("没连上：%1 → %2").arg(strSrcText, strNode) : strErr, pWhy);
    }
    if (conn.bImage) scheduleSync();   // 20261011 ZJH Q2b 评审 I2：输入图只改草稿（源已在上游时没有拓扑改动）——排一次同步让它进方案
    refreshFlowList();                 // 20261011 ZJH 工具流程与工作区跟上（只改参数时不经画布的 modelChanged）
    m_pCanvas->refreshNodeBadges();   // 20261011 ZJH 「尚未设定」角标跟上
    // 20261031 ZJH 顶栏说连上了什么
    m_pToolBar->setHint(tr("已连上：%1 → 「%2」的「%3」").arg(strSrcText, strNode, conn.strLabel), false);
    return true;                      // 20261031 ZJH 连上了
}

// 20261031 ZJH 断开工具一个参数对某个上游的引用：这条边只为它连的就一起删，过引用闸，一个宏一步撤销
bool FlowEditController::disconnectParam(const QString& strNode, const QString& strKey, const QString& strSrc, QString* pWhy) {
    const vision::Flow flowEff = m_model.effectiveFlow();   // 20261011 ZJH 断开前
    const vision::FlowNode* pNode = flowEff.node(strNode);  // 20261031 ZJH 要断开的工具
    if (!pNode) return failEdit(tr("「%1」不在流程里").arg(strNode), pWhy);  // 20261031 ZJH 工具不在：失败
    // 20261031 ZJH 参数锁定：失败
    if (pNode->paramLocked(strKey)) return failEdit(tr("「%1」的参数「%2」锁定，不能断开").arg(strNode, strKey), pWhy);
    if (!PermGuard::instance().can(Capability::EditParams)) return failEdit(tr("当前身份不能改参数"), pWhy);  // 20261031 ZJH 没有改参数权限：失败
    ParamConnector conn;   // 20261011 ZJH 这个参数连接器
    bool bFound = false;   // 20261031 ZJH 找没找到这个连接器
    // 20261031 ZJH 在工具的连接器里按键找
    for (const ParamConnector& c : paramConnectors(flowEff, m_registry, strNode)) {
        if (c.strKey == strKey) { conn = c; bFound = true; }  // 20261031 ZJH 找到就记下
    }
    // 20261031 ZJH 没有这个连接器：失败
    if (!bFound) return failEdit(tr("「%1」没有能在这里断开的参数「%2」").arg(strNode, strKey), pWhy);
    // 20261031 ZJH 输入图不能断开：失败
    if (conn.bImage) return failEdit(tr("输入图不能断开（算子没图跑不了）：用「连接自…」改接别的图"), pWhy);
    const QString strNew = refValueAfterDisconnect(conn.format, conn.strValue, strSrc);   // 20261011 ZJH 断开后的值
    // 20261031 ZJH 参数本来就没连着这个上游：失败
    if (strNew == conn.strValue) return failEdit(tr("「%1」的「%2」没有连着「%3」").arg(strNode, conn.strLabel, strSrc), pWhy);
    vision::Flow flowAfter = flowEff;   // 20261011 ZJH 断开后（判边的去留）
    flowAfter.node(strNode)->params.set(strKey, strNew);                    // 20261031 ZJH 断开后的参数值
    // 20261031 ZJH 这条边会不会随断开一起删（锁着的结构不动边）
    const bool bDrop = edgeDropsAfterDisconnect(flowEff, flowAfter, &m_registry, strSrc, strNode) && m_strStructLock.isEmpty()
                       && m_pCanvas->nodeLockReasonOf(strNode).isEmpty();   // 20261011 ZJH 锁着的结构不动边
    if (!flushSync()) return failEdit(tr("画布上的改动没能写进方案（看顶栏上一条提示）：先处理它再断开"), pWhy);   // 20261011 ZJH Q2b 评审 I7
    {
        const vision::StationDef* pDefNow = m_solution.station(m_strStation);   // 20261011 ZJH Q2b 评审 I5：断开会不会让引用出错（必填空着、规则只剩一侧……）
        if (pDefNow && refGateRefuses(pDefNow->flow, strNode, strKey, strNew, pWhy, [this, strNode, strKey, strSrc] {   // 20261021 ZJH Q17-P1：「仍然写入」
                // 20261031 ZJH 「仍然写入」：同一条路再走一遍
                disconnectParam(strNode, strKey, strSrc, nullptr);
                refreshWorkspace();  // 20261031 ZJH 重试后工作区重摆
            }))
            return false;
    }
    QUndoStack* pStack = m_model.undoStack();  // 20261031 ZJH 草稿的撤销栈
    pStack->beginMacro(tr("断开 %1 → %2").arg(strSrc, strNode));  // 20261031 ZJH 开一个宏：写参与删边合成一步
    LiveParamsCommand* pCmd = makeLiveParamCommand(strNode, strKey, strNew);  // 20261031 ZJH 造一条单键写参命令
    m_model.pushCommand(pCmd);   // 20261011 ZJH 写方案
    bool bOk = pCmd->refusedReason().isEmpty() && pCmd->failedLines().isEmpty();  // 20261031 ZJH 写没写成
    // 20261031 ZJH 失败原因：拒绝原因，或写不进的那几行
    QString strErr = pCmd->refusedReason().isEmpty() ? pCmd->failedLines().join(tr("；")) : pCmd->refusedReason();
    if (bOk && bDrop) bOk = m_pCanvas->disconnectEdge(strSrc, strNode);   // 20261011 ZJH 这条边只为这次断开的引用连的：一起删
    pStack->endMacro();    // 20261031 ZJH 收口：宏里的几步合成撤销栈的一步
    // 20261031 ZJH 没断开：整宏撤回
    if (!bOk) {
        pStack->undo();    // 20261011 ZJH 整宏撤回
        dropRedoTail();    // 20261011 ZJH Q2b 评审 I6
        m_pCanvas->rebuildScene();  // 20261031 ZJH 画布按撤回后的草稿重建
        scheduleSync();    // 20261011 ZJH Q2b 评审 I6
        // 20261031 ZJH 有原因说原因，否则说没断开
        return failEdit(strErr.isEmpty() ? tr("没断开：%1 → %2").arg(strSrc, strNode) : strErr, pWhy);
    }
    refreshFlowList();     // 20261011 ZJH 工具流程与工作区跟上
    m_pCanvas->refreshNodeBadges();  // 20261031 ZJH 「尚未设定」角标跟上
    // 20261031 ZJH 顶栏说断开了什么，连线删没删
    m_pToolBar->setHint(bDrop ? tr("已断开「%1」→「%2」的「%3」，连线一起去掉了").arg(strSrc, strNode, conn.strLabel)
                              : tr("已断开「%1」→「%2」的「%3」（连线还在：别的参数或基准还用它）").arg(strSrc, strNode, conn.strLabel),
                        false);
    return true;  // 20261031 ZJH 断开了
}

// 20261031 ZJH 加一条只定执行顺序的触发连接：上游跑完才跑下游
bool FlowEditController::addTrigger(const QString& strSrc, const QString& strNode, QString* pWhy) {
    if (refuseIfStructLocked()) { if (pWhy) *pWhy = m_strStructLock; return false; }  // 20261031 ZJH 结构锁着：失败
    // 20261031 ZJH 上游不在可触发的候选里
    if (!triggerSources(m_model.flow(), strNode).contains(strSrc)) {
        // 20261031 ZJH 说不能触发的几种原因
        return failEdit(tr("「%1」不能触发「%2」（已连着、是它的下游、会成环，或它是条件——从条件连出去是门不是触发）").arg(strSrc, strNode), pWhy);
    }
    // 20261011 ZJH Q2b 评审（未予评判 3）：没有前驱、又跟随基准的工具，加的第一条边就是它的基准来源——悄悄改了量测坐标系，拒
    if (const vision::FlowNode* pTo = m_model.flow().node(strNode); pTo && m_model.flow().predecessors(strNode).isEmpty()
        && vision::followsBase(pTo->strType, m_model.effectiveParams(strNode), &m_registry)) {
        // 20261031 ZJH 说要的话该怎么插
        return failEdit(tr("「%1」跟随基准而没有前驱：加触发会让它跟随「%2」的基准——要这样就在工具库里把它插到「%2」下面").arg(strNode, strSrc), pWhy);
    }
    const bool bConn = m_pCanvas->connectPlain(strSrc, strNode);   // 20261011 ZJH 锁 / 成环：画布已说原因（20261103 ZJH 位置修正自动接来源那一段随它删掉）
    if (!bConn) return failEdit(tr("没连上：%1 → %2").arg(strSrc, strNode), pWhy);   // 20261011 ZJH 锁 / 成环：画布已说原因
    m_pToolBar->setHint(tr("已加触发连接：「%1」跑完才跑「%2」").arg(strSrc, strNode), false);   // 20261031 ZJH 顶栏说加了触发连接
    return true;  // 20261031 ZJH 加成了
}

// 20261031 ZJH 去掉一条触发连接：带数据的与条件门不在这里拆
bool FlowEditController::removeTrigger(const QString& strSrc, const QString& strNode, QString* pWhy) {
    if (refuseIfStructLocked()) { if (pWhy) *pWhy = m_strStructLock; return false; }                  // 20261031 ZJH 结构锁着：失败
    // 20261031 ZJH 两者之间没有连线：失败
    if (m_model.edgeIndex(strSrc, strNode) < 0) return failEdit(tr("「%1」与「%2」之间没有连线").arg(strSrc, strNode), pWhy);
    const ToolEdgeKind eKind = toolEdgeKind(m_model.effectiveFlow(), &m_registry, strSrc, strNode);   // 20261011 ZJH 这条边是哪种
    // 20261031 ZJH 带数据的连线
    if (eKind == ToolEdgeKind::Data) {
        // 20261031 ZJH 说在参数页签上断开
        return failEdit(tr("「%1」→「%2」带着数据（它读「%1」的结果或沿它跟随基准）：在参数页签上断开").arg(strSrc, strNode), pWhy);
    }
    if (eKind == ToolEdgeKind::Gate || eKind == ToolEdgeKind::GateElse) {   // 20261011 ZJH Q2b 评审 I4：拆门 = 「%2」每件都跑；在条件工具上改（Q2d：默认支同）
        // 20261031 ZJH 说拆了它每件都跑
        return failEdit(tr("「%1」→「%2」是条件门（条件放行才跑「%2」）：拆了它每件都跑——要改在条件工具上改").arg(strSrc, strNode), pWhy);
    }
    // 20261031 ZJH 经画布断开，失败就说没断开
    if (!m_pCanvas->disconnectEdge(strSrc, strNode)) return failEdit(tr("没断开：%1 → %2").arg(strSrc, strNode), pWhy);
    m_pToolBar->setHint(tr("已去掉触发连接 %1 → %2").arg(strSrc, strNode), false);  // 20261031 ZJH 顶栏说去掉了
    return true;  // 20261031 ZJH 去掉了
}

// 20261031 ZJH 给条件加一支：条件支（成立时跑）或默认支（不成立或出错时跑）
bool FlowEditController::addBranch(const QString& strGate, const QString& strTarget, bool bElse, QString* pWhy) {
    if (refuseIfStructLocked()) { if (pWhy) *pWhy = m_strStructLock; return false; }  // 20261031 ZJH 结构锁着：失败
    const vision::Flow& flow = m_model.flow();                 // 20261011 ZJH 草稿
    const vision::FlowNode* pGate = flow.node(strGate);        // 20261011 ZJH 条件节点
    if (!pGate || pGate->strType != QLatin1String("Condition")) {   // i18n: skip（类型名）
        // 20261031 ZJH 说只有条件才有两支
        return failEdit(tr("「%1」不是条件：只有条件有「条件 / 默认」两支").arg(strGate), pWhy);
    }
    // 20261031 ZJH 目标不在这一支的候选里
    if (!gateTargets(flow, strGate, bElse).contains(strTarget)) {
        // 20261031 ZJH 按条件支或默认支说不能连的原因
        return failEdit(bElse ? tr("「%1」的默认支不能连「%2」（已经是默认支、是它的上游会成环，或不在这个流程里）").arg(strGate, strTarget)
                              : tr("「%1」的条件支不能连「%2」（已经是条件支、是它的上游会成环，或不在这个流程里）").arg(strGate, strTarget),
                        pWhy);
    }
    // 20261011 ZJH 没有前驱、又跟随基准的工具：加的第一条边就是它的基准来源——悄悄改了量测坐标系，拒（同 addTrigger）
    if (const vision::FlowNode* pTo = flow.node(strTarget); pTo && flow.predecessors(strTarget).isEmpty()
        && vision::followsBase(pTo->strType, m_model.effectiveParams(strTarget), &m_registry)) {
        // 20261031 ZJH 说要的话该怎么插
        return failEdit(tr("「%1」跟随基准而没有前驱：接到条件下面会让它跟随「%2」的基准——要这样就在工具库里把它插到「%2」下面").arg(strTarget, strGate), pWhy);
    }
    const QString strBranch = bElse ? QString::fromLatin1(vision::kBranchElse) : QString();   // 20261011 ZJH 边上的标记
    if (!m_pCanvas->connectBranch(strGate, strTarget, strBranch)) return failEdit(tr("没连上：%1 → %2").arg(strGate, strTarget), pWhy);   // 20261011 ZJH 画布已说原因
    // 20261031 ZJH 顶栏说连了哪一支、什么时候跑
    m_pToolBar->setHint(bElse ? tr("已连默认支：「%1」不成立或出错时跑「%2」").arg(strGate, strTarget)
                              : tr("已连条件支：「%1」成立时跑「%2」").arg(strGate, strTarget),
                        false);
    return true;  // 20261031 ZJH 连上了
}

// 20261031 ZJH 去掉条件的一支
bool FlowEditController::removeBranch(const QString& strGate, const QString& strTarget, QString* pWhy) {
    if (refuseIfStructLocked()) { if (pWhy) *pWhy = m_strStructLock; return false; }  // 20261031 ZJH 结构锁着：失败
    const vision::FlowNode* pGate = m_model.flow().node(strGate);   // 20261011 ZJH 条件节点
    if (!pGate || pGate->strType != QLatin1String("Condition")) {    // i18n: skip（类型名）
        // 20261031 ZJH 说这条线不是条件的一支
        return failEdit(tr("「%1」不是条件：这条线不是条件的一支").arg(strGate), pWhy);
    }
    // 20261031 ZJH 两者之间没有连线：失败
    if (m_model.edgeIndex(strGate, strTarget) < 0) return failEdit(tr("「%1」与「%2」之间没有连线").arg(strGate, strTarget), pWhy);
    if (!m_pCanvas->disconnectEdge(strGate, strTarget)) return failEdit(tr("没断开：%1 → %2").arg(strGate, strTarget), pWhy);   // 20261011 ZJH 经命令断（撤销回来原样是哪一支）
    m_pToolBar->setHint(tr("已断开：「%2」不再归「%1」管").arg(strGate, strTarget), false);  // 20261031 ZJH 顶栏说断开了哪一支
    return true;  // 20261031 ZJH 断开成了
}

// ============================================================================
// 20261011 ZJH Q2d-T10：群组（MERLIC「组合 / 取消组合」）。群组只是显示与编辑的单位，放在流程的 extra 里：
// 组合 / 取消 / 改名只换群组（SetGroupsCommand，一步可撤销），不算结构变——同步走版面那条路，不停线重建；
// 删群组 = 删全部成员（一个宏，一步撤回：删节点命令拍了群组快照，撤销时成员与群组一起回来）
// ============================================================================

vision::Flow FlowEditController::draftGroupsFlow() const {
    vision::Flow flow = m_model.flow();   // 20261011 ZJH 草稿
    vision::sanitizeGroups(flow);         // 20261011 ZJH 坏群组（手改的文件）修掉：与工具流程的显示同一口径
    return flow;  // 20261031 ZJH 返回修过群组的草稿
}

// 20261031 ZJH 群组的成员：是群组返回成员表，不是返回空
QStringList FlowEditController::groupMembers(const QString& strGroup) const {
    if (strGroup.isEmpty()) return {};                    // 20261031 ZJH 没给名字：不是群组
    // 20261031 ZJH 在修过的草稿群组里按名字找
    for (const vision::FlowGroup& g : vision::flowGroups(draftGroupsFlow())) {
        if (g.strName == strGroup) return g.lstMembers;   // 20261011 ZJH 是群组：给成员
    }
    return {};   // 20261011 ZJH 不是群组
}

// 20261031 ZJH 这几个工具能不能组合：结构锁、群组套群组、锁着的工具都拦，再交给通用判据
bool FlowEditController::groupCheck(const QStringList& lstNodes, QString* pWhy) const {
    if (!m_strStructLock.isEmpty()) {   // 20261011 ZJH 装配主干锁着：不动结构的编辑也不做（同其余结构动作）
        if (pWhy) *pWhy = m_strStructLock;  // 20261031 ZJH 原因：结构锁
        return false;                       // 20261031 ZJH 不能组
    }
    const vision::Flow flow = draftGroupsFlow();  // 20261031 ZJH 修过群组的草稿
    const QVector<vision::FlowGroup> vecGroups = vision::flowGroups(flow);  // 20261031 ZJH 草稿里已有的群组
    // 20261031 ZJH 逐个看要组的工具
    for (const QString& n : lstNodes) {
        // 20261031 ZJH 是不是已有群组的名字
        for (const vision::FlowGroup& g : vecGroups) {
            if (g.strName != n) continue;  // 20261031 ZJH 名字不同：看下一个
            if (pWhy) *pWhy = tr("「%1」是群组：群组不能套群组，要改先取消组合").arg(n);  // 20261031 ZJH 说群组不能套群组
            return false;                  // 20261031 ZJH 不能组
        }
        if (const QString strLock = m_pCanvas->nodeLockReasonOf(n); !strLock.isEmpty()) {   // 20261011 ZJH 锁着的工具不进群组
            if (pWhy) *pWhy = strLock;     // 20261031 ZJH 原因：工具锁定
            return false;                  // 20261031 ZJH 不能组
        }
    }
    return vision::canGroup(flow, lstNodes, pWhy);   // 20261011 ZJH 至少两个、都在、不在别的组、凸（按收起后的样子）
}

// 20261031 ZJH 把选中的工具组合成一个群组（一步可撤销），选中新群组并同步进方案
bool FlowEditController::groupNodes(const QStringList& lstNodes, QString* pWhy) {
    // 20261031 ZJH 装配主干锁着：顶栏已说原因
    if (refuseIfStructLocked()) {
        if (pWhy) *pWhy = m_strStructLock;  // 20261031 ZJH 原因：结构锁
        return false;                       // 20261031 ZJH 不能组
    }
    QString strWhy;   // 20261011 ZJH 不能组的原因
    if (!groupCheck(lstNodes, &strWhy)) return failEdit(strWhy, pWhy);  // 20261031 ZJH 不能组：顶栏说原因
    const vision::Flow flow = draftGroupsFlow();   // 20261011 ZJH 群组修过的草稿（坏群组顺手清掉）
    vision::FlowGroup g;  // 20261031 ZJH 新群组
    g.strName = vision::nextGroupName(flow);       // 20261011 ZJH 「组合」「组合2」…
    // 20261031 ZJH 按流程顺序收成员
    for (const vision::FlowNode& n : flow.nodes) {
        if (lstNodes.contains(n.strName)) g.lstMembers << n.strName;   // 20261011 ZJH 成员按流程顺序（不按点选顺序：存盘稳定）
    }
    QVector<vision::FlowGroup> vecAfter = vision::flowGroups(flow);    // 20261031 ZJH 已有的群组
    vecAfter.push_back(g);  // 20261031 ZJH 加上新群组
    // 20261031 ZJH 换群组表作为一步撤销
    m_model.pushCommand(new SetGroupsCommand(m_model, vecAfter, tr("组合「%1」").arg(g.strName)));
    refreshFlowList();   // 20261011 ZJH 工具流程当场收成一个框（视图凭它判组合成没成）
    m_pCanvas->selectNode(groupFocusMember(g.strName));   // 20261011 ZJH Q2d-T11：选中新群组（画布选它有图的成员；工具流程认回群组框、工作区按群组出）
    scheduleSync();      // 20261011 ZJH 进方案：只改群组走版面那条路（不停线重建）
    // 20261031 ZJH 顶栏说组了几个、叫什么、怎么改名与取消
    m_pToolBar->setHint(tr("已把 %1 个工具组合成「%2」：F2 改名，Ctrl+U 取消组合").arg(g.lstMembers.size()).arg(g.strName), false);
    return true;         // 20261031 ZJH 组成了
}

// 20261031 ZJH 取消组合：去掉这个群组（一步可撤销），成员留着
bool FlowEditController::ungroupGroup(const QString& strGroup, QString* pWhy) {
    // 20261031 ZJH 装配主干锁着：顶栏已说原因
    if (refuseIfStructLocked()) {
        if (pWhy) *pWhy = m_strStructLock;  // 20261031 ZJH 原因：结构锁
        return false;                       // 20261031 ZJH 不能取消
    }
    QVector<vision::FlowGroup> vec = vision::flowGroups(draftGroupsFlow());  // 20261031 ZJH 修过的草稿群组表
    qsizetype nIdx = -1;   // 20261011 ZJH 要拆的那个
    // 20261031 ZJH 按名字找要拆的那个
    for (qsizetype i = 0; i < vec.size(); ++i) {
        if (vec.at(i).strName == strGroup) nIdx = i;  // 20261031 ZJH 找到就记下下标
    }
    if (nIdx < 0) return failEdit(tr("没有叫「%1」的群组").arg(strGroup), pWhy);  // 20261031 ZJH 没这个群组：失败
    vec.removeAt(nIdx);  // 20261031 ZJH 去掉它
    m_model.pushCommand(new SetGroupsCommand(m_model, vec, tr("取消组合「%1」").arg(strGroup)));  // 20261031 ZJH 换群组表作为一步撤销
    refreshFlowList();   // 20261031 ZJH 工具流程当场展开
    scheduleSync();      // 20261031 ZJH 同步进方案
    m_pToolBar->setHint(tr("已取消组合「%1」").arg(strGroup), false);  // 20261031 ZJH 顶栏说取消了哪个
    return true;         // 20261031 ZJH 取消成了
}

// 20261031 ZJH 群组改名：不能空、不能撞工具名或别的群组（一步可撤销）
bool FlowEditController::renameGroup(const QString& strOld, const QString& strNew, QString* pWhy) {
    // 20261031 ZJH 装配主干锁着：顶栏已说原因
    if (refuseIfStructLocked()) {
        if (pWhy) *pWhy = m_strStructLock;      // 20261031 ZJH 原因：结构锁
        return false;  // 20261031 ZJH 不能改
    }
    const QString strName = strNew.trimmed();   // 20261011 ZJH 两头空白不算
    if (strName.isEmpty()) return failEdit(tr("群组名不能为空"), pWhy);  // 20261031 ZJH 空名：失败
    QVector<vision::FlowGroup> vec = vision::flowGroups(draftGroupsFlow());  // 20261031 ZJH 修过的草稿群组表
    qsizetype nIdx = -1;   // 20261011 ZJH 要改的那个
    // 20261031 ZJH 按旧名找要改的那个
    for (qsizetype i = 0; i < vec.size(); ++i) {
        if (vec.at(i).strName == strOld) nIdx = i;  // 20261031 ZJH 找到就记下下标
    }
    if (nIdx < 0) return failEdit(tr("没有叫「%1」的群组").arg(strOld), pWhy);  // 20261031 ZJH 没这个群组：失败
    if (strName == strOld) return true;   // 20261011 ZJH 没变
    // 20261011 ZJH 工具流程按名字认方框：群组名不能撞工具名，也不能撞别的群组
    if (m_model.flow().node(strName)) return failEdit(tr("「%1」已是一个工具的名字：群组名不能与工具同名").arg(strName), pWhy);
    // 20261031 ZJH 新名不能撞别的群组
    for (const vision::FlowGroup& g : vec) {
        if (g.strName == strName) return failEdit(tr("已有叫「%1」的群组").arg(strName), pWhy);  // 20261031 ZJH 撞了：失败
    }
    vec[nIdx].strName = strName;  // 20261031 ZJH 换成新名
    m_model.pushCommand(new SetGroupsCommand(m_model, vec, tr("群组改名「%1」→「%2」").arg(strOld, strName)));  // 20261031 ZJH 换群组表作为一步撤销
    refreshFlowList();            // 20261031 ZJH 工具流程按新名重画
    scheduleSync();               // 20261031 ZJH 同步进方案
    m_pToolBar->setHint(tr("群组已改名为「%1」").arg(strName), false);  // 20261031 ZJH 顶栏说改成了什么
    return true;                  // 20261031 ZJH 改成了
}

// 20261031 ZJH 删除群组：连同成员一起删，一个宏一步撤回，没删干净就整个撤回
bool FlowEditController::deleteGroup(const QString& strGroup, QString* pWhy) {
    // 20261031 ZJH 装配主干锁着：顶栏已说原因
    if (refuseIfStructLocked()) {
        if (pWhy) *pWhy = m_strStructLock;  // 20261031 ZJH 原因：结构锁
        return false;                       // 20261031 ZJH 不能删
    }
    if (m_pCanvas->selectionLocked()) return failEdit(tr("正在编辑 ROI：先完成或取消再删"), pWhy);  // 20261031 ZJH 图上正在编辑 ROI：失败
    const QStringList lstMembers = groupMembers(strGroup);   // 20261011 ZJH 要删的工具
    if (lstMembers.isEmpty()) return failEdit(tr("没有叫「%1」的群组").arg(strGroup), pWhy);   // 20261031 ZJH 不是群组：失败
    for (const QString& m : lstMembers) {   // 20261011 ZJH 先查完锁：不删半截
        if (const QString strLock = m_pCanvas->nodeLockReasonOf(m); !strLock.isEmpty()) return failEdit(strLock, pWhy);  // 20261031 ZJH 有成员锁着：失败
    }
    QUndoStack* pStack = m_model.undoStack();                       // 20261031 ZJH 草稿的撤销栈
    pStack->beginMacro(tr("删除群组「%1」").arg(strGroup));               // 20261031 ZJH 开一个宏：后面的删除合成一步
    for (const QString& m : lstMembers) m_pCanvas->deleteNode(m);   // 20261011 ZJH 同画布删节点（回绑、悬空引用提示照旧）
    pStack->endMacro();     // 20261031 ZJH 收口：宏里的几步合成撤销栈的一步
    bool bAllGone = true;   // 20261011 ZJH 成员都删掉了
    // 20261031 ZJH 核每个成员都没了
    for (const QString& m : lstMembers) {
        if (m_model.flow().node(m)) bAllGone = false;  // 20261031 ZJH 还在：没删干净
    }
    // 20261031 ZJH 没删干净
    if (!bAllGone) {
        pStack->undo();              // 20261011 ZJH 整宏撤回：不留半截
        dropRedoTail();              // 20261011 ZJH 失败的宏不许被重做
        m_pCanvas->rebuildScene();   // 20261031 ZJH 画布按撤回后的草稿重建
        refreshFlowList();           // 20261031 ZJH 流程清单重排
        scheduleSync();              // 20261031 ZJH 同步进方案
        return failEdit(tr("群组「%1」没删干净：已整个撤回").arg(strGroup), pWhy);  // 20261031 ZJH 顶栏红字说没删干净已撤回
    }
    // 20261031 ZJH 顶栏说删了哪个群组、几个工具，可一步撤回
    m_pToolBar->setHint(tr("已删除群组「%1」和里面的 %2 个工具：Ctrl+Z 一步撤回").arg(strGroup).arg(lstMembers.size()), false);
    return true;  // 20261031 ZJH 删成了
}

// 20261031 ZJH 删除选中的工具（群组展开成成员）：一个宏一步撤回，没删干净就整个撤回
bool FlowEditController::deleteNodes(const QStringList& lstNodes, QString* pWhy) {
    // 20261031 ZJH 装配主干锁着：顶栏已说原因
    if (refuseIfStructLocked()) {
        if (pWhy) *pWhy = m_strStructLock;  // 20261031 ZJH 原因：结构锁
        return false;                       // 20261031 ZJH 不能删
    }
    if (m_pCanvas->selectionLocked()) return failEdit(tr("正在编辑 ROI：先完成或取消再删"), pWhy);  // 20261031 ZJH 图上正在编辑 ROI：失败
    QStringList lstAll;   // 20261011 ZJH 要删的工具（群组展开成成员、去重）
    // 20261031 ZJH 逐个看选中的
    for (const QString& n : lstNodes) {
        const QStringList lstMembers = groupMembers(n);  // 20261031 ZJH 是群组就取成员
        // 20261031 ZJH 群组看成员，工具看自己
        for (const QString& m : lstMembers.isEmpty() ? QStringList{n} : lstMembers) {
            if (m_model.flow().node(m) && !lstAll.contains(m)) lstAll << m;  // 20261031 ZJH 在流程里且没收过才收
        }
    }
    if (lstAll.isEmpty()) return failEdit(tr("选中的工具都不在流程里"), pWhy);          // 20261031 ZJH 一个都不在：失败
    for (const QString& m : lstAll) {   // 20261011 ZJH 先查完锁：不删半截
        if (const QString strLock = m_pCanvas->nodeLockReasonOf(m); !strLock.isEmpty()) return failEdit(strLock, pWhy);  // 20261031 ZJH 有锁着的：失败
    }
    QUndoStack* pStack = m_model.undoStack();                   // 20261031 ZJH 草稿的撤销栈
    pStack->beginMacro(tr("删除 %1 个工具").arg(lstAll.size()));     // 20261031 ZJH 开一个宏：后面的删除合成一步
    for (const QString& m : lstAll) m_pCanvas->deleteNode(m);   // 20261011 ZJH 同画布删节点（回绑、悬空引用提示照旧）
    pStack->endMacro();     // 20261031 ZJH 收口：宏里的几步合成撤销栈的一步
    bool bAllGone = true;   // 20261011 ZJH 都删掉了
    // 20261031 ZJH 核每个都没了
    for (const QString& m : lstAll) {
        if (m_model.flow().node(m)) bAllGone = false;  // 20261031 ZJH 还在：没删干净
    }
    // 20261031 ZJH 没删干净
    if (!bAllGone) {
        pStack->undo();              // 20261011 ZJH 整宏撤回：不留半截
        dropRedoTail();              // 20261011 ZJH 失败的宏不许被重做
        m_pCanvas->rebuildScene();   // 20261031 ZJH 画布按撤回后的草稿重建
        refreshFlowList();           // 20261031 ZJH 流程清单重排
        scheduleSync();              // 20261031 ZJH 同步进方案
        return failEdit(tr("选中的 %1 个工具没删干净：已整个撤回").arg(lstAll.size()), pWhy);  // 20261031 ZJH 顶栏红字说没删干净已撤回
    }
    m_pToolBar->setHint(tr("已删除 %1 个工具：Ctrl+Z 一步撤回").arg(lstAll.size()), false);  // 20261031 ZJH 顶栏说删了几个，可一步撤回
    return true;  // 20261031 ZJH 删成了
}

// 20261031 ZJH 弹输入框给群组改名（工具流程上 F2）
void FlowEditController::promptRenameGroup(const QString& strGroup) {
    bool bOk = false;   // 20261011 ZJH 用户按了确定
    // 20261031 ZJH 弹输入框，缺省填旧名
    const QString strNew = QInputDialog::getText(m_pToolFlow, tr("重命名群组"), tr("群组名："), QLineEdit::Normal, strGroup, &bOk);
    if (!bOk) return;                        // 20261011 ZJH 取消
    renameGroup(strGroup, strNew, nullptr);  // 20261011 ZJH 不成：顶栏说原因
}

// 20261031 ZJH 选中群组时画布该选哪个成员：拓扑序里最靠下游、吃图或出图的那个，都没有图就第一个
QString FlowEditController::groupFocusMember(const QString& strGroup) const {
    const QStringList lstMembers = groupMembers(strGroup);   // 20261011 ZJH 成员
    if (lstMembers.isEmpty()) return QString();              // 20261011 ZJH 不是群组
    const vision::Flow flowEff = m_model.effectiveFlow();    // 20261031 ZJH 草稿拓扑加方案参数
    QString strErr;   // 20261011 ZJH 成环说明（不用）
    const QStringList lstTopo = vision::Flow::topoOrder(flowEff, &strErr);  // 20261031 ZJH 草稿的拓扑序
    for (auto it = lstTopo.crbegin(); it != lstTopo.crend(); ++it) {   // 20261011 ZJH 从下游往上找第一个有图的成员
        if (!lstMembers.contains(*it)) continue;                       // 20261031 ZJH 不是成员：看上一个
        const vision::FlowNode* pNode = flowEff.node(*it);             // 20261031 ZJH 这个成员节点
        if (!pNode) continue;  // 20261031 ZJH 不在：看上一个
        bool bImage = false;   // 20261011 ZJH 吃图或出图
        // 20261031 ZJH 有没有吃图的连接器
        for (const ParamConnector& c : paramConnectors(flowEff, m_registry, *it)) bImage = bImage || c.bImage;
        // 20261031 ZJH 有没有出图的输出字段
        for (const abi::FieldDesc& fd : m_registry.outputFields(pNode->strType)) bImage = bImage || vision::fieldKindOf(fd) == vision::FieldKind::Image;
        if (bImage) return *it;  // 20261031 ZJH 有图：就选它
    }
    return lstMembers.first();   // 20261011 ZJH 都没有图：第一个成员
}

// 20261031 ZJH 画布上有没有没进方案的改动：草稿脏了，或排着的改动与方案对不上
bool FlowEditController::draftChanged() const {
    if (m_model.dirty()) return true;  // 20261031 ZJH 草稿相对基线脏了
    const vision::StationDef* pDef = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位在方案里的那一份
    return pDef && m_model.pendingDiffersFromLive(pDef->flow);          // 20261031 ZJH 排着的改动与方案对不上也算
}

// 20261031 ZJH 从运行画面等处打开某个工位（可带节点）：收掉图上编辑、按需问草稿、重载工位、选中节点，再把自己摆出来
void FlowEditController::openStation(const QString& strStation, const QString& strNode) {
    // 20260907 ZJH 终审 I1：与 closeEvent 首句同款闸，理由也同。ROI 编辑期被从运行画面重新打开时，下面
    // loadStation 会解冻、清预览并 redraw，而 HalconView::clear() 不 detach drawing object——界面会停在
    // 「手柄看不见、下拉打不开、画布点不动」的半残状态。先按"取消"收掉，onRoiEditCancelled 会把界面
    // （画布锁、冻结、按钮、分割器份额）全部复原。放在函数最前面：下面每一条 return 分支都可能顺带 show()
    // 把窗口摆到用户面前，任何一条走出去时都不该留着一把没解开的选中锁
    // 20260930 ZJH 大图框选回到本类之后这一句不再只是兜底：改走 cancelImageEdits（控制器按取消收尾 + 视图兜底）
    cancelImageEdits();
    // 20261007 ZJH P1-收尾 B7：工位表按方案现算（开机之后导入 / 换型新增的工位，下拉里原来没有，下面 setCurrentStation 会定位不到）
    refreshStationList();                                                                           // 20261007 ZJH B7：下拉先按新方案重填
    // 20260907 ZJH 修复轮 1（M2）：只有本机执行的工位才在工具栏的工位表里，也才谈得上"应用到运行"与"试跑"。
    // 运行画面把一个从机工位（strExecutor=="slave:xxx"）传进来时不能硬载——载了下拉对不上、应用与试跑
    // 全都会失败，用户看到的是一连串没头没尾的报错。当场说清楚，窗口照常显示（他按了「编辑流程」）
    // 20260907 ZJH 终审 I1 追加空工位名短路：运行画面还没选中任何工位时传进来的是空串，它当然不 local，
    // 原判据会弹一句主语是空串的「工位「」不在本机执行」。空串不是"从机工位"，只是"没指定"，不该报错
    if (!strStation.isEmpty() && !isLocalStation(strStation)) {
        m_pToolBar->setHint(tr("工位 %1 不在本机执行，无法编辑").arg(strStation), true);  // 20261031 ZJH 顶栏红字说不在本机执行
        surfaceSelf();  // 20261031 ZJH 照样把自己摆出来
        return;         // 20261031 ZJH 不载
    }
    // 20260907 ZJH 终审 I1：空工位名只把窗口摆出来，保持它当前载着的工位不动——用户按「编辑流程」的意图是
    // "打开编辑器"，没有指定要编哪个工位，下面那些 loadStation/selectNode 都无从谈起
    if (strStation.isEmpty()) {
        surfaceSelf();  // 20261031 ZJH 只把自己摆出来
        return;         // 20261031 ZJH 不载
    }
    const bool bSameStation = (strStation == m_strStation);  // 20261031 ZJH 是不是同一个工位
    flushSync();   // 20261004 ZJH 改了就生效：画布排着的改动先写进方案；写不进去（校验不过 / 身份不够）草稿才算「脏」，才问下面那句
    // 20260907 ZJH 换工位且草稿还脏：不能不打招呼就重载——那等于把用户没应用的改动静默丢掉。走与工具栏
    // 切换完全相同的三选一；用户取消（或应用失败）就留在原工位，窗口照样显示出来——他本来就是要回编辑器。
    // 20260907 ZJH 修复轮 1（M1）：m_strStation 为空（还没载过任何工位，比如空方案下第一次打开）时不问——
    // 此刻 m_model 还是默认构造的空模型，它的 dirty() 恒为真（同 onStationChanged 里那一支的理由），
    // 不加这个条件会弹出一句主语是空串的「工位「」有未应用的拓扑改动」
    if (!bSameStation && !m_strStation.isEmpty() && draftChanged()) {
        const DraftChoice choice = askDraft();  // 20261031 ZJH 弹框问三选一
        // 20260907 ZJH 应用失败（校验不过 / 运行重建失败）与取消同样处理：失败原因已经由 applyTopology
        // 弹过框、写过提示区，这里不再叠一层提示
        if (choice == DraftChoice::Cancel || (choice == DraftChoice::Apply && !applyTopology())) {
            surfaceSelf();  // 20261031 ZJH 留在原工位，照样摆出来
            return;         // 20261031 ZJH 不换
        }
    }
    // 20260907 ZJH "同一个工位 + 草稿还脏"是唯一不重载的情形：用户点「编辑流程」是想回来接着改，不是想从头
    // 来过。其余情形（换工位、或本工位草稿干净）都重载一次，把方案里可能被别处改过的内容一并读进来
    if (!bSameStation || !draftChanged()) {
        // 20260907 ZJH 修复轮 1（I3）：原来这里经一层私有壳去 findChild<QComboBox*> 自己掰下拉，现在直调
        // 正式接口（它内部用 QSignalBlocker 挡住 stationChanged，不会把这次程序化定位当成用户切换）
        m_pToolBar->setCurrentStation(strStation);
        loadStation(strStation);  // 20261031 ZJH 载入这个工位
    }
    // 20260907 ZJH 带节点打开：先把属性面板与预览指过去（未应用的节点由 showNodeIfApplied 给提示），
    // 再让画布把对应卡片选中。修复轮 1（I3）之前只做了前半句，画布上没有任何卡片高亮，右栏说的是一个
    // 节点、画面上却看不出是哪个，两处对不上。
    // 20260907 ZJH 终审 m（注释订正）：这段原文说"『画布上找不到』恰好等价于『它还没应用到画布上』，
    // showNodeIfApplied 那一支本来也没显示任何东西，两者不会打架"——这句只对一半。两者判据不同：
    // showNodeIfApplied 查的是**方案**（m_solution 的 flow），selectNode 查的是**草稿**（画布上的卡片）。
    // 「节点还在方案里、但用户在草稿里已经把它删了、还没应用」这一种，方案查得到 ⇒ 面板正常显示它的参数，
    // 画布查不到 ⇒ 选中被清空。实际行为就是：右栏显示着一个画布上已经没有卡片的节点，直到用户应用为止。
    // 这不是缺陷（面板显示的确实是当前正在运行的那份参数，改它走的也是既有热更新链），但它与原注释所说的
    // "不会打架"不是一回事，如实记在这里，免得下一个读代码的人按旧措辞去推断
    if (!strNode.isEmpty()) {
        showNodeIfApplied(strNode);  // 20261031 ZJH 面板与预览指过去
        m_pCanvas->selectNode(strNode);  // 20261031 ZJH 画布选中这张卡片
    }
    surfaceSelf();                       // 20261031 ZJH 把自己摆到用户面前
}

// 20261031 ZJH 定位到某个工位的某个节点：换了工位走打开流程，同一工位只选中
void FlowEditController::focusNode(const QString& strStation, const QString& strNode) {
    if (strStation.isEmpty() || strNode.isEmpty()) return;   // 20261010 ZJH 没指定：什么都不做
    // 20261010 ZJH 换了工位：走 openStation 的草稿仲裁（脏了问三选一），它自己会选中节点
    if (strStation != m_strStation) {
        openStation(strStation, strNode);                    // 20261031 ZJH 走打开工位的草稿仲裁，它会选中节点
        return;  // 20261031 ZJH 已处理
    }
    // 20261010 ZJH 同一工位：只选中，不重载（openStation 在草稿干净时会重载、清掉撤销栈）。与 openStation 带节点那两句同法：
    // 属性面板指过去 + 画布（装配工位时藏着）与流程清单同步选中
    showNodeIfApplied(strNode);
    m_pCanvas->selectNode(strNode);  // 20261031 ZJH 画布选中它
}

// 20261031 ZJH 装配主干锁着时拦下结构编辑并顶栏说原因。拦下返回真
bool FlowEditController::refuseIfStructLocked() {
    if (m_strStructLock.isEmpty()) return false;   // 20261010 ZJH 没锁
    m_pToolBar->setHint(m_strStructLock, true);    // 20261010 ZJH 锁着：顶栏说原因（不弹框）
    return true;                                   // 20261010 ZJH 拦下
}

// 20261031 ZJH 这个工位是不是本机执行的
bool FlowEditController::isLocalStation(const QString& strStation) const {
    // 20260907 ZJH 与构造函数里喂给 setStations 的那份表同一个判据（strExecutor=="local"），不另存一份
    // 副本——方案在运行期理论上可以被换（S3/S4 的从机接管），现问一次永远不会过期
    for (const vision::StationDef& station : m_solution.stations) {
        if (station.strName == strStation) return station.strExecutor == QStringLiteral("local");  // 20261031 ZJH 找到：看执行者是不是本机
    }
    return false;   // 方案里根本没有这个工位：同样不可编辑
}

// 20261031 ZJH 退出本地结果态：清标志并作废在途试跑，开放项回产线值，扔掉试跑图，画布与底部合计收掉
void FlowEditController::leaveLocalResult() {
    // 20260909 ZJH 修复轮 1（I3）：退出本地结果态的唯一出口（理由见头文件声明处）。两件事必须一起做——
    // ① 清标志，让 onFlushed 重新放行；② clearBriefs，因为标志清掉之后到"下一条实时记录真的到达"之间有一段
    // 空窗期（软触发工位可能好几分钟），画布上挂着的还是本地那次的配色，它会在这段时间里冒充实时结论。
    // ③ ++Epoch（修复轮 1 I2）：正在路上的那次本地运行到此作废——用户既然按了"回实时"，就不该在两秒后被
    // 一次早就发出去的试跑结果重新拽回本地结果态。
    // 本函数**不碰冻结**：三个调用点对冻结的处理各不相同（用户按冻结键的那一路，按钮已经自己弹起来了；
    // unfreezeAfterRoi 那一路紧接着自己解冻；loadStation 那一路后面统一 setFrozen(false)+清预览），
    // 在这里再解一次会跟调用点的处理打架
    m_bLocalResult = false;
    ++m_nLocalEpoch;       // 20261031 ZJH 世代号加一：在途的试跑结果作废
    refreshExposePage();   // 20261015 ZJH Q13c-T4：退出本地结果态：开放结果的值回到产线最近一轮
    dropLastImages();   // 20260926 ZJH B5 后半：实况帧要回来了，画面上不能挂着一张旧输出图
    // 20261111 ZJH S4b：本地结果态退出：「看第几个」收起、各个的结论与图扔掉（实况记录来了不再有逐个的试跑结果可看）。
    // 20261111 ZJH S4 评审 S1：用户亲手选的那一个（m_nInstViewed / m_bInstPicked）不清——翻调机图 / 换图会走到这里，窗口换工作图也不清，越界才退回缺省
    m_lstInstOks.clear();     // 20261111 ZJH 各个的结论清空
    m_vecInstImages.clear();  // 20261111 ZJH 各个的图扔掉
    m_bInstHasImages = false; // 20261111 ZJH S4 评审 I5
    m_pPreview->setInstanceChoices({}, -1);   // 20261111 ZJH 下拉收起
    m_pCanvas->clearBriefs();  // 20261031 ZJH 画布卡片的结论色全部回灰
    m_pFlowList->setFooter(QString(), ResultTone::Dim);   // 20260925 ZJH A6：本地结果态退出，底部那句合计一并收掉
    if (m_pToolFlow) m_pToolFlow->setRunFooter(QString(), QColor());   // 20261021 ZJH Q17 评审 B-F9：工具流程区那份同步收掉
    if (m_pAutoRunTimer) m_pAutoRunTimer->stop();          // 20260925 ZJH A8：排着队的自动重跑也作废
    // 20261102 ZJH 钉图 P2：排着的、忙时记下要补跑的，一并作废（它们属于旧工位 / 旧调机图；换图后的整条跑另有 queuePinnedRun）
    m_eAutoRunKind = AutoRunKind::None;   // 20261102 ZJH 没有排着的自动重算
    m_bAutoRunAgain = false;              // 20261102 ZJH 不补跑
    m_pendingRun = PendingRun();          // 20261102 ZJH 忙时排下的那一次作废
    m_mapRunSig.clear();                  // 20261102 ZJH 大图上的结果作废：哪个节点都算「没结果」
    m_strSelectTried.clear();             // 20261102 ZJH 选中试过的记录一并清（新图上可以再试）
    m_bOverrideShown = false;             // 20261102 ZJH 图集那张的结果一并作废
}

// 20260926 ZJH B5 后半：扔掉上一轮的图，画面回底图、切换器收起。「想看哪张」不清——退出再进本地结果态时按它摆
void FlowEditController::dropLastImages() {
    m_mapLastImages.clear();       // 20261031 ZJH 扔掉上一轮的图
    m_strLastSourceFile.clear();   // 20261027 ZJH A3-a3b：这一轮的来源一并作废
    QTimer::singleShot(0, this, [this] { syncSamplePage(); });   // 20261027 ZJH A3-a3b：「当前图加为」跟着灰（排一拍：调用方可能正在重摆画面）
    m_lastInputBases.clear();   // 20261012 ZJH Q5 评审 A-5：那一轮的基准一并作废
    m_pLastImagesKeep.reset();  // 20261031 ZJH 放掉留着的结果帧
    applyImageView();           // 20261031 ZJH 画面回底图
}

// 20261031 ZJH 选中节点能看哪几张图：输入图与各输出图（只算这一轮结果表里有的）
NodeImageViews FlowEditController::currentImageViews() const {
    NodeImageViews views;  // 20261031 ZJH 缺省：什么都不能切
    if (m_strPreviewNode.isEmpty() || m_mapLastImages.isEmpty()) return views;  // 20261031 ZJH 没选节点或没有试跑图：返回空
    // 按试跑真正跑的那份流程算（草稿拓扑 + 方案现行参数，与 runLocal 同一份合并视图）：imageFrom 以方案现值为准
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    const vision::Flow flow = pDef ? m_model.flowForApply(pDef->flow) : m_model.flow();  // 20261031 ZJH 试跑跑的那一份流程
    const vision::FlowNode* pNode = flow.node(m_strPreviewNode);  // 20261031 ZJH 选中的节点
    if (!pNode) return views;  // 20261031 ZJH 节点不在：返回空
    QSet<QString> setKeys;     // 20261031 ZJH 结果表里有哪些图键
    for (auto it = m_mapLastImages.cbegin(); it != m_mapLastImages.cend(); ++it) setKeys.insert(it.key());  // 20261031 ZJH 收齐图键
    // 20261031 ZJH 按节点的输入与输出字段，挑出能看的那几张
    return nodeImageViews(*pNode, m_registry.outputFields(pNode->strType), setKeys, baseImageKey(flow, m_strPreviewNode));   // 20261110 ZJH 多图像源：按选中节点所属那一路的底图键
}

// 20261031 ZJH 按「想看哪张」摆预览条的切换器与画面：取样、图上编辑时各有固定摆法
void FlowEditController::applyImageView() {
    const NodeImageViews views = currentImageViews();   // 不在本地结果态时 m_mapLastImages 为空 → 整组收起
    QStringList lstOutputs;  // 20261031 ZJH 输出图的显示名
    for (const NodeImageOutput& out : views.vecOutputs) lstOutputs << out.strDisplay;  // 20261031 ZJH 收齐输出图的显示名
    m_pPreview->setImageViews(views.strInputKey, lstOutputs);  // 20261031 ZJH 切换器列出输入与各输出
    HalconView* pView = m_pPreview->view();                    // 20261031 ZJH 大图视图
    // ROI 编辑期画面归编辑：开关摆「底图」并置灰，画面不碰（20260930 ZJH 大图框选回到本类后这一支是正常路径，不再只是兜底；
    // 收尾时 onRoiSessionStateChanged 会再调一次本函数，按「想看哪张」摆回去）
    const bool bLocked = imageBusy();   // 20260930 ZJH 方案 G：拖着画新框时画面同样归框选；掩模 / 负区域会话同理（画在参考图上）
    // 20261012 ZJH Q5 评审 A-4 / B-2：取样期间画面就是找边的那张（工具真读的图；与底图同一几何时照旧显示底图），切换器灰着——
    // 光标坐标要与找边的图同一个坐标系；不跟「想看哪张」走（换选中会把它清回底图）
    if (m_touch.bActive && !bLocked) {
        m_pPreview->setImageViewsEnabled(false);  // 20261031 ZJH 切换器灰着
        m_pPreview->setImageView(PreviewStrip::ImageView::Base, 0);  // 20261031 ZJH 切换器停在底图
        if (m_touch.frame.bShowOverride) pView->setDisplayOverride(m_touch.frame.hoImage, false, tr("取样图"));  // 20261031 ZJH 取样图与底图几何不同：画面换成取样图
        else pView->clearDisplayOverride();       // 20261031 ZJH 同一几何：照旧显示底图
        return;  // 20261031 ZJH 取样摆法到此为止
    }
    m_pPreview->setImageViewsEnabled(!bLocked);   // 20261031 ZJH 图上编辑时切换器灰着
    // 20261031 ZJH 图上编辑：画面归编辑，切换器停在底图
    if (bLocked) {
        m_pPreview->setImageView(PreviewStrip::ImageView::Base, 0);  // 20261031 ZJH 切换器停在底图
        return;  // 20261031 ZJH 画面不碰
    }
    // 想看的那张这一轮没有：先落回底图，「想看哪张」记着不改
    PreviewStrip::ImageView view = static_cast<PreviewStrip::ImageView>(m_nViewWanted);
    int nOutput = 0;  // 20261031 ZJH 想看的输出是第几张
    // 20261031 ZJH 按记下的输出键找它在这一轮的位置
    for (int i = 0; i < views.vecOutputs.size(); ++i) {
        if (views.vecOutputs[i].strKey == m_strOutputWanted) { nOutput = i; break; }  // 20261031 ZJH 找到就记下下标并停
    }
    // 20261031 ZJH 想看输入却没有输入图：落回底图
    if (view == PreviewStrip::ImageView::Input && views.strInputKey.isEmpty()) view = PreviewStrip::ImageView::Base;
    // 20261031 ZJH 想看输出却没有输出图：落回底图
    if (view == PreviewStrip::ImageView::Output && views.vecOutputs.isEmpty()) view = PreviewStrip::ImageView::Base;
    m_pPreview->setImageView(view, nOutput);  // 20261031 ZJH 切换器摆到这一张
    // 换画面：输入带本节点叠加（算子的叠加坐标在它的输入图上）；输出一律不画叠加
    if (view == PreviewStrip::ImageView::Input)
        pView->setDisplayOverride(m_mapLastImages.value(views.strInputKey), true, tr("输入"));
    else if (view == PreviewStrip::ImageView::Output)  // 20261031 ZJH 看输出：不画叠加
        pView->setDisplayOverride(m_mapLastImages.value(views.vecOutputs[nOutput].strKey), false, tr("输出"));
    else {  // 20261031 ZJH 看底图
        applyRouteBase(pView);   // 20261111 ZJH 抽成函数（画框前也要它）：选中节点在第 2 路起时换成这一路的图，否则撤掉替身
    }
}

// 20261110 ZJH 多图像源：选中节点所属那一路的图若不是执行器回填的显示帧（第一个图像源那张），就拿这一轮结果表里它那张当替身——点第二个图像源看到它自己的图，
// 点挂在它下游的工具底图也是这一路（叠加坐标在这张图上，画叠加）。找不到那张（这一轮它没出图）才退回显示帧
// 20261111 ZJH 从 applyImageView 的「看底图」分支原样抽出（画 ROI / 搜索框之前也按它摆），逻辑不变
void FlowEditController::applyRouteBase(HalconView* pView) {
    const vision::StationDef* pDefBase = m_solution.station(m_strStation);   // 20261110 ZJH 当前工位在方案里的那一份
    const vision::Flow flowBase = pDefBase ? m_model.flowForApply(pDefBase->flow) : m_model.flow();   // 20261110 ZJH 试跑跑的那一份流程（同 currentImageViews）
    const QString strOwnKey = baseImageKey(flowBase, m_strPreviewNode);   // 20261110 ZJH 这个节点的底图键
    const HalconCpp::HImage hoOwn = m_mapLastImages.value(strOwnKey);     // 20261110 ZJH 这一轮里那张（没有 = 未初始化）
    const bool bOtherRoute = !strOwnKey.isEmpty() && strOwnKey != baseImageKey(flowBase);   // 20261110 ZJH 这个节点在第 2～4 路上（不是第一个图像源那一路）
    if (bOtherRoute && hoOwn.IsInitialized()) {
        pView->setDisplayOverride(hoOwn, true, tr("底图"));   // 20261110 ZJH 不是第一路：换成它自己的图
    } else if (bOtherRoute) {
        // 20261110 ZJH B3：这一轮没有那张图（刚进工位、丢过试跑图、还没试跑）：从这一路钉住的调机图当替身（此时没有叠加可画），不显示第一路
        const abi::FramePtr pPin = routePinFrame(flowBase, m_strPreviewNode);   // 20261110 ZJH 这一路钉住的帧（文件 / 文件夹来源才有）
        if (pPin && pPin->hoImage.IsInitialized()) {
            pView->setDisplayOverride(pPin->hoImage, false, tr("底图"));   // 20261110 ZJH 钉住的图当替身，不画叠加
            m_strEmptyRouteHinted.clear();                                 // 20261112 ZJH 这一路有图了：下回再没图要重新提示
        } else if (cameraRouteWithoutImage(m_strPreviewNode)) {
            // 20261112 ZJH 评审 B4：相机路没有钉住的图（重载后离线、这一路没有资产）：不退回显示帧（那是第一路相机的图，用户会在 CamA 的图上给 CamB 的卡尺画框），
            // 摆一张空底图、读数前缀与顶栏都说这一路还没有图。顶栏那句同一个节点只说一次（本函数每次刷新都会来，别把别的提示顶掉）
            HalconCpp::HImage hoBlank;                                     // 20261112 ZJH 空底图
            try {                                                          // 20261112 ZJH 造图走 HALCON，可能抛
                hoBlank.GenImageConst("byte", 640, 480);                   // 20261112 ZJH 全 0 的 640×480
            } catch (HalconCpp::HException&) {                             // 20261112 ZJH 造不出：放着未初始化 = 撤掉替身（退回显示帧，比崩好）
            }
            pView->setDisplayOverride(hoBlank, false, tr("这一路还没有图"));   // 20261112 ZJH 空底图当替身（未初始化时 setDisplayOverride 等于撤替身）
            const QString strHintKey = m_strStation + QLatin1Char('|') + m_strPreviewNode;   // 20261112 ZJH 提示过的是哪个工位的哪个节点
            if (m_strEmptyRouteHinted != strHintKey) {                     // 20261112 ZJH 这个节点还没提示过
                m_strEmptyRouteHinted = strHintKey;                        // 20261112 ZJH 记下
                m_pToolBar->setHint(tr("这一路还没有图（用最新一帧，或从文件打开）"), true);   // 20261112 ZJH 顶栏红字说
            }
        } else {
            pView->clearDisplayOverride();   // 20261110 ZJH 这一路是读盘来源 / 没有可钉的：退回显示帧
        }
    } else {  // 20261031 ZJH 第一路、单图像源：撤掉替身，显示帧就是底图
        pView->clearDisplayOverride();
        m_strEmptyRouteHinted.clear();   // 20261112 ZJH 不在没图的相机路上了：下回再进要重新提示
    }
}

// 20261112 ZJH 评审 B4：strDraftNode（草稿名）所属那一路是相机路（多相机工位第 2 路起）、且这一路没有钉住的图（见头文件）
bool FlowEditController::cameraRouteWithoutImage(const QString& strDraftNode) const {
    const vision::Flow flowRoute = m_model.effectiveFlow();                      // 20261112 ZJH 草稿拓扑 + 方案现行参数（同 routeSourceOf）
    const QString strSrc = baseSourceNode(flowRoute, strDraftNode);              // 20261112 ZJH 这个节点所属那一路的图像源名
    if (strSrc.isEmpty() || !isCameraRoute(flowRoute, strSrc)) return false;     // 20261112 ZJH 没有图像源 / 不是相机路（第一路、读盘路、单相机）：不归这里管
    const abi::FramePtr pPin = routePinFrame(flowRoute, strDraftNode);           // 20261112 ZJH 这一路钉住的帧
    return !(pPin && pPin->hoImage.IsInitialized());                             // 20261112 ZJH 没有 / 没像素 = 没图
}

// 20261111 ZJH 多图像源调机图第 4 件：画 ROI / 搜索框之前——选中节点在第 2 路起的文件 / 文件夹来源那一路时，大图先摆成这一路的图（没试跑也有：钉住的调机图当替身），
// 并让视图开始画框 / 挂手柄时不再「一律撤回底图」（底图是第一路那张，框的坐标会按它算、落错位置）。别的情形（第一路 / 单图像源 / 相机来源）放回老规矩，行为零变化
void FlowEditController::prepareRoiBase() {
    HalconView* pView = m_pPreview->view();   // 20261111 ZJH 大图视图
    pView->setRoiKeepsOverride(false);        // 20261111 ZJH 先放回老规矩
    // 20261111 ZJH 框的是哪个节点（方案名 → 草稿名；对不上就按选中的）所属的那一路
    const QString strDraft = m_roiLive.strNode.isEmpty() ? QString() : m_model.curNameOf(m_roiLive.strNode);
    if (routeSourceOf(strDraft.isEmpty() ? m_strPreviewNode : strDraft).isEmpty()) return;   // 20261111 ZJH 第一路 / 单图像源：老规矩
    applyRouteBase(pView);                                                                    // 20261111 ZJH 摆成这一路的图
    pView->setRoiKeepsOverride(pView->hasDisplayOverride());                                  // 20261111 ZJH 替身摆上了才要求「别撤」
}

// 20261031 ZJH 结果页重摆：选中节点的输出字段与这一轮的试跑值，后面列这一轮的通信记录
void FlowEditController::refreshResultView() {
    if (!m_pResult) return;  // 20261031 ZJH 没建结果页：不摆
    const vision::FlowNode* pNode = m_strPreviewNode.isEmpty() ? nullptr : m_model.flow().node(m_strPreviewNode);  // 20261031 ZJH 选中的节点
    // 20261031 ZJH 没选或不在草稿里：清空
    if (!pNode) {
        m_pResult->showRows(QString(), {}, false);                      // 20261031 ZJH 结果页清空
        if (m_pWsResult) m_pWsResult->showRows(QString(), {}, false);   // 20261021 ZJH Q17-P2：工作区那份同步
        return;  // 20261031 ZJH 不往下摆
    }
    // 20260928 ZJH ⑤b R8：按区外读者看（与体检 / 拾取器同一个 readerFieldsOf）——区内节点这一轮写回的是逐个的列表，
    // 显示名带「（逐个）」、另多一行「通过（逐个）」；不在区里的与原来一样（原声明，经 registry 的缓存取，不再造临时实例）
    const QVector<abi::FieldDesc> vecFields = outsideViewFields(m_model.flow(), m_registry, m_strPreviewNode);
    // 20261031 ZJH 按字段与这一轮的试跑值出结果行
    QVector<NodeResultRow> vecRows = nodeResultRows(m_strPreviewNode, vecFields, m_mapLastScalars);
    // 20260927 ZJH ③ P3：这个节点这一轮经通信出口的调用，逐条列在输出后面——拦下的报文 / 字表在这里看得见（「本来要发什么」），
    // 画布卡片上拦下的节点是绿色 OK，结果页是唯一逐条看内容的地方
    for (const TrialOutput& out : m_vecLastOutputs) {
        if (out.strNode != m_strPreviewNode) continue;  // 20261031 ZJH 不是这个节点的：跳过
        NodeResultRow row;  // 20261031 ZJH 一条通信记录一行
        row.strField = tr("通信");                        // 20261031 ZJH 字段列写「通信」
        // 20261031 ZJH 显示列按调用种类：发报文、写 PLC、触发工位、读 PLC
        row.strDisplay = out.kind == TrialOutput::Kind::SendBytes        ? tr("发报文")
                       : out.kind == TrialOutput::Kind::WriteWords     ? tr("写 PLC")
                       : out.kind == TrialOutput::Kind::TriggerStation ? tr("触发工位")   // 20261011 ZJH Q2d
                                                                       : tr("读 PLC");
        row.strType = !out.bOk ? tr("失败") : (out.bLive ? tr("真发") : tr("拦下"));        // 20261031 ZJH 类型列：失败、真发或拦下
        row.strValue = describeTrialOutput(out);  // 20261031 ZJH 值列：这次调用的内容
        row.bHasValue = true;                     // 20261031 ZJH 有值
        vecRows.push_back(row);                   // 20261031 ZJH 加在输出行后面
    }
    // 20261031 ZJH 结果页按这些行摆，有试跑值或通信记录才算跑过
    m_pResult->showRows(m_strPreviewNode, vecRows, !m_mapLastScalars.isEmpty() || !m_vecLastOutputs.isEmpty());
    if (m_pWsResult) m_pWsResult->showRows(m_strPreviewNode, vecRows, !m_mapLastScalars.isEmpty() || !m_vecLastOutputs.isEmpty());   // 20261021 ZJH Q17-P2：工作区那份同步
}

// 20261031 ZJH 本地结果态下改了参数：排一次自动重跑（停手后跑到这个节点）
void FlowEditController::scheduleAutoRun(const QString& strNode) {
    // 20260925 ZJH **只在本地结果态**：用户刚试跑过、正对着那次结果调参，此时"改了就看效果"才是他要的。
    // 看的是产线实时记录时不跑——产线下一件本来就会按新参数出结果，再在本地跑一遍只是白占一个核
    // 20261102 ZJH 钉图 P2（用户 11-02「还是不对每次都要运行」）：上面那道「先试跑过」的门槛去掉——调机画面露着、有调机图，
    // 改参数 / 拖框松手 / 训练写回 / 粘贴 / 取样调优一律排一次去抖重算（像 VisionPro 工具编辑器的闪电模式）；老的本地结果态照旧算数
    if (strNode.isEmpty()) return;                 // 20261102 ZJH 没有节点：无从跑起
    if (!AppSettings::autoRunOnChange()) return;   // 系统设置里「改参自动运行」开关（原与节点设置窗口共用，S5 窗口已撤）
    if (!autoRunReady()) return;                   // 20261102 ZJH 没有调机图 / 不在调机画面 / 装配主干：不跑（照旧手点）
    queueAutoRun(AutoRunKind::Node, strNode);      // 20261102 ZJH 排上：停手 300 ms 后跑（连改几次只跑最后一次）
}

// 20261102 ZJH 钉图 P2：此刻能不能自动重算——本机工位、不是装配主干（它在阶段板上跑）；已在本地结果态（老口径），或调机画面露着且有调机图
bool FlowEditController::autoRunReady() {
    if (m_strStation.isEmpty() || !isLocalStation(m_strStation)) return false;   // 20261102 ZJH 没有工位 / 不是本机执行
    if (!m_strStructLock.isEmpty()) return false;                                // 20261102 ZJH 装配主干：编辑区不跑（runLocal 也会拒，这里不让它每改一下都红一次）
    if (m_bLocalResult) return true;                                             // 20261102 ZJH 已经在看本地结果（老口径：先试跑过）
    if (!setupScreenWidget()) return false;                                      // 20261102 ZJH 调机画面没露着（生产态 / 无头）：不白占一个核（20261111 ZJH S1 评审 I1：预览条或规则面板任一露着算露着）
    return hasAnyPin(m_strStation);                                              // 20261102 ZJH 有调机图才有东西可跑（相机来源还没出图时为空）；20261111 ZJH 第一路钉不到图、别的路各自钉了的也算
}

// 20261102 ZJH 钉图 P2：排一次自动重算（300 ms 去抖）。整条 > 改了的节点 > 选中的节点：高的盖低的、同级后来的盖先来的，低的不盖高的
void FlowEditController::queueAutoRun(AutoRunKind eKind, const QString& strNode) {
    // 20261102 ZJH 已经排着（或忙时记着要补跑）更高的一种：不盖它（高的跑完 maybeRunSelected 会再看选中的缺不缺）
    if (static_cast<int>(eKind) < static_cast<int>(m_eAutoRunKind)) return;
    m_eAutoRunKind = eKind;          // 20261102 ZJH 记下种类
    m_strAutoRunNode = strNode;      // 20261102 ZJH 记下节点（整条为空）
    m_pAutoRunTimer->start();        // 单发定时器：每次 start 都重新计时，连改几次只在最后一次停手后跑一遍
}

// 20261102 ZJH 钉图 P2：去抖到点——再核一次门槛；执行器忙就记「跑完再跑一次」（只补一次，参数到那时取最新的）；否则按种类派工
void FlowEditController::runAutoNow() {
    if (m_eAutoRunKind == AutoRunKind::None) return;                 // 20261102 ZJH 作废了（换工位 / 换图）
    // 20260925 ZJH 到点再核一次：这 300 ms 里用户可能已经换了工位 / 应用了，或者把这个节点删了——那时都不该跑
    // 20261102 ZJH 开关这 300 ms 里被关了、调机画面收了：也不跑
    if (!AppSettings::autoRunOnChange() || !autoRunReady()) {
        m_eAutoRunKind = AutoRunKind::None;                          // 20261102 ZJH 作废
        return;                                                      // 20261102 ZJH 不跑
    }
    if (m_pLocalRunner->busy()) {                                    // 20261102 ZJH 上一轮还在跑（手点的试跑、上一次重算……）
        m_bAutoRunAgain = true;                                      // 20261102 ZJH 回来再跑（onLocalRunFinished 接着排）
        return;                                                      // 20261102 ZJH 种类与节点留着，到时按最新参数跑
    }
    const AutoRunKind eKind = m_eAutoRunKind;                        // 20261102 ZJH 这一次的种类
    const QString strNode = m_strAutoRunNode;                        // 20261102 ZJH 这一次的节点
    m_eAutoRunKind = AutoRunKind::None;                              // 20261102 ZJH 做掉了
    m_bAutoRunAgain = false;                                         // 20261102 ZJH 不再补
    // 20261102 ZJH 进工位 / 选中触发的只在调机画面露着时跑（改参那一种照老口径：本地结果态下画面收着也跑）
    // 20261112 ZJH 真界面复走：写限值后补齐下游的那一次（m_bStaleFillInFlight）是改参那一种的后半截，同样不看画面——
    // 限值就是在「判定」页的总表里写的，那一页预览条藏着；按「进工位」一类拦掉的话下游行永远停在「需重跑」
    if (eKind != AutoRunKind::Node && !m_bStaleFillInFlight && !setupScreenWidget()) return;   // 20261111 ZJH S1 评审 I1：同 autoRunReady，选中计算工具时预览条藏着
    // 20261102 ZJH 进工位 / 撤销重做：补大图上结果旧了的那部分（不换选中、通信只拦截、安静）
    if (eKind == AutoRunKind::Full) {
        const QHash<QString, QString> mapAll = currentRunSigs();     // 20261102 ZJH 此刻各节点的来历
        QStringList lstStale;                                        // 20261102 ZJH 结果旧了 / 还没有的节点
        // 20261102 ZJH 逐个核（进工位时表是空的：个个都旧，整条跑）
        for (auto it = mapAll.cbegin(); it != mapAll.cend(); ++it) {
            if (!nodeResultFresh(it.key(), mapAll)) lstStale << it.key();   // 20261102 ZJH 旧了
        }
        if (!mapAll.isEmpty() && lstStale.isEmpty()) return;         // 20261102 ZJH 钉图 P3：全是这一轮的（比如换图那一遍已经跑过）：不白跑
        // 20261102 ZJH 钉图 P3：只旧了一个、它的前驱都新（撤销了一个工具的参数）：单跑它（快路径）
        if (lstStale.size() == 1 && m_model.flow().node(lstStale.first())) {
            bool bPredsOk = true;                                    // 20261102 ZJH 前驱都新
            for (const QString& strPred : m_model.flow().predecessors(lstStale.first())) bPredsOk = bPredsOk && nodeResultFresh(strPred, mapAll);   // 20261102 ZJH 逐个核
            if (bPredsOk) {                                          // 20261102 ZJH 能单跑
                runLocal(lstStale.first(), lstStale.first(), false, TrialOrigin::Auto, QString(), true, true);   // 20261111 ZJH S4 评审 I3：补旧要整组（逐个检测的工具各个都重跑）
                return;                                              // 20261102 ZJH 派了
            }
        }
        runLocal(QString(), QString(), false, TrialOrigin::Auto, QString(), true);   // 20261102 ZJH 整条
        return;                                                      // 20261102 ZJH 派了
    }
    // 直接走 runLocal，**不走 onRunOnlyNode**：后者会先抢一下焦点提交输入框（R4），自动路径上用户可能正在下一个框里打字
    if (strNode.isEmpty() || !m_model.flow().node(strNode)) return; // 20260925 ZJH 节点这 300 ms 里被删了：不跑
    const QHash<QString, QString> mapNow = currentRunSigs();         // 20261102 ZJH 此刻各节点的来历
    // 20261102 ZJH 选中触发的：到点它若已经有这一轮的结果（期间别的运行带上了它）就不跑；跑之前记下「这份来历试过了」（跑失败也不兜圈）
    if (eKind == AutoRunKind::Select) {
        if (nodeResultFresh(strNode, mapNow)) return;                // 20261102 ZJH 已经有了
        m_strSelectTried = strNode + QChar(0x1F) + mapNow.value(strNode);   // 20261102 ZJH 记下试过
    }
    // 20261102 ZJH 能单跑就单跑：前驱在大图上的结果都是此刻这份来历的（上游没改过、同一张调机图）——只跑它（钉住的帧身份不变，执行器快路径认得）；
    // 不能就运行到此（执行器自己也会在上一轮没跑过它时退回运行到此）
    bool bPredsFresh = true;                                         // 20261102 ZJH 前驱都新
    for (const QString& strPred : m_model.flow().predecessors(strNode)) bPredsFresh = bPredsFresh && nodeResultFresh(strPred, mapNow);   // 20261102 ZJH 逐个核
    // 20260927 ZJH ③ P3：来源 Auto——自动重跑永远只拦截，哪怕「试跑真发」开着；20261102 ZJH 安静：不出忙态提示、没错不说话
    // 20261111 ZJH S4 评审 I3：选中触发的（这个工具这一轮没有结果）要整组结果；改参那一种照旧只重跑正看的那一个
    runLocal(strNode, bPredsFresh ? strNode : QString(), false, TrialOrigin::Auto, QString(), true, eKind == AutoRunKind::Select);
}

// 20261102 ZJH 钉图 P2：选中的工具在这张调机图上没有这一轮的结果（没跑到它，或之后改过它或它的上游）——排一次跑到它（不换选中，R14）
void FlowEditController::maybeRunSelected() {
    const QString strSel = m_pCanvas->selectedNode();                         // 20261102 ZJH 此刻单选的工具（草稿名）
    if (strSel.isEmpty() || !m_model.flow().node(strSel)) return;            // 20261102 ZJH 没选 / 多选 / 不在草稿里
    if (!AppSettings::autoRunOnChange() || !autoRunReady()) return;          // 20261102 ZJH 开关关着 / 没有调机图：照旧手点
    if (!setupScreenWidget() || !hasAnyPin(m_strStation)) return;        // 20261102 ZJH 调机画面收着 / 没有调机图（老的本地结果态也要有）：不跑（20261111 ZJH S1 评审 I1：同 autoRunReady；多图像源：别的路有各自钉的也算）
    if (m_bOverrideShown) return;                                            // 20261102 ZJH 大图上摆着图集那张的结果：点别的工具不自动换回调机图（改参照旧重算）
    if (m_eAutoRunKind != AutoRunKind::None || m_bAutoRunAgain || m_pendingRun.bActive) {
        // 20261102 ZJH 已经排着别的（改了的节点 / 整条 / 忙时手点的那次）：交给它，跑完回来再看（onLocalRunFinished 会再叫本函数）
        if (m_eAutoRunKind == AutoRunKind::Select) queueAutoRun(AutoRunKind::Select, strSel);   // 20261102 ZJH 同是选中触发：换成新选的这个
        return;                                                              // 20261102 ZJH 不另排
    }
    const QHash<QString, QString> mapNow = currentRunSigs();                 // 20261102 ZJH 此刻各节点的来历
    if (nodeResultFresh(strSel, mapNow)) return;                             // 20261102 ZJH 已经有这一轮的结果：不重跑
    // 20261111 ZJH S4 评审 I3：这一份来历下只跑过第 k 个（部分结果）：别在选中时兜圈重跑——整组的补算由试跑一帧 / 撤销重做 / 选别的工具再回来触发
    if (!mapNow.value(strSel).isEmpty() && m_mapPartialSig.value(strSel) == mapNow.value(strSel)) return;
    if (m_strSelectTried == strSel + QChar(0x1F) + mapNow.value(strSel)) return;   // 20261102 ZJH 同一份来历试过了（上次没跑到它）：不兜圈
    queueAutoRun(AutoRunKind::Select, strSel);                               // 20261102 ZJH 排上（去抖：连点几个只跑最后选的）
}

// 20261102 ZJH 钉图 P3（撤销也是「改了」）：撤销 / 重做做成了——排一次补旧的重算（到点 runAutoNow 按「整条」那一支只补结果旧了的：
// 只旧了一个就单跑它，全是新的就不跑）。撤的是调机图那一步时 afterParamWritten 已排了换图整条跑，到点核出全新就不再跑
void FlowEditController::queueAfterUndo() {
    if (!AppSettings::autoRunOnChange() || !autoRunReady()) return;   // 20261102 ZJH 开关关着 / 没有调机图：照旧手点
    queueAutoRun(AutoRunKind::Full, QString());                     // 20261102 ZJH 排上（去抖：连按几次 Ctrl+Z 只跑最后一次）
}

// 20261102 ZJH 钉图 P3（真界面走查：程序起来停在产线画面，工位那时就载入了——进工位那一次重算因调机画面收着作废，切进调机一片空、
// 点工具才跑）：预览条露面（切进调机、从系统设置等页回来）就排一次补旧的重算（到点按「整条」那一支核来历：全是新的不跑）
bool FlowEditController::eventFilter(QObject* pWatched, QEvent* pEvent) {
    // 20261102 ZJH 是预览条露面、计时器已建好（构造中途不排）
    if (pWatched == m_pPreview && pEvent->type() == QEvent::Show && m_pAutoRunTimer) {
        // 20261102 ZJH 钉图 P4a：顶栏「改了就跑」按设置摆（系统设置那一格可能在别的页改过）
        m_pToolBar->setAutoRunState(AppSettings::autoRunOnChange());
        // 20261102 ZJH 开关开着、有工位：排一次补旧的重算
        if (AppSettings::autoRunOnChange() && !m_strStation.isEmpty()) queueAutoRun(AutoRunKind::Full, QString());   // 20261102 ZJH 去抖 300 ms：等版面摆好再跑（到点再核门槛）
    }
    return QWidget::eventFilter(pWatched, pEvent);    // 20261102 ZJH 事件照常往下走
}

// 20261102 ZJH 钉图 P4a（用户 11-02「开关保持开，调机画面放个可见开关」）：顶栏「改了就跑」被点
void FlowEditController::onAutoRunToggled(bool bWant) {
    const bool bNow = AppSettings::autoRunOnChange();   // 20261102 ZJH 此刻的设置
    // 20261102 ZJH 没变（连点 / 别处已改成这样）：只把按下态摆正
    if (bWant == bNow) {
        m_pToolBar->setAutoRunState(bNow);              // 20261102 ZJH 摆正
        return;                                         // 20261102 ZJH 不写
    }
    // 20261102 ZJH 调机里会改参数的人才改它（它管的就是改参数之后跑不跑）；没有这个能力：不写、按下态回原样
    if (!PermGuard::instance().can(Capability::EditParams)) {
        m_pToolBar->setAutoRunState(bNow);                                   // 20261102 ZJH 回原样
        m_pToolBar->setHint(tr("当前身份不能改参数，「改了就跑」没有改"), true);   // 20261102 ZJH 红字说原因
        return;                                                              // 20261102 ZJH 不写
    }
    // 20261102 ZJH 记审计（与系统设置那一格同一个名目、同一种写法）再写设置
    foundation::Audit::record(QStringLiteral("设置/改参自动运行到此"), bNow ? QStringLiteral("开") : QStringLiteral("关"),
                              bWant ? QStringLiteral("开") : QStringLiteral("关"));   // i18n: skip（审计照旧中文）
    AppSettings::setAutoRunOnChange(bWant);   // 20261102 ZJH 写设置（改参处每次现读，当场生效）
    m_pToolBar->setAutoRunState(bWant);       // 20261102 ZJH 回写按下态
    if (bWant) {   // 20261102 ZJH 打开：关着时改过的那些在调机图上补跑（整条那一支按来历核：全新就不跑）
        m_pToolBar->setHint(tr("改了就跑：已打开——改参数、拖框、撤销之后自动在调机图上重算"), false);   // 20261102 ZJH 说一句
        queueAutoRun(AutoRunKind::Full, QString());                                                      // 20261102 ZJH 排上
    } else {       // 20261102 ZJH 关掉：排着的自动重算作废（忙时补跑也不补）
        m_pAutoRunTimer->stop();                  // 20261102 ZJH 计时停掉
        m_eAutoRunKind = AutoRunKind::None;       // 20261102 ZJH 没有排着的
        m_bAutoRunAgain = false;                  // 20261102 ZJH 不补跑
        m_pToolBar->setHint(tr("改了就跑：已关——改了参数点「试跑一帧」才跑"), false);   // 20261102 ZJH 说一句
    }
}

// 20261102 ZJH 钉图 P4b（用户 11-02「我的曲线图你怎么搞没了」）：大图下面的幅值曲线（见头文件）
void FlowEditController::refreshProfileChart() {
    const QString strNode = m_strPreviewNode;   // 20261102 ZJH 选中的工具（草稿名，与结果表的键同一套）
    // 20261103 ZJH 用户 11-03「这个曲线图不友好，不像 visionpro，跟你参考的 demo 也不一样」：卡尺这一轮出了波形（wave）就画照 DEMO 的波形图
    const QVariantList lstWave = strNode.isEmpty() ? QVariantList() : m_mapLastScalars.value(strNode + QStringLiteral(".wave"));
    if (!lstWave.isEmpty() && !lstWave.first().toMap().isEmpty()) {
        const QVariantList lstInstW = m_mapLastScalars.value(strNode + QLatin1Char('.') + QLatin1String(abi::kFieldPayloadInst));   // 20261103 ZJH 逐个检测第几个
        const int nInstW = lstInstW.isEmpty() ? -1 : lstInstW.first().toInt();   // 20261103 ZJH -1 = 不是逐个的
        // 20261104 ZJH P3c：顶行改成标题「工具名 · 找边方法 · σ / 信噪比门槛 · 阈值 · 量到的值」（原来只写「卡尺波形 · 工具名」）
        m_pPreview->showWave(lstWave.first().toMap(), caliperWaveTitleFor(strNode, nInstW));   // 20261103 ZJH 画（幅值曲线随之收起）
        return;
    }
    m_pPreview->hideWave();   // 20261103 ZJH 没有波形：波形图收起，下面照旧（拟合直线等的幅值曲线）
    // 20261102 ZJH 这一轮它的剖面（不出曲线的工具 / 还没跑到它 / 换了工位：没有）
    const QVariantList lstProfile = strNode.isEmpty() ? QVariantList() : m_mapLastScalars.value(strNode + QStringLiteral(".profile"));
    if (lstProfile.isEmpty()) {
        m_pPreview->hideProfile();   // 20261102 ZJH 收起
        return;                      // 20261102 ZJH 没得画
    }
    // 20261102 ZJH 结果表里的一列数换成 double 数组
    auto fnDoubles = [](const QVariantList& lst) {
        QVector<double> vec;                                // 20261102 ZJH 结果
        vec.reserve(lst.size());                            // 20261102 ZJH 预留
        for (const QVariant& v : lst) vec.push_back(v.toDouble());   // 20261102 ZJH 逐个搬
        return vec;                                         // 20261102 ZJH 交回
    };
    // 20261102 ZJH 每条剖面多长（拟合直线 N 条叠画；卡尺没有这个字段 = 一条）
    const QVariantList lstLen = m_mapLastScalars.value(strNode + QStringLiteral(".profileLen"));
    const int nLen = lstLen.isEmpty() ? 0 : lstLen.first().toInt();   // 20261102 ZJH 没有按一条
    // 20261102 ZJH 逐个检测里留的是第几个（原同节点设置窗口，S5 窗口已撤；固定穴位的叫法在模板页穴位区另有来源，这里一律按「第 k 个」）
    const QVariantList lstInst = m_mapLastScalars.value(strNode + QLatin1Char('.') + QLatin1String(abi::kFieldPayloadInst));
    const int nInst = lstInst.isEmpty() ? -1 : lstInst.first().toInt();   // 20261102 ZJH -1 = 不是逐个的
    // 20261102 ZJH 阈值线摆在工具此刻的阈值上：草稿拓扑 + 方案参数的合并视图（与试跑同一份），没写取规格缺省
    double dThreshold = 20.0;                                                   // 20261102 ZJH 兜底
    const vision::StationDef* pDef = m_solution.station(m_strStation);         // 20261102 ZJH 方案里这个工位
    const vision::Flow flowNow = pDef ? m_model.flowForApply(pDef->flow) : m_model.flow();   // 20261102 ZJH 此刻那一份
    if (const vision::FlowNode* pNode = flowNow.node(strNode)) {
        QVariant varThr = pNode->params.value(QStringLiteral("threshold"));    // 20261102 ZJH 写了的值
        // 20261102 ZJH 没写：取规格缺省
        if (!varThr.isValid()) {
            for (const abi::ParamSpec& spec : m_registry.paramSpecs(pNode->strType)) {
                if (spec.strKey == QLatin1String("threshold")) varThr = spec.varDefault;   // 20261102 ZJH 规格缺省
            }
        }
        if (varThr.isValid()) dThreshold = varThr.toDouble();   // 20261102 ZJH 有就用
    }
    // 20261102 ZJH 喂数据、露出来
    m_pPreview->showProfile(fnDoubles(lstProfile), fnDoubles(m_mapLastScalars.value(strNode + QStringLiteral(".edgePos"))),
                            fnDoubles(m_mapLastScalars.value(strNode + QStringLiteral(".edgeAmp"))), nLen, dThreshold, nInst,
                            m_bInstCavity);   // 20261111 ZJH S4b：固定穴位模式写「k 号穴」，与「看第几个」下拉同一种叫法（原来一律「#k」）
}

// 20261104 ZJH P3c：卡尺波形顶上那一行（见头文件）
QString FlowEditController::caliperWaveTitleFor(const QString& strNode, int nInst) const {
    CaliperTitleIn in;      // 20261104 ZJH 拼法的输入
    in.strNode = strNode;   // 20261104 ZJH 工具名（草稿名）
    in.nInst = nInst;       // 20261104 ZJH 逐个检测第几个
    const vision::StationDef* pDef = m_solution.station(m_strStation);                       // 20261104 ZJH 方案里这个工位
    const vision::Flow flowNow = pDef ? m_model.flowForApply(pDef->flow) : m_model.flow();   // 20261104 ZJH 草稿拓扑 + 方案参数（同试跑那一份；改了参数当场就是新值）
    if (const vision::FlowNode* pNode = flowNow.node(strNode)) {
        in.params = pNode->params;   // 20261104 ZJH 写过的
        for (const abi::ParamSpec& spec : m_registry.paramSpecs(pNode->strType)) {
            if (!in.params.contains(spec.strKey)) in.params.set(spec.strKey, spec.varDefault);   // 20261104 ZJH 没写的取规格缺省
        }
        for (const abi::FieldDesc& fd : m_registry.outputFields(pNode->strType)) {
            if (fd.strName == QLatin1String("value")) in.strUnit = fd.strUnit;   // 20261104 ZJH 量测值的单位（字段描述原样）
        }
    }
    const QVariantList lstValue = m_mapLastScalars.value(strNode + QStringLiteral(".value"));   // 20261104 ZJH 上一轮的量测值
    // 20261104 ZJH 写法同图下读数（scalarPreview：NaN = 「—」）；逐个检测画的是哪一个就写哪一个的值
    in.strValue = (nInst >= 0 && nInst < lstValue.size()) ? scalarPreview(QVariantList{lstValue.at(nInst)}) : scalarPreview(lstValue);
    for (const vision::NodeBrief& b : m_vecLastBriefs) {
        if (b.strNode == strNode) in.strWhy = b.strError;   // 20261104 ZJH 这一轮它的错误串（没量到时就是原因）
    }
    return caliperWaveTitle(in);   // 20261104 ZJH 拼
}

// 20261103 ZJH 卡尺波形图上单击（见头文件）
bool FlowEditController::lockCaliperEdge(const QString& strNode, double dT, QString* pWhy) {
    const QVariantList lstWave = strNode.isEmpty() ? QVariantList() : m_mapLastScalars.value(strNode + QStringLiteral(".wave"));   // 20261103 ZJH 这一轮的波形
    const QVariantMap mapWave = lstWave.isEmpty() ? QVariantMap() : lstWave.first().toMap();
    if (mapWave.isEmpty()) return failEdit(tr("「%1」这一轮没有波形：先试跑一帧").arg(strNode), pWhy);   // 20261103 ZJH 没有
    if (!mapWave.value(QStringLiteral("clickable")).toBool()) return failEdit(tr("单击锁边只在「单边找位」：边对模式量的是一对边"), pWhy);   // 20261103 ZJH 边对
    const bool bAuto = mapWave.value(QStringLiteral("method")).toString() == QLatin1String("auto");   // 20261103 ZJH 自动档
    const double dSnap = std::max(3.0, 2.0 * mapWave.value(QStringLiteral("sigma")).toDouble());     // 20261103 ZJH 找峰的范围（同 DEMO：max(3, 2σ)）
    QVariantMap mapPeak;   // 20261103 ZJH 点到的峰
    double dBest = dSnap;  // 20261103 ZJH 最近距离
    for (const QVariant& v : mapWave.value(QStringLiteral("peaks")).toList()) {   // 20261103 ZJH 逐个峰
        const QVariantMap m = v.toMap();
        const double dDist = std::abs(m.value(QStringLiteral("t")).toDouble() - dT);   // 20261103 ZJH 到点击处
        if (dDist <= dBest) { dBest = dDist; mapPeak = m; }
    }
    if (mapPeak.isEmpty()) return failEdit(tr("单击波形上的峰（三角）锁定那条边"), pWhy);   // 20261103 ZJH 附近没有峰
    // 20261103 ZJH 自动档：不可选的峰（不够显著或相邻尺度上不存在）点了也选不到它
    if (bAuto && !mapPeak.value(QStringLiteral("sel")).toBool()) return failEdit(tr("这个峰不可选（不够显著，或相邻尺度上不存在）：点实心的三角"), pWhy);
    const int nPol = mapPeak.value(QStringLiteral("r")).toDouble() > 0.0 ? 1 : -1;   // 20261103 ZJH 极性
    abi::ParamSet ps;   // 20261103 ZJH 要写的键
    ps.set(QStringLiteral("edgeSelect"), QStringLiteral("position"));   // 20261103 ZJH 取边 = 指定位置
    // 20261103 ZJH 锁的是那条边在参考图上的点（卡尺试跑时已换算好；挪框 / 改框长 / 基准带尺度都跟得上）
    ps.set(QStringLiteral("lockRow"), mapPeak.value(QStringLiteral("lr")).toDouble());
    ps.set(QStringLiteral("lockCol"), mapPeak.value(QStringLiteral("lk")).toDouble());
    ps.set(QStringLiteral("lockPolarity"), nPol);   // 20261103 ZJH 极性（不为 0 = 锁了）
    if (bAuto) {   // 20261103 ZJH 自动档：再写通道 / 尺度 / 对比度 / 位置容差 / 信噪比门槛（卡尺试选时已算好）
        ps.set(QStringLiteral("lockSigma"), mapPeak.value(QStringLiteral("ls")).toDouble());
        ps.set(QStringLiteral("lockContrast"), mapPeak.value(QStringLiteral("lc")).toDouble());
        ps.set(QStringLiteral("lockTol"), mapPeak.value(QStringLiteral("lt")).toDouble());
        ps.set(QStringLiteral("minSnr"), mapPeak.value(QStringLiteral("lm")).toDouble());
        ps.set(QStringLiteral("channel"), mapWave.value(QStringLiteral("channel")).toInt() == 1 ? QStringLiteral("texture") : QStringLiteral("gray"));
    } else {   // 20261103 ZJH 阈值档：再写边极性（HALCON 取全部过阈值的边，挑离锁定点最近的）
        ps.set(QStringLiteral("transition"), nPol > 0 ? QStringLiteral("positive") : QStringLiteral("negative"));
    }
    const QString strPolText = nPol > 0 ? tr("暗→亮") : tr("亮→暗");   // 20261103 ZJH 极性的说法
    const double dLockT = mapPeak.value(QStringLiteral("lp"), mapPeak.value(QStringLiteral("t"))).toDouble();  // 20261103 ZJH 锁定的边此刻在框上的位置（提示用）
    return writeParamsLive(strNode, ps, tr("锁定边：%1 t=%2").arg(strNode).arg(dLockT, 0, 'f', 1),
                           bAuto ? tr("「%1」锁定 t=%2 那条%3的边（尺度 σ=%4、位置容差 %5 px、信噪比门槛 %6）：换件拍照时不被旁边的边抢走，这条边不见或明显变弱就判不可靠")
                                       .arg(strNode).arg(dLockT, 0, 'f', 1).arg(strPolText).arg(ps.value(QStringLiteral("lockSigma")).toDouble(), 0, 'g', 3)
                                       .arg(ps.value(QStringLiteral("lockTol")).toDouble(), 0, 'f', 1).arg(ps.value(QStringLiteral("minSnr")).toDouble(), 0, 'f', 1)
                                 : tr("「%1」改量 t=%2 那条%3的边（过阈值的边里离它最近的）").arg(strNode).arg(dLockT, 0, 'f', 1).arg(strPolText),
                           pWhy);
}

// 20261102 ZJH 钉图 P2：调机图的身份——同 LocalFlowRunner 认帧的那几样（相机名 | 帧号 | 时刻 | 件号），再带上工位标定（换了标定结果也变）
QString FlowEditController::pinRunKey(const abi::FramePtr& pFrame, bool bRoutesOnly, const QString& strRoutesId) const {
    const vision::StationDef* pDef = m_solution.station(m_strStation);      // 20261102 ZJH 当前工位
    // 20261111 ZJH 多图像源：第一路没有调机图、只有别的路各自钉了图——给一个固定身份（各路的图换了靠它们 setupImage 参数进来历）；还是没有 = 没有身份
    // 20261111 ZJH L4：身份里拼上各路钉住那张的「节点=路径|修改时刻」（strRoutesId）：文件夹第一张被替换后来历跟着变，旧结果不再算新鲜
    if (!pFrame) return bRoutesOnly ? QStringLiteral("routes-only|") + (pDef ? pDef->strCalibration : QString()) + QLatin1Char('|') + strRoutesId : QString();
    // 20261102 ZJH 多参数 arg 一次替换（相机名里带「%2」也不串）
    return QStringLiteral("%1|%2|%3|%4|%5|%6").arg(pFrame->strCamera, QString::number(pFrame->nFrameId), QString::number(pFrame->nTsUs),
                                                   QString::number(pFrame->nPartNo), pDef ? pDef->strCalibration : QString(), strRoutesId);   // 20261111 ZJH 末尾接各路钉住那张的身份
}

// 20261102 ZJH 钉图 P2：流程里每个节点的来历 = 调机图身份 + 它与全部上游（按名字排）的「名字 | 类型 | 启用 | 前驱 | 参数」
QHash<QString, QString> FlowEditController::runSigs(const vision::Flow& flow, const QString& strPinKey) const {
    QHash<QString, QString> mapOut;                                          // 20261102 ZJH 节点 → 来历
    if (strPinKey.isEmpty()) return mapOut;                                  // 20261102 ZJH 没有调机图：不记（跑的不是钉住的图）
    QHash<QString, QString> mapDesc;                                         // 20261102 ZJH 节点 → 它自己那一段（先各算一次，下面拼）
    // 20261102 ZJH 每个节点自己那一段
    for (const vision::FlowNode& n : flow.nodes) {
        const QByteArray baParams = QJsonDocument(n.params.toJson()).toJson(QJsonDocument::Compact);   // 20261102 ZJH 参数（紧凑 JSON）
        // 20261102 ZJH 名字、类型、启用、前驱（有先后：首前驱给基准）、参数，用 0x1E 隔开
        mapDesc.insert(n.strName, QStringList{n.strName, n.strType, n.bEnabled ? QStringLiteral("1") : QStringLiteral("0"),
                                              flow.predecessors(n.strName).join(QLatin1Char(',')), QString::fromUtf8(baParams)}.join(QChar(0x1E)));
    }
    // 20261102 ZJH 每个节点：自己 + 全部上游按名字排好拼起来，前面接调机图身份
    for (const vision::FlowNode& n : flow.nodes) {
        QStringList lstNames = flow.ancestorsOf(n.strName).values();         // 20261102 ZJH 全部上游
        lstNames << n.strName;                                               // 20261102 ZJH 加上自己
        lstNames.sort();                                                     // 20261102 ZJH 按名字排（集合无序）
        QStringList lstParts{strPinKey};                                     // 20261102 ZJH 打头是调机图身份
        for (const QString& strName : lstNames) lstParts << mapDesc.value(strName);   // 20261102 ZJH 逐个接上
        mapOut.insert(n.strName, lstParts.join(QChar(0x1F)));                // 20261102 ZJH 收下
    }
    return mapOut;                                                           // 20261102 ZJH 交回
}

// 20261102 ZJH 钉图 P2：此刻各节点的来历——草稿拓扑 + 方案现行参数（与 runLocal 跑的同一份合并视图）+ 钉着的调机图（只看记着的，不在这里重定）
QHash<QString, QString> FlowEditController::currentRunSigs() {
    const vision::StationDef* pDef = m_solution.station(m_strStation);      // 20261102 ZJH 方案里这个工位
    const vision::Flow flowNow = pDef ? m_model.flowForApply(pDef->flow) : m_model.flow();   // 20261102 ZJH 此刻要跑的那一份
    // 20261102 ZJH 没有调机图：谁都算没结果；20261111 ZJH 第一路没有、别的路各自钉了图的：按「只有各路自己钉的」记来历
    QString strRoutesId;                                                     // 20261111 ZJH L4：各路钉住那张的身份
    const bool bRoutes = !secondaryPinFrames(flowNow, &strRoutesId).isEmpty();   // 20261111 ZJH 别的路有没有钉住的
    // 20261112 ZJH 评审 B2：迭代器放在各路算完之后取——相机路钉图时可能 ensurePinned（往 m_mapPinned 插条目），先取的迭代器会悬空
    const auto it = m_mapPinned.constFind(m_strStation);                     // 20261102 ZJH 这个工位钉着的
    const bool bMain = it != m_mapPinned.cend() && it->pFrame;               // 20261111 ZJH 第一路有没有调机图
    if (!bMain && !bRoutes) return {};                                       // 20261102 ZJH 哪一路都没有调机图
    return runSigs(flowNow, bMain ? pinRunKey(it->pFrame, false, strRoutesId) : pinRunKey(abi::FramePtr(), true, strRoutesId));   // 20261102 ZJH 算
}

// 20261102 ZJH 钉图 P2：大图上这个节点的结果是不是此刻这份来历跑出来的
bool FlowEditController::nodeResultFresh(const QString& strNode, const QHash<QString, QString>& mapNow) const {
    const QString strNow = mapNow.value(strNode);                            // 20261102 ZJH 此刻的来历
    return !strNow.isEmpty() && m_mapRunSig.value(strNode) == strNow;        // 20261102 ZJH 有、且与记下的一样
}

// 20261112 ZJH 走查修复二评审 B1 / I1 / I2 / 建议 1、3：一轮（非部分）结果回来后更新工位「最近一次」检查项。
//   · 整条跑（草稿里每个节点都在这一轮真跑了）、或没有上一份可并 = 整份换成这一轮的；
//   · 否则（只运行本节点、运行到此、执行器退化成运行到此……按结果里实际跑了哪些节点判，不按请求）：真跑了的节点换成这一轮的新项（没出项的节点：旧项改成缺值，行留着）；
//     没跑的节点沿用上一份，但沿用的旧项过一道来历新鲜度——节点此刻的来历（上游链 + 调机图身份）与它上次结果记下的不一样、或没有可比的来历（没钉调机图 / 图集那张）、
//     或它上次就已是缺值：旧值不再可信，改成缺值（dValue = NaN、bOk = false），行留着，节点名进 m_setTrialNoValue；
//   · 合并完按草稿流程的拓扑序稳定排序（新加 / 改名节点的项不排表尾）。
// 缺值走既有的口径：总表判定列「缺值」、「± 公差」没有基准而置灰、步骤条没过数不算它（缺值另计）
void FlowEditController::updateTrialItems(const LocalRunResult& result) {
    const std::shared_ptr<const vision::DisplayPack>& pFresh = result.view.pDisplay;   // 20261112 ZJH 这一轮的显示包（调用处已确认非空）
    QSet<QString> setRan;   // 20261112 ZJH 这一轮真跑了的节点（草稿名）
    for (const vision::NodeReport& nr : result.report.nodes) {
        // 20261112 ZJH 「本轮只跑别的」的跳过 = 这一轮没轮到它；停用 / 不适用 / 没有可测（NoInstance：这一轮源一个都没找到 / 穴位全空）/ 失败 / 正常 = 这一轮对它有了结论
        // （复审 N1：NoInstance 原来也被当成没轮到，整条跑时 bWhole 假、沿用上一轮的旧真值，与卡片「没有可测」矛盾）
        const bool bNotTurn = nr.status == abi::ToolStatus::Skipped && nr.skipReason == vision::SkipReason::OnlyOther;
        if (!bNotTurn) setRan.insert(nr.strName);   // 20261112 ZJH 收下
    }
    if (!result.strRanOnly.isEmpty()) setRan.insert(result.strRanOnly);   // 20261112 ZJH 保险：点名单跑的节点一定算跑了
    // 20261112 ZJH 这一轮真跑了却没成功的节点（失败 / 超时……）：单跑从上一轮的结果表接着用，失败的节点没写新值、表里还留着它上一次的项，显示包照读不误——
    // 那是旧值冒充新结果，不能当它的新项（按缺值处理：行留着、值作废）
    // 20261112 复审 N2：NotFound = 跑成了、判 NG（全项目口径），它写了自己的检查项（「个数 0 · NG」），不算失败；
    // 复审 N1：Skipped(NoInstance) 这一轮没有可测的个——表里残留的是上一轮的项，同样不能当新项；
    // 复审建议 1：Skipped(Disabled / Branch) 的节点（停用 / 不适用）整行丢掉，与整条跑时一致，不留永远补不出值的「需重跑」行
    QSet<QString> setFailed;    // 20261112 ZJH 这一轮没有可信新项的节点（行留着、值作废）
    QSet<QString> setDropped;   // 20261112 ZJH 这一轮被停用 / 不适用的节点（整行丢掉）
    for (const vision::NodeReport& nr : result.report.nodes) {
        if (nr.status == abi::ToolStatus::Skipped) {
            if (nr.skipReason == vision::SkipReason::NoInstance) setFailed.insert(nr.strName);
            else if (nr.skipReason == vision::SkipReason::Disabled || nr.skipReason == vision::SkipReason::Branch) setDropped.insert(nr.strName);
        } else if (nr.status != abi::ToolStatus::Ok && nr.status != abi::ToolStatus::NotFound) {
            setFailed.insert(nr.strName);
        }
    }
    bool bWhole = result.strRanOnly.isEmpty();   // 20261112 ZJH 整条跑：不是单跑、且草稿里每个节点都在这一轮真跑了
    for (const vision::FlowNode& node : m_model.flow().nodes) bWhole = bWhole && setRan.contains(node.strName);
    if (bWhole || !m_pTrialDisplay || m_strTrialStation != m_strStation) {   // 20261112 ZJH 整条跑 / 没有上一份（或上一份是别的工位的）：整份换
        m_vecTrialItems = pFresh->items;   // 20261112 ZJH 这一轮的检查项
        m_setTrialNoValue.clear();         // 20261112 ZJH 没有缺值的
        m_setTrialStale.clear();           // 20261112 ZJH 没有「来历不新鲜」的
        return;                            // 20261112 ZJH 做完
    }
    const QHash<QString, QString> mapNow = currentRunSigs();   // 20261112 ZJH 此刻各节点的来历（没钉调机图 = 空：沿用的旧项一律当旧）
    QHash<QString, QVector<abi::CheckItem>> mapFresh;   // 20261112 ZJH 节点 → 这一轮的新项
    for (const abi::CheckItem& ci : pFresh->items) if (!setFailed.contains(ci.strNode)) mapFresh[ci.strNode].push_back(ci);   // 20261112 ZJH 失败节点的项不算新项（见上）
    QHash<QString, QVector<abi::CheckItem>> mapOld;     // 20261112 ZJH 节点 → 上一份的旧项
    QStringList lstOrder;                               // 20261112 ZJH 节点顺序：先上一份的、再这一轮新冒出来的
    for (const abi::CheckItem& ci : m_vecTrialItems) {
        if (!mapOld.contains(ci.strNode)) lstOrder << ci.strNode;
        mapOld[ci.strNode].push_back(ci);
    }
    for (const abi::CheckItem& ci : pFresh->items) if (!lstOrder.contains(ci.strNode)) lstOrder << ci.strNode;
    QVector<abi::CheckItem> vecOut;   // 20261112 ZJH 合并后的检查项
    QSet<QString> setNoValue;         // 20261112 ZJH 其中缺值的节点
    QSet<QString> setStale;           // 20261112 ZJH 其中因来历不新鲜而作废的节点（复审 N3：据它排自动补跑）
    for (const QString& strNode : lstOrder) {
        if (!m_model.flow().node(strNode)) continue;   // 20261112 ZJH 草稿里已经没有这个节点（删了 / 改过名）：不留
        if (setDropped.contains(strNode)) continue;    // 20261112 ZJH 复审建议 1：这一轮被停用 / 不适用：整行丢掉
        const bool bRan = setRan.contains(strNode);    // 20261112 ZJH 这一轮跑了它
        if (bRan && mapFresh.contains(strNode)) { vecOut += mapFresh.value(strNode); continue; }   // 20261112 ZJH 跑了且有新项：换成新项
        // 20261112 ZJH 没有新项：没跑到的看来历新不新鲜；跑了却没出项（失败 / 没量到 / 停用）一律缺值
        const bool bTrusted = !bRan && !m_setTrialNoValue.contains(strNode) && nodeResultFresh(strNode, mapNow);
        if (bTrusted) { vecOut += mapOld.value(strNode); continue; }   // 20261112 ZJH 来历没变：旧项仍是这份来历的值，沿用
        for (abi::CheckItem ci : mapOld.value(strNode)) {   // 20261112 ZJH 行留着、值作废
            ci.dValue = std::numeric_limits<double>::quiet_NaN();   // 20261112 ZJH 没有值
            ci.bOk = false;                                          // 20261112 ZJH NaN 照例判不合格（判定列按「缺值」认，不当没过）
            vecOut.push_back(ci);
        }
        if (mapOld.contains(strNode)) {   // 20261112 ZJH 记下（只有旧项可变缺值；纯新节点没有旧项）
            setNoValue.insert(strNode);
            // 20261112 ZJH 复审 N3：缺值的原因——没跑到且来历不新鲜（上游改过 / 换过图）才记「不新鲜」（补跑能补出值）；这一轮跑了却没出项 / 失败不记（补跑也没用，不触发）。
            // 上一轮就已是「不新鲜」的缺值，原因沿用
            if (!bRan || m_setTrialStale.contains(strNode)) setStale.insert(strNode);
        }
    }
    // 20261112 ZJH 建议 3：按草稿流程的拓扑序稳定排序（新加 / 改名节点的项不排表尾；拓扑序算不出来（成环）就保持现序）
    QString strTopoErr;   // 20261112 ZJH 拓扑序失败的原因（不用）
    const QStringList lstTopo = vision::Flow::topoOrder(m_model.flow(), &strTopoErr);   // 20261112 ZJH 拓扑序
    if (!lstTopo.isEmpty()) {
        QHash<QString, int> mapRank;   // 20261112 ZJH 节点 → 拓扑名次
        for (int i = 0; i < lstTopo.size(); ++i) mapRank.insert(lstTopo.at(i), i);
        std::stable_sort(vecOut.begin(), vecOut.end(), [&mapRank](const abi::CheckItem& a, const abi::CheckItem& b) {
            return mapRank.value(a.strNode, 1 << 20) < mapRank.value(b.strNode, 1 << 20);   // 20261112 ZJH 没有名次的排最后
        });
    }
    m_vecTrialItems = vecOut;         // 20261112 ZJH 换上合并后的
    m_setTrialNoValue = setNoValue;   // 20261112 ZJH 缺值的节点
    m_setTrialStale = setStale;       // 20261112 ZJH 其中「来历不新鲜」的
}

// 20261102 ZJH 钉图 P2：自动重算这一轮该用红字说的那句——第一个真跑了、却失败或留了原因的工具（「卡尺：量不到边（threshold=255）」）；
// 判定不通过不算错（那是结论，不是故障），没跑的（单跑时的上游）不看
QString FlowEditController::quietRunError(const LocalRunResult& result) const {
    if (!result.bOk) return result.strError;                                 // 20261102 ZJH 整轮没跑成：原因里已经点了节点
    if (!result.view.pDisplay) return QString();                             // 20261102 ZJH 没有显示包：不说
    // 20261102 ZJH 逐个节点找
    for (const vision::NodeBrief& b : result.view.pDisplay->nodes) {
        if (b.status == abi::ToolStatus::Skipped) continue;                  // 20261102 ZJH 没跑（单跑时的上游、停用、不适用）
        const bool bFailed = b.status != abi::ToolStatus::Ok && b.status != abi::ToolStatus::NotFound;   // 20261102 ZJH 跑坏了
        if (!bFailed && b.strError.isEmpty()) continue;                      // 20261102 ZJH 跑通且没留原因：不说
        // 20261102 ZJH 原因：算子自己写的那句，没写就退回状态名
        const QString strWhy = b.strError.isEmpty() ? QString::fromLatin1(abi::toolStatusName(b.status)) : b.strError;
        return tr("「%1」：%2").arg(b.strNode, strWhy);                      // 20261102 ZJH 点名工具与原因
    }
    return QString();                                                        // 20261102 ZJH 没错
}

// 20261031 ZJH 载入一个工位：收掉图上编辑与真发，清掉上一站的试跑结果与预览，按方案重载草稿、画布、清单、面板与结果页
void FlowEditController::loadStation(const QString& strStation) {
    // 20261104 ZJH P3 评审第 2 条：右栏工位级数值行（等帧超时）停手中的那一下——属于此刻这个工位：换走之前先交（m_strStation 还是它；
    // 交出去的那一跳若重铺、嵌套进来一次本函数，那时已经没有停手中的了）
    if (m_pSideParams) m_pSideParams->flushPending();
    // 20261104 ZJH P4 评审修复第 3 条：图像源卡片停手中的曝光 / 增益、路径框打了字没回车的——也属于此刻这个工位：换走之前先交
    //（不抢焦点的入口换工位——远程换型、PLC 切显示、程序化点格子——路径框不失焦，原来要到重摆那一下才延后补交，那时已是新工位，按节点名写进了新工位的同名图像源）。
    // 卡片随宿主没了时守卫指针为空，跳过
    if (m_pSourceCams) m_pSourceCams->flushPending();
    // 20260930 ZJH 大图框选进行中先按「取消」收掉——必须排在最前：下面 leaveLocalResult / 清预览会动画面，
    // 而 HalconView::clear() 不摘 drawing object，留着就是一个挂在新工位画面上的孤儿手柄；
    // 框的目标钉的是**上一个**工位的节点，跨工位收尾会把框写到别处
    cancelImageEdits();
    m_pProps->discardPendingForce();   // 20260927 ZJH ② 复查 C12：换工位 / 换型重载 / 丢弃草稿都走这里，被拦下的那次提交属于旧的那份
    ++m_nGateGen;                      // 20261021 ZJH Q17 评审 A-4：顶栏的「仍然写入」同理作废
    m_pToolBar->clearHintAction();     // 20261031 ZJH 顶栏挂着的动作按钮作废
    m_mapWsExtraParams.clear();        // 20261021 ZJH Q17 评审 B-F15：会话里「+」加的页签按节点名记，换工位不串到别处的同名节点
    m_mapWsExtraResults.clear();       // 20261031 ZJH 会话里加的结果页签一并清
    // 20260927 ZJH ③ P3：真的换了工位才复位「试跑真发」（同工位重载——点「编辑流程」、丢弃草稿——不算，免得每次都记一条审计）
    if (!m_strStation.isEmpty() && strStation != m_strStation) resetTrialSend(QStringLiteral("切工位"), tr("切工位"));   // 第一个进审计（i18n: skip）
    m_mapLastScalars.clear();   // 20260925 ZJH B2：上一站的试跑值不属于这一站（「选…」与「结果」页都不该再显示它）
    m_mapFullScalars.clear();   // 20261111 ZJH S4 评审 I3：整组那一份、部分来历一并清
    m_mapPartialSig.clear();
    // 20261111 ZJH S4b：「看第几个」的状态与各个的图也是上一站的：清掉、下拉收起（同窗口换工位 / 目标时清）
    m_strInstSource.clear();    // 20261111 ZJH 不在逐个区里
    m_strInstNode.clear();      // 20261111 ZJH 状态不属于任何工具
    m_nInstViewed = -1;         // 20261111 ZJH 没有正看的
    m_bInstPicked = false;      // 20261111 ZJH 用户还没选过
    m_lstInstOks.clear();       // 20261111 ZJH 各个的结论清空
    m_bInstCavity = false;      // 20261111 ZJH 不是穴位模式
    m_vecInstImages.clear();    // 20261111 ZJH 各个的图扔掉
    m_bInstHasImages = false;   // 20261111 ZJH S4 评审 I5
    m_pPreview->setInstanceChoices({}, -1);   // 20261111 ZJH 下拉收起
    m_pPreview->hideProfile();  // 20261102 ZJH 钉图 P4b：上一站的幅值曲线一并收起
    m_vecLastOutputs.clear();   // 20260927 ZJH ③ P3：上一站的通信记录不属于这一站
    // 20261004 ZJH 原来这里在换工位前说一句「运行尚未重建」并清掉标志。改了就生效之后标志说的是**整个运行**还按旧流程装着
    // （重装是全量的），换工位不改变这件事——不说、不清，留给「启动」/ 切回生产态去还
    // 20261025 ZJH P2-b：草稿里还有没进方案的改动就重载——栈里那几步对应的改动没了，撤它们会撤错：会话栈作废。
    // 评审 9：判据同 reloadStationForNewSolution（还没载过工位时 dirty() 恒为真，不算丢草稿），且要在换 m_strStation 之前判（draftChanged 认的是此刻这个工位）
    if (m_pUndoSession && !m_strStation.isEmpty() && draftChanged()) m_pUndoSession->clear(tr("编辑器里没应用的改动被丢掉了，之前的撤销记录已作废"));
    m_strStation = strStation;  // 20261031 ZJH 换成新工位
    m_strPreviewNode.clear();   // 新工位没有"当前节点"可言，预览先回到"全部节点叠加"
    // 20260909 ZJH U1-d Task 3：本地结果态一并清掉。画布上那份配色与预览里那一帧都是**上一个工位**（或本工位
    // 上一份拓扑）本地跑出来的，换工位之后一个字都不算数；不清的话 onFlushed 会因为 m_bLocalResult 为真而
    // 整条早退，新工位的实时记录永远画不上去，画布会一直停在灰色未跑态。下面 setFrozen(false) 顺带把预览
    // 从"看本地结果"的冻结态解开——那两件事本来就是同一个态的两半
    // 20260909 ZJH 修复轮 1（I3）：改走统一出口（顺带 ++Epoch 作废在途的那次本地运行——换了工位之后它的
    // 结果属于上一个工位，绝不能画到新画布上）。它内部的 clearBriefs 与下面那句重复，但 clearBrief 自带
    // 增量守卫（值没变直接走人），重复一次是 no-op，为此把出口拆成两个版本反而更容易漏
    leaveLocalResult();

    const vision::StationDef* pDef = m_solution.station(strStation);  // 20261031 ZJH 新工位在方案里的那一份
    // 20261010 ZJH Q1-13：装配工位的主干由拍照位置表生成、锁定（设计 §4）——这里的增删 / 改名 / 移动 / 停用一律拦下，只改参数。
    // 不拦的话改动会写进方案，下次装配核主干与生成器不一致就整工位拒装
    m_strStructLock = (pDef && vision::isAssemblyStation(*pDef))
                          ? tr("装配主干是锁定的：结构由拍照位置表生成，这里只能改参数（点阶段板上的卡片）")
                          : QString();
    // 20261011 ZJH Q2a-T11（设计 §6）：装配的位置工位 / 记录工位——图像源、定位节点与卡槽区节点加结构锁（删、改名、停用、删连进它们的线都拒；
    // 参数照改；卡槽在阶段板上挂 / 摘）。现场自己加的节点不受影响
    QStringList lstFixed;   // 20261011 ZJH 固定节点（图像源、定位节点）
    // 20261031 ZJH 装配的位置工位或记录工位：固定节点与卡槽区节点加结构锁
    if (pDef && assembly::assemblyPartStation(m_solution, strStation, &lstFixed)) {
        // 20261031 ZJH 画布按节点名问锁：返回空为不锁，否则为锁定原因
        m_pCanvas->setNodeLockFn([this, lstFixed](const QString& strNode) -> QString {
            const vision::FlowNode* pNode = m_model.flow().node(strNode);   // 20261011 ZJH 草稿里的这个节点
            if (!lstFixed.contains(strNode) && !(pNode && assembly::isSlotAreaNode(*pNode))) return QString();   // 20261011 ZJH 现场自己的：不锁
            // 20261031 ZJH 固定节点：说只能改参数，卡槽去阶段板上挂摘
            return tr("「%1」由装配生成（位置工位的图像源、定位节点与卡槽区）：这里只能改参数，卡槽在阶段板上挂 / 摘").arg(strNode);
        });
    } else {  // 20261031 ZJH 普通工位
        m_pCanvas->setNodeLockFn({});   // 20261011 ZJH 普通工位：不锁
    }
    // 20261031 ZJH 工位在方案里：按它载入草稿
    if (pDef) {
        m_model.load(pDef->flow, m_registry);  // 20261031 ZJH 草稿取方案里的流程
    } else {  // 20261031 ZJH 工位不在方案里
        // 20260907 ZJH 工位不存在（空方案 / 名字打错 / 从机工位）：载一份空流程，而不是把上一个工位的草稿
        // 留在画布上——留着就会出现"标题说工位B、画布画的是工位A"这种界面撒谎，是最难查的一类缺陷
        m_model.load(vision::Flow(), m_registry);
    }
    m_pCanvas->rebuildScene();    // 20261031 ZJH 画布按新草稿重建
    m_pCanvas->clearBriefs();     // 上一个工位的 OK/NG 配色一律作废，等本工位第一条记录到达再上色
    refreshSourcePage();          // 20261011 ZJH Q2b-T6：「图像源」页换成这个工位
    m_vecLastBriefs.clear();      // 20260914 ZJH M1-T7c：列表的结果列同样作废
    m_pTrialDisplay.reset();      // 20261102 ZJH P3-4：上一个工位的试跑检查项作废（上下限总表不拿它代替）
    m_vecTrialItems.clear();      // 20261112 ZJH 走查修复二评审：合并后的那份与缺值集合一并作废（重载 / 换工位后的单节点重跑不能合并上一份）
    m_setTrialNoValue.clear();    // 20261112 ZJH 同上
    m_setTrialStale.clear();      // 20261112 ZJH 复审 N3：同上
    m_bStaleFillInFlight = false; // 20261112 ZJH 复审 N3：换工位 / 重载：补跑记号作废
    m_strTrialStation.clear();    // 20261102 ZJH 不再属于任何工位
    m_bBriefsFromTrial = false;   // 20261104 ZJH P1 评审第 2 条：简报上面刚清空，不再是试跑的
    refreshFlowList();                      // 20261031 ZJH 流程清单按新草稿重排
    showPanelNode(strStation, QString());   // 20260930 ZJH 改走统一出口：框选条跟着清空
    // 20260909 ZJH U1-d Task 6：Task 4 在这里还有一句 m_pSetup->setTarget(strStation, QString())（换工位时把
    // 控制器的作用目标跟着清掉，顺带 cancelAll 收掉跨工位的会话）。控制器已不归编辑器持有，这一句删除——
    // 设置窗口是独立窗口，它此刻正在编辑哪个节点由用户自己决定，编辑器换工位不该替它把会话掐掉（20261111 ZJH S5 评审 S3：窗口已撤，这是 09-09 的历史说明）

    // 20260907 ZJH 预览条清空，三步顺序有讲究：① 先解冻——HalconView::showRecord 冻结时第一句就 return，
    // 不解冻的话下面两步都写不进去，画面会一直停在上一个工位那一帧（同 Ruling 14「切工位解冻」的理由：
    // 冻结是为了"把这一帧看仔细"，工位都换了，那一帧已经没有意义）；② showRecord(空记录, 空节点) 复位
    // 标题、检查项摘要与节点过滤；③ view()->clear() 才是真正丢掉帧与显示包并涂黑（终审 C2 的那一套，
    // 顺带把那一块相机池块还给池子）
    m_pPreview->setFrozen(false);
    m_pPreview->showRecord(RecordView(), QString());  // 20261031 ZJH 复位标题、摘要与节点过滤
    m_pPreview->view()->clear();                      // 20261031 ZJH 丢掉帧与显示包并涂黑
    m_bPreviewPinned = false;   // 20261021 ZJH Q17-P4：换了工位，钉的图一并作废
    // 20261102 ZJH 钉图 P1：定这个工位的调机图（① 本次调机里钉过的 → ② 图像源记下的 → ③ setupImageOf，③ 不写参数）并摆上大图——
    // 点进来就有图（用户 11-01「别人家点进去就有图」）；预览条那一排的芯片与换图按钮跟上
    m_mapSecondaryPins.clear();                       // 20261102 ZJH 上一个工位各钉各的缓存不留
    showPinOnPreview(ensurePinned(strStation));       // 20261102 ZJH 有调机图就摆上（没有就照旧黑着）
    refreshSetupBar();                                // 20261102 ZJH 芯片与按钮

    // 20260925 ZJH P3 复查 R7：「结果」页跟着清。画布重建时同名节点保持选中却不发 nodeSelected（屏蔽了信号），
    // showNodeIfApplied 不会被调，结果页就一直挂着上一站那个节点的输出与试跑值。上面已把预览节点清空，这里按它重画
    refreshResultView();
    // 20260926 ZJH P3 复查 R16：画布重建把同名节点**悄悄**重新选上（信号屏蔽，去重状态也写成了它），清单也跟着高亮，
    // 控制器这边却是「没选中」——属性面板空、预览「全部节点」，而用户再点那个节点也不发信号（选中没变），脱节一直持续。
    // R15 起完成时预览只按控制器的选中写，这个脱节在「换型后对高亮的节点按运行到此」时就露出来了。按画布此刻的选中补一次：
    // 方案刚载入，节点都已应用，面板照常打开；试跑值表上面已清空，结果页只列字段不带值
    const QString strSelected = m_pCanvas->selectedNode();
    if (!strSelected.isEmpty()) showNodeIfApplied(strSelected);  // 20261031 ZJH 画布还选着节点：按它补一次面板与预览
    refreshIncomingTriggers();   // 20261011 ZJH Q2d-T8：新工位被谁触发
    // 20261102 ZJH 钉图 P2（用户 11-02「还是不对每次都要运行」）：进工位不点任何按钮，在调机图上整条跑一遍（去抖 300 ms；到点再核：
    // 「改参自动运行」开着、调机画面露着、有调机图——生产态里换型重载不白跑，相机来源还没出图的也不跑）
    if (AppSettings::autoRunOnChange()) queueAutoRun(AutoRunKind::Full, QString());
}

// 20261031 ZJH 工具流程上标出：别的工位里哪些触发工位节点会触发本工位
void FlowEditController::refreshIncomingTriggers() {
    if (!m_pToolFlow) return;                   // 20261031 ZJH 没建工具流程视图：不标
    QVector<QPair<QString, QString>> vecFrom;   // 20261011 ZJH 别的工位里、启用的、目标是本工位的触发工位
    // 20261031 ZJH 逐个看别的工位
    for (const vision::StationDef& d : m_solution.stations) {
        if (d.strName == m_strStation) continue;  // 20261031 ZJH 本工位自己跳过
        // 20261031 ZJH 逐个看它的节点
        for (const vision::FlowNode& n : d.flow.nodes) {
            if (n.strType != QLatin1String("TriggerStation") || !n.bEnabled) continue;   // i18n: skip（类型名）
            // 20261031 ZJH 目标是本工位的就记下（工位名、节点名）
            if (n.params.value(QStringLiteral("target")).toString().trimmed() == m_strStation) vecFrom.push_back({d.strName, n.strName});
        }
    }
    m_pToolFlow->setIncomingTriggers(vecFrom);  // 20261031 ZJH 交给工具流程标出
}

// 20261031 ZJH 顶栏工位下拉换了工位：草稿没进方案时问三选一，换成了再通知宿主
void FlowEditController::onStationChanged(const QString& strStation) {
    if (strStation.isEmpty()) return;                // 下拉清空重建时的空串，不当一次切换
    if (strStation == m_strStation) return;          // 已经在这个工位（含 setCurrentStation 之后可能的回声），无事可做
    // 20261031 ZJH 还没载过工位：直接载，不问草稿
    if (m_strStation.isEmpty()) {
        // 20260907 ZJH 构造函数里 setStations 补发的第一条：此刻还没有任何草稿，m_model 仍是默认构造出来的
        // 空模型——它的 dirty() 比的是"空流程的 toJson()"与"空 QJsonObject 基线"，恒为真。若不在这里短路，
        // 窗口一构造就会弹一次"有未应用的拓扑改动"，而那显然是假的
        loadStation(strStation);
        return;  // 20261031 ZJH 载完即止
    }
    // 20260907 ZJH ROI 编辑期拒绝换工位。
    // 20260909 ZJH U1-d Task 6 修复轮 1（M2，注释订正）：原文写的是"下拉此刻本已被 enterRoiUi 经
    // EditorToolBar::setStationEnabled 禁用，走不到这里"——那是编辑器还自己进图上编辑时的事实，Task 6 之后
    // 编辑器一次都不进（会话全在独立的设置窗口里，那边没有工位下拉可禁），下拉在本窗口里**从不**被禁用（20261111 ZJH S5 评审 S3：窗口已撤；09-30 起本类又有就地会话，这一支仍是纯兜底）。
    // 这一支现在是**纯兜底**：roiEditing() 是本窗口这个 HalconView 自己的事实，正常路径下恒为假；将来若有
    // 别的代码路径开了编辑态，真换了工位画布与面板都会重载，正在编辑的那个 ROI 就提交无门了，故留着
    if (m_pPreview->view()->roiEditing()) {
        m_pToolBar->setCurrentStation(m_strStation);  // 20261031 ZJH 下拉退回原工位
        m_pToolBar->setHint(tr("正在图上编辑 ROI：请先点「确定」或「取消」，再切换工位"), true);  // 20261031 ZJH 顶栏红字说先收掉 ROI 编辑
        return;    // 20261031 ZJH 不换工位
    }
    flushSync();   // 20261004 ZJH 排着的改动先写进方案，写不进去才问
    // 20261031 ZJH 草稿没能进方案：问三选一
    if (draftChanged()) {
        const DraftChoice choice = askDraft();             // 20261031 ZJH 弹框问再试、丢弃还是取消
        // 20261031 ZJH 取消：不换
        if (choice == DraftChoice::Cancel) {
            m_pToolBar->setCurrentStation(m_strStation);   // 取消：把下拉退回原工位，界面不能停在一个没真正切过去的选项上
            return;  // 20261031 ZJH 不换工位
        }
        // 20261031 ZJH 再试一次却又写不进
        if (choice == DraftChoice::Apply && !applyTopology()) {
            m_pToolBar->setCurrentStation(m_strStation);   // 应用失败也留在原工位：草稿还在，用户可以改完再切
            return;  // 20261031 ZJH 不换工位
        }
    }
    loadStation(strStation);  // 20261031 ZJH 换过去
    // 20260930 ZJH P1b：真换过去了才告诉宿主（装载后 m_strStation 就是新工位；不是则说明没换成，不喊）
    if (m_strStation == strStation) emit stationSwitched(strStation);
}

// 20261031 ZJH 换型或重导入之后按新方案重载工位：作废调机图、重填工位下拉、再载工位。返回是否丢掉了草稿
bool FlowEditController::reloadStationForNewSolution(const QString& strStation) {
    m_mapLastExposed.clear();   // 20261015 ZJH Q13c-T4：上一个方案的开放结果值不属于新方案（同名的项会被误认）
    // 20261102 ZJH 钉图 P1：调机图记在配方里（配方 = 按尺寸的全量参数 + 模板，换型跟着换）——本次调机里钉的是旧配方的，作废，进工位时按新配方重定
    m_mapPinned.clear();
    m_mapSecondaryPins.clear();   // 20261102 ZJH 各钉各的缓存一并作废
    // 20260925 ZJH m_strStation 为空（还没载过）时 dirty() 恒为真，不能当成"丢了一份草稿"
    const bool bDroppedDraft = !m_strStation.isEmpty() && draftChanged();
    // 20261007 ZJH P1-收尾 B7：方案换过，工位表可能整批变了（导入新增位置工位、换型换了一套）——下拉先按新方案重填，
    // 否则下面 setCurrentStation 在下拉里找不到新工位、静默不动，下拉停在旧工位上（B7 的现象）
    refreshStationList();                                                                           // 20261007 ZJH B7：工位表按方案现算
    if (strStation.isEmpty()) {   // 20261015 ZJH 新方案里没有要开的工位
        refreshExposePage();      // 20261015 ZJH Q13c 评审 A-Q4：页面不留旧方案的可改行（清空的最近值一并生效）
        return bDroppedDraft;  // 20261015 ZJH 照旧告诉调用方有没有丢掉草稿
    }
    m_pToolBar->setCurrentStation(strStation);   // 内部挡住 stationChanged，不会被当成用户切工位
    loadStation(strStation);                     // 从（已换过的）方案重读：旧草稿与旧撤销栈一并作废
    return bDroppedDraft;                        // 20261031 ZJH 告诉调用方有没有丢掉草稿
}

// 20261031 ZJH 换型或导入之前收尾：同步一次，还对不上就问草稿三选一。返回能否换型
bool FlowEditController::settleDraftBeforeRecipeSwitch() {
    // 20260925 ZJH m_strStation 为空时不问：此刻 m_model 是默认构造的空模型，dirty() 恒为真
    //（与 openStation 里那一支同一个理由），不挡的话会弹一句主语是空串的「工位「」有未应用的拓扑改动」
    if (m_strStation.isEmpty()) return true;
    flushSync();   // 20261004 ZJH 排着的改动先写进旧配方的方案（换型前存盘时一并存下），写不进去才问
    if (!draftChanged()) return true;  // 20261031 ZJH 同步之后已一致：放行
    const DraftChoice choice = askDraft();  // 20261031 ZJH 弹框问
    if (choice == DraftChoice::Cancel) return false;                 // 我还没改完：不换型
    if (choice == DraftChoice::Apply) return applyTopology();        // 应用失败的原因 applyTopology 已经摆出来了
    loadStation(m_strStation);                                       // 丢弃：退回已应用的那一份
    return true;  // 20261031 ZJH 丢弃之后放行
}

// 20261031 ZJH 弹三选一框：再试一次、丢弃、取消
FlowEditController::DraftChoice FlowEditController::askDraft() {
    // 20260907 ZJH 三键而不是"是/否"：这里有三种真实意图（提交上去、扔掉重来、我还没改完），两键会逼用户
    // 把"取消"当成"丢弃"用。默认键给「应用」（最常见也最无损），Esc 给「取消」（误触的安全出口），
    // 「丢弃」挂 DestructiveRole——它是唯一会真的弄丢用户工作的选项，交给样式把它摆在该在的位置
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("Quartz"));  // 20261031 ZJH 窗口标题
    box.setIcon(QMessageBox::Question);            // 20261031 ZJH 问号图标
    // 20261004 ZJH 改了就生效之后，走到这里只剩一种情形：画布上的改动没能写进方案（校验不过 / 身份不够，原因在顶栏）
    box.setText(tr("工位「%1」画布上有改动没能生效（原因见编辑区顶栏）。").arg(m_strStation));
    // 20261031 ZJH 补充说明三个按钮各做什么
    box.setInformativeText(tr("再试一次 = 重新写进方案；丢弃 = 退回方案里现在那一份；取消 = 留在这里继续改。"));
    QPushButton* pApply   = box.addButton(tr("再试一次"), QMessageBox::AcceptRole);  // 20261031 ZJH 「再试一次」：重新写进方案
    QPushButton* pDiscard = box.addButton(tr("丢弃"), QMessageBox::DestructiveRole);  // 20261031 ZJH 「丢弃」：退回方案里那一份
    setButtonTone(pDiscard, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：丢弃改动（唯一会真弄丢工作的选项）不可轻点——红描边红字（悬停红底白字）
    QPushButton* pCancel  = box.addButton(tr("取消"), QMessageBox::RejectRole);       // 20261031 ZJH 「取消」：留在这里继续改
    box.setDefaultButton(pApply);                  // 20261031 ZJH 回车给「再试一次」
    box.setEscapeButton(pCancel);                  // 20261031 ZJH Esc 给「取消」
    box.exec();                   // 20261031 ZJH 模态等用户选
    if (box.clickedButton() == pApply)   return DraftChoice::Apply;  // 20261031 ZJH 选了再试一次
    if (box.clickedButton() == pDiscard) return DraftChoice::Discard;  // 20261031 ZJH 选了丢弃
    return DraftChoice::Cancel;   // 点了取消、按了 Esc、或直接关掉对话框：一律当"什么都别做"
}

// 20261031 ZJH 画布选中变了：面板、预览跟上，工作区换成这个工具
void FlowEditController::onNodeSelected(const QString& strNode) {
    // 20261101 ZJH P1-3：换了节点（取消选中也算）：挂着的「试跑后框选」作废；同一个节点被重选不算（草稿名与方案名都认）
    if (m_pendingDraw.bActive && strNode != m_pendingDraw.strNode && m_model.liveNameOf(strNode) != m_pendingDraw.strNode) m_pendingDraw = PendingDraw();
    showNodeIfApplied(strNode);  // 20261031 ZJH 面板与预览按这个节点
    refreshWorkspace();   // 20261011 ZJH Q2b-T5：工作区换成这个工具（「样本」页在里面跟上）
    ensureViewedInstanceImages();   // 20261111 ZJH S4b：逐个检测区里的工具、正看的那一个这一轮没有它的图（上一轮只单跑过别的个）：安静地只跑它补上
    // 20261102 ZJH 钉图 P2（用户 11-02「点进去就要有结果」）：这张调机图上还没有它这一轮的结果（没跑到它，或之后改过它或它的上游）——
    // 自动跑到它一次（去抖；不换选中、通信只拦截、安静）；已有结果的不重跑
    maybeRunSelected();
}

int FlowEditController::instanceImageCountForTest() const {
    int nCount = 0;   // 20261111 ZJH 有图的个数
    for (const QHash<QString, HalconCpp::HImage>& mapInst : m_vecInstImages) nCount += mapInst.isEmpty() ? 0 : 1;   // 20261111 ZJH 逐个数
    return nCount;
}

// 20261111 ZJH S4b：选中的工具在不在逐个检测区里（见头文件）
void FlowEditController::updateInstanceSource() {
    QString strRegion;   // 20261111 ZJH 选中的工具所在区的源名（空 = 不在区里 / 没选中）
    if (!m_strPreviewNode.isEmpty()) {   // 20261111 ZJH 有选中的工具才认
        const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261111 ZJH 方案里的当前工位
        const vision::Flow flow = pDef ? m_model.flowForApply(pDef->flow) : m_model.flow();   // 20261111 ZJH 试跑跑的那一份（草稿拓扑 + 方案参数）：区按它认，与引擎同一个口径
        outsideViewFields(flow, m_registry, m_strPreviewNode, &strRegion);   // 20261111 ZJH 只认合法的区（区有错时引擎不展开，字段仍是单值）
    }
    // 20261111 ZJH 换了工具 / 区的源变了：「看第几个」重来（同窗口换目标时清）；同一个工具被重选不清（用户的选择留着）
    if (m_strInstNode != m_strPreviewNode || m_strInstSource != strRegion) {
        m_strInstNode = m_strPreviewNode;   // 20261111 ZJH 状态改为属于这个工具
        m_nInstViewed = -1;                 // 20261111 ZJH 还没有正看的
        m_bInstPicked = false;              // 20261111 ZJH 用户还没在这个工具上亲手选过
        m_lstInstOks.clear();               // 20261111 ZJH 各个的结论清空
        m_bInstCavity = false;              // 20261111 ZJH 穴位模式重判
    }
    m_strInstSource = strRegion;   // 20261111 ZJH 记下区的源
}

// 20261111 ZJH S4b：按留着 / 刚回来的一轮摆「看第几个」下拉（见头文件；口径同窗口 refreshInstanceChoices）
void FlowEditController::refreshInstanceChoices(const LocalRunResult* pResult) {
    // 20261111 ZJH 不在区里、或换选中时没有可看的本地结果：收起
    if (m_strInstSource.isEmpty() || (!pResult && !m_bLocalResult)) {
        m_nInstViewed = -1;   // 20261111 ZJH 没有正看的
        m_lstInstOks.clear();   // 20261111 ZJH 结论清空
        m_bInstCavity = false;  // 20261111 ZJH 不是穴位模式
        m_pPreview->setInstanceChoices({}, -1);   // 20261111 ZJH 下拉收起
        return;   // 20261111 ZJH 到此为止
    }
    // 20261111 ZJH 源这一轮找到几个 = 源的 rows 长度（与引擎展开同一判据）；单跑时源沿用上一轮，表里仍是那一轮的
    const int nCount = static_cast<int>(m_mapLastScalars.value(m_strInstSource + QStringLiteral(".rows")).size());
    // 20261111 ZJH 本工具各个的结论（只跑第 k 个的那一轮里，除第 k 位外都是无效占位）
    const QVariantList lstOks = m_mapLastScalars.value(m_strPreviewNode + QLatin1Char('.') + QLatin1String(abi::kFieldOks));
    // 20261111 ZJH 源出了 cavityFilled = 固定穴位模式——选项写「看 3 号穴」、空穴标「· 空」、缺省不落在空穴上
    const QVariantList lstFilled = m_mapLastScalars.value(m_strInstSource + QLatin1Char('.') + QLatin1String(abi::kFieldCavityFilled));
    m_bInstCavity = !lstFilled.isEmpty();   // 20261111 ZJH 固定穴位模式
    const int nOnly = pResult ? pResult->report.nOnlyInstance : -1;   // 20261111 ZJH 这一轮只跑了第几个（-1 = 整条跑 / 没有这一轮）
    if (pResult && nOnly < 0) {
        // 20261111 ZJH 整条跑回来：整份结论换成这一轮的，缺省看第一个不合格的（用户亲手选的还在就照旧；个数变少越界了退回缺省）
        m_lstInstOks = lstOks;   // 20261111 ZJH 整份换
        m_nInstViewed = instanceChoiceDefault(nCount, lstOks, m_bInstPicked ? m_nInstViewed : -1, lstFilled);   // 20261111 ZJH 缺省 = 第一个不合格的
    } else {
        // 20261111 ZJH S4 评审 I1 / I2 / S10：只跑了一个、或换选中后没有新结果——不用「只跑一个」那一轮的无效占位冲掉各个的结论，也不改用户此刻选的那个：
        //   · 只跑了第 k 个、且就是选中的这个工具：只更新第 k 位的结论（别的位沿用）；在途期间用户又选了别的个，正看的保持用户后选的（补跑跑的也是它）
        //   · 只跑的是别的工具（在途期间换了选中）：这个工具的状态不动
        //   · 同一个工具重选：结论与正看的保留，只做越界检查；刚换工具（状态是空的）才按表里的重算缺省
        if (m_lstInstOks.size() != nCount) m_lstInstOks = lstOks;   // 20261111 ZJH 个数对不上（刚换工具 / 换了图）：旧的不能用，按表里的
        if (pResult && nOnly >= 0 && nOnly < nCount && pResult->strRanOnly == m_strPreviewNode && nOnly < lstOks.size()) m_lstInstOks[nOnly] = lstOks.at(nOnly);   // 20261111 ZJH 只改这一位的结论
        if (m_nInstViewed < 0 || m_nInstViewed >= nCount) m_nInstViewed = instanceChoiceDefault(nCount, m_lstInstOks, -1, lstFilled);   // 20261111 ZJH 没有 / 越界：退回缺省
    }
    m_pPreview->setInstanceChoices(instanceChoiceLabels(nCount, m_lstInstOks, m_bInstCavity, lstFilled), m_nInstViewed);   // 20261111 ZJH 下拉按这一轮重摆并选中正看的那个
}

// 20261111 ZJH S4 评审 I5：各个的图只留正看的那一个（20 MP × 24 穴的整组图常驻要 ~480 MB）；别的个换到它时由 ensureViewedInstanceImages / 选一下下拉补跑
void FlowEditController::trimInstanceImages() {
    m_bInstHasImages = false;   // 20261111 ZJH 先记这一轮有没有出图
    for (const QHash<QString, HalconCpp::HImage>& mapInst : m_vecInstImages) m_bInstHasImages = m_bInstHasImages || !mapInst.isEmpty();
    for (int i = 0; i < m_vecInstImages.size(); ++i) {   // 20261111 ZJH 只留正看的那一个
        if (i != m_nInstViewed) m_vecInstImages[i].clear();   // 20261111 ZJH 别的个的图扔掉（只拷句柄，释放引用计数）
    }
}

// 20261111 ZJH S4b：把正看那一个的逐个图叠进 m_mapLastImages
void FlowEditController::applyViewedInstanceImages() {
    // 20261111 ZJH 先摘掉各个共有的图键：上一个的图不能留着（换了正看的那一个、或这一个没出某张图）
    for (const QHash<QString, HalconCpp::HImage>& mapInst : m_vecInstImages) {
        for (auto it = mapInst.cbegin(); it != mapInst.cend(); ++it) m_mapLastImages.remove(it.key());   // 20261111 ZJH 摘掉这个键
    }
    // 20261111 ZJH 不在区里 / 没有正看的 / 正看的越出这一轮的个数：不叠
    if (m_strInstSource.isEmpty() || m_nInstViewed < 0 || m_nInstViewed >= m_vecInstImages.size()) return;
    const QHash<QString, HalconCpp::HImage>& mapViewed = m_vecInstImages[m_nInstViewed];   // 20261111 ZJH 正看那一个的全部图
    for (auto it = mapViewed.cbegin(); it != mapViewed.cend(); ++it) m_mapLastImages.insert(it.key(), it.value());   // 20261111 ZJH 只拷句柄
}

// 20261111 ZJH S4b：换选中后正看的那一个没有图——「改了就跑」开着就安静地只跑它补上
void FlowEditController::ensureViewedInstanceImages() {
    if (m_strInstSource.isEmpty() || m_nInstViewed < 0 || !m_bLocalResult) return;   // 20261111 ZJH 不在区里 / 没有正看的 / 没有本地结果
    // 20261111 ZJH 正看的那一个已经有图：够了
    if (m_nInstViewed < m_vecInstImages.size() && !m_vecInstImages[m_nInstViewed].isEmpty()) return;
    if (!m_bInstHasImages) return;   // 20261111 ZJH S4 评审 I5：这一轮谁都没出图（说明这个工具不出图）：不为它白跑
    if (m_bOverrideShown || !setupScreenWidget()) return;   // 20261111 ZJH S4 评审 S9：大图上摆着图集那张的结果 / 调机画面没露着：不自动换图重算（同 maybeRunSelected）
    if (!AppSettings::autoRunOnChange() || !autoRunReady() || m_pLocalRunner->busy()) return;   // 20261111 ZJH 开关关着 / 没有调机图 / 正忙：照旧手点（选一下下拉也会跑）
    runLocal(m_strPreviewNode, m_strPreviewNode, false, TrialOrigin::Auto, QString(), true);   // 20261111 ZJH 安静地只跑选中的这个工具（nOnlyInstance = 正看的那一个）
}

// 20261111 ZJH S4b：用户在「看第几个」里选了一个——记下并只跑那一个（窗口 onInstanceChosen）
void FlowEditController::onInstanceChosen(int nInst) {
    if (m_strInstSource.isEmpty() || nInst < 0 || m_strPreviewNode.isEmpty()) return;   // 20261111 ZJH 不在区里 / 没选：什么都不做
    m_nInstViewed = nInst;   // 20261111 ZJH 记下正看第几个
    m_bInstPicked = true;    // 20261111 ZJH 用户的意图：之后整条跑回来也还看它（instanceChoiceDefault 照旧）
    // 20261111 ZJH 只跑这一个看它。上游没结果 / 拓扑变了时执行器自己退回运行到此（全跑），回来照样停在它上面；结论前接「看 #3；」
    runLocal(m_strPreviewNode, m_strPreviewNode, false, TrialOrigin::Auto, tr("看 %1；").arg(abi::instanceTagText(nInst, m_bInstCavity)));
}

// 20261031 ZJH 选中节点：预览与结果页跟上；节点已在方案里就让面板显示它，刚拖进来的先同步再找
void FlowEditController::showNodeIfApplied(const QString& strNode) {
    // 20260907 ZJH 预览节点先定下来：无论这个节点应用没应用，下一条记录到达时预览都按它过滤叠加
    // （空串 = 全部节点）。属性面板则要看它在不在**已应用**的方案里——PropertyPanel 读的是 Solution，
    // 草稿里刚拖进来还没应用的节点在 Solution 里根本不存在，面板只会显示一张空表，用户会以为"这个算子
    // 没有参数"。宁可明说一句"先点应用"
    // 20260909 ZJH U1-d Task 6：本方法原有三处 m_pSetup->setTarget(...)（与面板逐句同步控制器的作用目标）
    // 一并删除，理由同 loadStation 那处——控制器已不归编辑器持有。面板的 station()/node() 现在是"该给设置
    // 窗口哪个节点"的唯一来源（onPropButton 与 roiEditRequested 两处 emit 都从它取）
    m_strPreviewNode = strNode;
    refreshSetupBar();     // 20261111 ZJH 多图像源：调机图小签与换图动作跟着选中节点所属那一路走（第一路 / 单图像源照旧）
    // 20261111 ZJH S4b：换了选中的工具：「看第几个」重来（在不在逐个检测区里、个数与结论按留着的那一轮重算、缺省看第一个不合格的、把那一个的图叠上）
    updateInstanceSource();            // 20261111 ZJH 换了工具就清状态、重认区
    refreshInstanceChoices(nullptr);   // 20261111 ZJH 下拉按留着的那一轮重摆
    applyViewedInstanceImages();       // 20261111 ZJH 正看的那一个的图叠上（输入 / 输出切换看的就是它）
    refreshResultView();   // 20260925 ZJH B2：「结果」页跟着选中走（草稿里刚拖进来的节点也列得出它会产出什么）
    refreshProfileChart(); // 20261102 ZJH 钉图 P4b：大图下面的幅值曲线跟着选中走（上一轮有它的剖面就露，没有就收）
    // 20260926 ZJH B5 后半：换了节点从底图看起——「输出」对不同节点是不同的东西；图留着（同一轮试跑，不必重跑）
    m_nViewWanted = 0;
    m_strOutputWanted.clear();  // 20261031 ZJH 输出页签也回到缺省
    // 20260926 ZJH P3 复查 R12：标题与叠加过滤也跟着换（见 PreviewStrip::setNode）。ROI 编辑期不碰画面（兜底）
    if (!m_pPreview->view()->roiEditing()) m_pPreview->setNode(strNode);
    applyImageView();           // 20261031 ZJH 按想看的那张摆画面
    // 20261031 ZJH 取消选中或多选
    if (strNode.isEmpty()) {
        showPanelNode(m_strStation, QString());   // 取消选中或变成多选：面板清空（20260930 ZJH 走统一出口，框选条跟着清）
        return;                 // 20261031 ZJH 面板已清空
    }
    const vision::StationDef* pDef = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位在方案里的那一份
    // 20260925 ZJH P3 复查 R7：草稿名先换成**方案名**再去方案里找。按草稿名找，「卡尺」改名「左卡尺」之后新拖进来的
    // 那个「卡尺」会打开并改写方案里的老卡尺；选中「左卡尺」反倒提示「尚未应用」。空串 = 方案里没有它（新节点）
    // 20260926 ZJH D1-P2：改走 liveTargetOf，多核一道类型——同名删掉重拖成别的算子时，方案里那个是旧类型的另一个节点，
    // 原先面板会打开它（显示、改写旧类型的参数）。与双击卡片就地做模板（原为打开设置窗口，S5 窗口已撤）同一口径
    QString strLive = pDef ? m_model.liveTargetOf(strNode, pDef->flow, nullptr) : QString();
    // 20261031 ZJH 草稿里有、方案里还没有：刚拖进来的
    if (strLive.isEmpty() && m_model.flow().node(strNode)) {
        // 20261004 ZJH 改了就生效（用户 10-04「拖到节点图后直接可以编辑」）：刚拖进来的节点，同步还排在事件队列里——
        // 当场写进方案再找。原来这里提示「先点应用到运行再改参数」，那个按钮已经删了
        flushSync();
        pDef = m_solution.station(m_strStation);  // 20261031 ZJH 同步过后重取工位
        strLive = pDef ? m_model.liveTargetOf(strNode, pDef->flow, nullptr) : QString();  // 20261031 ZJH 再换一次方案名
    }
    // 20261031 ZJH 方案里找到了：面板显示它
    if (!strLive.isEmpty()) {
        showPanelNode(m_strStation, strLive);   // 20260930 ZJH 走统一出口：框选条换成这个节点的区域参数
        return;  // 20261031 ZJH 已显示
    }
    // 同步也没能写进去（校验不过 / 身份不够）：面板空着，原因 applyTopology 已经写在顶栏，这里不再盖一句
    showPanelNode(m_strStation, QString());
}

// ============================================================================
// 试跑 / 保存（简报 Step 3；「应用到运行」20261004 已删，改了就生效，见下一节）
// ============================================================================

// ============================================================================
// 20261004 ZJH 改了就生效（用户 10-04「添加节点后要应用到运行才能改参数，改成拖到节点图后直接可以编辑，
// 其他家都是这么做的，删除应用到运行按钮」）。
//
// 原来这里是「应用到运行」：草稿与方案两段式，新节点在点按钮之前不进方案，属性面板显示不了、框选 / 训练都做不了；
// 点一下 = 替换方案 + 停全部工位重装再启动。现在拆成两件互不相干的事：
//   ① 画布写进方案（applyTopology）：画布每次编辑之后排一次（scheduleSync，同一轮事件里的几次改动合成一次），
//      只挪位置写坐标（不记审计），结构变了整份替换（记审计、刷新属性面板）——新节点当场能改参数、框选、训练；
//   ② 运行跟上（rebuildRuntime）：很重（停全部工位、整方案重装、相机重开、模型重载），所以不跟着每次编辑做——
//      产线停着：等「启动」时先重装再启动（flushRuntimeBeforeStart，组合根的启动回调调它）；
//      产线在跑：停手 1.5 s 后自动重装并接着跑（scheduleRuntimeFollow → m_pRebuildTimer），连续几次编辑只重装一次；
//      切回生产态时还欠着、产线又在跑：当场重装（settleRuntimeOnLeave）。
// 「应用前引用体检确认框」随按钮一起删：编辑都直接生效了，每一步弹框没有意义；新引入的引用错误照旧写日志、
// 顶栏红字点名，卡片右下角红标常驻
// ============================================================================

QVector<vision::RefIssue> FlowEditController::newApplyRefErrors(const vision::StationDef* pLiveDef, const vision::Flow& flowToApply) const {
    // 方案现行流程里本来就有的错误不算（原有的每挪一次卡片都问，用户很快会无脑点「是」）——换成草稿名再比。
    // 20260927 ZJH ② 复查 C2/C8：比的是「之前就是错误」，之前只是提示（持有者停用）的升成错误算新引入
    // 20260927 ZJH ② 复查 R3：换名改成「整份流程按改名映射改写后再体检」（newRefErrorsAgainstLive）——原先只换持有者 / 目标两个名字，
    // 出问题那一项的原文还是方案名，给本就写坏的项所在节点改名后老问题被当成新问题
    if (!pLiveDef) return vision::newRefErrors({}, vision::checkNodeRefs(flowToApply, m_registry));   // 方案里没有这个工位：全算新的
    vision::NodeNameMap mapLiveToCur;   // 方案名 → 草稿名（只收改过名的）
    // 20261031 ZJH 收齐改过名的节点：方案名到草稿名
    for (const vision::FlowNode& node : pLiveDef->flow.nodes) {
        const QString strCur = m_model.curNameOf(node.strName);  // 20261031 ZJH 这个节点在草稿里的名字
        if (strCur != node.strName) mapLiveToCur.insert(node.strName, strCur);  // 20261031 ZJH 改过名才记
    }
    // 20261031 ZJH 整份流程按改名映射改写后比，只留新引入的错误
    return vision::newRefErrorsAgainstLive(pLiveDef->flow, mapLiveToCur, flowToApply, m_registry);
}

// 20261031 ZJH 流程清单与工具流程重摆（可带这一轮的结论），工作区跟上
void FlowEditController::refreshFlowList(const QVector<vision::NodeBrief>* pBriefs) {
    if (pBriefs) m_vecLastBriefs = *pBriefs;  // 20261031 ZJH 带了结论就换成它
    m_pFlowList->setRows(flowListRows(m_model.flow(), m_vecLastBriefs));  // 20261031 ZJH 清单按草稿与结论重排行
    m_pFlowList->setCurrentNode(m_pCanvas->selectedNode());               // 20261031 ZJH 清单当前行跟画布选中
    // 20261011 ZJH Q2b-T4：工具流程视图同一时机跟上（流程按有效值画：连线分类要看方案里的参数）
    if (m_pToolFlow) {
        m_pToolFlow->setFlow(m_model.effectiveFlow());                    // 20261031 ZJH 工具流程按有效值画
        m_pToolFlow->setBriefs(m_vecLastBriefs, !m_vecLastBriefs.isEmpty());  // 20261031 ZJH 工具流程更新结论角标
        m_pToolFlow->setSelectedNode(m_pCanvas->selectedNode());              // 20261031 ZJH 工具流程选中跟画布
    }
    refreshWorkspace();   // 20261011 ZJH Q2b-T5：工作区同一时机跟上
}

// 20261031 ZJH 图像源页重摆：工位、相机、触发说明，以及相机区的模型与权限
void FlowEditController::refreshSourcePage() {
    // 20261104 ZJH P3a：说明一行（在参数面板里）与卡片（在工作区里）各自可能已随宿主没了——两样都没了才不摆；各自判空
    if (!m_pSourcePage && !m_pSourceCams) return;
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261011 ZJH 当前工位
    // 20261031 ZJH 没有当前工位
    if (!pDef) {
        if (m_pSourcePage) m_pSourcePage->setText(tr("没有打开工位"));     // 20261031 ZJH 说没有打开工位
        if (m_pSourceTip) m_pSourceTip->setTip(QString());              // 20261103 ZJH S1a：没有全文可看（ⓘ 空着不摆）
        if (m_pSourceCams) m_pSourceCams->setModel(SourceCameraPanel::Model(), m_solution, m_srcHooks);   // 20261026 ZJH P2-c3：相机区清空
        m_strSourceSig = sourcePageSignature();   // 20261026 ZJH 记下这一份
        return;           // 20261031 ZJH 不往下摆
    }
    QString strTrigger;   // 20261011 ZJH 触发方式（界面语言）
    // 20261031 ZJH 触发方式按界面语言说
    switch (pDef->trigger) {
    case vision::TriggerMode::Continuous: strTrigger = tr("连续采集"); break;  // 20261031 ZJH 连续采集
    case vision::TriggerMode::Hardware: strTrigger = tr("硬触发"); break;     // 20261031 ZJH 硬触发
    case vision::TriggerMode::Software: strTrigger = tr("软触发"); break;     // 20261031 ZJH 软触发
    case vision::TriggerMode::Comm: strTrigger = tr("通讯触发"); break;        // 20261031 ZJH 通讯触发
    case vision::TriggerMode::Io: strTrigger = tr("IO 触发"); break;       // 20261031 ZJH IO 触发
    case vision::TriggerMode::HwSync: strTrigger = tr("硬触发同步"); break;   // 20261013 ZJH Q10a-T4
    }
    QStringList lst;   // 20261011 ZJH 逐行
    lst << tr("工位：%1").arg(pDef->strName);  // 20261031 ZJH 工位名
    // 20261031 ZJH 相机列表，没绑就说没绑
    lst << tr("相机：%1").arg(pDef->lstCameras.isEmpty() ? tr("（没绑相机）") : pDef->lstCameras.join(tr("、")));
    lst << tr("触发：%1").arg(strTrigger);     // 20261031 ZJH 触发方式
    lst << tr("等帧超时：%1 毫秒").arg(pDef->nTriggerTimeoutMs);  // 20261031 ZJH 等帧超时
    // 20261014 ZJH Q10a 评审 B-M6：硬触发同步带上同步线，并说在装配向导里改
    if (pDef->trigger == vision::TriggerMode::HwSync) {
        // 20261031 ZJH 同步线的 IO 设备、输出口与脉宽
        lst << tr("同步线：IO 设备 %1 · 输出 %2 · 脉宽 %3 毫秒").arg(pDef->strSyncDevice).arg(pDef->nSyncLine).arg(pDef->nSyncPulseMs);
    }
    lst << QString();  // 20261031 ZJH 空一行，下面是去哪改
    // 20261026 ZJH P2-c3：曝光、增益就在下面改了——说明只指向还得去设备窗口改的那几样
    // 20261103 ZJH 加 / 移除相机、图像源读哪台也在下面改了（用户 11-03 单工位 4 相机）——设备窗口只剩触发、超时与接真相机
    // 20261103 ZJH U5：触发也在下面改了——设备页只剩超时、边沿、IO 与接真相机
    // 20261104 ZJH P3a：相机、曝光、增益、触发在中间工具面板图上方的卡片上改；等帧超时、图像源读哪台在右栏参数行改
    lst << (pDef->trigger == vision::TriggerMode::HwSync ? tr("硬触发同步在装配向导「相机同步」里改；边沿与接真相机在顶栏「设备」里改；曝光、增益、加 / 移除相机在中间图上方的卡片上改，等帧超时、图像源读哪台在右栏改（改了就生效）")
                                                         : tr("边沿、延时、IO 触发与接真相机在顶栏「设备」里改；触发、曝光、增益、加 / 移除相机在中间图上方的卡片上改，等帧超时、图像源读哪台在右栏改（改了就生效）"));
    // 20261103 ZJH S1a：右栏里只露一行摘要；逐行全文放进 ⓘ 的悬停。20261104 ZJH P3a：等帧超时成了下面的参数行，摘要只写工位、说相机在哪改
    // 20261104 ZJH P1 评审第 7 条：工位名是人起的（可能带「%1」）——单参 arg
    if (m_pSourcePage) m_pSourcePage->setText(tr("工位 %1 · 相机与触发在中间的卡片上改").arg(pDef->strName));
    if (m_pSourceTip) m_pSourceTip->setTip(lst.join(QLatin1Char('\n')));             // 20261031 ZJH 逐行拼成说明文字（20261103 ZJH S1a：进 ⓘ）
    if (!m_pSourceCams) {   // 20261104 ZJH P3a：卡片随宿主没了（宿主先于编辑器销毁）：只记签名、不摆
        m_strSourceSig = sourcePageSignature();   // 20261104 ZJH 记下这一份
        return;                                   // 20261104 ZJH 不往下摆
    }
    SourceCameraPanel::Model model;   // 20261026 ZJH 相机区这一份
    model.strStation = pDef->strName;                               // 20261026 ZJH 工位
    model.lstCameras = vision::stationTriggerCameras(*pDef);        // 20261026 ZJH 一次触发要拍的相机（文件来源为空）
    // 20261026 ZJH 流程里的图像源（拓扑按草稿、参数按方案：撤销改回的「相机」立刻看得见）
    for (const vision::FlowNode& n : m_model.effectiveFlow().nodes) {
        if (n.strType != QLatin1String("ImageSource")) continue;   // 20261026 ZJH 只要图像源
        const QString strSrc = n.params.value(QStringLiteral("source")).toString();   // 20261026 ZJH 来源（缺键 = 相机）
        // 20261026 ZJH 评审 I6：与 frameSourceOf 同一条——只有 file / folder 不读相机，别的（含拼错的）都当相机
        if (strSrc == QLatin1String("file") || strSrc == QLatin1String("folder")) continue;
        model.vecSources.push_back(qMakePair(n.strName, n.params.value(QStringLiteral("camera")).toString().trimmed()));   // 20261026 ZJH 名字、读哪台（「移除」看有没有人在读）
    }
    model.dMmPerPixel = m_srcHooks.fnMmPerPixel ? m_srcHooks.fnMmPerPixel(pDef->strName, QString()) : 0.0;   // 20261026 ZJH 工位标定的像素当量（20261111 ZJH P4：主相机那一份）
    model.strCalibNote = m_srcHooks.fnCalibNote ? m_srcHooks.fnCalibNote(pDef->strName, QString()) : QString();   // 20261111 ZJH 两层共存：标定的状态说明
    model.bCalibConfigured = !pDef->strCalibration.isEmpty();                                   // 20261026 ZJH 配了标定文件
    // 20261111 ZJH P4（每台相机各自一份标定）：每台相机各取各的（像素当量、状态说明、配没配文件）
    for (const QString& strCam : model.lstCameras) {
        SourceCameraPanel::Model::CamCalib cc;   // 20261111 ZJH 这台相机的
        cc.dMmPerPixel = m_srcHooks.fnMmPerPixel ? m_srcHooks.fnMmPerPixel(pDef->strName, strCam) : 0.0;
        cc.strNote = m_srcHooks.fnCalibNote ? m_srcHooks.fnCalibNote(pDef->strName, strCam) : QString();
        cc.bConfigured = !pDef->calibrationOf(strCam).isEmpty();
        model.mapCamCalib.insert(strCam, cc);
    }
    const bool bSetup = AppMode::instance().mode() == AppMode::Mode::Setup;                     // 20261026 ZJH 评审 I7：调机态才改（同设备窗口、标定入口）
    model.bEditCamera = bSetup && PermGuard::instance().can(Capability::EditDevice);           // 20261026 ZJH 改相机要「设备设置」
    model.bCanCalib = bSetup && PermGuard::instance().can(Capability::Calibrate);              // 20261026 ZJH 评审 I5：去标定要「标定」
    model.strNoCamerasWhy = stationCamerasNoEditWhy();                                          // 20261103 ZJH 能不能改相机表（不能的原因）
    model.bEditCameras = model.strNoCamerasWhy.isEmpty();                                       // 20261103 ZJH 能改
    model.eTrigger = pDef->trigger;                                                             // 20261103 ZJH U5：此刻的触发
    model.strNoTriggerWhy = stationTriggerNoEditWhy();                                          // 20261103 ZJH 能不能改触发（不能的原因）
    model.bEditTrigger = model.strNoTriggerWhy.isEmpty();                                       // 20261103 ZJH 能改
    // 20261104 ZJH P3a：选中的图像源——来源 / 图片路径 / 转灰度三张卡的那几格（检测排法的工作区模型那一份）、它读哪台、来源灰不灰相机卡
    model.vecTabs = sourceNodeTabs(&model.strNode);
    model.bScopeTags = vision::isRecipeLayered(m_solution);   // 20261104 ZJH 分层方案才标小标（同工作区）
    if (!model.strNode.isEmpty()) {   // 20261104 ZJH 选中了图像源
        const vision::Flow flowEff = m_model.effectiveFlow();                 // 20261104 ZJH 有效流程（草稿拓扑 + 方案参数）
        const vision::FlowNode* pNode = flowEff.node(model.strNode);         // 20261104 ZJH 它
        model.strSource = pNode ? pNode->params.value(QStringLiteral("source")).toString() : QString();   // 20261104 ZJH 来源（缺键 = 相机）
        const QString strCam = pNode ? pNode->params.value(QStringLiteral("camera")).toString().trimmed() : QString();   // 20261104 ZJH 它的「相机」参数
        model.strReadCamera = strCam.isEmpty() ? model.lstCameras.value(0) : strCam;   // 20261104 ZJH 空 = 工位第一台
        for (const WsParamTab& t : model.vecTabs) {   // 20261104 ZJH 三格各自能不能开放（同工作区页签的判定）
            if (t.strExposed.isEmpty()) model.mapExposeWhy.insert(t.strKey, wsExposeRefusal(flowEff, &m_registry, model.strNode, t.strKey, true));
        }
        // 20261104 ZJH P3 评审第 3 条（原相机区 bEditSource / setLockedSources 搬回来）：三格是图像源的参数——同写路 setParamValue 的闸：
        // 调机态 + 改参数权限，键没锁（锁按草稿里的节点认，同 setParamValue）
        const vision::FlowNode* pDraft = m_model.flow().node(model.strNode);   // 20261104 ZJH 草稿里的它
        for (const WsParamTab& t : model.vecTabs) {   // 20261104 ZJH 逐格看锁
            // 20261104 ZJH 锁了：原因用参数显示名（同 setParamValue 被拒那一句）
            if (pDraft && pDraft->paramLocked(t.strKey)) model.mapLockedWhy.insert(t.strKey, tr("「%1」的参数「%2」锁定").arg(model.strNode, trTool(t.strLabel)));
        }
    }
    model.bEditParams = bSetup && PermGuard::instance().can(Capability::EditParams);   // 20261104 ZJH P3 评审第 3 条：能改图像源的参数
    // 20261104 ZJH 不能改的原因（卡片悬停说）：生产态 / 没有改参数权限
    model.strNoParamsWhy = !bSetup ? tr("改参数只在调机态") : (model.bEditParams ? QString() : tr("当前身份不能改参数"));
    if (m_pSourceCams) m_pSourceCams->setModel(model, m_solution, m_srcHooks);   // 20261026 ZJH 摆（现读相机）
    m_strSourceSig = sourcePageSignature();                   // 20261026 ZJH 记下这一份
    refreshToolFlowCameras();   // 20261026 ZJH P2-c2 评审 I3：相机表 / 图像源变了（签名同含这几样）——工具流程框上的「读哪台」也跟上
    // 20261104 ZJH P3a：右栏「图像源读」那一行的选项也看这几样（调机态、改流程权限、相机表）——不是从工作区刷新那一路来的（切态、换人、撤销后、换钩子）：
    // 排一次工作区刷新让右栏跟上（面板随宿主没了就不排：那时工作区也跟着没了）
    if (m_nWsRefreshDepth == 0 && m_pSideParams && !model.strNode.isEmpty()) {
        // 20261104 ZJH 延后：可能正在卡片自己的信号里。20261104 ZJH P3 评审第 5 条：到点时判两样守卫指针——参数面板、工作区都还在才刷（宿主先没了：不碰）
        QTimer::singleShot(0, this, [this] { if (m_pSideParams && m_pWorkspace) refreshWorkspace(); });
    }
}

// 20261104 ZJH P3a：选中的是图像源时它的来源 / 图片路径 / 转灰度三格——出检测排法的工作区模型（同工作区那一份：值、依赖链显隐、开放名、悬停、小标），挑这三个键；
// 老的单文件方案清小标（同 refreshWorkspace）。不是图像源 / 没选 = 空
QVector<WsParamTab> FlowEditController::sourceNodeTabs(QString* pNode) const {
    if (pNode) pNode->clear();                     // 20261104 ZJH 先清
    const QString strNode = currentNode();         // 20261104 ZJH 画布单选
    if (nodeTypeOf(strNode) != QLatin1String("ImageSource")) return {};   // 20261104 ZJH 不是图像源
    const vision::Flow flowEff = m_model.effectiveFlow();   // 20261104 ZJH 有效流程
    WsModel ws = buildWorkspace(flowEff, m_registry, strNode, QStringList(), QStringList(), [](const QString&) { return QString(); }, WsLayout::Field);   // 20261104 ZJH 检测排法那一份
    if (!vision::isRecipeLayered(m_solution)) clearWsScopes(ws);   // 20261104 ZJH 老的单文件方案不分层
    QVector<WsParamTab> vec;   // 20261104 ZJH 交回的三格
    for (const WsParamTab& t : ws.vecParams) {
        if (t.strKey == QLatin1String("source") || t.strKey == QLatin1String("imageFile") || t.strKey == QLatin1String("toGray")) vec << t;   // 20261104 ZJH 卡片要的三格
    }
    if (pNode) *pNode = strNode;   // 20261104 ZJH 它的名字
    return vec;                    // 20261104 ZJH 交回
}

// 20261104 ZJH P3a（设计 §4 P3「帧率、帧序号、等帧超时、图像源读哪台进右栏」，原型 paramsHtml 的图像源那一段）：右栏多两组——
//   「采集」：帧率（文件 / 文件夹时）、帧序号（相机时）——照规格的显隐与小标（行就是工作区模型那一份）；
//   「工位 · 改了与设备页同一处」：等帧超时（工位属性，随方案；改了整份重装、一步撤销）、图像源读（相机来源时；下拉列工位相机、方案里别的相机「加进本工位」、「新增一台相机…」）
// 20261111 ZJH 标定 P4：图像源读盘时「相机」参数的显隐——读盘图要指明是哪台相机拍的（多相机工位按那台的标定换算毫米）才有用；
// 单相机工位没有「哪台」，不露。放在摆行这一层（这里知道工位），不进工具的参数规格
void FlowEditController::dropIdleCameraTab(WsModel* pModel) const {
    if (!pModel || !pModel->bValid || pModel->bGroup || pModel->strType != QLatin1String("ImageSource")) return;   // 不是图像源
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 当前工位
    if (!pDef || pDef->lstCameras.size() >= 2) return;                   // 多相机工位：照旧露
    QString strSource = QStringLiteral("camera");   // 来源（缺键 = 相机）
    for (const WsParamTab& t : pModel->vecParams) if (t.strKey == QLatin1String("source")) strSource = t.varValue.toString();
    if (strSource.isEmpty() || strSource == QLatin1String("camera")) return;   // 相机来源：照旧
    for (int i = static_cast<int>(pModel->vecParams.size()) - 1; i >= 0; --i) {   // 读盘：去掉「相机」页签
        if (pModel->vecParams[i].strKey == QLatin1String("camera")) pModel->vecParams.removeAt(i);
    }
}

void FlowEditController::addSourceSideRows(const WsModel& wsModel, WsSideModel* pSide) const {
    if (!pSide || !wsModel.bValid || wsModel.bGroup || wsModel.strType != QLatin1String("ImageSource")) return;   // 20261104 ZJH 不是图像源
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261104 ZJH 当前工位
    if (!pDef) return;   // 20261104 ZJH 没开工位
    WsSideGroup grpAcq;   // 20261104 ZJH 「采集」
    grpAcq.eTier = abi::ParamTier::Field;              // 20261104 ZJH 现场档（参数本来就是现场档：挪到右栏，不是改档）
    grpAcq.strTier = wsTierName(abi::ParamTier::Field);   // 20261104 ZJH 档名
    grpAcq.strTitle = tr("采集");                       // 20261104 ZJH 组标题（原型）
    for (const WsParamTab& t : wsModel.vecParams) {    // 20261104 ZJH 工作区模型里的帧率 / 帧序号（依赖链此刻满足的才在）
        if (t.strKey == QLatin1String("fps") || t.strKey == QLatin1String("frameIndex")) grpAcq.vecRows << t;
    }
    WsSideGroup grpSt;   // 20261104 ZJH 「工位 · 改了与设备页同一处」
    grpSt.eTier = abi::ParamTier::Field;                // 20261104 ZJH 同上
    grpSt.strTier = wsTierName(abi::ParamTier::Field);  // 20261104 ZJH 档名
    grpSt.strTitle = tr("工位 · 改了与设备页同一处");    // 20261104 ZJH 组标题（原型）
    {   // 20261104 ZJH 等帧超时（工位 nTriggerTimeoutMs）
        WsParamTab t;   // 20261104 ZJH 一行
        t.strKey = QString::fromLatin1(kWsStationTimeoutKey);   // 20261104 ZJH 工位属性的键（编辑器认它截下）
        t.strLabel = tr("等帧超时");                            // 20261104 ZJH 名字（已按界面语言；trTool 查不到原样）
        t.eKind = WsTabKind::Number;                            // 20261104 ZJH 数值
        t.bInt = true;                                          // 20261104 ZJH 整数毫秒
        t.nDecimals = 0;                                        // 20261104 ZJH 不要小数
        t.dStep = 100.0;                                        // 20261104 ZJH 箭头一步 100 ms
        t.dValue = pDef->nTriggerTimeoutMs;                     // 20261104 ZJH 此刻的值
        t.strValue = QString::number(pDef->nTriggerTimeoutMs);  // 20261104 ZJH 显示字
        t.bHasRange = true;                                     // 20261104 ZJH 有范围
        t.dMin = 1.0;                                           // 20261104 ZJH 下限 1 ms（同方案校验）
        t.dMax = 600000.0;                                      // 20261104 ZJH 上限 10 分钟（同组合根那一跳）
        t.strSuffix = tr("ms");                                 // 20261104 ZJH 单位
        t.eScope = vision::isRecipeLayered(m_solution) ? WsScope::Solution : WsScope::None;   // 20261104 ZJH 工位属性随方案（老方案不标）
        // 20261104 ZJH 悬停：是什么、和谁写同一处、改了会怎样
        t.strHover = tr("一次触发之后等帧的上限（毫秒，1 – 600000）；与顶栏「设备」工位表写同一处，改了整份重装、一步撤销");
        grpSt.vecRows << t;   // 20261104 ZJH 进组
    }
    for (const WsParamTab& tCam : wsModel.vecParams) {   // 20261104 ZJH 图像源读（相机来源时工作区模型里才有 camera 这一格）
        if (tCam.strKey != QLatin1String("camera")) continue;   // 20261104 ZJH 不是它
        WsParamTab t = tCam;                              // 20261104 ZJH 值、小标、开放名、悬停照它
        t.eKind = WsTabKind::Enum;                        // 20261104 ZJH 改成下拉（规格是文字：给的是相机名）
        t.strLabel = tr("图像源读");                      // 20261104 ZJH 名字（原型；与卡片上「相机」——曝光改哪台——分开）
        const QStringList lstCams = vision::stationTriggerCameras(*pDef);   // 20261104 ZJH 工位相机
        const QString strNow = tCam.varValue.toString().trimmed();          // 20261104 ZJH 此刻读哪台（空 = 第一台）
        // 20261104 ZJH 第一项 = 空 = 第一台（同原来相机区的下拉）
        t.lstEnumValues = {QString()};
        t.lstEnumTexts = {lstCams.isEmpty() ? tr("第一台") : tr("第一台（%1）").arg(lstCams.first())};
        for (const QString& strCam : lstCams) {           // 20261104 ZJH 工位相机
            t.lstEnumValues << strCam;
            t.lstEnumTexts << strCam;
        }
        if (!strNow.isEmpty() && !lstCams.contains(strNow)) {   // 20261026 ZJH 评审 I6：配错的名字照样列出来（看得见）
            t.lstEnumValues << strNow;
            t.lstEnumTexts << tr("%1（不在工位相机里）").arg(strNow);
        }
        // 20261104 ZJH P3 评审第 3 条（原相机区 setLockedSources / bEditSource）：这个图像源的「相机」锁住、或没有改参数权限——
        // 「加进本工位」「新增一台相机…」列着但灰掉（选了要改它读哪台：同写路的闸；编辑器入口 editStationCameras 也查）
        QString strCamOffWhy;   // 20261104 ZJH 灰掉的原因（空 = 能选）
        if (const vision::FlowNode* pDraft = m_model.flow().node(wsModel.strNode); pDraft && pDraft->paramLocked(QStringLiteral("camera"))) {
            strCamOffWhy = tr("「%1」的参数「%2」锁定").arg(wsModel.strNode, tr("图像源读"));   // 20261104 ZJH 锁了（同 setParamValue 被拒那一句）
        } else if (AppMode::instance().mode() != AppMode::Mode::Setup || !PermGuard::instance().can(Capability::EditParams)) {
            strCamOffWhy = tr("当前身份不能改参数");   // 20261104 ZJH 没权限（生产态右栏不露：同一句）
        }
        if (stationCamerasNoEditWhy().isEmpty()) {   // 20261103 ZJH 能改相机表：方案里别的相机（加进本工位）与新增一台
            QHash<QString, QString> mapUsers;        // 20261103 ZJH 评审：别的工位用着的相机 → 那些工位
            for (const vision::StationDef& st : m_solution.stations) {
                if (st.strName == pDef->strName) continue;   // 20261103 ZJH 本工位不算
                for (const QString& strCam : st.lstCameras) {
                    QString& strUsers = mapUsers[strCam];    // 20261103 ZJH 这台的使用者
                    strUsers = strUsers.isEmpty() ? st.strName : tr("%1、%2").arg(strUsers, st.strName);   // 20261103 ZJH 顿号连起来
                }
            }
            for (const QString& strCam : m_solution.cameras.keys()) {   // 20261103 ZJH 方案相机段里这个工位还没用的
                if (pDef->lstCameras.contains(strCam) || strCam == strNow) continue;   // 20261103 ZJH 用着的 / 已作为「不在工位相机里」列过
                const QString strUsers = mapUsers.value(strCam);         // 20261103 ZJH 别的工位用着没有
                t.lstEnumValues << strCam;
                // 20261103 ZJH 选了 = 工位相机表追加它、这个图像源读它；别的工位用着的标出来（共用要触发方式一致，不一致组合根会拒并说原因）
                t.lstEnumTexts << (strUsers.isEmpty() ? tr("%1（加进本工位）").arg(strCam) : tr("%1（加进本工位；%2 也在用）").arg(strCam, strUsers));
                if (!strCamOffWhy.isEmpty()) t.lstEnumOff << strCam;   // 20261104 ZJH P3 评审第 3 条：锁了 / 没权限：灰掉
            }
            t.lstEnumValues << SourceCameraPanel::newCameraTag();   // 20261103 ZJH 选了 = 工位加一台新相机、这个图像源读它
            t.lstEnumTexts << tr("新增一台相机…");
            if (!strCamOffWhy.isEmpty()) t.lstEnumOff << SourceCameraPanel::newCameraTag();   // 20261104 ZJH P3 评审第 3 条：锁了 / 没权限：灰掉
        }
        t.lstEnumRaw.clear();   // 20261104 ZJH 写回原值 = 取值本身（字符串）
        for (const QString& strValue : t.lstEnumValues) t.lstEnumRaw << strValue;
        t.varValue = strNow;    // 20261104 ZJH 此刻的值（下拉按它指）
        t.strValue = t.lstEnumTexts.value(static_cast<int>(t.lstEnumValues.indexOf(strNow)));   // 20261104 ZJH 显示字
        // 20261104 ZJH 悬停：管什么、特别的两种选项
        t.strHover = tr("这个图像源读哪台相机的图（多相机工位）。选方案里别的相机 = 加进本工位；「新增一台相机…」= 工位加一台、它读新的（一步撤销）");
        if (!t.lstEnumOff.isEmpty()) t.strHover += QStringLiteral("\n") + strCamOffWhy;   // 20261104 ZJH P3 评审第 3 条：灰掉的那几项为什么灰
        grpSt.vecRows << t;   // 20261104 ZJH 进组
    }
    QVector<WsSideGroup> vecGroups;   // 20261104 ZJH 这两组排在最前（图像源没有判定 / 专家档）
    if (!grpAcq.vecRows.isEmpty()) vecGroups << grpAcq;   // 20261104 ZJH 「采集」有行才列
    vecGroups << grpSt;                                   // 20261104 ZJH 「工位」一直有等帧超时
    vecGroups << pSide->vecGroups;                        // 20261104 ZJH 原有的（判定 / 专家 / 显示；图像源一般没有）
    pSide->vecGroups = vecGroups;                         // 20261104 ZJH 换上
}

// 20261031 ZJH 图像源页的签名：工位、相机、曝光增益、图像源、像素当量、模式与权限拼成一串，变了才重摆
QString FlowEditController::sourcePageSignature() const {
    QStringList lst;   // 20261026 ZJH 逐项
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261026 ZJH 当前工位
    lst << m_strStation << (pDef ? QStringLiteral("1") : QStringLiteral("0"));   // 20261026 ZJH 工位与在不在
    // 20261031 ZJH 工位在方案里才往下拼
    if (pDef) {
        const QStringList lstCams = vision::stationTriggerCameras(*pDef);   // 20261026 ZJH 相机表
        lst << lstCams.join(QLatin1Char('|'));    // 20261031 ZJH 相机表
        for (const QString& strCam : lstCams) {   // 20261026 ZJH 方案里的曝光与增益（设备窗口改了 / 撤回了都会变）
            // 20261031 ZJH 每台相机的曝光与增益
            lst << solutionCameraFeature(m_solution, strCam, QStringLiteral("ExposureTime")) << solutionCameraFeature(m_solution, strCam, QStringLiteral("Gain"));
        }
        for (const vision::FlowNode& n : m_model.effectiveFlow().nodes) {   // 20261026 ZJH 图像源与它读哪台、来源、锁没锁
            if (n.strType != QLatin1String("ImageSource")) continue;        // 20261031 ZJH 只看图像源
            // 20261031 ZJH 记下名字、读哪台、来源、相机键锁没锁
            // 20261112 ZJH 评审 B1：来源按规整后的记（缺键与补上缺省值 camera 是同一个来源，页面不必为此重摆）
            lst << n.strName << n.params.value(QStringLiteral("camera")).toString() << normalizedSourceKind(n.params.value(QStringLiteral("source")).toString())
                << (n.paramLocked(QStringLiteral("camera")) ? QStringLiteral("L") : QString());
        }
        lst << QString::number(m_srcHooks.fnMmPerPixel ? m_srcHooks.fnMmPerPixel(m_strStation, QString()) : 0.0, 'g', 12) << pDef->strCalibration;   // 20261026 ZJH 像素当量
        lst << (m_srcHooks.fnCalibNote ? m_srcHooks.fnCalibNote(m_strStation, QString()) : QString());   // 20261111 ZJH 标定状态说明（重标定后页跟上）
        // 20261111 ZJH P4：其余相机各自的标定（重标定 / 复制后页跟上）
        for (const QString& strCam : pDef->lstCameras) {
            lst << strCam << QString::number(m_srcHooks.fnMmPerPixel ? m_srcHooks.fnMmPerPixel(m_strStation, strCam) : 0.0, 'g', 12) << pDef->calibrationOf(strCam)
                << (m_srcHooks.fnCalibNote ? m_srcHooks.fnCalibNote(m_strStation, strCam) : QString());
        }
        lst << m_solution.cameras.keys().join(QLatin1Char('|')) << stationCamerasNoEditWhy();   // 20261103 ZJH 方案相机段（「加进本工位」那几项）与能不能改相机表（含改流程权限）
        lst << QString::number(static_cast<int>(pDef->trigger)) << stationTriggerNoEditWhy();   // 20261103 ZJH U5：触发与能不能改（撤 / 重做换回触发时页跟上）
        for (const vision::StationDef& st : m_solution.stations) lst << st.lstCameras.join(QLatin1Char('|'));   // 20261103 ZJH 各工位用着的相机（下拉里「也在用」那一句）
        lst << QString::number(pDef->nTriggerTimeoutMs);   // 20261104 ZJH P3a：等帧超时（ⓘ 全文里写着）
        // 20261104 ZJH P3a：选中的图像源与它的来源 / 图片路径 / 转灰度三格（值、开放名、小标、选目录还是选文件；换选中、改来源、撤销都要重摆卡片）
        QString strSel;   // 20261104 ZJH 选中的图像源（不是 = 空）
        const vision::FlowNode* pSelDraft = nullptr;   // 20261104 ZJH P3 评审第 3 条：草稿里选中的图像源（三格锁没锁：锁上 / 解锁要重摆卡片）
        for (const WsParamTab& t : sourceNodeTabs(&strSel)) {
            if (!pSelDraft) pSelDraft = m_model.flow().node(strSel);   // 20261104 ZJH 第一格时取一次
            lst << t.strKey << t.varValue.toString() << t.strExposed << QString::number(static_cast<int>(t.eScope)) << (t.bFolder ? QStringLiteral("D") : QString())
                << ((pSelDraft && pSelDraft->paramLocked(t.strKey)) ? QStringLiteral("L") : QString());   // 20261104 ZJH 锁没锁
        }
        lst << strSel << QString::number(static_cast<int>(vision::isRecipeLayered(m_solution)));   // 20261104 ZJH 选中谁、分不分层（小标）
    }
    const bool bSetup = AppMode::instance().mode() == AppMode::Mode::Setup;   // 20261026 ZJH 能不能改
    // 20261031 ZJH 记下调机态与设备设置、改参数、标定三种权限
    lst << QString::number(static_cast<int>(bSetup)) << QString::number(static_cast<int>(PermGuard::instance().can(Capability::EditDevice)))
        << QString::number(static_cast<int>(PermGuard::instance().can(Capability::EditParams))) << QString::number(static_cast<int>(PermGuard::instance().can(Capability::Calibrate)));
    return lst.join(QChar(0x1f));   // 20261026 ZJH 分隔符用单元分隔符（名字里不会有）
}

// 20261031 ZJH 工具流程框上第二行：多相机工位里各工具读哪台相机，配错的名字标出来
void FlowEditController::refreshToolFlowCameras() {
    if (!m_pToolFlow) return;   // 20261026 ZJH 没建工具流程视图
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261026 ZJH 当前工位
    const QStringList lstCams = pDef ? vision::stationTriggerCameras(*pDef) : QStringList();   // 20261026 ZJH 工位相机（单相机 / 文件来源：空表）
    const QHash<QString, QStringList> mapCams = imageCamerasOf(m_model.effectiveFlow(), m_registry, lstCams);   // 20261026 ZJH 节点 → 读的相机
    QHash<QString, QString> mapNote;   // 20261026 ZJH 节点 → 框上那几个相机名
    for (auto it = mapCams.cbegin(); it != mapCams.cend(); ++it) {   // 20261026 ZJH 逐个读图的节点
        QStringList lstShown;   // 20261026 ZJH 显示的名字
        for (const QString& strCam : it.value()) {   // 20261026 ZJH 次要：配错的名字（不在工位相机里，运行时找不到帧）标出来
            // 20261031 ZJH 在工位相机里的照写，不在的注明工位没有
            lstShown << (lstCams.contains(strCam) ? strCam : tr("%1（工位没有）").arg(strCam));
        }
        mapNote.insert(it.key(), lstShown.join(tr("、")));   // 20261026 ZJH 「CamA、CamB」
    }
    m_pToolFlow->setNodeCameras(mapNote);   // 20261026 ZJH 没变不重画
}

// 20261031 ZJH 图像源页的签名变了才重摆
void FlowEditController::refreshSourcePageIfChanged() {
    if (!m_pSourceCams) return;   // 20261026 ZJH 没建相机区（构造途中）
    if (sourcePageSignature() == m_strSourceSig) return;   // 20261026 ZJH 没变：不重摆（重摆要现读相机，重连时会卡）
    refreshSourcePage();   // 20261026 ZJH 变了：重摆
}

// 20261031 ZJH 注入图像源页用的相机钩子：撤 / 重做换回相机参数时刷新页面并喊设备窗口跟上
void FlowEditController::setSourceCameraHooks(SourceCameraHooks hooks) {
    const QPointer<FlowEditController> pSelf(this);   // 20261026 ZJH 栈比编辑器活得久时不碰已析构的它
    // 20261026 ZJH 撤 / 重做换回了相机参数：页面刷新（排到事件循环：撤销途中不重建控件）、喊组合根让设备窗口跟上
    hooks.fnAfterPut = [pSelf](const QString& strCamera) {
        if (!pSelf) return;   // 20261026 ZJH 编辑器没了
        QTimer::singleShot(0, pSelf.data(), [pSelf] {   // 20261026 ZJH 排到事件循环
            if (pSelf) pSelf->refreshSourcePage();      // 20261026 ZJH 重摆（相机值是撤回去的那个）
        });
        emit pSelf->cameraFeatureEdited(strCamera);     // 20261026 ZJH 设备窗口跟上
    };
    m_srcHooks = std::move(hooks);   // 20261026 ZJH 记下
    refreshSourcePage();             // 20261026 ZJH 页上按新钩子现读一遍
}

// 20261031 ZJH 图像源页改了相机的曝光或增益：核调机态与权限，写进方案与相机并登记撤销
void FlowEditController::onSourceFeatureEdited(const QString& strCamera, const QString& strKey, const QString& strValue) {
    const QString strLabel = strKey == QLatin1String("ExposureTime") ? tr("曝光") : strKey == QLatin1String("Gain") ? tr("增益") : strKey;   // 20261026 ZJH 步名里的参数名
    // 20261026 ZJH 写之前再核一次权限（页开着的时候可能注销 / 降权了）
    if (!PermGuard::instance().can(Capability::EditDevice) || AppMode::instance().mode() != AppMode::Mode::Setup) {   // 20261026 ZJH 也核调机态（评审 I7）
        if (m_pSourceCams) m_pSourceCams->setStatus(AppMode::instance().mode() != AppMode::Mode::Setup ? tr("改相机参数只在调机态") : tr("需要「设备设置」权限"), true);   // 20261026 ZJH 说原因
        QTimer::singleShot(0, this, [this] { refreshSourcePage(); });   // 20261026 ZJH 控件退回此刻的值（延后：别在控件自己的信号里重建）
        return;  // 20261031 ZJH 不写
    }
    // 20261026 ZJH 调机态、接了会话、不在撤 / 重做途中才登记撤销（同设备窗口）
    UndoSession* pSession = (m_pUndoSession && AppMode::instance().mode() == AppMode::Mode::Setup && !m_pUndoSession->stepping()) ? m_pUndoSession : nullptr;
    QString strMsg;   // 20261026 ZJH 页脚一句
    // 20261031 ZJH 写进方案与相机，带回页脚一句
    const bool bOk = writeSourceCameraFeature(m_solution, pSession, m_srcHooks, strCamera, strKey, strValue, strLabel, &strMsg);
    if (m_pSourceCams) m_pSourceCams->setStatus(strMsg, !bOk);   // 20261026 ZJH 写成了 / 原因（出错标红）
    // 20261031 ZJH 写成了
    if (bOk) {
        m_strSourceSig = sourcePageSignature();   // 20261026 ZJH 自己写的那一下：签名跟上（不重摆——重摆会打断正在拖的箭头）
        emit cameraFeatureEdited(strCamera);      // 20261026 ZJH 设备窗口跟上
    } else {  // 20261031 ZJH 没写成
        QTimer::singleShot(0, this, [this] { refreshSourcePage(); });   // 20261026 ZJH 没写成：控件退回此刻的值
    }
}

// 20261031 ZJH 图像源页下拉改了图像源读哪台相机：走改参那条路写
void FlowEditController::onSourceCameraChosen(const QString& strNode, const QString& strCamera) {
    const vision::StationDef* pDefNow = m_solution.station(m_strStation);   // 20261103 ZJH 当前工位
    // 20261103 ZJH 选的是方案里别的相机（不在本工位相机表里）：先加进本工位、这个图像源读它（结构，一步撤销）
    if (pDefNow && !strCamera.isEmpty() && !vision::stationTriggerCameras(*pDefNow).contains(strCamera) && m_solution.cameras.contains(strCamera)) {
        editStationCameras(cleanCameraNames(pDefNow->lstCameras) << strCamera, strNode, strCamera,
                           tr("「%1」改读 %2（加进工位「%3」）").arg(strNode, strCamera, m_strStation));   // 20261103 ZJH 步名说清加了哪台
        return;   // 20261103 ZJH 页面由它重摆
    }
    QString strWhy;   // 20261026 ZJH 改不了的原因
    // 20261026 ZJH 走改参那一条路（锁定、权限、引用闸、热更新、撤销都在里面）
    if (setParamValue(strNode, QStringLiteral("camera"), strCamera, &strWhy)) {   // 20261026 ZJH 写成了
        // 20261031 ZJH 页脚说改读哪台，空名为第一台相机
        if (m_pSourceCams) m_pSourceCams->setStatus(tr("「%1」改读 %2").arg(strNode, strCamera.isEmpty() ? tr("第一台相机") : strCamera), false);
    } else {   // 20261026 ZJH 没写成（锁定 / 权限 / 引用闸）：说原因
        if (m_pSourceCams) m_pSourceCams->setStatus(strWhy, true);                     // 20261031 ZJH 页脚红字说原因
    }
    QTimer::singleShot(0, this, [this] { refreshSourcePage(); });   // 20261026 ZJH 下拉按方案里的值重摆（延后：别在下拉自己的信号里重建）
}

// 20261103 ZJH 当前工位此刻能不能改相机表；能交回空串，不能交回原因（页上按钮悬停、点了页脚说）
QString FlowEditController::stationCamerasNoEditWhy() const {
    if (!m_srcHooks.fnSetStationCameras) return tr("本机改不了工位的相机（从机：在主机的方案里改）");   // 20261103 ZJH 从机不给（评审 Minor：别说内部术语）
    if (AppMode::instance().mode() != AppMode::Mode::Setup) return tr("加 / 移除相机只在调机态");   // 20261103 ZJH 生产态
    if (!PermGuard::instance().can(Capability::EditFlow)) return tr("加 / 移除相机要「改流程」权限");   // 20261103 ZJH 改相机表 = 改工位结构
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261103 ZJH 当前工位
    if (!pDef) return tr("没有打开工位");   // 20261103 ZJH 没开
    // 20261103 ZJH 对位工位：相机按拍照位置分（与组合根 setStationCamerasOnLine 同一套判据，这里先灰着）
    if (vision::isAssemblyStation(*pDef) || !vision::assemblyOwnerOf(*pDef).isEmpty()) return tr("对位工位的相机在拍照位置表里逐行改");
    if (pDef->strExecutor != QLatin1String("local")) return tr("从机工位的相机在主机的方案里改");   // 20261103 ZJH 从机
    if (vision::frameSourceOf(*pDef).kind != vision::FrameSourceKind::Camera) return tr("图像源读的是图片文件：先把图像来源改成相机");   // 20261103 ZJH 读文件
    if (!pDef->vecCaptureSteps.isEmpty()) return tr("多帧采集工位只用第一台相机（采集序列在顶栏「设备」里改）");   // 20261103 ZJH 一台拍 N 步：加了也不拍
    return QString();   // 20261103 ZJH 能改
}

// 20261103 ZJH U5：图像源页「触发」此刻能不能改（同改相机表那套判据；改触发是设备设置）
QString FlowEditController::stationTriggerNoEditWhy() const {
    if (!m_srcHooks.fnSetStationTrigger) return tr("本机改不了工位的触发（从机：在主机的方案里改）");   // 20261103 ZJH 从机不给
    if (AppMode::instance().mode() != AppMode::Mode::Setup) return tr("改触发只在调机态");             // 20261103 ZJH 生产态
    if (!PermGuard::instance().can(Capability::EditDevice)) return tr("改触发要「设备设置」权限");     // 20261103 ZJH 同设备页
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261103 ZJH 当前工位
    if (!pDef) return tr("没有打开工位");                                 // 20261103 ZJH 没开
    if (vision::isAssemblyStation(*pDef) || !vision::assemblyOwnerOf(*pDef).isEmpty()) return tr("对位工位的触发在装配向导「相机同步」或顶栏「设备」里改");
    if (pDef->strExecutor != QLatin1String("local")) return tr("从机工位的触发在主机的方案里改");   // 20261103 ZJH 从机
    return QString();   // 20261103 ZJH 能改
}

// 20261103 ZJH U5：改当前工位的触发（同 editStationCameras：核能不能改 → 草稿先了断 → 改前快照 → 组合根写方案并重装 → 登记一步撤销 → 页脚说）
bool FlowEditController::editStationTrigger(vision::TriggerMode mode, QString* pWhy) {
    const auto fnRefuse = [this, pWhy](const QString& strWhy) {   // 20261103 ZJH 没改成：页脚红字、下拉按方案重摆
        if (m_pSourceCams) m_pSourceCams->setStatus(strWhy, true);
        if (pWhy) *pWhy = strWhy;
        QTimer::singleShot(0, this, [this] { refreshSourcePage(); });   // 20261103 ZJH 延后重摆（正在下拉自己的信号里）
        return false;
    };
    if (const QString strNo = stationTriggerNoEditWhy(); !strNo.isEmpty()) return fnRefuse(strNo);   // 20261103 ZJH 此刻不能改
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261103 ZJH 当前工位（上面核过在）
    if (pDef->trigger == mode) return true;   // 20261103 ZJH 没变（下拉选了同一项）：什么都不做
    if (m_pSourceCams) m_pSourceCams->flushPending();   // 20261103 ZJH 停手中的曝光 / 增益先交（别被下面的重装吞掉）
    // 20261103 ZJH 草稿先有个了断（改触发要整份重装、重铺，编辑区按方案重载；同改相机表）
    if (!settleDraftBeforeRecipeSwitch()) return fnRefuse(tr("画布上还有没应用的改动：先应用或丢弃，再改触发"));
    const QString strStation = m_strStation;   // 20261103 ZJH 改的工位（重铺后编辑器可能重载）
    const QString strStep = tr("工位「%1」触发改成「%2」").arg(strStation, triggerModeText(mode));   // 20261103 ZJH 步名
    const QByteArray baBefore = (m_pUndoSession && !m_pUndoSession->stepping()) ? m_pUndoSession->stepSnapshot() : QByteArray();   // 20261103 ZJH 改前（撤 / 重做途中不登记）
    QString strWhy;   // 20261103 ZJH 拒因 / 告警
    // 20261103 ZJH 组合根：过闸 → 预检 → 写方案 → 重装 → 重铺；拒了方案没动、说原因
    if (!m_srcHooks.fnSetStationTrigger(strStation, mode, &strWhy)) return fnRefuse(strWhy.isEmpty() ? tr("触发没改成") : strWhy);
    if (!baBefore.isEmpty()) m_pUndoSession->recordStep(strStep, baBefore, {}, true);   // 20261103 ZJH 结构快照步（撤销 = 换回去、重装）
    if (m_pSourceCams) m_pSourceCams->setStatus(strWhy.isEmpty() ? strStep : tr("%1；%2").arg(strStep, strWhy), !strWhy.isEmpty());   // 20261103 ZJH 做成了（重装没成标红）
    if (pWhy) *pWhy = strWhy;   // 20261103 ZJH 告警也交出去
    QTimer::singleShot(0, this, [this] { if (sourcePageSignature() != m_strSourceSig) refreshSourcePage(); });   // 20261103 ZJH 页按新触发重摆（重铺已摆过就不再摆）
    return true;   // 20261103 ZJH 改了
}

// 20261103 ZJH 新相机的名字：「相机N」，避开方案相机段与各工位用着的全部名字
QString FlowEditController::freshCameraName() const {
    QStringList lstTaken = m_solution.cameras.keys();   // 20261103 ZJH 方案相机段
    for (const vision::StationDef& st : m_solution.stations) lstTaken << st.lstCameras;   // 20261103 ZJH 各工位用着的（没写进相机段的缺省模拟相机）
    return nextFreeName(tr("相机"), lstTaken);   // 20261103 ZJH 同新建方案框的起名
}

// 20261103 ZJH 改当前工位的相机表（顺带改一个图像源读哪台）：核能不能改 → 草稿先了断 → 改前快照 → 组合根改表并重装 → 登记一步撤销 → 页脚说
bool FlowEditController::editStationCameras(const QStringList& lstCameras, const QString& strNode, const QString& strNodeCamera, const QString& strStepText, QString* pWhy) {
    const auto fnRefuse = [this, pWhy](const QString& strWhy) {   // 20261103 ZJH 没改成：页脚红字、下拉 / 按钮按方案重摆
        if (m_pSourceCams) m_pSourceCams->setStatus(strWhy, true);              // 20261103 ZJH 说原因
        if (pWhy) *pWhy = strWhy;                            // 20261103 ZJH 评审 Important：交给调用方（从工具库插图像源时用户不在图像源页）
        QTimer::singleShot(0, this, [this] { refreshSourcePage(); });   // 20261103 ZJH 延后重摆（可能正在下拉自己的信号里）
        return false;                                        // 20261103 ZJH 没改
    };
    if (const QString strNo = stationCamerasNoEditWhy(); !strNo.isEmpty()) return fnRefuse(strNo);   // 20261103 ZJH 此刻不能改（页开着时可能注销 / 切了生产态）
    // 20261104 ZJH P3 评审第 3 条：顺带改一个图像源读哪台 = 改它的参数「相机」——同写路 setParamValue 的闸：锁了不改、没有改参数权限不改
    //（原来只查相机表能不能改：右栏「图像源读」选「加进本工位 / 新增一台相机…」绕过了锁）
    if (!strNode.isEmpty()) {
        const vision::FlowNode* pDraft = m_model.flow().node(strNode);   // 20261104 ZJH 草稿里的它（刚插进来的图像源也在草稿里）
        if (pDraft && pDraft->paramLocked(QStringLiteral("camera"))) return fnRefuse(tr("「%1」的参数「%2」锁定").arg(strNode, tr("图像源读")));   // 20261104 ZJH 锁了
        if (!PermGuard::instance().can(Capability::EditParams)) return fnRefuse(tr("当前身份不能改参数"));   // 20261104 ZJH 没权限
    }
    if (m_pSourceCams) m_pSourceCams->flushPending();   // 20261103 ZJH 停手中的曝光 / 增益先交（别被下面的重装吞掉）
    // 20261103 ZJH 草稿先有个了断（改相机表要整份重装、重铺，编辑区按方案重载；同左栏「＋ 加工位」）
    if (!settleDraftBeforeRecipeSwitch()) return fnRefuse(tr("画布上还有没应用的改动：先应用或丢弃，再改相机"));
    const QString strStation = m_strStation;   // 20261103 ZJH 改的工位（重铺后编辑器可能重载）
    // 20261103 ZJH 改前（紧挨着动手取；撤 / 重做途中不登记）
    const QByteArray baBefore = (m_pUndoSession && !m_pUndoSession->stepping()) ? m_pUndoSession->stepSnapshot() : QByteArray();
    QString strWhy;   // 20261103 ZJH 拒因 / 告警
    if (!m_srcHooks.fnSetStationCameras(strStation, lstCameras, strNode, strNodeCamera, &strWhy)) {   // 20261103 ZJH 组合根：过闸 → 改表 → 重装 → 重铺
        return fnRefuse(strWhy.isEmpty() ? tr("相机表没改成") : strWhy);   // 20261103 ZJH 拒了：方案没动
    }
    if (!baBefore.isEmpty()) m_pUndoSession->recordStep(strStepText, baBefore, {}, true);   // 20261103 ZJH 结构快照步（撤销 = 换回去、重装）；认工位：撤之前先切回来
    if (m_pSourceCams) m_pSourceCams->setStatus(strWhy.isEmpty() ? strStepText : tr("%1；%2").arg(strStepText, strWhy), !strWhy.isEmpty());   // 20261103 ZJH 做成了（重装没成标红）
    if (pWhy) *pWhy = strWhy;   // 20261103 ZJH 告警（重装没成）也交出去
    // 20261103 ZJH 页按新相机表重摆：组合根重铺时已经摆过就不再摆（评审 Minor：每摆一次要现读每台相机，刚重装完相机可能还在重连）
    QTimer::singleShot(0, this, [this] { if (sourcePageSignature() != m_strSourceSig) refreshSourcePage(); });
    return true;   // 20261103 ZJH 改了
}

// 20261103 ZJH 「读哪台」选了「新增一台相机…」：工位加一台新相机、这个图像源读它
void FlowEditController::onSourceNewCamera(const QString& strNode) {
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261103 ZJH 当前工位
    if (!pDef) return;   // 20261103 ZJH 没开（不会：页上有图像源才有这一项）
    const QString strCam = freshCameraName();   // 20261103 ZJH 新相机名
    editStationCameras(cleanCameraNames(pDef->lstCameras) << strCam, strNode, strCam, tr("「%1」接新相机 %2").arg(strNode, strCam));   // 20261103 ZJH 一步（相机表按方案里的，去空白去重）
}

// 20261103 ZJH 「加一台相机」：工位相机表末尾加一台新相机
void FlowEditController::onAddSourceCamera(const QString& strStation) {
    const vision::StationDef* pDef = m_solution.station(strStation);   // 20261103 ZJH 页上的工位
    if (!pDef || strStation != m_strStation) return;   // 20261103 ZJH 页过期（换了工位还没重摆）：不做
    const QString strCam = freshCameraName();   // 20261103 ZJH 新相机名
    editStationCameras(cleanCameraNames(pDef->lstCameras) << strCam, QString(), QString(), tr("工位「%1」加相机 %2").arg(strStation, strCam));   // 20261103 ZJH 一步
}

// 20261103 ZJH 某台相机那一行的「移除」：从工位相机表里拿掉（还有图像源在读时组合根拒、点名）
void FlowEditController::onRemoveSourceCamera(const QString& strStation, const QString& strCamera) {
    const vision::StationDef* pDef = m_solution.station(strStation);   // 20261103 ZJH 页上的工位
    if (!pDef || strStation != m_strStation) return;   // 20261103 ZJH 页过期：不做
    QStringList lstCams = cleanCameraNames(pDef->lstCameras);   // 20261103 ZJH 此刻的相机表（去空白去重）
    lstCams.removeAll(strCamera);   // 20261103 ZJH 拿掉这台
    editStationCameras(lstCams, QString(), QString(), tr("工位「%1」移除相机 %2").arg(strStation, strCamera));   // 20261103 ZJH 一步
}

// 20261031 ZJH 图集里双击一张图：用这张图试跑到这个工具，并先摆上预览。起不来返回假并带原因
bool FlowEditController::trialOnImage(const QString& strStation, const QString& strNode, const QString& strImagePath, QString* pWhy) {
    // 20261031 ZJH 失败出口：写原因并返回假
    const auto fail = [pWhy](const QString& strText) {
        if (pWhy) *pWhy = strText;  // 20261031 ZJH 原因交给调用方
        return false;               // 20261031 ZJH 失败
    };
    if (strNode.isEmpty()) return fail(tr("没有可调的工具"));  // 20261031 ZJH 没给工具：失败
    commitPendingEdit();   // 20261027 ZJH 敲了一半的值先交（同试跑按钮）
    focusNode(strStation, strNode);   // 20261027 ZJH 选中它（换了工位走草稿仲裁）
    if (m_strStation != strStation) return fail(tr("编辑区没切到「%1」").arg(strStation));  // 20261031 ZJH 换工位没换成：失败
    if (!m_strStructLock.isEmpty()) return fail(tr("装配工位不在编辑区试跑：用阶段板上的动作按钮跑"));     // 20261031 ZJH 装配工位：失败
    if (imageBusy()) return fail(tr("图上正在框选 / 编辑掩模：先点「完成」或「取消」"));                  // 20261031 ZJH 图上正在编辑：失败
    if (m_pLocalRunner->busy()) return fail(tr("试跑进行中"));  // 20261031 ZJH 执行器忙：失败
    // 20261027 ZJH 图像源：读文件 / 文件夹的换不进这张图（它从盘上读、帧只当节拍）；相机来源按它那台相机的名字做帧
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    // 20261031 ZJH 跑的那一份：草稿拓扑加方案参数，方案里没这个工位就纯草稿
    const vision::Flow flowNow = pDef ? m_model.flowForApply(pDef->flow) : m_model.flow();
    QString strCamera;  // 20261031 ZJH 第一个图像源读的相机名
    // 20261031 ZJH 找第一个图像源，看它的来源
    for (const vision::FlowNode& n : flowNow.nodes) {
        if (n.strType != QLatin1String("ImageSource")) continue;  // 20261031 ZJH 不是图像源：看下一个
        const QString strSource = n.params.value(QStringLiteral("source")).toString();  // 20261031 ZJH 它的来源
        // 20261031 ZJH 读文件或文件夹：这张图换不进去
        if (!strSource.isEmpty() && strSource != QLatin1String("camera")) {
            return fail(tr("「%1」读的是文件 / 文件夹：试跑照旧用它自己的图，图集这张换不进去").arg(n.strName));      // 20261031 ZJH 说原因
        }
        strCamera = n.params.value(QStringLiteral("camera")).toString().trimmed();      // 20261031 ZJH 相机来源：记下读哪台
        break;   // 20261027 ZJH 第一个图像源
    }
    ImageSetEntry entry;  // 20261031 ZJH 图集里的这一张
    entry.strPath = strImagePath;  // 20261031 ZJH 图的路径
    QString strErr;                // 20261031 ZJH 读图失败的原因
    // 20261031 ZJH 从文件做一帧，记成那台相机的
    const abi::FramePtr pFrame = BatchRunner::frameFromFile(entry, &strErr, strCamera);
    if (!pFrame) return fail(tr("读不了这张图：%1").arg(strErr));  // 20261031 ZJH 读不了：失败
    // 20261027 ZJH 评审 1：这张图不先上预览，交给 runLocal 当这一轮的帧——它的闸门（草稿校验不过、成环……）早退时预览不被钉在这张图上；
    // 跑完结果上屏时这张图跟着画、冻上（同试跑一帧）
    m_pFrameOverride = pFrame;
    runLocal(strNode, QString(), true, TrialOrigin::Auto, tr("图集「%1」：").arg(QFileInfo(strImagePath).fileName()));   // 20261027 ZJH 跑到这个工具；通信只拦截
    m_pFrameOverride.reset();   // 20261027 ZJH 只管这一轮（派工那一刻已经抄进请求）
    if (!m_pLocalRunner->busy()) return fail(tr("试跑没起来：%1").arg(m_pToolBar->hintText()));   // 20261027 ZJH 闸门早退：原因在编辑区顶栏那一句
    // 20261027 ZJH 派出去了：这张图先上预览（解冻 → 画 → 冻上，同试跑结果上屏）——跑完结果带帧照常换上；
    // 跑失败（结果里没有帧）时人至少看得到试的是哪一张。图上编辑占着画面时不换（同记录流）
    if (!imageBusy()) {
        // 20261031 ZJH 这张图做成一条只有帧的记录
        RecordView view;
        view.strStation = m_strStation;  // 20261031 ZJH 归当前工位
        view.bHasFrame = true;           // 20261031 ZJH 带帧
        view.pFrame = pFrame;            // 20261031 ZJH 就是这一帧
        m_pPreview->setFrozen(false);    // 20261031 ZJH 先解冻，冻结时画不上去
        m_pPreview->showRecord(view, m_strPreviewNode);  // 20261031 ZJH 预览画这张图
        m_pPreview->setFrozen(true);                     // 20261031 ZJH 再冻上，不被实时记录冲掉
    }
    return true;  // 20261031 ZJH 已派工
}

// 20261031 ZJH 工作区重摆：顺带核图像源页、开放项页、样本页，再按选中的工具或群组交模型、结论与更多设置按钮
void FlowEditController::refreshWorkspace() {
    commitRulesEditor();   // 20261111 ZJH S1 评审 I2：换选中之前先让规则面板里开着的编辑器提交到旧节点（任何重建之前）
    ++m_nWsRefreshDepth;   // 20261104 ZJH P3a：进来一层（图像源页在这里面刷新时不另排工作区刷新）
    const auto depthGuard = qScopeGuard([this] { --m_nWsRefreshDepth; });   // 20261104 ZJH 出去一层（各个提前返回都走它）
    refreshSourcePageIfChanged();   // 20261026 ZJH P2-c3 评审 S1：「图像源」页同一时机核一次（签名没变不动、不碰相机）
    refreshExposePage();   // 20261015 ZJH Q13c 评审 A-I2：「配方参数和结果」页同一时机跟上——改参（工作区步进、面板、粘贴）、连接、编辑、撤销、换工位都经这里；模型没变不重建
    syncSamplePage();      // 20261027 ZJH A3：「样本」页同一时机跟上（换选中、改了交付包目录 / 检测区域）
    if (!m_pWorkspace) return;               // 20261031 ZJH 没建工作区：不摆
    const QString strNode = currentNode();   // 20261011 ZJH 画布的单选（多选 / 没选 = 空：工作区说一句怎么开始）
    const vision::Flow flowEff = m_model.effectiveFlow();  // 20261031 ZJH 草稿拓扑加方案参数的合并视图
    // 20261011 ZJH 只改了参数（连接 / 断开 / 步进 / 面板改参）不经画布的 modelChanged，可连线种类跟着参数变（读没读源）：工具流程一起重排
    if (m_pToolFlow) m_pToolFlow->setFlow(flowEff);
    refreshToolFlowCameras();   // 20261026 ZJH P2-c2：多相机工位里各工具读哪台相机（框上第二行写）
    // 20261011 ZJH 结果页签上次的值：本地试跑的标量表（按草稿名存）
    auto fnValue = [this](const QString& strKey) { return m_mapLastScalars.contains(strKey) ? scalarPreview(m_mapLastScalars.value(strKey)) : QString(); };
    // 20261101 ZJH P2-1：PLC 读 / 写通道下拉的候选——方案 comm 段里能读写寄存器的通道（先给，模型重摆时按它写格上的字）
    m_pWorkspace->setPlcChannels(plcWordChannels(m_solution.comm));
    m_pWorkspace->setSendChannels(sendChannels(m_solution.comm));   // 20261101 ZJH P2 追加：「发送结果」通道下拉的候选（文本 / ASCII）
    refreshWorkspaceCalib();   // 20261102 ZJH P3-2：工作区「未标定」提示按这个工位此刻标没标定（先给，模型重摆时按它摆）
    // 20261104 ZJH P2b（设计 2026-11-03-quartz-field-layout-design §4 P2）：工作区按检测排法摆时，现场档全部上卡（不封顶）；装配节点工作区、独立编辑器照旧
    const WsLayout eLayout = m_pWorkspace->fieldLayout() ? WsLayout::Field : WsLayout::Classic;
    // 20261104 ZJH P2b：图下读数「没过标红」——这个工位最近一次本地试跑判不合格的检查项来源（草稿名「工具.字段」；读数的值也出自那一次试跑）
    QSet<QString> setNgSources;
    if (m_pTrialDisplay && m_strTrialStation == m_strStation) {   // 20261104 ZJH 试跑过、是这个工位那一次
        for (const abi::CheckItem& ci : m_vecTrialItems) {   // 20261112 ZJH 走查修复二评审：读合并后的那份
            if (m_setTrialNoValue.contains(ci.strNode)) continue;   // 20261112 ZJH 缺值（没有这一轮的值）不是不合格，不标红
            if (!ci.bOk) setNgSources.insert(ci.strSource);       // 20261104 ZJH 没过的来源（逐个检测的任一个没过也算）
        }
    }
    // 20261024 ZJH P2-a5：模型交给工作区的唯一出口（单工具与群组共用）——老的单文件方案不分层，清掉「方案 / 配方」小标
    const auto fnShowModel = [this, &flowEff, &setNgSources](WsModel model) {
        if (!vision::isRecipeLayered(m_solution)) clearWsScopes(model);  // 20261031 ZJH 老的单文件方案不分层：清掉作用域小标
        markWsResultNg(model, setNgSources);                             // 20261104 ZJH P2b：没过的读数标红
        m_pWorkspace->setModel(model, flowEff, &m_registry);             // 20261031 ZJH 交给工作区摆
    };
    // 20261104 ZJH P2a：整页右栏参数面板的唯一出口（同上：老方案清小标）——与工作区同一时机、同一份有效流程，撤 / 重做、换工具、换工位、重载都经这里
    // 20261104 ZJH P2 评审第 5 条：面板不再随模型拷一份有效流程（右键 / 选引用时按构造里给的 setFlowSource 现取）
    const auto fnShowSide = [this](WsSideModel side) {
        if (!m_pSideParams) return;                                       // 20261104 ZJH 还没建（构造早期）
        if (!vision::isRecipeLayered(m_solution)) clearWsSideScopes(side);   // 20261104 ZJH 老的单文件方案不分层
        m_pSideParams->setModel(side, &m_registry);                       // 20261104 ZJH 交给面板摆（样子没变原地改值）
    };
    // 20261011 ZJH Q2d-T11：工具流程里选中的是群组 → 工作区按群组出（只露跨边界的连接器；MERLIC：群组不显示耗时）。
    // 先把视图的选中对齐画布（画布的选中信号先到这里、后到视图）：画布选中组外的工具时不能还按旧的群组出
    if (m_pToolFlow) m_pToolFlow->setSelectedNode(m_pCanvas->selectedNode());
    const QString strShown = m_pToolFlow ? m_pToolFlow->selectedNode() : QString();  // 20261031 ZJH 工具流程里此刻选中的
    // 20261031 ZJH 选中的是群组：按群组出工作区
    if (m_pToolFlow && m_pToolFlow->isGroup(strShown)) {
        const QStringList lstMembers = groupMembers(strShown);                       // 20261031 ZJH 群组的成员
        QHash<QString, QStringList> mapExtraP;   // 20261011 ZJH 成员 → 「+」加过的参数
        QHash<QString, QStringList> mapExtraR;   // 20261011 ZJH 成员 → 「+」加过的结果
        // 20261031 ZJH 收齐各成员加过的页签
        for (const QString& strM : lstMembers) {
            mapExtraP.insert(strM, m_mapWsExtraParams.value(strM));  // 20261031 ZJH 成员加过的参数页签
            mapExtraR.insert(strM, m_mapWsExtraResults.value(strM));  // 20261031 ZJH 成员加过的结果页签
        }
        fnShowModel(buildGroupWorkspace(flowEff, m_registry, strShown, lstMembers, mapExtraP, mapExtraR, fnValue, eLayout));  // 20261031 ZJH 按群组建工作区模型
        fnShowSide(buildSideGroupParams(strShown, lstMembers));   // 20261104 ZJH P2a：右栏写「群组没有参数」
        m_pWorkspace->setLastRun(nullptr);    // 20261031 ZJH 群组不显示上一轮结论
        refreshRulesPanel(flowEff, QString());   // 20261111 ZJH S1：群组（工作区按群组出，规则表藏着）：规则表不对着任何节点
        return;  // 20261031 ZJH 群组到此为止
    }
    // 20261031 ZJH 按选中的单个工具建工作区模型
    WsModel wsModel = buildWorkspace(flowEff, m_registry, strNode, m_mapWsExtraParams.value(strNode), m_mapWsExtraResults.value(strNode), fnValue, eLayout);   // 20261104 ZJH P2b：按此刻的排法出
    dropIdleCameraTab(&wsModel);   // 20261111 ZJH 标定 P4：单相机工位读盘的图像源不露「相机」行（卡片与右栏同一口径）
    // 20261104 ZJH P3c（设计 §4 P3「卡尺：图下读数……可选的边几条、位置跟着谁走」）：检测排法里卡尺的读数末尾补两项说明——
    // 可选的边几条（上一轮波形里能选的峰；没有波形「—」）、位置跟随谁（同标题条「跟随：X」那一份 strFollowBase）
    if (eLayout == WsLayout::Field && wsModel.bValid && wsModel.strType == QLatin1String("Caliper")) {
        const QVariantList lstWave = m_mapLastScalars.value(strNode + QStringLiteral(".wave"));   // 20261104 ZJH 上一轮它的波形
        wsModel.vecNotes = caliperReadoutNotes(caliperSelectableEdges(lstWave.isEmpty() ? QVariantMap() : lstWave.first().toMap()), wsModel.strFollowBase);
    }
    WsSideModel side = buildSideParams(flowEff, m_registry, strNode);   // 20261104 ZJH P2a：右栏的判定 / 专家 / 显示三组（没选 = 「还没选工具」）
    // 20261104 ZJH P3a（设计 §4 P3「帧率、帧序号、等帧超时、图像源读哪台进右栏」）：检测排法里选中图像源——它的现场档参数由工具面板的专用卡片摆，
    // 帧率 / 帧序号、等帧超时、图像源读进右栏两组（行出自同一份工作区模型：显隐、小标、开放名同卡片）
    if (eLayout == WsLayout::Field) addSourceSideRows(wsModel, &side);
    fnShowModel(wsModel);   // 20261104 ZJH 交工作区
    fnShowSide(side);       // 20261104 ZJH 交右栏
    refreshRulesPanel(flowEff, strNode);   // 20261111 ZJH S1：计算工具的规则表跟上（换选中、撤销 / 重做、别处改了 rules、限值总表改限都经这里）
    const vision::NodeBrief* pBrief = nullptr;   // 20261011 ZJH 上次在这个工具上的结果
    // 20261031 ZJH 在上一轮结论里找这个工具
    for (const vision::NodeBrief& b : m_vecLastBriefs) {
        if (b.strNode == strNode) pBrief = &b;   // 20261031 ZJH 找到就记下
    }
    m_pWorkspace->setLastRun(pBrief);            // 20261031 ZJH 交给工作区显示
}

namespace {
// 20261015 ZJH Q13c-T3：参数 / 结果的显示名（界面语言；开放项的缺省名字就用它——用户在页签上看到的那个）
QString exposeLabelOf(const vision::ToolRegistry& registry, const QString& strType, const QString& strRef, bool bParam) {
    if (bParam) {   // 20261015 ZJH 参数：规格里的显示名
        for (const abi::ParamSpec& s : registry.paramSpecs(strType)) {  // 20261015 ZJH 逐条参数规格找这个键
            if (s.strKey == strRef) return trTool(s.strLabel.isEmpty() ? s.strKey : s.strLabel);  // 20261015 ZJH 有显示名用显示名（翻成界面语言），没有用键名
        }
        return strRef;   // 20261015 ZJH 规格里没有：用键名
    }
    for (const abi::FieldDesc& f : registry.outputFields(strType)) {   // 20261015 ZJH 结果：自描述里的显示名
        if (f.strName == strRef) return trToolField(f.strDisplay.isEmpty() ? f.strName : f.strDisplay);  // 20261015 ZJH 有显示名用显示名，没有用字段名
    }
    return strRef;   // 20261015 ZJH 自描述里没有：用字段名
}
}   // namespace

// 20261015 ZJH Q13c-T3：所有开放标记写入口的公共守卫——权限够、画布排着的改动已写进方案才放行
// 返回: true = 可以写; false = 已经 failEdit 报过原因
bool FlowEditController::exposeGuard(QString* pWhy) {
    // 20261015 ZJH 开放标记属于流程（随流程文件走、各配方共用），按「编辑流程」权限管
    if (!PermGuard::instance().can(Capability::EditFlow)) return failEdit(tr("当前身份不能改流程（开放参数 / 结果要「编辑流程」权限）"), pWhy);
    // 20261015 ZJH 画布排着的改动先写进方案：开放标记直写方案，节点得先在方案里（刚拖进来的新工具也是）
    if (!flushSync()) return failEdit(tr("画布上的改动没能写进方案（看顶栏上一条提示）：先处理它再开放"), pWhy);
    return true;   // 20261015 ZJH 放行
}

// 20261015 ZJH Q13c-T3：把一组开放项作为一条可撤销命令写进方案（经 LiveExposesCommand → Solution::setNodeExposes）
// 参数: strCur - 草稿名; vecAfter - 这个节点改后的整组; strText - 撤销栈里的说法; pWhy - 被拒原因
// 返回: true = 写成并留在撤销栈; false = 被拒（命令已撤回、不留空命令）
bool FlowEditController::pushExposeCommand(const QString& strCur, const QVector<vision::ExposeItem>& vecAfter, const QString& strText, QString* pWhy) {
    // 20261015 ZJH 读写每次按草稿名现找方案节点：之后改名、应用过，撤销 / 重做仍写对节点（同 LiveParamsCommand）
    auto fnRead = [this, strCur]() -> QVector<vision::ExposeItem> {
        const vision::StationDef* p = m_solution.station(m_strStation);                          // 20261015 ZJH 当前工位
        const QString strL = p ? m_model.liveTargetOf(strCur, p->flow, nullptr) : QString();     // 20261015 ZJH 方案里对应的节点
        const vision::FlowNode* pNode = strL.isEmpty() ? nullptr : p->flow.node(strL);  // 20261015 ZJH 方案节点（找不到为空）
        return pNode ? vision::readNodeExposes(*pNode) : QVector<vision::ExposeItem>();          // 20261015 ZJH 节点不在 = 空组
    };
    auto fnWrite = [this, strCur](const QVector<vision::ExposeItem>& vecItems, QString* pErr) -> bool {  // 20261015 ZJH 写函数：同样按草稿名现找方案节点
        const vision::StationDef* p = m_solution.station(m_strStation);  // 20261015 ZJH 当前工位
        const QString strL = p ? m_model.liveTargetOf(strCur, p->flow, nullptr) : QString();  // 20261015 ZJH 方案里对应的节点名
        if (!PermGuard::instance().can(Capability::EditFlow)) {   // 20261015 ZJH Q13c 评审 A-M8：撤销 / 重做时再核一次权限（降权之后不许重做出一次开放）
            if (pErr) *pErr = tr("当前身份不能改流程（开放参数 / 结果要「编辑流程」权限）");  // 20261015 ZJH 说清缺哪个权限
            return false;  // 20261015 ZJH 写不了：命令记为被拒
        }
        if (strL.isEmpty()) {   // 20261015 ZJH 方案里没有它（删掉了、改名被占了）
            if (pErr) *pErr = tr("「%1」不在方案里").arg(strCur);  // 20261015 ZJH 报草稿名（用户眼里看到的那个）
            return false;  // 20261015 ZJH 写不了：命令记为被拒
        }
        return m_solution.setNodeExposes(m_strStation, strL, vecItems, &m_registry, pErr);   // 20261015 ZJH 核对、置脏、审计、热换运行器清单
    };
    auto* pCmd = new LiveExposesCommand(strText, vecAfter, fnRead, fnWrite);  // 20261015 ZJH 归撤销栈所有，push 之后不 delete
    m_model.pushCommand(pCmd);   // 20261015 ZJH push 立刻 redo
    const QString strRefused = pCmd->refusedReason();   // 20261015 ZJH 被拒的原因（命令还在栈顶，这一句之后不再碰它）
    if (!strRefused.isEmpty()) {   // 20261015 ZJH 被核对拒了：一个字没写——撤回（undo 无可还原）、清掉重做尾巴，不留一条空命令
        m_model.undoStack()->undo();  // 20261015 ZJH 撤回这条空命令（它的 undo 什么都不写）
        dropRedoTail();  // 20261015 ZJH 删掉刚退到重做区的它，免得 Ctrl+Y 又试一次
        refreshFlowList();  // 20261015 ZJH 撤销栈变了，列表与按钮状态跟上
        return failEdit(strRefused, pWhy);  // 20261015 ZJH 顶栏红字说核对原因
    }
    refreshFlowList();   // 20261015 ZJH 工具流程角标、工作区页签标记、「配方参数和结果」页跟上
    return true;  // 20261015 ZJH 写成了
}

// 20261015 ZJH Q13c-T3：开放一个参数 / 结果——缺省类型、缺省名字（显示名撞了加序号）、最小空位号，整组写进方案
// 参数: strNode - 草稿名（群组里是成员）; strRef - 参数键 / 结果字段; bParam - 参数还是结果; pWhy - 失败原因
bool FlowEditController::exposeTool(const QString& strNode, const QString& strRef, bool bParam, QString* pWhy) {
    if (!exposeGuard(pWhy)) return false;   // 20261015 ZJH 权限、草稿进方案
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261015 ZJH 当前工位
    const QString strLive = pDef ? m_model.liveTargetOf(strNode, pDef->flow, nullptr) : QString();   // 20261015 ZJH 方案里对应的节点
    const vision::FlowNode* pLive = strLive.isEmpty() ? nullptr : pDef->flow.node(strLive);  // 20261015 ZJH 方案节点（找不到为空）
    if (!pLive) return failEdit(tr("「%1」不在方案里，开放不了").arg(strNode), pWhy);  // 20261015 ZJH 节点没进方案：开放标记无处可写
    const vision::ExposeKind eKind = bParam ? vision::ExposeKind::Param : vision::ExposeKind::Result;   // 20261015 ZJH 种类
    QVector<vision::ExposeItem> vecNode = vision::readNodeExposes(*pLive);   // 20261015 ZJH 这个节点此刻的一组
    for (const vision::ExposeItem& it : vecNode) {  // 20261015 ZJH 查同一个键是否已开放
        if (it.eKind == eKind && it.strRef == strRef) return failEdit(tr("已经开放过了：「%1」").arg(it.strName), pWhy);   // 20261015 ZJH 同一个键不开放两次
    }
    QString strWhyNot;   // 20261015 ZJH 不能开放的原因（R4 对应表、引用槽）
    const QVector<vision::ExposeType> vecTypes = vision::exposeTypesFor(eKind, pLive->strType, strRef, m_registry, &strWhyNot);  // 20261015 ZJH 这个键能开放成哪些 PLC 类型
    if (vecTypes.isEmpty()) return failEdit(strWhyNot, pWhy);  // 20261015 ZJH 一种都不行：报对应表给的原因
    const QVector<vision::ExposeItem> vecAll = vision::collectExposes(m_solution);   // 20261015 ZJH 全方案已有的（起名、分位号都按全方案）
    vision::ExposeItem item;   // 20261015 ZJH 新的一项
    item.eKind = eKind;  // 20261015 ZJH 参数 / 结果
    item.strRef = strRef;  // 20261015 ZJH 指向的参数键 / 结果字段
    item.eType = vecTypes.first();   // 20261015 ZJH 缺省类型（R4：整数 DINT、浮点 REAL……）
    item.strName = vision::uniqueExposeName(vecAll, exposeLabelOf(m_registry, pLive->strType, strRef, bParam));   // 20261015 ZJH 显示名，撞了加序号
    item.nSlot = vision::nextFreeSlot(vecAll, eKind, item.eType);   // 20261015 ZJH 这个种类 × 类型最小的空位号
    vecNode.push_back(item);  // 20261015 ZJH 追加到这个节点的一组末尾
    const QString strText = bParam ? tr("开放参数「%1」").arg(item.strName) : tr("开放结果「%1」").arg(item.strName);   // 20261015 ZJH 撤销栈里的说法
    if (!pushExposeCommand(strNode, vecNode, strText, pWhy)) return false;  // 20261015 ZJH 核对被拒：原因已报
    // 20261015 ZJH 顶栏告诉用户起的名字、类型与位号，并指明去哪改（20261103 ZJH S1b：配方参数和结果页挪进步骤条「输出」那一页）
    m_pToolBar->setHint(bParam ? tr("已开放为配方参数「%1」（%2 第 %3 位）：改名、改位号在步骤条「输出」那一页")
                                     .arg(item.strName, vision::exposeTypeName(item.eType), QString::number(item.nSlot))  // 20261015 ZJH 填名字、类型名、位号（一次多参数：名字带「%3」也不被替换）
                               : tr("已开放为配方结果「%1」（%2 第 %3 位）：改名、改位号在步骤条「输出」那一页")  // 20261015 ZJH 结果那一支的说法
                                     .arg(item.strName, vision::exposeTypeName(item.eType), QString::number(item.nSlot)),  // 20261015 ZJH 结果同样填三项
                        false);  // 20261015 ZJH 普通提示，不标红
    return true;  // 20261015 ZJH 开放成了
}

namespace {
// 20261015 ZJH Q13c 评审 A-M5：在一个节点的开放项里找要动的那一项——nItem ≥ 0 时按节点内序号（还得种类与引用对得上），否则按种类与引用找第一项；没有 = -1
int findExposeIndex(const QVector<vision::ExposeItem>& vecNode, vision::ExposeKind eKind, const QString& strRef, int nItem) {
    if (nItem >= 0) {   // 20261015 ZJH 给了序号：只认这一项
        if (nItem < vecNode.size() && vecNode[nItem].eKind == eKind && vecNode[nItem].strRef == strRef) return nItem;   // 20261015 ZJH 对得上
        return -1;   // 20261015 ZJH 对不上（页面落后于方案）：不猜
    }
    for (int i = 0; i < vecNode.size(); ++i) {   // 20261015 ZJH 没给序号：第一项
        if (vecNode[i].eKind == eKind && vecNode[i].strRef == strRef) return i;  // 20261015 ZJH 种类与引用都对上：就是它
    }
    return -1;   // 20261015 ZJH 没有
}
}   // namespace

// 20261015 ZJH Q13c-T3：取消开放一个参数 / 结果——只删这一项，别的项名字、位号都不动
bool FlowEditController::unexposeTool(const QString& strNode, const QString& strRef, bool bParam, QString* pWhy, int nItem) {
    if (!exposeGuard(pWhy)) return false;   // 20261015 ZJH 权限、草稿进方案
    const vision::StationDef* pDef = m_solution.station(m_strStation);  // 20261015 ZJH 当前工位
    const QString strLive = pDef ? m_model.liveTargetOf(strNode, pDef->flow, nullptr) : QString();  // 20261015 ZJH 草稿名 → 方案名
    const vision::FlowNode* pLive = strLive.isEmpty() ? nullptr : pDef->flow.node(strLive);  // 20261015 ZJH 方案节点（找不到为空）
    if (!pLive) return failEdit(tr("「%1」不在方案里").arg(strNode), pWhy);  // 20261015 ZJH 节点不在：无可取消
    const vision::ExposeKind eKind = bParam ? vision::ExposeKind::Param : vision::ExposeKind::Result;  // 20261015 ZJH 种类
    QVector<vision::ExposeItem> vecNode = vision::readNodeExposes(*pLive);   // 20261015 ZJH 这个节点此刻的一组
    const int nAt = findExposeIndex(vecNode, eKind, strRef, nItem);         // 20261015 ZJH 要去掉的那一项
    if (nAt < 0) return failEdit(tr("「%1」的「%2」没有开放过").arg(strNode, strRef), pWhy);  // 20261015 ZJH 没找到：说清是哪个工具的哪个键
    const QString strName = vecNode[nAt].strName;   // 20261015 ZJH 先记名字（提示与撤销栈说法用）
    vecNode.remove(nAt);   // 20261015 ZJH 别的项一个不动（位号不前移）
    if (!pushExposeCommand(strNode, vecNode, tr("取消开放「%1」").arg(strName), pWhy)) return false;  // 20261015 ZJH 核对被拒：原因已报
    m_pToolBar->setHint(tr("已取消开放「%1」：它的位号空出来了，别的项不挪").arg(strName), false);  // 20261015 ZJH 说清位号不前移，免得用户担心 PLC 地址错位
    return true;  // 20261015 ZJH 取消成了
}

// 20261015 ZJH Q13c-T4：改一项开放项（改名 / 改位号 / 改类型的公共部分）——页面给方案名与节点内序号，找到那项交 fnEdit 改，没变不压命令
// 参数: strLiveNode - 方案名; nItem - 节点内序号（-1 = 按种类与引用找第一项）; fnEdit - 就地改那一项; fnText - 按改前改后生成撤销栈说法
bool FlowEditController::editExposeItem(const QString& strLiveNode, bool bParam, const QString& strRef, int nItem, const std::function<void(vision::ExposeItem&)>& fnEdit,
                                        const std::function<QString(const vision::ExposeItem&, const vision::ExposeItem&)>& fnText, QString* pWhy) {  // 20261015 ZJH 续行：说法生成函数与失败原因
    if (!exposeGuard(pWhy)) return false;   // 20261015 ZJH 权限、草稿进方案
    const vision::StationDef* pDef = m_solution.station(m_strStation);  // 20261015 ZJH 当前工位
    const vision::FlowNode* pLive = pDef ? pDef->flow.node(strLiveNode) : nullptr;   // 20261015 ZJH 页面给的是方案名
    if (!pLive) return failEdit(tr("「%1」不在当前工位的方案里（别的工位的开放项到那个工位里改）").arg(strLiveNode), pWhy);  // 20261015 ZJH 页面列全方案，只能改当前工位的
    const QString strCur = m_model.curNameOf(strLiveNode);   // 20261015 ZJH 草稿名（命令按它现找方案节点）
    const vision::ExposeKind eKind = bParam ? vision::ExposeKind::Param : vision::ExposeKind::Result;  // 20261015 ZJH 种类
    QVector<vision::ExposeItem> vecNode = vision::readNodeExposes(*pLive);  // 20261015 ZJH 这个节点此刻的一组
    const int nAt = findExposeIndex(vecNode, eKind, strRef, nItem);        // 20261015 ZJH 要改的那一项
    if (nAt < 0) return failEdit(tr("「%1」的「%2」没有开放过").arg(strLiveNode, strRef), pWhy);  // 20261015 ZJH 没找到这一项
    const vision::ExposeItem before = vecNode[nAt];   // 20261015 ZJH 改前（撤销栈说法）
    fnEdit(vecNode[nAt]);                             // 20261015 ZJH 改
    if (vision::exposesToJson({before}) == vision::exposesToJson({vecNode[nAt]})) return true;   // 20261015 ZJH 没变：不压命令
    return pushExposeCommand(strCur, vecNode, fnText(before, vecNode[nAt]), pWhy);  // 20261015 ZJH 整组写回（核对撞名 / 撞位号在这里拦）
}

// 20261015 ZJH Q13c-T4：开放项改名（页面上编辑名字列）
bool FlowEditController::renameExpose(const QString& strLiveNode, bool bParam, const QString& strRef, const QString& strName, QString* pWhy, int nItem) {
    const QString strNew = strName.trimmed();   // 20261015 ZJH 两头空白不算
    if (strNew.isEmpty()) return failEdit(tr("名字不能为空"), pWhy);  // 20261015 ZJH 空名字 PLC 文档里认不出：拒绝
    // 20261015 ZJH 改名函数：把名字换成新的；说法函数：写「旧名 → 新名」
    return editExposeItem(strLiveNode, bParam, strRef, nItem, [&strNew](vision::ExposeItem& it) { it.strName = strNew; },
                          [](const vision::ExposeItem& a, const vision::ExposeItem& b) { return tr("开放项改名「%1」→「%2」").arg(a.strName, b.strName); }, pWhy);  // 20261015 ZJH a = 改前，b = 改后
}

// 20261015 ZJH Q13c-T4：开放项改位号（页面上编辑位号列）
bool FlowEditController::setExposeSlot(const QString& strLiveNode, bool bParam, const QString& strRef, int nSlot, QString* pWhy, int nItem) {
    if (nSlot < 0 || nSlot > vision::kExposeMaxSlot) return failEdit(tr("位号要填 0–%1 的整数").arg(vision::kExposeMaxSlot), pWhy);  // 20261015 ZJH Q13c 评审 A-Q5：0–255
    // 20261015 ZJH 改位号函数：换成新位号；撞位号由方案核对拦
    return editExposeItem(strLiveNode, bParam, strRef, nItem, [nSlot](vision::ExposeItem& it) { it.nSlot = nSlot; },
                          [](const vision::ExposeItem& a, const vision::ExposeItem& b) {  // 20261015 ZJH 撤销栈说法：名字 + 旧位号 → 新位号
                              // 20261015 ZJH Q13c 评审 A-M4：一次多参数 arg（名字带「%2」也不被替换）
                              return tr("「%1」改位号 %2 → %3").arg(a.strName, QString::number(a.nSlot), QString::number(b.nSlot));
                          }, pWhy);  // 20261015 ZJH 失败原因透传
}

// 20261015 ZJH Q13c 评审 B-I2：开放项改类型（页面上类型下拉）——原位号在新类型里被别的项占了就换成新类型的最小空位
bool FlowEditController::setExposeType(const QString& strLiveNode, bool bParam, const QString& strRef, const QString& strType, QString* pWhy, int nItem) {
    vision::ExposeType eType = vision::ExposeType::Real;   // 20261015 ZJH 新类型
    if (!vision::exposeTypeFromName(strType, &eType)) return failEdit(tr("认不得的类型：%1").arg(strType), pWhy);   // 20261015 ZJH 写错了
    const vision::ExposeKind eKind = bParam ? vision::ExposeKind::Param : vision::ExposeKind::Result;   // 20261015 ZJH 种类
    // 20261015 ZJH 全方案里除这一项之外的（判新类型下原位号撞不撞、取空位都按它们）
    QVector<vision::ExposeItem> vecOthers;
    QHash<QString, int> mapNo;   // 20261015 ZJH 「工位 | 节点」→ 已数到第几项（认出这一项）
    bool bSkipped = false;       // 20261015 ZJH 这一项跳过了没有
    for (const vision::ExposeItem& it : vision::collectExposes(m_solution)) {  // 20261015 ZJH 全方案逐项（收齐顺序与节点内顺序一致）
        const int nNo = mapNo[it.strStation + QLatin1Char('|') + it.strNode]++;   // 20261015 ZJH 节点内序号
        // 20261015 ZJH 是不是要改的这一项：还没跳过过、当前工位、同节点、同种类同引用，给了序号还要序号对上
        const bool bThis = !bSkipped && it.strStation == m_strStation && it.strNode == strLiveNode && it.eKind == eKind && it.strRef == strRef && (nItem < 0 || nNo == nItem);
        if (bThis) { bSkipped = true; continue; }   // 20261015 ZJH 这一项本身不算
        vecOthers.push_back(it);  // 20261015 ZJH 别的项收进「其余」
    }
    // 20261015 ZJH 改法：换类型，原位号在新类型里被占就挪到最小空位；说法：旧类型#位号 → 新类型#位号
    return editExposeItem(strLiveNode, bParam, strRef, nItem, [eType, &vecOthers](vision::ExposeItem& it) {
        it.eType = eType;   // 20261015 ZJH 换类型
        bool bTaken = false;   // 20261015 ZJH 原位号在新类型里有没有被占
        for (const vision::ExposeItem& o : vecOthers) bTaken = bTaken || (o.eKind == it.eKind && o.eType == eType && o.nSlot == it.nSlot);  // 20261015 ZJH 同种类、新类型、同位号 = 占了
        if (bTaken) it.nSlot = vision::nextFreeSlot(vecOthers, it.eKind, eType);   // 20261015 ZJH 被占：取新类型的最小空位
    }, [](const vision::ExposeItem& a, const vision::ExposeItem& b) {   // 20261015 ZJH 撤销栈说法：名字 + 旧类型 → 新类型（位号变了一并说）
        return tr("「%1」改类型 %2#%3 → %4#%5").arg(a.strName, vision::exposeTypeName(a.eType), QString::number(a.nSlot), vision::exposeTypeName(b.eType), QString::number(b.nSlot));  // 20261015 ZJH 多参数 arg 一次填完
    }, pWhy);   // 20261015 ZJH 类型对不上（不在这一项能开放成的类型里）由方案核对拦
}

// 20261015 ZJH Q13c-T4：按方案与最近一轮的值重建「配方参数和结果」页
void FlowEditController::refreshExposePage() {
    if (!m_pExposePage) return;   // 20261015 ZJH 还没建（构造早期）
    QHash<QString, QVector<vision::ExposedValue>> mapValues = m_mapLastExposed;   // 20261015 ZJH 产线最近一轮
    if (m_bLocalResult) mapValues.insert(m_strStation, localExposedValues());     // 20261015 ZJH 本地结果态：当前工位按这次试跑
    m_pExposePage->setModel(buildExposePage(m_solution, m_strStation, &m_registry, mapValues));  // 20261015 ZJH 纯函数建模型，页面只管显示
}

// 20261015 ZJH Q13c-T4：本地试跑的开放结果值——把试跑记下的标量拼回结果表，再用工位线程同一个抄法抄
QVector<vision::ExposedValue> FlowEditController::localExposedValues() const {
    // 20261015 ZJH Q13c 变异 C16：按草稿名抄、交回方案名（原来交回的是草稿名：草稿里改了名还没进方案时，页面按方案名认不出这一项）
    return localExposedValuesOf(vision::stationResultExposes(m_solution, m_strStation), m_mapFullScalars,   // 20261111 ZJH S4 评审 I3：整组那一份（只跑第 k 个的不当整组结论）
                                [this](const QString& strLive) { return m_model.curNameOf(strLive); });   // 20261015 ZJH 方案名 → 草稿名
}

// 20261031 ZJH 工作区改一个参数：过锁、权限、同步与引用闸，作为一条可撤销命令写进方案，必要时自动重跑
bool FlowEditController::setParamValue(const QString& strNode, const QString& strKey, const QVariant& value, QString* pWhy) {
    const vision::FlowNode* pNode = m_model.flow().node(strNode);   // 20261011 ZJH 草稿里的节点
    if (!pNode) return failEdit(tr("「%1」不在流程里").arg(strNode), pWhy);  // 20261031 ZJH 工具不在草稿里：失败
    // 20261031 ZJH 参数锁定：用显示名说原因
    if (pNode->paramLocked(strKey)) {
        QString strLabel = strKey;   // 20261021 ZJH Q17 评审 B-F20：写参数显示名（原来写原键）
        // 20261031 ZJH 在规格里找这个键
        for (const abi::ParamSpec& spec : m_registry.paramSpecs(pNode->strType)) {
            // 20261031 ZJH 找到这个键就换成它的显示名（按界面语言）
            if (spec.strKey == strKey && !spec.strLabel.isEmpty()) strLabel = trTool(spec.strLabel);
        }
        return failEdit(tr("「%1」的参数「%2」锁定").arg(strNode, strLabel), pWhy);            // 20261031 ZJH 顶栏红字说参数锁定
    }
    if (!PermGuard::instance().can(Capability::EditParams)) return failEdit(tr("当前身份不能改参数"), pWhy);  // 20261031 ZJH 没有改参数权限：拒绝
    if (!flushSync()) return failEdit(tr("画布上的改动没能写进方案（看顶栏上一条提示）：先处理它再改参数"), pWhy);   // 20261011 ZJH Q2b 评审 I7
    // 20261021 ZJH Q17 评审 B-F3：引用槽（发送模板、判定规则、多张输入图……）写之前过引用闸——原来只有右栏面板管这一道
    bool bRefSlot = false;   // 20261021 ZJH 这个键是不是引用槽
    // 20261031 ZJH 在全部引用槽里找这个键（不限类型的槽或类型对得上的）
    for (const vision::NodeRefSlot& slot : vision::nodeRefSlots()) {
        if (slot.strKey == strKey && (slot.strType.isEmpty() || slot.strType == pNode->strType)) bRefSlot = true;  // 20261031 ZJH 是引用槽就记下
    }
    // 20261031 ZJH 引用槽：写之前过引用闸
    if (bRefSlot) {
        const vision::StationDef* pDefNow = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位在方案里的那一份
        const QString strLiveG = pDefNow ? m_model.liveTargetOf(strNode, pDefNow->flow, nullptr) : QString();   // 20261021 ZJH 同步过了：方案名
        // 20261031 ZJH 闸拦下时：给「仍然写入」挂上重试
        if (!strLiveG.isEmpty() && refGateRefuses(pDefNow->flow, strLiveG, strKey, value.toString(), pWhy, [this, strNode, strKey, value] {
                setParamValue(strNode, strKey, value, nullptr);   // 20261021 ZJH 「仍然写入」：同一条写路再走一遍（闸放行）
                refreshWorkspace();  // 20261031 ZJH 重试之后页签按方案里的值重摆
            })) {
            refreshWorkspace();   // 20261021 ZJH 页签回到方案里的值
            return false;         // 20261031 ZJH 拦下：不写
        }
    }
    LiveParamsCommand* pCmd = makeLiveParamCommand(strNode, strKey, value);  // 20261031 ZJH 造一条单键写参的可撤销命令
    m_model.pushCommand(pCmd);   // 20261011 ZJH push 立刻 redo：写方案（校验 / 钳位 / 热更新 / 审计），可撤销
    // 20261031 ZJH 被拒或有写不进的行：算失败
    if (!pCmd->refusedReason().isEmpty() || !pCmd->failedLines().isEmpty()) {
        refreshWorkspace();   // 20261011 ZJH 页签回到方案里的值
        // 20261031 ZJH 有拒绝原因说原因，否则列出写不进的那几行
        return failEdit(pCmd->refusedReason().isEmpty() ? pCmd->failedLines().join(tr("；")) : pCmd->refusedReason(), pWhy);
    }
    scheduleAutoRun(strNode);   // 20261011 ZJH 本地结果态下改参自动重跑（同面板）
    refreshWorkspace();         // 20261011 ZJH 页签显示钳位后的值
    return true;                // 20261031 ZJH 写成功
}

// 20261101 ZJH F2：几个键一次写进方案（见头文件）
bool FlowEditController::writeParamsLive(const QString& strNode, const abi::ParamSet& params, const QString& strCmdText, const QString& strHint, QString* pWhy) {
    const vision::FlowNode* pNode = m_model.flow().node(strNode);   // 20261101 ZJH 草稿里的节点
    if (!pNode) return failEdit(tr("「%1」不在流程里").arg(strNode), pWhy);   // 20261101 ZJH 不在：失败
    // 20261101 ZJH 要写的键有一个锁着就整批不写（同单键写的口径）
    for (const QString& strKey : params.keys()) {
        if (pNode->paramLocked(strKey)) return failEdit(tr("「%1」的参数「%2」锁定").arg(strNode, strKey), pWhy);   // 20261101 ZJH 锁着：失败
    }
    if (!PermGuard::instance().can(Capability::EditParams)) return failEdit(tr("当前身份不能改参数"), pWhy);   // 20261101 ZJH 没有改参数权限：失败
    // 20261101 ZJH 刚插进来的工具要先进方案（命令直写方案）
    if (!flushSync()) return failEdit(tr("画布上的改动没能写进方案（看顶栏上一条提示）：先处理它再改参数"), pWhy);
    LiveParamsCommand* pCmd = makeLiveParamsCommand(strNode, params);   // 20261101 ZJH 多键一条命令（整批校验、工位只热更新一次）
    pCmd->setText(strCmdText);   // 20261101 ZJH 撤销栈里认得出是哪一步
    m_model.pushCommand(pCmd);   // 20261101 ZJH push 立刻 redo：写方案，可撤销
    // 20261101 ZJH 被拒或有写不进的：失败（页签回到方案里的值）
    if (!pCmd->refusedReason().isEmpty() || !pCmd->failedLines().isEmpty()) {
        refreshWorkspace();   // 20261101 ZJH 页签与黄条回到方案里的值
        return failEdit(pCmd->refusedReason().isEmpty() ? pCmd->failedLines().join(tr("；")) : pCmd->refusedReason(), pWhy);   // 20261101 ZJH 说原因
    }
    scheduleAutoRun(strNode);              // 20261101 ZJH 本地结果态下改参自动重跑（同面板）
    refreshWorkspace();                    // 20261101 ZJH 页签与黄条跟上
    m_pToolBar->setHint(strHint, false);   // 20261101 ZJH 顶栏说做了什么
    return true;                           // 20261101 ZJH 写成了
}

// ---- 20261101 ZJH P2（用户 11-01 现场走查「输出在界面上能配完」）：PLC 读 / 写的通道 ----

// 20261101 ZJH P2-1：通道下拉选了一个（见头文件）
bool FlowEditController::choosePlcChannel(const QString& strNode, const QString& strChannel, QString* pWhy) {
    const vision::FlowNode* pDraft = m_model.flow().node(strNode);   // 20261101 ZJH 草稿里的节点
    const bool bSend = pDraft && isSendTool(pDraft->strType);   // 20261101 ZJH P2 追加：发送结果（候选是文本 / ASCII 通道）
    if (!pDraft || (!isPlcTool(pDraft->strType) && !bSend)) return failEdit(tr("「%1」不是 PLC 读 / 写或发送结果").arg(strNode), pWhy);   // 20261101 ZJH 不在 / 不是这三种
    // 20261101 ZJH 写之前再核一次候选（下拉给的可能已过时：别处刚改了 comm 段）
    if (bSend && !sendChannels(m_solution.comm).contains(strChannel)) {
        return failEdit(tr("通道「%1」不在方案里，或不能发报文：在下拉里重选，没有就要在方案文件的通信配置里加").arg(strChannel), pWhy);   // 20261101 ZJH 说原因
    }
    if (!bSend && !plcWordChannels(m_solution.comm).contains(strChannel)) {
        return failEdit(tr("通道「%1」不在方案里，或不能读写寄存器：在下拉里重选，没有就选「新建 PLC 通道…」").arg(strChannel), pWhy);   // 20261101 ZJH 说原因
    }
    abi::ParamSet ps;                                     // 20261101 ZJH 要写的键值
    ps.set(QStringLiteral("channel"), strChannel);        // 20261101 ZJH 通道 = 选的那个
    // 20261101 ZJH 一步撤销（锁、权限、先同步都在里面）
    return writeParamsLive(strNode, ps, tr("选通道「%1」").arg(strChannel), tr("「%1」的通道改成了「%2」").arg(strNode, strChannel), pWhy);
}

// 20261101 ZJH P2-2：新建 PLC 通道（见头文件）
bool FlowEditController::createPlcChannel(const QString& strNode, QString* pWhy) {
    const vision::FlowNode* pDraft = m_model.flow().node(strNode);   // 20261101 ZJH 草稿里的节点
    if (!pDraft || !isPlcTool(pDraft->strType)) return failEdit(tr("「%1」不是 PLC 读 / 写").arg(strNode), pWhy);   // 20261101 ZJH 不在 / 不是 PLC 工具
    // 20261101 ZJH 通道表是方案的结构（各配方共用、改了要重装运行）：按「编辑流程」权限管
    if (!PermGuard::instance().can(Capability::EditFlow)) return failEdit(tr("当前身份不能新建通道（要「编辑流程」权限）"), pWhy);
    if (pDraft->paramLocked(QStringLiteral("channel"))) return failEdit(tr("「%1」的参数「通道」锁定").arg(strNode), pWhy);   // 20261101 ZJH 选不进去就不建
    PlcChannelForm form;   // 20261101 ZJH 对话框交回的表单
    // 20261107 ZJH 开框与核（权限、通信校验、缺省名、对话框、再核）拆进 askPlcChannel：对位 ⑤ 页同一段。取消：什么都不动、不报错（*pWhy 空）
    if (!askPlcChannel(&form, pWhy)) return false;
    if (!flushSync()) return failEdit(tr("画布上的改动没能写进方案（看顶栏上一条提示）：先处理它再新建通道"), pWhy);   // 20261101 ZJH 刚插进来的节点要先进方案
    const QJsonObject commBefore = m_solution.comm;                                         // 20261101 ZJH 改前
    const QJsonObject commAfter = commWithChannel(commBefore, plcChannelJson(form));        // 20261101 ZJH 改后：末尾加这一条
    const QString strName = form.strName.trimmed();                                         // 20261101 ZJH 新通道名
    if (m_pUndoSession) m_pUndoSession->checkUntouched();   // 20261101 ZJH 之前的栈外写入：清栈（不并进这一步）
    // 20261101 ZJH 读 / 写方案的 comm 段：写 = 换段、置脏、审计、运行侧跟上（同改流程：产线在跑停手 1.5 s 重装、停着等「启动」）、工作区候选跟上
    auto fnRead = [this]() { return m_solution.comm; };
    auto fnWrite = [this](const QJsonObject& comm) { writeCommSection(comm, true); };   // 20261107 ZJH 写法拆进 writeCommSection（对位 ⑤ 页同一段）
    QUndoStack* pStack = m_model.undoStack();   // 20261101 ZJH 草稿的撤销栈（接了会话就是会话的栈）
    pStack->beginMacro(tr("新建 PLC 通道「%1」").arg(strName));   // 20261101 ZJH 一个宏：写 comm 段 + 选进节点，一次 Ctrl+Z 一起撤
    m_model.pushCommand(new LiveCommCommand(tr("新建 PLC 通道「%1」").arg(strName), commBefore, commAfter, fnRead, fnWrite));   // 20261101 ZJH push 立刻 redo：写进方案
    abi::ParamSet psCh;                                       // 20261101 ZJH 选进节点要写的键值
    psCh.set(QStringLiteral("channel"), strName);             // 20261101 ZJH 通道 = 新建的那条
    LiveParamsCommand* pCmd = makeLiveParamsCommand(strNode, psCh);   // 20261101 ZJH 选进节点（校验 / 热更新 / 审计同别的参数）
    pCmd->setText(tr("选通道「%1」").arg(strName));   // 20261101 ZJH 撤销栈里的说法
    m_model.pushCommand(pCmd);                        // 20261101 ZJH push 立刻 redo：写进方案
    const QString strRefused = !pCmd->refusedReason().isEmpty() ? pCmd->refusedReason() : pCmd->failedLines().join(tr("；"));   // 20261101 ZJH 选进去被拒的原因
    pStack->endMacro();   // 20261101 ZJH 收口
    // 20261101 ZJH 选不进去：整宏撤回（通道也不留），不许被重做
    if (!strRefused.isEmpty()) {
        pStack->undo();    // 20261101 ZJH 撤回
        dropRedoTail();    // 20261101 ZJH 截掉重做尾巴
        refreshWorkspace();   // 20261101 ZJH 工作区回到方案里的样子
        return failEdit(tr("没有新建通道：%1").arg(strRefused), pWhy);   // 20261101 ZJH 说原因
    }
    refreshWorkspace();   // 20261101 ZJH 通道格写新名字
    // 20261101 ZJH 顶栏说建了什么、选进了谁、怎么撤
    m_pToolBar->setHint(tr("已新建 PLC 通道「%1」（%2）并选进「%3」（Ctrl+Z 可撤回）").arg(strName, plcChannelSummary(form), strNode), false);
    return true;   // 20261101 ZJH 建成了
}

// 20261107 ZJH 「新建 PLC 通道」开框与核，不写方案（见头文件；原 createPlcChannel 前半段原样挪来）
bool FlowEditController::askPlcChannel(PlcChannelForm* pForm, QString* pWhy) {
    if (pWhy) pWhy->clear();   // 20261107 ZJH 取消时 *pWhy 必须是空的（调用方据此分「取消」与「被拒」）
    // 20261101 ZJH 通道表是方案的结构（各配方共用、改了要重装运行）：按「编辑流程」权限管
    if (!PermGuard::instance().can(Capability::EditFlow)) return failEdit(tr("当前身份不能新建通道（要「编辑流程」权限）"), pWhy);
    if (!m_fnCommCheck) return failEdit(tr("没接通信校验（组合根还没接上）：现在不能新建通道"), pWhy);   // 20261101 ZJH 不拿没校验过的配置改方案
    const QString strDefault = nextPlcChannelName(m_solution.comm);   // 20261101 ZJH 缺省名字：PLC1 起自增不撞名
    PlcChannelForm form;   // 20261101 ZJH 对话框交回的表单
    bool bOk = false;      // 20261101 ZJH 点了「新建」
    // 20261101 ZJH 用例注入的钩子：不真弹
    if (m_fnPlcChannelDialog) {
        bOk = m_fnPlcChannelDialog(m_solution.comm, strDefault, &form);
    } else {   // 20261101 ZJH 真弹一级小对话框（校验不过红字、不关框）
        PlcChannelDialog dlg(m_solution.comm, strDefault, m_fnCommCheck, m_pWorkspace ? m_pWorkspace->window() : nullptr);
        bOk = dlg.exec() == QDialog::Accepted;   // 20261101 ZJH 点了「新建」且过了校验
        if (bOk) form = dlg.form();              // 20261101 ZJH 取表单
    }
    if (!bOk) return false;   // 20261107 ZJH 取消：什么都不动、不报错（*pWhy 上面清过）
    // 20261101 ZJH 再核一遍（框里核过；钩子交回的、框开着期间方案的 comm 段被别处改了的，都在这里拦）
    QString strField;   // 20261101 ZJH 错的是哪一项（这里只要原因）
    const QString strProblem = plcChannelProblem(form, m_solution.comm, m_fnCommCheck, &strField);
    if (!strProblem.isEmpty()) return failEdit(tr("没有新建通道：%1").arg(strProblem), pWhy);   // 20261101 ZJH 说原因
    if (pForm) *pForm = form;   // 20261107 ZJH 交回表单
    return true;                // 20261107 ZJH 点了「新建」且核过
}

// 20261107 ZJH 方案 comm 段换成这一份（见头文件；原 createPlcChannel 里的写函数原样挪来，运行侧跟不跟由调用方定）
void FlowEditController::writeCommSection(const QJsonObject& comm, bool bRuntimeFollow) {
    const QStringList lstFrom = plcWordChannels(m_solution.comm);   // 20261101 ZJH 改前的 PLC 通道（审计）
    m_solution.comm = comm;                                         // 20261101 ZJH 换段
    m_solution.markDirty();                                         // 20261101 ZJH 置脏：关窗 / 换型 / 保存时落盘
    // 20261101 ZJH 留痕：改前改后的 PLC 通道
    foundation::Audit::record(QStringLiteral("通信通道"), lstFrom.join(QStringLiteral("、")), plcWordChannels(comm).join(QStringLiteral("、")));   // i18n: skip（审计照旧中文）
    if (bRuntimeFollow) {           // 20261107 ZJH 调用方不自己重装：编辑器挑时机让运行跟上
        m_bRebuildPending = true;   // 20261101 ZJH 运行侧还按旧的通道表：欠一次重装
        scheduleRuntimeFollow();    // 20261101 ZJH 挑时机让运行跟上
    }
    refreshWorkspace();             // 20261101 ZJH 通道下拉的候选跟上
    emit commChanged();             // 20261107 ZJH 宿主让六步页的通道候选与说明行跟上
}

// 20261031 ZJH 安排一次画布到方案的同步（合并同一轮的多次改动）
void FlowEditController::scheduleSync() {
    // 同一轮事件里的几次改动（骨架向导一次加好几个节点再连线、删中间节点连带回绑）合成一次同步：
    // 0 ms 单发计时器，事件循环转回来时只跑一趟 applyTopology，审计里也只记一条
    if (m_pSyncTimer) m_pSyncTimer->start();
}

// 20261031 ZJH 把排着的同步当场做掉。草稿没能进方案返回假
bool FlowEditController::flushSync() {
    // 排着的同步当场做掉：换工位、换型、关窗、启动、属性面板要显示刚拖进来的节点之前，方案必须已经是画布这一份。
    // 没有要同步的时候 applyTopology 第一步就返回，调多少次都无害
    return applyTopology();   // 20261011 ZJH Q2b 评审 I7：没东西可同步或同步成了 = 真；草稿没能进方案 = 假
}

// 20261031 ZJH 截掉撤销栈的重做尾巴
void FlowEditController::dropRedoTail() {
    // 20261011 ZJH 推一条作废的空命令：QUndoStack::push 在顶层先删掉索引之后的全部命令，再因作废把它自己丢掉——重做尾巴就没了
    auto* pNop = new QUndoCommand();
    pNop->setObsolete(true);  // 20261031 ZJH 作废：入栈后自己被丢掉
    m_model.undoStack()->push(pNop);  // 20261031 ZJH 入栈时先删掉索引之后的命令
}

// 20261031 ZJH 引用闸：这次改动会新引入引用错误就拦下并说原因；给了重试时在顶栏挂「仍然写入」。拦下返回真
bool FlowEditController::refGateRefuses(const vision::Flow& flowCheck, const QString& strNode, const QString& strKey, const QString& strValue, QString* pWhy,
                                        std::function<void()> fnRetry) {
    if (m_bGateBypass) return false;   // 20261021 ZJH Q17-P1：用户点了「仍然写入」：这一次放行
    const QVector<vision::RefIssue> vecNew = vision::newRefErrorsForEdit(flowCheck, strNode, strKey, strValue, m_registry);   // 20261011 ZJH 新引入的引用错误
    if (vecNew.isEmpty()) return false;   // 20261011 ZJH 不引入新错：放行
    const QString strIssue = vision::describeRefIssue(vecNew.first(), flowCheck, m_registry);  // 20261031 ZJH 第一条问题的描述
    if (!fnRetry) {   // 20261021 ZJH 没给重试（别的入口）：只说原因
        failEdit(tr("这样改会让「%1」的引用出错：%2").arg(strNode, strIssue), pWhy);                        // 20261031 ZJH 顶栏红字说会引入的引用错误
        return true;  // 20261031 ZJH 拦下
    }
    failEdit(tr("这样改会让「%1」的引用出错：%2（要坚持就点「仍然写入」）").arg(strNode, strIssue), pWhy);    // 20261031 ZJH 顶栏红字说原因，并提示能坚持写入
    const quint64 nGen = m_nGateGen;            // 20261021 ZJH Q17 评审 A-4：拦下那一刻的载入代号与工位
    const QString strGateStation = m_strStation;                      // 20261031 ZJH 拦下那一刻的工位
    m_pToolBar->setHintAction(tr("仍然写入"), [this, fnRetry, nGen, strGateStation] {   // 20261021 ZJH Q17-P1：替代原来「去右栏改」——右栏拿掉之后工作区是唯一的入口
        if (nGen != m_nGateGen || strGateStation != m_strStation) {   // 20261021 ZJH 换过工位 / 方案 / 撤销过：那次拦下的已不是眼前这份
            m_pToolBar->setHint(tr("那次被拦下的改动已作废（工位或方案变过）：要改请重新操作"), false);         // 20261031 ZJH 说那次改动已作废
            return;  // 20261031 ZJH 不重试
        }
        const bool bOld = m_bGateBypass;  // 20261031 ZJH 记下原来的放行标志
        m_bGateBypass = true;             // 20261031 ZJH 这一次放行
        fnRetry();                        // 20261031 ZJH 走同一条写路再写一遍
        m_bGateBypass = bOld;             // 20261031 ZJH 恢复放行标志
    });
    return true;   // 20261011 ZJH 拦下
}

// 20261021 ZJH Q17-P1（取舍 D-b）：「+」加 / 收起页签。节点已在方案里：读改写节点附加键 wsTabs（置脏，不进撤销栈）；
// 还只是草稿（刚拖进来、同步没成）：先记会话，等它进了方案再加一次就存进去
void FlowEditController::changeWsTabs(const QString& strNode, const QString& strParam, const QString& strResult, bool bAdd) {
    auto fnApply = [&](QStringList& lst, const QString& strItem) {   // 20261021 ZJH 加（不重复）或去掉
        if (strItem.isEmpty()) return;  // 20261031 ZJH 空项不处理
        // 20261031 ZJH 加：不重复加
        if (bAdd) {
            if (!lst.contains(strItem)) lst << strItem;              // 20261031 ZJH 没有才加
        } else {                        // 20261031 ZJH 去掉
            lst.removeAll(strItem);  // 20261031 ZJH 删掉所有同名项
        }
    };
    const vision::StationDef* pDef = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位在方案里的那一份
    const QString strLive = pDef ? m_model.liveTargetOf(strNode, pDef->flow, nullptr) : QString();   // 20261021 ZJH 方案里对应的节点
    const vision::FlowNode* pLive = strLive.isEmpty() ? nullptr : pDef->flow.node(strLive);          // 20261031 ZJH 方案里的这个节点
    // 20261031 ZJH 节点已在方案里：读改写它的页签附加键
    if (pLive) {
        QStringList lstP, lstR;   // 20261021 ZJH 节点上此刻存的
        vision::readNodeWsTabs(*pLive, &lstP, &lstR);  // 20261031 ZJH 读出节点上存的参数页签与结果页签
        fnApply(lstP, strParam);                       // 20261031 ZJH 改参数页签表
        fnApply(lstR, strResult);                      // 20261031 ZJH 改结果页签表
        QString strErr;  // 20261031 ZJH 写不进去的原因
        // 20261031 ZJH 写回方案，失败时顶栏红字
        if (!m_solution.setNodeWsTabs(m_strStation, strLive, lstP, lstR, &strErr)) m_pToolBar->setHint(strErr, true);
    }
    fnApply(m_mapWsExtraParams[strNode], strParam);     // 20261021 ZJH 会话里也照改（草稿节点靠它；方案节点收起时也得从这里去掉）
    fnApply(m_mapWsExtraResults[strNode], strResult);   // 20261031 ZJH 结果页签也在会话里照改
    if (!bAdd) {   // 20261021 ZJH 收起：会话里的老记录一并清掉（不然收不掉）
        m_mapWsExtraParams[strNode].removeAll(strParam);  // 20261031 ZJH 会话里的参数页签去掉
        m_mapWsExtraResults[strNode].removeAll(strResult);  // 20261031 ZJH 会话里的结果页签去掉
    }
    refreshWorkspace();  // 20261031 ZJH 工作区按新页签重摆
}

// 20261021 ZJH Q17-P1（取舍 D-c）：属性面板对准这个节点（草稿名 → 方案名）；节点还没进方案就先同步
bool FlowEditController::ensurePanelOn(const QString& strNode) {
    if (!flushSync()) return failEdit(tr("画布上的改动没能写进方案（看顶栏上一条提示）：先处理它"), nullptr);  // 20261031 ZJH 先同步，写不进方案就失败
    const vision::StationDef* pDef = m_solution.station(m_strStation);              // 20261031 ZJH 当前工位在方案里的那一份
    const QString strLive = pDef ? m_model.liveTargetOf(strNode, pDef->flow, nullptr) : QString();  // 20261031 ZJH 草稿名换成方案里的名字
    // 20261031 ZJH 方案里没有这个节点：失败
    if (strLive.isEmpty() || !pDef->flow.node(strLive)) return failEdit(tr("「%1」不在方案里").arg(strNode), nullptr);
    // 20261031 ZJH 面板没对准它：换过去
    if (m_pProps->station() != m_strStation || m_pProps->node() != strLive) showPanelNode(m_strStation, strLive);
    return true;  // 20261031 ZJH 面板已对准
}

// 20261021 ZJH Q17-P1（设计 R1）：数值写成之后方案里的值与要写的不同 = 被校验钳了（范围、奇数掩码……）：顶栏说改成了多少
// 20261104 ZJH P2a：数值改值的共用入口（工作区数值页签、整页右栏数值行）——写进方案（一步撤销、同键连续改按现有规则合并），被钳了顶栏说改成多少
void FlowEditController::onWsValueEdited(QString strNode, QString strKey, double dValue) {
    if (setParamValue(strNode, strKey, dValue, nullptr)) hintCorrection(strNode, strKey, dValue);   // 20261021 ZJH Q17-P1：被钳了说一句
}

// 20261104 ZJH P2a：别的种类改值的共用入口（工作区下拉 / 开关 / 文字 / 路径页签、整页右栏同种类的行）——与数值同一条写路（撤销、权限、锁、热更新、审计、自动重跑）
void FlowEditController::onWsParamEdited(QString strNode, QString strKey, QVariant value) {
    setParamValue(strNode, strKey, value, nullptr);   // 20261021 ZJH Q17 变异 E15：钳位提示只管数值（数值走 valueEdited 那条），这里不调
}

// 20261104 ZJH P3a：右栏数值行改值——工位属性的行（等帧超时）走工位写路（组合根写方案、整份重装、一步撤销）；其余同工作区数值页签
void FlowEditController::onSideValueEdited(QString strNode, QString strKey, double dValue) {
    if (strKey == QLatin1String(kWsStationTimeoutKey)) {    // 20261104 ZJH 等帧超时
        QString strWhy;                                     // 20261104 ZJH 没改成的原因
        // 20261104 ZJH 没改成：顶栏说（行由面板按模型摆回原值）；改成了：右栏、ⓘ 下一拍跟上（组合根重铺时已摆过就不再摆）
        if (!editStationTimeout(static_cast<int>(std::lround(dValue)), &strWhy) && !strWhy.isEmpty()) m_pToolBar->setHint(strWhy, true);
        return;                                             // 20261104 ZJH 不是工具参数：不走改参那条路
    }
    onWsValueEdited(strNode, strKey, dValue);   // 20261104 ZJH 工具参数：同工作区数值页签
}

// 20261104 ZJH P3a：右栏别的种类改值——图像源「读哪台」走原来相机区下拉那一条（方案里别的相机先加进本工位、「新增一台相机…」给工位加一台：结构、一步撤销）；
// 其余同工作区页签
void FlowEditController::onSideParamEdited(QString strNode, QString strKey, QVariant value) {
    if (strKey == QLatin1String("camera") && nodeTypeOf(strNode) == QLatin1String("ImageSource")) {   // 20261104 ZJH 图像源读哪台
        const QString strCamera = value.toString();   // 20261104 ZJH 选的那一项（空 = 第一台）
        if (strCamera == SourceCameraPanel::newCameraTag()) onSourceNewCamera(strNode);   // 20261103 ZJH 新增一台：交结构那一跳
        else onSourceCameraChosen(strNode, strCamera);   // 20261026 ZJH 改读某台（方案里别的相机：先加进本工位）
        QTimer::singleShot(0, this, [this] { refreshWorkspace(); });   // 20261104 ZJH 右栏那一行按方案重摆（被拒时回原值；延后：别在下拉自己的信号里重建）
        return;                                        // 20261104 ZJH 已处理
    }
    onWsParamEdited(strNode, strKey, value);   // 20261104 ZJH 工具参数：同工作区页签
}

// 20261104 ZJH P3a：右栏「等帧超时」此刻能不能改（同改触发那套判据；改超时是设备设置）
QString FlowEditController::stationTimeoutNoEditWhy() const {
    if (!m_srcHooks.fnSetStationTimeout) return tr("本机改不了工位的等帧超时（从机：在主机的方案里改）");   // 20261104 ZJH 从机 / 没接组合根
    if (AppMode::instance().mode() != AppMode::Mode::Setup) return tr("改等帧超时只在调机态");             // 20261104 ZJH 生产态
    if (!PermGuard::instance().can(Capability::EditDevice)) return tr("改等帧超时要「设备设置」权限");     // 20261104 ZJH 同设备页
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261104 ZJH 当前工位
    if (!pDef) return tr("没有打开工位");                                 // 20261104 ZJH 没开
    if (vision::isAssemblyStation(*pDef) || !vision::assemblyOwnerOf(*pDef).isEmpty()) return tr("对位工位的等帧超时在顶栏「设备」里改");   // 20261104 ZJH 对位工位
    if (pDef->strExecutor != QLatin1String("local")) return tr("从机工位的等帧超时在主机的方案里改");   // 20261104 ZJH 从机
    return QString();   // 20261104 ZJH 能改
}

// 20261104 ZJH P3a：改当前工位的等帧超时（同 editStationTrigger：核能不能改 → 草稿先了断 → 改前快照 → 组合根写方案并重装 → 登记一步撤销 → 页脚说）
bool FlowEditController::editStationTimeout(int nTimeoutMs, QString* pWhy) {
    const auto fnRefuse = [this, pWhy](const QString& strWhy) {   // 20261104 ZJH 没改成：卡片页脚红字（行由右栏面板按模型摆回）
        if (m_pSourceCams) m_pSourceCams->setStatus(strWhy, true);   // 20261104 ZJH 卡片页脚
        if (pWhy) *pWhy = strWhy;                                    // 20261104 ZJH 交给调用方（顶栏说）
        return false;                                                // 20261104 ZJH 没改
    };
    if (const QString strNo = stationTimeoutNoEditWhy(); !strNo.isEmpty()) return fnRefuse(strNo);   // 20261104 ZJH 此刻不能改
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261104 ZJH 当前工位（上面核过在）
    if (pDef->nTriggerTimeoutMs == nTimeoutMs) return true;   // 20261104 ZJH 没变：什么都不做
    if (m_pSourceCams) m_pSourceCams->flushPending();          // 20261104 ZJH 停手中的曝光 / 增益先交（别被下面的重装吞掉）
    // 20261104 ZJH 草稿先有个了断（改超时要整份重装、重铺，编辑区按方案重载；同改触发）
    if (!settleDraftBeforeRecipeSwitch()) return fnRefuse(tr("画布上还有没应用的改动：先应用或丢弃，再改等帧超时"));
    const QString strStation = m_strStation;   // 20261104 ZJH 改的工位（重铺后编辑器可能重载）
    const QString strStep = tr("工位「%1」等帧超时改成 %2 毫秒").arg(strStation, QString::number(nTimeoutMs));   // 20261104 ZJH 步名
    const QByteArray baBefore = (m_pUndoSession && !m_pUndoSession->stepping()) ? m_pUndoSession->stepSnapshot() : QByteArray();   // 20261104 ZJH 改前（撤 / 重做途中不登记）
    QString strWhy;   // 20261104 ZJH 拒因 / 告警
    // 20261104 ZJH 组合根：过闸 → 写方案 → 重装 → 重铺；拒了方案没动、说原因
    if (!m_srcHooks.fnSetStationTimeout(strStation, nTimeoutMs, &strWhy)) return fnRefuse(strWhy.isEmpty() ? tr("等帧超时没改成") : strWhy);
    if (!baBefore.isEmpty()) m_pUndoSession->recordStep(strStep, baBefore, {}, true);   // 20261104 ZJH 结构快照步（撤销 = 换回去、重装）
    if (m_pSourceCams) m_pSourceCams->setStatus(strWhy.isEmpty() ? strStep : tr("%1；%2").arg(strStep, strWhy), !strWhy.isEmpty());   // 20261104 ZJH 做成了（重装没成标红）
    if (pWhy) *pWhy = strWhy;   // 20261104 ZJH 告警也交出去
    // 20261104 ZJH 右栏那一行、ⓘ 按新超时重摆（延后：正在右栏数值框自己的信号里；重铺已摆过就是原地改值）
    QTimer::singleShot(0, this, [this] { refreshWorkspace(); });
    return true;   // 20261104 ZJH 改了
}

void FlowEditController::hintCorrection(const QString& strNode, const QString& strKey, const QVariant& requested) {
    bool bNum = false;  // 20261031 ZJH 要写的值能不能转成数
    const double dWant = requested.toDouble(&bNum);  // 20261031 ZJH 要写的数值
    if (!bNum || requested.typeId() == QMetaType::Bool || requested.typeId() == QMetaType::QString) return;   // 20261021 ZJH 只管数值
    const vision::StationDef* pDef = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位在方案里的那一份
    const QString strLive = pDef ? m_model.liveTargetOf(strNode, pDef->flow, nullptr) : QString();            // 20261031 ZJH 草稿名换成方案里的名字
    const vision::FlowNode* pLive = strLive.isEmpty() ? nullptr : pDef->flow.node(strLive);                   // 20261031 ZJH 方案里的这个节点
    if (!pLive || !pLive->params.contains(strKey)) return;              // 20261031 ZJH 节点不在或没有这个键：不说
    const double dGot = pLive->params.value(strKey).toDouble();                    // 20261031 ZJH 方案里实际存下的值
    if (std::abs(dGot - dWant) <= 1e-9 * std::max(1.0, std::abs(dWant))) return;   // 20261021 ZJH 没被改
    QString strLabel = strKey;   // 20261021 ZJH 参数显示名
    // 20261031 ZJH 在规格里找这个键，判它为什么被改
    for (const abi::ParamSpec& spec : m_registry.paramSpecs(pLive->strType)) {
        if (spec.strKey != strKey) continue;  // 20261031 ZJH 不是这个键：看下一个
        strLabel = trTool(spec.strLabel.isEmpty() ? strKey : spec.strLabel);  // 20261031 ZJH 取显示名（没有就用键名）
        // 20261021 ZJH Q17 评审 B-F6：真越界才说「超出范围」；在范围里被改（只收奇数等）走下面「不合规则」
        if (spec.varMin.isValid() && spec.varMax.isValid() && (dWant < spec.varMin.toDouble() || dWant > spec.varMax.toDouble())) {
            // 20261031 ZJH 顶栏说超出范围与改成的值
            m_pToolBar->setHint(tr("「%1」%2 超出范围（%3 – %4），已改成 %5").arg(strLabel, QString::number(dWant), spec.varMin.toString(), spec.varMax.toString(), QString::number(dGot)), false);
            return;            // 20261031 ZJH 已说明
        }
        if (spec.bOddOnly) {   // 20261021 ZJH 只收奇数：点名原因
            // 20261031 ZJH 顶栏说只能取奇数与改成的值
            m_pToolBar->setHint(tr("「%1」只能取奇数，%2 已改成 %3").arg(strLabel, QString::number(dWant), QString::number(dGot)), false);
            return;            // 20261031 ZJH 已说明
        }
    }
    // 20261031 ZJH 其余：说不合规则与改成的值
    m_pToolBar->setHint(tr("「%1」%2 不合规则，已改成 %3").arg(strLabel, QString::number(dWant), QString::number(dGot)), false);
}

// 20261031 ZJH 造一个撤销时用的查询：节点此刻还引不引用这个上游
std::function<bool()> FlowEditController::stillReadsFn(const QString& strNode, const QString& strSrc) const {
    // 20261011 ZJH 撤销那一刻现查方案：strNode 的引用参数（按规格补缺省）里还有没有 strSrc
    return [this, strNode, strSrc]() {
        const vision::StationDef* p = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位在方案里的那一份
        if (!p) return false;  // 20261031 ZJH 工位不在：不引用
        const QString strL = m_model.liveTargetOf(strNode, p->flow, nullptr);  // 20261031 ZJH 节点的方案名
        const QString strS = m_model.liveTargetOf(strSrc, p->flow, nullptr);   // 20261031 ZJH 上游的方案名
        const vision::FlowNode* pN = strL.isEmpty() ? nullptr : p->flow.node(strL);  // 20261031 ZJH 方案里的节点
        if (!pN || strS.isEmpty()) return false;  // 20261031 ZJH 节点或上游不在：不引用
        // 20261031 ZJH 逐个看节点引用到的目标
        for (const vision::NodeRefHit& hit : vision::referencedTargets(pN->strType, pN->params, m_registry.paramSpecs(pN->strType))) {
            if (hit.target.strNode == strS) return true;  // 20261031 ZJH 还引用着这个上游
        }
        return false;  // 20261031 ZJH 没有引用
    };
}

// 20261111 ZJH S5：原来这里是 applyDraftForStation（节点设置窗口撞上「该节点尚未应用到运行」时一键替用户应用当前工位的草稿）——
// 只有那个窗口调它，窗口撤了、编辑器自己的「应用到运行」就是唯一入口，函数随之删除

// 20261031 ZJH 画布同步进方案：只挪位置写坐标，结构变了整份替换并安排运行跟上、面板跟上、点名新引入的问题。写不进返回假
bool FlowEditController::applyTopology() {
    if (m_pSyncTimer) m_pSyncTimer->stop();   // 当场同步了，排着的那一次作废（否则事件循环回来再空跑一趟）
    const vision::StationDef* pLiveDef = m_solution.station(m_strStation);   // 当前工位在方案里的那一份
    if (!pLiveDef) return true;   // 方案里没有这个工位（空方案 / 从机工位）：画布是空流程，无处可写也无须写
    const FlowCanvasModel::SyncKind kind = m_model.syncKind();   // 这次要同步的是哪一种
    if (kind == FlowCanvasModel::SyncKind::None) return true;    // 画布与方案一致
    QString strErr;   // 写不进去的原因
    // 20261031 ZJH 只挪了卡片位置
    if (kind == FlowCanvasModel::SyncKind::Layout) {
        // 只挪了卡片位置：坐标进方案（关窗照常存盘），不记审计、不重装运行（坐标不参与运行）
        if (!m_solution.replaceLayout(m_strStation, m_model.flow(), &strErr)) {
            m_pToolBar->setHint(strErr, true);  // 20261031 ZJH 顶栏红字说写不进去的原因
            return false;                       // 20261031 ZJH 写不进
        }
        m_model.markApplied();   // 新基线：草稿与方案一致
        if (m_pUndoSession) m_pUndoSession->acknowledge();   // 20261025 ZJH P2-b：草稿命令的改动进了方案——会话认得
        return true;             // 20261031 ZJH 坐标已同步
    }
    // ---- 结构变了：整份替换进方案 ----
    // 「编辑流程」能力。身份不够本该已被赶出调机态（RunWindow::enforceModeForRole），这一道挡没想到的路；
    // 草稿原样留着，换工程师账号登录后再动一下画布就会一并写进去
    if (!PermGuard::instance().can(Capability::EditFlow)) {
        // 20261031 ZJH 顶栏红字说身份不够，草稿留着
        m_pToolBar->setHint(tr("当前身份不能改流程：画布上的改动没有生效（草稿留着，换工程师账号登录后再动一下画布即可写进去）"), true);
        return false;  // 20261031 ZJH 写不进
    }
    // 草稿自身过不了校验（无环、名字唯一、算子已注册）就不碰方案——Solution 里那份还在跑的流程绝不能被它碰一下
    if (!m_model.validate(&strErr)) {
        m_pToolBar->setHint(tr("这次改动没有生效：%1").arg(strErr), true);  // 20261031 ZJH 顶栏红字说草稿过不了校验
        return false;  // 20261031 ZJH 写不进
    }
    // 拓扑 / 坐标来自草稿，方案里已有同名同类型节点的参数以方案现行为准（20260908「改了来源再应用回退成相机」的教训：
    // 属性面板的改动直接写方案，草稿不知道，整份写回去会把它们覆盖成装载时的旧值）
    const vision::Flow flowToApply = m_model.flowForApply(pLiveDef->flow);
    // 这次新引入的引用错误：必须在 replaceFlow 与 markApplied 之前算——之后方案就是新的、改名映射也清了，比不出差
    const QVector<vision::RefIssue> vecNewRefErr = newApplyRefErrors(pLiveDef, flowToApply);
    // 其中落在**已有节点**上的（这次改动把原本好好的引用弄断了，比如删了被引用的上游）才在顶栏喊；刚拖进来、还没连线的
    // 新节点自己的引用问题（缺省输入图键指着一个没连线的上游）是拖进来那一刻必然的中间态，卡片红标与面板底部的
    // 「引用问题」已经摆着，每拖一个节点就红字报警只会让人对红字麻木（10-04 实机截图里第一下就是它）
    int nBrokenExisting = 0;   // 已有节点上新引入的引用错误条数
    // 20261031 ZJH 数落在已有节点上的新引用错误
    for (const vision::RefIssue& issue : vecNewRefErr) {
        if (!m_model.liveTargetOf(issue.strNode, pLiveDef->flow, nullptr).isEmpty()) ++nBrokenExisting;   // 持有者原来就在方案里
    }
    const QVector<vision::ExposeItem> vecLostExposes = vision::exposesLostBy(pLiveDef->flow, flowToApply);   // 20261015 ZJH Q13c 评审 B-I4：删掉的工具带走的开放项（替换前算）
    // 20261031 ZJH 整份替换进方案（校验、审计、热更新）
    if (!m_solution.replaceFlow(m_strStation, flowToApply, m_registry, &strErr)) {
        // replaceFlow 失败一律不改方案（它的契约）：什么都没发生，原因摆在顶栏，草稿留着
        m_pToolBar->setHint(tr("这次改动没有生效：%1").arg(strErr), true);
        return false;  // 20261031 ZJH 写不进
    }
    logNewRefErrors(vecNewRefErr, flowToApply);   // 每次结构改动都留痕（审计里 replaceFlow 另记了逐项差异）
    m_model.markApplied();                         // 新基线：方案里的名字从此就是草稿里的名字
    if (m_pUndoSession) m_pUndoSession->acknowledge();   // 20261025 ZJH P2-b：草稿命令的改动进了方案——会话认得
    m_bRebuildPending = true;                      // 方案变了、运行还按旧流程在跑：交给下面挑时机跟上
    scheduleRuntimeFollow();                       // 20261031 ZJH 挑时机让运行跟上新流程
    // 属性面板跟上：刚拖进来的节点此刻才在方案里，当场显示它的参数；改了名的换成新名字；删掉的清空。
    // 大图正被框选 / 掩模编辑占着（imageBusy）时不换面板——那时面板钉着被编辑的节点（画布选中也锁着），只重读一遍值
    const QString strSel = m_pCanvas->selectedNode();                      // 画布此刻选中的（草稿名）
    const QString strShow = strSel.isEmpty() ? m_strPreviewNode : strSel;  // 没选中就看右栏正显示的那个
    const vision::StationDef* pNewDef = m_solution.station(m_strStation);  // 替换之后的那一份
    // 20261031 ZJH 要显示的节点换成方案里的名字
    const QString strLive = (strShow.isEmpty() || !pNewDef) ? QString() : m_model.liveTargetOf(strShow, pNewDef->flow, nullptr);
    // 20261031 ZJH 图上没在编辑且面板不在它上：面板换过去
    if (!imageBusy() && m_pProps->node() != strLive) showPanelNode(m_strStation, strLive);
    else m_pProps->refresh();         // 20261031 ZJH 否则面板只重读一遍值
    m_pCanvas->refreshNodeBadges();   // 20260926 ZJH D1-R1：方案 extra 变了（登记生效撤掉尚未设定），角标跟上
    // 20261031 ZJH 已有节点的引用被弄断了：顶栏红字说
    if (nBrokenExisting > 0) {
        // 把已有节点的引用弄断了：改动照样生效（编辑不再逐步确认），但必须当场说出来——运行跟上之后它们就读不到了
        m_pToolBar->setHint(tr("改动已生效，但引入了 %1 处引用错误（看卡片右下角的红标 / 日志「引用体检」）").arg(nBrokenExisting), true);
    }
    if (!vecLostExposes.isEmpty()) {   // 20261015 ZJH Q13c 评审 B-I4：删掉的工具带走了开放项——点名（PLC 地址表上那几个位号从此空出来；方案层另记了审计）
        QStringList lstLost;   // 20261015 ZJH 「名字（类型#位号）」
        for (const vision::ExposeItem& it : vecLostExposes) lstLost << QStringLiteral("%1（%2#%3）").arg(it.strName, vision::exposeTypeName(it.eType), QString::number(it.nSlot));   // i18n: skip（拼名字）
        m_pToolBar->setHint(tr("删掉的工具带走了 %1 项开放：%2（PLC 地址表上这几个位号空出来了，撤销可找回）").arg(QString::number(vecLostExposes.size()), lstLost.join(tr("、"))), true);  // 20261015 ZJH 红字点名，提醒可撤销找回
    }
    emit topologyApplied(m_strStation);  // 20261031 ZJH 通知外面这个工位的流程换了
    return true;  // 20261031 ZJH 同步成了
}

// 20261031 ZJH 方案变了之后安排运行跟上：产线在跑才起 1.5 秒停手计时
void FlowEditController::scheduleRuntimeFollow() {
    if (!m_bRebuildPending || !m_fnApplyTopology) return;   // 不欠 / 没有「运行」这一侧（无头 / 单元测试）
    // 产线停着：编辑时什么都不重装（界面不卡），等「启动」时 flushRuntimeBeforeStart 先按新流程重装
    if (!(m_fnProductionRunning && m_fnProductionRunning())) return;
    // 产线在跑：停手 1.5 s 再重装（每次编辑都重新计时，连续拖几个节点只重装一次）
    if (m_pRebuildTimer) m_pRebuildTimer->start();
}

// 20261031 ZJH 停手计时到点：产线仍在跑就重装运行
void FlowEditController::onRuntimeFollowTimer() {
    // 这 1.5 s 里产线可能已被停下：那就留给「启动」，不在这里替用户把它拉起来
    if (!m_bRebuildPending || !(m_fnProductionRunning && m_fnProductionRunning())) return;
    rebuildRuntime(true, nullptr);  // 20261031 ZJH 重装运行，失败要提醒
}

// 20261031 ZJH 按当前方案重装运行。失败时顶栏说原因，产线因此停了就弹框。成功或不欠返回真
bool FlowEditController::rebuildRuntime(bool bWarnOnFail, QString* pErr) {
    if (!m_bRebuildPending) return true;                                  // 不欠：无事可做
    if (!m_fnApplyTopology) { m_bRebuildPending = false; return true; }   // 没有运行这一侧，标志留着无意义
    if (m_pRebuildTimer) m_pRebuildTimer->stop();   // 当场重装了，排着的那一次作废
    // 停全部工位 → 按方案重装 → 原来在跑就接着跑（组合根按运行态决定，停着的保持停着）。同步调用，期间界面不动——
    // 先摆一句，免得用户以为卡死
    m_pToolBar->setHint(tr("正在把运行切到新流程…"), false, true);
    QString strErr;   // 重装失败的原因
    // 20261031 ZJH 交给组合根重装这个工位
    if (!m_fnApplyTopology(m_strStation, &strErr)) {
        const QString strMsg = tr("运行没能切到新流程：%1").arg(strErr);  // 20261031 ZJH 要显示的失败原因
        QZ_LOGW("FlowEditController", QStringLiteral("运行没能切到新流程：%1").arg(strErr));  // 20261031 ZJH 日志记下失败原因
        if (pErr) *pErr = strMsg;                  // 20261031 ZJH 原因交给调用方
        m_pToolBar->setHint(strMsg, true, true);   // 挂着，直到下一个动作
        // 20261015 ZJH Q13a 评审 A-M6：被拒而线没停（产线正忙：停止在等 / 换型 / 重装；受 PLC 控制没接管）——不能说「产线已停下」；
        // 只挂顶栏提示，欠着的这次留给下一笔改动、回生产态或「启动」
        if (bWarnOnFail && m_fnProductionRunning && m_fnProductionRunning()) {
            // 20261031 ZJH 顶栏红字说仍是旧流程与补救时机，挂着
            m_pToolBar->setHint(tr("运行仍是旧流程：%1（再改一笔、回生产态或下次启动时再切）").arg(strErr), true, true);
            return false;  // 20261031 ZJH 仍欠着
        }
        // 20261031 ZJH 产线因重装失败停了：弹框提醒
        if (bWarnOnFail) {
            // 唯一保留的弹框：产线原本在跑、自动重装失败，产线因此停了——这件事必须让人看到，顶栏一行字不够
            // 20261112 ZJH 走查修复二项 4b：QMessageBox::warning 的标准按钮在没装 Qt 译文的进程里是英文 OK——改成自己的「确定」
            QMessageBox box(QMessageBox::Warning, QStringLiteral("Quartz"),
                            strMsg + QStringLiteral("\n\n") + tr("产线已停下。修好原因后点「启动」，会再按新流程重装一次。"),
                            QMessageBox::Ok, setupScreenWidget() ? setupScreenWidget()->window() : nullptr);   // 20261111 ZJH S1 评审 I1：父窗口取露着的调机画面部件
            box.button(QMessageBox::Ok)->setText(tr("确定"));   // 20261112 ZJH 确定键文字（setButtonText 已弃用：改取按钮设字）
            box.exec();   // 20261112 ZJH 等用户点确定（模态）
        }
        return false;   // 仍欠着：下次「启动」再试
    }
    m_bRebuildPending = false;  // 20261031 ZJH 不再欠
    // 画布上的实时结论属于旧流程：不在本地结果态时清掉，等新流程的记录来重新上色（本地结果态的配色来自试跑，留着）
    if (!m_bLocalResult) m_pCanvas->clearBriefs();
    m_pToolBar->setHint(tr("运行已切到新流程"), false);  // 20261031 ZJH 顶栏说已切到新流程
    return true;  // 20261031 ZJH 重装成了
}

// 20261031 ZJH 启动之前：先同步画布，再按新方案重装运行（不启动）
bool FlowEditController::flushRuntimeBeforeStart(QString* pErr) {
    flushSync();   // 画布上排着的改动先写进方案，否则重装的还是旧的那一份
    return rebuildRuntime(false, pErr);   // 停着：只重装不启动（启动由调用方接着做）；失败原因交给启动那一路去报
}

// 20261031 ZJH 离开调机态时：同步画布，产线在跑且欠着就当场切过去
void FlowEditController::settleRuntimeOnLeave() {
    flushSync();   // 离开调机态前，画布上排着的改动一律写进方案
    // 产线在跑而运行还欠着：当场切过去（不等那 1.5 s）——回到生产画面看到的就该是新流程的结果。停着的留给「启动」
    if (m_bRebuildPending && m_fnProductionRunning && m_fnProductionRunning()) rebuildRuntime(true, nullptr);
}

// 20261031 ZJH 运行被换型等路径整体重装过：欠的那次已还
void FlowEditController::markRuntimeRebuilt() {
    // 运行被别的路整个按当前方案重装过（换型）：欠的那次已经还了，不必在「启动」时再装一遍
    m_bRebuildPending = false;
    if (m_pRebuildTimer) m_pRebuildTimer->stop();  // 20261031 ZJH 排着的重装作废
}

// 20261031 ZJH 顶栏「试跑一帧」：本地整条跑
void FlowEditController::onTrialRunClicked() {
    forceSecondaryDirRescan();   // 20261111 ZJH 手动试跑：各路文件夹重列目录（不看 5 秒时限）
    m_pendingDraw = PendingDraw();   // 20261101 ZJH P1-3：用户自己点了试跑：挂着的「试跑后框选」作废（点了别的）
    commitPendingEdit();   // 20260925 ZJH P1 复查 R4：F5/F6 按下时焦点可能还在输入框里，先把敲了一半的值提交（见 PendingEdit.h）
    // 20260909 ZJH U1-d Task 3：「试跑一帧」= 本地整条。原来这里有一大段"必须是软触发工位、必须注入过
    // SoftTriggerFn、发一次软触发再等产线把结果送回来"的逻辑，整段删除——用户的诉求是"我改了参数，现在就想
    // 看这条流程跑出来什么"，那与工位是什么触发模式、产线跑没跑都无关。空串 = 不截断，整条跑到底
    runLocal(QString(), QString(), false, TrialOrigin::User);   // 20260927 ZJH ③ P3：用户手点——「试跑真发」开着时可以真发
}

// 20261031 ZJH 画布 ▶ 或右键「运行到此」：本地跑到这个节点
void FlowEditController::onRunToNode(const QString& strNode) {
    forceSecondaryDirRescan();   // 20261111 ZJH 手动运行到此：各路文件夹重列目录（不看 5 秒时限）
    m_pendingDraw = PendingDraw();   // 20261101 ZJH P1-3：用户自己点了运行：挂着的「试跑后框选」作废
    commitPendingEdit();   // 20260925 ZJH P1 复查 R4：F5/F6 按下时焦点可能还在输入框里，先把敲了一半的值提交（见 PendingEdit.h）
    // 20260909 ZJH U1-d Task 3：画布 ▶ / 右键菜单「运行到此」。节点名空串在这里没有意义（那是"整条试跑"的
    // 编码），画布也不会发空串出来；真收到就当无事发生，绝不悄悄退化成整条跑——用户点的是某个节点，
    // 跑成整条会让后面那些他此刻不想跑的重算子（形状匹配、大图卡尺）白跑一遍
    if (strNode.isEmpty()) return;
    // 20260926 ZJH P3 复查 R12/R13：目标节点的选中在 runLocal 过完全部闸门之后才换（见那里）——原先在这里先换，
    // 请求被忙态拒掉时选中已经换了，Y 跑完又按 Y 回写预览，三处不同源
    runLocal(strNode, QString(), true, TrialOrigin::User);   // 20260926 ZJH R14：用户点出来的入口，要换选中；20260927 ZJH ③ P3：手点
}

// 20261031 ZJH 右键「只运行本节点」：只跑这一个，上游用上一轮的结果
void FlowEditController::onRunOnlyNode(const QString& strNode) {
    forceSecondaryDirRescan();   // 20261111 ZJH 手动只运行本节点：各路文件夹重列目录（不看 5 秒时限）
    m_pendingDraw = PendingDraw();   // 20261101 ZJH P1-3：用户自己点了运行：挂着的「试跑后框选」作废
    commitPendingEdit();   // 20260925 ZJH P1 复查 R4：F5/F6 按下时焦点可能还在输入框里，先把敲了一半的值提交（见 PendingEdit.h）
    // 20260918 ZJH 用户 09-18「单个节点运行」：只跑这一个，上游用上一轮的结果。空串同 onRunToNode 一样当无事发生——
    // 画布不会发空串，真收到也绝不悄悄退化成整条跑（那会让点一次运行键白等几十秒的重算子）
    if (strNode.isEmpty()) return;
    // 20260929 ZJH ③ 修复（TRIAL-LIVE-01）：截止节点也给它自己——执行器判不能单跑时退回「运行到此」（LocalFlowRunner.h 的约定），
    // 不再退成整条（原来截止节点空着，退化 = 整条跑，「试跑真发」开着时下游全部真发）；真发范围由执行器按请求定为只它自己
    runLocal(strNode, strNode, true, TrialOrigin::User);   // 20260926 ZJH P3 复查 R13/R14：选中在 runLocal 里过完闸门再换；20260927 ZJH ③ P3：手点
}

// 20261031 ZJH 本地试跑的统一入口：过装配、校验、忙三道闸，组好请求（草稿拓扑加方案参数、当前帧、通信安排），摆忙态后派工
void FlowEditController::runLocal(const QString& strStopAfter, const QString& strOnly, bool bSelectTarget, TrialOrigin origin,
                                  const QString& strHintPrefix, bool bQuiet, bool bAllInstances) {
    // 20261010 ZJH 评审 C1：装配工位不在编辑区跑（试跑 / 跑到这里 / 单跑 / 自动重跑同一个入口）。
    // 装配工步会真拍照、真下发轴位、改引擎变量，编辑区这条路不经动作握手也不进工步追踪——一律交给阶段板的动作按钮
    if (!m_strStructLock.isEmpty()) {
        // 20261031 ZJH 顶栏红字说装配工位用阶段板跑
        m_pToolBar->setHint(tr("装配工位不在编辑区试跑：用阶段板上的动作按钮跑（拍目标 / 拍对象 / 计算 / 复检 / 全流程）"), true);
        return;   // 20261010 ZJH 拒绝：什么都不跑
    }
    // 20260909 ZJH 第一道闸：草稿自身的结构与类型，与 applyTopology 用的是同一个 validate。不过就地拒绝——
    // 一份自己都过不了校验的草稿（成环、名字重复、算子没注册）连 instantiate 都不用试，报的错还更难懂
    QString strErr;
    if (!m_model.validate(&strErr)) {  // 20261031 ZJH 草稿过不了校验
        m_pToolBar->setHint(strErr, true);  // 20261031 ZJH 顶栏红字说原因
        return;                        // 20261031 ZJH 不跑
    }
    // 20260909 ZJH 第二道闸：执行器忙。理论上按钮此刻已被下面的 setTrialRunEnabled(false) 禁掉，但「运行到此」
    // 那两个入口（卡片 ▶、右键菜单）没有"禁用"这一说，忙态时照样点得动，这里是它们的正式闸门
    // 20261102 ZJH 钉图 P2：「试跑一帧」也不再灰（下面那句禁用删了），三个入口忙时都走这道闸
    if (m_pLocalRunner->busy()) {
        // 20261102 ZJH 钉图 P2（用户 11-02）：忙时不吞——手点的试跑 / 运行到此、训练掩模之后的自动运行，记下最新这一次，这一轮回来接着跑（只留一次，不排队）。
        // 自动重算不走这里排（runAutoNow 自己记「跑完再跑一次」），万一走到也只是不跑
        if (bQuiet) return;   // 20261102 ZJH 自动重算：交给它自己的补跑
        m_pendingRun.bActive = true;                 // 20261102 ZJH 记下
        m_pendingRun.strStopAfter = strStopAfter;    // 20261102 ZJH 跑到哪
        m_pendingRun.strOnly = strOnly;              // 20261102 ZJH 只跑哪一个
        m_pendingRun.bSelectTarget = bSelectTarget;  // 20261102 ZJH 换不换选中
        m_pendingRun.origin = origin;                // 20261102 ZJH 谁发起的
        m_pendingRun.strHintPrefix = strHintPrefix;  // 20261102 ZJH 结论前接的那句
        m_pToolBar->setHint(strHintPrefix + tr("正在跑上一轮：这一次跑完接着跑"), false, true);   // 20261102 ZJH 说清没被吞，挂到补跑开始
        return;  // 20261031 ZJH 不跑
    }
    LocalRunRequest req;  // 20261031 ZJH 这一轮的请求
    // 20260909 ZJH 跑哪一份流程：草稿拓扑 + 方案现行参数，与「应用到运行」用的是同一份合并视图（flowForApply）。
    // 为什么不直接用草稿 m_model.flow()——草稿是 loadStation 那一刻的值拷贝，之后属性面板改的参数走
    // Solution::setParam 直接进方案、草稿并不知道；拿纯草稿去跑，用户刚改的参数一个都不会生效，试跑就成了
    // 骗人的。方案里没有这个工位（空方案 / 名字对不上）时退回纯草稿，那种情形下方案侧本来就没有参数可合并
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    // 20261031 ZJH 跑草稿拓扑加方案现行参数的合并视图，方案里没这个工位就跑纯草稿
    req.flow         = pDef ? m_model.flowForApply(pDef->flow) : m_model.flow();
    // 20261102 ZJH 钉图 P2：算「结果来历」用的那一份（下面的 outputProfile 只是试跑显示，不算参数）
    // 20261103 ZJH 两刀合并：BV 粗定位的画卡尺框随第 3 刀删了，改这份请求拷贝的只剩下面的 outputProfile——来历仍得按改之前这份算
    const vision::Flow flowSig = req.flow;
    // 20261102 ZJH 钉图 P4b（用户 11-02「我的曲线图你怎么搞没了」）：会出幅值曲线的工具（规格里有 outputProfile：卡尺、拟合直线——
    // 键名是那两处约定好的通用口，见 FitLineParams.cpp）本地试跑一律输出曲线，大图下面才有得画；只改这一份请求拷贝（方案不写、产线缺省不算），
    // 结果来历按改之前那份算（flowSig），不影响「结果新不新」
    for (vision::FlowNode& node : req.flow.nodes) {                                                 // 20261102 ZJH 逐个节点
        for (const abi::ParamSpec& spec : m_registry.paramSpecs(node.strType)) {                    // 20261102 ZJH 看它的参数规格
            if (spec.strKey == QLatin1String("outputProfile")) node.params.set(QStringLiteral("outputProfile"), true);   // 20261102 ZJH 有这个开关：打开
        }
    }
    req.strStation   = m_strStation;  // 20261031 ZJH 哪个工位
    req.strStopAfter = strStopAfter;  // 20261031 ZJH 跑到哪个节点为止，空为整条
    req.strOnly      = strOnly;   // 20260918 ZJH 用户 09-18「单个节点运行」：执行器按上一轮的表决定能不能真的只跑这一个
    // 20261111 ZJH S4b（同窗口 req.nOnlyInstance）：单跑的就是选中的工具、它在逐个检测区里、已经在看某一个——只跑那一个（改参自动重跑 / 「只运行本节点」都走这里）；
    // 别的工具单跑（含右键点了没选中的那个）、整条 / 运行到此 = -1 全跑。执行器退化成运行到此时引擎不看它，照样全跑
    // 20261111 ZJH S4 评审 I3：bAllInstances（选中触发 / 撤销重做补旧的重算）要的是整组结果——不只跑正看的那一个
    if (!bAllInstances && !strOnly.isEmpty() && strOnly == m_strPreviewNode && !m_strInstSource.isEmpty() && m_nInstViewed >= 0) req.nOnlyInstance = m_nInstViewed;
    // 20260909 ZJH 帧取预览条当前那一帧（可空）：相机来源必须有帧（执行器会先查、没有就报人话错误不执行），
    // 文件/文件夹来源自己从盘上读、这一帧只当节拍。用户看着哪一帧就用哪一帧跑，所见即所跑
    // 20261102 ZJH 钉图 P1（用户 11-02「一运行图像就变了，模板之所以叫模板就是在固定的一张图上做所有工具」）：上面那条作废——
    // 预览帧会跟着记录流变、文件夹来源每跑一次还从盘上取下一张。改成一律在这个工位的**调机图**上跑：文件 / 文件夹来源的图像源也吃它
    // （执行器在请求拷贝里换成吃帧，见 LocalRunRequest::bPinFrame），相机来源不拿新帧。只有图集双击那一路（m_pFrameOverride）照旧用指定的那张
    QString strRoutesId;   // 20261111 ZJH L4：各路钉住那张的身份（拼进来历：文件夹里钉着的图被替换后结果不再算新鲜）
    if (m_pFrameOverride) {
        req.pFrame = m_pFrameOverride;   // 20261027 ZJH P2-h4 评审 1：图集双击给的那一帧
    } else {
        const PinnedImage pin = ensurePinned(m_strStation);   // 20261102 ZJH 调机图（还没钉过就按 ②③ 定一张，不写参数）
        // 20261111 ZJH 多图像源调机图第 2 件：各路各自钉、互不依赖——第一路钉不到图（路径无效 / 文件夹里没图 / 相机还没出图）不连累别的路退回各自读盘
        // （文件夹来源每跑一次翻一张，违反「在钉住的一张图上做所有工具」）；第一路自己读盘 / 要帧、自己报它的错
        const QHash<QString, abi::FramePtr> mapRoutes = secondaryPinFrames(req.flow, &strRoutesId);   // 20261111 ZJH 第二个起的文件来源图像源各钉各的（同时取身份）
        req.pFrame = pin.pFrame;                               // 20261102 ZJH 没有调机图（相机来源、还没出过图）为空：执行器照旧报「要一帧」
        req.bPinFrame = pin.pFrame != nullptr || !mapRoutes.isEmpty();   // 20261102 ZJH 有就钉住；20261111 ZJH 第一路没有、别的路有也钉
        req.strPinSourceFile = pin.strFile;                    // 20261102 ZJH 结果的来源文件按调机图给（「当前图加为」记来源）
        if (req.bPinFrame) req.mapPinFrames = mapRoutes;       // 20261102 ZJH 第二个起的文件来源图像源各钉各的
        refreshSetupBar();                                     // 20261102 ZJH 刚按 ③ 定下来的芯片跟上
    }
    req.nBudgetMs    = pDef ? pDef->nBudgetMs : 0;   // 工位的节拍预算；查不到工位就不限时（0）
    if (pDef) applyStationCalibration(&req, *pDef);   // 20261111 ZJH P4：本工位各相机的标定，与产线同一份（20260927 ZJH ③ P4）
    // 20260927 ZJH ③ P3：这一轮的通信安排。拦截模式（缺省）：写 / 发按产线口径校验后拦下、读不给占位值；只有用户手点 +
    // 「试跑真发」开着 + 产线停着 + 不是从机时才把试跑自有池放进去（makeTrialPlan / decideTrialComm）。操作人在派工这一刻抄下
    req.comm = makeTrialPlan(origin, m_fnTrialDryRun, m_pLive, m_pLiveGate, m_fnProductionRunning && m_fnProductionRunning(),
                             m_bSlaveProcess, foundation::Audit::user());
    // 20260909 ZJH 修复轮 1（M4）：空流程闸门挪到这里，判的是 **req.flow**（真正要跑的那一份）而不是
    // m_model.flow()（纯草稿）。两者在 flowForApply 之后未必同形，判 A 跑 B 是一处会静默走样的地方；
    // 挪到组完请求之后，判的与跑的是同一个对象。空流程过得了 validate 也真能"跑完"，会报出一句
    // 「试跑完成：OK，0 个节点」并把预览冻上——对着空画布说 OK 是撒谎，冻结键还会莫名其妙按下去
    if (req.flow.nodes.isEmpty()) {
        m_pToolBar->setHint(tr("画布上没有节点，无可试跑"), true);  // 20261031 ZJH 顶栏红字说没有节点
        return;  // 20261031 ZJH 不跑
    }
    // 20260918 ZJH 「单个节点运行」：预览过滤与提示措辞都按这一轮的主角来，单跑时主角就是 strOnly
    m_strLocalNode   = strOnly.isEmpty() ? strStopAfter : strOnly;   // 完成时按它决定预览过滤与提示措辞，start() 之后不再改
    m_strLocalHintPrefix = strHintPrefix;   // 20260930 ZJH 结论前面要接的那句（训练 / 掩模完成后的自动运行才有），同上不再改
    // 20260926 ZJH P3 复查 R12/R13：闸门全过了、这次真的要跑，才把目标节点选中（画布右键菜单不先选中就发请求；
    // 清单的右键菜单会先选中，这里对它是无操作）。选中会同步换预览标题 / 过滤 / 摘要与切换器，跑完按选中节点回写预览，
    // 三处同源。整条试跑（目标为空）不动选中；ROI 锁定期 selectNode 会拒绝，随它。
    // 20260926 ZJH P3 复查 R14：① 只在用户点出来的入口换（bSelectTarget）——改参自动重跑的 300 ms 里用户可能已经点了
    // 别的节点，R13 把选中挪进本函数之后自动路径也会把它拽回来；② 排在忙态提示**之前**：选中一个还没应用的新节点时
    // showNodeIfApplied 会写一句 5 秒自清的「尚未应用」，排在后面就把下面那句 sticky 的「运行到「X」…」顶掉，
    // 跑几十秒的算子中途提示区空白、按钮灰着像卡死（I3 当年修的画面）。选中不碰世代号，放在抄世代之前之后都一样
    if (bSelectTarget && !m_strLocalNode.isEmpty() && m_pCanvas->selectedNode() != m_strLocalNode)
        m_pCanvas->selectNode(m_strLocalNode);
    // 20260909 ZJH 修复轮 1（I2）：把当前世代号抄进 m_nPendingEpoch。这次 start() 与它的 finished 之间，
    // 用户完全来得及换工位 / 点「应用到运行」，那些动作会 ++m_nLocalEpoch；结果回来时两者对不上就整条丢弃
    m_nPendingEpoch  = m_nLocalEpoch;
    // 20260926 ZJH P3 复查 R16：记下这次派工的节点名，改名钩子据此判断要不要作废在途结果。这是**保守的超集**：
    // 整条试跑与「只运行此节点」（表从上一轮整份拷来）时正好是结果里的名字；「运行到此」时截断点之后的节点也在里面、
    // 结果里却没有它们——改它们的名会多作废一次。不按截断点裁：真会跑的是引擎拓扑序里排在目标之前的全部节点
    // （含非祖先的并行支路），界面这边要复刻那套次序，裁错了就漏作废、旧名键盖回来，比多重跑一次糟
    m_setRunNames.clear();
    // 20261031 ZJH 把这一轮请求里的全部节点名记下
    for (const vision::FlowNode& node : req.flow.nodes) m_setRunNames.insert(node.strName);
    // 20260909 ZJH 忙态：按钮禁用 + 提示区说一句。这两件事必须在 start() **之前**做完——start 是异步派工，
    // 但极端情况下（工作线程已经空转就绪）finished 可能很快回来，先把界面摆成忙态才不会出现"先恢复再禁用"的错序
    // 20261102 ZJH 钉图 P2（用户 11-02）：「试跑一帧」不再灰——忙时点它不吞，跑完接着跑（见上面忙态那道闸）；忙态只靠提示区那句说
    // 20260909 ZJH U1-d 终审修复波（I3）：sticky——本地执行可能要跑几十秒（形状匹配训练秒级起步），原先这句
    // 提示走两参 setHint，5 秒自清，用户还没等到结果提示已经先消失，只剩一个灰按钮，像卡死。收尾（下面
    // onLocalRunFinished 里的三处 setHint）仍用两参版本、恢复自动清空——那才是"这次动作已经结束"该有的样子
    const QString strRunningHint = (!strOnly.isEmpty()      ? tr("只运行「%1」…").arg(strOnly)
                                  : strStopAfter.isEmpty() ? tr("试跑中…")
                                                           : tr("运行到「%1」…").arg(strStopAfter))
                                 + (req.comm.pLive ? tr("（真发）") : QString());   // 20260927 ZJH ③ P3：这一轮会真发就说出来
    // 20261102 ZJH 钉图 P2：这一轮的身份——自动重算安静；图集指定的那张不是调机图（结果不记来历）；各节点的来历派工这一刻算好（回来按实际跑了谁收）
    m_bLocalQuiet = bQuiet;                                     // 20261102 ZJH 安静与否
    m_bLocalOverride = m_pFrameOverride != nullptr;             // 20261102 ZJH 图集那张
    // 20261102 ZJH 在调机图上跑才记；来历按 flowSig 算（20261103 ZJH 两刀合并：req.flow 里开了 outputProfile，拿它算来历会和画布上的对不上、结果永远像过时）
    m_mapPendingSig = (req.bPinFrame && !m_bLocalOverride) ? runSigs(flowSig, pinRunKey(req.pFrame, true, strRoutesId)) : QHash<QString, QString>();   // 20261111 ZJH 第一路没有主帧时按「只有各路自己钉的」记
    if (bQuiet) {   // 20261102 ZJH 自动重算：300 ms 还没回来才挂忙态那句（跑得快就不出，不把别的提示顶掉）
        m_strQuietRunning = strRunningHint;                     // 20261102 ZJH 到点要挂的那句
        m_pQuietHintTimer->start();                             // 20261102 ZJH 起计时
    } else {        // 20261102 ZJH 手点 / 带前缀的自动运行：照旧当场挂着
        m_pQuietHintTimer->stop();                              // 20261102 ZJH 上一轮安静重算的计时作废
        m_pToolBar->setHint(strHintPrefix + strRunningHint, false, true);   // 20260930 ZJH 前缀（「已保存参考图 …；」）跑的期间也挂着
    }
    m_bInFlightLive = req.comm.pLive != nullptr;   // 20260929 ZJH ③ 修复（TRIAL-LC-1）：复位时只有在途真发才说「剩下的通信改为拦截」
    if (m_fnRunSeen) m_fnRunSeen(req);             // 20261111 ZJH S4b 用例口：让用例看一眼发出去的请求
    m_pLocalRunner->start(req);                    // 20261031 ZJH 异步派工，结果回到「onLocalRunFinished」
}

// 20261031 ZJH 本地试跑结果回来：丢弃陈旧结果；失败只说原因；成功则上色、刷清单与预览、进本地结果态并说结论
void FlowEditController::onLocalRunFinished(const quartz::ui::LocalRunResult& result) {
    // 20260909 ZJH 无论成败，按钮先恢复：这一句放在所有分支之前，任何一条提前 return 都不会把按钮永远禁死
    m_pToolBar->setTrialRunEnabled(true);
    // 20261102 ZJH 钉图 P1：换调机图时正跑着上一轮——这一轮回来了，排上「在新图上整条跑一遍」（0 ms 单发：等本函数做完再派工）
    if (m_bPinRunPending) {
        m_bPinRunPending = false;            // 20261102 ZJH 欠的这一遍还上
        queuePinnedRun(m_strPinRunLabel);    // 20261102 ZJH 排上
    }
    // 20261102 ZJH 钉图 P2：这一轮是什么身份（派工时记的），读完就复位——下面任何一条提前返回都不留给下一轮
    const bool bWasQuiet = m_bLocalQuiet;        // 20261102 ZJH 自动重算
    const bool bWasOverride = m_bLocalOverride;  // 20261102 ZJH 图集那张
    m_bLocalQuiet = false;                       // 20261102 ZJH 复位
    m_bLocalOverride = false;                    // 20261102 ZJH 复位
    m_pQuietHintTimer->stop();                   // 20261102 ZJH 回来了：忙态那句不用再挂
    // 20261102 ZJH 钉图 P2（用户 11-02）：忙时来的不丢——手点（或带前缀的自动运行）排下的那一次先补；没有就补自动重算的「跑完再跑一次」。
    // 都是 0 ms 单发：等本函数把这一轮画完再派工；补跑时参数取那一刻最新的（中间改了几次都只跑最后一次）
    if (m_pendingRun.bActive) {
        const PendingRun run = m_pendingRun;     // 20261102 ZJH 拷下来
        m_pendingRun = PendingRun();             // 20261102 ZJH 摘掉（只补一次）
        // 20261102 ZJH 补的是整条：它按最新参数把每个节点都跑了，自动重算那份不必再补
        if (run.strStopAfter.isEmpty() && run.strOnly.isEmpty()) {
            m_bAutoRunAgain = false;             // 20261102 ZJH 不补
            m_eAutoRunKind = AutoRunKind::None;  // 20261102 ZJH 排着的也作废
            m_pAutoRunTimer->stop();             // 20261102 ZJH 计时停掉
        }
        // 20261102 ZJH 事件循环转回来就补（世代、闸门在 runLocal 里照常过）
        QTimer::singleShot(0, this, [this, run] { runLocal(run.strStopAfter, run.strOnly, run.bSelectTarget, run.origin, run.strHintPrefix); });
    } else if (m_bAutoRunAgain) {
        m_bAutoRunAgain = false;                 // 20261102 ZJH 补这一次（runAutoNow 到时若又忙会再记）
        QTimer::singleShot(0, this, [this] { runAutoNow(); });   // 20261102 ZJH 按排着的种类与节点跑
    }
    // 20260927 ZJH ③ P3：这一轮真发出去了几条（写 / 发，读不算）。排在作废判断之前——结果作废，字照样已经发出去了：
    // 撤防计时重新算 10 分钟（有人在用），作废时也要说一句（审计已在工作线程上当场写过）
    // 20260929 ZJH ③ 修复（TRIAL-PA-3）：条数分尝试与成功（trialLiveSentText）——失败的也可能已上线（未确认），不说成已真发、也不瞒；
    // 撤防计时按「尝试过」重算（有人在用）
    const QString strLiveSent = trialLiveSentText(result.outputs);
    if (!strLiveSent.isEmpty() && m_pLive) m_pLiveDisarm->start();  // 20261031 ZJH 真发过：自动关闭计时从头算
    // 20261101 ZJH P1-3：挂着的「试跑后框选」只认画出来的那一种结果——下面任何一条提前返回（作废 / 没跑成 / 没显示包）都不框，先摘下来
    const PendingDraw pendDraw = m_pendingDraw;   // 20261101 ZJH 拷下来，画完结果再放回去重试
    m_pendingDraw = PendingDraw();                // 20261101 ZJH 先摘掉（没跑成的那几支照原样说原因，不再进框选）
    // 20260909 ZJH 修复轮 1（I2）：陈旧结果整条丢弃。本地运行是异步的，派工到结果回来之间用户来得及换工位、
    // 点「应用到运行」——那些动作都 ++m_nLocalEpoch。世代对不上说明这次结果描述的是**另一份**拓扑/工位，
    // 画到当前画布上就是假信息，还会把 m_bLocalResult 重新置真、从此永久挡住实时记录。排在恢复按钮之后：
    // 按钮该恢复是无条件的（这次派工确实结束了），丢弃的只是"把结果画出来"这件事。丢弃不写提示区——
    // 那里此刻摆的是换工位/应用留下的最新结论，被一句过期的试跑结果盖掉反而误导
    if (m_nPendingEpoch != m_nLocalEpoch) {
        // 20260927 ZJH ③ P3：作废但真发过——不管提示区挂着什么都要说：用户看不到这次结果，最容易以为「什么都没发生」
        if (!strLiveSent.isEmpty()) {
            // 20261031 ZJH 顶栏红字说结果作废但期间真发过
            m_pToolBar->setHint(tr("上一次试跑的结果已作废，但期间%1（见审计）").arg(strLiveSent), true);
            return;  // 20261031 ZJH 不画作废的结果
        }
        // 20260926 ZJH P3 复查 R15：唯一的例外——作废是跑的途中**改名**造成的、且之后没有别的作废（世代还停在改名那一格）。
        // 改名不像换工位 / 应用会自己写一句结论，提示区此刻还挂着 sticky 的「运行到「X」…」，不说一句就一直挂着
        if (m_nLocalEpoch == m_nRenameStaleEpoch)
            m_pToolBar->setHint(tr("运行期间改了节点名：这次按旧名跑的结果已作废，请再运行一次"), false);
        // 20260926 ZJH P3 复查 R16：其余作废里，「应用」会自己写结论，**换工位 / 换型 / 丢弃草稿重载不写**——那时提示区还挂着
        // sticky 的「运行到「X」…」，按钮却已恢复可点，看着像还在跑（新工位里可能根本没有 X）。运行提示没被换掉就换成一句结论；
        // 已被换掉（别人说过结论了）就不动
        else if (m_pToolBar->hintSticky())
            m_pToolBar->setHint(tr("上一次试跑的结果已作废（期间换了工位或流程），需要的话再运行一次"), false);
        return;  // 20261031 ZJH 作废的结果不画
    }
    // 20261031 ZJH 执行本身没跑成
    if (!result.bOk) {
        // 20260909 ZJH 执行本身没跑成（相机来源没帧、instantiate 失败、引擎抛异常）：strError 里已经点了节点名
        // 与原因。画布**一个字都不动**——上一次的配色还是当时那次运行的真实结论，用一次失败的运行把它抹成灰色
        // 会让用户以为"刚才那次结果也没了"
        // 20261101 ZJH P1-3：这一轮是「在图上画」自动发起的：前缀那句「跑完就进框选」不成立了，换成框不了的原因
        if (pendDraw.bActive) {
            m_pToolBar->setHint(tr("「%1」要按这一帧的定位换算才能框，可这一帧试跑没跑成：%2").arg(pendDraw.strNode, result.strError), true);   // 20261101 ZJH 红字说原因
            return;  // 20261101 ZJH 画布不动、不框
        }
        m_pToolBar->setHint(m_strLocalHintPrefix + result.strError, true);   // 20260930 ZJH 前缀：训练存了参考图这件事照样要说
        if (bWasQuiet) m_strQuietHint = m_strLocalHintPrefix + result.strError;   // 20261102 ZJH 钉图 P2：自动重算的红字记下（下一轮没错时撤掉它）
        return;  // 20261031 ZJH 画布不动
    }
    // 20260909 ZJH 显示包理论上不会为空（bOk 为真时执行器必然打过包），仍然防一手：拿空表去 applyBriefs 会把
    // 全部节点置灰，那不是这次运行的事实
    if (!result.view.pDisplay) {
        // 20261031 ZJH 顶栏红字说没有可显示的结果
        m_pToolBar->setHint(m_strLocalHintPrefix + tr("试跑完成，但没有可显示的结果"), true);
        return;  // 20261031 ZJH 不往下画
    }
    const QVector<vision::NodeBrief>& vecNodes = result.view.pDisplay->nodes;  // 20261031 ZJH 这一轮各节点的结论
    // 20261102 ZJH 钉图 P2：记下大图上各节点结果的来历——单跑只换它自己（别的节点的结果原样留在表里）；整条 / 运行到此按报告整份换
    // （没跑到的节点结果被这一轮的表冲掉了，算「没结果」）；图集那张 / 没在调机图上跑的：调机图上谁都没结果
    m_bOverrideShown = bWasOverride;                                           // 20261102 ZJH 大图上摆的是不是图集那张的结果
    // 20261111 ZJH S4 评审 I3：这一轮只跑了第 k 个（逐个检测区里的单跑）——只是这个工具的一部分结果：不当整站 / 整组结论（来历记「部分」，不进 m_mapRunSig）
    const bool bPartial = result.report.nOnlyInstance >= 0 && !result.strRanOnly.isEmpty();
    if (bWasOverride || m_mapPendingSig.isEmpty()) {
        m_mapRunSig.clear();                                                   // 20261102 ZJH 不是调机图上的结果
        m_mapPartialSig.clear();                                               // 20261111 ZJH 部分来历一并作废
    } else if (bPartial) {
        m_mapPartialSig.insert(result.strRanOnly, m_mapPendingSig.value(result.strRanOnly));   // 20261111 ZJH 部分结果：只记「这份来历下只跑过第 k 个」，让既有的「旧」判据仍判它旧
    } else if (!result.strRanOnly.isEmpty()) {
        m_mapRunSig.insert(result.strRanOnly, m_mapPendingSig.value(result.strRanOnly));   // 20261102 ZJH 单跑：只换它
        m_mapPartialSig.remove(result.strRanOnly);                             // 20261111 ZJH 它有整组结果了
    } else {
        m_mapRunSig.clear();                                                   // 20261102 ZJH 整份换
        m_mapPartialSig.clear();                                               // 20261111 ZJH 部分来历一并作废
        // 20261102 ZJH 报告里的节点（含跳过的：不适用 / 停用 / 上游失败也是这一轮的结论）
        for (const vision::NodeReport& nr : result.report.nodes) {
            if (m_mapPendingSig.contains(nr.strName)) m_mapRunSig.insert(nr.strName, m_mapPendingSig.value(nr.strName));   // 20261102 ZJH 收下
        }
    }
    m_mapLastScalars = result.scalars;   // 20260925 ZJH B2：「选…」窗里的试跑值列（读数 / 曲线 / 下拉看的就是这一份，含只跑第 k 个的新值）
    if (!bPartial) m_mapFullScalars = result.scalars;   // 20261111 ZJH S4 评审 I3：整组那一份——开放结果页只认它（只跑第 k 个的不当整组结论）
    // 20261111 ZJH S4b：逐个检测区里的工具——先记下各个的图，再按这一轮定「看第几个」的选项与正看哪一个（单跑只跑了一个时别的个的结论沿用）。
    // 排在预览 / 曲线 / 图切换之前：下面几处都按正看的那一个（含穴位叫法）来摆
    m_vecInstImages = result.instImages;     // 20261111 ZJH 每个的图（下标 = 第几个）
    updateInstanceSource();                  // 20261111 ZJH 区被改了 / 选中的工具换了（源变了）就清状态
    refreshInstanceChoices(&result);         // 20261111 ZJH 下拉按这一轮重摆
    trimInstanceImages();                    // 20261111 ZJH S4 评审 I5：只留正看的那一个的图
    // 20261111 ZJH S1 评审 建议 6：这一行刷试算栏用的是刚收到的标量表，但「谁是这一轮来历」要等 m_mapRunSig 与下面的刷新跟上才对得上；
    // 真正的显示由随后 refreshFlowList → refreshWorkspace → refreshRulesPanel（freshTrialScalars）按来历定，这里先不写，免得先画一遍旧来历的值
    // 20261102 ZJH P3-4（用户 11-01 现场走查第 11 条「刚试跑一帧，上下限页还说没有可改的判定项」）：留下这一轮的检查项，
    // 运行画面的上下限总表在工位没有产线记录时用它代替；发一声让开着的总表刷新（宿主那边按 1 秒节流）
    // 20261111 ZJH S4 评审 I3：只跑第 k 个的这一轮不更新「整组最近一次」：判定总表的判定列 / ± 基准、步骤条没过数、卡片颜色、开放结果页继续显示上一次整组的结果
    // （预览、读数、曲线、「看第几个」下拉照常显示第 k 个的新结果）
    if (!bPartial) {
    // 20261112 ZJH 走查修复二 项 1 / 评审 B1 I1 I2：不是整条跑的结果（只运行本节点 / 写限值触发的自动重跑 / 运行到此 / 执行器退化）的显示包只含真跑了的那几个节点的检查项，
    // 整体替换会让判定总表缩成那几行。检查项另存一份合并的（updateTrialItems：只换真跑了的节点、沿用的旧项过来历新鲜度）；m_pTrialDisplay 仍是这一轮的原包（预览 / 叠加 / 简报 / bOk 都按这一轮）
    updateTrialItems(result);                  // 20261112 ZJH 先更新检查项（要读上一次的 m_pTrialDisplay / 工位，所以排在下面赋值之前）
    // 20261112 ZJH 走查修复二复审 N3（方案甲）：单跑 / 运行到此落地后，若有下游行因「来历不新鲜」而作废，且「改参自动重跑」开着——排一次整组补旧重算
    // （runAutoNow 的 Full 分支按旧了几个节点决定单跑还是整条跑），被改的工具先有反馈，下游约 300 ms 后自动补齐，不用再点一次整条跑。
    // 防循环：只对「来历不新鲜」触发（失败 / 没出项的缺值补跑也没用）；整条跑落地后 m_setTrialStale 为空；补跑那一轮（m_bStaleFillInFlight）落地后不再触发，补跑失败也不重试
    // 20261112 ZJH 只跟在自动重算（bWasQuiet：改参 / 写限值触发的那一轮）后面补；用户手点的「运行到此」「只运行本节点」不补——
    // 他点的就是跑到这个节点为止，悄悄把后面的重算子（形状匹配、大图卡尺）也跑一遍违背 onRunToNode 的约定，下游行照旧显示「需重跑」
    if (m_bStaleFillInFlight) {
        m_bStaleFillInFlight = false;   // 20261112 ZJH 这一轮就是补跑（或之后的任一轮）：落地了，不再触发
    } else if (bWasQuiet && !m_setTrialStale.isEmpty() && AppSettings::autoRunOnChange() && autoRunReady()) {
        m_bStaleFillInFlight = true;                // 20261112 ZJH 记下已排过一次
        queueAutoRun(AutoRunKind::Full, QString());   // 20261112 ZJH 排上（去抖 / 忙时补跑的既有机制）
    }
    m_pTrialDisplay = result.view.pDisplay;    // 20261102 ZJH 显示包（隐式共享，不拷检查项）
    m_strTrialStation = m_strStation;          // 20261102 ZJH 跑的是这个工位（世代对上了：派工后没换过工位）
    // 20261104 ZJH P1 评审第 2 条：下面 refreshFlowList 把工具流程的简报换成这一轮的——排在它前面置真：
    // 换简报会经 runStateChanged 当场重算步骤条，判定那一步要在那一刻就认这一轮的检查项（与定位、测量同源）
    m_bBriefsFromTrial = true;
    emit trialFinished(m_strStation);          // 20261102 ZJH 宿主只排一次刷新，不当场重建
    m_vecLastOutputs = result.outputs;   // 20260927 ZJH ③ P3：「结果」页按节点列这一轮的通信记录
    }
    refreshResultView();                 // 20260925 ZJH B2：「结果」页换上这次的值
    if (!bPartial) m_pCanvas->applyBriefs(vecNodes);   // 没跑到的节点不在表里，applyBriefs 会把它们置灰——正是「运行到此」该有的样子（20261111 ZJH I3：只跑第 k 个的不换卡片颜色）
    refreshFlowList(bPartial ? nullptr : &vecNodes);   // 20260914 ZJH M1-T7c：向导视图的结果/耗时列跟着这次试跑（20261111 ZJH I3：只跑第 k 个的沿用上一次整组的简报）
    // 20260925 ZJH A6：清单底部常驻这次的整条合计。顶栏那句 5 秒后就清空，逐节点结果清单与卡片上一直都有，
    // 唯独「整条过没过、总共多久」没有常驻的地方——阿丘把它放在流程栏底部，这里同位置
    {
        // 20261031 ZJH 按这一轮结果与主角节点算出底部合计一句
        const FlowFooter footer = flowRunFooter(result, m_strLocalNode);
        m_pFlowList->setFooter(footer.strText, footer.tone);  // 20261031 ZJH 流程清单底部常驻这句
        if (m_pToolFlow) m_pToolFlow->setRunFooter(footer.strText, resultToneColor(footer.tone, Theme::instance().tokens()));   // 20261021 ZJH Q17 评审 B-F9：工具流程区底部常驻
    }
    // 20260909 ZJH 修复轮 1（C1，Critical）：预览三步整体上闸。三个编辑态（ROI 在图编辑 / 区域会话 / 检视）
    // 期间**一步都不能做**——① `setFrozen(false)` 之后 showRecord 会把底图换成这次运行的图，用户正在拖的
    // ROI 手柄底下就换了一张图，画完的框会落到另一张图上、提交进配方；② 就算不换图，`PreviewStrip::showRecord`
    // 第一步 `HalconView::setNodeFilter` 末尾是**无条件 redraw()**，不看冻结标志，会把挂着 drawing object 的
    // 窗口整个重画一遍，手柄被涂掉。这与 onFlushed 里那条既有的 `if (!roiEditing) showRecord` 是同一个坑，
    // 只是本地试跑这条路径当初漏了闸——而且比 onFlushed 更凶：那边只是"每 100 ms 涂一次白"，这边直接换底图。
    // "什么情况下画面不该被动"全项目只有这一种说法（roiEditing）。
    // 20260909 ZJH U1-d Task 6：编辑器不再进入图上会话，条件从「roiEditing || 控制器会话」收成 roiEditing 一条；
    // 变量与下面那句"编辑期预览不刷新"的提示原样保留——它们挡的是本窗口这个视图自己的编辑态，仍是有效兜底
    const bool bPreviewLocked = imageBusy();   // 20260930 ZJH 方案 G：画框态也不换画面；掩模会话期间同样不换（会话铺着参考图）
    // 20261031 ZJH 图上没在编辑：预览换成这一轮的结果
    if (!bPreviewLocked) {
        // 20260909 ZJH 预览三步：解冻 → 画 → 再冻上。第一步不可少——showRecord 在冻结态下第一句就 return，
        // 用户若在试跑前自己冻过画面，结果就一个像素都画不出来；第三步把画面钉住，否则连续模式下 100 ms 后
        // 就被下一条实时记录冲掉（虽然 m_bLocalResult 已经会挡住 onFlushed，但冻结键的按下态同时也是给用户看的
        // "现在画面不是实时的"这个事实的唯一标记，必须一致）
        m_pPreview->setFrozen(false);
        // 20260926 ZJH P3 复查 R13：预览按**此刻选中**的节点写（与结果页、切换器同源）；派工时钉住的 m_strLocalNode
        // 只用于提示措辞与底部合计（它描述的是「实际跑了什么」，不是「用户此刻在看什么」）。跑的期间用户换选了 Z，
        // 三处都按 Z；没选中任何节点时退回目标节点。
        // 20260926 ZJH P3 复查 R15：去掉「没选中时退回目标节点」。R13 那时带目标的运行一律先选中目标，这个回退只在跑的途中
        // 取消选中才走得到；R14 起改参自动重跑不换选中，「改完参数点画布空白处提交」这一下就会让选中为空而目标非空——
        // 预览标题 / 叠加 / 摘要按 A，结果页与切换器按「未选中」，又是三处不同源。现在只按此刻选中写（空 = 全部节点）
        m_pPreview->showRecord(result.view, m_strPreviewNode);
        m_pPreview->setFrozen(true);  // 20261031 ZJH 再冻上，不被实时记录冲掉
    }
    // 20261102 ZJH 钉图 P2（用户 11-02「卡尺拖完框、手柄还挂着就能看到抓到的边」）：框选 / 调手柄期间（大图上就是调机图本身——
    // 不是掩模会话铺的参考图那种静态层），重算回来**只换叠加**：底图不换（当年怕的「框落到另一张图上」不会发生）、
    // 冻结不动、手柄（HALCON drawing object）不摘不重挂——它挂在窗口上，清屏重画之后 HALCON 照常画它（HalconView::setDisplayPack 的注释）。
    // 掩模 / 负区域会话与铺着静态层期间照旧不换：画面上那张不是试跑跑的图，叠加的坐标对不上
    const bool bOverlayOnly = bPreviewLocked && !m_pSetup->regionSessionActive() && !m_pPreview->view()->staticImage() && result.view.pFrame
                              && sameImageSize(m_pPreview->view()->baseImage(), result.view.pFrame->hoImage);
    if (bOverlayOnly) m_pPreview->showOverlays(result.view, m_strPreviewNode);   // 20261102 ZJH 只换叠加、标题与摘要
    refreshProfileChart();   // 20261102 ZJH 钉图 P4b：大图下面的幅值曲线换成这一轮的（调手柄期间也换：曲线不在图上，不碍手柄）
    // 20260909 ZJH 编辑态下也照样置真：画布已经被上面的 applyBriefs 上过色了，那份配色同样需要 m_bLocalResult
    // 挡住实时记录才留得住（否则下一条记录一到就被冲掉，提示里"画布已上色"就成了空话）。
    // 20260909 ZJH U1-d Task 6 修复轮 1（M2，注释订正）：原文写的是"退出这个态的出口对编辑态同样有效——三条
    // 编辑路径收尾都经 finishRoiUi → unfreezeAfterRoi，那里已经接上 leaveLocalResult（I3）"。那三条编辑路径
    // 随控制器一起搬去设置窗口了（20261111 ZJH S5 评审 S3：09-30 起又回到本类，窗口已撤），本窗口再没有 finishRoiUi 这条出口。现在**退出本地结果态只剩两个出口**：
    // ① 换工位（loadStation）；② 「应用到运行」/ 重建。20260916 冻结键已删，原来的"按冻结键取消"出口不再有。bPreviewLocked 为真（本窗口的
    // 视图仍在 ROI 编辑，正常路径下不会发生，见上面那道兜底闸）时预览没被刷新、冻结键也没被按下去，此时
    // 唯一能退出的是换工位——这条边角情形在提示里已经点明"画布已上色"，用户按冻结键同样能回实时
    m_bLocalResult = true;
    refreshExposePage();   // 20261015 ZJH Q13c-T4：进本地结果态：当前工位的开放结果按这次试跑的值
    // 20260926 ZJH B5 后半：这一轮各节点写出的图连同 view.pFrame 一起留下，按用户想看的那张摆画面。
    // 排在 m_bLocalResult 置真之后：applyImageView 只在本地结果态铺替身
    m_mapLastImages = result.images;
    applyViewedInstanceImages();                  // 20261111 ZJH S4b：逐个检测区里的工具：把正看那一个的图叠进来（输入 / 输出切换看的就是它）
    m_pLastImagesKeep = result.view.pFrame;       // 20261031 ZJH 留住结果帧，结果表里的图才有效
    m_strLastSourceFile = result.strSourceFile;   // 20261027 ZJH A3-a3b：当前图入库时记来源
    m_lastInputBases = result.report.inputBases;   // 20261012 ZJH Q5 评审 A-5：取样 / 调优跟随基准的工具要用（执行器试跑时记）
    m_flowBases = m_model.effectiveFlow();         // 20261101 ZJH P1-3 后续：记下这批基准对应的流程（之后上游变了就不认它们，见 baseChainSame）
    syncSamplePage();                             // 20261027 ZJH A3：有了它的输入图（与基准），「当前图加为」能按了
    applyImageView();  // 20261031 ZJH 按用户想看的那张摆画面
    QString strHint = localRunHint(result, m_strLocalNode, vecNodes);  // 20261031 ZJH 按这一轮结果拼出结论一句
    // 20260918 ZJH 用户 09-18「单个节点运行」：说清这一轮**实际**跑的是什么。strRanOnly 是执行器给的事实
    // （请求里的 strOnly 可能被退化规则驳回：拓扑变了、上游没跑过），照着请求措辞会撒谎——用户看到「只跑了 X」
    // 却等了三十秒，下次就再也不信这句提示了
    if (!result.strRanOnly.isEmpty()) strHint += tr("（只跑了这一个，上游用上一次的结果）");   // 20260916 ZJH 冻结键已删，提示不再教人"点冻结取消"
    // 20260909 ZJH 修复轮 1（C1）：编辑态下预览没刷新，提示必须说清楚——不说的话用户会以为"跑了但图没变 =
    // 没跑成"，转头去点第二次。措辞点明"画布已上色"，指路他该看哪里
    if (bPreviewLocked && !bOverlayOnly) strHint += tr("（编辑期预览不刷新，画布已上色）");   // 20261102 ZJH 钉图 P2：只换了叠加的那种画面是刷新了的，不说
    // 20261102 ZJH 钉图 P2（用户 11-02 顶栏别刷屏）：自动重算不写结论——只在有错时红字点名工具与原因；没错时把它上一轮挂的那句（忙态 / 红字）撤掉，别人的提示不动
    if (bWasQuiet) {
        const QString strErr = quietRunError(result);                           // 20261102 ZJH 这一轮该说的错
        if (!strErr.isEmpty()) {                                                // 20261102 ZJH 有错
            m_strQuietHint = strErr;                                            // 20261102 ZJH 记下（下一轮没错时撤掉它）
            m_pToolBar->setHint(strErr, true);                                  // 20261102 ZJH 红字
        } else if (!m_strQuietHint.isEmpty() && m_pToolBar->hintText() == m_strQuietHint) {   // 20261102 ZJH 顶栏还挂着自动重算自己那句
            m_pToolBar->setHint(QString(), false);                              // 20261102 ZJH 撤掉
            m_strQuietHint.clear();                                             // 20261102 ZJH 不再记
        }
    } else {
        m_pToolBar->setHint(m_strLocalHintPrefix + strHint, false);   // 20260930 ZJH 训练 / 掩模后的自动运行：结论前接上「已保存…；」
    }
    // 20261012 ZJH Q5 评审 A-4 / A-5：取样开着时又试跑了一次——图与基准按这一轮重取；取不到就收掉取样，原因接在这次结论后面
    // （排在结论之后：先收再写结论，「取样已退出」那句会被结论盖掉）
    if (m_touch.bActive) {
        // 20261031 ZJH 取样那个工具在这一轮的图与基准
        TouchFrame frame;
        QString strWhyFrame;    // 20261031 ZJH 取不到时的原因
        // 20261031 ZJH 取得到：取样改用这一轮的
        if (touchFrameFor(m_touch.strNode, &frame, &strWhyFrame)) {
            m_touch.frame = frame;  // 20261031 ZJH 换成这一轮的图与基准
            applyImageView();   // 20261012 ZJH 画面换成这一轮它读的那张
        } else {                // 20261031 ZJH 取不到：收掉取样
            // 20261031 ZJH 原因接在这次结论后面
            endTouch(m_strLocalHintPrefix + strHint + tr("；取样已退出：%1").arg(strWhyFrame));
        }
    }
    // 20261101 ZJH P1-3：结果画好了——挂着的「试跑后框选」放回去、再进一次（条件对不上就静默作废；只这一次）
    m_pendingDraw = pendDraw;
    retryPendingDraw();
    // 20261102 ZJH 钉图 P2：这一轮之后，选中的工具在调机图上还缺这一轮的结果（比如改参重算期间点了别的工具）：排一次跑到它。
    // 图集那张不算（结果在别的图上，自动跑会把它冲掉）
    if (!bWasOverride) maybeRunSelected();
}

// 20261031 ZJH 顶栏「保存」或 Ctrl+S：先让正在输入的编辑框提交，再把方案存回它读进来的那个文件
void FlowEditController::onSaveClicked() {
    // 20260925 ZJH A4：**先让正在输入的那个编辑框提交**。属性面板的数值框/文本框在失焦时才提交
    //（editingFinished），而 Ctrl+S 不移动焦点——不先收一下，刚敲进去还没离开的那个值不会进方案，
    // 存下去的是旧值，而界面上显示的是新值，用户会以为存上了。
    // 做法是让焦点离开一下再回来：离开触发提交，回来让用户可以接着敲。点按钮保存时焦点本来就会移走，
    // 这一步对那条路是无害的重复
    // QPointer 而不是裸指针：失焦触发的提交可能让属性面板重建编辑器，回头 setFocus 时它也许已经没了
    QPointer<QWidget> pFocus = QApplication::focusWidget();
    // 20261031 ZJH 有焦点控件：让它离开一下再回来，触发提交
    if (pFocus) {
        pFocus->clearFocus();  // 20261031 ZJH 失焦触发提交
        if (pFocus) pFocus->setFocus();  // 20261031 ZJH 控件还在就把焦点还给它
    }
    // 20260907 ZJH 存回**这份方案实际读进来的那个文件**，规则与 RunWindow::closeEvent 完全一致（终审 C1）：
    // 20261024 ZJH P2-a2 注：界面开机已不装内建缺省方案——路径空时是临时空方案（saveSolutionFile 一律不存）；下面说的「内建缺省方案」只剩老调用 / 无头路径
    // 空串 = 内建缺省方案，目标是 Solution::defaultPath()。无条件写而不像关窗那样只在脏时写——用户手点
    // 「保存」就是明确要求落盘一次，不该因为"我觉得没改过"而静默什么都不做
    // 20260922 ZJH 存盘目标跟着换型走，理由与判据同 RunWindow::closeEvent（见那里的长注释）。
    // 这条路径比关窗那条更容易撞上：换到 B 之后手点一下「保存」，B 的内容就写进 A 的文件了
    const QString strCur = m_fnCurrentPath ? m_fnCurrentPath() : QString();
    // 20260922 ZJH **存盘也要认配方**（复审查出来的真缺陷）。原先无条件走 Solution::save，
    // 而合成产物的 extra 里带着 "flow"，toJson 第一句就把它摊成顶层键——写出去的文件
    // 有 flow 却没有 params。下次装载时探针当它是配方，params 取不到 ⇒ 每个节点按规格缺省重填，
    // **这份配方调了几天的参数全部归零**，而且不拦不提示。与 P0 是同一类故障的另一扇门。
    // 收口到 vision::saveSolutionFile，与装载那一侧的 loadSolutionFile 配成一对
    const QString strTarget = vision::solutionSavePath(strCur, m_strSolutionPath);
    const QString strSavePath = strTarget.isEmpty() ? vision::Solution::defaultPath() : strTarget;  // 20261031 ZJH 没有目标路径时存到缺省方案路径
    QString strErr;  // 20261031 ZJH 存盘失败的原因
    // 20261031 ZJH 按配方格式存回方案文件，流程目录在配方根下
    if (!vision::saveSolutionFile(m_solution, strSavePath, vision::flowDirOf(foundation::Paths::recipes()), &strErr)) {
        QMessageBox::warning(this, QStringLiteral("Quartz"), tr("方案保存失败：%1").arg(strErr));          // 20261031 ZJH 弹框说存盘失败
        m_pToolBar->setHint(strErr, true);  // 20261031 ZJH 顶栏也红字说
        return;  // 20261031 ZJH 不往下说已保存
    }
    m_pToolBar->setHint(tr("已保存 %1").arg(strSavePath), false);  // 20261031 ZJH 顶栏说存到了哪
    QZ_LOGI("FlowEditController", QStringLiteral("已保存方案到 %1").arg(strSavePath));  // 20261031 ZJH 日志记下存到哪
}

// 20260916 ZJH 「冻结」按钮及 onFreezeToggled 已删（用户指令）。本地结果态现在只剩两个出口：换工位（loadStation）
// 与「应用到运行」/ 重建（bWasLocal 那两处）；再点一次「试跑一帧」/「运行到此」会用新结果覆盖旧结果

// ============================================================================
// 属性面板 Button 参数的分发（原「训练链」一节；简报 Step 5，源头是旧 MainWindow::onDrawerButton）。
// 20260909 ZJH U1-d Task 4：训练/掩模/负区域/检视四条链的实现已整段迁到 NodeSetupController。
// 20260909 ZJH U1-d Task 6：连"发起"这一层也交出去了——本节现在只剩两件事：四个动作转成一条
// nodeSetupRequested 信号，以及不属于图上交互的 pickImage（系统文件框，就地处理）
// ============================================================================

// 20261031 ZJH 顶栏显示的方案名
void FlowEditController::setSolutionLabel(const QString& strLabel) {
    m_pToolBar->setSolutionName(strLabel);   // 20261011 ZJH Q2c-T11
}

// 20261031 ZJH 宿主给的判定：模板页接不接得住某个节点。换了要重列框选条
void FlowEditController::setTemplatePageRouter(std::function<bool(const QString&, const QString&)> fnRoutable) {
    m_fnTplRoutable = std::move(fnRoutable);   // 20261011 ZJH Q2c 评审 F21
    refreshRoiTools();                         // 20261011 ZJH 框选条按新口径重列
}

// 20261031 ZJH 这个节点的训练等动作要不要转去模板页
bool FlowEditController::routesToTemplatePage(const QString& strStation, const QString& strNode) const {
    // 20261011 ZJH Q2c 评审 F21：开着统一入口、且模板页接得住这个节点（宿主的判定；没给 = 都接得住）
    return m_bTplRouting && (!m_fnTplRoutable || m_fnTplRoutable(strStation, strNode));
}

// 20261031 ZJH 开关训练统一入口：开时模型框类动作转去模板页
void FlowEditController::setTemplatePageRouting(bool bOn) {
    m_bTplRouting = bOn;   // 20261011 ZJH Q2c-T10
    refreshRoiTools();     // 20261011 ZJH 框选条按新口径重列（模型框类区域归模板页）
}

// 20261031 ZJH 属性面板上的按钮参数被点：能转模板页的转过去，否则训练、编辑掩模、编辑负区域就地做
void FlowEditController::onPropButton(const QString& strKey) {
    // 20261011 ZJH Q2c-T10 训练统一入口（设计 §8）：接了模板制作页时，模板类节点的训练、编辑掩模、编辑负区域交给它——
    // 选中这个节点的条目、按下对应工具；候选、回测、版本都在那边。别的键、别的节点照旧走下面就地做
    if (routesToTemplatePage(m_pProps->station(), m_pProps->node())) {   // 20261011 ZJH Q2c 评审 F21：模板页接不住的照旧就地做
        const QString strStation = m_pProps->station();                  // 20261031 ZJH 面板此刻对着的工位
        const QString strNode = m_pProps->node();                        // 20261031 ZJH 面板此刻对着的节点
        const vision::StationDef* pDef = m_solution.station(strStation);  // 20261031 ZJH 那个工位的定义
        const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;  // 20261031 ZJH 方案里的这个节点
        // 20261031 ZJH 按类型与规格认出训练种类（不在方案里为不训练）
        const TrainKind eKind = pNode ? trainKindOf(pNode->strType, m_registry.paramSpecs(pNode->strType)) : TrainKind::None;
        // 20261031 ZJH 这个按钮在模板页上有对应工具：转过去
        if (const std::optional<TplTool> optTool = templateToolForButton(strKey, eKind)) {
            if (m_pSetup->regionSessionActive()) {   // 20261011 ZJH 工作台还挂着掩模 / 负区域会话：先收掉再换页（不然它藏在工作台里一直占着）
                m_pToolBar->setHint(tr("正在编辑掩模 / 负区域，先点编辑条上的「完成」或「取消」"), true);  // 20261031 ZJH 顶栏红字说先收掉掩模会话
                return;          // 20261031 ZJH 不转
            }
            wrapUpActiveRoi();   // 20261011 ZJH 正在框 ROI：先按「完成」收掉（已随手写进去）
            // 20261031 ZJH 请模板页选中这个节点并按下对应工具
            emit templatePageRequested(strStation, strNode, static_cast<int>(*optTool));
            return;              // 20261031 ZJH 已转去模板页
        }
    }
    // 20260904 ZJH PropertyPanel::buttonPressed：目前唯一的 Button 类型参数是形状匹配的「训练」（key=="train"）。
    // 按键名分发，不认识的键什么都不做——不猜测语义，以后哪个算子加了别的 Button 参数再在这里补一支
    // 20260907 ZJH SM Task 8：形状匹配又加了两个 Button——「编辑掩模」「编辑负区域」，进各自一种 Kind 的区域会话；
    // 「检视」交给 Task 9 的 beginInspect
    // 20260909 ZJH U1-d Task 6（设计 §5.3）：四个动作（训练 / 编辑掩模 / 编辑负区域 / 检视）不再在编辑器里
    // 执行（20261111 ZJH S5 评审 S3：这一整段是 09-09 的做法，09-30 起已改成就地做、窗口已撤，现行说法见下面 09-30 一段），一律 emit nodeSetupRequested 交给独立的节点设置窗口——那边有一张静态工作图，可以反复训练、反复
    // 画区域、反复试跑，而编辑器的预览条画的是产线实时帧，图随时会换，本就不是做模板的地方。
    // 随之删除的是 Task 4 那两道重入闸（regionOrInspectActive / roiEditing 各挡一批键）：闸门要挡的"会话
    // 撞会话"发生在**控制器那一侧**，宿主换到设置窗口之后由那边的 open()/onPropButton 各自把关（open 里
    // `if (sessionActive()) cancelAll()`、面板按钮走同一个 runAction），编辑器这边再留一份判据就成了对着一个
    // 自己看不见的状态做判断。
    // 工位/节点取面板此刻的 station()/node()：那正是用户点这个按钮时右栏正显示的那个节点（按钮就长在面板上，
    // 点击是同步的，中间没有机会切换选中）。未应用的草稿节点在方案里查不到，设置窗口 open() 的第一道闸会
    // 明说一句「先点应用到运行」并且不开窗，这一层不重复判断
    // 20260930 ZJH 用户 09-30「点训练有弹出面板了，不用弹出了，后面都用这种模式」：上面 09-09 那段的做法到此为止——
    // 三个动作都在调机态主界面的大图上就地做（链条仍是 NodeSetupController 那几条；原与模板设置窗口共用，S5 窗口已撤）。
    // 未应用的草稿节点面板本来就不显示（showNodeIfApplied），按钮点不到，不另判
    if (strKey == QStringLiteral("train")) {          // 训练：存当前画面为参考图 + 提交重训 → 自动运行到此
        trainInline();  // 20261031 ZJH 就地训练
        return;         // 20261031 ZJH 训练已发起
    }
    if (strKey == QStringLiteral("editMask") || strKey == QStringLiteral("editClutter")) {   // 20260920 ZJH 「检视」已删，见 ShapeMatchParams.cpp
        beginInlineRegion(strKey == QStringLiteral("editClutter"));   // 掩模 / 负区域：大图换参考图、出编辑条
        return;  // 20261031 ZJH 掩模会话已开
    }
    // 20260918 ZJH P2（用户 09-18 对照 XXVision）：原 pickImage 分支已删——图像源的「图片路径」现在是
    // File/Folder 型参数，属性表自带「浏览…」并按 source 切文件框/目录框，不必再在宿主里按键名做特例
    // 20260909 ZJH U1-d Task 6：原来这里是训练那一路的收尾（trainCurrentNode + 失败/成功两个弹框）。训练
    // 已经在上面随四个动作一起转交给设置窗口（S5：窗口已撤，下一行起是现状），那边训练成功后还会自动做一次本地「运行到此」把结果当场摆出来
    // （设计 §5.1，比这里那句"建模在下一轮由工位线程执行"更接近用户真正想知道的事）。
    // 20260930 ZJH 训练回到本类（trainInline），「成功后自动运行到此」这一条原样保留，失败不再弹框、只在顶栏说。
    // 走到这里 = 收到一个本类不认识的键名：什么都不做，不猜测语义（同本方法开头的既有约定）
}

// ============================================================================
// 记录流与关闭（简报 Step 6）
// ============================================================================

void FlowEditController::onFlushed(const QString& strStation, const quartz::ui::RecordView& latest,
                              const quartz::ui::StationCounters& counters) {
    // 20260907 ZJH 编辑器只关心"正在编辑的这个工位"：别的工位的记录与画布上这张图无关，画上去就是假信息。
    // 与 RunWindow 不同，这里也不缓存别的工位的最新记录——换工位时 loadStation 把预览整个清空，本来就不会
    // 去回放缓存（编辑器的定位是"改配方时顺带看一眼画面"，不是监控台）
    // 20261015 ZJH Q13c-T4：开放结果的最近值——各工位都记（「配方参数和结果」页列全方案）；就地改值两列、不重建（记录流 100 ms 一条，
    // 重建会打断正开着的单元格编辑）。本地结果态下当前工位的值以试跑为准，不让产线记录冲掉
    m_mapLastExposed.insert(strStation, latest.vecExposed);
    if (m_pExposePage && !(m_bLocalResult && strStation == m_strStation)) m_pExposePage->updateValues(strStation, latest.vecExposed);  // 20261015 ZJH 页面已建、且不是「本地试跑中的当前工位」才就地刷值
    // 20261102 ZJH 钉图 P2：这条记录到之前当前工位钉没钉着调机图（下面第一次有图时刷芯片可能当场按 ③ 把这一帧定成调机图——那这一帧照样上屏，
    // 画面上就是调机图；之后的帧才挡）
    const bool bPinnedBefore = strStation == m_strStation && m_mapPinned.value(m_strStation).pFrame != nullptr;
    // 20261102 ZJH 钉图 P1：各工位的最新一帧记下来——只当「用最新一帧」的候选，**不上调机图**（产线在跑、记录流在来，调机图都不变）。
    // 排在两条早退之前：本地结果态下照样记（用户正对着试跑结果，点「用最新一帧」要的是产线此刻那一帧）
    if (latest.pFrame && latest.pFrame->hoImage.IsInitialized()) {
        const bool bHad = m_mapLatestFrame.contains(strStation);              // 20261102 ZJH 之前有没有
        m_mapLatestFrame.insert(strStation, latest.pFrame);                   // 20261102 ZJH 换成这一帧（只多一份引用，不另占池块：运行画面也持着它）
        if (!bHad && strStation == m_strStation) refreshSetupBar();            // 20261102 ZJH 第一次有图：「用最新一帧」亮起来
    }
    if (strStation != m_strStation) return;  // 20261031 ZJH 别的工位的记录：到此为止
    // 20260909 ZJH U1-d Task 3：本地结果态整条早退。画布上的配色与预览里那一帧都来自用户刚点的那次本地试跑，
    // 实时记录一到就把它们覆盖掉的话，连续模式下用户连看一眼的机会都没有（100 ms 一条）。**整条**早退而不是
    // 只跳过预览：画布 applyBriefs 同样会把本地结果的配色冲掉。退出这个态的三条路见 m_bLocalResult 声明处注释。
    // 位置有讲究——排在工位名判断之后：别的工位的记录本来就该丢，那一条与本地结果态无关，先各管各的
    if (m_bLocalResult) return;
    // 20261102 ZJH 钉图 P2（用户 11-02「模板之所以叫模板就是在固定的一张图上做所有工具」）：这个工位钉着调机图时同样整条早退——
    // 编辑器的底图、叠加、画布配色、工作区状态栏都是调机图上的事，产线的帧一条都不上（运行画面格子照常走，那是 RunWindow 自己的 onFlushed）。
    // 想看产线这一帧：点「用最新一帧」把它钉成调机图。只看记着的那张（不在这里重定：100 ms 一条，不能每条都去读盘）
    if (bPinnedBefore) return;
    // 20260907 ZJH 计数（产量/OK/NG/丢帧）在编辑器版面里没有容身之处——那是运行画面底栏的职责。参数照收是
    // 为了与 RunWindow::onFlushed 保持同一个签名，main.cpp 才能把同一条 DisplayThrottle::flushed 连到两处
    Q_UNUSED(counters);
    // 20260907 ZJH 显示包可能为空（桥的在途上限那一条只带计数不带像素/显示包）：传空表进去，画布会把所有
    // 节点置灰——那正是"这一轮没有节点结论可言"的诚实表达。显式构造空 QVector 而不是在三元表达式里写裸
    // 花括号（`{}` 不是有类型的表达式，不能当条件运算符的第三操作数）
    const QVector<vision::NodeBrief> vecNodes = latest.pDisplay ? latest.pDisplay->nodes : QVector<vision::NodeBrief>{};
    m_pCanvas->applyBriefs(vecNodes);  // 20261031 ZJH 画布按这一轮结论上色
    // 20261011 ZJH Q2b 评审 C2：产线记录流（100 ms 一条）只更新结论——清单结果列、工具流程的角标与斜纹、工作区的状态栏；
    // 不重排工具流程、不重建工作区（重建会关掉正在敲的行内输入框，把半截数值提交进在跑的产线）
    m_vecLastBriefs = vecNodes;
    m_bBriefsFromTrial = false;   // 20261104 ZJH P1 评审第 2 条：产线记录把简报换掉了——判定那一步跟着认产线最近一条（同源）
    m_pFlowList->setRows(flowListRows(m_model.flow(), m_vecLastBriefs));  // 20261031 ZJH 流程清单按这一轮结论重排行
    m_pFlowList->setCurrentNode(m_pCanvas->selectedNode());               // 20261031 ZJH 清单当前行跟画布选中
    // 20261031 ZJH 工具流程区更新角标与斜纹
    if (m_pToolFlow) m_pToolFlow->setBriefs(m_vecLastBriefs, !m_vecLastBriefs.isEmpty());
    // 20261031 ZJH 工作区状态栏显示选中工具这一轮的结论
    if (m_pWorkspace) {
        const QString strCur = currentNode();  // 20261031 ZJH 选中的工具
        const vision::NodeBrief* pBrief = nullptr;  // 20261031 ZJH 它在这一轮里的结论，没跑到为空
        // 20261031 ZJH 在这一轮的结论里找选中的工具
        for (const vision::NodeBrief& b : m_vecLastBriefs) {
            if (b.strNode == strCur) pBrief = &b;   // 20261031 ZJH 找到就记下
        }
        m_pWorkspace->setLastRun(pBrief);           // 20261031 ZJH 交给工作区摆
    }
    // 20260907 ZJH 冻结判断在 HalconView::showRecord 内部（冻结时第一句就 return），本类不重复判断——
    // 重复判断就会出现两处"什么算冻结"的定义，迟早分叉。
    // 20260907 ZJH 修复轮 1（I2）：但 ROI 编辑期必须整条跳过，光靠冻结拦不住——PreviewStrip::showRecord
    // 会**先**调 HalconView::setNodeFilter，而那个方法末尾无条件 redraw()，redraw 不看冻结标志；帧为空时
    // 它走的是 ClearWindow + FlushBuffer 那一支，于是每 100 ms 就把挂着 drawing object 的窗口涂一次白，
    // 用户正在拖的手柄会闪成一片（S1-b 那版的做法就是编辑期一笔都不画）。画布 applyBriefs 不受影响——
    // 节点配色与 ROI 手柄不在同一个窗口上，照常刷新反而让用户能看见工位还在跑
    if (!imageBusy() && !m_bPreviewPinned) m_pPreview->showRecord(latest, m_strPreviewNode);   // 20260930 ZJH 方案 G：画框态同样不换；掩模会话同理（20261021 ZJH Q17-P4：钉着宿主的图也不换）
}

// 20260922 ZJH **窗口收敛第③步：退出前的草稿收尾，改成显式调用**。
//
// 为什么非改不可：本类第②步之后**从不显示自己**（部件都交给运行画面的调机态摆了）。
// 而原来这套收尾（草稿脏问三选一 / 欠重建说一句 / 脏了存盘）是挂在 closeEvent 上的，
// 靠 main.cpp 的 `editor.close()` 触发。隐藏部件调 close() 到底发不发 closeEvent，
// **依赖 Qt 内部语义**——一旦不发，用户关程序时那句「有未应用的改动，要不要保存」就悄悄没了，
// 改了半天的草稿直接蒸发，而且不报任何错。这种事不该赌 Qt 的实现细节。
//
// 改法：正文搬进 requestClose()，调用方显式调。closeEvent 退化成一层薄壳转调它——
// 万一将来又有人把本类当窗口显示，那条路照样对。
//
// 返回：真 = 可以走了；假 = 用户按了取消、或应用失败，**调用方必须中止关闭**
bool FlowEditController::requestClose() {
    // 20260909 ZJH U1-d Task 6：原来这里第一句是 m_pSetup->cancelAll()（关窗收掉进行中的一切图上交互）。
    // 控制器已不归本窗口持有，那句删除——设置窗口有自己的 closeEvent，同样第一句就 cancelAll()，收的是它（20261111 ZJH S5 评审 S3：09-30 起 m_pSetup 又由本类持有，窗口已撤，现状见下面 cancelAll 调用）
    // 自己那份会话；编辑器替它收既做不到也不该做（两个窗口各自独立开关）
    // 20260907 ZJH ROI 编辑中直接关窗：先按"取消"把 drawing object 收掉。窗口只是隐藏不是销毁，下次打开
    // 必须是干净的，不能留一个挂在 HALCON 窗口上的孤儿手柄。
    // 20260909 ZJH U1-d Task 6：本窗口已经不会主动进入 ROI 编辑，这一句因此正常情况下恒为 no-op，保留作
    // 兜底——roiEditing() 是视图自己的事实，将来若有别的代码路径开了编辑态，仍会被它收掉
    // 20260930 ZJH 大图框选回到本类：退出前按取消收掉（控制器成对还原界面 + 视图兜底）
    cancelImageEdits();

    flushSync();   // 20261004 ZJH 改了就生效：画布排着的改动先写进方案（下面关窗自动存一并存下），写不进去才问
    // 20261031 ZJH 草稿与方案对不上（同步没写进去）：问三选一
    if (draftChanged()) {
        const DraftChoice choice = askDraft();  // 20261031 ZJH 弹框问应用、丢弃还是取消
        // 20261031 ZJH 取消：不关
        if (choice == DraftChoice::Cancel) {
            return false;   // 用户说"我还没改完"：不关，草稿原样留着
        }
        // 20261031 ZJH 应用：草稿写进方案，失败就不关
        if (choice == DraftChoice::Apply) {
            // 20260907 ZJH 应用失败不关窗：关掉（= 隐藏）会让用户以为改动已经处理完了，下次打开才发现
            // 按钮还高亮着。失败原因 applyTopology 已经弹过框。
            // 20260907 ZJH 终审 m（注释订正）：原文写的是"草稿此刻还在"，那是修复轮 1（I5）之前的事实。
            // 现在失败分两种：① 校验/replaceFlow 就没过——方案一字未动、草稿确实还在（dirty 仍为真）；
            // ② replaceFlow 成功、只是运行重建失败——applyTopology 那一支**已经** markApplied，草稿与方案
            // 一致（dirty 为假），留下的是 m_bRebuildPending 这个"运行还没跟上"的另一个事实。两种情形下
            // 「不关窗」的理由都成立，但成立的原因不同，不能再笼统说成"草稿还在"
            if (!applyTopology()) return false;
        } else {  // 20261031 ZJH 丢弃：从方案重载干净草稿
            // 20260907 ZJH 丢弃：立刻从方案重载一份干净草稿，而不是等下次 openStation 才收拾。窗口只是隐藏，
            // 对象连同画布上那份已经被用户放弃的拓扑一起活着；隐藏期间 onFlushed 仍会按草稿给节点上色，
            // 状态必须当场对上事实
            loadStation(m_strStation);
        }
    }

    // 20261004 ZJH 原来这里在关窗前说一句「运行尚未重建」。改了就生效之后，运行欠的那次重装由「启动」/ 切回生产态还；
    // 程序要退出了，方案照常存盘，下次开机按存下的方案装配，什么都不欠

    // 20260907 ZJH 关窗自动存（设计 §6.5），规则与 RunWindow::closeEvent 逐字一致（终审 C1）：只有脏了才存，
    // 20261024 ZJH P2-a2 注：界面开机已不装内建缺省方案——路径空时是临时空方案（saveSolutionFile 一律不存）；下面说的「内建缺省方案」只剩老调用 / 无头路径
    // 存回这份方案实际读进来的那个文件；空串 = 内建缺省方案，目标是 defaultPath()
    // 20260922 ZJH 存盘目标跟着换型走，理由与判据同 RunWindow::closeEvent（见那里的长注释）。
    // 这条路径比关窗那条更容易撞上：换到 B 之后手点一下「保存」，B 的内容就写进 A 的文件了
    const QString strCur = m_fnCurrentPath ? m_fnCurrentPath() : QString();
    // 20260922 ZJH **存盘也要认配方**（复审查出来的真缺陷）。原先无条件走 Solution::save，
    // 而合成产物的 extra 里带着 "flow"，toJson 第一句就把它摊成顶层键——写出去的文件
    // 有 flow 却没有 params。下次装载时探针当它是配方，params 取不到 ⇒ 每个节点按规格缺省重填，
    // **这份配方调了几天的参数全部归零**，而且不拦不提示。与 P0 是同一类故障的另一扇门。
    // 收口到 vision::saveSolutionFile，与装载那一侧的 loadSolutionFile 配成一对
    const QString strTarget = vision::solutionSavePath(strCur, m_strSolutionPath);
    const QString strSavePath = strTarget.isEmpty() ? vision::Solution::defaultPath() : strTarget;  // 20261031 ZJH 没有目标路径时存到缺省方案路径
    // 20261031 ZJH 方案改过才存
    if (m_solution.isDirty()) {
        QString strErr;  // 20261031 ZJH 存盘失败的原因
        // 20261031 ZJH 按配方格式存回方案文件，流程目录在配方根下
        if (!vision::saveSolutionFile(m_solution, strSavePath, vision::flowDirOf(foundation::Paths::recipes()), &strErr)) {
            // 20260904 ZJH 存失败不阻止关闭（设计 §6.5 明文）：产线软件不能因为一次存盘失败（磁盘满 /
            // 网络盘断开 / 权限问题）就卡在关不掉的窗口上——弹框把原因摆出来，用户自己决定怎么处理
            QMessageBox::warning(this, QStringLiteral("Quartz"), tr("方案保存失败：%1").arg(strErr));
        } else {  // 20261031 ZJH 存成了
            QZ_LOGI("FlowEditController", QStringLiteral("关窗前已保存方案到 %1").arg(strSavePath));  // 20261031 ZJH 日志记下存到哪
        }
    }
    return true;   // 20260907 ZJH 走到这里就一定放行；存盘成败不是"是否允许关闭"的门禁
}

// 20260922 ZJH 窗口收敛第③步：本类已不再显示自己，这层薄壳只为"万一将来又有人把它当窗口显示"留着。
// 正文全在 requestClose()——两条路必须是同一份代码，分成两份迟早有一处改了另一处没改
void FlowEditController::closeEvent(QCloseEvent* pEvent) {
    if (requestClose()) pEvent->accept();  // 20261031 ZJH 允许关：接受关闭事件
    else                pEvent->ignore();  // 20261031 ZJH 不允许关：忽略关闭事件，窗口留着
}

// 20261031 ZJH 丢掉属性面板里推迟着没交的参数编辑
void FlowEditController::discardPendingParamForce() {
    m_pProps->discardPendingForce();   // 20260927 ZJH ② 复查 R2（K8）：见头文件
}

// 20261031 ZJH 把应用之后新引入的引用错误逐条写日志
void FlowEditController::logNewRefErrors(const QVector<vision::RefIssue>& vecNew, const vision::Flow& flowApplied) const {
    // 20260927 ZJH ② 复查 C9/C16：一条一行，分类「引用体检」（与装载留痕同一分类，翻日志一处看全）
    for (const vision::RefIssue& issue : vecNew) {
        // 20261031 ZJH 一条问题写一行警告，带工位名与描述
        QZ_LOGW("引用体检", QStringLiteral("%1：应用引入 %2（错误）").arg(m_strStation, vision::describeRefIssue(issue, flowApplied, m_registry)));
    }
}

// 20261031 ZJH 注入试跑通信：只拦截的演练、试跑真发的打开入口、产线在跑的查询、是否从机进程，并摆好真发开关的可用性
void FlowEditController::setTrialComm(TrialDryRunFn fnDryRun, TrialLiveOpenFn fnOpenLive, std::function<bool()> fnProductionRunning,
                                      bool bSlaveProcess) {
    m_fnTrialDryRun = std::move(fnDryRun);  // 20261031 ZJH 只拦截的演练钩子
    m_fnTrialOpenLive = std::move(fnOpenLive);  // 20261031 ZJH 打开试跑真发的钩子
    m_fnProductionRunning = std::move(fnProductionRunning);  // 20261031 ZJH 查产线在不在跑
    m_bSlaveProcess = bSlaveProcess;            // 20261031 ZJH 本进程是不是从机
    // 开关可用性：从机一律不给（它的流程由主机推送，本机不对外发）；没接通真通道也不给
    if (m_bSlaveProcess) m_pToolBar->setLiveSwitchAvailable(false, tr("从机不做试跑真发：它的流程由主机推送"));
    else if (!m_fnTrialOpenLive) m_pToolBar->setLiveSwitchAvailable(false, tr("这台机器没有接通试跑真发"));  // 20261031 ZJH 没接真通道：开关灰着并说原因
    else m_pToolBar->setLiveSwitchAvailable(true, QString());  // 20261031 ZJH 其余：开关可用
}

// 20261031 ZJH 顶栏「试跑真发」开关被点：关就立即关，开要过一串闸门并弹框确认
void FlowEditController::onLiveToggleRequested(bool bWant) {
    if (!bWant) {   // 想关：立即关（人手关的，审计记在他头上）
        closeTrialSend(QStringLiteral("手动关闭"), tr("手动关闭"), false);   // 第一个进审计（i18n: skip）
        return;      // 20261031 ZJH 已关，结束
    }
    if (m_pLive) {   // 已经开着（按钮态被别处改过？）：只把显示对齐
        refreshLiveStatus();  // 20261031 ZJH 只把开关显示对齐
        return;               // 20261031 ZJH 不重复打开
    }
    // 打开前的闸门，按代价从小到大：
    if (!m_fnTrialOpenLive || m_bSlaveProcess) {
        // 20261031 ZJH 从机说流程由主机推送，否则说没接通
        m_pToolBar->setHint(m_bSlaveProcess ? tr("从机不做试跑真发：它的流程由主机推送") : tr("这台机器没有接通试跑真发"), true);
        return;                     // 20261031 ZJH 不开
    }
    if (m_pLocalRunner->busy()) {   // 在途那一轮用的是开关之前的安排：等它跑完，别叠出两套连接
        m_pToolBar->setHint(tr("试跑进行中，等它跑完再打开试跑真发"), true);   // 20261031 ZJH 说等试跑跑完
        return;                     // 20261031 ZJH 不开
    }
    if (m_fnProductionRunning && m_fnProductionRunning()) {   // 产线在跑：试跑池与产线池会对同一台 PLC 各连一条
        // 20261031 ZJH 说先停线
        m_pToolBar->setHint(tr("产线正在运行：先停线再打开试跑真发（试跑与产线会对同一台 PLC 各连一条）"), true);
        return;  // 20261031 ZJH 不开
    }
    // 20260929 ZJH ③ 修复（TRIAL-PA-2）：审计落不了盘就不开——真写 PLC 却留不下审计不行。先冲刷一次现核（审计文件没开着时这一下会重开，
    // 打不开的原因排除之后不必等下一条审计才恢复）
    foundation::Logger::instance().flush(1000);
    // 20261031 ZJH 审计不健康：不开
    if (!foundation::Logger::instance().auditHealthy()) {
        m_pToolBar->setHint(tr("审计写不进去（logs 目录不可写、磁盘满或 audit.log 被占用）：试跑真发没有打开"), true);  // 20261031 ZJH 说审计写不进去的几种原因
        return;  // 20261031 ZJH 不开
    }
    // 强制再验一次身份：调机态里的人都有编辑流程能力，require 从不问口令——工程师走开留下的界面谁都能点
    if (!PermGuard::instance().reconfirm(Capability::EditFlow)) {
        m_pToolBar->setHint(tr("没有确认身份，试跑真发没有打开"), true);  // 20261031 ZJH 说没确认身份
        return;  // 20261031 ZJH 不开
    }
    // 父窗口按项目惯例：控制器看不见时（窗口收敛后它不显示）用当前活动窗口，别把框压在看不见的窗口后面
    QWidget* pParent = isVisible() ? static_cast<QWidget*>(this) : QApplication::activeWindow();
    // 20261031 ZJH 弹确认框，把真发的范围与自动关闭条件说清楚
    const auto answer = QMessageBox::question(
        pParent, QStringLiteral("Quartz"),
        tr("打开「试跑真发」后，你手点的试跑（试跑一帧 / 运行到此 / 只运行本节点）会真的写 PLC、发报文，每一条都记审计。\n\n"
                       "· 改参后自动重跑、图集批跑仍然只拦截，不发送；\n"
                       "· 只走能主动去连的主站通道，从站与监听型主站不开监听；\n"
                       "· 「运行到此」只真发所点节点及其上游，「只运行本节点」只真发这一个；同一轮顺带跑到的并行支路照跑、只拦截；\n"
                       "· 发送结果里的 {seq} 是试跑自己的序号、{partNo} 一律为 0，都不是产线值；\n"   // 20260929 ZJH ③ 修复（SEND-PARTNO）
                       "· 产线启动、换型、换人、退出调机、切工位，或 10 分钟没有真发，都会自动关闭。\n\n"
                       "确定打开吗？"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);   // 缺省「否」：回车不会误开
    // 20261031 ZJH 用户没点「是」
    if (answer != QMessageBox::Yes) {
        m_pToolBar->setHint(tr("试跑真发没有打开"), false);             // 20261031 ZJH 说没有打开
        return;  // 20261031 ZJH 不开
    }
    // 同步起池、等首连（每条通道最多约 2.5 s，连接超时已钳到 2000）：给等待光标，别让人以为卡死了
    QString strErr;
    QApplication::setOverrideCursor(Qt::WaitCursor);  // 20261031 ZJH 等首连期间显示等待光标
    const TrialLiveHandle handle = m_fnTrialOpenLive(&strErr);  // 20261031 ZJH 同步起池、等首连
    QApplication::restoreOverrideCursor();                      // 20261031 ZJH 恢复光标
    // 20261031 ZJH 起池失败：没拿到通信入口
    if (!handle.pAccess) {
        m_pToolBar->setHint(tr("试跑真发没有打开：%1").arg(strErr), true);  // 20261031 ZJH 说打开失败的原因
        return;  // 20261031 ZJH 不开
    }
    m_pLive = handle.pAccess;                     // 20261031 ZJH 记下真发用的通信入口
    m_fnLiveStatus = handle.fnStatus;             // 20261031 ZJH 记下取状态文字的钩子
    m_fnLiveStatusAudit = handle.fnStatusAudit;   // 20260930 ZJH P6f
    m_pLiveGate = std::make_shared<TrialLiveGate>();   // 这一次打开的撤销令牌
    m_pLastLiveGate = m_pLiveGate;                     // 退出时等它
    m_strLiveOwner = PermGuard::instance().user();     // 打开它的人（系统复位时写进审计原因）
    m_pLiveDisarm->start();  // 20261031 ZJH 起计时：一段时间没真发就自动关
    m_pLiveStatusTimer->start();                       // 20261031 ZJH 起计时：周期刷新状态芯片
    const QString strStatus = m_fnLiveStatus ? m_fnLiveStatus(nullptr) : QString();  // 20261031 ZJH 当前状态文字
    m_pToolBar->setLiveState(true, strStatus);         // 20261031 ZJH 顶栏开关摆成开着并显示状态
    // 20260930 ZJH P6f：审计写中文原文那一份（没注入就退回上屏那一份）
    const QString strStatusAudit = m_fnLiveStatusAudit ? m_fnLiveStatusAudit() : strStatus;
    // 20261031 ZJH 记审计：从关到开，带状态
    foundation::Audit::record(QStringLiteral("试跑真发"), QStringLiteral("关"), QStringLiteral("开（%1）").arg(strStatusAudit));
    m_pToolBar->setHint(tr("试跑真发已打开：%1").arg(strStatus), false);  // 20261031 ZJH 顶栏说已打开
}

// 20261031 ZJH 周期刷新顶栏真发芯片上的状态文字
void FlowEditController::refreshLiveStatus() {
    if (!m_pLive) return;   // 关着：芯片已收起
    m_pToolBar->setLiveState(true, m_fnLiveStatus ? m_fnLiveStatus(nullptr) : QString());  // 20261031 ZJH 用最新状态重摆芯片
}

// 20261031 ZJH 关闭试跑真发：撤令牌、丢池、停计时、收芯片、记审计并说一句。系统复位时审计记在系统名下
void FlowEditController::closeTrialSend(const QString& strWhyAudit, const QString& strWhyShown, bool bBySystem) {
    if (!m_pLive) return;   // 本来就关着：不留痕
    // **先**撤销令牌：在途那一轮剩下的通信调用从这一刻起改走拦截（它手里的请求副本还握着池，不能靠丢引用来拦）
    if (m_pLiveGate) m_pLiveGate->bRevoked.store(true);
    const bool bInFlight = m_pLocalRunner->busy();   // 此刻有没有在途的一轮（决定提示怎么说）
    // 20260929 ZJH ③ 修复（TRIAL-LC-1）：在途那一轮是不是真发的——只拦截的那一轮没有「剩下的通信改为拦截」可说
    const bool bInFlightLive = bInFlight && m_bInFlightLive;
    // 20260929 ZJH ③ 修复（TRIAL-LC-2）：没有在途请求握着池时，下面这句就地析构（停通道线程；重连中的通道逐条等，同步释放是有意的：
    // 串口 / 连接数有限的 PLC 要先放掉，产线池才连得上）——给等待光标，别让人以为卡死；有在途请求时只是丢一个引用，不等
    if (!bInFlight) QApplication::setOverrideCursor(Qt::WaitCursor);
    m_pLive.reset();          // 再丢池：没有在途请求握着它时就在这里析构（停通道线程）；有则等那一轮跑完随请求析构
    if (!bInFlight) QApplication::restoreOverrideCursor();  // 20261031 ZJH 析构完了恢复光标
    m_fnLiveStatus = {};      // 20261031 ZJH 清掉状态钩子
    m_fnLiveStatusAudit = {};  // 20261031 ZJH 清掉审计用状态钩子
    m_pLiveGate.reset();      // m_pLastLiveGate 仍留着，退出时要等它的在途调用
    m_pLiveDisarm->stop();    // 20261031 ZJH 停掉自动关闭计时
    m_pLiveStatusTimer->stop();  // 20261031 ZJH 停掉状态刷新计时
    m_pToolBar->setLiveState(false, QString());  // 20261031 ZJH 顶栏开关摆成关着
    // 20261031 ZJH 系统事件复位
    if (bBySystem) {
        // 系统事件复位：记在「系统」名下，原因里带打开它的人——换人复位时 Audit 的当前用户已经是新登录的那位
        ScopedAuditActor actor(QStringLiteral("系统（真发复位）"));
        // 20261031 ZJH 审计带上打开它的人与关闭原因
        foundation::Audit::record(QStringLiteral("试跑真发"), QStringLiteral("开（%1 打开）").arg(m_strLiveOwner), QStringLiteral("关（%1）").arg(strWhyAudit));
    } else {  // 20261031 ZJH 人手关的：记在当前用户名下
        foundation::Audit::record(QStringLiteral("试跑真发"), QStringLiteral("开"), QStringLiteral("关（%1）").arg(strWhyAudit));  // 20261031 ZJH 审计带关闭原因
    }
    m_strLiveOwner.clear();  // 20261031 ZJH 清掉打开者
    // 20260929 ZJH ③ 修复（TRIAL-LC-1）：在途时用 sticky——原来 5 秒自清，把 sticky 的「运行到「X」…」顶掉之后长跑期间提示区空着、
    // 按钮灰着像卡死；跑完 onLocalRunFinished 的收尾提示会换掉它
    if (bInFlight) {
        // 20261031 ZJH 有在途一轮：真发的说剩下的改为拦截，只拦截的说仍在进行
        m_pToolBar->setHint(bInFlightLive ? tr("试跑真发已关闭（%1）；正在跑的那一次，剩下的通信改为拦截").arg(strWhyShown)
                                          : tr("试跑真发已关闭（%1）；试跑仍在进行…").arg(strWhyShown),
                            false, true);
    } else {  // 20261031 ZJH 没有在途一轮
        m_pToolBar->setHint(tr("试跑真发已关闭（%1）").arg(strWhyShown), false);  // 20261031 ZJH 说已关闭与原因
    }
}

// 20261031 ZJH 系统事件复位真发（产线启动、换型、换人、退出调机、切工位、超时、程序退出）
void FlowEditController::resetTrialSend(const QString& strWhyAudit, const QString& strWhyShown) {
    closeTrialSend(strWhyAudit, strWhyShown, true);   // 系统事件复位（产线启动、换型、换人、退出调机、切工位、超时、程序退出）；20260930 ZJH P6d：审计记中文、提示给界面语言
}

// 20261031 ZJH 程序退出前收掉真发，并限时等在途那一次真发调用做完
void FlowEditController::shutdownTrialSend(int nWaitMs) {
    resetTrialSend(QStringLiteral("程序退出"), tr("程序退出"));   // 开着就先关（撤销令牌、丢池、留痕）；第一个进审计（i18n: skip）
    if (!m_pLastLiveGate) return;                 // 从没打开过：没有要等的
    // 事件循环已经停了，只能睡着等：在途那一次真发调用做完、把审计写出去（日志停掉之后写的会被丢）
    QElapsedTimer timer;
    timer.start();  // 20261031 ZJH 从此刻起算限时等待的时长
    // 20261031 ZJH 每 10 ms 看一次，在途调用归零或超时就停
    while (m_pLastLiveGate->nInFlight.load() > 0 && timer.elapsed() < nWaitMs) QThread::msleep(10);
}

// 20261102 ZJH 析构：先清交给属性面板、捕获本对象的钩子
FlowEditController::~FlowEditController() {
    // 20261007 ZJH P2-5a 评审 m8：本类的成员（m_model、m_mapLastScalars …）在这个函数体之后、子部件（属性面板）之前析构——
    // 子部件要到 ~QWidget 才删。交给它的钩子捕获的是本对象的 this：子部件析构途中若再回调（编辑器失焦提交 → 名字探针 → m_model）
    // 就是释放后使用。QPointer 守不住这一段（它在 ~QObject 才置空），所以在这里先清（memory qt-child-destruction-order：别赌顺序）
    if (m_pProps) {                                                                                 // 20261007 ZJH 属性面板还在
        m_pProps->setDraftNameProbe({});                                                            // 20261007 ZJH 名字探针（捕获 this → m_model）
        m_pProps->setFieldValueProvider({});                                                        // 20261007 ZJH 试跑值（捕获 this → m_mapLastScalars）
    }
    if (m_pRulesPage) {   // 20261111 ZJH S1：规则表还在：写回 / 选字段钩子捕获 this，子部件析构途中（失焦提交）再回调就是释放后使用——先清
        m_pRulesPage->setSaveFn({});   // 20261111 ZJH S1：写回钩子
        m_pRulesPage->setPickFn({});   // 20261111 ZJH S1：选字段钩子
    }
}

// 20261031 ZJH 工位下拉随方案刷新：只重填下拉，不重载画布
void FlowEditController::refreshStationList() {
    // 20261007 ZJH P1-收尾 B7：按方案现算该列的工位，与下拉此刻列的比（纯逻辑 + 用例在 EditorStationList）
    const EditorStationSync s = syncEditorStations(m_pToolBar->stations(), m_strStation, editorStationNames(m_solution));  // 20261007 ZJH 该列哪些、选哪个（纯逻辑）
    if (s.bChanged) m_pToolBar->replaceStations(s.lstStations, s.bReload ? s.strSelect : m_strStation);   // 20261007 ZJH 重填（不发 stationChanged）
    // 20261007 ZJH 评审 m2：这里**只重填下拉**，不重载画布、不发 stationSwitched。原来当前工位没了就地 loadStation + emit stationSwitched——
    // 运行画面换型时在左栏重铺**之前**调到这里：宿主路径上发了信号（违反「宿主路径不发」）、草稿被静默换掉（随后那句「草稿已作废」再也说不出来），
    // 紧接着的强制重读又拿左栏里的旧工位载了一份空流程。画布该载哪个工位由调用方定：运行画面在左栏重铺之后统一强制重读一次
    //（reloadStationForNewSolution / openStation 都在这之后自己载工位）
    if (s.bReload) QZ_LOGI("FlowEditController", QStringLiteral("工位下拉随方案刷新：编辑区载着的工位「%1」已不在方案里，等宿主按新方案重载").arg(m_strStation));  // 20261007 ZJH 留痕
}

// 20261031 ZJH 模型框类 ROI 改走模板页：是的话发请求并返回真，返回假表示就地框
bool FlowEditController::routeRoiToTemplatePage(const QString& strKey) {
    const QString strStation = m_pProps->station(), strNode = m_pProps->node();   // 20261021 ZJH 面板承载的节点（ensurePanelOn 刚对准）
    if (!routesToTemplatePage(strStation, strNode)) return false;                // 20261021 ZJH 没接模板页 / 接不住：就地框
    const vision::StationDef* pDef = m_solution.station(strStation);             // 20261031 ZJH 面板节点所在工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;   // 20261031 ZJH 面板节点
    if (!pNode) return false;  // 20261031 ZJH 节点不在：就地框
    const QVector<abi::ParamSpec> vecSpecs = m_registry.paramSpecs(pNode->strType);  // 20261031 ZJH 这类工具的参数规格
    // 20261021 ZJH 与框选条同一份口径（refreshRoiTools 不列的那些）
    const QStringList lstTpl = templatePageRoiKeys(trainKindOf(pNode->strType, vecSpecs), trainKeysOf(pNode->strType, vecSpecs));
    if (!lstTpl.contains(strKey)) return false;   // 20261021 ZJH 不是模型框类：就地框
    if (m_pSetup->regionSessionActive()) {        // 20261021 ZJH 同 onPropButton：掩模 / 负区域会话先收
        m_pToolBar->setHint(tr("正在编辑掩模 / 负区域，先点编辑条上的「完成」或「取消」"), true);  // 20261031 ZJH 顶栏红字说先收掉掩模会话
        return true;     // 20261031 ZJH 已处理，不就地框
    }
    wrapUpActiveRoi();   // 20261021 ZJH 正在框别的 ROI：先收掉
    emit templatePageRequested(strStation, strNode, static_cast<int>(TplTool::Box));   // 20261021 ZJH 模型框在模板页改（改了要训练、回测、出版本）
    return true;         // 20261031 ZJH 已转去模板页
}

// ============================================================================
// 20261027 ZJH A3-a3b 样本库（设计 docs/superpowers/specs/2026-10-27-quartz-a3-sample-library-design.md）
// ============================================================================

void FlowEditController::setSampleSupport(SampleSourcesFn fn, SampleRunnerFn fnRunner) {
    m_fnSampleSources = std::move(fn);        // 20261031 ZJH 记下取生产记录的钩子
    m_fnSampleRunner = std::move(fnRunner);   // 20261027 ZJH 评审 I6：第一次挑时才要（见 ensureSampleRunner）
    syncSamplePage();  // 20261031 ZJH 样本页按新支持重摆
}

// 20261031 ZJH 挑图用的批跑器：第一次要时向组合根要一个，接好完成、进度、逐张三路回调
BatchRunner* FlowEditController::ensureSampleRunner() {
    if (m_pSampleRunner || !m_fnSampleRunner) return m_pSampleRunner;   // 20261027 ZJH 要过了 / 没接
    m_pSampleRunner = m_fnSampleRunner();   // 20261031 ZJH 向组合根要批跑器
    if (!m_pSampleRunner) return nullptr;   // 20261027 ZJH 组合根给不出来
    // 20261031 ZJH 批跑完：收尾这一批
    connect(m_pSampleRunner, &BatchRunner::finished, this, &FlowEditController::onSamplePickDone);
    connect(m_pSampleRunner, &BatchRunner::progress, this, [this](int nDone, int nTotal) {   // 20261027 ZJH 评审 I6：进度
        if (!m_pPick) return;   // 20261027 ZJH 不是这里起的批
        // 20261031 ZJH 消息：正在挑 OK 还是 NG、挑到第几张
        m_strSampleMsg = tr("正在从生产里挑 %1：%2 / %3（逐张试跑，通信一律拦下）").arg(m_pPick->bOk ? QStringLiteral("OK") : QStringLiteral("NG")).arg(nDone).arg(nTotal);
        m_strSampleMsgKey = m_pPick->strStation + QLatin1Char('/') + m_pPick->strNode;       // 20261031 ZJH 消息归挑图的工位与工具
        syncSamplePage();       // 20261031 ZJH 样本页按进度重摆
    });
    // 20261027 ZJH 逐张：结果包还在时当场裁图落盘（批跑器不留帧，评审 I3）
    m_pSampleRunner->setItemHook([this](int, const ImageSetEntry& entry, const LocalRunResult& result) { onSamplePickItem(entry, result); });
    return m_pSampleRunner;   // 20261027 ZJH 要来的那个
}

// 20261031 ZJH 样本页对着的工具：预览选中节点换成方案里的名字，没应用过返回空，按需带回类型
QString FlowEditController::sampleNodeNow(QString* pType) const {
    if (pType) pType->clear();  // 20261031 ZJH 先清空类型
    const vision::StationDef* pDef = m_solution.station(m_strStation);                     // 20261031 ZJH 当前工位定义
    if (!pDef || m_strPreviewNode.isEmpty()) return QString();  // 20261031 ZJH 没有工位或没选节点：返回空
    const QString strLive = m_model.liveTargetOf(m_strPreviewNode, pDef->flow, nullptr);   // 20261027 ZJH 草稿名 → 方案名（同属性面板的口径）
    const vision::FlowNode* pNode = strLive.isEmpty() ? nullptr : pDef->flow.node(strLive);  // 20261031 ZJH 方案里的这个工具
    if (!pNode) return QString();   // 20261027 ZJH 还没应用
    if (pType) *pType = pNode->strType;  // 20261031 ZJH 带回工具类型
    return strLive;                      // 20261031 ZJH 返回方案里的名字
}

// 20261031 ZJH 这个工位与工具的样本目录：配方根、资产前缀、工位、节点拼出
QString FlowEditController::sampleDirFor(const QString& strStation, const QString& strNode) const {
    return sampleDirOf(foundation::Paths::recipes(), vision::assetPrefixOf(m_solution), strStation, strNode);  // 20261031 ZJH 按配方资产前缀拼出样本目录
}

// 20261031 ZJH 能不能改样本库：要调机态与改参数权限
bool FlowEditController::sampleEditAllowed(QString* pWhy) const {
    // 20261027 ZJH 评审 I6：加样本是改配方的资产——同相机页，调机态 + 改参数权限两道闸（生产态的改动不进撤销）
    if (AppMode::instance().mode() != AppMode::Mode::Setup) {
        if (pWhy) *pWhy = tr("加样本只在调机态");  // 20261031 ZJH 说只在调机态能加
        return false;   // 生产态
    }
    // 20261031 ZJH 没有改参数权限
    if (!PermGuard::instance().can(Capability::EditParams)) {
        if (pWhy) *pWhy = tr("当前身份不能改参数");  // 20261031 ZJH 说身份不能改参数
        return false;   // 没权限
    }
    return true;   // 能加
}

// 20261031 ZJH 当前图能不能加为样本：要有这一轮试跑留下的输入图与需要的基准。能时带回裁图参数与基准
bool FlowEditController::sampleCurrentReady(SampleCropParams* pParams, QVariantList* pBase, QString* pWhy) const {
    // 20261027 ZJH 评审 S1：「当前图加为」从上一轮试跑的输入图裁（不靠工具自己交出裁图：没模型时它在准备会话那一步就停了）。
    // 试跑跑的是草稿拓扑 + 方案参数（flowForApply），图与基准都按草稿名记，参数也按这一份取
    const vision::Flow flowEff = m_model.effectiveFlow();
    const vision::FlowNode* pNode = flowEff.node(m_strPreviewNode);  // 20261031 ZJH 预览选中的工具
    const QString strRunFirst = tr("先试跑一帧（跑到这个工具，就有它的输入图）");         // 20261031 ZJH 拿不到图时统一的一句
    // 20261031 ZJH 不在本地结果态或工具不在
    if (!m_bLocalResult || !pNode) {
        if (pWhy) *pWhy = strRunFirst;  // 20261031 ZJH 说先试跑
        return false;   // 20261027 ZJH 还没有这一轮
    }
    const SampleCropParams p = sampleCropParamsOf(pNode->params);  // 20261031 ZJH 按工具参数取裁图参数
    // 20261031 ZJH 这一轮的结果表里没有它读的那张图
    if (!m_mapLastImages.contains(p.strImageFrom)) {
        if (pWhy) *pWhy = strRunFirst;  // 20261031 ZJH 说先试跑
        return false;   // 20261027 ZJH 这一轮没跑到它的上游
    }
    QVariantList base;   // 20261027 ZJH 空 = 单位阵
    // 20261031 ZJH 按框裁（不是整图）才需要基准
    if (!p.bWhole) {
        // 20261031 ZJH 这一轮记下了它的输入基准
        if (m_lastInputBases.contains(m_strPreviewNode)) {
            base = m_lastInputBases.value(m_strPreviewNode);   // 20261027 ZJH 这一轮它看到的输入基准
        } else if (baseProducerUpstream(flowEff, m_strPreviewNode)) {  // 20261031 ZJH 没记到但上游有发基准的节点
            if (pWhy) *pWhy = tr("先试跑到这个工具（检测框跟着基准走，要这一轮的基准）");  // 20261031 ZJH 说要先试跑到这个工具
            return false;   // 20261027 ZJH 上游发基准、这一轮没记到它：按单位阵裁会裁歪
        }
    }
    if (pParams) *pParams = p;  // 20261031 ZJH 带回裁图参数
    if (pBase) *pBase = base;   // 20261031 ZJH 带回基准
    return true;   // 20261027 ZJH 能裁
}

// 20261031 ZJH 样本页重摆：按当前选中的 AI 工具摆样本数、门槛、模型、各按钮可用性、消息与训练段
void FlowEditController::syncSamplePage() {
    if (!m_pSamplePanel || !m_pWorkspace) return;  // 20261031 ZJH 样本面板或工作区没建：不摆
    QString strType;   // 20261027 ZJH 选中节点的类型
    const QString strNode = sampleNodeNow(&strType);  // 20261031 ZJH 样本页对着的工具与类型
    const SampleKind eKind = sampleKindOf(strType);   // 20261031 ZJH 按类型认出样本种类
    const bool bShow = !strNode.isEmpty() && eKind != SampleKind::None;  // 20261031 ZJH 有工具且是要样本的种类才露这一页
    m_pWorkspace->setSidePageShown(m_pSamplePanel, bShow);               // 20261031 ZJH 说明栏显隐这一页
    if (!bShow) return;  // 20261031 ZJH 不露就不往下算
    const vision::StationDef* pDef = m_solution.station(m_strStation);   // 20261031 ZJH 当前工位定义
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;  // 20261031 ZJH 这个工具
    SampleLibrary lib(sampleDirFor(m_strStation, strNode));                     // 20261031 ZJH 这个工具的样本库
    QString strLoadErr;   // 20261027 ZJH 索引读坏了照样按盘上的图数
    lib.load(&strLoadErr);  // 20261031 ZJH 读样本索引
    const int nOk = lib.count(true), nNg = lib.count(false);                    // 20261031 ZJH 库里 OK 与 NG 各几张
    const SampleGate gate = sampleGate(eKind, nOk, nNg);                        // 20261031 ZJH 按种类与张数判样本够不够
    SamplePanelState s;     // 20261031 ZJH 要交给面板的状态
    s.strTitle = tr("%1 · 样本").arg(strNode);  // 20261031 ZJH 页标题
    // 20261031 ZJH 工具当前指向的模型目录
    const QString strModelDir = pNode ? pNode->params.value(QStringLiteral("modelDir")).toString().trimmed() : QString();
    s.bModelMissing = strModelDir.isEmpty();  // 20261031 ZJH 没指模型算缺模型
    // 20261031 ZJH 模型一行：缺模型说怎么做，否则显示模型目录名
    s.strModel = s.bModelMissing ? tr("本配方还没有模型（采样 → 送去训练 → 部署）") : tr("模型：%1").arg(QFileInfo(strModelDir).fileName());
    // 20261027 ZJH A3 评审二：老方案（配方没声明资产目录）退回共用的 assets/——几个配方共用一份，照实说
    s.strCounts = vision::assetPrefixOf(m_solution) == QLatin1String("assets")
                      ? tr("样本：OK %1 · NG %2（老方案没按配方分资产目录，几个配方共用这一份）").arg(nOk).arg(nNg)
                      : tr("样本（存在配方「%1」里）：OK %2 · NG %3").arg(m_solution.strName).arg(nOk).arg(nNg);
    s.strGate = gate.strText;  // 20261031 ZJH 门槛一句
    s.bGateReady = gate.bReady;  // 20261031 ZJH 够不够门槛
    QString strEditWhy;   // 20261027 ZJH 调机态 / 权限
    const bool bEdit = sampleEditAllowed(&strEditWhy);  // 20261031 ZJH 能不能改样本库
    s.bPicking = m_pPick != nullptr;                    // 20261031 ZJH 是否正在挑图
    QString strCurWhy;    // 20261027 ZJH 当前图为什么不能加
    const bool bCur = sampleCurrentReady(nullptr, nullptr, &strCurWhy);  // 20261031 ZJH 当前图能不能加
    s.bCanAddCurrent = bEdit && !s.bPicking && bCur;                     // 20261031 ZJH 能改、没在挑、当前图就绪才能加
    // 20261031 ZJH 加不了的原因：权限、正在挑或当前图没就绪
    s.strAddWhy = !bEdit ? strEditWhy : (s.bPicking ? tr("正在从生产里挑图") : strCurWhy);
    const bool bBusy = s.bPicking || (m_pSampleRunner && m_pSampleRunner->busy());  // 20261031 ZJH 批跑器忙也算在挑
    // 20261031 ZJH 能改、不忙、两个钩子都接上才能挑
    s.bCanPick = bEdit && !bBusy && m_fnSampleSources && m_fnSampleRunner;
    // 20261031 ZJH 挑不了的原因：权限、正在挑或没接生产记录
    s.strPickWhy = !bEdit ? strEditWhy : (bBusy ? tr("正在从生产里挑图") : tr("没接上生产记录（存图 / 记录库没开）"));
    s.bHasDir = QFileInfo::exists(lib.dir());  // 20261031 ZJH 样本目录在不在，决定打开目录按钮
    const QString strKey = m_strStation + QLatin1Char('/') + strNode;  // 20261031 ZJH 消息的归属键
    s.strMessage = m_strSampleMsgKey == strKey ? m_strSampleMsg : QString();                     // 20261031 ZJH 消息归这个工具才显示
    if (s.strMessage.isEmpty()) s.strMessage = strLoadErr;             // 20261031 ZJH 没有消息时显示索引读坏的原因
    fillTrainState(strNode, strType, pNode, gate.bReady, gate.strText, bEdit, strEditWhy, &s);   // 20261027 ZJH A4：训练段
    m_pSamplePanel->setState(s);  // 20261031 ZJH 交给样本面板摆
}

// 20261031 ZJH 把一次加样本登记成一步撤销：索引与新图的文件快照，写索引并记审计。返回索引写没写成
bool FlowEditController::recordSampleStep(const QString& strStation, const QString& strNode, SampleLibrary& lib,
                                          const QStringList& lstNewFiles, bool bOk, QString* pIndexErr) {
    // 20261027 ZJH 撤销（裁定 A3-6）：一次加 = 一步——索引的改前（可能没有）+ 这一批新图（改前都不在）。全在完成这一刻取：
    // 方案没动（加样本不改方案），改前快照取此刻就对；挑图那几十秒里用户改的参数各有各的一步，不被这一步的改前盖掉
    // 20261027 ZJH A3 评审二：挑图那几十秒里 PLC / 远程写过参数（栈外写入）：先核掉（清栈），不让这一步把它「认下」
    if (m_pUndoSession) m_pUndoSession->checkUntouched();
    const QByteArray baBefore = m_pUndoSession ? m_pUndoSession->stepSnapshot() : QByteArray();  // 20261031 ZJH 改之前的方案快照
    QVector<FileSnap> vecSnaps = UndoSession::captureFiles({lib.indexPath()});                   // 20261031 ZJH 先拍索引文件的改前快照
    for (FileSnap& fs : vecSnaps) fs.bRecipeFile = false;   // 20261027 ZJH 评审 I1：样本是配方资产、不是配方文件（撤 / 重做不重扫方案库）
    // 20261031 ZJH 每张新图记一条改前不存在的快照
    for (const QString& strPath : lstNewFiles) {
        FileSnap fs;   // 20261027 ZJH 新图：改前不在
        fs.strPath = strPath;  // 20261031 ZJH 新图路径
        fs.bBefore = false;    // 20261031 ZJH 改前不存在
        fs.bRecipeFile = false;                  // 20261031 ZJH 不是配方文件
        vecSnaps.push_back(fs);                  // 20261031 ZJH 加进快照表
    }
    const bool bIndexOk = lib.save(pIndexErr);   // 20261027 ZJH 索引写不进去不算没存成（图在，下次打开按盘上的图数）
    UndoSession::finishFiles(&vecSnaps);         // 20261031 ZJH 拍各文件的改后状态
    const QString strLabel = bOk ? QStringLiteral("OK") : QStringLiteral("NG");                 // 20261031 ZJH 消息里用的判定标签
    // 20261031 ZJH 登记成一步撤销，带上文件快照
    if (m_pUndoSession) m_pUndoSession->recordStep(tr("样本：%1 加 %2 张 %3").arg(strNode).arg(lstNewFiles.size()).arg(strLabel), baBefore, vecSnaps);
    foundation::Audit::record(QStringLiteral("加样本"), strStation + QLatin1Char('/') + strNode,   // i18n: skip（审计照旧中文）
                              QStringLiteral("%1 张 %2（配方 %3）").arg(lstNewFiles.size()).arg(strLabel, m_solution.strName));   // i18n: skip（审计）
    return bIndexOk;   // 20261027 ZJH 索引落没落盘
}

// 20261031 ZJH 样本页「当前图加为 OK / NG」：从这一轮试跑的输入图裁出来存进样本库
void FlowEditController::onSampleAddCurrent(bool bOk) {
    const QString strNode = sampleNodeNow(nullptr);  // 20261031 ZJH 样本页对着的工具
    if (strNode.isEmpty() || m_pPick) return;   // 20261027 ZJH 没选 AI 工具 / 正在挑
    m_strSampleMsgKey = m_strStation + QLatin1Char('/') + strNode;  // 20261031 ZJH 消息归这个工位与工具
    QString strWhy;              // 20261027 ZJH 不能加的原因
    SampleCropParams params;     // 20261027 ZJH 取图参数
    QVariantList base;           // 20261027 ZJH 这一轮的输入基准
    HalconCpp::HImage img;       // 20261027 ZJH 裁出来的那张
    // 20261031 ZJH 依次核权限、当前图就绪、裁图，有一关不过就不加
    if (!sampleEditAllowed(&strWhy) || !sampleCurrentReady(&params, &base, &strWhy) || !sampleCropOf(params, m_mapLastImages, base, &img, &strWhy)) {
        m_strSampleMsg = strWhy;  // 20261031 ZJH 原因写进消息
        syncSamplePage();         // 20261031 ZJH 样本页摆出
        return;   // 20261027 ZJH 不加
    }
    SampleLibrary lib(sampleDirFor(m_strStation, strNode));  // 20261031 ZJH 这个工具的样本库
    QString strErr;      // 20261031 ZJH 读索引或存图失败的原因
    lib.load(&strErr);   // 20261027 ZJH 索引读坏了：按盘上的图接着加（save 会写一份好的）
    QString strPath;     // 20261027 ZJH 落盘路径
    // 20261027 ZJH A3 评审二：试跑报的来源是图像源读的文件名（不带目录）——只有绝对路径才记（不然与挑图的来源对不上、查重形同虚设）
    const QString strSource = QFileInfo(m_strLastSourceFile).isAbsolute() ? m_strLastSourceFile : QString();
    // 20261031 ZJH 存进样本库，成功拿到落盘路径
    if (!lib.add(img, bOk, strSource, &strPath, &strErr)) {
        m_strSampleMsg = tr("样本没存进去：%1").arg(strErr);  // 20261031 ZJH 说没存进去的原因
    } else {  // 20261031 ZJH 存好了
        QString strIndexErr;  // 20261031 ZJH 索引写不进去时的原因
        const bool bIndexOk = recordSampleStep(m_strStation, strNode, lib, {strPath}, bOk, &strIndexErr);  // 20261031 ZJH 登记成一步撤销并更新索引
        // 20261031 ZJH 消息：加了几张、存在哪个配方、库里现在各几张
        m_strSampleMsg = tr("加了 %1 张 %2 样本（存在配方「%3」里）：现在 OK %4 · NG %5").arg(1).arg(bOk ? QStringLiteral("OK") : QStringLiteral("NG"), m_solution.strName)
                             .arg(lib.count(true)).arg(lib.count(false));
        // 20261031 ZJH 补一句索引没写进去
        if (!bIndexOk) m_strSampleMsg += tr("；索引写不进去（%1）：下次打开按盘上的图数").arg(strIndexErr);
    }
    m_pToolBar->setHint(m_strSampleMsg, false);  // 20261031 ZJH 顶栏说一句
    syncSamplePage();  // 20261031 ZJH 样本页重摆
}

// 20261031 ZJH 样本页「从生产里挑 OK / NG」：取最近的生产图逐张跑到这个工具，裁出样本存库
void FlowEditController::onSamplePick(bool bOk) {
    const QString strNode = sampleNodeNow(nullptr);                   // 20261031 ZJH 样本页对着的工具
    if (strNode.isEmpty() || m_pPick || !m_fnSampleSources) return;   // 20261027 ZJH 没选 AI 工具 / 正在挑 / 没接
    m_strSampleMsgKey = m_strStation + QLatin1Char('/') + strNode;    // 20261031 ZJH 消息归这个工位与工具
    const vision::StationDef* pDef = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位定义
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;  // 20261031 ZJH 这个工具
    QString strWhy;   // 20261027 ZJH 不能挑的原因
    // 20261031 ZJH 工具不在、不在调机态或没有改参权限
    if (!pNode || !sampleEditAllowed(&strWhy)) {
        m_strSampleMsg = strWhy;  // 20261031 ZJH 原因写进消息
        syncSamplePage();         // 20261031 ZJH 样本页摆出
        return;                   // 20261031 ZJH 不挑
    }
    // 20261027 ZJH A3 评审二 重要 1：图像源读自己的文件 / 文件夹时不看传进来的帧——挑来的生产图喂不进去，挑 20 张会是同一张
    const SampleCropParams cropNow = sampleCropParamsOf(pNode->params);
    const vision::FlowNode* pSrc = sampleImageSourceOf(pDef->flow, cropNow.strImageFrom);  // 20261031 ZJH 给这个工具供图的图像源节点
    // 20261031 ZJH 图像源不是相机来源：生产图喂不进去
    if (pSrc && pSrc->params.value(QStringLiteral("source"), QStringLiteral("camera")).toString() != QLatin1String("camera")) {
        m_strSampleMsg = tr("这个工位的图像源读的是文件 / 文件夹：生产图喂不进去（挑图要相机来源的工位）");                    // 20261031 ZJH 说要相机来源的工位
        syncSamplePage();  // 20261031 ZJH 样本页摆出
        return;            // 20261031 ZJH 不挑
    }
    BatchRunner* pRunner = ensureSampleRunner();  // 20261031 ZJH 挑图用的批跑器，第一次要时才建
    // 20261031 ZJH 没有批跑器或它正忙
    if (!pRunner || pRunner->busy()) {
        m_strSampleMsg = tr("挑图的执行器正忙，过一会再点");    // 20261031 ZJH 说执行器忙
        syncSamplePage();  // 20261031 ZJH 样本页摆出
        return;            // 20261031 ZJH 不挑
    }
    const int nWant = bOk ? kSamplePickOk : kSamplePickNg;   // 20261027 ZJH 一次几张
    // 20261027 ZJH 评审 I8：挑 NG 按库里的 NG 取（NG 率低时按判定滤 300 张可能一张都没有）；仿真来源在组合根就不交
    const QVector<SampleSource> vecSrc = m_fnSampleSources(m_strStation, 300, !bOk, &strWhy);
    auto pPick = std::make_unique<SamplePick>(sampleDirFor(m_strStation, strNode));  // 20261031 ZJH 这一批的状态，指向这个工具的样本库
    pPick->lib.load(nullptr);            // 20261031 ZJH 读索引，用来查已在库里的来源
    QVector<ImageSetEntry> vecEntries;   // 20261027 ZJH 这一批
    QSet<QString> setBatch;              // 20261027 ZJH 批内同一张不挑两次
    // 20261031 ZJH 逐条看候选生产图，挑够张数为止
    for (const SampleSource& src : vecSrc) {
        if (src.bOk != bOk) continue;   // 20261027 ZJH 按判定挑
        const QString strKey = QDir::cleanPath(src.strPath).toLower();  // 20261031 ZJH 路径规范化后作批内去重的键
        // 20261031 ZJH 已在库里、批内挑过或文件没了：跳过
        if (pPick->lib.hasSource(src.strPath) || setBatch.contains(strKey) || !QFileInfo::exists(src.strPath)) {
            ++pPick->nSkipped;          // 20261031 ZJH 记跳过的张数
            continue;
        }
        setBatch.insert(strKey);        // 20261031 ZJH 记下批内已挑
        ImageSetEntry e;                // 20261031 ZJH 一张待跑的图
        e.strPath = src.strPath;        // 20261031 ZJH 图的路径
        e.strName = QFileInfo(src.strPath).fileName();  // 20261031 ZJH 图的文件名
        e.nHint = bOk ? 1 : 0;          // 20261031 ZJH 判定提示：OK 记 1、NG 记 0
        vecEntries.push_back(e);        // 20261031 ZJH 加进这一批
        if (vecEntries.size() >= nWant) break;          // 20261031 ZJH 挑够了就停
    }
    // 20261031 ZJH 一张可挑的都没有：说原因，不起批
    if (vecEntries.isEmpty()) {
        // 20261031 ZJH 有来源那边的原因就用它，否则说最近的生产图里没有可挑的
        m_strSampleMsg = !strWhy.isEmpty() ? strWhy
                         : tr("最近的生产图里没有可挑的 %1（同工位、同配方、还不在库里的）").arg(bOk ? QStringLiteral("OK") : QStringLiteral("NG"));
        syncSamplePage();  // 20261031 ZJH 样本页摆出原因
        return;            // 20261031 ZJH 不起批
    }
    // 20261027 ZJH 评审 I2：开始时记下工位 / 节点 / 配方 / 目录，逐张与完成时核对（中途换配方、改工位名、删工位就整批作废）
    pPick->strStation = m_strStation;
    pPick->strNode = strNode;  // 20261031 ZJH 记下挑给哪个工具
    pPick->strRecipe = m_solution.strName;  // 20261031 ZJH 记下当时的配方名
    pPick->bOk = bOk;                       // 20261031 ZJH 记下挑的是 OK 还是 NG
    pPick->crop = cropNow;            // 20261031 ZJH 记下当时的裁图参数
    pRunner->setStopAfter(strNode);   // 20261027 ZJH 评审 I6：每张只跑到这个工具
    // 20261027 ZJH A3 评审二：帧记成供图那个图像源的相机（多相机工位按相机名挑帧）
    pRunner->setFrameCamera(pSrc ? pSrc->params.value(QStringLiteral("camera")).toString() : QString());
    m_pPick = std::move(pPick);       // 20261027 ZJH 先挂上：start 里同步发的 progress 要认得这一批
    // 20261031 ZJH 起批，逐张回调存样本。起不来就撤掉这一批并说执行器忙
    if (!pRunner->start(pDef->flow, m_strStation, vecEntries)) {
        m_pPick.reset();   // 20261027 ZJH 评审次要项：起不来不留在挑的状态
        m_strSampleMsg = tr("挑图的执行器正忙，过一会再点");  // 20261031 ZJH 说执行器忙
    }
    syncSamplePage();      // 20261031 ZJH 样本页按挑图状态重摆
}

// 20261031 ZJH 核挑图期间配方、工位、节点、样本目录变没变：变了返回原因，没变返回空
QString FlowEditController::samplePickDrift(const SamplePick& pick) const {
    // 20261027 ZJH 评审 I2：开始之后配方、工位、节点、样本目录（资产前缀）任一变了：这一批不能写进现在那个库。
    // 收尾时这一批已从 m_pPick 摘下来了（评审二用例抓到：原来读 m_pPick、收尾那次核永远说没变），所以按参数给
    if (m_solution.strName != pick.strRecipe) return tr("挑图期间换了配方");
    const vision::StationDef* pDef = m_solution.station(pick.strStation);  // 20261031 ZJH 按挑图开始时记下的工位名找
    if (!pDef || !pDef->flow.node(pick.strNode)) return tr("挑图期间工位或工具改名 / 删掉了");  // 20261031 ZJH 工位或工具不在了：返回原因
    if (sampleDirFor(pick.strStation, pick.strNode) != pick.lib.dir()) return tr("挑图期间样本目录变了");  // 20261031 ZJH 样本目录变了（资产前缀改过）：返回原因
    return QString();   // 20261027 ZJH 没变
}

// 20261031 ZJH 挑图批里跑完一张：按这一轮的输入基准裁出样本图，当场存进样本库
void FlowEditController::onSamplePickItem(const ImageSetEntry& entry, const LocalRunResult& result) {
    if (!m_pPick || !m_pPick->strDrift.isEmpty()) return;   // 20261027 ZJH 不是这里起的批 / 已经作废
    m_pPick->strDrift = samplePickDrift(*m_pPick);          // 20261031 ZJH 每张都核一次挑图期间有没有变
    // 20261031 ZJH 变了：这一批作废
    if (!m_pPick->strDrift.isEmpty()) {
        if (m_pSampleRunner) m_pSampleRunner->cancel();   // 20261027 ZJH 作废了：不再往下跑
        return;  // 20261031 ZJH 不存这一张
    }
    // 20261027 ZJH 每张只跑到这个工具，它看到的输入基准在报告里（没进报告 = 没跑到：上游失败了）
    QString strWhy;
    HalconCpp::HImage img;  // 20261031 ZJH 裁出来要存的样本图
    const auto itBase = result.report.inputBases.constFind(m_pPick->strNode);  // 20261031 ZJH 在报告里找这个工具看到的输入基准
    const bool bHasBase = itBase != result.report.inputBases.constEnd();       // 20261031 ZJH 有没有跑到这个工具，没跑到就没有基准
    const QString strFail = firstNodeFailure(result.report);   // 20261027 ZJH A3 评审二：说真原因（节点的报错），不是笼统一句
    // 20261031 ZJH 图像源读的是自己的文件：这一张不是挑来的图
    if (!result.strSourceFile.isEmpty()) {
        strWhy = tr("图像源读的是自己的文件，没用挑来的图");   // 20261027 ZJH 评审二 重要 1：开挑前拦过，防一手
    } else if (!m_pPick->crop.bWhole && !bHasBase) {           // 20261031 ZJH 要按框裁却没跑到这个工具：缺基准
        strWhy = !strFail.isEmpty() ? strFail : (!result.strError.isEmpty() ? result.strError : tr("没跑到这个工具"));   // 20261027 ZJH 矩形框要这一轮的基准
    } else if (sampleCropOf(m_pPick->crop, result.images, bHasBase ? itBase.value() : QVariantList(), &img, &strWhy)) {  // 20261031 ZJH 按裁图参数与基准裁出样本图
        QString strPath;   // 20261027 ZJH 落盘路径
        QString strErr;    // 20261031 ZJH 存不进库时的原因
        // 20261031 ZJH 存进样本库（记下原图路径防重复挑），成功拿到落盘路径
        if (m_pPick->lib.add(img, m_pPick->bOk, entry.strPath, &strPath, &strErr)) {
            m_pPick->lstNew << strPath;   // 20261027 ZJH 评审 I3：当场落盘，像素不留
            return;                       // 20261031 ZJH 存好了
        }
        m_pPick->lstFailed << strErr;     // 20261031 ZJH 记下存不进去的原因
        return;  // 20261031 ZJH 这一张到此为止
    }
    if (m_pPick->strMissWhy.isEmpty()) m_pPick->strMissWhy = strWhy;   // 20261027 ZJH 记第一张的原因
}

// 20261031 ZJH 挑图批跑完：核变没变，变了整批作废删图，否则登记成一步撤销并在样本页说结果
void FlowEditController::onSamplePickDone(const QVector<quartz::ui::BatchItemResult>& vecResults, bool bCancelled) {
    if (!m_pPick) return;   // 20261027 ZJH 不是这里起的批
    const std::unique_ptr<SamplePick> pPick = std::move(m_pPick);   // 20261027 ZJH 这一批到此为止
    if (pPick->strDrift.isEmpty()) pPick->strDrift = samplePickDrift(*pPick);  // 20261031 ZJH 收尾再核一次挑图期间有没有变
    QString strEditWhy;   // 20261027 ZJH 评审 I6：提交前再核一次调机态与权限（挑的时候可能登出 / 切了生产态）
    // 20261031 ZJH 登出或切了生产态也按作废处理
    if (pPick->strDrift.isEmpty() && !sampleEditAllowed(&strEditWhy)) pPick->strDrift = strEditWhy;
    const QString strLabel = pPick->bOk ? QStringLiteral("OK") : QStringLiteral("NG");  // 20261031 ZJH 消息里用的判定标签
    QString strMsg;   // 20261027 ZJH 给人看的结果
    // 20261027 ZJH 读图失败的那张没回调：总数里减掉收到的与写不进去的，剩下都算取不到
    const int nMissed = qMax(0, static_cast<int>(vecResults.size()) - static_cast<int>(pPick->lstNew.size()) - static_cast<int>(pPick->lstFailed.size()));
    // 20261031 ZJH 作废：已写的图删掉，说为什么
    if (!pPick->strDrift.isEmpty()) {
        for (const QString& strPath : pPick->lstNew) QFile::remove(strPath);   // 20261027 ZJH 已写的删掉（索引没动过）
        strMsg = tr("%1：这一批作废（已写的 %2 张删掉）").arg(pPick->strDrift).arg(pPick->lstNew.size());  // 20261031 ZJH 消息：作废原因与删掉的张数
    } else if (!pPick->lstNew.isEmpty()) {  // 20261031 ZJH 有新存进去的样本
        QString strIndexErr;  // 20261031 ZJH 索引写不进去时的原因
        // 20261031 ZJH 登记成一步撤销并更新样本索引
        const bool bIndexOk = recordSampleStep(pPick->strStation, pPick->strNode, pPick->lib, pPick->lstNew, pPick->bOk, &strIndexErr);
        // 20261031 ZJH 消息：加了几张、存在哪个配方、库里现在各几张
        strMsg = tr("加了 %1 张 %2 样本（存在配方「%3」里）：现在 OK %4 · NG %5").arg(pPick->lstNew.size()).arg(strLabel, pPick->strRecipe)
                     .arg(pPick->lib.count(true)).arg(pPick->lib.count(false));
        // 20261031 ZJH 补一句没存进去的张数与第一条原因
        if (!pPick->lstFailed.isEmpty()) strMsg += tr("；%1 张没存进去：%2").arg(pPick->lstFailed.size()).arg(pPick->lstFailed.first());
        // 20261031 ZJH 补一句没取到图的张数与原因
        if (nMissed > 0) strMsg += tr("；%1 张没取到图（%2）").arg(nMissed).arg(pPick->strMissWhy.isEmpty() ? tr("读不了图") : pPick->strMissWhy);
        // 20261031 ZJH 补一句索引没写进去
        if (!bIndexOk) strMsg += tr("；索引写不进去（%1）：下次打开按盘上的图数").arg(strIndexErr);
    } else {  // 20261031 ZJH 一张都没存进去
        // 20261031 ZJH 有存失败说存失败，否则说一张都没取到
        strMsg = !pPick->lstFailed.isEmpty() ? tr("样本没存进去：%1").arg(pPick->lstFailed.first())
                                            : tr("一张都没取到（%1 张：%2）").arg(nMissed).arg(pPick->strMissWhy.isEmpty() ? tr("读不了图") : pPick->strMissWhy);
    }
    // 20261031 ZJH 补一句跳过的张数
    if (pPick->nSkipped > 0) strMsg += tr("；跳过 %1 张（已在库里或文件没了）").arg(pPick->nSkipped);
    if (bCancelled && pPick->strDrift.isEmpty()) strMsg += tr("（中途停了）");  // 20261031 ZJH 被停下且没作废：注明中途停了
    m_strSampleMsg = strMsg;  // 20261031 ZJH 结果记成样本页消息
    m_strSampleMsgKey = pPick->strStation + QLatin1Char('/') + pPick->strNode;  // 20261031 ZJH 消息归这个工位与工具，换到别的工具不显示
    m_pToolBar->setHint(strMsg, false);  // 20261031 ZJH 顶栏也说一句
    syncSamplePage();                    // 20261031 ZJH 样本页按结果重摆
}

// ============================================================================
// 20261027 ZJH A4 训练（设计 docs/superpowers/specs/2026-10-27-quartz-a4-train-deploy-design.md）
// ============================================================================

void FlowEditController::setTrainSupport(TrainSupport support) {
    if (m_train.pRunner) disconnect(m_train.pRunner, nullptr, this, nullptr);   // 20261027 ZJH 换一个：断开旧的
    m_train = std::move(support);  // 20261031 ZJH 换上新的训练支持
    if (m_train.pRunner) connect(m_train.pRunner, &TrainRunner::changed, this, [this] { syncSamplePage(); });   // 20261027 ZJH 进度 / 状态变了
    syncSamplePage();              // 20261031 ZJH 样本页按新支持重摆
}

// 20261031 ZJH 填样本页的训练段：位置与路径、退回 / 导入 / 设置可用性、这个节点最近一单的状态、能不能送训
void FlowEditController::fillTrainState(const QString& strNode, const QString& strType, const vision::FlowNode* pNode, bool bGateReady,
                                        const QString& strGateText, bool bEdit, const QString& strEditWhy, SamplePanelState* pS) const {
    SamplePanelState& s = *pS;  // 20261031 ZJH 往调用方给的状态里填
    s.bAnomaly = strType == QLatin1String("DlAnomaly");  // 20261031 ZJH 异常检测才在 Quartz 里训，其它只起标注工程
    s.nWhere = AppSettings::trainWhere() == QLatin1String("local") ? 0 : 1;  // 20261031 ZJH 训练位置：0 本机、1 训练机
    s.strSisterExe = AppSettings::trainSisterExe();      // 20261031 ZJH 姊妹程序路径
    s.strSharedRoot = AppSettings::trainSharedRoot();    // 20261031 ZJH 训练机共享目录
    // 20261027 ZJH 退回上一版：参数里记着上一版就露
    const QString strPrev = pNode ? pNode->params.value(QStringLiteral("prevModelDir")).toString().trimmed() : QString();
    s.bCanRollback = bEdit && !strPrev.isEmpty();        // 20261031 ZJH 能改且记着上一版才能退回
    s.strRollback = tr("退回上一版（%1）").arg(QFileInfo(strPrev).fileName());  // 20261031 ZJH 退回按钮文字带上一版的目录名
    s.bCanImport = bEdit;  // 20261031 ZJH 能改就能导入交付包
    s.strImportWhy = strEditWhy;  // 20261031 ZJH 不能导入时的原因
    QString strSetWhy;   // 20261027 ZJH 评审 I2：训练设置的闸（姊妹项目 exe 会被 Quartz 起起来：要系统设置权限）
    s.bCanSettings = trainSettingsAllowed(&strSetWhy);  // 20261031 ZJH 训练设置能不能改
    s.strSettingsWhy = strSetWhy;                       // 20261031 ZJH 不能改时的原因
    TrainRunner* pRunner = m_train.pRunner;             // 20261031 ZJH 训练执行器（组合根注入）
    if (!pRunner) {   // 20261027 ZJH 没接训练（用例 / 老组合根）
        s.strSendWhy = tr("训练没接上");                     // 20261031 ZJH 送训按钮灰着的原因
        return;           // 20261031 ZJH 后面都要执行器
    }
    TrainJobRecord rec;   // 20261027 ZJH 这个节点最近一单
    const bool bHasRec = pRunner->currentFor(m_strStation, strNode, &rec);  // 20261031 ZJH 取这个节点最近一单的记录
    const bool bMine = bHasRec && trainJobActive(rec.eState) && pRunner->busy() && pRunner->activeKey() == m_strStation + QLatin1Char('/') + strNode;   // 20261027 ZJH 在途的就是这个节点的
    // 20261031 ZJH 这个节点正在训：显示进度
    if (bMine) {
        s.strTrain = pRunner->progressText();  // 20261031 ZJH 进度文字
        s.bCanAbandon = bEdit;                 // 20261031 ZJH 能改就能放弃
    } else if (bHasRec && (rec.eState == TrainJobState::Done || rec.eState == TrainJobState::Deployed)) {  // 20261031 ZJH 训好待部署，或部署过
        // 20261031 ZJH 工具当前指向的模型目录
        const QString strCurModel = pNode ? pNode->params.value(QStringLiteral("modelDir")).toString().trimmed() : QString();
        // 20261027 ZJH 评审 I8：部署过的、模型正指着它 = 没什么可说的；部署过但现在没在用（撤销了部署）= 能再部署回去
        if (rec.eState == TrainJobState::Deployed && (rec.strDeployedRel.isEmpty() || strCurModel == rec.strDeployedRel)) {
            // 20261027 ZJH 已部署、在用：不露训练段的一句
        } else {
        // 20261027 ZJH 训好了：评估一句（原型：「训好了：评估 漏检 x · 误判 y · 推荐阈值 z」）
        QString strEval;
        // 20261031 ZJH 有评估：漏检、误判、推荐阈值
        if (rec.eval.bHas) {
            // 20261027 ZJH 评审 I7：评估里没有 NG 图时漏检无从谈起（异常检测工程只用良品），照实说
            const QString strMiss = rec.eval.nNgImages == 0 ? tr("漏检没法评估（评估里没有 NG 图）")
                                                            : tr("漏检 %1").arg(rec.eval.nMiss < 0 ? QStringLiteral("—") : QString::number(rec.eval.nMiss));
            // 20261031 ZJH 评估一句：漏检与误判，没有数时写破折号
            strEval = tr("%1 · 误判 %2").arg(strMiss, rec.eval.nOverkill < 0 ? QStringLiteral("—") : QString::number(rec.eval.nOverkill));
            // 20261031 ZJH 有推荐阈值时补上
            if (rec.eval.bHasThreshold) strEval += tr(" · 推荐阈值 %1").arg(rec.eval.dThreshold, 0, 'g', 4);
        } else {  // 20261031 ZJH 没有评估
            strEval = tr("没有评估");  // 20261031 ZJH 说没有评估
        }
        // 20261031 ZJH 训练段文字：部署过但没在用，或训好了
        s.strTrain = rec.eState == TrainJobState::Deployed ? tr("部署过、现在没在用（%1 张 OK 训的）：评估 %2").arg(rec.nOk).arg(strEval)
                                                            : tr("训好了（%1 张 OK 训的）：评估 %2").arg(rec.nOk).arg(strEval);
        // 20261031 ZJH 有作业留言时附上
        if (!rec.strMessage.isEmpty()) s.strTrain += tr("；%1").arg(rec.strMessage);
        if (rec.strRecipe != m_solution.strName) {   // 20261027 ZJH 裁定 A4-6：别的配方训的，不能部署到这个配方
            // 20261031 ZJH 说要换回那个配方再部署
            s.strTrain += tr("（这一版是配方「%1」训的：换回那个配方再部署）").arg(rec.strRecipe);
        } else {  // 20261031 ZJH 本配方训的
            s.bCanDeploy = bEdit;                    // 20261031 ZJH 能改就能部署
        }
        s.bCanAbandon = bEdit && rec.eState == TrainJobState::Done;  // 20261031 ZJH 只有训好还没部署的才能放弃
        }
    } else if (bHasRec && rec.eState == TrainJobState::Failed) {     // 20261031 ZJH 上一单失败
        s.strTrain = tr("上一单没训成：%1").arg(rec.strMessage);            // 20261031 ZJH 说失败原因
        s.bTrainBad = true;  // 20261031 ZJH 标红
    }
    // 20261031 ZJH 这个节点的标注工程有留言时，训练段改显示它
    if (!pRunner->labelMessage().isEmpty() && pRunner->labelKey() == m_strStation + QLatin1Char('/') + strNode) s.strTrain = pRunner->labelMessage();
    // 20261027 ZJH 能不能送
    const bool bLocal = s.nWhere == 0;  // 20261031 ZJH 训练位置是本机
    // 20261031 ZJH 不能改：送训灰着说原因
    if (!bEdit) {
        s.strSendWhy = strEditWhy;      // 20261031 ZJH 调机态或权限的原因
    } else if (pRunner->busy() || pRunner->labelBusy()) {  // 20261031 ZJH 执行器忙：一次只训一单
        s.strSendWhy = bMine ? tr("这个工具有一单在训") : tr("已经有一单在训：一次只训一单");  // 20261031 ZJH 分是不是这个工具在训
    } else if (!pRunner->hasCli()) {  // 20261031 ZJH 没配姊妹程序
        s.strSendWhy = tr("没配姊妹项目（点下面「姊妹项目」选 QuartzDLTool.exe）");       // 20261031 ZJH 说去哪里配
    } else if (!bGateReady) {         // 20261031 ZJH 样本没到门槛
        s.strSendWhy = strGateText;   // 20261027 ZJH 样本不够：门槛那句
    } else if (s.bAnomaly && bLocal && m_train.fnLineRunning && m_train.fnLineRunning()) {  // 20261031 ZJH 异常检测在本机训且产线在跑
        s.strSendWhy = tr("产线在跑：本机训练只在停线时（或改送训练机）");  // 20261031 ZJH 本机训练只在停线时
    } else if (!bLocal && s.strSharedRoot.isEmpty()) {  // 20261031 ZJH 送训练机却没配共享目录
        s.strSendWhy = tr("没配训练机共享目录（点下面「训练机共享目录」选）");  // 20261031 ZJH 说去哪里配
    } else {  // 20261031 ZJH 条件都满足
        s.bCanSend = true;  // 20261031 ZJH 送训按钮可用
    }
}

// 20261031 ZJH 样本页「送去训练」：异常检测提交训练作业，分类与分割起标注工程
void FlowEditController::onTrainSend() {
    QString strType;  // 20261031 ZJH 节点的工具类型
    const QString strNode = sampleNodeNow(&strType);  // 20261031 ZJH 样本页当前对着的工具
    if (strNode.isEmpty() || !m_train.pRunner) return;  // 20261031 ZJH 没有工具或没接训练：不做
    m_strSampleMsgKey = m_strStation + QLatin1Char('/') + strNode;  // 20261031 ZJH 消息归这个工位与工具
    QString strWhy;  // 20261031 ZJH 不能做的原因
    // 20261031 ZJH 不在调机态或没有改参权限
    if (!sampleEditAllowed(&strWhy)) {
        m_strSampleMsg = strWhy;  // 20261031 ZJH 原因写进样本页消息
        syncSamplePage();         // 20261031 ZJH 样本页摆出原因
        return;                   // 20261031 ZJH 不送
    }
    SampleLibrary lib(sampleDirFor(m_strStation, strNode));  // 20261031 ZJH 这个工具的样本库
    lib.load(nullptr);    // 20261031 ZJH 读样本索引
    const SampleGate gate = sampleGate(sampleKindOf(strType), lib.count(true), lib.count(false));  // 20261031 ZJH 按工具种类与 OK / NG 张数判样本够不够
    if (!gate.bReady) {   // 20261027 ZJH 按钮灰着时点不到；防一手
        m_strSampleMsg = gate.strText;  // 20261031 ZJH 说样本门槛
        syncSamplePage();               // 20261031 ZJH 样本页摆出
        return;           // 20261031 ZJH 不送
    }
    const bool bLocal = AppSettings::trainWhere() == QLatin1String("local");  // 20261031 ZJH 训练位置是不是本机
    TrainRunner::Request req;  // 20261031 ZJH 训练请求
    req.strStation = m_strStation;  // 20261031 ZJH 哪个工位
    req.strNode = strNode;          // 20261031 ZJH 哪个工具
    req.strRecipe = m_solution.strName;  // 20261031 ZJH 哪个配方，部署时要核对
    req.strToolType = strType;           // 20261031 ZJH 工具类型
    req.eWhere = bLocal ? TrainWhere::Local : TrainWhere::Shared;  // 20261031 ZJH 本机还是训练机
    req.strSampleOkDir = lib.dir() + QStringLiteral("/OK");        // 20261031 ZJH OK 样本目录
    req.strSampleDir = lib.dir();        // 20261031 ZJH 样本根目录
    // 20261031 ZJH 工作目录：本机用组合根给的，训练机用共享目录
    req.strWorkRoot = bLocal ? (m_train.fnLocalWorkRoot ? m_train.fnLocalWorkRoot() : QString()) : AppSettings::trainSharedRoot();
    // 20261031 ZJH 交付包落在哪，由组合根给
    req.strPackageRoot = m_train.fnPackageRoot ? m_train.fnPackageRoot() : QString();
    req.nOk = lib.count(true);           // 20261031 ZJH OK 张数
    req.nNg = lib.count(false);          // 20261031 ZJH NG 张数
    bool bOk = false;                    // 20261031 ZJH 提交成没成
    // 20261031 ZJH 异常检测：在 Quartz 里训
    if (strType == QLatin1String("DlAnomaly")) {
        if (bLocal && m_train.fnLineRunning && m_train.fnLineRunning()) {   // 20261027 ZJH 裁定 A4-4：本机训练只在停线时
            m_strSampleMsg = tr("产线在跑：本机训练只在停线时（或改送训练机）");                  // 20261031 ZJH 说本机训练只在停线时
            syncSamplePage();  // 20261031 ZJH 样本页摆出
            return;            // 20261031 ZJH 不送
        }
        bOk = m_train.pRunner->submit(req, &strWhy);              // 20261031 ZJH 提交训练作业
        // 20261031 ZJH 消息：送去哪了，或提交失败的原因
        m_strSampleMsg = bOk ? (bLocal ? tr("送去本机训练了：训练期间不能启动生产") : tr("送去训练机了")) : strWhy;
    } else {  // 20261031 ZJH 分类与分割：起标注工程
        bOk = m_train.pRunner->startLabelProject(req, &strWhy);   // 20261027 ZJH 裁定 A4-2：分类 / 分割只起工程，标注在姊妹项目里做
        m_strSampleMsg = bOk ? tr("正在起标注工程…") : strWhy;           // 20261031 ZJH 消息：正在起工程，或失败原因
    }
    // 20261031 ZJH 送成了：记审计
    if (bOk) {
        foundation::Audit::record(strType == QLatin1String("DlAnomaly") ? QStringLiteral("送去训练") : QStringLiteral("送去标注"),   // i18n: skip（审计）
                                  m_strStation + QLatin1Char('/') + strNode,
                                  QStringLiteral("%1（OK %2 · NG %3，配方 %4）").arg(bLocal ? QStringLiteral("本机") : QStringLiteral("训练机"))   // i18n: skip（审计）
                                      .arg(req.nOk).arg(req.nNg).arg(m_solution.strName));
    }
    m_pToolBar->setHint(m_strSampleMsg, !bOk);  // 20261031 ZJH 顶栏说结果，失败标红
    syncSamplePage();  // 20261031 ZJH 样本页重摆
}

// 20261031 ZJH 训练设置能不能改：调机态、改参与系统设置权限都有，且没有一单在训
bool FlowEditController::trainSettingsAllowed(QString* pWhy) const {
    if (!sampleEditAllowed(pWhy)) return false;   // 20261027 ZJH 调机态 + 改参数
    // 20261031 ZJH 没有系统设置权限
    if (!PermGuard::instance().can(Capability::SystemSettings)) {
        if (pWhy) *pWhy = tr("改训练设置要「系统设置」权限");   // 20261031 ZJH 说要什么权限
        return false;   // 20261027 ZJH 评审 I2：姊妹项目 exe 会被 Quartz 起起来
    }
    if (m_train.pRunner && (m_train.pRunner->busy() || m_train.pRunner->labelBusy())) {   // 20261027 ZJH 换命令行会杀掉在跑的那条
        if (pWhy) *pWhy = tr("有一单在训：训完（或放弃）再改训练设置");  // 20261031 ZJH 说训完再改
        return false;  // 20261031 ZJH 不能改
    }
    return true;   // 20261027 ZJH 能改
}

// 20261031 ZJH 模型参数写进方案之后的善后：面板、运行窗口跟上（S5：原来还有节点设置窗口），再做写参后的善后
void FlowEditController::commitModelParams(const QString& strNode) {
    // 20261027 ZJH 评审 I1：同别处写参数的尾巴——右栏面板、运行窗口跟上（S5：原来还有节点设置窗口），再善后
    m_pProps->refresh();  // 20261031 ZJH 右栏面板刷新
    // 20261031 ZJH 两个模型键各发一次参数已提交
    for (const QString& strKey : {QStringLiteral("modelDir"), QStringLiteral("prevModelDir")}) emit paramCommitted(m_strStation, strNode, strKey);
    // 20261031 ZJH 两个模型键各做一次写参后的善后
    for (const QString& strKey : {QStringLiteral("modelDir"), QStringLiteral("prevModelDir")}) afterParamWritten(m_strStation, strNode, strKey);
}

// 20261031 ZJH 部署交付包：拷进配方的模型目录（或复用已有那份），模型参数指过去并记下上一版，一步撤销。成功返回真
bool FlowEditController::deployPackage(const QString& strNode, const QString& strPkgDir, const QString& strStepText, QString* pMsg,
                                       const QString& strReuseRel, QString* pDeployedRel) {
    const vision::StationDef* pDef = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位定义
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;  // 20261031 ZJH 这个工具
    // 20261031 ZJH 工具不在了：部署不了
    if (!pNode) {
        if (pMsg) *pMsg = tr("工具不在了");  // 20261031 ZJH 说原因
        return false;                   // 20261031 ZJH 部署失败
    }
    QString strName, strWhy;  // 20261031 ZJH 包名与失败原因
    const QString strRecipes = foundation::Paths::recipes();  // 20261031 ZJH 配方根目录
    QString strRel;           // 20261027 ZJH 模型指向（相对配方目录）
    bool bCopied = false;     // 20261027 ZJH 这一次新拷的（换不上要删掉）
    // 20261031 ZJH 再部署：配方里那一份还在，且是这种工具的包
    if (!strReuseRel.isEmpty() && peekPackageFor(strRecipes + QLatin1Char('/') + strReuseRel, pNode->strType, &strName, &strWhy)) {
        strRel = strReuseRel;   // 20261027 ZJH 评审 I8：再部署——配方里那一份还在，指回去
    } else {                    // 20261031 ZJH 首次部署：从交付包拷进配方
        // 20261031 ZJH 核交付包：是不是包、种类对不对
        if (!peekPackageFor(strPkgDir, pNode->strType, &strName, &strWhy)) {
            if (pMsg) *pMsg = strWhy;  // 20261031 ZJH 原因交给调用方
            return false;   // 20261027 ZJH 不是交付包 / 种类不对
        }
        // 20261027 ZJH 裁定 A4-5：拷进 <配方资产前缀>/<工位>/models/<节点>/<包名>/（从不覆盖：撞名加 -2…），参数存相对配方目录的路径
        const QString strRelBase = vision::assetPrefixOf(m_solution) + QLatin1Char('/') + m_strStation + QStringLiteral("/models/") + sampleNodeSegment(strNode) + QLatin1Char('/') + strName;
        strRel = strRelBase;  // 20261031 ZJH 先试不加后缀的目录名
        // 20261031 ZJH 撞名就加 -2、-3 这样的后缀，直到不存在
        for (int k = 2; QFileInfo::exists(strRecipes + QLatin1Char('/') + strRel); ++k) strRel = strRelBase + QLatin1Char('-') + QString::number(k);
        const QString strDst = strRecipes + QLatin1Char('/') + strRel;  // 20261031 ZJH 拷到的绝对路径
        // 20261031 ZJH 整个目录树拷进去
        if (!copyDirTree(strPkgDir, strDst, &strWhy)) {
            // 20261031 ZJH 审核 P3e：改用 removeTreeNoFollow——QDir::removeRecursively 在 Windows 上钻进联接点，删到链接指向的别处（仓库约定一律不用它）
            foundation::removeTreeNoFollow(strDst);   // 20261027 ZJH 拷了一半的不留（目标是本次新建的，下面没有别人的东西）
            if (pMsg) *pMsg = tr("交付包拷不进配方：%1").arg(strWhy);            // 20261031 ZJH 说拷不进去的原因
            return false;                       // 20261031 ZJH 部署失败
        }
        bCopied = true;  // 20261031 ZJH 记下是本次新拷的
    }
    const QString strDst = strRecipes + QLatin1Char('/') + strRel;  // 20261031 ZJH 模型目录的绝对路径
    const QString strOld = pNode->params.value(QStringLiteral("modelDir")).toString();  // 20261031 ZJH 原先指向的模型，作为上一版记下
    if (m_pUndoSession) m_pUndoSession->checkUntouched();   // 20261027 ZJH 栈外写过（PLC 写参数这类）：先核掉，不让这一步把它认下
    const QByteArray baBefore = m_pUndoSession ? m_pUndoSession->stepSnapshot() : QByteArray();  // 20261031 ZJH 改之前的撤销快照
    // 20261027 ZJH 一步撤销只改参数（模型指过去、上一版记下）：拷进来的包留在 models/ 下不删（同模板版本库「从不覆盖」，大模型不进撤销快照）
    const QVariantMap values{{QStringLiteral("modelDir"), strRel}, {QStringLiteral("prevModelDir"), strOld}};
    // 20261031 ZJH 两个键一起写进方案（校验、热更新）
    if (!m_solution.setParams(m_strStation, strNode, values, m_registry, &strWhy)) {
        // 20261031 ZJH 审核 P3e：同上改用 removeTreeNoFollow（不钻链接 / 联接点）
        if (bCopied) foundation::removeTreeNoFollow(strDst);   // 20261027 ZJH 评审次要项：换不上就别留一份孤儿（本次新拷的）
        if (pMsg) *pMsg = tr("模型没换上：%1").arg(strWhy);    // 20261031 ZJH 说没换上的原因
        return false;             // 20261031 ZJH 部署失败
    }
    commitModelParams(strNode);   // 20261027 ZJH 评审 I1
    if (pDeployedRel) *pDeployedRel = strRel;  // 20261031 ZJH 把这次指向的相对路径交给调用方
    if (m_pUndoSession) m_pUndoSession->recordStep(strStepText, baBefore);  // 20261031 ZJH 登记成一步撤销
    foundation::Audit::record(QStringLiteral("部署模型"), m_strStation + QLatin1Char('/') + strNode,   // i18n: skip（审计）
                              QStringLiteral("%1 → %2（配方 %3）").arg(strOld.isEmpty() ? QStringLiteral("（没有）") : strOld, strRel, m_solution.strName));   // i18n: skip（审计）
    // 20261031 ZJH 消息：部署了哪个包、给哪个工具、上一版是什么
    if (pMsg) *pMsg = tr("部署了 %1：本配方的「%2」现在用它（上一版 %3）").arg(strName, strNode, strOld.isEmpty() ? tr("没有") : QFileInfo(strOld).fileName());
    return true;  // 20261031 ZJH 部署成功
}

// 20261031 ZJH 样本页「部署」：把这个节点训好的那一单部署进本配方
void FlowEditController::onTrainDeploy() {
    const QString strNode = sampleNodeNow(nullptr);  // 20261031 ZJH 样本页当前对着的工具
    if (strNode.isEmpty() || !m_train.pRunner) return;  // 20261031 ZJH 没有工具或没接训练：不做
    m_strSampleMsgKey = m_strStation + QLatin1Char('/') + strNode;  // 20261031 ZJH 消息归这个工位与工具
    QString strWhy;  // 20261031 ZJH 失败原因或部署结论
    TrainJobRecord rec;  // 20261031 ZJH 这个节点最近一单
    // 20261031 ZJH 不在调机态或没有改参权限
    if (!sampleEditAllowed(&strWhy)) {
        m_strSampleMsg = strWhy;  // 20261031 ZJH 原因写进消息
    } else if (!m_train.pRunner->currentFor(m_strStation, strNode, &rec) || (rec.eState != TrainJobState::Done && rec.eState != TrainJobState::Deployed)) {  // 20261031 ZJH 没有训好或部署过的那一单
        m_strSampleMsg = tr("没有训好待部署的模型");  // 20261031 ZJH 说没有可部署的
    } else if (rec.strRecipe != m_solution.strName) {   // 20261027 ZJH 裁定 A4-6
        m_strSampleMsg = tr("这一版是配方「%1」训的：换回那个配方再部署").arg(rec.strRecipe);  // 20261031 ZJH 说换回那个配方再部署
    } else if (QString strRel; deployPackage(strNode, rec.strPackageDir, tr("部署模型：%1").arg(strNode), &strWhy, rec.strDeployedRel, &strRel)) {  // 20261031 ZJH 部署交付包，带回指向的相对路径
        m_train.pRunner->markDeployed(rec.strId, strRel, nullptr);   // 20261027 ZJH 评审 I8：记下部署到哪一份（撤销部署后能再部署回来）
        m_strSampleMsg = strWhy;  // 20261031 ZJH 部署结论
    } else {                      // 20261031 ZJH 部署失败
        m_strSampleMsg = strWhy;  // 20261031 ZJH 失败原因
    }
    m_pToolBar->setHint(m_strSampleMsg, false);  // 20261031 ZJH 顶栏说一句
    syncSamplePage();             // 20261031 ZJH 样本页重摆
}

// 20261031 ZJH 样本页「放弃」：放弃这个节点在训或待部署的那一单
void FlowEditController::onTrainAbandon() {
    const QString strNode = sampleNodeNow(nullptr);  // 20261031 ZJH 样本页当前对着的工具
    if (strNode.isEmpty() || !m_train.pRunner) return;  // 20261031 ZJH 没有工具或没接训练：不做
    m_strSampleMsgKey = m_strStation + QLatin1Char('/') + strNode;  // 20261031 ZJH 消息归这个工位与工具
    QString strWhy;  // 20261031 ZJH 失败原因
    // 20261031 ZJH 不在调机态或没有改参权限
    if (!sampleEditAllowed(&strWhy)) {
        m_strSampleMsg = strWhy;  // 20261031 ZJH 原因写进消息
    } else if (TrainJobRecord rec; m_train.pRunner->currentFor(m_strStation, strNode, &rec) && m_train.pRunner->abandon(rec.strId, &strWhy)) {   // 20261027 ZJH 评审 C2：只放弃这个节点的那单
        m_strSampleMsg = tr("放弃了这一单");  // 20261031 ZJH 说放弃了
        foundation::Audit::record(QStringLiteral("放弃训练"), m_strStation + QLatin1Char('/') + strNode, QString());   // i18n: skip（审计）
    } else {  // 20261031 ZJH 没有可放弃的，或放弃失败
        m_strSampleMsg = strWhy.isEmpty() ? tr("没有在训或待部署的作业") : strWhy;  // 20261031 ZJH 说原因
    }
    syncSamplePage();  // 20261031 ZJH 样本页重摆
}

// 20261031 ZJH 样本页「退回上一版」：模型与上一版互换，一步撤销
void FlowEditController::onTrainRollback() {
    const QString strNode = sampleNodeNow(nullptr);  // 20261031 ZJH 样本页当前对着的工具
    if (strNode.isEmpty()) return;                   // 20261031 ZJH 没有工具：不做
    m_strSampleMsgKey = m_strStation + QLatin1Char('/') + strNode;  // 20261031 ZJH 消息归这个工位与工具
    const vision::StationDef* pDef = m_solution.station(m_strStation);  // 20261031 ZJH 当前工位定义
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;  // 20261031 ZJH 这个工具
    QString strWhy;  // 20261031 ZJH 失败原因
    // 20261031 ZJH 工具不在、不在调机态或没有改参权限
    if (!pNode || !sampleEditAllowed(&strWhy)) {
        m_strSampleMsg = strWhy;  // 20261031 ZJH 原因写进消息
        syncSamplePage();         // 20261031 ZJH 样本页摆出
        return;                   // 20261031 ZJH 不退
    }
    const QString strCur = pNode->params.value(QStringLiteral("modelDir")).toString();  // 20261031 ZJH 现在用的模型目录
    const QString strPrev = pNode->params.value(QStringLiteral("prevModelDir")).toString();  // 20261031 ZJH 上一版的模型目录
    // 20261031 ZJH 没记上一版
    if (strPrev.trimmed().isEmpty()) {
        m_strSampleMsg = tr("没有上一版");  // 20261031 ZJH 说没有上一版
        syncSamplePage();              // 20261031 ZJH 样本页摆出
        return;                        // 20261031 ZJH 不退
    }
    if (!QFileInfo::exists(abi::resolveRecipePath(strPrev) + QStringLiteral("/manifest.json"))) {   // 20261027 ZJH 评审次要项：上一版目录被删了
        m_strSampleMsg = tr("上一版的交付包不在了：%1").arg(strPrev);  // 20261031 ZJH 说上一版不在了
        syncSamplePage();  // 20261031 ZJH 样本页摆出
        return;            // 20261031 ZJH 不退
    }
    // 20261027 ZJH 裁定 A4-5：退回 = 两者互换（再点一次又回来），一步撤销
    if (m_pUndoSession) m_pUndoSession->checkUntouched();   // 20261027 ZJH 栈外写过：先核掉
    const QByteArray baBefore = m_pUndoSession ? m_pUndoSession->stepSnapshot() : QByteArray();  // 20261031 ZJH 改之前的撤销快照
    // 20261031 ZJH 两者互换写进方案
    if (!m_solution.setParams(m_strStation, strNode, QVariantMap{{QStringLiteral("modelDir"), strPrev}, {QStringLiteral("prevModelDir"), strCur}}, m_registry, &strWhy)) {
        m_strSampleMsg = tr("没退回去：%1").arg(strWhy);         // 20261031 ZJH 说没退回去的原因
    } else {  // 20261031 ZJH 退回成了
        commitModelParams(strNode);   // 20261027 ZJH 评审 I1
        // 20261031 ZJH 登记成一步撤销
        if (m_pUndoSession) m_pUndoSession->recordStep(tr("退回上一版模型：%1").arg(strNode), baBefore);
        foundation::Audit::record(QStringLiteral("退回上一版模型"), m_strStation + QLatin1Char('/') + strNode, QStringLiteral("%1 → %2").arg(strCur, strPrev));   // i18n: skip（审计）
        m_strSampleMsg = tr("退回了上一版：现在用 %1").arg(QFileInfo(strPrev).fileName());  // 20261031 ZJH 说现在用哪一版
    }
    m_pToolBar->setHint(m_strSampleMsg, false);  // 20261031 ZJH 顶栏说一句
    syncSamplePage();  // 20261031 ZJH 样本页重摆
}

// 20261031 ZJH 样本页「导入交付包」：选一个交付包目录，部署到这个工具
void FlowEditController::onTrainImport() {
    const QString strNode = sampleNodeNow(nullptr);  // 20261031 ZJH 样本页当前对着的工具
    if (strNode.isEmpty()) return;                   // 20261031 ZJH 没有工具：不做
    m_strSampleMsgKey = m_strStation + QLatin1Char('/') + strNode;  // 20261031 ZJH 消息归这个工位与工具
    QString strWhy;  // 20261031 ZJH 不能做的原因
    // 20261031 ZJH 不在调机态或没有改参权限
    if (!sampleEditAllowed(&strWhy)) {
        m_strSampleMsg = strWhy;  // 20261031 ZJH 原因写进消息
        syncSamplePage();         // 20261031 ZJH 样本页摆出
        return;                   // 20261031 ZJH 不导入
    }
    // 20261031 ZJH 选交付包目录：有注入的钩子用钩子，否则用系统选文件夹框
    const QString strDir = m_train.fnPickPath ? m_train.fnPickPath(tr("选交付包目录（里面有 manifest.json）"), false)
                                              : QFileDialog::getExistingDirectory(m_pSamplePanel, tr("选交付包目录（里面有 manifest.json）"));
    if (strDir.isEmpty()) return;   // 20261027 ZJH 取消
    // 20261031 ZJH 把选的交付包部署到这个节点，结论写进样本页消息
    deployPackage(strNode, strDir, tr("导入交付包：%1").arg(strNode), &m_strSampleMsg);
    m_pToolBar->setHint(m_strSampleMsg, false);  // 20261031 ZJH 顶栏也说一句结论
    syncSamplePage();               // 20261031 ZJH 样本页按新状态重摆
}

// 20261031 ZJH 训练设置：选姊妹程序 QuartzDLTool.exe（bExe 为真）或训练机共享目录，存进程序设置
void FlowEditController::onTrainPickPath(bool bExe) {
    QString strWhy;  // 20261031 ZJH 不能改时的原因
    if (!trainSettingsAllowed(&strWhy)) {   // 20261027 ZJH 评审 I2：调机态 + 系统设置权限 + 没单在训
        m_strSampleMsg = strWhy;            // 20261031 ZJH 原因写进样本页消息
        syncSamplePage();                   // 20261031 ZJH 样本页摆出原因
        return;  // 20261031 ZJH 不改设置
    }
    const QString strTitle = bExe ? tr("选姊妹项目 QuartzDLTool.exe") : tr("选训练机共享目录");  // 20261031 ZJH 文件框标题按选的是程序还是目录
    QString strPath;  // 20261031 ZJH 用户选的路径，取消时为空
    // 20261031 ZJH 组合根注入了选路径钩子（测试宿主等）：用它代替系统文件框
    if (m_train.fnPickPath) {
        strPath = m_train.fnPickPath(strTitle, bExe);  // 20261031 ZJH 交给钩子选
    } else if (bExe) {  // 20261031 ZJH 选程序：用系统打开文件框
        // 20261031 ZJH 以样本面板为父窗口，过滤器列出全部 exe，标签写着要选的程序名
        strPath = QFileDialog::getOpenFileName(m_pSamplePanel, strTitle, QString(), QStringLiteral("QuartzDLTool.exe (*.exe)"));
    } else {  // 20261031 ZJH 选目录：用系统选文件夹框
        strPath = QFileDialog::getExistingDirectory(m_pSamplePanel, strTitle);  // 20261031 ZJH 以样本面板为父窗口
    }
    if (strPath.isEmpty()) return;   // 20261027 ZJH 取消
    // 20261031 ZJH 选的是姊妹程序
    if (bExe) {
        AppSettings::setTrainSisterExe(strPath);  // 20261031 ZJH 存进程序设置
        if (m_train.fnSisterExeChanged) m_train.fnSisterExeChanged(strPath);   // 20261027 ZJH 组合根换命令行
    } else {  // 20261031 ZJH 选的是共享目录
        AppSettings::setTrainSharedRoot(strPath);  // 20261031 ZJH 存进程序设置
    }
    syncSamplePage();  // 20261031 ZJH 样本页按新设置重摆
}

// 20261031 ZJH 钉住预览：大图显示外来的这条记录，之后实时记录流不再换画面
void FlowEditController::pinPreview(const RecordView& v, const QString& strNodeFilter) {
    m_bPreviewPinned = true;                                       // 20261021 ZJH 之后记录流不换画面
    if (!imageBusy()) m_pPreview->showRecord(v, strNodeFilter);    // 20261021 ZJH 图上编辑会话占着画面时不换（同记录流）
}

// 20261031 ZJH 装配节点视图开关：开时预览条藏图上编辑工具、顶栏藏试跑按钮
void FlowEditController::setAssemblyNodeView(bool bOn) {
    m_pPreview->setEditToolsHidden(bOn);        // 20261021 ZJH 装配工步不在图上框、不取样、不调优
    m_pToolBar->setTrialButtonsVisible(!bOn);   // 20261021 ZJH 装配工步在生产轮里跑、不试跑
}

// 20261031 ZJH 解除钉住：预览条回到本编辑器自己的画面
void FlowEditController::unpinPreview() {
    if (!m_bPreviewPinned) return;   // 20261021 ZJH 没钉
    m_bPreviewPinned = false;                    // 20261031 ZJH 之后记录流照常换画面
    if (imageBusy() || m_bLocalResult) return;   // 20261021 ZJH 画面归图上编辑 / 摆着本地试跑结果（Q17 评审 A-10）：不动它
    m_pPreview->showRecord(RecordView(), m_strPreviewNode);   // 20261021 ZJH 复位标题与摘要
    m_pPreview->view()->clear();                             // 20261021 ZJH 丢掉外来的那一帧（下一条记录照常上屏）
}

// 20261103 ZJH S1a：草稿里这个工具的类型（宿主按它认「选中的是不是图像源」）；没有这个工具 = 空
QString FlowEditController::nodeTypeOf(const QString& strNode) const {
    const vision::FlowNode* pNode = strNode.isEmpty() ? nullptr : m_model.flow().node(strNode);   // 20261103 ZJH 按名字找草稿里的节点
    return pNode ? pNode->strType : QString();   // 20261103 ZJH 有就交回类型名
}

// 20261104 ZJH P3a：两个用例口挪到这里（成员改成守卫指针：头文件里只有前置声明，取指针要完整类型）
ToolFlowView* FlowEditController::toolFlowView() const { return m_pToolFlow.data(); }   // 20261011 ZJH 工具流程视图（宿主先没了 = 空）
SourceCameraPanel* FlowEditController::sourceCameraPanel() const { return m_pSourceCams.data(); }   // 20261026 ZJH 图像源的相机卡片（宿主先没了 = 空）
ToolWorkspace* FlowEditController::toolWorkspace() const { return m_pWorkspace.data(); }            // 20261104 ZJH P3 评审第 5 条：工具工作区（宿主先没了 = 空）
RulesPage* FlowEditController::rulesPage() const { return m_pRulesPage.data(); }                   // 20261111 ZJH S1：工作区里计算工具的规则表（宿主先没了 = 空）

// 20261111 ZJH S1：规则表此刻对着的计算节点「插入字段…」的候选——按计算规则的需求收（数 / 文字 / 真假或它们的列表，与引用体检同一判据），
// 与规则表的「插入字段…」同一口径（S5：原写「节点设置窗口的」，窗口已撤）
QVector<FieldCand> FlowEditController::rulesPickCandidates() const {
    if (m_strRulesNode.isEmpty()) return QVector<FieldCand>();   // 20261111 ZJH S1：没对着计算节点：没有候选
    return fieldCandidates(m_model.effectiveFlow(), m_registry, m_strRulesNode, vision::RefNeed::ScalarOrIndexed);   // 20261111 ZJH S1：上游节点产出的标量或可按下标取的列表
}

// 20261111 ZJH S1 评审 I2：换选中之前，焦点还在规则面板里就先让它失焦提交（FocusOut → 单元格编辑器 / 表达式框同步提交 → 表的写回钩子 → 写到规则表此刻对着的旧节点）。
// 必须在 refreshWorkspace 最开头、任何模型重建之前调；写回途中（m_bRulesSaving）不重入
void FlowEditController::commitRulesEditor() {
    if (!m_pRulesHost || !m_pRulesPage || m_bRulesSaving || m_strRulesNode.isEmpty()) return;   // 20261111 ZJH S1：没建 / 在写回途中 / 表没对着节点：不用提交
    if (currentNode() == m_strRulesNode) return;   // 20261111 ZJH S1：选中没变（同节点刷新）：编辑器留着，不打断输入
    QWidget* pFocus = QApplication::focusWidget();   // 20261111 ZJH S1：此刻有焦点的控件
    if (!pFocus || !m_pRulesHost->isAncestorOf(pFocus)) return;   // 20261111 ZJH S1：焦点不在规则面板里：没有开着的编辑器
    pFocus->clearFocus();   // 20261111 ZJH S1：失焦触发提交（写对写回旧节点；写错按「没写对的行」处理）
}

// 20261111 ZJH S1 评审 建议 2：规则表的只读态与原因——生产态、没「改参数」权限、规则参数被锁定都只读
void FlowEditController::syncRulesReadOnly(const vision::FlowNode* pNode) {
    if (!m_pRulesPage) return;   // 20261111 ZJH S1：没建
    QString strWhy;              // 20261111 ZJH S1：只读的原因（空 = 可改）
    if (AppMode::instance().mode() != AppMode::Mode::Setup) strWhy = tr("改参数只在调机态");   // 20261111 ZJH S1：生产态
    else if (!PermGuard::instance().can(Capability::EditParams)) strWhy = tr("当前身份不能改参数");   // 20261111 ZJH S1：没权限
    else if (pNode && pNode->paramLocked(QStringLiteral("rules"))) strWhy = tr("规则参数已锁定，不能改");   // 20261111 ZJH S1：参数锁定
    m_pRulesPage->setReadOnly(!strWhy.isEmpty(), strWhy);   // 20261111 ZJH S1：交给规则表
}

// 20261111 ZJH S1：预览条或规则面板任一露着 = 调机画面露着（见头文件）
QWidget* FlowEditController::setupScreenWidget() const {
    if (m_pPreview && m_pPreview->isVisible()) return m_pPreview;   // 20261111 ZJH S1：预览条露着
    if (m_pRulesHost && m_pRulesHost->isVisible()) return m_pRulesHost.data();   // 20261111 ZJH S1：选中计算工具时预览条让位，规则面板露着
    return nullptr;   // 20261111 ZJH S1：都没露（生产态 / 无头）
}

// 20261111 ZJH S1：规则表按此刻选中的节点重喂。strNode 空 / 不是计算节点 = 表不对着任何节点（工作区自己把它藏起来）
void FlowEditController::refreshRulesPanel(const vision::Flow& flowEff, const QString& strNode) {
    if (!m_pRulesPage) return;   // 20261111 ZJH S1：构造早期还没建
    const vision::FlowNode* pNode = strNode.isEmpty() ? nullptr : flowEff.node(strNode);   // 20261111 ZJH S1：选中的节点（有效流程里）
    // 20261111 ZJH S1 评审 建议 4：表里还有没写对的行（上一轮提交不了的）就要被丢掉——顶栏说一句，不静默丢
    // pNewRules：即将喂给表的方案规则（空指针 = 离开计算节点）；表里没写对的行写进方案后（「仍然写入」）与它一致时不算丢
    const auto fnWarnDiscard = [this](const QString* pNewRules) {
        if (m_strRulesNode.isEmpty() || !m_pRulesPage->hasPending() || m_bRulesSaving) return;   // 20261111 ZJH S1：没有要丢的
        if (pNewRules) {   // 20261111 ZJH S1：方案那份与表里的内容一样（比如「仍然写入」刚把它写进去）：不算丢
            QVector<RuleRow> vecA, vecB;   // 20261111 ZJH S1：两份拆出的行
            QString strErr;                // 20261111 ZJH S1：拆不开的原因（不用）
            if (rowsFromJson(*pNewRules, &vecA, &strErr) && rowsFromJson(m_pRulesPage->currentJson(), &vecB, &strErr) && rowsToJson(vecA) == rowsToJson(vecB)) return;
        }
        {
            m_pToolBar->setHint(tr("计算「%1」的规则有没写对的行，已作废（方案里仍是上一份写对的）").arg(m_strRulesNode), true);   // 20261111 ZJH S1：点名说
        }
    };
    if (!pNode || pNode->strType != QLatin1String("Calc")) {   // 20261111 ZJH S1：没选 / 不是计算工具
        fnWarnDiscard(nullptr);   // 20261111 ZJH S1：有没写对的行就说一句
        m_strRulesNode.clear();   // 20261111 ZJH S1：不对着任何节点（写回钩子此后不会被误触发）
        m_strRulesPlan.clear();   // 20261111 ZJH S1：旧的方案文本作废
        return;                   // 20261111 ZJH S1：表由工作区按类型藏起
    }
    if (m_bRulesSaving) return;   // 20261111 ZJH S1：正在经表自己的写回写方案：别在它的信号里重喂（表自己知道现在的状态）
    syncRulesReadOnly(pNode);     // 20261111 ZJH S1 评审 建议 2：只读态跟上
    const QString strRules = pNode->params.value(QStringLiteral("rules")).toString();   // 20261111 ZJH S1：方案里这个节点的规则原文（没写 = 空 = 没有规则）
    // 20261111 ZJH S1：同一个节点、方案里的规则没变、表里还有没写对的行 / 人正在原文模式里改：别重喂（重喂会按方案冲掉没写回的行与原文、把人踢回表格模式；
    // 主界面的刷新比窗口频繁得多——改任何参数都会来一次）；方案被别处改了才以方案为准（同窗口）
    const bool bSameNode = strNode == m_strRulesNode;   // 20261111 ZJH S1：是不是还是刚才那个节点
    if (bSameNode && strRules == m_strRulesPlan && (m_pRulesPage->hasPending() || m_pRulesPage->isRawMode())) {
        m_pRulesPage->setTrial(freshTrialScalars(strNode));   // 20261111 ZJH S1：只让试算栏跟上（脏表里它写「—」）
        return;                                     // 20261111 ZJH S1：不动表
    }
    if (!bSameNode || strRules != m_strRulesPlan) fnWarnDiscard(&strRules);   // 20261111 ZJH S1 评审 建议 4：换节点 / 方案被别处改了：表里没写对的行被方案盖掉，说一句
    m_strRulesNode = strNode;     // 20261111 ZJH S1：表对着这个节点
    m_strRulesPlan = strRules;    // 20261111 ZJH S1：记下这一份方案里的规则
    m_pRulesPage->setRules(strNode, strRules);      // 20261111 ZJH S1：按方案里的规则喂表（同一节点且没变时表自己不重摆）
    m_pRulesPage->setTrial(freshTrialScalars(strNode));   // 20261111 ZJH S1：试算栏读最近一次试跑的标量表（旧来历的写「—」）
}

// 20261111 ZJH S1 评审 I1：喂给试算栏的标量表——本节点在大图上的结果不是此刻这份来历（改了规则 / 撤销了 / 上游变了、还没重跑）就给空表（试算栏写「—」），
// 不把旧判定当成现在的显示。没有调机图（老的本地结果态，没有来历可比）时照旧给最近一次试跑的
QHash<QString, QVariantList> FlowEditController::freshTrialScalars(const QString& strNode) {
    const QHash<QString, QString> mapNow = currentRunSigs();   // 20261111 ZJH S1：此刻各节点的来历（没有调机图 = 空）
    if (mapNow.isEmpty()) return m_mapLastScalars;             // 20261111 ZJH S1：没有来历可比：照旧
    return nodeResultFresh(strNode, mapNow) ? m_mapLastScalars : QHash<QString, QVariantList>();   // 20261111 ZJH S1：新的给，旧的给空表
}
ToolWorkspace* FlowEditController::workspaceForTest() const { return m_pWorkspace.data(); }         // 20261104 ZJH P3 评审第 5 条：同上（用例取工作区）
SideParamPanel* FlowEditController::sideParamPanel() const { return m_pSideParams.data(); }         // 20261104 ZJH P3 评审第 5 条：右栏参数面板（宿主先没了 = 空）
ExposePage* FlowEditController::exposePage() const { return m_pExposePage.data(); }                // 20261104 ZJH P3 评审第 5 条：「配方参数和结果」页（宿主先没了 = 空）
SamplePanel* FlowEditController::samplePanelForTest() const { return m_pSamplePanel.data(); }      // 20261104 ZJH P3 评审第 5 条：样本页（随工作区没了 = 空）


// ============================================================================
// 20261012 ZJH Q5 easyTouch 取样与一键调优（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §3）。
// 取样跟着选中走（裁定 Q5-R10：不锁选中——Ctrl 追加要选中新工具、撤销要能用）；选中换成不支持的工具、换工位、进框选 / 掩模就收掉。
// 写参一律多键 LiveParamsCommand（命令名「取样「卡尺1」」/「一键调优「卡尺1」」，一步撤销；Q5 评审 B-4：整批写进方案、工位只热更新一次）；
// Ctrl 追加 = 插入同类工具（一步）+ 写建议（一步）：写参要工具已经进了方案，合进一个宏重做时写参那一步找不到工具（裁定 Q5-R9 修订）。
// Q5 评审 A-4 / A-5：取样与调优用「工具真读的那张图」——试跑过就用结果表里它的输入图，没试跑只认直接读图像源（相机来源）的、从这一帧现做；
// 跟着上游基准走（首前驱链上有形状匹配 / 位置修正这类发基准的节点）的工具要这一帧的基准（试跑时记下的）：取样写进去前把框换回参考系，
// 调优前把框换到这一帧。取样期间画面就是找边的那张（与底图同一几何时照旧显示底图）
// ============================================================================

QString FlowEditController::touchRefusal(const QString& strNode) const {
    const vision::FlowNode* pNode = strNode.isEmpty() ? nullptr : m_model.flow().node(strNode);   // 草稿里的这个工具
    // 20261021 ZJH Q16b：这个工具的取样类别（没选 / 多选 / 不支持 = None）
    const vision::touch::TouchTool eTool = pNode ? vision::touch::touchToolOf(pNode->strType) : vision::touch::TouchTool::None;
    // 不支持取样的工具（含没选、多选）；20261021 ZJH Q16b 评审 B-12：一句里只留一个冒号
    if (eTool == vision::touch::TouchTool::None)
        return tr("能取样的：卡尺、找圆、拟合直线、斑点、一维码、二维码、OCR、颜色识别（匹配在它的模板里取样）——先选中一个");   // 20261103 ZJH U4：模板就地做
    // 20261021 ZJH Q16b 取舍 B-b：匹配的模型框走模板制作页（候选 → 回测 → 写入），编辑器里不另开一条取样即训练的路
    if (vision::touch::touchTraits(eTool).bModelBox) return tr("匹配的模型框在它的模板里取样：选中它，工作区换成模板，框模型时点「取样」");   // 20261103 ZJH U4：模板就地做
    if (!PermGuard::instance().can(Capability::EditParams)) return tr("当前身份不能改参数");   // 降权：建议写不进去
    // 掩模 / 负区域会话占着大图与参考图（取样画在实况帧上，两者会互相顶掉）
    if (m_pSetup && m_pSetup->regionSessionActive()) return tr("正在编辑掩模 / 负区域，先点编辑条上的「完成」或「取消」");
    return QString();   // 能
}

// 20261031 ZJH 取样期间挂在顶栏的操作说明：按取样类别说停在哪、单击与 Ctrl 单击各做什么
QString FlowEditController::touchHint() const {
    const vision::FlowNode* pNode = m_model.flow().node(m_touch.strNode);   // 20261021 ZJH 取样写的那个工具
    // 20261031 ZJH 按工具类型认出取样类别，找不到工具时为不支持
    const vision::touch::TouchTool eTool = pNode ? vision::touch::touchToolOf(pNode->strType) : vision::touch::TouchTool::None;
    // 20261021 ZJH Q16b：斑点的 Ctrl 是放宽本工具（Q16-R2），别的是追加同类工具；Q16b 评审 B-3：停在哪按类别说（件 / 码 / 一行字 / 边）
    if (eTool == vision::touch::TouchTool::ColorClass) {   // 20261021 ZJH Q16c 教颜色：说清教成哪个名字
        // 20261031 ZJH 说明里带上要教成的颜色名
        return tr("把鼠标停在一块颜色上看取样（浅蓝），单击教成「%1」（同名替换）；按住 Ctrl 单击把这块也并进「%1」；Esc 或再点「取样」退出")
            .arg(effectiveParamMap(m_touch.strNode).value(QStringLiteral("teachName")).toString());
    }
    // 20261031 ZJH Ctrl 是放宽本工具的类别（斑点）
    if (vision::touch::touchTraits(eTool).bCtrlWidens) {
        // 20261031 ZJH 斑点：单击写进，Ctrl 单击把这块也包进范围
        return tr("把鼠标停在件上看建议（浅蓝），单击写进「%1」；按住 Ctrl 单击把它也包进来（放宽范围）；Esc 或再点「取样」退出").arg(m_touch.strNode);
    }
    // 20261031 ZJH 读码类：一维码与二维码
    if (eTool == vision::touch::TouchTool::BarCode || eTool == vision::touch::TouchTool::DataCode) {
        // 20261031 ZJH 码：单击写进读码框，Ctrl 单击再加一个同类工具
        return tr("把鼠标停在码上看建议（浅蓝），单击写进「%1」；按住 Ctrl 单击再加一个同类工具；Esc 或再点「取样」退出").arg(m_touch.strNode);
    }
    // 20261031 ZJH 字符识别
    if (eTool == vision::touch::TouchTool::Ocr) {
        // 20261031 ZJH 一行字：单击写进识别框，Ctrl 单击再加一个
        return tr("把鼠标停在一行字上看建议（浅蓝），单击写进「%1」；按住 Ctrl 单击再加一个同类工具；Esc 或再点「取样」退出").arg(m_touch.strNode);
    }
    // 20261031 ZJH 其余类别（卡尺、找圆、拟合直线，连同各种匹配）：都说停在边上
    return tr("把鼠标停在边上看建议（浅蓝），单击写进「%1」；按住 Ctrl 单击再加一个同类工具；Esc 或再点「取样」退出").arg(m_touch.strNode);
}

// 20261031 ZJH 预览条「取样」按钮的悬停提示：按选中工具的取样类别说，没有专门说法的类别返回空，用预览条的缺省句
QString FlowEditController::touchButtonTip(const QString& strNode) const {
    const vision::FlowNode* pNode = strNode.isEmpty() ? nullptr : m_model.flow().node(strNode);   // 20261021 ZJH 选中的工具
    // 20261031 ZJH 按选中工具类型认出取样类别
    const vision::touch::TouchTool eTool = pNode ? vision::touch::touchToolOf(pNode->strType) : vision::touch::TouchTool::None;
    // 20261021 ZJH Q16b：取样按钮提示按类别说清停在哪、Ctrl 做什么；卡尺 / 找圆 / 拟合直线用预览条的缺省句（返回空）
    if (eTool == vision::touch::TouchTool::ColorClass) {   // 20261021 ZJH Q16c
        // 20261031 ZJH 教颜色的按钮提示
        return tr("取样：鼠标停在一块颜色上，单击按「取样教的颜色名」教成一类（同名替换）；按住 Ctrl 单击并进同名类；Esc 或再点一下退出");
    }
    // 20261031 ZJH Ctrl 是放宽本工具的类别（斑点）
    if (vision::touch::touchTraits(eTool).bCtrlWidens) {
        // 20261031 ZJH 斑点：单击定灰度与面积范围
        return tr("取样：鼠标停在件上看建议（浅蓝），单击按它定灰度与面积范围；按住 Ctrl 单击把它也包进来（放宽范围）；Esc 或再点一下退出");
    }
    // 20261031 ZJH 读码类：一维码与二维码
    if (eTool == vision::touch::TouchTool::BarCode || eTool == vision::touch::TouchTool::DataCode) {
        // 20261031 ZJH 码的按钮提示
        return tr("取样：鼠标停在码上看建议（浅蓝），单击写进读码框与码的参数；按住 Ctrl 单击再加一个同类工具；Esc 或再点一下退出");
    }
    // 20261031 ZJH 字符识别
    if (eTool == vision::touch::TouchTool::Ocr) {
        // 20261031 ZJH 一行字的按钮提示
        return tr("取样：鼠标停在一行字上看建议（浅蓝），单击写进识别框与分割参数；按住 Ctrl 单击再加一个同类工具；Esc 或再点一下退出");
    }
    return QString();   // 20261021 ZJH 预览条缺省句
}

// 20261031 ZJH 判首前驱链上游有没有启用的、会发基准的节点
bool FlowEditController::baseProducerUpstream(const vision::Flow& flow, const QString& strNode) const {
    // 20261012 ZJH 沿首前驱链往上找（同引擎的基准接力）：有启用的节点声明了 base 输出（形状匹配、位置修正……），这一帧的基准就可能不是单位阵。
    // 判定与装配向导一键调优共用（vision::baseProducerOf：停用的定位只接力、不发）
    return !vision::baseProducerOf(flow, m_registry, strNode).isEmpty();
}

// 20261031 ZJH 取试跑记下的这个节点的输入基准，没记就沿首前驱往上借
QVariantList FlowEditController::recordedBase(const vision::Flow& flow, const QString& strNode) const {
    // 20261012 ZJH 试跑记下的这个节点的输入基准；没记（Ctrl 刚追加的新工具不在那一轮里）就沿首前驱往上借——前驱自己不发基准时，
    // 它看到的输入基准原样接力给了下游，就是这个节点会看到的那个
    QSet<QString> setSeen;
    QString strCur = strNode;  // 20261031 ZJH 从本节点自己开始往上找
    // 20261031 ZJH 沿首前驱链逐跳上溯，直到找到记录的基准、断链或成环
    for (;;) {
        // 20261031 ZJH 试跑记下了这一跳的输入基准：直接用
        // 20261101 ZJH P1-3 后续：这一跳的上游从那一轮之后变过（插入 / 换位 / 改连线 / 改了上游参数）就不算记下了——调用方会自动试跑或要求先试跑
        if (m_lastInputBases.contains(strCur)) {
            if (!baseChainSame(flow, strCur)) return QVariantList();   // 20261101 ZJH 上游变过：不算记下
            // 20261103 ZJH 借来的（本节点自己没记、记的是接力的前驱）：链上那个提供者上一轮没出基准时（没训练 / 没找到），引擎照样跑了不跟基准的
            // 接力节点（几何运算、预处理……）并记下它看到的缺省单位阵——那不是这一帧的定位，借了就把框按单位阵写进参考系、跟定位对不上。
            // 原来位置修正夹在匹配与卡尺之间，它自己声明发基准、往上走到它就停，碰不到这种接力；用户 11-03 删掉位置修正后匹配直接接下游，这条就露出来了
            if (strCur != strNode && !baseProviderEmittedLastRun(flow, strNode)) return QVariantList();
            return m_lastInputBases.value(strCur);   // 20261031 ZJH 记下的（或借得到的）这一帧的输入基准
        }
        const QStringList lstPred = flow.predecessors(strCur);  // 20261031 ZJH 这一跳的前驱列表，第一个是首前驱
        if (lstPred.isEmpty()) return QVariantList();           // 20261031 ZJH 已到链头还没找到记录：借不到，返回空
        const vision::FlowNode* pPred = flow.node(lstPred.first());                    // 20261031 ZJH 取首前驱节点
        if (!pPred || setSeen.contains(pPred->strName)) return QVariantList();         // 20261031 ZJH 前驱不在或绕回见过的节点（草稿成环）：返回空
        setSeen.insert(pPred->strName);  // 20261031 ZJH 记下已访问，防止转死循环
        // 20261031 ZJH 逐个看首前驱声明的输出字段，判它自己发不发基准
        for (const abi::FieldDesc& fd : m_registry.outputFields(pPred->strType)) {
            // 20261012 ZJH 前驱自己发基准（启用的才发；停用的只接力）：它的输出基准没记，借不到
            if (pPred->bEnabled && fd.strName == QLatin1String(abi::kFieldBase)) return QVariantList();
        }
        strCur = pPred->strName;  // 20261031 ZJH 前驱只接力基准：再往上一跳
    }
}

// 20261103 ZJH strNode 的基准提供者上一轮试跑出没出基准（见头文件）
bool FlowEditController::baseProviderEmittedLastRun(const vision::Flow& flow, const QString& strNode) const {
    const QString strProv = vision::baseProducerOf(flow, m_registry, strNode);   // 20261103 ZJH 沿首前驱往上第一个发基准的（草稿名）
    if (strProv.isEmpty()) return true;                                           // 20261103 ZJH 链上没有提供者：基准恒为单位阵，借来的就是对的
    // 20261103 ZJH 按最近一次试跑的结论找它（m_vecLastBriefs 按草稿名）
    for (const vision::NodeBrief& b : m_vecLastBriefs) {
        if (b.strNode == strProv) return b.status == abi::ToolStatus::Ok;   // 20261103 ZJH 跑成了才发了基准
    }
    // 20261103 ZJH 结论里没有它：刚插进来的提供者让那一跳的上游变了，recordedBase 的 baseChainSame 已经不认那份记录；
    // 别的（只回了基准、没回逐节点结论的那一轮）不在这里另下结论——只拦「明确知道它那一轮没跑成」的
    return true;
}

// 20261031 ZJH 取样 / 调优要用的图与基准：按工具读的图键、跟的上游基准现取，拿不到写原因返回假
bool FlowEditController::touchFrameFor(const QString& strNode, TouchFrame* pOut, QString* pWhy) const {
    *pOut = TouchFrame();  // 20261031 ZJH 先清空输出，失败时调用方拿到的是空帧
    const vision::Flow flowEff = m_model.effectiveFlow();   // 草稿拓扑 + 方案参数（图键与基准都按它认）
    const vision::FlowNode* pNode = flowEff.node(strNode);  // 20261031 ZJH 在合并视图里按名字找这个工具
    // 20261031 ZJH 工具不在流程里：写原因返回失败
    if (!pNode) {
        if (pWhy) *pWhy = tr("「%1」不在流程里").arg(strNode);     // 20261031 ZJH 把原因交给调用方
        return false;  // 20261031 ZJH 取不到图
    }
    // ① 图：工具读的那个键（一串键时取第一个）
    const QString strFrom = effectiveImageFrom(m_registry, *pNode).section(QLatin1Char(','), 0, 0).trimmed();
    // 20261031 ZJH 本地结果态、读的键非空、且试跑结果表里有这张图
    if (m_bLocalResult && !strFrom.isEmpty() && m_mapLastImages.contains(strFrom)) {
        // 试跑过：结果表里就有它真读的那张（预处理、几何校正之后的图都对）
        pOut->hoImage = m_mapLastImages.value(strFrom);
        pOut->bShowOverride = strFrom != baseImageKey(flowEff);   // 读的不是底图：画面换成它，坐标才对得上
    } else {  // 20261031 ZJH 没试跑或表里没有：只能从画面上的帧现做
        // 没试跑：只有直接读图像源（相机来源）的，能从画面上这一帧现做（同图像源插件：帧组取第 k 帧、转灰度）
        const QString strSrc = strFrom.section(QLatin1Char('.'), 0, -2);
        const vision::FlowNode* pSrc = strSrc.isEmpty() ? nullptr : flowEff.node(strSrc);  // 20261031 ZJH 图像源节点（图键没有前缀时为空）
        // 20261031 ZJH 不是直接读图像源的「image」输出：画面上的帧不是它看的那张，要求先试跑
        if (!pSrc || pSrc->strType != QLatin1String("ImageSource") || strFrom.section(QLatin1Char('.'), -1) != QLatin1String("image")) {
            // 20261031 ZJH 原因写明它读的是哪个键、该怎么做
            if (pWhy) *pWhy = tr("「%1」读的是「%2」：先试跑一次（顶栏「试跑一帧」）再取样 / 调优").arg(strNode, strFrom);
            return false;  // 20261031 ZJH 取不到图
        }
        // 20261110 ZJH B2：节点在第 2～4 路（文件 / 文件夹来源、不是第一个图像源）上：画面上那一帧是第一路的，取样要在这一路钉住的图上做；
        // 钉住的图取不到（相机来源、没有可钉的）就照下面老路走
        const abi::FramePtr pPin = routePinFrame(flowEff, strNode);   // 20261110 ZJH 这一路钉住的帧（第一路 / 相机来源为空）
        if (pPin && pPin->hoImage.IsInitialized()) {
            QVariantMap mapSrc = effectiveParamMap(strSrc);                // 20261110 ZJH 图像源的参数（要用它的帧序号 / 转灰度）
            mapSrc.insert(QStringLiteral("source"), QStringLiteral("camera"));   // 20261110 ZJH 钉住的帧本身就带着像素：当相机帧挑图（来源是文件时挑图函数会拒绝）
            mapSrc.insert(QStringLiteral("camera"), QString());            // 20261110 ZJH 单帧：不按相机名挑
            QString strWhyPin;                                             // 20261110 ZJH 挑图失败时的原因
            pOut->hoImage = vision::touch::touchSourceImageOf(pPin.get(), pPin->hoImage, mapSrc, &strWhyPin);
            // 20261110 ZJH 挑不出来：原因交给调用方
            if (!pOut->hoImage.IsInitialized()) {
                if (pWhy) *pWhy = strWhyPin;  // 20261110 ZJH 挑图那边给的原因
                return false;                 // 20261110 ZJH 取不到图
            }
            pOut->bShowOverride = true;       // 20261110 ZJH 取样图不是画面上的底图（第一路）：画面换成它，坐标才对得上
        } else {
            HalconView* pView = m_pPreview->view();                   // 20261031 ZJH 预览条里的大图视图
            const HalconCpp::HImage hoBaseImg = pView->baseImage();   // 画面上的底图（静态图或当前帧）
            // 20261031 ZJH 画面上还没有图：写原因返回失败
            if (!hoBaseImg.IsInitialized()) {
                if (pWhy) *pWhy = tr("画面上没有图：等相机来一帧或试跑一次再取样");        // 20261031 ZJH 告诉调用方等一帧或先试跑
                return false;  // 20261031 ZJH 取不到图
            }
            const abi::FramePtr pFrame = pView->currentFrame();       // 20261031 ZJH 视图当前这一帧（多相机工位带各台相机的图）
            QString strWhySrc;  // 20261031 ZJH 挑图失败时的原因
            // 20261026 ZJH P2-c1 评审 I2：按图像源的「相机」挑这一帧里那台的（多相机工位画面上是主帧，读第二台的图像源原来取到主相机的像素）
            pOut->hoImage = vision::touch::touchSourceImageOf(pFrame.get(), hoBaseImg, effectiveParamMap(strSrc), &strWhySrc);
            // 20261031 ZJH 帧里挑不出这台相机的图：原因交给调用方
            if (!pOut->hoImage.IsInitialized()) {
                if (pWhy) *pWhy = strWhySrc;  // 20261031 ZJH 挑图那边给的原因
                return false;                 // 20261031 ZJH 取不到图
            }
        }
    }
    // ② 基准：跟着上游基准走、且上游真有发基准的节点时，要这一帧的基准
    // 20261021 ZJH Q16b 评审 A-8：建议不含 ROI 的类别（斑点）用不上基准，不为它要求先试跑
    if (vision::touch::touchTraits(vision::touch::touchToolOf(pNode->strType)).bWritesRoi && vision::followsBase(pNode->strType, pNode->params, &m_registry)
        && baseProducerUpstream(flowEff, strNode)) {
        // 20261031 ZJH 本地结果态下取试跑记下的输入基准（没记就沿首前驱借），否则为空
        const QVariantList lstBase = m_bLocalResult ? recordedBase(flowEff, strNode) : QVariantList();
        bool bValid = lstBase.size() == 6;   // 位姿六元组
        for (const QVariant& v : lstBase) bValid = bValid && std::isfinite(v.toDouble());   // 坏位姿是六个 NaN
        // 20261031 ZJH 没有有效基准：要求先试跑
        if (!bValid) {
            // 20261031 ZJH 原因写明要用这一帧的基准换算框
            if (pWhy) *pWhy = tr("「%1」跟着上游的基准走：先试跑一次（顶栏「试跑一帧」）再取样 / 调优——要用这一帧的基准换算框").arg(strNode);
            return false;  // 20261031 ZJH 取不到基准
        }
        pOut->hoBase = abi::homFromTuple(lstBase);  // 20261031 ZJH 六元组还原成齐次变换矩阵
        pOut->bHasBase = true;                      // 20261031 ZJH 标记带基准：写回时框要换回参考系
    }
    return true;  // 20261031 ZJH 图与需要的基准都拿到了
}

namespace {
// 20261103 ZJH 自动找边的卡尺不给一键调优：它按信噪比找边，调优写的阈值 / σ 在自动档不起作用（写了也白写、顶栏还说「已调优」）。
// 没有 method 键的老卡尺按规格缺省算阈值档。返回空 = 能调优；非空 = 不能调的原因
QString autoCaliperTuneWhy(const vision::FlowNode* pNode, const QVariantMap& mapParams) {
    if (!pNode || pNode->strType != QStringLiteral("Caliper")) return QString();   // 20261103 ZJH 不是卡尺：不归这里管
    if (mapParams.value(QStringLiteral("method"), QStringLiteral("threshold")).toString() != QStringLiteral("auto")) return QString();   // 20261103 ZJH 阈值档照旧能调
    return QCoreApplication::translate("quartz::ui::FlowEditController", "自动找边不用调阈值（按信噪比自动找边）：要量哪条边，在波形上单击那个峰锁定；嫌找到的太多 / 太少，改「信噪比门槛」");   // 20261103 ZJH 说清改什么
}
}   // namespace

// 20261031 ZJH 取样状态对齐：跟着视图、选中工具、工位的变化收掉或跟过去，再重摆预览条上的取样按钮
void FlowEditController::refreshTouchState() {
    // 视图那边已经不在取样（别的路径开了 ROI 编辑 / 拖框，视图先收掉了取样）：本类跟着收，两边状态不分叉
    if (m_touch.bActive && !m_pPreview->view()->touchActive()) endTouch(QString());
    const QString strNode = currentNode();            // 画布单选（草稿名；多选 / 没选 = 空）
    const QString strWhy = touchRefusal(strNode);     // 空 = 这个工具能取样
    // 20261031 ZJH 正在取样：核它还能不能继续
    if (m_touch.bActive) {
        // 20261031 ZJH 选中的工具不能取样了，或已换到别的工位
        if (!strWhy.isEmpty() || m_strStation != m_touch.strStation) {
            // 选中换成了不支持的工具（或没选）、降了权、换了工位：取样收掉，顶栏说一句为什么
            endTouch(strWhy.isEmpty() ? QString() : tr("取样已退出：%1").arg(strWhy));
            return;   // endTouch 末尾已经重摆过按钮
        }
        // 20261031 ZJH 选中的是另一个能取样的工具
        if (strNode != m_touch.strNode) {
            // 换到另一个能取样的工具（或改了名）：取样跟过去——图与基准按它重取（它读的图、跟的基准可能不同），建议作废、预览清掉
            TouchFrame frame;
            QString strWhyFrame;  // 20261031 ZJH 新工具取不到图时的原因
            // 20261031 ZJH 新工具的图或基准拿不到：取样收掉
            if (!touchFrameFor(strNode, &frame, &strWhyFrame)) {
                endTouch(tr("取样已退出：%1").arg(strWhyFrame));  // 20261031 ZJH 顶栏说退出的原因
                return;           // 20261031 ZJH 已收掉，按钮在收尾里摆过
            }
            m_touch.strNode = strNode;                      // 20261031 ZJH 取样目标换成新工具
            m_touch.frame = frame;  // 20261031 ZJH 图与基准换成它的那一份
            m_touch.last = vision::touch::TouchProposal();  // 20261031 ZJH 上一个工具的建议作废
            m_pPreview->view()->setTouchPreview({}, HalconView::TouchShade::None);  // 20261031 ZJH 清掉大图上的建议预览
            applyImageView();   // 画面换成它读的那张
            m_pToolBar->setHint(touchHint(), false, true);  // 20261031 ZJH 顶栏挂上新工具的操作说明，收尾前不自清
        }
    }
    // 按钮：能用 / 按下 / 灰着时的原因；20261021 ZJH Q16b：调优只给有一键调优的类别，取样提示按工具写
    const vision::FlowNode* pSel = strNode.isEmpty() ? nullptr : m_model.flow().node(strNode);   // 20261021 ZJH 选中的工具
    const QString strTuneWhy = pSel ? autoCaliperTuneWhy(pSel, effectiveParamMap(strNode)) : QString();   // 20261103 ZJH 自动找边的卡尺：调优灰着说原因
    const bool bTunable = pSel && strTuneWhy.isEmpty() && vision::touch::touchTraits(vision::touch::touchToolOf(pSel->strType)).bTunable;   // 20261021 ZJH 有没有一键调优
    // 20261031 ZJH 交给预览条：能否取样、是否按下、灰着的原因、能否调优、按钮提示
    m_pPreview->setTouchState(strWhy.isEmpty(), m_touch.bActive, strWhy, bTunable, touchButtonTip(strNode), strTuneWhy);
}

// 20261031 ZJH 开 / 关取样（预览条「取样」按钮与快捷入口）。开不了时写原因返回假
bool FlowEditController::setTouch(bool bOn, QString* pWhy) {
    if (!bOn) {   // 关：收掉（没开着时只把按钮摆正）
        if (m_touch.bActive) endTouch(tr("已退出取样"));  // 20261031 ZJH 开着：收掉并说一句
        else refreshTouchState();                    // 20261031 ZJH 没开着：只把按钮摆正
        return true;                    // 20261031 ZJH 关闭总算成功
    }
    if (m_touch.bActive) return true;   // 已经开着
    const QString strNode = currentNode();       // 写哪个工具（画布单选，草稿名）
    QString strWhy = touchRefusal(strNode);      // 工具 / 身份 / 会话
    TouchFrame frame;                            // 找边的图与基准（Q5 评审 A-4 / A-5：拿不到就开不了）
    if (strWhy.isEmpty()) touchFrameFor(strNode, &frame, &strWhy);  // 20261031 ZJH 工具能取样时再取图与基准，失败原因写进同一变量
    // 20261031 ZJH 开不了：工具、身份、会话或图有问题
    if (!strWhy.isEmpty()) {
        refreshTouchState();   // 按钮摆回弹起（点下去的那一下撤掉）
        return failEdit(strWhy, pWhy);  // 20261031 ZJH 顶栏红字说原因，返回失败
    }
    wrapUpActiveRoi();   // 手上的框选按「完成」收掉（松手就生效，已经写进去了）：与取样互斥
    HalconView* pView = m_pPreview->view();  // 20261031 ZJH 大图视图
    if (!pView->beginTouch()) {   // 视图还被别的图上编辑占着（兜底）
        refreshTouchState();      // 20261031 ZJH 按钮摆回弹起
        return failEdit(tr("图上正在编辑：先完成或取消再取样"), pWhy);  // 20261031 ZJH 说明图上被占用，返回失败
    }
    m_touch = TouchSession();   // 新的一次取样（明暗口径从头记）
    m_touch.bActive = true;     // 20261031 ZJH 标记取样中
    m_touch.strStation = m_strStation;  // 20261031 ZJH 记下在哪个工位开的，换工位就收
    m_touch.strNode = strNode;          // 20261031 ZJH 记下要写的工具
    m_touch.frame = frame;              // 20261031 ZJH 记下这次用的图与基准
    // 在动的图上取样对不齐：没冻就冻住（本地结果态本来就冻着，那一份不归本流程解）
    if (!m_pPreview->frozen()) {
        m_pPreview->setFrozen(true);                  // 20261031 ZJH 冻住预览，取样期间画面不动
        m_touch.bFroze = true;                        // 20261031 ZJH 记下冻结是本流程加的，收尾时解
    }
    if (m_pTouchEsc) m_pTouchEsc->setEnabled(true);   // Esc 退出
    applyImageView();       // 画面换成找边的那张、切换器置灰
    refreshTouchState();    // 按钮按下
    m_pToolBar->setHint(touchHint(), false, true);   // 挂着，直到收尾
    return true;            // 20261031 ZJH 开成了
}

// 20261031 ZJH 收掉取样：清状态、视图退取样、解本流程加的冻结、重摆画面与按钮，顶栏换成收尾那句
void FlowEditController::endTouch(const QString& strHint) {
    if (!m_touch.bActive) return;   // 没开着
    const bool bFroze = m_touch.bFroze;   // 冻结是不是本流程加的
    m_touch = TouchSession();   // 先清状态：下面这些调用可能绕回本类（重摆画面、按钮），得看到「已经没在取样」
    if (m_pTouchEsc) m_pTouchEsc->setEnabled(false);   // Esc 还给别处
    m_pPreview->view()->endTouch();   // 视图退取样：预览清掉、停计时、光标复原
    // 只解本流程加的那次冻结；取样期间试跑过（本地结果态接管了冻结）就不解——解了试跑结果就被实况冲掉
    if (bFroze && !m_bLocalResult && m_pPreview->frozen()) m_pPreview->setFrozen(false);
    applyImageView();       // 切换器放开、「想看哪张」摆回去（取样那张替身撤掉）
    refreshTouchState();    // 按钮弹起（不在取样了：只摆按钮，不会再绕回这里）
    m_pToolBar->setHint(strHint, false);   // 挂着的操作说明撤掉（或换成收尾那一句）
}

// 20261031 ZJH 取样选项：按大图当前缩放把捕捉半径与局部窗口换成图像像素
vision::touch::TouchOptions FlowEditController::touchOptionsFor(const QString& strNode) const {
    HalconView* pView = m_pPreview->view();  // 20261031 ZJH 大图视图，要它的缩放与设备像素比
    // 屏幕上约 8 个逻辑像素以内的边算「在光标上」、局部窗口约 160 个逻辑像素：按缩放换成图像像素
    // （currentZoom 是物理像素 / 图像像素，除以设备像素比得逻辑像素 / 图像像素）
    // 20261021 ZJH Q16b 评审 B-11：换算挪进取样模块（模板页同一份）
    return vision::touch::touchOptionsAtZoom(effectiveParamMap(strNode), pView->currentZoom() / std::max(1.0, pView->devicePixelRatioF()));
}

// 20261031 ZJH 工具此刻生效的参数：规格缺省打底，方案里写了的盖上去
QVariantMap FlowEditController::effectiveParamMap(const QString& strNode) const {
    QVariantMap map;   // 键 → 值
    const vision::FlowNode* pDraft = m_model.flow().node(strNode);   // 草稿里的这个工具
    if (!pDraft) return map;   // 不在草稿里：空表
    for (const abi::ParamSpec& spec : m_registry.paramSpecs(pDraft->strType)) map.insert(spec.strKey, spec.varDefault);   // 先铺规格缺省
    const QVariantMap mapSet = m_model.effectiveParams(strNode).toMap();   // 方案里写了的（草稿名换方案名在模型里做）
    for (auto it = mapSet.cbegin(); it != mapSet.cend(); ++it) map.insert(it.key(), it.value());   // 写了的盖过缺省
    return map;  // 20261031 ZJH 返回合并后的参数表
}

// 20261031 ZJH 把取样 / 调优算出的一批参数作为一条可撤销命令写进工具，成功时带回真写了的键
bool FlowEditController::writeTouchParams(const QString& strNode, const QString& strCmdName, const abi::ParamSet& params, QStringList* pKeys, QString* pWhy) {
    const vision::FlowNode* pNode = m_model.flow().node(strNode);   // 草稿里的工具
    if (!pNode) return failEdit(tr("「%1」不在流程里").arg(strNode), pWhy);  // 20261031 ZJH 工具不在草稿里：写不了
    for (const QString& strKey : params.keys()) {   // 锁定的参数一个都不许动（同 setParamValue）
        if (pNode->paramLocked(strKey)) return failEdit(tr("「%1」的参数「%2」锁定").arg(strNode, strKey), pWhy);  // 20261031 ZJH 有一个键锁定就整批拒绝
    }
    if (!PermGuard::instance().can(Capability::EditParams)) return failEdit(tr("当前身份不能改参数"), pWhy);       // 20261031 ZJH 没有改参数权限：拒绝
    if (!flushSync()) return failEdit(tr("画布上的改动没能写进方案（看顶栏上一条提示）：先处理它再取样"), pWhy);                        // 20261031 ZJH 先把画布上待同步的改动写进方案，写不进就不改参
    LiveParamsCommand* pCmd = makeLiveParamsCommand(strNode, params);  // 20261031 ZJH 造一条整批写参的可撤销命令
    pCmd->setText(strCmdName);    // 撤销栈里认得出是取样 / 一键调优
    m_model.pushCommand(pCmd);    // push 立刻 redo：整批写方案（校验 / 钳位 / 热更新一次 / 审计），一步撤销
    // 20261031 ZJH 被拒或有写不进的行：整批算失败
    if (!pCmd->refusedReason().isEmpty() || !pCmd->failedLines().isEmpty()) {
        refreshWorkspace();   // 页签回到方案里的值
        // 20261031 ZJH 有拒绝原因说原因，否则列出写不进的那几行
        return failEdit(pCmd->refusedReason().isEmpty() ? pCmd->failedLines().join(tr("；")) : pCmd->refusedReason(), pWhy);
    }
    if (pKeys) *pKeys = pCmd->writtenKeys();   // 真写了的键（值本来就是它的不算）
    scheduleAutoRun(strNode);   // 本地结果态下改参自动重跑（同面板）
    refreshWorkspace();         // 页签显示钳位后的值
    emit paramsTuned(m_strStation, strNode, pCmd->writtenKeys());   // 调过的键高亮几秒
    return true;                // 20261031 ZJH 写成功
}

// 20261031 ZJH 取样悬停：在找边的图上按光标位置算建议，画浅蓝预览，顶栏说单击会写什么
void FlowEditController::onTouchHover(double dRow, double dCol) {
    if (!m_touch.bActive) return;   // 不是本类开的取样（兜底）
    refreshTouchState();            // 选中换了 / 改名 / 视图被别的会话占了：先对齐（可能就此收掉）
    if (!m_touch.bActive) return;   // 20261031 ZJH 对齐之后取样已被收掉：不再算
    const vision::FlowNode* pNode = m_model.flow().node(m_touch.strNode);  // 20261031 ZJH 当前取样的工具
    if (!pNode) return;   // refreshTouchState 核过，兜底
    HalconView* pView = m_pPreview->view();  // 20261031 ZJH 大图视图
    m_touch.dLastRow = dRow;   // 单击落在这里就用这次的建议
    m_touch.dLastCol = dCol;   // 20261031 ZJH 悬停处的列坐标
    // 在找边的那张图上算（画面显示的就是它，光标坐标与它同一个坐标系）
    vision::touch::TouchProposal p = vision::touch::touchPropose(m_touch.frame.hoImage, vision::touch::touchToolOf(pNode->strType), dRow, dCol,
                                                                 touchOptionsFor(m_touch.strNode));
    if (!p.bOk) {   // 光标附近没有边 / 没有对边……：预览清掉、顶栏说原因
        m_touch.last = vision::touch::TouchProposal();  // 20261031 ZJH 建议作废，单击时不会写它
        pView->setTouchPreview({}, HalconView::TouchShade::None);  // 20261031 ZJH 清掉大图上的预览
        m_pToolBar->setHint(p.strWhy, false, true);                // 20261031 ZJH 顶栏挂上没有建议的原因
        return;  // 20261031 ZJH 本次悬停到此为止
    }
    // 按着 Ctrl（要追加）且明暗与上一次写进去的相反：先画红（照样能加，MERLIC 口径），顶栏点明
    const bool bCtrl = QApplication::keyboardModifiers().testFlag(Qt::ControlModifier);
    const vision::touch::TouchTraits traits = vision::touch::touchTraits(p.eTool);   // 20261021 ZJH 这一类的特性（斑点的 Ctrl 是放宽）
    // 20261031 ZJH 这一类按 Ctrl 是放宽本工具（斑点）
    if (traits.bCtrlWidens) {
        // 20261021 ZJH Q16b 斑点：Ctrl 是放宽本工具——按着 Ctrl 时先试一下放宽，放不了（明暗相反）画红说原因
        QString strWhyWiden;   // 20261021 ZJH 放宽不了的原因（空 = 能放宽 / 没按 Ctrl）
        // 20261031 ZJH 按着 Ctrl：先试算放宽
        if (bCtrl) {
            // 20261031 ZJH 把建议与工具当前参数合并成放宽后的范围
            const vision::touch::TouchProposal w = vision::touch::touchWiden(p, effectiveParamMap(m_touch.strNode));
            if (!w.bOk) strWhyWiden = w.strWhy;  // 20261031 ZJH 放宽不了：记下原因
        }
        // 20261031 ZJH 放宽不了画红，否则画浅蓝悬停预览
        pView->setTouchPreview(p.vecPreview, !strWhyWiden.isEmpty() ? HalconView::TouchShade::Conflict : HalconView::TouchShade::Hover);
        // 20261031 ZJH 顶栏：放宽不了说原因，否则说单击与 Ctrl 单击各做什么
        m_pToolBar->setHint(!strWhyWiden.isEmpty() ? tr("%1——%2").arg(p.strSummary, strWhyWiden)
                                                   : tr("%1——单击写进「%2」，Ctrl 单击把它也包进来").arg(p.strSummary, m_touch.strNode),
                            false, true);
        m_touch.last = std::move(p);   // 记下：单击就写它
        return;                        // 20261031 ZJH 斑点这一类到此为止
    }
    // 20261031 ZJH 这次建议与上一次写进去的明暗是否相反（两边都有明暗口径才比）
    const bool bFlip = m_touch.nLastPolarity != 0 && p.nPolarity != 0 && p.nPolarity != m_touch.nLastPolarity;
    // 20261021 ZJH Q16b 评审 B-7h：bPoor 只出在匹配（模板页画红），编辑器里能取样的类别不产生它，这里不判
    pView->setTouchPreview(p.vecPreview, bCtrl && bFlip ? HalconView::TouchShade::Conflict : HalconView::TouchShade::Hover);
    // 20261031 ZJH 顶栏：Ctrl 且明暗相反时提醒，否则说单击与 Ctrl 单击各做什么
    m_pToolBar->setHint(bCtrl && bFlip ? tr("%1——明暗与上一次相反（照样能加）").arg(p.strSummary)
                                       : tr("%1——单击写进「%2」，Ctrl 单击再加一个").arg(p.strSummary, m_touch.strNode),
                        false, true);
    m_touch.last = std::move(p);   // 记下：单击就写它
}

// 20261031 ZJH 取样单击：把建议写进当前工具，按 Ctrl 时追加一个同类工具，斑点则放宽本工具
void FlowEditController::onTouchClicked(double dRow, double dCol, bool bCtrlIn) {
    if (!m_touch.bActive) return;   // 不是本类开的取样（兜底）
    refreshTouchState();            // 同悬停：先对齐
    if (!m_touch.bActive) return;   // 20261031 ZJH 对齐之后取样已收掉：不写
    const vision::FlowNode* pNode = m_model.flow().node(m_touch.strNode);  // 20261031 ZJH 当前取样的工具
    if (!pNode) return;                       // 20261031 ZJH 工具已不在（兜底）
    const QString strCur = m_touch.strNode;   // 当前工具（Ctrl 追加时接在它后面、照抄它的量测设置）
    const QString strType = pNode->strType;   // 拷一份：下面插入工具会改草稿，pNode 随之失效
    const TouchFrame frame = m_touch.frame;   // 找边的图与基准（Ctrl 追加的新工具接在当前工具后面：读同一张图、跟同一个基准）
    const vision::touch::TouchTool eTool = vision::touch::touchToolOf(strType);  // 20261031 ZJH 按工具类型认出取样类别
    // 单击落在最近一次悬停处（停手才算）：用那次的建议——预览里看到的就是写进去的；否则当场算
    vision::touch::TouchProposal p = m_touch.last;
    // 20261031 ZJH 没有可用的悬停建议，或点的不是悬停处（偏离超过 1 像素）
    if (!p.bOk || std::hypot(dRow - m_touch.dLastRow, dCol - m_touch.dLastCol) > 1.0) {
        // 20261031 ZJH 在点的位置当场重算建议
        p = vision::touch::touchPropose(frame.hoImage, eTool, dRow, dCol, touchOptionsFor(strCur));
    }
    if (!p.bOk) {   // 这里没有能写的建议：不写，顶栏说原因
        m_pPreview->view()->setTouchPreview({}, HalconView::TouchShade::None);  // 20261031 ZJH 清掉大图上的预览
        failEdit(p.strWhy, nullptr);                        // 20261031 ZJH 顶栏红字说没有建议的原因
        return;     // 20261031 ZJH 不写
    }
    const QVariantMap mapCur = effectiveParamMap(strCur);   // 当前工具此刻的参数（20261021 ZJH 挪到这里：放宽要用）
    // 20261021 ZJH Q16b（Q16-R2）：斑点的 Ctrl 单击是放宽本工具——建议换成与当前参数的并集，下面按普通单击写回本工具（不插新工具）
    const bool bWiden = bCtrlIn && vision::touch::touchTraits(eTool).bCtrlWidens;
    const bool bCtrl = bCtrlIn && !bWiden;   // 追加同类工具（Q5-R2）
    // 20261031 ZJH 斑点的 Ctrl 单击：放宽本工具
    if (bWiden) {
        p = vision::touch::touchWiden(p, mapCur);  // 20261031 ZJH 建议换成与当前参数的并集
        if (!p.bOk) {   // 明暗相反（取舍 B-i）：不写，顶栏说原因
            m_pPreview->view()->setTouchPreview({}, HalconView::TouchShade::None);  // 20261031 ZJH 清掉预览
            failEdit(tr("没放宽「%1」：%2").arg(strCur, p.strWhy), nullptr);              // 20261031 ZJH 顶栏说没放宽的原因
            return;     // 20261031 ZJH 不写
        }
    }
    // Q5 评审 A-5：跟随基准的工具，框写在参考系里（预览留在这一帧的坐标）；20261021 ZJH Q16b：斑点建议不含 ROI
    const QVariantMap roiWrite = p.strRoiKey.isEmpty() ? QVariantMap() : (frame.bHasBase ? vision::touch::touchRoiToBase(eTool, p.roi, frame.hoBase) : p.roi);
    const bool bFlip = m_touch.nLastPolarity != 0 && p.nPolarity != 0 && p.nPolarity != m_touch.nLastPolarity;   // 明暗与上一次相反
    // 写完之后的共同收尾：记明暗、预览转绿、顶栏一句；Q5 评审 B-12：单击可能把焦点交给了大图里的 HALCON 子窗口（按键进不了 Qt，
    // Esc 退不出取样）——把焦点拉回预览条
    auto fnDone = [this, &p, bCtrl, bFlip, bWiden](const QString& strTarget) {
        if (p.nPolarity != 0) m_touch.nLastPolarity = p.nPolarity;   // 记下这一次的明暗口径
        m_touch.last = vision::touch::TouchProposal();               // 用过了：同一处再点重新算
        if (m_touch.bActive) m_pPreview->view()->setTouchPreview(p.vecPreview, HalconView::TouchShade::Confirmed);   // 转绿，0.6 s 后自清
        // 20261031 ZJH 顶栏结论：追加、放宽、普通写入三种说法
        QString strHint = bCtrl ? tr("已加「%1」并写进：%2").arg(strTarget, p.strSummary)
                                : (bWiden ? tr("已放宽「%1」：%2").arg(strTarget, p.strSummary) : tr("已写进「%1」：%2").arg(strTarget, p.strSummary));
        if (bCtrl && bFlip) strHint += tr("（明暗与上一次相反）");        // 20261031 ZJH 追加且明暗相反：补一句提醒
        m_pToolBar->setHint(strHint, false, m_touch.bActive);   // 取样还开着：挂着，下一次悬停换掉
        m_pPreview->activateWindow();  // 20261031 ZJH 把预览条窗口重新激活
        m_pPreview->setFocus(Qt::OtherFocusReason);             // 20261031 ZJH 焦点拉回预览条，Esc 才退得出取样
    };
    QString strWhy;         // 20261031 ZJH 写不进时的原因
    abi::ParamSet params;   // 要写的键
    // 20261031 ZJH Ctrl 单击：在当前工具后面追加一个同类工具并写建议
    if (bCtrl) {
        // Ctrl：在当前工具后面追加一个同类工具（裁定 Q5-R2），照抄当前工具的量测设置（建议是按它们算的），再叠建议。
        // Q5 评审 B-10：先按新工具的规格缺省 + 照抄键把建议预检一遍，过了才插——别插进去一个写不进建议的空工具
        const QVariantMap mapCarry = vision::touch::touchCarryParams(eTool, mapCur);
        QVariantMap mapNew;   // 新工具插进去之后的参数：规格缺省 + 照抄
        // 20261031 ZJH 先铺新工具的规格缺省
        for (const abi::ParamSpec& spec : m_registry.paramSpecs(strType)) mapNew.insert(spec.strKey, spec.varDefault);
        // 20261031 ZJH 再盖上照抄当前工具的键
        for (auto it = mapCarry.cbegin(); it != mapCarry.cend(); ++it) mapNew.insert(it.key(), it.value());
        // 20261031 ZJH 预检：建议放在新工具的参数上是否满足跨键约束
        if (!vision::touch::touchValidate(eTool, roiWrite, p.params, mapNew, &strWhy)) {
            failEdit(tr("没加：%1").arg(strWhy), nullptr);  // 20261031 ZJH 预检不过：不插，顶栏说原因
            return;  // 20261031 ZJH 不插新工具
        }
        // 草稿先得能同步进方案：同步不过（草稿里有装不上的节点……）插进去也写不进建议——不插，取样留在当前工具上
        if (!flushSync()) {
            failEdit(tr("没加：画布上的改动没能写进方案（看顶栏上一条提示），先处理它再取样"), nullptr);  // 20261031 ZJH 顶栏说没加的原因
            return;  // 20261031 ZJH 不插新工具
        }
        QUndoStack* pStack = m_model.undoStack();                        // 20261031 ZJH 草稿的撤销栈
        const int nIndex0 = pStack->index();   // 插入之前撤销栈在哪（写不进去时退回这里）
        // 插入会选中新工具 → refreshTouchState 让取样跟过去（同一张图、同一个基准）
        const QString strNew = insertTool(strType, ToolCatalog::info(strType).strDisplay, strCur, &strWhy);
        if (strNew.isEmpty()) return;   // 顶栏已说原因（结构锁、身份、没装……）
        // 20261031 ZJH 先写照抄来的量测设置
        for (auto it = mapCarry.cbegin(); it != mapCarry.cend(); ++it) params.set(it.key(), it.value());
        if (!p.strRoiKey.isEmpty()) params.set(p.strRoiKey, roiWrite);   // 20261021 ZJH Q16b：建议含 ROI 才写
        // 20261031 ZJH 再叠建议里的阈值、极性等键
        for (auto it = p.params.cbegin(); it != p.params.cend(); ++it) params.set(it.key(), it.value());
        QStringList lstKeys;  // 20261031 ZJH 真写了的键
        // 20261031 ZJH 把整批参数写进新插的工具，写不进就把插入撤回
        if (!writeTouchParams(strNew, tr("取样「%1」").arg(strNew), params, &lstKeys, &strWhy)) {
            // Q5 评审 B-10：写不进去：把刚插的工具一并撤回（不留一个缺省框的空工具），也不许重做出来
            while (pStack->index() > nIndex0) pStack->undo();
            dropRedoTail();  // 20261031 ZJH 撤回的插入不许被重做出来
            m_pCanvas->rebuildScene();  // 20261031 ZJH 按撤回后的草稿重建画布
            refreshFlowList();          // 20261031 ZJH 刷新流程清单
            scheduleSync();             // 20261031 ZJH 安排把撤回后的草稿同步进方案
            // 20261031 ZJH 顶栏说没加上的原因
            failEdit(tr("没加上「%1」：%2").arg(ToolCatalog::info(strType).strDisplay, strWhy), nullptr);
            return;                     // 20261031 ZJH 插入已撤回：不做收尾
        }
        fnDone(strNew);                 // 20261031 ZJH 收尾：记明暗、预览转绿、顶栏结论
        return;  // 20261031 ZJH Ctrl 追加完毕
    }
    // 先核跨键约束（σ ≤ 半长、阈值范围……）：工位整份拒收时只落一条告警，界面看不出来
    if (!vision::touch::touchValidate(eTool, roiWrite, p.params, mapCur, &strWhy)) {
        failEdit(tr("没写进「%1」：%2").arg(strCur, strWhy), nullptr);     // 20261031 ZJH 顶栏说没写进的原因
        return;  // 20261031 ZJH 不写
    }
    if (!p.strRoiKey.isEmpty()) params.set(p.strRoiKey, roiWrite);   // ROI（20261021 ZJH Q16b：斑点不写区域）
    for (auto it = p.params.cbegin(); it != p.params.cend(); ++it) params.set(it.key(), it.value());   // 阈值、极性……
    // Q5 评审 B-6：建议与工具此刻的值一样（同一处再点一下）——不推命令、不发高亮、不重跑
    bool bSame = true;
    // 20261031 ZJH 逐键比建议与工具此刻的值，有一个不同就不算一样
    for (const QString& strKey : params.keys()) bSame = bSame && mapCur.value(strKey) == params.value(strKey);
    // 20261031 ZJH 完全一样：不推命令
    if (bSame) {
        m_pPreview->view()->setTouchPreview(p.vecPreview, HalconView::TouchShade::Confirmed);  // 20261031 ZJH 预览照样转绿
        m_pToolBar->setHint(tr("「%1」已是这个值：%2").arg(strCur, p.strSummary), false, true);        // 20261031 ZJH 顶栏说已是这个值
        return;            // 20261031 ZJH 值没变：不推命令
    }
    QStringList lstKeys;   // 真写了的键
    if (!writeTouchParams(strCur, tr("取样「%1」").arg(strCur), params, &lstKeys, &strWhy)) return;   // 顶栏已说原因
    fnDone(strCur);        // 20261031 ZJH 收尾：记明暗、预览转绿、顶栏结论
}

// 20261031 ZJH 一键调优（卡尺 / 找圆 / 拟合直线）：在框里量边，把阈值等调到合适的值。失败写原因返回假
bool FlowEditController::tuneCurrent(QString* pWhy) {
    const QString strNode = m_touch.bActive ? m_touch.strNode : currentNode();   // 调哪个工具
    const QString strRefuse = touchRefusal(strNode);   // 工具 / 身份 / 会话
    if (!strRefuse.isEmpty()) return failEdit(strRefuse, pWhy);                  // 20261031 ZJH 不能调：顶栏说原因
    TouchFrame frame;   // 找边的图与基准（Q5 评审 A-4 / A-5）
    QString strWhy;     // 20261031 ZJH 取图或校验失败时的原因
    if (m_touch.bActive) frame = m_touch.frame;  // 20261031 ZJH 取样开着：用取样那一份图与基准
    else if (!touchFrameFor(strNode, &frame, &strWhy)) return failEdit(strWhy, pWhy);  // 20261031 ZJH 没开取样：现取，取不到返回失败
    const vision::FlowNode* pNode = m_model.flow().node(strNode);                      // 20261031 ZJH 草稿里的这个工具（拒绝检查已核过它在）
    const vision::touch::TouchTool eTool = vision::touch::touchToolOf(pNode->strType);  // 20261031 ZJH 按类型认出取样类别
    // 20261021 ZJH Q16b 取舍 B-c：一键调优只给卡尺 / 找圆 / 拟合直线（按钮本来就灰着，这里兜底：用例 / 快捷入口）
    if (!vision::touch::touchTraits(eTool).bTunable) return failEdit(tr("「%1」没有一键调优（只给卡尺、找圆、拟合直线）：用「取样」单击定参").arg(strNode), pWhy);
    const QVariantMap mapCur = effectiveParamMap(strNode);   // 工具此刻的参数（ROI 就在里面，调优不动它）
    const QString strAutoWhy = autoCaliperTuneWhy(pNode, mapCur);   // 20261103 ZJH 自动找边的卡尺：按钮本来就灰着，这里兜底（用例 / 快捷入口 / 刚换档还没重摆按钮）
    if (!strAutoWhy.isEmpty()) return failEdit(tr("没调「%1」：%2").arg(strNode, strAutoWhy), pWhy);
    // Q5 评审 A-5：跟随基准的工具，ROI 在参考系里——换到这一帧再量（只拿来量，不写回）
    const QVariantMap roiHere = frame.bHasBase ? vision::touch::touchRoiFromBase(eTool, mapCur.value(vision::touch::touchRoiKey(eTool)).toMap(), frame.hoBase)
                                               : QVariantMap();
    // 20261031 ZJH 在框里量边，算出调优建议
    const vision::touch::TouchProposal p = vision::touch::touchTune(frame.hoImage, eTool, roiHere, mapCur);
    if (!p.bOk) return failEdit(tr("没调「%1」：%2").arg(strNode, p.strWhy), pWhy);   // 框里量不到边 / 边太弱
    if (p.params.isEmpty()) {   // 已是合适的值：不推空命令
        m_pToolBar->setHint(tr("「%1」已是合适的值（%2）").arg(strNode, p.strSummary), false);  // 20261031 ZJH 顶栏说已是合适的值
        return true;            // 20261031 ZJH 不算失败
    }
    // 20261031 ZJH 跨键约束预检，过不了顶栏说原因
    if (!vision::touch::touchValidate(eTool, QVariantMap(), p.params, mapCur, &strWhy)) return failEdit(tr("没调「%1」：%2").arg(strNode, strWhy), pWhy);
    abi::ParamSet params;   // 真变了的键
    // 20261031 ZJH 收齐要写的键
    for (auto it = p.params.cbegin(); it != p.params.cend(); ++it) params.set(it.key(), it.value());
    QStringList lstKeys;    // 20261031 ZJH 真写了的键
    if (!writeTouchParams(strNode, tr("一键调优「%1」").arg(strNode), params, &lstKeys, pWhy)) return false;   // 顶栏已说原因
    m_pToolBar->setHint(tr("已调优「%1」：%2").arg(strNode, p.strSummary), false);  // 20261031 ZJH 顶栏说调了什么
    return true;            // 20261031 ZJH 调成
}

// ============================================================================
// 20261102 ZJH 钉图 P1（用户 11-02「还是不对每次都要运行，但是一运行图像就变了，模板之所以叫模板就是在固定的一张图上做所有工具」）：
// 工位的调机图。对标 VisionPro 工具编辑器的输入图固定、取图（Run Once / Acquire）是另一个动作；MERLIC 改参数时在当前图上重算
// ============================================================================

namespace {
// 20261102 ZJH 帧深拷贝：像素与同组帧各拷一份、不留池块保活——调机图一钉就是一整段调机，不能一直占着相机池里的块（Frame::pKeepAlive 的契约）
abi::FramePtr detachedFrame(const abi::FramePtr& pIn) {
    if (!pIn || !pIn->hoImage.IsInitialized()) return abi::FramePtr();   // 20261102 ZJH 没帧 / 没像素：没有可钉的
    try {                                                   // 20261102 ZJH 拷像素走 HALCON，可能抛
        auto pOut = std::make_shared<abi::Frame>(*pIn);     // 20261102 ZJH 元数据原样（相机名、帧号、时刻、件号）
        pOut->hoImage = pIn->hoImage.CopyImage();           // 20261102 ZJH 像素自己一份（不再引用池块）
        pOut->pKeepAlive.reset();                           // 20261102 ZJH 不再钉着池块
        pOut->vecPeers.clear();                             // 20261102 ZJH 同组帧下面逐个拷
        // 20261102 ZJH 多相机工位的同组帧：同样各拷一份
        for (const auto& pPeer : pIn->vecPeers) {
            if (!pPeer || !pPeer->hoImage.IsInitialized()) continue;   // 20261102 ZJH 空的 / 没像素的不要
            auto pPeerCopy = std::make_shared<abi::Frame>(*pPeer);     // 20261102 ZJH 元数据原样
            pPeerCopy->hoImage = pPeer->hoImage.CopyImage();           // 20261102 ZJH 像素自己一份
            pPeerCopy->pKeepAlive.reset();                             // 20261102 ZJH 不钉池块
            pPeerCopy->vecPeers.clear();                               // 20261102 ZJH 不嵌套
            pOut->vecPeers.push_back(pPeerCopy);                       // 20261102 ZJH 收下
        }
        return pOut;                                        // 20261102 ZJH 交回（非 const 隐式转只读）
    } catch (HalconCpp::HException&) {                      // 20261102 ZJH 拷不下来（内存不够之类）
        return abi::FramePtr();                             // 20261102 ZJH 当没有
    }
}

// 20261111 ZJH 记下的调机图算不算当前图像源这一路的（第一路 resolvePin 与第 2 路起 secondaryPin 共用）：读盘来源时要在图像源那个目录里（或是配方资产），
// 改了图像源的文件夹 / 路径之后旧文件夹里那张不再算调机图
bool storedPinBelongs(const QString& strStoredAbs, bool bAsset, bool bDisk, const QString& strSrcDir) {
    return !bDisk || bAsset || (!strSrcDir.isEmpty() && QFileInfo(QFileInfo(strStoredAbs).absolutePath()) == QFileInfo(strSrcDir));   // 20261111 ZJH 非读盘 / 资产 / 目录对得上
}

// 20261111 ZJH 一张图的缓存键「绝对路径|修改时刻|文件大小」：大小也进键，文件被换了（哪怕修改时刻没变）也能认出来重读
QString pinFileKey(const QFileInfo& fi) {
    return fi.absoluteFilePath() + QLatin1Char('|') + QString::number(fi.lastModified().toMSecsSinceEpoch()) + QLatin1Char('|') + QString::number(fi.size());
}

// 20261111 ZJH 盘上 / 配方资产读出的主调机帧没有相机名也没有同组帧，会被 frameOfCamera 当「来源不明的单帧」：多相机工位里第 2 路相机来源静默吃主相机的图。
// 工位相机 ≥2 台（stationTriggerCameras）时给它盖上第一路的相机名（第一个启用图像源的 camera 参数，空则取工位相机表第一台），第 2 路找不到自己相机的帧就明确报错；
// 其余情形（单相机 / 读盘来源 / 本来就带相机名）原样交回
// 20261111 ZJH 评审①：第一路指定了别的相机（不是相机表第一台）时不盖名——资产里存的是相机表第一台的像素，盖成别的名字就是说谎，保持「来源不明」的老行为
// 第一路图像源的 camera 参数（去空白；多相机工位才有意义：相机表不足 2 台 / 读盘来源 / 没有图像源一律交空）。
// 盖名（tagSetupFrameWithFirstCamera）与「用最新一帧」存资产（pinLatestFrame）共用这一处认法，两边不会对不上
QString firstRouteCameraOf(const vision::StationDef& def) {
    if (vision::stationTriggerCameras(def).size() < 2) return QString();        // 20261111 ZJH 不是多相机工位（相机表少于 2 台 / 读盘来源）：没有「第一路相机」
    const QString strFirstNode = vision::enabledImageSourcesOf(def.flow).value(0);   // 20261111 ZJH 第一路图像源节点名
    const vision::FlowNode* pFirst = strFirstNode.isEmpty() ? nullptr : def.flow.node(strFirstNode);   // 20261111 ZJH 它的节点
    return pFirst ? pFirst->params.value(QStringLiteral("camera")).toString().trimmed() : QString();   // 20261111 ZJH 第一路指定的相机（空 = 没指定，吃主帧）
}
abi::FramePtr tagSetupFrameWithFirstCamera(const abi::FramePtr& pFrame, const vision::StationDef& def) {
    if (!pFrame || !pFrame->strCamera.isEmpty()) return pFrame;                 // 20261111 ZJH 没帧 / 已有相机名：不动
    const QStringList lstCams = vision::stationTriggerCameras(def);             // 20261111 ZJH 工位一次触发的相机表（读盘来源为空）
    if (lstCams.size() < 2) return pFrame;                                      // 20261111 ZJH 少于 2 台：不是多相机工位，零变化
    const QString strFirstCam = firstRouteCameraOf(def);                        // 20261111 ZJH 第一路指定的相机（空 = 没指定）
    // 20261111 ZJH 第一路指定的不是相机表第一台：这是给「本次修复之前存下的资产」留的口径（那时存的是相机表第一台的像素），原样交回、不盖名；
    // 修复之后「用最新一帧」存的就是第一路那台的像素（pinLatestFrame），不再走到这里
    if (!strFirstCam.isEmpty() && strFirstCam != lstCams.first()) return pFrame;
    auto pOut = std::make_shared<abi::Frame>(*pFrame);                          // 20261111 ZJH 拷一份（句柄引用计数，不拷像素）
    pOut->strCamera = lstCams.first();                                          // 20261111 ZJH 盖上相机表第一台（主帧那台；第一路没指定或指定的就是它）
    return pOut;                                                                // 20261111 ZJH 交回
}

// 20261111 ZJH 一组帧里「相机名恰好是 strCam」的那一帧（先看主帧、再看同组帧；不认来源不明的无名单帧——frameOfCamera 对它放行，这里不放：
// 相机路 / 标定底图要的是确实属于这台相机的像素，不能把盘上无名的图当成它的）；没有交空。返回指针的生存期同 pGroup
const abi::Frame* exactCameraFrame(const abi::Frame* pGroup, const QString& strCam) {
    if (!pGroup || strCam.isEmpty()) return nullptr;                            // 20261111 ZJH 没帧 / 没指定相机
    const abi::Frame* pPicked = abi::frameOfCamera(pGroup, strCam);             // 20261111 ZJH 与图像源算子同一个挑法
    return (pPicked && pPicked->strCamera == strCam) ? pPicked : nullptr;       // 20261111 ZJH 挑到的相机名对不上（无名单帧）不算
}
}   // namespace

// 20261102 ZJH 工位认定来源的那个图像源（方案名）：与 frameSourceOf 同一口径（第一个图像源）；装配节拍工位没有
// 20261111 ZJH frameSourceOf 现在认第一个「启用的」图像源（与运行画面、本地试跑认第一路同一份判定），第一个图像源停用时这里跟着换
QString FlowEditController::primarySourceNode(const vision::StationDef& def) const {
    const vision::StationFrameSource fs = vision::frameSourceOf(def);    // 20261102 ZJH 图从哪来（唯一判定处）
    if (fs.kind == vision::FrameSourceKind::Tick) return QString();      // 20261102 ZJH 装配工位：不取图
    return fs.strNode;                                                   // 20261102 ZJH 第一个（启用的）图像源（没有图像源时为空）
}

// 20261102 ZJH 调机图依赖的那几样连成一串：认定来源的图像源、它的来源键、展开后的路径、调机图参数（pSetupOverride 给了用它代替参数里的值）
QString FlowEditController::setupSourceSig(const vision::StationDef& def, const QString* pSetupOverride) const {
    const QString strNode = primarySourceNode(def);                         // 20261102 ZJH 认定来源的图像源
    const vision::FlowNode* pNode = strNode.isEmpty() ? nullptr : def.flow.node(strNode);   // 20261102 ZJH 它在方案里的节点
    if (!pNode) return QString();                                          // 20261102 ZJH 没有图像源：空串
    // 20261102 ZJH 调机图参数：换图那一下先按要写的值算（写进去之后签名正好对得上，不重读）
    const QString strSetup = pSetupOverride ? *pSetupOverride : pNode->params.value(QStringLiteral("setupImage")).toString();
    // 20261102 ZJH 四样用单元分隔符连起来（路径里不会有它）
    // 20261112 ZJH 评审 B1：来源键先规整（缺键 / 空串 / 不认识的按 camera）——第一次写图像源参数时 validate 补上缺省值，签名不能因此变
    return QStringList{strNode, normalizedSourceKind(pNode->params.value(QStringLiteral("source")).toString()),
                       abi::expandEnv(pNode->params.value(QStringLiteral("imageFile")).toString()).trimmed(), strSetup.trimmed()}
        .join(QChar(0x1F));
}

// 20261102 ZJH 盘上读的图：拷一份帧、盖上帧号（每钉一张 +1）与采集时刻——帧身份各不相同，换了图单跑不会拿上一张图的表
abi::FramePtr FlowEditController::stampPinFrame(const abi::FramePtr& pFrame) {
    if (!pFrame) return pFrame;                            // 20261102 ZJH 没帧原样交回
    auto pOut = std::make_shared<abi::Frame>(*pFrame);     // 20261102 ZJH 拷一份（句柄引用计数，不拷像素）
    pOut->nFrameId = ++m_nPinGen;                          // 20261102 ZJH 第几张钉的图
    pOut->nTsUs = foundation::nowUs();                     // 20261102 ZJH 此刻（主机单调时钟，同 Frame.h 的口径）
    return pOut;                                           // 20261102 ZJH 交回
}

// 20261102 ZJH 这个工位此刻最新的一帧：运行格子帧与编辑器收到的记录帧取采集时刻新的那张（都要有像素）
abi::FramePtr FlowEditController::latestFrameFor(const QString& strStation) const {
    abi::FramePtr pRec = m_mapLatestFrame.value(strStation);                         // 20261102 ZJH 记录帧
    if (pRec && !pRec->hoImage.IsInitialized()) pRec.reset();                        // 20261102 ZJH 没像素不算
    abi::FramePtr pRun = m_fnRunFrame ? m_fnRunFrame(strStation) : abi::FramePtr();  // 20261102 ZJH 运行格子帧
    if (pRun && !pRun->hoImage.IsInitialized()) pRun.reset();                        // 20261102 ZJH 没像素不算
    if (pRec && pRun) return pRun->nTsUs > pRec->nTsUs ? pRun : pRec;                // 20261102 ZJH 两张都有：新的赢（一样新算记录帧）
    return pRec ? pRec : pRun;                                                       // 20261102 ZJH 只有一张就是它（都没有为空）
}

// 20261102 ZJH 按 ② 图像源记下的 → ③ setupImageOf 定一张调机图（不写参数）
FlowEditController::PinnedImage FlowEditController::resolvePin(const QString& strStation) {
    PinnedImage pin;                                                    // 20261102 ZJH 缺省没有图
    const vision::StationDef* pDef = m_solution.station(strStation);    // 20261102 ZJH 方案里的这个工位
    if (!pDef) return pin;                                              // 20261102 ZJH 工位没了：没有图
    const QString strSrcNode = primarySourceNode(*pDef);                // 20261102 ZJH 认定来源的图像源
    const vision::FlowNode* pSrc = strSrcNode.isEmpty() ? nullptr : pDef->flow.node(strSrcNode);   // 20261102 ZJH 它的节点
    if (!pSrc) return pin;                                              // 20261102 ZJH 没有图像源（装配工位等）：没有调机图
    const vision::FrameSourceKind eKind = vision::frameSourceOf(*pDef).kind;   // 20261102 ZJH 来源种类
    const bool bDisk = eKind == vision::FrameSourceKind::File || eKind == vision::FrameSourceKind::Folder;   // 20261102 ZJH 读盘来源
    // 20261102 ZJH ② 图像源记下的调机图（换图按钮写的）
    const QString strStored = pSrc->params.value(QStringLiteral("setupImage")).toString().trimmed();
    if (!strStored.isEmpty()) {
        const bool bAsset = QDir::isRelativePath(abi::expandEnv(strStored));                       // 20261102 ZJH 相对路径 = 配方资产（assets/…）
        const QString strAbs = QFileInfo(abi::resolveRecipePath(strStored)).absoluteFilePath();    // 20261102 ZJH 盘上的绝对路径（相对的接在 recipes 下）
        // 20261102 ZJH 读盘来源时，记下的那张要还在图像源那个目录里（或是配方资产）：改了图像源的文件夹，旧文件夹里那张不再算调机图（往下按新文件夹定）
        const QString strSrcDir = sourceImageDir(*pDef);
        const bool bBelongs = storedPinBelongs(strAbs, bAsset, bDisk, strSrcDir);   // 20261111 ZJH 抽成两路共用（secondaryPin 同款校验）
        if (bBelongs) {                                                 // 20261102 ZJH 算这个配方的调机图
            QString strErr;                                             // 20261102 ZJH 读不出的原因（芯片上只说找不到）
            const abi::FramePtr pRead = frameFromImageFile(strAbs, false, nullptr, &strErr);   // 20261102 ZJH 读原图（不转灰度：流程里图像源自己转）
            if (pRead) {                                                // 20261102 ZJH 读到了
                pin.pFrame = stampPinFrame(tagSetupFrameWithFirstCamera(pRead, *pDef));   // 20261111 ZJH 多相机工位盖第一路相机名；再盖上帧号与时刻
                pin.strFile = strAbs;                                   // 20261102 ZJH 来自这张
                pin.bAsset = bAsset;                                    // 20261102 ZJH 是不是配方资产
                return pin;                                             // 20261102 ZJH 定了
            }
            // 20261102 ZJH 读不到：芯片上说，往下退
            pin.strProblem = tr("记下的调机图找不到了：%1").arg(strStored);
        }
    }
    // 20261102 ZJH ③ setupImageOf：读盘来源读图像源自己的图（不转灰度）；相机来源取编辑器收到的记录帧与运行格子帧里新的那张。
    // 读盘来源不先看帧（偏离 setupImageOf 的「帧优先」）：产线在跑时记录帧是图像源转过灰度的输出、也不知道是哪个文件，钉了翻不了图
    const SetupImage si = bDisk ? setupImageOf(*pDef, QString(), abi::FramePtr(), abi::FramePtr(), true)
                                : setupImageOf(*pDef, strStation, m_mapLatestFrame.value(strStation), m_fnRunFrame ? m_fnRunFrame(strStation) : abi::FramePtr(), true);
    if (!si.pFrame) {                                                   // 20261102 ZJH 也没有
        // 20261102 ZJH 图像源的图读不出：原因接在后面
        if (!si.strProblem.isEmpty()) pin.strProblem = pin.strProblem.isEmpty() ? si.strProblem : pin.strProblem + tr("；") + si.strProblem;
        return pin;                                                     // 20261102 ZJH 没有调机图
    }
    if (si.eOrigin == SetupImageOrigin::SourceFile) {                   // 20261102 ZJH 图像源自己的图
        pin.pFrame = stampPinFrame(si.pFrame);                          // 20261102 ZJH 盖上帧号与时刻
        pin.strFile = si.strFile;                                       // 20261102 ZJH 来自这张（能翻）
    } else {                                                            // 20261102 ZJH 相机帧（记录帧 / 运行格子帧）
        pin.pFrame = detachedFrame(si.pFrame);                          // 20261102 ZJH 深拷贝：不占着相机池块
        pin.strCamera = si.pFrame->strCamera;                           // 20261102 ZJH 哪台相机（芯片上写）
        pin.strTime = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));   // 20261102 ZJH 钉的时刻
    }
    return pin;                                                         // 20261102 ZJH 定了（③ 不写参数）
}

// 20261102 ZJH 这个工位此刻的调机图：钉着、有图、来源没变就是它；否则按 ②③ 重定并记下
FlowEditController::PinnedImage FlowEditController::ensurePinned(const QString& strStation) {
    const vision::StationDef* pDef = m_solution.station(strStation);    // 20261102 ZJH 方案里的这个工位
    if (!pDef) return PinnedImage();                                    // 20261102 ZJH 工位没了：没有图
    const QString strSig = setupSourceSig(*pDef);                       // 20261102 ZJH 此刻的来源签名
    const auto it = m_mapPinned.constFind(strStation);                  // 20261102 ZJH 本次调机里钉过的
    if (it != m_mapPinned.cend() && it->pFrame && it->strSourceSig == strSig) return *it;   // 20261102 ZJH ① 钉着且来源没变：就是它
    PinnedImage pin = resolvePin(strStation);                           // 20261102 ZJH 按 ②③ 重定
    pin.strSourceSig = strSig;                                          // 20261102 ZJH 记下这一刻的来源
    m_mapPinned.insert(strStation, pin);                                // 20261102 ZJH 钉上（没图也记下：芯片照它说为什么）
    return pin;                                                         // 20261102 ZJH 交回
}

// 20261111 ZJH 多图像源调机图：第二个起的文件 / 文件夹来源图像源节点此刻钉住的那张。
// 候选按顺序试读，第一张读得出来的就是它：① 它自己记下的调机图（setupImage；要还在当前图像源的文件夹里，同第一路 resolvePin 的校验）→ ② 它自己指的图——
// 单张图片就是它，文件夹按名字序逐张试（排第一的读不出别静默翻图：读不出就往后找，图像源节点自己读盘时文件夹来源每跑一次翻一张）。
// 缓存：每一路（节点名）只留当前那一张的帧（键「路径|修改时刻|文件大小」）；读不出的只记键与原因、不留帧；文件夹来源没记下调机图时再记「目录签名 + 选中的那张」，
// 目录（路径 + 修改时刻）没变就不再列目录——选中 / 试跑 / 看图都会问，记下的图有效时一次盘上的目录扫描都不做。
// 一张都钉不到：pFrame 空、strProblem 说为什么（此时图像源节点自己读盘并报它自己的错）。第一路不走这里（吃主调机图，见 resolvePin）
FlowEditController::PinnedImage FlowEditController::secondaryPin(const vision::FlowNode& n) {
    PinnedImage pin;                                                                 // 20261111 ZJH 缺省没有图
    const QString strSrc = n.params.value(QStringLiteral("source")).toString();      // 20261111 ZJH 来源键
    // 20261111 ZJH 相机来源：多相机工位第 2 路起的相机路各自钉（secondaryCameraPin，不是相机路交空）；其余相机来源吃主帧、不钉
    if (strSrc != QLatin1String("file") && strSrc != QLatin1String("folder")) return secondaryCameraPin(n);
    const QString strStored = n.params.value(QStringLiteral("setupImage")).toString().trimmed();   // 20261111 ZJH 它自己记下的调机图
    const QString strPath = abi::expandEnv(n.params.value(QStringLiteral("imageFile")).toString()).trimmed();   // 20261111 ZJH 展开后的路径
    const QFileInfo fiPath(strPath);                                                 // 20261111 ZJH 指着什么
    // 20261111 ZJH 图像源那个目录（同 sourceImageDir：路径是目录就是它，否则取所在目录；没填 = 空）
    const QString strSrcDir = strPath.isEmpty() ? QString() : (fiPath.isDir() ? fiPath.absoluteFilePath() : fiPath.absolutePath());
    SecondaryPinEntry& entry = m_mapSecondaryPins[n.strName];                        // 20261111 ZJH 这一路的缓存条目（没有就建空的；下面不再动这张表，引用不会失效）
    // 20261111 ZJH 读一张候选：键命中直接给缓存的帧 / 坏图的原因；没命中才读盘（读到的换掉这一路缓存里那张，读不出的只记键）
    const auto fnLoad = [this, &entry](const QString& strFile, QString* pErr) -> abi::FramePtr {
        const QFileInfo fi(strFile);                                                 // 20261111 ZJH 候选这张
        if (!fi.isFile()) {                                                          // 20261111 ZJH 文件不在
            *pErr = QCoreApplication::translate("quartz::ui::SetupImage", "图片不存在：%1").arg(strFile);   // 20261111 ZJH 同读图失败那句
            return abi::FramePtr();                                                  // 20261111 ZJH 没有
        }
        const QString strKey = pinFileKey(fi);                                       // 20261111 ZJH 缓存键
        if (entry.pFrame && entry.strKey == strKey) return entry.pFrame;            // 20261111 ZJH 命中：照旧用
        if (!entry.strBadKey.isEmpty() && entry.strBadKey == strKey) {               // 20261111 ZJH 这张读坏过且没被替换：不重读
            *pErr = entry.strBadErr;                                                 // 20261111 ZJH 原因照旧
            return abi::FramePtr();                                                  // 20261111 ZJH 没有
        }
        QString strErr;                                                              // 20261111 ZJH 读不出的原因
        const abi::FramePtr pRead = frameFromImageFile(fi.absoluteFilePath(), false, nullptr, &strErr);   // 20261111 ZJH 原图（不转灰度）
        if (!pRead) {                                                                // 20261111 ZJH 读不出：只记键与原因，不留帧
            entry.strBadKey = strKey;                                                // 20261111 ZJH 记坏图的键（文件被替换后键变，能重试）
            entry.strBadErr = strErr;                                                // 20261111 ZJH 记原因
            *pErr = strErr;                                                          // 20261111 ZJH 交回原因
            return abi::FramePtr();                                                  // 20261111 ZJH 没有
        }
        entry.pFrame = stampPinFrame(pRead);                                         // 20261111 ZJH 读到了：盖帧号与时刻，换掉这一路缓存里原来那张
        entry.strKey = strKey;                                                       // 20261111 ZJH 记它的键
        entry.strLatestCam.clear();                                                  // 20261111 ZJH 读盘来的：不是相机路从最新帧挑的（来源由相机改成读盘后留下的旧标记清掉）
        entry.strTime.clear();                                                       // 20261111 ZJH 同上
        return entry.pFrame;                                                         // 20261111 ZJH 交回
    };
    // 20261111 ZJH 钉到了某张：填 pin（strFile 绝对路径、bAsset 是否配方资产）
    const auto fnPinned = [&pin](const abi::FramePtr& pFrame, const QString& strFile, bool bAsset) {
        pin.pFrame = pFrame;                                                         // 20261111 ZJH 钉上
        pin.strFile = QFileInfo(strFile).absoluteFilePath();                         // 20261111 ZJH 来自这张
        pin.bAsset = bAsset;                                                         // 20261111 ZJH 记下的是配方资产（相对路径）：不翻
    };
    QString strFirstErr;                                                             // 20261111 ZJH 候选里第一个读不出的原因
    QString strStoredAbs;                                                            // 20261111 ZJH 记下的那张的绝对路径
    QString strStoredProblem;                                                        // 20261111 ZJH 记下的那张没用上的说明（有才有）
    bool bStoredTried = false;                                                       // 20261111 ZJH 记下的那张真试读过（下面自己指的里别再试一遍）
    // 20261111 ZJH ① 记下的调机图
    if (!strStored.isEmpty()) {
        strStoredAbs = QFileInfo(abi::resolveRecipePath(strStored)).absoluteFilePath();   // 20261111 ZJH 相对的接在 recipes 下
        const bool bAsset = QDir::isRelativePath(abi::expandEnv(strStored));         // 20261111 ZJH 相对路径 = 配方资产
        if (!storedPinBelongs(strStoredAbs, bAsset, true, strSrcDir)) {              // 20261111 ZJH 不在当前图像源的文件夹里（改了文件夹 / 路径）：不用它，往下按当前来源定
            strStoredProblem = tr("记下的调机图不在当前图像源的文件夹里：%1").arg(strStored);
        } else {                                                                     // 20261111 ZJH 对得上：试读
            bStoredTried = true;                                                     // 20261111 ZJH 试过了
            QString strErr;                                                          // 20261111 ZJH 读不出的原因
            const abi::FramePtr pStored = fnLoad(strStoredAbs, &strErr);             // 20261111 ZJH 读（命中缓存不碰盘上的目录）
            if (pStored) {                                                           // 20261111 ZJH 记下的那张好好的
                fnPinned(pStored, strStoredAbs, bAsset);                             // 20261111 ZJH 钉上
                return pin;                                                          // 20261111 ZJH 钉到了（没有问题要说）
            }
            strFirstErr = strErr;                                                    // 20261111 ZJH 记下第一个原因
            strStoredProblem = tr("记下的调机图找不到了：%1").arg(strStored);        // 20261111 ZJH 同第一路说一句
        }
    }
    // 20261111 ZJH ② 自己指的图：单张图片（或文件夹来源却指着一张）就是它；文件夹按名字序，目录没变且上次选中的还好用就不再列目录
    QStringList lstOwn;                                                              // 20261111 ZJH 它自己指的图
    QString strDirSig;                                                               // 20261111 ZJH 这次列目录的签名（没列 = 空）
    if (strSrc == QLatin1String("file") || fiPath.isFile()) {                        // 20261111 ZJH 单张
        if (!strPath.isEmpty()) lstOwn << fiPath.absoluteFilePath();                 // 20261111 ZJH 就是它
    } else {                                                                         // 20261111 ZJH 文件夹
        const QString strNowSig = fiPath.isDir() ? fiPath.absoluteFilePath() + QLatin1Char('|') + QString::number(fiPath.lastModified().toMSecsSinceEpoch()) : QString();   // 20261111 ZJH 目录此刻的签名
        const qint64 nNowMs = secondaryNowMs();                                      // 20261111 ZJH 此刻（毫秒）
        const qint64 nAgeMs = nNowMs - entry.nDirListedMs;                           // 20261111 ZJH 距上次列目录过了多久
        const bool bListFresh = nAgeMs >= 0 && nAgeMs < s_nSecondaryDirRelistMs;     // 20261111 ZJH 5 秒内（时钟倒退按过期算）：网络盘上目录修改时刻可能不更新，不能一直信目录签名
        if (!strNowSig.isEmpty() && entry.strDirSig == strNowSig && bListFresh && !entry.strDefaultFile.isEmpty()
            && !(bStoredTried && entry.strDefaultFile == strStoredAbs)) {            // 20261111 ZJH 目录没变、没过期、上次选中的那张记着（且不是刚试读失败的记下那张）
            QString strErr;                                                          // 20261111 ZJH 读不出的原因
            const abi::FramePtr pDef = fnLoad(entry.strDefaultFile, &strErr);        // 20261111 ZJH 直接读上次选中的那张（命中缓存只 stat 一下）
            if (pDef) {                                                              // 20261111 ZJH 还好用
                fnPinned(pDef, entry.strDefaultFile, false);                         // 20261111 ZJH 钉上
                pin.strProblem = strStoredProblem;                                   // 20261111 ZJH 记下的那张没用上要说一句（没有就是空）
                return pin;                                                          // 20261111 ZJH 钉到了，没列目录
            }                                                                        // 20261111 ZJH 选中的那张没了 / 读不出：往下重列目录
        }
        lstOwn = sourceFolderImages(strPath);                                        // 20261111 ZJH 目录里的图（同图像源工具的排序）
        ++m_nSecondaryDirScans;                                                      // 20261111 ZJH 仅测试用：列过一次目录
        strDirSig = strNowSig;                                                       // 20261111 ZJH 记下这次列目录的签名
    }
    // 20261111 ZJH 逐张试
    for (const QString& strFile : lstOwn) {
        if (bStoredTried && strFile == strStoredAbs) continue;                       // 20261111 ZJH 记下的那张上面试过了
        QString strErr;                                                              // 20261111 ZJH 读不出的原因
        const abi::FramePtr pOwn = fnLoad(strFile, &strErr);                         // 20261111 ZJH 读
        if (!pOwn) {                                                                 // 20261111 ZJH 这张读不出：记下第一个原因，下一张
            if (strFirstErr.isEmpty()) strFirstErr = strErr;                         // 20261111 ZJH 只留第一个
            continue;                                                                // 20261111 ZJH 下一张
        }
        fnPinned(pOwn, strFile, false);                                              // 20261111 ZJH 钉上
        pin.strProblem = strStoredProblem;                                           // 20261111 ZJH 记下的那张没用上（不在当前文件夹 / 找不到 / 读不出）：说一句
        if (!strDirSig.isEmpty()) {                                                  // 20261111 ZJH 文件夹来源列过目录：记下目录签名与选中的这张
            entry.strDirSig = strDirSig;                                             // 20261111 ZJH 目录签名
            entry.strDefaultFile = pin.strFile;                                      // 20261111 ZJH 选中的那张
            entry.nDirListedMs = secondaryNowMs();                                   // 20261111 ZJH 这次列目录的时刻（5 秒后再问就重列）
        }
        return pin;                                                                  // 20261111 ZJH 钉到了
    }
    // 20261111 ZJH 一张都钉不到：说为什么（路径没填 / 文件夹不在 / 没图 / 读不出）
    QString strWhy;                                                                  // 20261111 ZJH 原因
    if (strPath.isEmpty()) {                                                         // 20261111 ZJH 没填路径
        strWhy = QCoreApplication::translate("quartz::ui::SetupImage", "图像源「%1」还没填图片路径").arg(n.strName);
    } else if (lstOwn.isEmpty()) {                                                   // 20261111 ZJH 文件夹不在或没图
        strWhy = fiPath.isDir() ? QCoreApplication::translate("quartz::ui::SetupImage", "文件夹里没有图片（png/bmp/jpg/tif）：%1").arg(strPath)
                                : QCoreApplication::translate("quartz::ui::SetupImage", "文件夹不存在：%1").arg(strPath);
    } else {                                                                         // 20261111 ZJH 有图但都读不出
        strWhy = strFirstErr;                                                        // 20261111 ZJH 第一个读不出的原因（坏图的原因缓存里记着，不用再读一遍）
    }
    pin.strProblem = strStoredProblem.isEmpty() ? strWhy : strStoredProblem + tr("；") + strWhy;   // 20261111 ZJH 记下的那张也没用上：先说它，再接原因
    return pin;                                                                      // 20261111 ZJH 没有图
}

// 20261111 ZJH 编辑器此刻的工位是不是多相机工位（见头文件）
bool FlowEditController::cameraRouteStation() const {
    const vision::StationDef* pDef = std::as_const(m_solution).station(m_strStation);   // 20261111 ZJH 方案里的当前工位
    return pDef && vision::stationTriggerCameras(*pDef).size() >= 2;   // 20261111 ZJH 相机表 ≥ 2 台（stationTriggerCameras 已含「第一个启用的图像源是相机来源」：读盘来源为空表）
}

// 20261111 ZJH flow 里的 strSrc 是不是相机路（见头文件）
bool FlowEditController::isCameraRoute(const vision::Flow& flow, const QString& strSrc) const {
    if (strSrc.isEmpty() || !cameraRouteStation()) return false;                   // 20261111 ZJH 没名字 / 不是多相机工位
    const QStringList lstSources = vision::enabledImageSourcesOf(flow);            // 20261111 ZJH 启用着的图像源（流程顺序）
    // 20261111 ZJH 要启用着、且不是第一个（第一个吃主调机图，不算「路」）
    if (lstSources.size() < 2 || lstSources.first() == strSrc || !lstSources.contains(strSrc)) return false;
    // 20261111 ZJH 读盘来源（file / folder；缺键与拼错的都按相机，同 frameSourceOf）
    const auto fnIsDisk = [](const vision::FlowNode* pNode) {
        const QString strKind = pNode->params.value(QStringLiteral("source")).toString();   // 20261111 ZJH 来源键
        return strKind == QLatin1String("file") || strKind == QLatin1String("folder");       // 20261111 ZJH 读盘来源
    };
    const vision::FlowNode* pFirst = flow.node(lstSources.first());                // 20261111 ZJH 第一路图像源
    const vision::FlowNode* pNode = flow.node(strSrc);                             // 20261111 ZJH 这一路图像源
    if (!pFirst || !pNode || fnIsDisk(pFirst) || fnIsDisk(pNode)) return false;    // 20261111 ZJH 第一路读盘（混合来源不在范围）/ 这一路读盘（走读盘路的老办法）
    return !pNode->params.value(QStringLiteral("camera")).toString().trimmed().isEmpty();   // 20261111 ZJH camera 空 = 吃主帧，没有「自己的」图
}

// 20261111 ZJH 相机路各自的调机图（见头文件）
FlowEditController::PinnedImage FlowEditController::secondaryCameraPin(const vision::FlowNode& n) {
    PinnedImage pin;                                                                 // 20261111 ZJH 缺省没有图
    const QString strCam = n.params.value(QStringLiteral("camera")).toString().trimmed();   // 20261111 ZJH 这一路读哪台相机
    if (strCam.isEmpty() || !cameraRouteStation()) return pin;                       // 20261111 ZJH 不是相机路：吃主帧，不钉（与改前一致）
    const QString strStored = n.params.value(QStringLiteral("setupImage")).toString().trimmed();   // 20261111 ZJH 它自己记下的调机图
    SecondaryPinEntry& entry = m_mapSecondaryPins[n.strName];                        // 20261111 ZJH 这一路的缓存条目（没有就建空的；下面不再动这张表，引用不会失效）
    // 20261111 ZJH 从缓存条目填 pin（strFile 绝对路径、bAsset 是否配方资产；最新帧钉的还带相机名与时刻，小签写「相机 时刻」）
    const auto fnFill = [&pin, &entry](const QString& strFile, bool bAsset) {
        pin.pFrame = entry.pFrame;                                                   // 20261111 ZJH 钉上
        pin.strFile = strFile;                                                       // 20261111 ZJH 来自这张（空 = 内存里的相机帧）
        pin.bAsset = bAsset;                                                         // 20261111 ZJH 配方资产
        pin.strCamera = entry.strLatestCam;                                          // 20261111 ZJH 最新帧钉的：哪台相机（读盘来的为空）
        pin.strTime = entry.strTime;                                                 // 20261111 ZJH 最新帧钉的：钉的时刻（读盘来的为空）
    };
    QString strStoredProblem;                                                        // 20261111 ZJH 记下的那张没用上的说明（有才有）
    // 20261111 ZJH ① 记下的调机图（资产或盘上的图）：读出后盖上本节点的相机名（盘上读出的没有相机名也没有同组帧，不盖会被当成「来源不明」）
    if (!strStored.isEmpty()) {
        const QString strAbs = QFileInfo(abi::resolveRecipePath(strStored)).absoluteFilePath();   // 20261111 ZJH 相对的接在 recipes 下
        const bool bAsset = QDir::isRelativePath(abi::expandEnv(strStored));         // 20261111 ZJH 相对路径 = 配方资产
        const QFileInfo fiStored(strAbs);                                            // 20261111 ZJH 它在盘上
        bool bStoredUnreadable = false;                                              // 20261112 ZJH 评审 B11：文件在但读不出（与「找不到」分开说）
        if (fiStored.isFile()) {                                                     // 20261111 ZJH 文件在
            const QString strKey = pinFileKey(fiStored) + QStringLiteral("|cam=") + strCam;   // 20261111 ZJH 缓存键：读盘那套再加相机名（改了 camera 参数要重新盖名）
            if (entry.pFrame && entry.strKey == strKey) {                            // 20261111 ZJH 命中（含「用最新一帧」刚存的那张）：不再读盘
                fnFill(strAbs, bAsset);                                              // 20261111 ZJH 钉上
                return pin;                                                          // 20261111 ZJH 钉到了
            }
            if (entry.strBadKey.isEmpty() || entry.strBadKey != strKey) {            // 20261111 ZJH 这张没读坏过（或已被替换）：读
                QString strErr;                                                      // 20261111 ZJH 读不出的原因
                const abi::FramePtr pRead = frameFromImageFile(strAbs, false, nullptr, &strErr);   // 20261111 ZJH 原图（不转灰度）
                if (pRead) {                                                         // 20261111 ZJH 读到了
                    auto pTagged = std::make_shared<abi::Frame>(*pRead);             // 20261111 ZJH 拷外壳（句柄引用计数，不拷像素）
                    pTagged->strCamera = strCam;                                     // 20261111 ZJH 盖上本节点的相机名
                    entry.pFrame = stampPinFrame(pTagged);                           // 20261111 ZJH 盖帧号与时刻，换掉这一路缓存里原来那张
                    entry.strKey = strKey;                                           // 20261111 ZJH 记它的键
                    entry.strLatestCam.clear();                                      // 20261111 ZJH 读盘来的：不是最新帧钉的
                    entry.strTime.clear();                                           // 20261111 ZJH 同上
                    fnFill(strAbs, bAsset);                                          // 20261111 ZJH 钉上
                    return pin;                                                      // 20261111 ZJH 钉到了
                }
                entry.strBadKey = strKey;                                            // 20261111 ZJH 读不出：只记键与原因，不留帧
                entry.strBadErr = strErr;                                            // 20261111 ZJH 记原因
            }
            bStoredUnreadable = true;                                                // 20261112 ZJH 走到这里文件在却没钉上：这一次读不出，或上次读坏过且文件没换（键没变不重读）
        }
        // 20261112 ZJH 评审 B11：文件不在说「找不到了」，在却读不出说「读不出」（原来一律说找不到，用户去找一个明明在的文件）
        strStoredProblem = bStoredUnreadable ? tr("记下的调机图读不出：%1").arg(strStored) : tr("记下的调机图找不到了：%1").arg(strStored);   // 20261111 ZJH 同第一路说一句，往下退
    }
    // 20261111 ZJH ② 之前已从产线最新帧里挑过、还没存成资产（条目里 strKey 为空）：就是它，不随后来的产线帧变
    if (entry.pFrame && entry.strKey.isEmpty() && entry.strLatestCam == strCam) {
        fnFill(QString(), false);                                                    // 20261111 ZJH 钉上
        pin.strProblem = strStoredProblem;                                           // 20261111 ZJH 记下的那张没用上要说一句（没有就是空）
        return pin;                                                                  // 20261111 ZJH 钉到了
    }
    // 20261111 ZJH ② 第一次：从产线最新一帧里挑这台相机的那一帧，深拷成单帧（不带同组帧、不占相机池块）钉进缓存条目
    const auto fnWhy = [this, &strStoredProblem](const QString& strWhy) { return strStoredProblem.isEmpty() ? strWhy : strStoredProblem + tr("；") + strWhy; };   // 20261111 ZJH 记下的那张也没用上：先说它，再接原因
    // 20261112 ZJH 评审 B2：没有自己的资产时，先从第一路此刻钉住的那组帧里取本相机那一帧——第一路与各相机路来自同一组（跨相机试跑不失真），
    // 切工位清了相机路缓存、切回来重钉时也还是这一组（之前画的 ROI、取的样对得上）。第一路还没钉过就在这里先钉（ensurePinned 取的就是最新一组，随后各路同组）；
    // 取不到（第一路是盘上读出的单帧 / 那一组里没有这台相机 / 第一路没图）才退到下面的「最新一帧」
    const PinnedImage pinFirst = ensurePinned(m_strStation);                         // 20261112 ZJH 第一路此刻的调机图（带同组帧的内存帧才有本相机的那一帧）
    const abi::Frame* pGroupPicked = pinFirst.pFrame ? exactCameraFrame(pinFirst.pFrame.get(), strCam) : nullptr;   // 20261112 ZJH 这一组里相机名恰好是它的那一帧（无名单帧不算）
    if (pGroupPicked) {                                                              // 20261112 ZJH 同一组里有本相机的帧
        auto pGroupOne = std::make_shared<abi::Frame>(*pGroupPicked);                // 20261112 ZJH 外壳拷一份（不动第一路钉着的那组）
        pGroupOne->vecPeers.clear();                                                 // 20261112 ZJH 单帧：不带同组帧
        const abi::FramePtr pGroupCopy = detachedFrame(pGroupOne);                   // 20261112 ZJH 像素深拷（这一路自己一份：第一路换组不连带它变）
        if (pGroupCopy) {                                                            // 20261112 ZJH 拷下来了
            entry.pFrame = pGroupCopy;                                               // 20261112 ZJH 钉进缓存条目（换掉原来那张）
            entry.strKey.clear();                                                    // 20261112 ZJH 还没存成资产
            entry.strLatestCam = strCam;                                             // 20261112 ZJH 记下是从内存里的帧挑的、哪台相机
            entry.strTime = pinFirst.strTime.isEmpty() ? QTime::currentTime().toString(QStringLiteral("HH:mm:ss")) : pinFirst.strTime;   // 20261112 ZJH 与第一路同一个时刻（小签「相机 时刻」）
            fnFill(QString(), false);                                                // 20261112 ZJH 钉上
            pin.strProblem = strStoredProblem;                                       // 20261112 ZJH 记下的那张没用上要说一句
            return pin;                                                              // 20261112 ZJH 钉到了
        }
    }
    const abi::FramePtr pLatest = latestFrameFor(m_strStation);                      // 20261111 ZJH 此刻最新的一帧（同「用最新一帧」的来源）
    if (!pLatest) {                                                                  // 20261111 ZJH 产线 / 相机没在出图
        pin.strProblem = fnWhy(tr("相机「%1」还没出过图：产线或相机没在出图").arg(strCam));   // 20261111 ZJH ③ 说原因
        return pin;                                                                  // 20261111 ZJH 没有图
    }
    const abi::Frame* pPicked = exactCameraFrame(pLatest.get(), strCam);             // 20261111 ZJH 这一组里这台相机的帧
    if (!pPicked) {                                                                  // 20261111 ZJH 这一组里没有它
        pin.strProblem = fnWhy(tr("最新一帧里没有相机「%1」的图").arg(strCam));       // 20261111 ZJH ③ 说原因
        return pin;                                                                  // 20261111 ZJH 没有图
    }
    auto pOne = std::make_shared<abi::Frame>(*pPicked);                              // 20261111 ZJH 外壳拷一份（不动缓存里那一帧）
    pOne->vecPeers.clear();                                                          // 20261111 ZJH 单帧：不带同组帧
    const abi::FramePtr pCopy = detachedFrame(pOne);                                 // 20261111 ZJH 像素深拷（不占相机池块）
    if (!pCopy) {                                                                    // 20261111 ZJH 没像素 / 拷不下来
        pin.strProblem = fnWhy(tr("相机「%1」的这一帧拷不下来").arg(strCam));         // 20261111 ZJH ③ 说原因
        return pin;                                                                  // 20261111 ZJH 没有图
    }
    entry.pFrame = pCopy;                                                            // 20261111 ZJH 钉进缓存条目（换掉原来那张）
    entry.strKey.clear();                                                            // 20261111 ZJH 还没存成资产
    entry.strLatestCam = strCam;                                                     // 20261111 ZJH 记下是从最新帧挑的、哪台相机
    entry.strTime = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));       // 20261111 ZJH 钉的时刻（小签「相机 时刻」）
    fnFill(QString(), false);                                                        // 20261111 ZJH 钉上
    pin.strProblem = strStoredProblem;                                               // 20261111 ZJH 记下的那张没用上要说一句
    return pin;                                                                      // 20261111 ZJH 钉到了
}

// 20261111 ZJH 目录缓存用的当前时刻（毫秒）：用例注入的钟优先，缺省单调钟（不受系统改时间影响）
qint64 FlowEditController::secondaryNowMs() const {
    if (m_fnSecondaryClock) return m_fnSecondaryClock();   // 20261111 ZJH 注入了钟：用它
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();   // 20261111 ZJH 单调钟毫秒
}

// 20261111 ZJH 用户显式动作：各路「文件夹里选中的那张」作废（清目录签名），下一次问钉图就重列目录，不看 5 秒时限；读好的帧与坏图记录不动（键没变照旧命中）
void FlowEditController::forceSecondaryDirRescan() {
    for (auto it = m_mapSecondaryPins.begin(); it != m_mapSecondaryPins.end(); ++it) it->strDirSig.clear();   // 20261111 ZJH 逐路清签名
}

// 20261102 ZJH 第二个起的文件来源图像源各钉各的（见 secondaryPin）：节点名（草稿名）→ 它钉住的帧；钉不到的不进表
// 20261111 ZJH 第一路 = 第一个「启用的」图像源（enabledImageSourcesOf：与运行画面、本地试跑同一份判定）；停用的图像源不钉。
// pIdentity 非空时写出各路钉住那张的「节点|路径|修改时刻」连成的身份（流程顺序）：钉着的图被替换后来历跟着变（L4）
QHash<QString, abi::FramePtr> FlowEditController::secondaryPinFrames(const vision::Flow& flow, QString* pIdentity, bool bPrune) {
    // 20261111 ZJH 顺手清缓存：节点名已不在流程图像源里（删了 / 改名了）的条目整条删（每个旧节点占一张原图；按目录缓存的那张表也在条目里，一并没了）。
    // 撤销删除后节点回来，重读一次盘即可。停用的图像源还在流程里，条目留着
    if (bPrune) {
        QSet<QString> setLive;   // 20261111 ZJH 流程里现有的图像源节点名
        for (const vision::FlowNode& node : flow.nodes) {                            // 20261111 ZJH 逐个节点
            if (node.strType == QLatin1String("ImageSource")) setLive.insert(node.strName);   // 20261111 ZJH 只记图像源
        }
        for (auto it = m_mapSecondaryPins.begin(); it != m_mapSecondaryPins.end();) {   // 20261111 ZJH 逐条缓存（边删边走用 erase 的返回值）
            if (setLive.contains(it.key())) ++it;                                    // 20261111 ZJH 还在流程里：留着
            else it = m_mapSecondaryPins.erase(it);                                  // 20261111 ZJH 已不在：删（连同帧）
        }
    }
    QHash<QString, abi::FramePtr> mapOut;   // 20261102 ZJH 节点名（草稿名）→ 它钉住的帧
    QStringList lstIdent;                   // 20261111 ZJH 各路钉住那张的身份
    const QStringList lstSources = vision::enabledImageSourcesOf(flow);   // 20261111 ZJH 启用着的图像源（流程顺序），第一个吃主调机图，不进表
    // 20261111 ZJH 相机路只在「第一路也是相机来源」的流程里才有（读盘打头的混合来源流程里的相机来源节点照老办法吃主帧；也防别的工位的流程拿当前工位的相机帧钉图）
    const auto fnIsCameraKind = [](const vision::FlowNode* pNode) {
        const QString strKind = pNode->params.value(QStringLiteral("source")).toString();   // 20261111 ZJH 来源键
        return strKind != QLatin1String("file") && strKind != QLatin1String("folder");       // 20261111 ZJH 相机来源（缺键与拼错的都按相机）
    };
    const vision::FlowNode* pFirstNode = lstSources.isEmpty() ? nullptr : flow.node(lstSources.first());   // 20261111 ZJH 第一路图像源
    const bool bFirstCamera = pFirstNode && fnIsCameraKind(pFirstNode);              // 20261111 ZJH 第一路是相机来源
    // 20261111 ZJH 第二个起逐个图像源
    for (qsizetype i = 1; i < lstSources.size(); ++i) {
        const vision::FlowNode* pNode = flow.node(lstSources.at(i));                 // 20261111 ZJH 这个图像源节点
        if (!pNode) continue;                                                        // 20261111 ZJH 理论上不会：找不到就跳过
        if (fnIsCameraKind(pNode) && !bFirstCamera) continue;                        // 20261111 ZJH 相机来源且第一路不是相机：不是相机路，吃主帧
        const PinnedImage pin = secondaryPin(*pNode);                                // 20261111 ZJH 这一路钉住的图（相机来源且不是相机路 / 钉不到时没有帧）
        if (!pin.pFrame) continue;                                                   // 20261111 ZJH 没钉到的不进表
        mapOut.insert(pNode->strName, pin.pFrame);                                   // 20261102 ZJH 进表
        // 20261111 ZJH 身份：盘上的图 = 「路径|修改时刻」；内存里的相机帧（相机路最新帧钉的）没有文件，用帧号与采集时刻（钉的帧换了就变）
        if (pin.strFile.isEmpty()) {
            lstIdent << pNode->strName + QStringLiteral("=frame#") + QString::number(pin.pFrame->nFrameId) + QLatin1Char('@') + QString::number(pin.pFrame->nTsUs);
            continue;                                                                // 20261111 ZJH 下一路
        }
        const QFileInfo fiPin(pin.strFile);                                          // 20261111 ZJH 钉住的那张
        lstIdent << pNode->strName + QLatin1Char('=') + fiPin.absoluteFilePath() + QLatin1Char('|') + QString::number(fiPin.lastModified().toMSecsSinceEpoch());   // 20261111 ZJH 节点=路径|修改时刻
    }
    if (pIdentity) *pIdentity = lstIdent.join(QLatin1Char(';'));   // 20261111 ZJH 交出身份
    return mapOut;   // 20261102 ZJH 交回
}

// 20261111 ZJH 选中节点（草稿名）所属那一路若是第 2 路起的文件 / 文件夹来源图像源，交回它的草稿名（见头文件）
QString FlowEditController::routeSourceOf(const QString& strNode) const {
    if (strNode.isEmpty()) return QString();                                         // 20261111 ZJH 没选中：老的第一路行为
    const vision::Flow flow = m_model.effectiveFlow();                               // 20261111 ZJH 草稿拓扑 + 方案现行参数（同取样 / 试跑）
    const QString strSrc = baseSourceNode(flow, strNode);                            // 20261111 ZJH 这个节点所属那一路的图像源名
    if (strSrc.isEmpty()) return QString();                                          // 20261111 ZJH 没有图像源
    // 20261111 ZJH 第一路 = 第一个启用的图像源（同 secondaryPinFrames）；停用的图像源下面的节点不算路，照老的第一路行为
    const QStringList lstSources = vision::enabledImageSourcesOf(flow);
    if (lstSources.isEmpty() || lstSources.first() == strSrc || !lstSources.contains(strSrc)) return QString();
    const vision::FlowNode* pSrc = flow.node(strSrc);                                // 20261111 ZJH 这一路的图像源节点
    if (!pSrc) return QString();                                                     // 20261111 ZJH 找不到（理论上不会）
    const QString strKind = pSrc->params.value(QStringLiteral("source")).toString(); // 20261111 ZJH 来源键
    // 20261111 ZJH 读盘来源各钉各的；相机来源只有多相机工位的相机路（isCameraRoute）才算一路，其余相机来源吃主帧、不在这里处理（老行为）
    if (strKind == QLatin1String("file") || strKind == QLatin1String("folder")) return strSrc;
    return isCameraRoute(flow, strSrc) ? strSrc : QString();
}

// 20261111 ZJH 多图像源：第一路有调机图，或别的路有各自钉住的图（自动重算的门槛：第一路钉不到图不挡别的路）
bool FlowEditController::hasAnyPin(const QString& strStation) {
    if (ensurePinned(strStation).pFrame) return true;                                // 20261111 ZJH 第一路有
    const vision::StationDef* pDef = m_solution.station(strStation);                 // 20261111 ZJH 方案里的这个工位
    if (!pDef) return false;                                                         // 20261111 ZJH 工位没了
    // 20261111 ZJH L1：只有第一路是读盘来源时才把别的路算进门槛——第一路是相机、还没出帧时，别的路钉了图也不够跑（图像源会报「需要一帧」，每改一次参数红一次）
    const vision::FrameSourceKind eKind = vision::frameSourceOf(*pDef).kind;         // 20261111 ZJH 第一路的来源种类（同 resolvePin 的读盘判定）
    if (eKind != vision::FrameSourceKind::File && eKind != vision::FrameSourceKind::Folder) return false;   // 20261111 ZJH 第一路是相机 / 节拍：没有帧就不跑
    // 20261111 ZJH 当前工位按试跑跑的那一份流程（草稿拓扑 + 方案现行参数）看，别的工位按方案
    const vision::Flow flow = strStation == m_strStation ? m_model.flowForApply(pDef->flow) : pDef->flow;
    return !secondaryPinFrames(flow, nullptr, strStation == m_strStation).isEmpty();   // 20261111 ZJH 别的路有没有钉住的（别的工位的流程不拿来清当前工位的缓存）
}

// 20261110 ZJH B2 / B3：节点所属那一路的图像源若是第 2 个起的文件 / 文件夹来源，它钉住的帧；第一路、没有可钉的为空
// （20261111 ZJH 相机来源只有多相机工位的相机路才有钉住的帧，其余相机来源仍为空）。
// 所属哪一路与底图键同一套上游查找（baseSourceNode）。20261111 ZJH G5：只算目标那一路（原来把各路都算一遍）；secondaryPin 只往读盘缓存里记帧，这里 const 调用
abi::FramePtr FlowEditController::routePinFrame(const vision::Flow& flow, const QString& strNode) const {
    const QString strSrc = baseSourceNode(flow, strNode);   // 20261110 ZJH 这个节点所属那一路的图像源名
    if (strSrc.isEmpty()) return abi::FramePtr();           // 20261110 ZJH 没有图像源：没有钉住的图
    const QStringList lstSources = vision::enabledImageSourcesOf(flow);   // 20261111 ZJH 启用着的图像源：第一个吃主调机图
    if (!lstSources.contains(strSrc) || lstSources.first() == strSrc) return abi::FramePtr();   // 20261111 ZJH 停用的 / 第一路：没有各自钉的图（= 空）
    const vision::FlowNode* pSrc = flow.node(strSrc);       // 20261111 ZJH 这一路的图像源节点
    if (!pSrc) return abi::FramePtr();                      // 20261111 ZJH 理论上不会
    return const_cast<FlowEditController*>(this)->secondaryPin(*pSrc).pFrame;   // 20261111 ZJH 只算这一路
}

// 20261102 ZJH 调机图的叫法：盘上的图写文件名，相机帧写「相机 时刻」
QString FlowEditController::pinName(const PinnedImage& pin) const {
    // 20261102 ZJH 相机帧（含刚存成资产的那一张）：相机名（没有就叫相机帧）加钉的时刻
    if (!pin.strCamera.isEmpty() || !pin.strTime.isEmpty()) return QStringLiteral("%1 %2").arg(pin.strCamera.isEmpty() ? tr("相机帧") : pin.strCamera, pin.strTime);
    return QFileInfo(pin.strFile).fileName();   // 20261102 ZJH 盘上的图：文件名
}

// 20261102 ZJH 芯片上那句：有图说是哪张（带问题），没图说怎么拿一张
QString FlowEditController::setupChipText(const PinnedImage& pin, const vision::StationDef* pDef, const QString& strRoute) const {
    if (pin.pFrame) {   // 20261102 ZJH 有调机图
        // 20261102 ZJH 「调机图：b_02.png」/「调机图：Cam1 10:20:30」；记下的那张找不到、退到别的图时括号里说
        // 20261111 ZJH 第 2 路起：点名这一路「调机图（图像源 2）：b_02.png」
        const QString strHead = strRoute.isEmpty() ? tr("调机图：%1").arg(pinName(pin)) : tr("调机图（%1）：%2").arg(strRoute, pinName(pin));
        return strHead + (pin.strProblem.isEmpty() ? QString() : tr("（%1）").arg(pin.strProblem));
    }
    // 20261111 ZJH 第 2 路起没图：点名这一路、说读不出的原因与别的办法
    if (!strRoute.isEmpty())
        return tr("没有调机图（%1）：%2；也可以「从文件打开…」").arg(strRoute, pin.strProblem.isEmpty() ? tr("图像源的图读不出") : pin.strProblem);
    const vision::FrameSourceKind eKind = pDef ? vision::frameSourceOf(*pDef).kind : vision::FrameSourceKind::Camera;   // 20261102 ZJH 来源种类
    // 20261102 ZJH 读盘来源却没图：说读不出的原因与别的办法
    if (eKind == vision::FrameSourceKind::File || eKind == vision::FrameSourceKind::Folder)
        return tr("没有调机图：%1；也可以「从文件打开…」").arg(pin.strProblem.isEmpty() ? tr("图像源的图读不出") : pin.strProblem);
    // 20261102 ZJH 相机来源：说人话——怎么拿到一张（记下的那张找不到时先说它）
    const QString strHow = tr("没有调机图：相机来源点「用最新一帧」（产线或相机要在出图），或「从文件打开…」");
    return pin.strProblem.isEmpty() ? strHow : pin.strProblem + tr("；") + strHow;
}

// 20261102 ZJH 调机图摆上大图：解冻 → 画 → 冻结状态还原（同试跑结果上屏的三步）；没图、图上正在编辑、宿主钉着图时不动
void FlowEditController::showPinOnPreview(const PinnedImage& pin) {
    if (!pin.pFrame || imageBusy() || m_bPreviewPinned) return;   // 20261102 ZJH 不动画面
    RecordView v;                                                 // 20261102 ZJH 一条只有帧的记录
    v.strStation = m_strStation;                                  // 20261102 ZJH 归当前工位
    v.bHasFrame = true;                                           // 20261102 ZJH 带帧
    v.pFrame = pin.pFrame;                                        // 20261102 ZJH 调机图（原图）
    const bool bFrozen = m_pPreview->frozen();                    // 20261102 ZJH 原来冻没冻
    m_pPreview->setFrozen(false);                                 // 20261102 ZJH 冻着时 showRecord 第一句就返回：先解冻
    m_pPreview->showRecord(v, m_strPreviewNode);                  // 20261102 ZJH 画上
    m_pPreview->setFrozen(bFrozen);                               // 20261102 ZJH 冻结状态还原
}

// 20261102 ZJH 按当前工位的调机图摆预览条那一排（芯片 + 四颗按钮）
void FlowEditController::refreshSetupBar() {
    if (!m_pPreview) return;                                            // 20261102 ZJH 构造还没建完：不摆
    PreviewStrip::SetupBarState s;                                      // 20261102 ZJH 要摆的样子
    const vision::StationDef* pDef = m_solution.station(m_strStation);  // 20261102 ZJH 方案里的当前工位
    // 20261102 ZJH 没有工位 / 没有图像源（装配工位）：芯片说一句，四颗都灰
    if (!pDef || primarySourceNode(*pDef).isEmpty()) {
        s.strChip = pDef ? tr("这个工位没有图像源：没有调机图") : QString();   // 20261102 ZJH 说清
        m_pPreview->setSetupBarState(s);                                // 20261102 ZJH 摆上
        return;                                                         // 20261102 ZJH 到此为止
    }
    // 20261111 ZJH 多图像源调机图：选中的节点在第 2 路起的文件 / 文件夹来源那一路——小签与翻图 / 打开按这一路的图像源摆（第一路 / 单图像源走下面老的）
    const QString strRoute = routeSourceOf(m_strPreviewNode);           // 20261111 ZJH 这一路的图像源（草稿名）；空 = 第一路
    if (!strRoute.isEmpty()) {
        const vision::Flow flowRoute = m_model.effectiveFlow();         // 20261111 ZJH 草稿拓扑 + 方案现行参数
        const vision::FlowNode* pRouteNode = flowRoute.node(strRoute);  // 20261111 ZJH 这一路的图像源节点
        if (pRouteNode) {                                               // 20261111 ZJH 找得到
            const PinnedImage pinRoute = secondaryPin(*pRouteNode);     // 20261111 ZJH 这一路此刻钉住的图（现读，读好的有缓存）
            s.strChip = setupChipText(pinRoute, pDef, strRoute);        // 20261111 ZJH 芯片字：点名这一路
            s.bProblem = !pinRoute.pFrame || !pinRoute.strProblem.isEmpty();   // 20261111 ZJH 没图或有问题：挂警示图标
            // 20261111 ZJH 悬停：盘上的图给全路径（有问题另起一行），否则芯片全文
            s.strTip = pinRoute.strFile.isEmpty() ? s.strChip : QDir::toNativeSeparators(pinRoute.strFile) + (pinRoute.strProblem.isEmpty() ? QString() : QLatin1Char('\n') + pinRoute.strProblem);
            const bool bCamRoute = isCameraRoute(flowRoute, strRoute);  // 20261111 ZJH 这一路是不是相机路（多相机工位的相机来源）：相机帧翻不了，但有「最新一帧」
            s.bCanStep = !bCamRoute && pinRoute.pFrame && !pinRoute.strFile.isEmpty() && !pinRoute.bAsset;   // 20261111 ZJH 盘上某个文件夹里的图才能翻（相机路一律不能）
            s.strStepTip = bCamRoute ? tr("相机帧翻不了：用「用最新一帧」换这一路的图，或「从文件打开…」挑一张")
                                     : tr("调机图不是盘上某个文件夹里的图（相机帧 / 配方资产）：翻不了，用「从文件打开…」挑一张");   // 20261111 ZJH 灰着时说为什么
            s.bCanOpen = true;                                          // 20261111 ZJH 从文件打开总能按
            s.bCanLatest = bCamRoute && latestFrameFor(m_strStation) != nullptr;   // 20261111 ZJH 相机路：产线 / 相机在出图才能用最新一帧；读盘路没有「最新一帧」
            s.strLatestTip = bCamRoute ? tr("产线或相机没在出图")
                                       : tr("第 2 路起的图像源读盘，没有最新一帧：用翻图或「从文件打开…」");   // 20261111 ZJH 灰着时说为什么
            m_pPreview->setSetupBarState(s);                            // 20261111 ZJH 摆上
            return;                                                     // 20261111 ZJH 这一路摆完
        }
    }
    PinnedImage pin = m_mapPinned.value(m_strStation);                  // 20261102 ZJH 记着的那张（只读，不在这里自动钉新帧）
    if (pin.strSourceSig != setupSourceSig(*pDef)) pin = ensurePinned(m_strStation);   // 20261102 ZJH 来源变了（撤销换图、改了图像源）/ 还没定过：重定
    s.strChip = setupChipText(pin, pDef);                               // 20261102 ZJH 芯片字
    s.bProblem = !pin.pFrame || !pin.strProblem.isEmpty();              // 20261102 ZJH 没图或有问题：挂警示图标
    // 20261102 ZJH 悬停：盘上的图给全路径（有问题另起一行），否则芯片全文
    s.strTip = pin.strFile.isEmpty() ? s.strChip : QDir::toNativeSeparators(pin.strFile) + (pin.strProblem.isEmpty() ? QString() : QLatin1Char('\n') + pin.strProblem);
    s.bCanStep = pin.pFrame && !pin.strFile.isEmpty() && !pin.bAsset;  // 20261102 ZJH 盘上某个文件夹里的图才能翻
    s.strStepTip = tr("调机图不是盘上某个文件夹里的图（相机帧 / 配方资产）：翻不了，用「从文件打开…」挑一张");   // 20261102 ZJH 灰着时说为什么
    s.bCanOpen = true;                                                  // 20261102 ZJH 从文件打开总能按
    s.bCanLatest = latestFrameFor(m_strStation) != nullptr;             // 20261102 ZJH 产线 / 相机在出图才能用最新一帧
    s.strLatestTip = tr("产线或相机没在出图");                             // 20261102 ZJH 灰着时说为什么
    m_pPreview->setSetupBarState(s);                                    // 20261102 ZJH 摆上
}

// 20261102 ZJH 换调机图：先钉上 pinNew，再把 strValue 写进图像源的 setupImage（一步撤销），排一次整条跑。写不进去退回原来那张
bool FlowEditController::changeSetupImage(const PinnedImage& pinNew, const QString& strValue, const QString& strText, QString* pWhy) {
    if (m_strStation.isEmpty()) return failEdit(tr("没有打开工位"), pWhy);                                   // 20261102 ZJH 没有工位：换不了
    if (imageBusy()) return failEdit(tr("图上正在框选 / 编辑掩模：先点「完成」或「取消」再换图"), pWhy);    // 20261102 ZJH 大图归图上编辑：不换底图
    if (!PermGuard::instance().can(Capability::EditParams)) return failEdit(tr("当前身份不能改参数"), pWhy);   // 20261102 ZJH 换图要写配方：要改参数权限
    // 20261102 ZJH 画布上排着的改动先进方案（命令直写方案、按草稿名现找节点）；放在认图像源之前：同步可能改了名、整份换了流程
    if (!flushSync()) return failEdit(tr("画布上的改动没能写进方案（看顶栏上一条提示）：先处理它再换图"), pWhy);
    const vision::StationDef* pDef = m_solution.station(m_strStation);  // 20261102 ZJH 方案里的当前工位（同步之后取）
    const QString strLive = pDef ? primarySourceNode(*pDef) : QString(); // 20261102 ZJH 认定来源的图像源（方案名）
    if (strLive.isEmpty()) return failEdit(tr("这个工位没有图像源：没有调机图可换"), pWhy);                // 20261102 ZJH 没有图像源：换不了
    const QString strDraft = m_model.curNameOf(strLive);                // 20261102 ZJH 方案名 → 草稿名（写参命令按草稿名认节点）
    if (strDraft.isEmpty() || !m_model.flow().node(strDraft)) return failEdit(tr("图像源「%1」不在画布上").arg(strLive), pWhy);   // 20261102 ZJH 对不上：换不了
    const bool bHadOld = m_mapPinned.contains(m_strStation);            // 20261102 ZJH 原来钉没钉过（写不进去时还原）
    const PinnedImage pinOld = m_mapPinned.value(m_strStation);         // 20261102 ZJH 原来那张
    PinnedImage pinSet = pinNew;                                        // 20261102 ZJH 要钉的这张
    pinSet.strSourceSig = setupSourceSig(*pDef, &strValue);             // 20261102 ZJH 签名按写进去之后算：写参数的善后来问时对得上，不重读
    m_mapPinned.insert(m_strStation, pinSet);                           // 20261102 ZJH 先钉上（善后里的整条跑就用它）
    LiveParamsCommand* pCmd = makeLiveParamCommand(strDraft, QStringLiteral("setupImage"), strValue);   // 20261102 ZJH 现有的可撤销写参命令
    pCmd->setText(strText);                                             // 20261102 ZJH 撤销栈里认得出是哪一步
    m_model.pushCommand(pCmd);                                          // 20261102 ZJH push 立刻 redo：写方案（审计、热更新——产线不读这个键）；善后见 afterParamWritten
    // 20261102 ZJH 被拒或写不进：退回原来那张、不跑、说原因
    if (!pCmd->refusedReason().isEmpty() || !pCmd->failedLines().isEmpty()) {
        if (bHadOld) m_mapPinned.insert(m_strStation, pinOld);          // 20261102 ZJH 原来有：放回
        else m_mapPinned.remove(m_strStation);                          // 20261102 ZJH 原来没有：拿掉
        m_bPinRunQueued = false;                                        // 20261102 ZJH 排着的整条跑作废
        refreshSetupBar();                                              // 20261102 ZJH 芯片回到原来那张
        return failEdit(pCmd->refusedReason().isEmpty() ? pCmd->failedLines().join(tr("；")) : pCmd->refusedReason(), pWhy);   // 20261102 ZJH 说原因
    }
    showPinOnPreview(pinSet);                                           // 20261102 ZJH 值没变时善后不来：大图照样换上
    queuePinnedRun(pinName(pinSet));                                    // 20261102 ZJH 同上：整条跑一遍（善后排过就合成一次）
    refreshSetupBar();                                                  // 20261102 ZJH 芯片与按钮
    return true;                                                        // 20261102 ZJH 换了
}

// 20261111 ZJH 多图像源调机图第 1 件：第 2 路起——把盘上这张图换成选中那一路的调机图。写这一路图像源节点的 setupImage（走画布撤销栈：
// 与第一路 changeSetupImage 同一条路，LiveParamsCommand 一步撤销 / 重做），善后（旧结果作废、大图换新图、整条跑一遍）在 afterParamWritten 里
bool FlowEditController::pinFileAsRouteSetup(const QString& strFile, QString* pWhy) {
    const QString strAbs = QFileInfo(strFile).absoluteFilePath();       // 20261111 ZJH 绝对路径
    QString strErr;                                                     // 20261111 ZJH 读不出的原因
    const abi::FramePtr pRead = frameFromImageFile(strAbs, false, nullptr, &strErr);   // 20261111 ZJH 先读一遍：读不出的不写进配方
    if (!pRead) return failEdit(tr("换不了调机图：%1").arg(strErr), pWhy);             // 20261111 ZJH 读不出：说原因
    if (m_strStation.isEmpty()) return failEdit(tr("没有打开工位"), pWhy);              // 20261111 ZJH 没有工位：换不了
    if (imageBusy()) return failEdit(tr("图上正在框选 / 编辑掩模：先点「完成」或「取消」再换图"), pWhy);   // 20261111 ZJH 大图归图上编辑：不换底图
    if (!PermGuard::instance().can(Capability::EditParams)) return failEdit(tr("当前身份不能改参数"), pWhy);   // 20261111 ZJH 换图要写配方：要改参数权限
    // 20261111 ZJH 画布上排着的改动先进方案（同 changeSetupImage：命令按草稿名现找节点，同步可能改了名）
    if (!flushSync()) return failEdit(tr("画布上的改动没能写进方案（看顶栏上一条提示）：先处理它再换图"), pWhy);
    const QString strDraft = routeSourceOf(m_strPreviewNode);           // 20261111 ZJH 同步之后重认：选中节点所属那一路的图像源（草稿名）
    if (strDraft.isEmpty() || !m_model.flow().node(strDraft)) return failEdit(tr("这一路的图像源不在画布上：调机图换不了"), pWhy);   // 20261111 ZJH 对不上：换不了
    const QString strValue = setupValueForFile(strAbs, nullptr);        // 20261111 ZJH 写进参数的值（配方资产存相对路径，别处存绝对路径）
    // 20261111 ZJH S1：上面读好的帧直接放进这一路的缓存（换掉原来那张，每路只留一张）——写参数后的善后里 secondaryPin 命中它，不再读第二遍盘
    const vision::Flow flowRoute = m_model.effectiveFlow();             // 20261111 ZJH 草稿拓扑 + 方案现行参数
    const vision::FlowNode* pRouteNode = flowRoute.node(strDraft);      // 20261111 ZJH 这一路的图像源节点
    // 20261111 ZJH 相机路：读出来的帧盖上本节点的相机名（盘上的图没有相机名，不盖会被当成「来源不明」）、键再加相机名（同 secondaryCameraPin）
    const QString strRouteCam = (pRouteNode && isCameraRoute(flowRoute, strDraft)) ? pRouteNode->params.value(QStringLiteral("camera")).toString().trimmed() : QString();
    SecondaryPinEntry& entryRoute = m_mapSecondaryPins[strDraft];       // 20261111 ZJH 这一路的缓存条目
    if (strRouteCam.isEmpty()) {                                        // 20261111 ZJH 读盘路：老办法
        entryRoute.pFrame = stampPinFrame(pRead);                       // 20261111 ZJH 盖帧号与时刻（同 secondaryPin 读盘那一支）
        entryRoute.strKey = pinFileKey(QFileInfo(strAbs));              // 20261111 ZJH 键同 secondaryPin 的算法
    } else {                                                            // 20261111 ZJH 相机路
        auto pTagged = std::make_shared<abi::Frame>(*pRead);            // 20261111 ZJH 拷外壳（句柄引用计数，不拷像素）
        pTagged->strCamera = strRouteCam;                               // 20261111 ZJH 盖上本节点的相机名
        entryRoute.pFrame = stampPinFrame(pTagged);                     // 20261111 ZJH 盖帧号与时刻
        entryRoute.strKey = pinFileKey(QFileInfo(strAbs)) + QStringLiteral("|cam=") + strRouteCam;   // 20261111 ZJH 键同 secondaryCameraPin 的算法
    }
    entryRoute.strLatestCam.clear();                                    // 20261111 ZJH 盘上来的：不是最新帧钉的
    entryRoute.strTime.clear();                                         // 20261111 ZJH 同上
    return pushRouteSetupParam(strDraft, strValue, tr("换调机图（%1）：%2").arg(strDraft, QFileInfo(strAbs).fileName()), QFileInfo(strAbs).fileName(), pWhy);
}

// 20261111 ZJH 第 2 路起写这一路图像源的 setupImage（见头文件）：现有的可撤销写参命令，push 立刻 redo 写方案（审计、热更新），善后见 afterParamWritten
bool FlowEditController::pushRouteSetupParam(const QString& strDraft, const QString& strValue, const QString& strText, const QString& strLabel, QString* pWhy) {
    LiveParamsCommand* pCmd = makeLiveParamCommand(strDraft, QStringLiteral("setupImage"), strValue);   // 20261111 ZJH 现有的可撤销写参命令
    pCmd->setText(strText);                                             // 20261111 ZJH 撤销栈里认得出是哪一路哪一张
    m_model.pushCommand(pCmd);                                          // 20261111 ZJH push 立刻 redo：写方案（审计、热更新）；善后见 afterParamWritten
    // 20261111 ZJH 被拒或写不进：不跑、说原因
    if (!pCmd->refusedReason().isEmpty() || !pCmd->failedLines().isEmpty()) {
        refreshSetupBar();                                              // 20261111 ZJH 芯片回到原来那张
        return failEdit(pCmd->refusedReason().isEmpty() ? pCmd->failedLines().join(tr("；")) : pCmd->refusedReason(), pWhy);   // 20261111 ZJH 说原因
    }
    queuePinnedRun(strLabel);                                           // 20261111 ZJH 值没变时善后不来：整条跑一遍（善后排过就合成一次）
    refreshSetupBar();                                                  // 20261111 ZJH 芯片与按钮
    return true;                                                        // 20261111 ZJH 换了
}

// 20261102 ZJH 读这张盘上的图钉成调机图：配方资产目录下的存相对路径（另存配方按 assets/ 前缀拷走），别处的存绝对路径
bool FlowEditController::pinFileAsSetup(const QString& strFile, QString* pWhy) {
    return pinFileAsSetupFor(m_strStation, strFile, pWhy);   // 20261104 ZJH P5-4 当前工位
}

// 20261104 ZJH P5-4 同上，指定工位（见头文件）
bool FlowEditController::pinFileAsSetupFor(const QString& strStation, const QString& strFile, QString* pWhy) {
    const QString strAbs = QFileInfo(strFile).absoluteFilePath();       // 20261102 ZJH 绝对路径
    QString strErr;                                                     // 20261102 ZJH 读不出的原因
    const abi::FramePtr pRead = frameFromImageFile(strAbs, false, nullptr, &strErr);   // 20261102 ZJH 读原图（不转灰度）
    if (!pRead) return failEdit(tr("换不了调机图：%1").arg(strErr), pWhy);             // 20261102 ZJH 读不出：说原因
    PinnedImage pin;                                                    // 20261102 ZJH 要钉的这张
    const vision::StationDef* pTagDef = m_solution.station(strStation); // 20261111 ZJH 方案里的这个工位（认相机表用）
    pin.pFrame = stampPinFrame(pTagDef ? tagSetupFrameWithFirstCamera(pRead, *pTagDef) : pRead);   // 20261111 ZJH 多相机工位盖第一路相机名；再盖帧号与时刻
    pin.strFile = strAbs;                                               // 20261102 ZJH 来自这张
    // 20261107 ZJH S2：值的写法抽成 setupValueForFile（组拍也用）——配方资产里的图存 assets/… 相对路径、不翻，别处存绝对路径
    const QString strValue = setupValueForFile(strAbs, &pin.bAsset);
    if (strStation != m_strStation) {   // 20261104 ZJH P5-4 名下的位置工位：直写方案
        return changeOwnedSetupImage(strStation, pin, strValue, tr("换「%1」的调机图：%2").arg(strStation, QFileInfo(strAbs).fileName()), pWhy);
    }
    return changeSetupImage(pin, strValue, tr("换调机图：%1").arg(QFileInfo(strAbs).fileName()), pWhy);   // 20261102 ZJH 钉上、写进配方、整条跑
}

// 20261104 ZJH P5-4 是编辑器此刻那个对位工位名下的位置工位（编辑器自己的工位不算：它走画布命令）
bool FlowEditController::ownsPosition(const QString& strStation) const {
    if (m_strStation.isEmpty() || strStation.isEmpty() || strStation == m_strStation) return false;   // 20261104 ZJH 没开工位 / 就是它自己
    const vision::StationDef* pDef = std::as_const(m_solution).station(strStation);                    // 20261104 ZJH 方案里的那个工位
    return pDef && vision::assemblyOwnerOf(*pDef) == m_strStation;                                     // 20261104 ZJH 归属对得上
}

// 20261104 ZJH P5-4 名下位置工位换调机图（见头文件）。不在画布上：不排整条跑（主干不取图），不摆大图
bool FlowEditController::changeOwnedSetupImage(const QString& strStation, const PinnedImage& pinNew, const QString& strValue, const QString& strText, QString* pWhy) {
    if (!ownsPosition(strStation)) {   // 20261104 ZJH 防御：调用方已核过
        return failEdit(tr("「%1」不是编辑器此刻那个对位工位「%2」名下的位置工位：调机图换不了").arg(strStation, m_strStation), pWhy);
    }
    if (!PermGuard::instance().can(Capability::EditParams)) return failEdit(tr("当前身份不能改参数"), pWhy);   // 20261104 ZJH 换图要写配方：要改参数权限
    const vision::StationDef* pDef = m_solution.station(strStation);    // 20261104 ZJH 方案里的位置工位
    const QString strSrc = pDef ? primarySourceNode(*pDef) : QString(); // 20261104 ZJH 认定来源的图像源
    const vision::FlowNode* pSrcNode = strSrc.isEmpty() ? nullptr : pDef->flow.node(strSrc);   // 20261104 ZJH 它的节点
    if (!pSrcNode) return failEdit(tr("位置工位「%1」没有图像源：没有调机图可换").arg(strStation), pWhy);   // 20261104 ZJH 换不了
    const QString strOld = pSrcNode->params.value(QStringLiteral("setupImage")).toString();   // 20261104 ZJH 撤销要放回的值
    if (strOld == strValue) {                                           // 20261104 ZJH 评审 L6：值没变——只换钉着的那张，不写方案（不记审计、不让方案与撤销栈对不上）
        PinnedImage pinSame = pinNew;                                   // 20261104 ZJH 要钉的这张
        pinSame.strSourceSig = setupSourceSig(*pDef);                   // 20261104 ZJH 签名照此刻
        m_mapPinned.insert(strStation, pinSame);                        // 20261104 ZJH 钉上
        emit setupImageChangedFor(strStation);                          // 20261104 ZJH 宿主刷
        return true;                                                    // 20261104 ZJH 换了（参数原样）
    }
    const bool bHadOld = m_mapPinned.contains(strStation);              // 20261104 ZJH 原来钉没钉过（写不进去时还原）
    const PinnedImage pinOld = m_mapPinned.value(strStation);           // 20261104 ZJH 原来那张
    PinnedImage pinSet = pinNew;                                        // 20261104 ZJH 要钉的这张
    pinSet.strSourceSig = setupSourceSig(*pDef, &strValue);             // 20261104 ZJH 签名按写进去之后算（下回 ensurePinned 对得上，不重读）
    m_mapPinned.insert(strStation, pinSet);                             // 20261104 ZJH 先钉上
    QString strErr;                                                     // 20261104 ZJH 写不进去的原因
    if (!m_solution.setParam(strStation, strSrc, QStringLiteral("setupImage"), strValue, m_registry, &strErr)) {   // 20261104 ZJH 校验 / 置脏 / 审计
        if (bHadOld) m_mapPinned.insert(strStation, pinOld);            // 20261104 ZJH 原来有：放回
        else m_mapPinned.remove(strStation);                            // 20261104 ZJH 原来没有：拿掉
        return failEdit(tr("调机图没写进方案：%1").arg(strErr), pWhy);  // 20261104 ZJH 说原因
    }
    // 20261107 ZJH 签名按写进去之后的方案重算（同组拍 changeOwnedSetupImages）：setParam 会把没写的键按声明补上缺省值（如 source 缺键 → camera），
    // 写前算的对不上，下回 setupFrameOf 就按盘上资产重读一次、芯片上的「相机 时刻」变成文件名
    if (const vision::StationDef* pNow = m_solution.station(strStation)) m_mapPinned[strStation].strSourceSig = setupSourceSig(*pNow);
    // 20261104 ZJH 接了会话撤销栈、值真变了：记一步（编辑器活得比栈久——都在组合根栈上；防御起见按 QPointer 认）
    if (m_pUndoSession && strOld != strValue) {
        const QPointer<FlowEditController> pSelf(this);                 // 20261104 ZJH 编辑器
        m_pUndoSession->recordAction(strText,
                                     [pSelf, strStation, strSrc, strOld](QString* pW) {     // 20261104 ZJH 撤销：放回原来的值
                                         return pSelf && pSelf->writeOwnedSetupParam(strStation, strSrc, strOld, pW);
                                     },
                                     [pSelf, strStation, strSrc, strValue](QString* pW) {   // 20261104 ZJH 重做：再写这张
                                         return pSelf && pSelf->writeOwnedSetupParam(strStation, strSrc, strValue, pW);
                                     });
    }
    emit setupImageChangedFor(strStation);                              // 20261104 ZJH 宿主刷卡上的图、开着的模板页
    return true;                                                        // 20261104 ZJH 换了
}

// 20261104 ZJH P5-4 撤销 / 重做那一步：写参数（钉着的那张不用手动丢：ensurePinned 按来源签名比，参数一变就按参数里记的重定——读盘那张）
bool FlowEditController::writeOwnedSetupParam(const QString& strStation, const QString& strSrcNode, const QString& strValue, QString* pWhy) {
    QString strErr;                                                     // 20261104 ZJH 写不进去的原因
    if (!m_solution.setParam(strStation, strSrcNode, QStringLiteral("setupImage"), strValue, m_registry, &strErr)) {   // 20261104 ZJH 工位 / 节点没了之类
        if (pWhy) *pWhy = strErr;                                       // 20261104 ZJH 交回原因（会话栈据此作废这一步）
        return false;                                                   // 20261104 ZJH 没写成
    }
    emit setupImageChangedFor(strStation);                              // 20261104 ZJH 宿主刷
    return true;                                                        // 20261104 ZJH 写成
}

// 20261104 ZJH P5-5 名下位置工位的图像来源（见头文件）
bool FlowEditController::positionImageSource(const QString& strStation, QString* pSource, QString* pPath) const {
    const vision::StationDef* pDef = m_solution.station(strStation);    // 20261104 ZJH 方案里的位置工位
    const QString strSrc = pDef ? primarySourceNode(*pDef) : QString(); // 20261104 ZJH 认定来源的图像源
    const vision::FlowNode* pNode = strSrc.isEmpty() ? nullptr : pDef->flow.node(strSrc);   // 20261104 ZJH 它的节点
    if (!pNode) return false;                                           // 20261104 ZJH 没有图像源
    const QString strKey = pNode->params.value(QStringLiteral("source")).toString();   // 20261104 ZJH 来源键（缺键 = 相机）
    // 20261104 ZJH 同 frameSourceOf：只有 file / folder 不读相机，别的（缺键、拼错的）都当相机
    if (pSource) *pSource = (strKey == QLatin1String("file") || strKey == QLatin1String("folder")) ? strKey : QStringLiteral("camera");
    if (pPath) *pPath = pNode->params.value(QStringLiteral("imageFile")).toString();   // 20261104 ZJH 路径原文（${VAR} 不展开）
    return true;                                                        // 20261104 ZJH 读到了
}

// 20261104 ZJH P5-5 改名下位置工位的图像来源（见头文件）
bool FlowEditController::setPositionImageSource(const QString& strStation, const QString& strSource, const QString& strPath, QString* pWhy) {
    if (!ownsPosition(strStation)) {                                    // 20261104 ZJH 只认编辑器此刻那个对位工位名下的
        return failEdit(tr("「%1」不是编辑器此刻那个对位工位「%2」名下的位置工位：图像来源改不了").arg(strStation, m_strStation), pWhy);
    }
    if (!PermGuard::instance().can(Capability::EditParams)) return failEdit(tr("当前身份不能改参数"), pWhy);   // 20261104 ZJH 写配方：要改参数权限
    // 20261104 ZJH 只认图像源声明的三个值（拼错的会被 frameSourceOf 当相机，悄悄换了来源）
    if (strSource != QLatin1String("camera") && strSource != QLatin1String("folder") && strSource != QLatin1String("file")) {
        return failEdit(tr("图像来源只能是相机 / 图片文件夹 / 单张图片"), pWhy);
    }
    const bool bDisk = strSource != QLatin1String("camera");            // 20261104 ZJH 读盘来源
    if (bDisk && strPath.trimmed().isEmpty()) return failEdit(tr("选了图片文件夹 / 单张图片，还没选路径"), pWhy);   // 20261104 ZJH 没路径不写
    const vision::StationDef* pDef = m_solution.station(strStation);    // 20261104 ZJH 方案里的位置工位
    const QString strSrc = pDef ? primarySourceNode(*pDef) : QString(); // 20261104 ZJH 认定来源的图像源
    const vision::FlowNode* pNode = strSrc.isEmpty() ? nullptr : pDef->flow.node(strSrc);   // 20261104 ZJH 它的节点
    if (!pNode) return failEdit(tr("位置工位「%1」没有图像源：图像来源改不了").arg(strStation), pWhy);
    QString strOldSource;                                               // 20261104 ZJH 规整过的原来源（缺键 / 拼错 = 相机，同 frameSourceOf）
    positionImageSource(strStation, &strOldSource, nullptr);
    // 20261104 ZJH 撤销要放回的三个键（来源按规整过的写回：缺键的写空串过不了枚举校验；imageFile / setupImage 空 = 没设，与缺省同义）
    const QVariantMap mapOld{{QStringLiteral("source"), strOldSource},
                             {QStringLiteral("imageFile"), pNode->params.value(QStringLiteral("imageFile")).toString()},
                             {QStringLiteral("setupImage"), pNode->params.value(QStringLiteral("setupImage")).toString()}};
    // 20261104 ZJH 要写的：相机来源只改来源、路径原样留着（同 Solution::useCameraSource：改回读盘时还用得上）；调机图一律清掉（按新来源重定）
    QVariantMap mapNew{{QStringLiteral("source"), strSource}, {QStringLiteral("setupImage"), QString()}};
    mapNew.insert(QStringLiteral("imageFile"), bDisk ? strPath.trimmed() : mapOld.value(QStringLiteral("imageFile")));
    if (strOldSource == strSource && mapOld.value(QStringLiteral("imageFile")) == mapNew.value(QStringLiteral("imageFile"))) return true;   // 20261104 ZJH 没变：不写
    if (!writePositionSource(strStation, strSrc, mapNew, pWhy)) return false;   // 20261104 ZJH 写不进去：原因已写
    if (m_pUndoSession) {                                               // 20261104 ZJH 接了会话撤销栈：记一步（按 QPointer 认编辑器，同 changeOwnedSetupImage）
        const QPointer<FlowEditController> pSelf(this);                 // 20261104 ZJH 编辑器
        const QString strText = strSource == QLatin1String("camera") ? tr("「%1」改成从相机取图").arg(strStation)
                                : strSource == QLatin1String("folder") ? tr("「%1」改成读图片文件夹").arg(strStation)
                                                                       : tr("「%1」改成读单张图片").arg(strStation);   // 20261104 ZJH 撤销菜单上那一句
        m_pUndoSession->recordAction(strText,
                                     [pSelf, strStation, strSrc, mapOld](QString* pW) {   // 20261104 ZJH 撤销：三个键放回
                                         return pSelf && pSelf->writePositionSource(strStation, strSrc, mapOld, pW);
                                     },
                                     [pSelf, strStation, strSrc, mapNew](QString* pW) {   // 20261104 ZJH 重做：再写一遍
                                         return pSelf && pSelf->writePositionSource(strStation, strSrc, mapNew, pW);
                                     });
    }
    return true;                                                        // 20261104 ZJH 改了
}

// 20261109 ZJH 对位 Mark 工具链：加一个工具（见头文件）
bool FlowEditController::markChainAdd(const QString& strStation, const QString& strMark, const QString& strKindKey, QString* pNew, QString* pWhy) {
    assembly::AsmChainKind kind;   // 20261109 ZJH 菜单那一项
    if (!assembly::asmMarkChainKind(strKindKey, &kind)) return failEdit(tr("Mark 工具链加不了「%1」这种工具").arg(strKindKey), pWhy);
    QString strNew;                // 20261109 ZJH 新工具的名字
    const bool bOk = editMarkChain(strStation, tr("「%1」Mark 工具链加了 %2").arg(strStation, kind.strBase),
                                   [&](vision::Flow* pFlow, QString* pErr) {
                                       const vision::FlowNode* pMark = pFlow->node(strMark);   // 20261109 ZJH 链头（取它的类型定取数缺省）
                                       return assembly::asmMarkChainAdd(pFlow, strMark, pMark ? pMark->strType : QString(), kind, &strNew, pErr);
                                   },
                                   pWhy);
    if (bOk && pNew) *pNew = strNew;   // 20261109 ZJH 交回新名字（宿主当场把模板页开到它上面）
    return bOk;
}

// 20261109 ZJH 对位 Mark 工具链：删一个工具（见头文件）
bool FlowEditController::markChainRemove(const QString& strStation, const QString& strMark, const QString& strNode, QString* pWhy) {
    return editMarkChain(strStation, tr("「%1」Mark 工具链删了 %2").arg(strStation, strNode),
                         [&](vision::Flow* pFlow, QString* pErr) {
                             const vision::FlowNode* pMark = pFlow->node(strMark);
                             return assembly::asmMarkChainRemove(pFlow, strMark, pMark ? pMark->strType : QString(), strNode, pErr);
                         },
                         pWhy);
}

// 20261109 ZJH 对位 Mark 工具链：设取数（见头文件）
bool FlowEditController::markChainSetPick(const QString& strStation, const QString& strMark, const abi::ParamSet& psRefs, QString* pWhy) {
    return editMarkChain(strStation, tr("「%1」改 Mark 取数").arg(strStation),
                         [&](vision::Flow* pFlow, QString* pErr) { return assembly::asmMarkChainSetPick(pFlow, strMark, psRefs, pErr); }, pWhy);
}

// 20261109 ZJH 对位 Mark 工具链：设链上的几何运算（见头文件）
bool FlowEditController::markChainSetGeo(const QString& strStation, const QString& strMark, const QString& strNode, const QString& strA, const QString& strB,
                                         const QString& strMeasure, QString* pWhy) {
    return editMarkChain(strStation, tr("「%1」改 %2").arg(strStation, strNode),
                         [&](vision::Flow* pFlow, QString* pErr) { return assembly::asmMarkChainSetGeo(pFlow, strMark, strNode, strA, strB, strMeasure, pErr); },
                         pWhy);
}

// 20261109 ZJH Mark 工具链四个操作共用（见头文件）
bool FlowEditController::editMarkChain(const QString& strStation, const QString& strText, const std::function<bool(vision::Flow*, QString*)>& fnEdit, QString* pWhy) {
    if (!ownsPosition(strStation)) {   // 20261109 ZJH 只认编辑器此刻那个对位工位名下的
        return failEdit(tr("「%1」不是编辑器此刻那个对位工位「%2」名下的位置工位：Mark 工具链改不了").arg(strStation, m_strStation), pWhy);
    }
    if (!PermGuard::instance().can(Capability::EditFlow)) return failEdit(tr("当前身份不能改流程"), pWhy);   // 20261109 ZJH 链是流程结构（方案级）
    const vision::StationDef* pDef = std::as_const(m_solution).station(strStation);   // 20261109 ZJH 方案里的位置工位
    if (!pDef) return failEdit(tr("方案里没有工位「%1」").arg(strStation), pWhy);
    const vision::Flow flowBefore = pDef->flow;   // 20261109 ZJH 改前（撤销换回它）
    vision::Flow flowAfter = flowBefore;          // 20261109 ZJH 在副本上改
    QString strErr;                               // 20261109 ZJH 改不了的原因
    if (!fnEdit(&flowAfter, &strErr)) return failEdit(strErr, pWhy);
    if (flowAfter.toJson() == flowBefore.toJson()) return true;   // 20261109 ZJH 没变：不写、不记
    if (!writePositionFlow(strStation, flowAfter, pWhy)) return false;   // 20261109 ZJH 写不进去：原因已写，方案原样
    if (m_pUndoSession) {                         // 20261109 ZJH 接了会话撤销栈：记一步（按 QPointer 认编辑器，同 setPositionImageSource）
        const QPointer<FlowEditController> pSelf(this);
        // 20261109 ZJH 评审次要 11：撤 / 重做是整份流程换回 / 换上——此刻的流程得正是这一步留下的样子（别处没进撤销栈的改动，例如挂卡槽，
        // 不能被旧快照冲掉）；对不上就拒、说清楚
        const auto fnSwap = [pSelf, strStation](const vision::Flow& flowExpect, const vision::Flow& flowTo, QString* pW) {
            if (!pSelf) return false;
            const vision::StationDef* pNow = std::as_const(pSelf->m_solution).station(strStation);
            if (!pNow || pNow->flow.toJson() != flowExpect.toJson()) {
                if (pW) *pW = tr("「%1」的流程在这一步之后又被别处改过：Mark 工具链这一步撤不回 / 重做不了").arg(strStation);
                return false;
            }
            return pSelf->writePositionFlow(strStation, flowTo, pW);
        };
        m_pUndoSession->recordAction(strText,
                                     [fnSwap, flowBefore, flowAfter](QString* pW) { return fnSwap(flowAfter, flowBefore, pW); },
                                     [fnSwap, flowBefore, flowAfter](QString* pW) { return fnSwap(flowBefore, flowAfter, pW); });
    }
    return true;                                  // 20261109 ZJH 改了
}

// 20261109 ZJH 整段换进方案（见头文件）
bool FlowEditController::writePositionFlow(const QString& strStation, const vision::Flow& flow, QString* pWhy) {
    QString strErr;   // 20261109 ZJH 换不进去的原因
    // 20261109 ZJH replaceFlow：结构与类型校验、审计（逐项差异）、置脏、回调；失败方案不动
    if (!m_solution.replaceFlow(strStation, flow, m_registry, &strErr)) return failEdit(tr("Mark 工具链没写进方案：%1").arg(strErr), pWhy);
    // 20261109 ZJH 结构变了要重装运行才生效：同改流程欠一次——产线在跑停手 1.5 s 跟上，停着等「启动」时先重装
    m_bRebuildPending = true;
    scheduleRuntimeFollow();
    emit markChainChangedFor(strStation);   // 20261109 ZJH 宿主刷工具链条、卡片、模板页清单
    return true;
}

// 20261104 ZJH P5-5 整批写图像源的几个键（见头文件）
bool FlowEditController::writePositionSource(const QString& strStation, const QString& strSrcNode, const QVariantMap& values, QString* pWhy) {
    QString strErr;                                                     // 20261104 ZJH 写不进去的原因
    // 20261104 ZJH 一批写（一个不过一个字不写）：校验 / 置脏 / 审计 / 热更新
    if (!m_solution.setParams(strStation, strSrcNode, values, m_registry, &strErr)) return failEdit(tr("图像来源没写进方案：%1").arg(strErr), pWhy);
    m_mapPinned.remove(strStation);                                     // 20261104 ZJH 钉着的那张作废（来源签名也变了，这里只是不留旧帧）
    // 20261104 ZJH 换来源要重装运行才生效（相机工位 ⇄ 节拍器工位）：同改流程欠一次——产线在跑停手 1.5 s 跟上，停着等「启动」时先重装
    m_bRebuildPending = true;
    scheduleRuntimeFollow();
    emit setupImageChangedFor(strStation);                              // 20261104 ZJH 宿主刷卡上的图、来源下拉与开着的模板页
    return true;                                                        // 20261104 ZJH 写成
}

// 20261104 ZJH P5-5 读盘来源的「拍」（见头文件）
bool FlowEditController::grabDiskSourceFor(const QString& strStation, QString* pMsg) {
    if (strStation.isEmpty() || (strStation != m_strStation && !ownsPosition(strStation))) {   // 20261104 ZJH 同 pinSetupFrameFor 只认这两种
        return failEdit(tr("「%1」不是编辑器此刻那个对位工位「%2」名下的位置工位：调机图换不了").arg(strStation, m_strStation), pMsg);
    }
    QString strSource;                                                  // 20261104 ZJH 此刻的来源
    QString strPath;                                                    // 20261104 ZJH 路径原文
    if (!positionImageSource(strStation, &strSource, &strPath)) return failEdit(tr("「%1」没有图像源").arg(strStation), pMsg);
    if (strSource == QLatin1String("camera")) return failEdit(tr("「%1」从相机取图：不是读盘来源").arg(strStation), pMsg);   // 20261104 ZJH 防御：调用方先分流
    const QString strAbs = abi::expandEnv(strPath).trimmed();          // 20261104 ZJH 展开后的路径
    if (strSource == QLatin1String("file")) {                           // 20261104 ZJH 单张图片：重读那一张（盘上换了图也跟上）
        if (!QFileInfo(strAbs).isFile()) return failEdit(tr("「%1」的图片不在了：%2").arg(strStation, strAbs), pMsg);   // 20261104 ZJH 文件没了
        m_mapPinned.remove(strStation);                                 // 20261104 ZJH 丢掉缓存，下面按盘上重读
        const PinnedImage pin = ensurePinned(strStation);               // 20261104 ZJH 按图像源重定（单张 = 它自己）
        if (!pin.pFrame) return failEdit(pin.strProblem.isEmpty() ? tr("「%1」的图片读不出来：%2").arg(strStation, strAbs) : pin.strProblem, pMsg);
        emit setupImageChangedFor(strStation);                          // 20261104 ZJH 宿主刷
        // 20261104 ZJH 评审 L6：说的是真钉上的那张（从文件打开另钉过一张时，调机图记的不是图像源那张）
        if (pMsg) *pMsg = tr("「%1」读的是单张图片：%2").arg(strStation, QFileInfo(pin.strFile.isEmpty() ? strAbs : pin.strFile).fileName());
        return true;                                                    // 20261104 ZJH 重读了
    }
    // 20261104 ZJH 图片文件夹：从此刻的调机图往后一张（还没定过 / 不在这个目录里：从第一张起，steppedImageFile 的规则）
    // 20261107 ZJH S2：挑下一张抽成 nextFolderImage（组拍只让第一个挑、钉给全组）
    QString strNext;                                                    // 20261107 ZJH 下一张 / 第一张
    int nIndex = 0;                                                     // 20261107 ZJH 第几张（1 起）
    int nCount = 0;                                                     // 20261107 ZJH 共几张
    if (!nextFolderImage(strStation, strAbs, &strNext, &nIndex, &nCount, pMsg)) return false;   // 20261107 ZJH 目录里没图：原因已写
    QString strWhy;                                                     // 20261104 ZJH 钉不上的原因
    if (!pinSetupImageFile(strStation, strNext, &strWhy)) return failEdit(strWhy, pMsg);   // 20261104 ZJH 钉成调机图（写 setupImage、记一步撤销）
    if (pMsg) *pMsg = tr("「%1」换到文件夹里的 %2（第 %3 / %4 张）").arg(strStation, QFileInfo(strNext).fileName()).arg(nIndex).arg(nCount);
    return true;                                                        // 20261104 ZJH 换了
}

// 20261107 ZJH S2 图片文件夹的下一张（见头文件；原来写在 grabDiskSourceFor 里）
bool FlowEditController::nextFolderImage(const QString& strStation, const QString& strAbs, QString* pNext, int* pIndex, int* pCount, QString* pWhy) {
    const PinnedImage pinNow = ensurePinned(strStation);                // 20261104 ZJH 此刻的调机图
    const QStringList lstImgs = sourceFolderImages(QFileInfo(strAbs).isFile() ? QFileInfo(strAbs).absolutePath() : strAbs);   // 20261104 ZJH 目录里的图（给的是文件取它的目录，同图像源工具）
    if (lstImgs.isEmpty()) return failEdit(tr("「%1」的图片文件夹里没有图（png / bmp / jpg / tif）：%2").arg(strStation, strAbs), pWhy);
    const bool bInDir = !pinNow.strFile.isEmpty() && !pinNow.bAsset && lstImgs.contains(QFileInfo(pinNow.strFile).absoluteFilePath());   // 20261104 ZJH 此刻那张在这个目录里
    const QString strNext = bInDir ? steppedImageFile(pinNow.strFile, 1) : lstImgs.first();   // 20261104 ZJH 下一张 / 第一张
    if (pNext) *pNext = strNext;                                        // 20261107 ZJH 交回下一张
    if (pIndex) *pIndex = static_cast<int>(lstImgs.indexOf(QFileInfo(strNext).absoluteFilePath())) + 1;   // 20261107 ZJH 第几张（1 起）
    if (pCount) *pCount = static_cast<int>(lstImgs.size());             // 20261107 ZJH 共几张
    return true;                                                        // 20261107 ZJH 挑到了
}

// 20261107 ZJH S2 盘上一张图写进 setupImage 的值（见头文件；原来写在 pinFileAsSetupFor 里）
QString FlowEditController::setupValueForFile(const QString& strAbs, bool* pbAsset) const {
    if (pbAsset) *pbAsset = false;                                      // 20261107 ZJH 缺省不是配方资产
    const QString strRecipes = QDir(foundation::Paths::recipes()).absolutePath() + QLatin1Char('/');   // 20261102 ZJH 配方目录
    // 20261102 ZJH 挑的就是配方资产里的图：存 assets/… 相对路径（同 abi::resolveRecipePath 口径），也不翻（资产目录里还有参考图）
    if (strAbs.startsWith(strRecipes + QStringLiteral("assets/"), Qt::CaseInsensitive)) {
        if (pbAsset) *pbAsset = true;                                   // 20261102 ZJH 配方资产
        return strAbs.mid(strRecipes.size());                           // 20261102 ZJH 去掉配方目录前缀
    }
    return strAbs;                                                      // 20261102 ZJH 写进参数的值：缺省绝对路径
}

// 20261107 ZJH S2 读盘来源的组拍（见头文件）：第一个换图 / 重读，换到的那张钉给其余的，一步撤销
bool FlowEditController::grabDiskSourceForGroup(const QStringList& lstStations, QString* pMsg) {
    if (lstStations.size() <= 1) return grabDiskSourceFor(lstStations.value(0), pMsg);   // 20261107 ZJH 只一个：原来那条路（行为不变）
    // 20261107 ZJH 组里每个都得是名下的位置工位（同 grabDiskSourceFor 的口径）；一个不是整组不动
    for (const QString& strSt : lstStations) {
        if (!ownsPosition(strSt)) return failEdit(tr("「%1」不是编辑器此刻那个对位工位「%2」名下的位置工位：调机图换不了").arg(strSt, m_strStation), pMsg);
    }
    const QString strFirst = lstStations.first();                       // 20261107 ZJH 组里第一个：只让它换图 / 重读
    QString strSource;                                                  // 20261107 ZJH 它此刻的来源
    QString strPath;                                                    // 20261107 ZJH 路径原文
    if (!positionImageSource(strFirst, &strSource, &strPath)) return failEdit(tr("「%1」没有图像源").arg(strFirst), pMsg);
    if (strSource == QLatin1String("camera")) return failEdit(tr("「%1」从相机取图：不是读盘来源").arg(strFirst), pMsg);   // 20261107 ZJH 防御：调用方先分流
    const QString strAbs = abi::expandEnv(strPath).trimmed();          // 20261107 ZJH 展开后的路径
    QStringList lstPin;                                                 // 20261107 ZJH 要钉那张图的工位
    QString strFile;                                                    // 20261107 ZJH 换到的那张（绝对路径）
    abi::FramePtr pShared;                                              // 20261107 ZJH 钉给全组的那一帧（读一次、共用）
    QString strSay;                                                     // 20261107 ZJH 结果那句里「换到了哪张」
    if (strSource == QLatin1String("file")) {                           // 20261107 ZJH 单张图片：第一个重读（同 grabDiskSourceFor），读到的那张钉给其余的
        if (!QFileInfo(strAbs).isFile()) return failEdit(tr("「%1」的图片不在了：%2").arg(strFirst, strAbs), pMsg);   // 20261107 ZJH 文件没了
        m_mapPinned.remove(strFirst);                                   // 20261107 ZJH 丢掉缓存，下面按盘上重读
        const PinnedImage pin = ensurePinned(strFirst);                 // 20261107 ZJH 按图像源重定（单张 = 它自己）
        if (!pin.pFrame) return failEdit(pin.strProblem.isEmpty() ? tr("「%1」的图片读不出来：%2").arg(strFirst, strAbs) : pin.strProblem, pMsg);
        emit setupImageChangedFor(strFirst);                            // 20261107 ZJH 宿主刷第一个
        strFile = pin.strFile.isEmpty() ? strAbs : pin.strFile;         // 20261107 ZJH 真钉上的那张（评审 L6 同口径）
        pShared = pin.pFrame;                                           // 20261107 ZJH 其余的钉同一帧
        lstPin = lstStations.mid(1);                                    // 20261107 ZJH 第一个已重读过
        strSay = tr("读的是单张图片 %1").arg(QFileInfo(strFile).fileName());
    } else {                                                            // 20261107 ZJH 图片文件夹：只让第一个挑下一张，钉给全组
        int nIndex = 0;                                                 // 20261107 ZJH 第几张
        int nCount = 0;                                                 // 20261107 ZJH 共几张
        if (!nextFolderImage(strFirst, strAbs, &strFile, &nIndex, &nCount, pMsg)) return false;   // 20261107 ZJH 目录里没图：原因已写
        lstPin = lstStations;                                           // 20261107 ZJH 全组都钉这张
        strSay = tr("换到文件夹里的 %1（第 %2 / %3 张）").arg(QFileInfo(strFile).fileName()).arg(nIndex).arg(nCount);
    }
    if (!pShared) {                                                     // 20261107 ZJH 文件夹那一支：读一次
        QString strErr;                                                 // 20261107 ZJH 读不出的原因
        const abi::FramePtr pRead = frameFromImageFile(strFile, false, nullptr, &strErr);   // 20261107 ZJH 读原图（不转灰度）
        if (!pRead) return failEdit(tr("换不了调机图：%1").arg(strErr), pMsg);
        pShared = stampPinFrame(pRead);                                 // 20261107 ZJH 盖帧号与时刻（全组共用这一帧）
    }
    bool bAsset = false;                                                // 20261107 ZJH 是不是配方资产里的图
    const QString strValue = setupValueForFile(strFile, &bAsset);       // 20261107 ZJH 写进参数的值
    QVector<PinnedImage> vecPins;                                       // 20261107 ZJH 各工位要钉的
    QStringList lstValues;                                              // 20261107 ZJH 各工位要写的值
    for (qsizetype i = 0; i < lstPin.size(); ++i) {                     // 20261107 ZJH 逐个：同一帧、同一个值
        PinnedImage pin;                                                // 20261107 ZJH 这一个要钉的
        pin.pFrame = pShared;                                           // 20261107 ZJH 同一帧
        pin.strFile = strFile;                                          // 20261107 ZJH 来自这张
        pin.bAsset = bAsset;                                            // 20261107 ZJH 配方资产不翻
        vecPins << pin;                                                 // 20261107 ZJH 收下这一个要钉的
        lstValues << strValue;                                          // 20261107 ZJH 与它要写的值
    }
    // 20261107 ZJH 钉给要钉的那几个（组至少两个：单张图片时是第一个以外的、文件夹时是全组），一步撤销
    const QString strText = tr("同一拍的 %1 换调机图：%2").arg(lstStations.join(tr("、")), QFileInfo(strFile).fileName());   // 20261107 ZJH 撤销栈里的说法
    if (!changeOwnedSetupImages(lstPin, vecPins, lstValues, strText, pMsg)) return false;   // 20261107 ZJH 钉不上：整组退回、原因已写
    if (pMsg) *pMsg = tr("「%1」等 %2 个位置同一拍：%3").arg(strFirst).arg(lstStations.size()).arg(strSay);   // 20261107 ZJH 说结果
    return true;                                                        // 20261107 ZJH 换了
}

// 20261107 ZJH S2 一组名下位置工位各钉各写、一步撤销（见头文件）
bool FlowEditController::changeOwnedSetupImages(const QStringList& lstStations, const QVector<PinnedImage>& vecPins, const QStringList& lstValues, const QString& strText, QString* pWhy) {
    if (lstStations.size() != vecPins.size() || lstStations.size() != lstValues.size()) return failEdit(tr("同一拍的工位与要钉的图对不上"), pWhy);   // 20261107 ZJH 防御
    if (!PermGuard::instance().can(Capability::EditParams)) return failEdit(tr("当前身份不能改参数"), pWhy);   // 20261107 ZJH 换图要写配方：要改参数权限
    // 20261107 ZJH 一个工位的这一笔：撤销 / 重做要的（工位、图像源、原值、新值）与退回要的（原来钉没钉、钉的那张）
    struct OwnedWrite {
        QString strSt;            // 20261107 ZJH 位置工位
        QString strSrc;           // 20261107 ZJH 认定来源的图像源
        QString strOld;           // 20261107 ZJH 原值
        QString strNew;           // 20261107 ZJH 新值
        bool bHadOld = false;     // 20261107 ZJH 原来钉没钉过
        PinnedImage pinOld;       // 20261107 ZJH 原来钉的那张
    };
    QVector<OwnedWrite> vecAll;                                         // 20261107 ZJH 全组
    // 20261107 ZJH 先全核一遍：不是名下的 / 没有图像源的，整组一个都不动
    for (qsizetype i = 0; i < lstStations.size(); ++i) {
        const QString& strSt = lstStations.at(i);                       // 20261107 ZJH 这一个
        if (!ownsPosition(strSt)) return failEdit(tr("「%1」不是编辑器此刻那个对位工位「%2」名下的位置工位：调机图换不了").arg(strSt, m_strStation), pWhy);
        const vision::StationDef* pDef = m_solution.station(strSt);     // 20261107 ZJH 方案里的位置工位
        const QString strSrc = pDef ? primarySourceNode(*pDef) : QString();   // 20261107 ZJH 认定来源的图像源
        const vision::FlowNode* pSrcNode = strSrc.isEmpty() ? nullptr : pDef->flow.node(strSrc);   // 20261107 ZJH 它的节点
        if (!pSrcNode) return failEdit(tr("位置工位「%1」没有图像源：没有调机图可换").arg(strSt), pWhy);
        OwnedWrite w;                                                   // 20261107 ZJH 记下这一笔
        w.strSt = strSt;                                                // 20261107 ZJH 位置工位
        w.strSrc = strSrc;                                              // 20261107 ZJH 图像源
        w.strOld = pSrcNode->params.value(QStringLiteral("setupImage")).toString();   // 20261107 ZJH 撤销要放回的值
        w.strNew = lstValues.at(i);                                     // 20261107 ZJH 新值
        w.bHadOld = m_mapPinned.contains(strSt);                        // 20261107 ZJH 原来钉没钉过（退回用）
        w.pinOld = m_mapPinned.value(strSt);                            // 20261107 ZJH 原来钉的那张（退回用）
        vecAll << w;                                                    // 20261107 ZJH 收下这一笔
    }
    // 20261107 ZJH 再逐个钉上、写方案；一个写不进：这一个与之前的全退回（已写的放回原值、钉着的放回原来那张）
    for (qsizetype i = 0; i < vecAll.size(); ++i) {
        const OwnedWrite& w = vecAll.at(i);                             // 20261107 ZJH 这一笔
        const vision::StationDef* pDef = m_solution.station(w.strSt);   // 20261107 ZJH 方案里的位置工位（上面核过）
        PinnedImage pinSet = vecPins.at(i);                             // 20261107 ZJH 要钉的这张
        // 20261107 ZJH 签名按写进去之后算（值没变照此刻算，同 changeOwnedSetupImage 评审 L6）：下回 ensurePinned 对得上、不重读
        pinSet.strSourceSig = w.strOld == w.strNew ? setupSourceSig(*pDef) : setupSourceSig(*pDef, &w.strNew);
        m_mapPinned.insert(w.strSt, pinSet);                            // 20261107 ZJH 先钉上
        if (w.strOld == w.strNew) continue;                             // 20261107 ZJH 值没变：只换钉着的那张，不写方案（不记审计、不让方案与撤销栈对不上）
        QString strErr;                                                 // 20261107 ZJH 写不进去的原因
        if (m_solution.setParam(w.strSt, w.strSrc, QStringLiteral("setupImage"), w.strNew, m_registry, &strErr)) {   // 20261107 ZJH 写成
            // 20261107 ZJH 签名按写进去之后的方案重算：setParam 会把没写的键按声明补上缺省值（如 source 缺键 → camera），写前算的对不上、
            // 下回 setupFrameOf 就按盘上重读——组里几个钉的就不再是同一帧
            if (const vision::StationDef* pNow = m_solution.station(w.strSt)) m_mapPinned[w.strSt].strSourceSig = setupSourceSig(*pNow);
            continue;                                                   // 20261107 ZJH 下一个
        }
        for (qsizetype k = i; k >= 0; --k) {                            // 20261107 ZJH 写不进：倒着退回
            const OwnedWrite& b = vecAll.at(k);                         // 20261107 ZJH 要退回的那一笔
            if (k < i && b.strOld != b.strNew) {                        // 20261107 ZJH 之前写成的：放回原值
                QString strIgnore;                                      // 20261107 ZJH 放回不成也只能尽力
                m_solution.setParam(b.strSt, b.strSrc, QStringLiteral("setupImage"), b.strOld, m_registry, &strIgnore);
            }
            if (b.bHadOld) m_mapPinned.insert(b.strSt, b.pinOld);       // 20261107 ZJH 原来有：放回
            else m_mapPinned.remove(b.strSt);                           // 20261107 ZJH 原来没有：拿掉
        }
        return failEdit(tr("「%1」的调机图没写进方案：%2（同一拍的都没换）").arg(w.strSt, strErr), pWhy);
    }
    // 20261107 ZJH 值真变了的那几笔合成一步撤销（撤销倒着放回原值、重做顺着再写；编辑器按 QPointer 认，同 changeOwnedSetupImage）
    struct UndoWrite {
        QString strSt;    // 20261107 ZJH 位置工位
        QString strSrc;   // 20261107 ZJH 图像源
        QString strOld;   // 20261107 ZJH 原值
        QString strNew;   // 20261107 ZJH 新值
    };
    QVector<UndoWrite> vecChanged;                                      // 20261107 ZJH 真变了的
    for (const OwnedWrite& w : vecAll) {
        if (w.strOld != w.strNew) vecChanged << UndoWrite{w.strSt, w.strSrc, w.strOld, w.strNew};   // 20261107 ZJH 值真变了才进撤销
    }
    if (m_pUndoSession && !vecChanged.isEmpty()) {                      // 20261107 ZJH 接了会话撤销栈、有真变了的：记一步
        const QPointer<FlowEditController> pSelf(this);                 // 20261107 ZJH 编辑器
        m_pUndoSession->recordAction(strText,
                                     [pSelf, vecChanged](QString* pW) {   // 20261107 ZJH 撤销：倒着放回原值
                                         if (!pSelf) return false;        // 20261107 ZJH 编辑器没了：做不了
                                         bool bAll = true;                // 20261107 ZJH 都放成了
                                         for (qsizetype k = vecChanged.size() - 1; k >= 0; --k) {
                                             const UndoWrite& u = vecChanged.at(k);   // 20261107 ZJH 这一笔
                                             bAll = pSelf->writeOwnedSetupParam(u.strSt, u.strSrc, u.strOld, pW) && bAll;   // 20261107 ZJH 放回原值（一个不成也接着放别的）
                                         }
                                         return bAll;                     // 20261107 ZJH 都放成了才算
                                     },
                                     [pSelf, vecChanged](QString* pW) {   // 20261107 ZJH 重做：顺着再写
                                         if (!pSelf) return false;        // 20261107 ZJH 编辑器没了：做不了
                                         bool bAll = true;                // 20261107 ZJH 都写成了
                                         for (const UndoWrite& u : vecChanged) bAll = pSelf->writeOwnedSetupParam(u.strSt, u.strSrc, u.strNew, pW) && bAll;
                                         return bAll;                     // 20261107 ZJH 都写成了才算
                                     });
    }
    for (const OwnedWrite& w : vecAll) emit setupImageChangedFor(w.strSt);   // 20261107 ZJH 宿主刷卡上的图、开着的模板页
    return true;                                                        // 20261107 ZJH 全组换了
}

// 20261107 ZJH S2 同一帧钉进一组（见头文件）
bool FlowEditController::pinSetupFrameForGroup(const QStringList& lstStations, const abi::FramePtr& pFrame, QString* pWhy) {
    if (lstStations.size() <= 1) return pinSetupFrameFor(lstStations.value(0), pFrame, pWhy);   // 20261107 ZJH 只一个：原来那条路（行为不变）
    for (const QString& strSt : lstStations) {                          // 20261107 ZJH 组里每个都得是名下的位置工位
        if (!ownsPosition(strSt)) return failEdit(tr("「%1」不是编辑器此刻那个对位工位「%2」名下的位置工位：调机图换不了").arg(strSt, m_strStation), pWhy);
    }
    const abi::FramePtr pCopy = detachedFrame(pFrame);                  // 20261107 ZJH 深拷贝一次（不占相机池块）：全组钉的是同一帧
    if (!pCopy) return failEdit(tr("这一帧拷不下来"), pWhy);            // 20261107 ZJH 没像素 / 拷不下来
    QVector<PinnedImage> vecPins;                                       // 20261107 ZJH 各工位要钉的
    QStringList lstValues;                                              // 20261107 ZJH 各工位写进参数的相对路径
    QStringList lstWritten;                                             // 20261107 ZJH 存下的资产（没钉成要删）
    const QString strTime = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));   // 20261107 ZJH 钉的时刻（全组同一个）
    for (const QString& strSt : lstStations) {                          // 20261107 ZJH 逐个存资产：资产目录按工位分（另存配方按工位拷走），一个工位一份
        const vision::StationDef* pDef = m_solution.station(strSt);     // 20261107 ZJH 方案里的这个工位
        const QString strSrc = pDef ? primarySourceNode(*pDef) : QString();   // 20261107 ZJH 认定来源的图像源
        QString strRel;                                                 // 20261107 ZJH 写进参数的相对路径
        QString strAbs;                                                 // 20261107 ZJH 盘上的绝对路径
        if (strSrc.isEmpty() || !writeSetupAsset(strSt, strSrc, pCopy, &strRel, &strAbs, pWhy)) {   // 20261107 ZJH 没有图像源 / 存不下：整组不钉
            for (const QString& f : lstWritten) QFile::remove(f);       // 20261107 ZJH 已存的没人引用，删掉
            if (strSrc.isEmpty()) return failEdit(tr("「%1」没有图像源：没有调机图可换").arg(strSt), pWhy);
            return false;                                               // 20261107 ZJH 存不下：原因已写
        }
        lstWritten << strAbs;                                           // 20261107 ZJH 记下
        PinnedImage pin;                                                // 20261107 ZJH 这一个要钉的
        pin.pFrame = pCopy;                                             // 20261107 ZJH 同一帧
        pin.strFile = strAbs;                                           // 20261107 ZJH 它自己那份资产
        pin.bAsset = true;                                              // 20261107 ZJH 配方资产：不翻
        pin.strCamera = pCopy->strCamera;                               // 20261107 ZJH 哪台相机
        pin.strTime = strTime;                                          // 20261107 ZJH 钉的时刻
        vecPins << pin;                                                 // 20261107 ZJH 收下这一个要钉的
        lstValues << strRel;                                            // 20261107 ZJH 与它写进参数的相对路径
    }
    const QString strText = tr("同一拍的 %1 换成刚拍的一帧").arg(lstStations.join(tr("、")));   // 20261107 ZJH 撤销栈里的说法
    const bool bOk = changeOwnedSetupImages(lstStations, vecPins, lstValues, strText, pWhy);     // 20261107 ZJH 钉上、写方案、一步撤销
    if (!bOk) {                                                         // 20261107 ZJH 没写进参数：刚存的那几张没人引用，删掉
        for (const QString& f : lstWritten) QFile::remove(f);
    }
    return bOk;                                                         // 20261107 ZJH 换没换
}

// 20261107 ZJH S2 六步页「拍」一组（见头文件；原来写在组合根 fnGrabPosition 里，按一个位置工位）
bool FlowEditController::grabPositionGroup(const QStringList& lstStations, const CameraFrameFn& fnGrabCamera, std::function<void(bool bOk, const QString& strMsg)> fnDone, QString* pErr) {
    // 20261104 ZJH 评审 L5：先核调机态与改参数权限（拍了要写配方），再动相机
    if (AppMode::instance().mode() != AppMode::Mode::Setup || !PermGuard::instance().can(Capability::EditParams)) {
        if (pErr) *pErr = tr("拍照要在调机态、有「改参数」权限");
        return false;                                                   // 20261104 ZJH 不拍
    }
    if (lstStations.isEmpty()) {                                        // 20261107 ZJH 没给位置工位
        if (pErr) *pErr = tr("没有要拍的位置");
        return false;                                                   // 20261107 ZJH 不拍
    }
    for (const QString& strSt : lstStations) {                          // 20261107 ZJH 组里每个都在方案里
        if (!m_solution.station(strSt)) {
            if (pErr) *pErr = tr("方案里没有位置工位「%1」").arg(strSt);   // 20261107 ZJH 点名
            return false;                                               // 20261107 ZJH 不拍
        }
    }
    const QStringList lst = lstStations;                                // 20261107 ZJH 拷一份（下面的回调晚于本次调用）
    const QString strFirst = lst.first();                               // 20261107 ZJH 组里第一个：取图按它
    const vision::StationDef* pFirst = m_solution.station(strFirst);    // 20261107 ZJH 它在方案里
    // 20261107 ZJH 读盘来源（文件 / 文件夹）
    auto fnDisk = [](const vision::StationDef& def) {
        const vision::FrameSourceKind e = vision::frameSourceOf(def).kind;   // 20261107 ZJH 图从哪来
        return e == vision::FrameSourceKind::File || e == vision::FrameSourceKind::Folder;   // 20261107 ZJH 文件 / 文件夹 = 读盘
    };
    const bool bDisk = fnDisk(*pFirst);                                 // 20261107 ZJH 第一个是不是读盘
    const QString strCam = pFirst->lstCameras.value(0);                 // 20261107 ZJH 第一个的相机
    // 20261107 ZJH 防御：六步页按组判过；交进来的不是同一拍（来源种类 / 相机不一样）就拒、点名
    for (qsizetype i = 1; i < lst.size(); ++i) {
        const vision::StationDef* pDef = m_solution.station(lst.at(i)); // 20261107 ZJH 组里另一个（上面核过在方案里）
        if (fnDisk(*pDef) != bDisk || (!bDisk && pDef->lstCameras.value(0) != strCam)) {
            if (pErr) *pErr = tr("「%1」与「%2」不是同一拍（相机或图像来源不一样）：分开拍").arg(lst.at(i), strFirst);
            return false;                                               // 20261107 ZJH 不拍
        }
    }
    const QPointer<FlowEditController> pSelf(this);                     // 20261107 ZJH 回调晚于本次调用：认编辑器，它先没了就不回
    // 20261104 ZJH P5-5：读盘来源交编辑器换图（下一拍做、再回报：与相机那一路一样是异步，调用方先记下「在拍」）
    if (bDisk) {
        QTimer::singleShot(0, this, [pSelf, lst, fnDone] {
            if (!pSelf) return;                                         // 20261107 ZJH 编辑器没了：不回
            QString strMsg;                                             // 20261104 ZJH 换到了哪张 / 为什么没成
            const bool bOk = pSelf->grabDiskSourceForGroup(lst, &strMsg);   // 20261107 ZJH S2 只让第一个换图 / 重读，钉给全组
            if (fnDone) fnDone(bOk, strMsg);                            // 20261107 ZJH 回报
        });
        return true;                                                    // 20261104 ZJH 开始了
    }
    if (strCam.isEmpty()) {                                             // 20261104 ZJH 没配相机
        if (pErr) *pErr = tr("「%1」没配相机：先在 ① 位置表里选一台").arg(strFirst);
        return false;                                                   // 20261104 ZJH 不拍
    }
    if (!fnGrabCamera) {                                                // 20261107 ZJH 宿主没接取帧
        if (pErr) *pErr = tr("没接上：从相机取一帧");
        return false;                                                   // 20261107 ZJH 不拍
    }
    // 20261107 ZJH 相机来源：第一个的相机只取一次（产线在跑 = 第一个位置工位的最近一帧），拍回来钉给全组、再回报
    return fnGrabCamera(strFirst, strCam, [pSelf, lst, strCam, fnDone](const abi::FramePtr& pFrame, const QString& strWhyNot, bool bFromLine) {
        if (!pSelf) return;                                             // 20261107 ZJH 编辑器没了：不回
        if (!pFrame) {                                                  // 20261104 ZJH 兜底到点没出图
            if (fnDone) fnDone(false, strWhyNot);                       // 20261107 ZJH 说原因
            return;                                                     // 20261107 ZJH 收完
        }
        QString strWhy;                                                 // 20261104 ZJH 钉不上的原因
        const bool bOk = pSelf->pinSetupFrameForGroup(lst, pFrame, &strWhy);   // 20261107 ZJH 钉给全组（一个钉不上整组不钉）、一步撤销
        if (!fnDone) return;                                            // 20261107 ZJH 没人等结果
        if (!bOk) {                                                     // 20261104 ZJH 钉不上：说原因
            fnDone(false, strWhy);                                      // 20261107 ZJH 交回原因
            return;                                                     // 20261107 ZJH 收完
        }
        const QString strNames = lst.join(tr("、"));                     // 20261107 ZJH 组里的工位（结果那句点名）
        if (bFromLine) {                                                // 20261107 ZJH 产线在跑：用的是第一个的最近一帧（不是现拍）
            fnDone(true, lst.size() == 1 ? tr("产线在跑：「%1」用的是产线最近一帧，已钉成它的调机图").arg(strNames)
                                         : tr("产线在跑：用的是产线最近一帧（「%1」的），钉给了同一拍的 %2").arg(lst.first(), strNames));
            return;                                                     // 20261107 ZJH 收完
        }
        // 20261107 ZJH 停着现拍：只一个照原样说，几个说同一拍
        fnDone(true, lst.size() == 1 ? tr("「%1」拍了一张（%2），已钉成它的调机图").arg(strNames, strCam)
                                     : tr("同一拍的 %1 拍了一张（%2），各自钉成了调机图").arg(strNames, strCam));
    }, pErr);
}

// 20261104 ZJH P5-4 六步页卡上「拍」：这一帧钉成调机图（见头文件）
bool FlowEditController::pinSetupFrameFor(const QString& strStation, const abi::FramePtr& pFrame, QString* pWhy) {
    // 20261104 ZJH 只认编辑器此刻的工位或它名下的位置工位
    if (strStation.isEmpty() || (strStation != m_strStation && !ownsPosition(strStation))) {
        return failEdit(tr("「%1」不是编辑器此刻那个对位工位「%2」名下的位置工位：调机图换不了").arg(strStation, m_strStation), pWhy);
    }
    const vision::StationDef* pDef = m_solution.station(strStation);    // 20261104 ZJH 方案里的这个工位
    const QString strSrc = pDef ? primarySourceNode(*pDef) : QString(); // 20261104 ZJH 认定来源的图像源
    if (strSrc.isEmpty()) return failEdit(tr("「%1」没有图像源：没有调机图可换").arg(strStation), pWhy);   // 20261104 ZJH 换不了
    const abi::FramePtr pCopy = detachedFrame(pFrame);                  // 20261104 ZJH 深拷贝（不占相机池块）
    if (!pCopy) return failEdit(tr("这一帧拷不下来"), pWhy);            // 20261104 ZJH 没像素 / 拷不下来
    QString strRel;                                                     // 20261104 ZJH 写进参数的相对路径
    QString strAbs;                                                     // 20261104 ZJH 盘上的绝对路径
    if (!writeSetupAsset(strStation, strSrc, pCopy, &strRel, &strAbs, pWhy)) return false;   // 20261104 ZJH 存不下：原因已写
    PinnedImage pin;                                                    // 20261104 ZJH 要钉的这张
    pin.pFrame = pCopy;                                                 // 20261104 ZJH 深拷贝的那一帧
    pin.strFile = strAbs;                                               // 20261104 ZJH 资产的绝对路径
    pin.bAsset = true;                                                  // 20261104 ZJH 配方资产：不翻
    pin.strCamera = pCopy->strCamera;                                   // 20261104 ZJH 哪台相机
    pin.strTime = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));   // 20261104 ZJH 钉的时刻
    const bool bOk = strStation == m_strStation ? changeSetupImage(pin, strRel, tr("调机图换成刚拍的一帧"), pWhy)
                                                : changeOwnedSetupImage(strStation, pin, strRel, tr("「%1」的调机图换成刚拍的一帧").arg(strStation), pWhy);
    if (!bOk) QFile::remove(strAbs);                                    // 20261104 ZJH 没写进参数：刚存的那张没人引用，删掉
    return bOk;                                                         // 20261104 ZJH 换没换
}

// 20261104 ZJH P5-4 这个工位此刻定下来的调机图原图（见头文件）。评审 M3：只认来自盘上一张的（「拍」/ 从文件打开存的、参数里记的、
// 读盘来源自己的图）——不走 ③ 自动把产线最近一帧钉住（那样卡上的小图会冻在第一次问到的那一帧、每次问都深拷一份大图）
abi::FramePtr FlowEditController::setupFrameOf(const QString& strStation) {
    const vision::StationDef* pDef = m_solution.station(strStation);    // 20261104 ZJH 方案里的这个工位
    if (!pDef) return abi::FramePtr();                                  // 20261104 ZJH 工位没了
    const auto it = m_mapPinned.constFind(strStation);                  // 20261104 ZJH 本次调机里钉过的
    // 20261104 ZJH 钉着、来源没变、来自盘上一张：就是它
    if (it != m_mapPinned.cend() && it->pFrame && !it->strFile.isEmpty() && it->strSourceSig == setupSourceSig(*pDef)) return it->pFrame;
    const QString strSrc = primarySourceNode(*pDef);                    // 20261104 ZJH 认定来源的图像源
    const vision::FlowNode* pSrc = strSrc.isEmpty() ? nullptr : pDef->flow.node(strSrc);   // 20261104 ZJH 它的节点
    if (!pSrc) return abi::FramePtr();                                  // 20261104 ZJH 没有图像源
    const vision::FrameSourceKind eKind = vision::frameSourceOf(*pDef).kind;   // 20261104 ZJH 来源种类
    const bool bDisk = eKind == vision::FrameSourceKind::File || eKind == vision::FrameSourceKind::Folder;   // 20261104 ZJH 读盘来源
    // 20261104 ZJH 相机来源又没记调机图：没有定下来的（不自动钉产线帧，小图由宿主取产线最近一帧）
    if (!bDisk && pSrc->params.value(QStringLiteral("setupImage")).toString().trimmed().isEmpty()) return abi::FramePtr();
    const PinnedImage pin = ensurePinned(strStation);                   // 20261104 ZJH 按 ② 参数里记的 / 读盘来源自己的图定
    return pin.strFile.isEmpty() ? abi::FramePtr() : pin.pFrame;        // 20261104 ZJH 记的那张读不到时退到了产线帧：不算
}

// 20261111 ZJH 这台相机所在那一路的调机帧（见头文件）。按相机找路：第一路读的相机 = camera 参数（空 = 相机表第一台）、第 2 路起读 camera 参数；
// 与选中哪个节点无关
abi::FramePtr FlowEditController::setupFrameOfCamera(const QString& strStation, const QString& strCamera) {
    const QString strCam = strCamera.trimmed();                                      // 20261111 ZJH 所问相机（去空白）
    if (strCam.isEmpty()) return abi::FramePtr();                                    // 20261111 ZJH 没指定相机
    const vision::StationDef* pDef = std::as_const(m_solution).station(strStation);  // 20261111 ZJH 方案里的这个工位
    if (!pDef) return abi::FramePtr();                                               // 20261111 ZJH 工位没了
    const QStringList lstCams = vision::stationTriggerCameras(*pDef);                // 20261111 ZJH 工位的相机表（读盘来源 / 单相机为空或一台）
    if (lstCams.size() < 2 || !lstCams.contains(strCam)) return abi::FramePtr();     // 20261111 ZJH 不是多相机工位 / 工位里没有这台相机：不归这里管，调用方退回老办法
    const bool bCur = strStation == m_strStation;                                    // 20261111 ZJH 是不是编辑器此刻的工位（相机路的钉图缓存只有它有）
    const vision::Flow flow = bCur ? m_model.effectiveFlow() : pDef->flow;           // 20261111 ZJH 当前工位按草稿拓扑 + 方案参数（节点名与缓存键同一套），别的工位按方案
    const QStringList lstSources = vision::enabledImageSourcesOf(flow);              // 20261111 ZJH 启用着的图像源（流程顺序）
    for (qsizetype i = 0; i < lstSources.size(); ++i) {                              // 20261111 ZJH 逐路找读这台相机的
        const vision::FlowNode* pNode = flow.node(lstSources.at(i));                 // 20261111 ZJH 这一路图像源
        if (!pNode) continue;                                                        // 20261111 ZJH 理论上不会
        const QString strKind = pNode->params.value(QStringLiteral("source")).toString();   // 20261111 ZJH 来源键
        if (strKind == QLatin1String("file") || strKind == QLatin1String("folder")) continue;   // 20261111 ZJH 读盘路没有相机
        QString strRouteCam = pNode->params.value(QStringLiteral("camera")).toString().trimmed();   // 20261111 ZJH 这一路读哪台
        if (i == 0 && strRouteCam.isEmpty()) strRouteCam = lstCams.first();          // 20261111 ZJH 第一路没指定：读主帧那台（相机表第一台）
        if (strRouteCam != strCam) continue;                                         // 20261111 ZJH 不是读这台的
        if (i == 0) {                                                                // 20261111 ZJH 第一路：第一路的主调机帧（只看已钉的，来源没变的）
            const auto it = m_mapPinned.constFind(strStation);                       // 20261111 ZJH 本次调机里钉过的
            if (it == m_mapPinned.cend() || !it->pFrame || it->strSourceSig != setupSourceSig(*pDef)) continue;   // 20261111 ZJH 没钉 / 来源变了：这一路没有
            const abi::Frame* pHit = exactCameraFrame(it->pFrame.get(), strCam);     // 20261111 ZJH 帧（或它的同组帧）里相机名恰好是它的那一帧：来源不明的无名单帧不算
            if (!pHit) continue;                                                     // 20261111 ZJH 没有（资产没盖名 / 内存帧里没有）
            if (pHit == it->pFrame.get()) return it->pFrame;                         // 20261111 ZJH 主帧就是它：交回钉着的句柄（身份不变）
            for (const auto& pPeer : it->pFrame->vecPeers) {                         // 20261111 ZJH 同组里那一帧：找出它的共享指针
                if (pPeer.get() == pHit) return pPeer;                               // 20261111 ZJH 交回
            }
            continue;                                                                // 20261111 ZJH 理论上不会走到
        }
        if (!bCur || !isCameraRoute(flow, pNode->strName)) continue;                 // 20261111 ZJH 相机路的钉图只在编辑器此刻的工位里
        const PinnedImage pinRoute = secondaryPin(*pNode);                           // 20261111 ZJH 这一路钉住的帧（没钉过且有最新一帧时第一次钉住）
        if (pinRoute.pFrame) return pinRoute.pFrame;                                 // 20261111 ZJH 钉到了
    }
    return abi::FramePtr();                                                          // 20261111 ZJH 没有读这台相机的路 / 那一路没钉到图
}

// 20261102 ZJH 模板页翻图 / 从文件打开：只换编辑器正打开的那个工位
bool FlowEditController::pinSetupImageFile(const QString& strStation, const QString& strFile, QString* pWhy) {
    // 20261102 ZJH 别的工位：不替它写（写参命令、整条跑、撤销栈都认编辑器当前工位）——交回原因，模板页退回只在页上看
    // 20261104 ZJH P5-4：编辑器开着对位工位时，它名下的位置工位照换（直写方案）
    if (ownsPosition(strStation)) return pinFileAsSetupFor(strStation, strFile, pWhy);
    if (strStation != m_strStation) {
        if (pWhy) *pWhy = tr("编辑器此刻在「%1」，调机图只换编辑器正打开的工位：先在调机里切到「%2」").arg(m_strStation, strStation);   // 20261102 ZJH 说原因
        return false;                                                   // 20261102 ZJH 没换
    }
    return pinFileAsSetup(strFile, pWhy);                               // 20261102 ZJH 当前工位：照换
}

// 20261102 ZJH 「‹ 上一张」「下一张 ›」：同一文件夹里按图像源工具的排序前后翻，到头循环
bool FlowEditController::stepSetupImage(int nDelta, QString* pWhy) {
    if (m_strStation.isEmpty()) return failEdit(tr("没有打开工位"), pWhy);   // 20261102 ZJH 没有工位
    forceSecondaryDirRescan();   // 20261111 ZJH 上一张 / 下一张：各路文件夹重列目录（不看 5 秒时限）
    // 20261111 ZJH 多图像源调机图：选中节点在第 2 路起那一路——翻这一路的图（写这一路图像源的 setupImage）
    const QString strRoute = routeSourceOf(m_strPreviewNode);                 // 20261111 ZJH 这一路的图像源（草稿名）；空 = 第一路
    if (!strRoute.isEmpty()) {
        const vision::Flow flowRoute = m_model.effectiveFlow();               // 20261111 ZJH 草稿拓扑 + 方案现行参数
        const vision::FlowNode* pRouteNode = flowRoute.node(strRoute);        // 20261111 ZJH 这一路的图像源节点
        // 20261111 ZJH 相机路：相机帧没有「上一张 / 下一张」，一律翻不了（预览条上这两颗键本来就灰着，这里防直接调）
        if (isCameraRoute(flowRoute, strRoute)) return failEdit(tr("相机帧翻不了：用「用最新一帧」换这一路的图，或「从文件打开…」挑一张"), pWhy);
        const PinnedImage pinRoute = pRouteNode ? secondaryPin(*pRouteNode) : PinnedImage();   // 20261111 ZJH 这一路此刻的调机图
        // 20261111 ZJH 不是盘上某个文件夹里的图（配方资产）/ 没有图：翻不了
        if (!pinRoute.pFrame || pinRoute.strFile.isEmpty() || pinRoute.bAsset) return failEdit(tr("调机图不是盘上某个文件夹里的图：翻不了，用「从文件打开…」挑一张"), pWhy);
        const QString strNextRoute = steppedImageFile(pinRoute.strFile, nDelta);   // 20261111 ZJH 翻到哪张（与第一路同一处）
        if (strNextRoute.isEmpty()) return failEdit(tr("「%1」所在的文件夹里没有图了").arg(QFileInfo(pinRoute.strFile).fileName()), pWhy);   // 20261111 ZJH 目录没了
        return pinFileAsRouteSetup(strNextRoute, pWhy);                       // 20261111 ZJH 钉上这一路
    }
    const PinnedImage pin = ensurePinned(m_strStation);                       // 20261102 ZJH 此刻的调机图
    // 20261102 ZJH 不是盘上某个文件夹里的图（相机帧 / 配方资产）：翻不了
    if (!pin.pFrame || pin.strFile.isEmpty() || pin.bAsset) return failEdit(tr("调机图不是盘上某个文件夹里的图：翻不了，用「从文件打开…」挑一张"), pWhy);
    const QString strNext = steppedImageFile(pin.strFile, nDelta);            // 20261102 ZJH 翻到哪张（与模板页同一处）
    if (strNext.isEmpty()) return failEdit(tr("「%1」所在的文件夹里没有图了").arg(QFileInfo(pin.strFile).fileName()), pWhy);   // 20261102 ZJH 目录没了
    return pinFileAsSetup(strNext, pWhy);                                     // 20261102 ZJH 钉上
}

// 20261102 ZJH 「从文件打开…」：起始目录 = 调机图所在目录，不是盘上的图就用图像源的目录；取消交回假、不写提示
bool FlowEditController::openSetupImageFile(QString* pWhy) {
    if (m_strStation.isEmpty()) return failEdit(tr("没有打开工位"), pWhy);                     // 20261102 ZJH 没有工位
    forceSecondaryDirRescan();   // 20261111 ZJH 从文件打开：各路文件夹重列目录（不看 5 秒时限）
    if (!m_fnPickSetupFile) return failEdit(tr("这里没法选文件（宿主没接选文件框）"), pWhy);  // 20261102 ZJH 无头 / 老用例：做不了
    const vision::StationDef* pDef = m_solution.station(m_strStation);                          // 20261102 ZJH 方案里的当前工位
    // 20261111 ZJH 多图像源调机图：选中节点在第 2 路起那一路——起始目录取这一路调机图所在目录（没有就取这一路图像源的路径所在目录），选好的钉到这一路
    const QString strRoute = routeSourceOf(m_strPreviewNode);                                   // 20261111 ZJH 这一路的图像源（草稿名）；空 = 第一路
    if (!strRoute.isEmpty()) {
        const vision::Flow flowRoute = m_model.effectiveFlow();                                 // 20261111 ZJH 草稿拓扑 + 方案现行参数
        const vision::FlowNode* pRouteNode = flowRoute.node(strRoute);                          // 20261111 ZJH 这一路的图像源节点
        const PinnedImage pinRoute = pRouteNode ? secondaryPin(*pRouteNode) : PinnedImage();    // 20261111 ZJH 这一路此刻的调机图
        QString strStartRoute = (!pinRoute.strFile.isEmpty() && !pinRoute.bAsset) ? QFileInfo(pinRoute.strFile).absolutePath() : QString();   // 20261111 ZJH 调机图所在目录
        // 20261111 ZJH 不是盘上的图且是读盘路：取这一路图像源的路径（相机路没有路径，起始目录留空 = 文件框自己定）
        if (strStartRoute.isEmpty() && pRouteNode && !isCameraRoute(flowRoute, strRoute)) {
            const QFileInfo fiSrc(abi::expandEnv(pRouteNode->params.value(QStringLiteral("imageFile")).toString()).trimmed());   // 20261111 ZJH 它的路径指着什么
            strStartRoute = fiSrc.isDir() ? fiSrc.absoluteFilePath() : fiSrc.absolutePath();    // 20261111 ZJH 目录就是它；文件取所在目录
        }
        const QString strPickRoute = m_fnPickSetupFile(strStartRoute);                          // 20261111 ZJH 弹框（用例注入不弹）
        if (strPickRoute.isEmpty()) return false;                                               // 20261111 ZJH 取消：调机图不变
        return pinFileAsRouteSetup(strPickRoute, pWhy);                                         // 20261111 ZJH 钉到这一路
    }
    const PinnedImage pin = ensurePinned(m_strStation);                                         // 20261102 ZJH 此刻的调机图
    // 20261102 ZJH 起始目录：盘上的调机图所在目录
    QString strStart = (!pin.strFile.isEmpty() && !pin.bAsset) ? QFileInfo(pin.strFile).absolutePath() : QString();
    if (strStart.isEmpty() && pDef) strStart = sourceImageDir(*pDef);                           // 20261102 ZJH 没有：图像源的目录（相机来源为空）
    const QString strPick = m_fnPickSetupFile(strStart);                                        // 20261102 ZJH 弹框（用例注入不弹）
    if (strPick.isEmpty()) return false;                                                        // 20261102 ZJH 取消：调机图不变
    return pinFileAsSetup(strPick, pWhy);                                                       // 20261102 ZJH 钉上
}

// 20261102 ZJH 「用最新一帧」：这个工位此刻最新的一帧深拷贝钉上，存成配方资产 <资产前缀>/<工位>/<图像源>.setup_<时刻>.png，参数存相对路径
bool FlowEditController::pinLatestFrame(QString* pWhy) {
    if (m_strStation.isEmpty()) return failEdit(tr("没有打开工位"), pWhy);                     // 20261102 ZJH 没有工位
    // 20261111 ZJH 多图像源调机图：选中节点在第 2 路起——读盘来源没有「最新一帧」（第一路的相机帧不是这一路的图）：说清、不写；
    // 相机路（多相机工位的相机来源）有：取这一组里本节点相机的那一帧存成这一路的资产
    const QString strRouteNow = routeSourceOf(m_strPreviewNode);                                // 20261111 ZJH 这一路的图像源（草稿名）；空 = 第一路
    if (!strRouteNow.isEmpty()) {
        if (isCameraRoute(m_model.effectiveFlow(), strRouteNow)) return pinLatestFrameForRoute(strRouteNow, pWhy);   // 20261111 ZJH 相机路：只换这一路
        return failEdit(tr("第 2 路起的图像源读盘，没有最新一帧：用翻图或「从文件打开…」"), pWhy);
    }
    // 20261112 ZJH 评审 B7：会让 changeSetupImage 失败的几道检查（图上编辑 / 权限 / 画布同步）挪到写资产、开撤销宏之前——
    // 原来失败时宏已开过（开宏就清掉重做历史）、回撤还会冒一句「已撤销」。这里挡下来什么都没动
    if (imageBusy()) return failEdit(tr("图上正在框选 / 编辑掩模：先点「完成」或「取消」再换图"), pWhy);   // 20261112 ZJH 大图归图上编辑：不换底图（同 changeSetupImage）
    if (!PermGuard::instance().can(Capability::EditParams)) return failEdit(tr("当前身份不能改参数"), pWhy);   // 20261112 ZJH 换图要写配方：要改参数权限（同 changeSetupImage）
    if (!flushSync()) return failEdit(tr("画布上的改动没能写进方案（看顶栏上一条提示）：先处理它再换图"), pWhy);   // 20261112 ZJH 画布上排着的改动先进方案（同 changeSetupImage）
    const vision::StationDef* pDef = m_solution.station(m_strStation);                          // 20261102 ZJH 方案里的当前工位
    const QString strSrcNode = pDef ? primarySourceNode(*pDef) : QString();                     // 20261102 ZJH 认定来源的图像源
    if (strSrcNode.isEmpty()) return failEdit(tr("这个工位没有图像源：没有调机图可换"), pWhy);  // 20261102 ZJH 没有图像源
    const abi::FramePtr pLatest = latestFrameFor(m_strStation);                                 // 20261102 ZJH 最新的一帧
    if (!pLatest) return failEdit(tr("没有最新一帧：产线或相机没在出图"), pWhy);                // 20261102 ZJH 没有：说为什么
    const abi::FramePtr pCopy = detachedFrame(pLatest);                                         // 20261102 ZJH 深拷贝（不占池块）
    if (!pCopy) return failEdit(tr("这一帧拷不下来"), pWhy);                                    // 20261102 ZJH 拷不下来
    // 20261111 ZJH 评审①：多相机工位第一路指定了相机（camera 参数）时，资产里存的得是这一组里那台相机的像素（重载后读出来盖的就是这台的名字）；
    // 没指定 / 非多相机工位：照旧存主帧。这一组里没有那台相机的帧：不存（不许退回存主帧——重载后会盖着那台的名字吃主相机的像素）
    const QString strFirstCam = pDef ? firstRouteCameraOf(*pDef) : QString();                   // 20261111 ZJH 第一路指定的相机（空 = 主帧；与盖名同一个函数认）
    const abi::Frame* pPicked = abi::frameOfCamera(pCopy.get(), strFirstCam);                   // 20261111 ZJH 这一组里那台相机的帧（空名 = 主帧）
    if (!pPicked) return failEdit(tr("这一组帧里没有相机「%1」的图：用最新一帧存不了").arg(strFirstCam), pWhy);   // 20261111 ZJH 挑不到：说原因、不存
    const abi::FramePtr pStore = pPicked == pCopy.get() ? pCopy : std::make_shared<abi::Frame>(*pPicked);   // 20261111 ZJH 要存的那一帧（同组帧是外壳拷一份，不动缓存里的）
    QString strRel;                                                                             // 20261104 ZJH 写进参数的相对路径
    QString strAbs;                                                                             // 20261104 ZJH 盘上的绝对路径
    if (!writeSetupAsset(m_strStation, strSrcNode, pStore, &strRel, &strAbs, pWhy)) return false;   // 20261104 ZJH P5-4 抽成共用（「拍」也走它）；20261111 ZJH 存的是 pStore
    PinnedImage pin;                                                                            // 20261102 ZJH 要钉的这张
    pin.pFrame = pCopy;                                                                         // 20261102 ZJH 深拷贝的那一帧（相机帧身份原样）
    pin.strFile = strAbs;                                                                       // 20261102 ZJH 资产的绝对路径（「当前图加为」记来源）
    pin.bAsset = true;                                                                          // 20261102 ZJH 配方资产：不翻
    pin.strCamera = pCopy->strCamera;                                                           // 20261102 ZJH 哪台相机
    pin.strTime = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));                    // 20261102 ZJH 钉的时刻
    // 20261111 ZJH 多相机工位：相机路（第 2 路起、读相机的图像源）在这一组帧里各挑各的那一帧、各存各的资产，保证几路是同一件；
    // 某一路在这一组里没有它的图就跳过它（提示里点名）。草稿名要先同步（命令按草稿名认节点）
    struct RouteStore {
        QString       strDraft;   // 20261111 ZJH 这一路图像源（草稿名）
        QString       strCam;     // 20261111 ZJH 它读的相机
        QString       strRel;     // 20261111 ZJH 存下的资产（写进参数的相对路径）
        QString       strAbs;     // 20261111 ZJH 存下的资产（盘上的绝对路径）
        abi::FramePtr pStore;     // 20261111 ZJH 存下的那一帧（单帧、深拷）
    };
    QVector<RouteStore> vecRoutes;                                                              // 20261111 ZJH 要一起存的相机路
    QStringList lstSkipped;                                                                     // 20261111 ZJH 这一组里没有它的图、跳过的相机路
    if (cameraRouteStation() && flushSync()) {                                                  // 20261111 ZJH 多相机工位：同步后按草稿名认各路（同步失败交给 changeSetupImage 去说原因）
        const vision::Flow flowNow = m_model.effectiveFlow();                                   // 20261111 ZJH 草稿拓扑 + 方案现行参数
        const QStringList lstSources = vision::enabledImageSourcesOf(flowNow);                  // 20261111 ZJH 启用着的图像源（第一个是第一路，已存）
        for (qsizetype i = 1; i < lstSources.size(); ++i) {                                     // 20261111 ZJH 第 2 路起逐个看
            const QString& strRouteName = lstSources.at(i);                                     // 20261111 ZJH 这一路图像源（草稿名）
            if (!isCameraRoute(flowNow, strRouteName)) continue;                                // 20261111 ZJH 读盘路 / camera 空的不算相机路
            const QString strRouteCam = flowNow.node(strRouteName)->params.value(QStringLiteral("camera")).toString().trimmed();   // 20261111 ZJH 它读的相机
            const abi::Frame* pRoutePicked = exactCameraFrame(pCopy.get(), strRouteCam);        // 20261111 ZJH 这一组里它那台相机的帧
            if (!pRoutePicked) { lstSkipped << strRouteName; continue; }                        // 20261111 ZJH 这一组里没有：跳过、点名
            auto pRouteStore = std::make_shared<abi::Frame>(*pRoutePicked);                     // 20261111 ZJH 外壳拷一份（不动缓存里那一帧）
            pRouteStore->vecPeers.clear();                                                      // 20261111 ZJH 单帧：不带同组帧
            RouteStore rs;                                                                      // 20261111 ZJH 这一路要存的
            rs.strDraft = strRouteName;                                                         // 20261111 ZJH 草稿名
            rs.strCam = strRouteCam;                                                            // 20261111 ZJH 相机
            if (!writeSetupAsset(m_strStation, strRouteName, pRouteStore, &rs.strRel, &rs.strAbs, nullptr)) { lstSkipped << strRouteName; continue; }   // 20261111 ZJH 存不下：跳过（原因不单独说）
            rs.pStore = pRouteStore;                                                            // 20261111 ZJH 存下的帧
            vecRoutes.push_back(rs);                                                            // 20261111 ZJH 收下
        }
    }
    // 20261111 ZJH 第一路与各相机路合成一个撤销步骤（一个宏）：一次撤销全部回去
    QUndoStack* pStack = m_model.undoStack();                                                   // 20261111 ZJH 草稿的撤销栈
    if (!vecRoutes.isEmpty()) pStack->beginMacro(tr("调机图换成最新一帧（含各相机路）"));       // 20261111 ZJH 有相机路要一起写才开宏（单相机 / 没有相机路：一个命令，老行为）
    const bool bOk = changeSetupImage(pin, strRel, tr("调机图换成最新一帧"), pWhy);             // 20261102 ZJH 钉上、写进配方、整条跑
    if (bOk) {                                                                                  // 20261111 ZJH 第一路写成了：接着写各相机路
        for (const RouteStore& rs : vecRoutes) {                                                // 20261111 ZJH 逐路
            SecondaryPinEntry entryOld;                                                         // 20261111 ZJH 写不进时放回的原条目
            if (m_mapSecondaryPins.contains(rs.strDraft)) entryOld = m_mapSecondaryPins.value(rs.strDraft);   // 20261111 ZJH 原来有就记下
            SecondaryPinEntry& entryRoute = m_mapSecondaryPins[rs.strDraft];                    // 20261111 ZJH 这一路的缓存条目
            entryRoute.pFrame = rs.pStore;                                                      // 20261111 ZJH 钉上这一路存下的那一帧（善后里 secondaryCameraPin 命中它，不重读盘）
            entryRoute.strKey = pinFileKey(QFileInfo(rs.strAbs)) + QStringLiteral("|cam=") + rs.strCam;   // 20261111 ZJH 键同 secondaryCameraPin 的算法
            entryRoute.strLatestCam = rs.strCam;                                                // 20261111 ZJH 最新帧钉的：哪台相机
            entryRoute.strTime = pin.strTime;                                                   // 20261111 ZJH 与第一路同一个时刻
            const QString strRouteLabel = QStringLiteral("%1 %2").arg(rs.strCam, pin.strTime);  // 20261111 ZJH 结论前接的那句里的叫法
            QString strRouteWhy;                                                                // 20261111 ZJH 这一路没写进去的原因（提示里不单列）
            if (!pushRouteSetupParam(rs.strDraft, rs.strRel, tr("调机图（%1）换成最新一帧").arg(rs.strDraft), strRouteLabel, &strRouteWhy)) {
                QFile::remove(rs.strAbs);                                                       // 20261111 ZJH 没写进参数：存的那张没人引用，删掉
                m_mapSecondaryPins[rs.strDraft] = entryOld;                                     // 20261111 ZJH 缓存条目放回去
                lstSkipped << rs.strDraft;                                                      // 20261111 ZJH 当没存成：点名
            }
        }
    }
    if (!vecRoutes.isEmpty()) {                                                                 // 20261111 ZJH 开过宏：收口
        pStack->endMacro();                                                                     // 20261111 ZJH 宏里的几步合成撤销栈的一步
        if (!bOk) {                                                                             // 20261111 ZJH 第一路没写成：宏里什么都没有，别留一个空步骤
            pStack->undo();                                                                     // 20261111 ZJH 撤掉空宏
            dropRedoTail();                                                                     // 20261111 ZJH 失败的宏不许被重做
        }
    }
    if (!bOk) {                                                                                 // 20261102 ZJH 没写进参数：刚存的那几张没人引用，全删掉
        QFile::remove(strAbs);                                                                  // 20261102 ZJH 第一路的
        for (const RouteStore& rs : vecRoutes) QFile::remove(rs.strAbs);                        // 20261111 ZJH 各相机路的
        return false;                                                                           // 20261102 ZJH 没换
    }
    // 20261112 ZJH 评审 B5：每条路的 queuePinnedRun 都覆盖了结论前接的那句，循环结束统一设回第一路那张（顶栏结论是第一路的名字，不是最后一台相机的）
    m_strPinRunLabel = pinName(pin);   // 20261112 ZJH 结论前接的那句设回第一路那张的叫法
    // 20261111 ZJH 某些相机路没存成（这一组里没有它的图）：点名，接在「调机图换成「…」」那句里（整条跑回来时顶栏就是它）
    if (!lstSkipped.isEmpty()) m_strPinRunLabel = pinName(pin) + tr("（相机路 %1 在这一组里没有它的图或没存成，没换）").arg(lstSkipped.join(tr("、")));
    return true;                                                                                // 20261102 ZJH 换了
}

// 20261111 ZJH 相机路上「用最新一帧」（见头文件）：这一组里本节点相机的那一帧存成这一路的资产，写这一路的 setupImage，一步撤销
bool FlowEditController::pinLatestFrameForRoute(const QString& strRoute, QString* pWhy) {
    Q_UNUSED(strRoute)   // 20261111 ZJH 同步之后重认（同步可能改了名）
    if (imageBusy()) return failEdit(tr("图上正在框选 / 编辑掩模：先点「完成」或「取消」再换图"), pWhy);   // 20261111 ZJH 大图归图上编辑：不换底图
    if (!PermGuard::instance().can(Capability::EditParams)) return failEdit(tr("当前身份不能改参数"), pWhy);   // 20261111 ZJH 换图要写配方：要改参数权限
    if (!flushSync()) return failEdit(tr("画布上的改动没能写进方案（看顶栏上一条提示）：先处理它再换图"), pWhy);   // 20261111 ZJH 画布上排着的改动先进方案
    const vision::Flow flowRoute = m_model.effectiveFlow();                                     // 20261111 ZJH 草稿拓扑 + 方案现行参数
    const QString strDraft = routeSourceOf(m_strPreviewNode);                                   // 20261111 ZJH 同步之后重认：选中节点所属那一路（草稿名）
    const vision::FlowNode* pNode = strDraft.isEmpty() ? nullptr : flowRoute.node(strDraft);    // 20261111 ZJH 这一路的图像源节点
    if (!pNode || !isCameraRoute(flowRoute, strDraft)) return failEdit(tr("这一路的图像源不在画布上：调机图换不了"), pWhy);   // 20261111 ZJH 对不上：换不了
    const QString strCam = pNode->params.value(QStringLiteral("camera")).toString().trimmed();  // 20261111 ZJH 这一路读哪台相机
    const abi::FramePtr pLatest = latestFrameFor(m_strStation);                                 // 20261111 ZJH 最新的一帧（同第一路）
    if (!pLatest) return failEdit(tr("没有最新一帧：产线或相机没在出图"), pWhy);                // 20261111 ZJH 没有：说为什么
    // 20261112 ZJH 评审 B8：先在原组里挑本相机那一帧、拷外壳并清掉同组帧，再只深拷这一帧的像素（原来把整组帧都深拷了、只为取其中一台）
    const abi::Frame* pPicked = exactCameraFrame(pLatest.get(), strCam);                        // 20261111 ZJH 这一组里本节点相机的那一帧
    if (!pPicked) return failEdit(tr("这一组帧里没有相机「%1」的图：用最新一帧存不了").arg(strCam), pWhy);   // 20261111 ZJH 挑不到：说原因、不存
    auto pOne = std::make_shared<abi::Frame>(*pPicked);                                         // 20261111 ZJH 外壳拷一份（不动缓存里那一帧）
    pOne->vecPeers.clear();                                                                     // 20261111 ZJH 单帧：不带同组帧
    const abi::FramePtr pStore = detachedFrame(pOne);                                           // 20261112 ZJH 只深拷这一帧（不占池块）
    if (!pStore) return failEdit(tr("这一帧拷不下来"), pWhy);                                   // 20261111 ZJH 拷不下来（没像素）
    QString strRel;                                                                             // 20261111 ZJH 写进参数的相对路径
    QString strAbs;                                                                             // 20261111 ZJH 盘上的绝对路径
    if (!writeSetupAsset(m_strStation, strDraft, pStore, &strRel, &strAbs, pWhy)) return false;   // 20261111 ZJH 存不下：原因已写
    SecondaryPinEntry entryOld;                                                                 // 20261111 ZJH 写不进时放回的原条目
    if (m_mapSecondaryPins.contains(strDraft)) entryOld = m_mapSecondaryPins.value(strDraft);   // 20261111 ZJH 原来有就记下
    const QString strTime = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));          // 20261111 ZJH 钉的时刻
    {
        SecondaryPinEntry& entryRoute = m_mapSecondaryPins[strDraft];                           // 20261111 ZJH 这一路的缓存条目（只在这一小段里持有引用：下面 push 可能清缓存）
        entryRoute.pFrame = pStore;                                                             // 20261111 ZJH 钉上刚存的那一帧（善后里 secondaryCameraPin 命中它，不重读盘）
        entryRoute.strKey = pinFileKey(QFileInfo(strAbs)) + QStringLiteral("|cam=") + strCam;   // 20261111 ZJH 键同 secondaryCameraPin 的算法
        entryRoute.strLatestCam = strCam;                                                       // 20261111 ZJH 最新帧钉的：哪台相机
        entryRoute.strTime = strTime;                                                           // 20261111 ZJH 钉的时刻（小签「相机 时刻」）
    }
    const bool bOk = pushRouteSetupParam(strDraft, strRel, tr("调机图（%1）换成最新一帧").arg(strDraft), QStringLiteral("%1 %2").arg(strCam, strTime), pWhy);
    if (!bOk) {                                                                                 // 20261111 ZJH 没写进参数：刚存的那张没人引用，删掉
        QFile::remove(strAbs);                                                                  // 20261111 ZJH 删资产
        m_mapSecondaryPins[strDraft] = entryOld;                                                // 20261111 ZJH 缓存条目放回去
        refreshSetupBar();                                                                      // 20261111 ZJH 芯片回到原来那张
    }
    return bOk;                                                                                 // 20261111 ZJH 换没换
}

// 20261104 ZJH P5-4 相机帧存成配方资产（见头文件；原来写在 pinLatestFrame 里）
bool FlowEditController::writeSetupAsset(const QString& strStation, const QString& strSrcNode, const abi::FramePtr& pCopy, QString* pRel, QString* pAbs, QString* pWhy) {
    // 20261102 ZJH 资产目录：配方的资产前缀（vision::assetPrefixOf，全项目唯一出处）/ 工位（同模板参考图的写法）
    const QString strDirRel = vision::assetPrefixOf(m_solution) + QLatin1Char('/') + strStation;
    const QString strDirAbs = foundation::Paths::recipes() + QLatin1Char('/') + strDirRel;     // 20261102 ZJH 盘上的目录
    QString strDirErr;                                                                          // 20261102 ZJH 建不了目录的原因
    if (!foundation::Paths::ensureDir(strDirAbs, &strDirErr)) return failEdit(tr("建不了调机图的目录：%1").arg(strDirErr), pWhy);   // 20261102 ZJH 建不了
    const QString strStamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));   // 20261102 ZJH 时刻（每次一个新文件：撤销回去指的那张不会被覆盖）
    QString strName = QStringLiteral("%1.setup_%2.png").arg(strSrcNode, strStamp);              // 20261102 ZJH 文件名
    // 20261102 ZJH 同一毫秒撞名：加序号
    for (int i = 2; QFile::exists(strDirAbs + QLatin1Char('/') + strName); ++i) strName = QStringLiteral("%1.setup_%2_%3.png").arg(strSrcNode, strStamp).arg(i);
    const QString strAbs = strDirAbs + QLatin1Char('/') + strName;                              // 20261102 ZJH 绝对路径
    try {                                                                                       // 20261102 ZJH 写盘可能抛
        pCopy->hoImage.WriteImage("png", 0, strAbs.toStdString().c_str());                      // 20261102 ZJH PNG 无损（同训练链写参考图）
    } catch (HalconCpp::HException& e) {                                                        // 20261102 ZJH 写不下
        return failEdit(tr("调机图没存下来：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())), pWhy);   // 20261102 ZJH 说原因
    }
    if (pRel) *pRel = strDirRel + QLatin1Char('/') + strName;                                   // 20261104 ZJH 写进参数的相对路径
    if (pAbs) *pAbs = strAbs;                                                                   // 20261104 ZJH 盘上的绝对路径
    return true;                                                                                // 20261104 ZJH 存下了
}

// 20261102 ZJH 工位的调机图给模板页：图按图像源「转灰度」交（模板在图像源输出的那张图上建），来源 Pinned、说法照芯片
SetupImage FlowEditController::setupImageFor(const QString& strStation) {
    SetupImage si;                                                      // 20261102 ZJH 缺省没有图
    const vision::StationDef* pDef = m_solution.station(strStation);    // 20261102 ZJH 方案里的这个工位
    if (!pDef) return si;                                               // 20261102 ZJH 工位没了
    const PinnedImage pin = ensurePinned(strStation);                   // 20261102 ZJH 它的调机图（同一张图贯穿：编辑器跑的也是它）
    if (strStation == m_strStation) refreshSetupBar();                  // 20261102 ZJH 刚按 ③ 定的：芯片跟上
    si.strLabel = setupChipText(pin, pDef);                             // 20261102 ZJH 说法照芯片
    si.strProblem = pin.strProblem;                                     // 20261102 ZJH 问题照交
    if (!pin.pFrame) return si;                                         // 20261102 ZJH 没有图：说法里说了为什么
    si.eOrigin = SetupImageOrigin::Pinned;                              // 20261102 ZJH 来自调机图
    si.strFile = pin.bAsset ? QString() : pin.strFile;                  // 20261102 ZJH 盘上文件夹里的图才给文件（模板页据此翻图；资产不翻）
    si.bStable = !pin.strFile.isEmpty();                                // 20261103 ZJH U4 评审 2：来自盘上一张（记下的 / 资产 / 图像源的图）= 定下来的；内存里自动取的相机帧不算
    si.pFrame = pinSourceFrame(*pDef, pin, &si.bConverted);             // 20261102 ZJH 钉图 P2：按图像源「转灰度」交（与编辑器训练取的工作图同一处）
    return si;                                                          // 20261102 ZJH 交回
}

// 20261102 ZJH 钉图 P2：调机图按图像源的「转灰度」换成图像源输出的那张（模板 / 参考图在它上面建）；*pbConverted = 真转过（像素与文件不一致了）
abi::FramePtr FlowEditController::pinSourceFrame(const vision::StationDef& def, const PinnedImage& pin, bool* pbConverted) const {
    if (pbConverted) *pbConverted = false;                              // 20261102 ZJH 缺省没转
    if (!pin.pFrame) return abi::FramePtr();                            // 20261102 ZJH 没有调机图
    auto pOut = std::make_shared<abi::Frame>(*pin.pFrame);              // 20261102 ZJH 拷一份帧（句柄引用计数）
    try {                                                               // 20261102 ZJH 数通道、转灰度可能抛
        // 20261102 ZJH 图像源开了「转灰度」且多通道：转（同图像源工具 run 里那一句）
        if (sourceToGray(def) && pOut->hoImage.CountChannels().L() > 1) {
            pOut->hoImage = pOut->hoImage.Rgb1ToGray();                 // 20261102 ZJH 三通道转灰度
            if (pbConverted) *pbConverted = true;                       // 20261102 ZJH 像素与文件不一致了（训练别拿文件当训练图拷）
        }
    } catch (HalconCpp::HException&) {                                  // 20261102 ZJH 转不了：照原图交
    }
    return pOut;                                                        // 20261102 ZJH 交回
}

// 20261102 ZJH 排一次「换图后整条跑一遍」：0 ms 单发——同一轮里善后与换图入口各排一次也只跑一遍；跑的时候还在不在都到点再看
void FlowEditController::queuePinnedRun(const QString& strLabel) {
    m_strPinRunLabel = strLabel;                                        // 20261102 ZJH 结论前接的那句用最新这张
    if (m_bPinRunQueued) return;                                        // 20261102 ZJH 已经排着
    m_bPinRunQueued = true;                                             // 20261102 ZJH 排上
    QTimer::singleShot(0, this, [this] { runQueuedPinned(); });         // 20261102 ZJH 事件循环转回来就跑
}

// 20261102 ZJH 排着的那一遍到点：执行器忙就等这一轮回来（onLocalRunFinished 再排），否则整条跑（通信只拦截）
void FlowEditController::runQueuedPinned() {
    if (!m_bPinRunQueued) return;                                       // 20261102 ZJH 作废了（换图没写进去）
    m_bPinRunQueued = false;                                            // 20261102 ZJH 这一次做掉
    if (m_pLocalRunner->busy()) {                                       // 20261102 ZJH 上一轮还在跑（跑的是旧图，结果已作废）
        m_bPinRunPending = true;                                        // 20261102 ZJH 回来再跑
        return;                                                         // 20261102 ZJH 先不派
    }
    // 20261102 ZJH 结论前接一句换成了哪张（先写一句再被「试跑中…」盖掉用户看不到，同训练后的自动运行）
    const QString strPrefix = m_strPinRunLabel.isEmpty() ? QString() : tr("调机图换成「%1」；").arg(m_strPinRunLabel);
    runLocal(QString(), QString(), false, TrialOrigin::Auto, strPrefix);   // 20261102 ZJH 整条跑，不换选中，通信只拦截
}

}
