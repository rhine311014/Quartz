#include "NodeSetupController.h"

#include "RecipeDoc.h"   // 20260922 ZJH 配方层 P2：资产前缀的唯一出处 vision::assetPrefixOf
#include "BvTemplateEdit.h"   // 20261007 ZJH P2-5a：BV 粗定位按品种节点的训练图文件名（editSlot → p1c2）
#include <QCryptographicHash>  // 20261007 ZJH P2-5a 评审 M2：资产按内容命名（MD5 前 12 位）
#include <QUuid>              // 20261007 ZJH P2-5a 评审 M2：临时文件名里的随机串

#include "Logger.h"
#include "Paths.h"
#include "PathExpand.h"    // 20260907 ZJH SM Task 8：abi::resolveRecipePath——现有区域文件/参考图都存相对路径
#include "TemplateArtifacts.h"   // 20260909 ZJH U1-e B：模板资产读取的唯一实现（nodeParamOf/loadNodeRefImage/loadTemplateArtifacts）
#include "ViewGeometry.h"  // 20260909 ZJH U1-d Task 4：regularPolygonRoi——「新图形」选 polygon 时算初始顶点

#include <QDir>        // 20261007 ZJH P2-5a 复审 Minor 6：本地路径分隔符（MoveFileExW 要反斜杠路径）
#include <QFile>
#include <QMessageBox>
#ifdef _WIN32          // 20261031 ZJH Windows 下用系统接口做原子替换
#include <windows.h>   // 20261007 ZJH P2-5a 复审 Minor 6：MoveFileExW（坏资产文件原子替换；NOMINMAX / WIN32_LEAN_AND_MEAN 由顶层统一定义）
#else                  // 20261031 ZJH 其他平台用标准库改名与错误码
#include <cerrno>      // 20261007 ZJH errno
#include <cstdio>      // 20261007 ZJH std::rename
#include <cstring>     // 20261007 ZJH std::strerror
#endif
#include <QWidget>   // 20260909 ZJH 修复轮 1（I2）：dialogParent() 返回 QWidget*，实现文件里要完整类型
#include <algorithm>       // 20260907 ZJH SM Task 8：onRegionNewShape 用 std::min 算初始候选图形半径

// 20260909 ZJH U1-e B：本文件原有的匿名命名空间（contoursToOverlay/originCross）与 <QJsonDocument>/<QJsonObject>
// 已随 beginInspect 的读文件段整体搬到 TemplateArtifacts.cpp——那段逻辑现在有「检视」与「模板浏览窗」两个
// 消费者，只能有一份实现。本文件不再直接读 .model.json/.contours.hobj

namespace quartz::ui {

// 20261031 ZJH 构造：只记下方案、算子注册表与视图，不碰视图
NodeSetupController::NodeSetupController(vision::Solution& solution, const vision::ToolRegistry& registry,
                                          ISetupView& view, QObject* pParent)
    : QObject(pParent), m_solution(solution), m_registry(registry), m_view(view) {
    // 20260909 ZJH 构造函数不碰视图：宿主可能还在拼版面（PreviewStrip 的 HALCON 窗口要等第一次 show 才有句柄），
    // 这一刻去调 setRegionBarMode/setFrozen 之类只会在没准备好的窗口上白跑一趟
}

// 20261031 ZJH 设宿主的三个钩子：锁界面、提交 ROI、写提示
void NodeSetupController::setHooks(LockUiFn fnLock, ApplyRoiFn fnApplyRoi, HintFn fnHint) {
    // 20260909 ZJH std::move 而不是拷贝：闭包捕获的是宿主窗口的 this 与几个部件指针，拷一份没有意义
    // （同 FlowEditController::setApplyTopology 的既有写法）
    m_fnLock     = std::move(fnLock);
    m_fnApplyRoi = std::move(fnApplyRoi);  // 20261031 ZJH 提交 ROI 的钩子
    m_fnHint     = std::move(fnHint);      // 20261031 ZJH 写提示区的钩子
}

// 20261031 ZJH 设当前作用的工位与节点，真换目标时先把进行中的交互收掉
void NodeSetupController::setTarget(const QString& strStation, const QString& strNode) {
    // 20260909 ZJH 目标没变就什么都不做——宿主每次刷新面板都会调一次，无谓地把"换目标"的收尾逻辑跑一遍
    // 会把正常的会话误伤掉
    if (m_strTargetStation == strStation && m_strTargetNode == strNode) return;
    // 20260909 ZJH 真换目标而图上还有交互在跑：先收干净。会话按旧节点收尾（m_session 自己钉着工位/节点）、
    // 界面却已经指着新节点，两边说的不是同一件事；drawing object 与静态底图也会挂在错的上下文里
    if (sessionActive()) cancelAll();
    m_strTargetStation = strStation;  // 20261031 ZJH 记下新工位
    m_strTargetNode    = strNode;     // 20261031 ZJH 记下新节点
}

// 20261031 ZJH 是否有图上交互正在进行：区域会话或 ROI 编辑
bool NodeSetupController::sessionActive() const {
    // 20260909 ZJH 三种"图上交互进行中"合成一个判据：宿主要问的从来都是"现在能不能动画面/能不能开另一个
    // drawing object"，把三个标志摆在宿主那边各判各的，迟早出现某一处漏判一种
    return m_session.active() || m_view.roiEditing();   // 20260920 ZJH 「检视」已删
}

// 20261031 ZJH 取消进行中的一切交互并把界面收回去
void NodeSetupController::cancelAll() {
    // 20260909 ZJH 两种态互斥（onPropButton 的重入闸保证同时只有一种在跑），按"最外层的先收"的顺序判：
    // 区域会话 → 光有一个 ROI 编辑挂着。endRoiEdit(false) 会同步走到 onRoiEditCancelled 完成收尾
    // 20260920 ZJH 原来这一串的第一支是「检视」，随检视一起删了——删的时候要把这里的 else if 提成 if，
    // 否则就是一个悬空的 else（编译期会报，但同类改动里漏掉 else 链首的情况值得在此留一句）
    if (m_session.active()) endRegionSession();
    else if (m_view.roiEditing()) m_view.endRoiEdit(false);  // 20261031 ZJH 没有会话但有 ROI 编辑挂着，按取消收尾
}

// 20261031 ZJH 设取弹框父窗口的取值器
void NodeSetupController::setParentWidgetFn(ParentWidgetFn fn) {
    m_fnParentWidget = std::move(fn);  // 20261031 ZJH 存起来，每次弹框时现问
}

// 20261031 ZJH 取弹框的父窗口，没设取值器时为空
QWidget* NodeSetupController::dialogParent() const {
    // 20260909 ZJH 修复轮 1（I2）：九处 QMessageBox 的父窗口收在一处取。钩子没设（单元测试 / 还没接线的
    // 宿主）返回 nullptr，行为与修复前一致——弹框作为顶层窗口摆出来，不会因为少接一根线就弹不出来
    return m_fnParentWidget ? m_fnParentWidget() : nullptr;
}

// 20261031 ZJH 往宿主提示区写一句，钩子为空时什么都不做
void NodeSetupController::hint(const QString& strText, bool bError) {
    // 20260909 ZJH 提示区钩子的空指针守卫收在一处：四条链里有二十来处要写提示，逐处写 if (m_fnHint) 只会
    // 让搬过来的代码与原文对不上行
    if (m_fnHint) m_fnHint(strText, bError);
}

// ============================================================================
// 训练链（原 FlowEditController::trainCurrentNode / bumpTrainRequest / nodeParam / loadRefImage，逐字搬）
// ============================================================================

bool NodeSetupController::trainCurrentNode(QString* pErr, QString* pRefPath, bool* pUnchanged) {
    if (pUnchanged) *pUnchanged = false;                                         // 20261007 ZJH P2-5a 复审 Minor 5：先当输入变了
    // 20260904 ZJH 训练链只对"面板当前正看着的节点"生效——训练按钮就长在这个节点的参数树里，天然对应
    // 面板此刻的 station()/node()，不需要另外记一份"正在训练哪个节点"
    // 20260909 ZJH U1-d Task 4：面板此刻是谁由宿主经 setTarget 告知（编辑器传 PropertyPanel 的 station()/node()，
    // 设置窗口传它自己那一个节点），本类不认识属性面板
    const QString strStation = m_strTargetStation;
    const QString strNode    = m_strTargetNode;  // 20261031 ZJH 训练目标节点
    // 20261007 ZJH P2-5a 评审 M3：宿主的写闸（模板设置窗口里按品种的 BV 节点不让训练）
    const QString strDeny = writeGuard(QStringLiteral("train"));
    if (!strDeny.isEmpty()) {                                                    // 20261007 ZJH 不让写
        if (pErr) *pErr = strDeny;                                               // 20261007 ZJH 交出原因
        return false;                                                            // 20261007 ZJH 什么都不写
    }

    // 20261007 ZJH P2-5a 复审 Minor 5：按品种的 BV 粗定位节点记下训练前的 refImage（内容命名：同一张图训两次得同一个文件名）
    const bool bContent = bvContentNamed();                                      // 20261007 ZJH 按品种的 BV 节点
    const QString strRefBefore = bContent ? nodeParam(strStation, strNode, QStringLiteral("refImage")) : QString();   // 20261007 ZJH 训练前的训练图

    // 20260917 ZJH 「画区域即训练」（用户 09-17）：写参考图 + 提交 refImage 抽成 saveWorkingImageAsReference，
    // onRoiEdited 提交模型区域前也走这半段；本函数 = 那半段 + 递增训练计数
    if (!saveWorkingImageAsReference(strStation, strNode, pErr, pRefPath)) return false;

    // 20261007 ZJH P2-5a 复审 Minor 5：输入没变（refImage 一字没变 = 同内容同摘要）——节点那边什么都不会变：训好的就是训好的，
    // 训失败的「同一份输入不反复重试」会一直报失败。递增一次 trainRequest：节点（按品种时）只把 editSlot 记的那一份**失败**的缓存作废、下一次用到时重试
    const bool bUnchanged = bContent && !strRefBefore.isEmpty() && nodeParam(strStation, strNode, QStringLiteral("refImage")) == strRefBefore;
    if (pUnchanged) *pUnchanged = bUnchanged;                                    // 20261007 ZJH 交出

    // 20260907 ZJH SM Task 8：读旧计数 +1 提交这一段抽成 bumpTrainRequest——区域会话「完成」（onRegionFinish）
    // 写完 .hobj/setParam 之后也要提交同一个 trainRequest 计数，让形状匹配的 applyParams 按新的掩模/负区域重建模型
    // 20261007 ZJH P2-5a 评审 M1：按品种的 BV 粗定位节点**不递增**——节点见到训练计数变了就把全部品种的缓存作废、各品种下一次用到时在产线帧里重训；
    // 训练图按内容命名（评审 M2），内容变了文件名就变，写回品种模板时节点按训练输入摘要只让这一份失效，用不着计数
    // 20261007 ZJH P2-5a 复审 Minor 5 订正：输入没变时递增一次——节点那边按品种时只重试失败的那一份（D-210），不再作废全部品种
    if ((!bContent || bUnchanged) && !bumpTrainRequest(strStation, strNode, pErr)) return false;

    // 20260904 ZJH 两次提交都成功：面板里显示的 refImage/trainRequest 两行此刻还停在提交前的旧值
    // （PropertyModel 不会自己感知外部对 m_solution 的改动），refresh() 让它重新从方案读一遍
    // 20260909 ZJH U1-d Task 4：本类不认识属性面板，改发 paramsChanged 让宿主去 refresh()
    emit paramsChanged();
    // 20261007 ZJH P2-5a 复审 Minor 5：输入没变如实说（原来照样说「已提交训练请求」，用户以为重训了）
    if (bUnchanged) hint(tr("%1/%2 的训练图与参数都没变：没有重训（这一份上次若训练失败，下一轮按同一输入重试一次）").arg(strStation, strNode), false);
    else hint(tr("已提交训练请求 %1/%2，下一轮生效").arg(strStation, strNode), false);  // 20261031 ZJH 其余情况说已提交训练请求、下一轮生效
    return true;  // 20261031 ZJH 训练请求已提交
}

// 20261031 ZJH 把当前工作图存成参考图并提交 refImage，不递增训练计数
bool NodeSetupController::saveWorkingImageAsReference(const QString& strStation, const QString& strNode, QString* pErr, QString* pRefPath) {
    // 20260904 ZJH pFrame 即使 bHasFrame 为真也可能是空指针（桥的在途上限，RecordView.h 注释原文）；
    // HalconView::currentFrame() 直接透传它内部的 m_pFrame，同样可能为空。训练要把这一帧写成文件，没有像素
    // 数据就没什么好训练的，礼貌拒绝而不是解引用空指针崩掉
    // 20260909 ZJH U1-d Task 4：改问 ISetupView::workingImage()——编辑器的适配器返回的就是 currentFrame() 的
    // hoImage（没有帧时是一张未初始化的空图，行为等价），设置窗口返回它自己那张静态工作图。判空改用
    // HObject::IsInitialized()（同 HalconView::setEditRegion 判空区域的既有做法），空图上调 Width() 会抛
    const HalconCpp::HImage hoWork = m_view.workingImage();
    if (!hoWork.IsInitialized()) {  // 20261031 ZJH 没有可用的工作图
        if (pErr) *pErr = tr("当前没有可用的图，先让工位跑一帧或取消冻结");  // 20261031 ZJH 告诉调用方原因
        return false;               // 20261031 ZJH 无图可存
    }

    // 20260904 ZJH 两种路径分开算：写文件要磁盘上的真实绝对路径（HALCON WriteImage 认的是这个），存进方案的
    // 要相对 recipes 的相对路径（方案要能搬机器，读侧由 abi::resolveRecipePath 负责把它还原成绝对路径——
    // 那是 ShapeMatchTool::train()/run() 的活，本函数只管写这一侧）
    // 20260922 ZJH 配方层 P2：资产前缀跟着**当前配方**走（vision::assetPrefixOf 是唯一出处）。
    // 此前这里写死 "assets"，于是所有配方共用同一批模型文件——在 φ12 上重训一次，
    // φ8 那份当场被覆盖，「切回旧配方也能生产旧型号」就废了。
    // 老的整份方案取到的仍是 "assets"，与今天逐字相同
    const QString strAssetPrefix = vision::assetPrefixOf(m_solution);
    // 20261031 ZJH 参考图所在目录：配方目录下按资产前缀与工位分
    const QString strAssetDir = foundation::Paths::recipes() + QLatin1Char('/') + strAssetPrefix + QLatin1Char('/') + strStation;
    // 20260920 ZJH 多模板：文件名带上模板名，各存各的。空串（单模板）时**逐字回到老名字**——
    // 现场那些已经存在的 `<节点>.ref.png` 一张都不会失联。
    // 模板名来自用户输入，直接拼进路径不行：'/'、':'、'*' 这些在 Windows 上要么开出子目录、
    // 要么根本建不出文件。非字母数字与中日韩汉字一律换成 '_'，长度也截断（路径总长有上限）
    // 20260930 ZJH 这段换算抽成 templateFilePart()：掩模 / 负区域文件名也要同一口径（见 onRegionFinish）
    const QString strTplPart = templateFilePart();
    QString strRelPath  = QStringLiteral("%1/%2/%3%4.ref.png").arg(strAssetPrefix, strStation, strNode, strTplPart);   // 20261007 ZJH 按内容命名时下面改写
    QString strFullPath = foundation::Paths::recipes() + QStringLiteral("/") + strRelPath;  // 20261031 ZJH 参考图在磁盘上的绝对路径

    QString strDirErr;  // 20261031 ZJH 建目录失败的原因
    // 20260904 ZJH Paths::ensureDir 内部就是 QDir().mkpath()，比裸 mkpath 多一条错误文本可以往下传——
    // 建目录失败（只读介质 / 权限不足）时能告诉用户具体原因
    if (!foundation::Paths::ensureDir(strAssetDir, &strDirErr)) {
        if (pErr) *pErr = tr("创建参考图目录失败：%1").arg(strDirErr);  // 20261031 ZJH 交出建目录失败的原因
        return false;  // 20261031 ZJH 写不了参考图
    }

    // 20261007 ZJH P2-5a 评审 M2：按品种的 BV 粗定位节点按内容命名（<节点>.p<k>c<j>_<MD5 前 12>.ref.png，同导入口径 R-033）——
    // 原来按「品种 + 槽」固定名原地覆盖：拷品种得来的副本引用同一个文件，重训源品种就把副本的训练图换掉了（副本的摘要还认不出）。
    // 内容寻址之后文件不可变：重训生成新文件名，副本仍指着原来那份
    if (bvContentNamed()) {
        QString strFileName;                                                     // 20261007 ZJH 正式文件名
        // 20261031 ZJH 按内容命名写参考图，写成后交回正式文件名
        const bool bOk = writeContentNamed(strAssetDir, strNode + strTplPart, QStringLiteral(".ref.png"),
                                           [&hoWork](const QString& strTmp) { hoWork.WriteImage("png", 0, strTmp.toStdString().c_str()); },   // 20261007 ZJH 写临时文件
                                           &strFileName, pErr);
        if (!bOk) return false;                                                  // 20261007 ZJH 写不成：原因已交出
        strRelPath = QStringLiteral("%1/%2/%3").arg(strAssetPrefix, strStation, strFileName);   // 20261007 ZJH 方案里存相对路径
        strFullPath = foundation::Paths::recipes() + QStringLiteral("/") + strRelPath;   // 20261007 ZJH 绝对路径（回传给调用方）
    } else try {  // 20261031 ZJH 其余节点按固定名写，写盘异常在下面接住
        // 20260904 ZJH WriteImage("png", 0, path)：PNG 无损格式，第二个参数（压缩质量）对 PNG 无意义，HALCON
        // 接口要求给一个值，0 是文档示例里的写法；toStdString() 产生的临时对象在这一整条表达式求值期间存活，
        // c_str() 拿到的指针不会悬空
        hoWork.WriteImage("png", 0, strFullPath.toStdString().c_str());
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 写盘失败
        if (pErr) *pErr = tr("写参考图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));  // 20261031 ZJH 交出 HALCON 的错误信息
        return false;  // 20261031 ZJH 写参考图失败
    } catch (...) {    // 20261031 ZJH 兜底：其他任何异常
        // 20260904 ZJH 兜底捕获：对齐 HalconView.cpp 全文件的 catch 习惯（HException + (...) 两段式）。这里在
        // Qt 槽的调用链最深处（onPropButton → trainCurrentNode），任何没被前一个 catch 接住的异常一旦穿出这个
        // 函数就会一路穿过 Qt 的事件循环——那是未定义行为，通常直接终止进程；不明种类的异常也要有明确处理
        if (pErr) *pErr = tr("写参考图失败：未知异常");
        return false;  // 20261031 ZJH 写参考图失败
    }

    // 20260904 ZJH 两次提交，任一失败都要报出来：第一次只是把参考图路径记进方案，真正的建模发生在
    // trainRequest 那一次（形状匹配算子 applyParams 里的逻辑），所以第一次失败就不用再试第二次
    QString strErr1;
    QStringList lstFixes1;  // 20261031 ZJH 写参数时被钳位修正的说明，这里不用
    // 20261031 ZJH 把参考图相对路径写进节点参数
    if (!m_solution.setParam(strStation, strNode, QStringLiteral("refImage"), strRelPath, m_registry, &strErr1, &lstFixes1)) {
        // 20260917 ZJH 大图训练失败复盘：训练链的失败原来只弹框、不落日志，事后排查时日志里一行都没有。两处失败都记 WARN
        QZ_LOGW("NodeSetup", QStringLiteral("训练 %1/%2 失败——提交参考图路径被拒：%3").arg(strStation, strNode, strErr1));
        if (pErr) *pErr = tr("提交参考图路径失败：%1").arg(strErr1);  // 20261031 ZJH 交出被拒的原因
        return false;  // 20261031 ZJH 参考图没登记进方案
    }

    // 20260904 ZJH 把写出去的那张参考图的绝对路径回传给调用方，弹框里点名到文件，用户不用去文件管理器里翻
    if (pRefPath) *pRefPath = strFullPath;
    return true;  // 20261031 ZJH 参考图已存好并登记
}

// 20261031 ZJH 把节点的训练计数加一并提交，让算子按新输入重建模型
bool NodeSetupController::bumpTrainRequest(const QString& strStation, const QString& strNode, QString* pErr) {
    // 20260907 ZJH SM Task 8：从 trainCurrentNode 抽出（原先内联在它的函数体里）。逻辑与注释基本照搬，唯一改动是下面
    // setParam 失败分支的错误文案补了"掩模/负区域"字样——这段现在不止训练链一处调，onRegionFinish 完成掩模/
    // 负区域编辑后也会走到这里。旧值取"这个节点当前生效的 trainRequest"，缺省 0。PropertyPanel 的公开接口
    // 没有把内部 PropertyModel 的取值能力转出来给外部查，这里等价地直接读同一份 m_solution 数据
    // （PropertyModel::reload 读的也是 pNode->params.value(key)），不是新开一条通路
    qint64 nOldTrainRequest = 0;
    if (const vision::StationDef* pStation = m_solution.station(strStation)) {  // 20261031 ZJH 找工位
        if (const vision::FlowNode* pNode = pStation->flow.node(strNode)) {     // 20261031 ZJH 找节点
            // 20261031 ZJH 读当前训练计数，没写过按 0
            nOldTrainRequest = pNode->params.value(QStringLiteral("trainRequest"), 0).toLongLong();
        }
    }

    QString strErr2;  // 20261031 ZJH 写参数失败的原因
    QStringList lstFixes2;  // 20261031 ZJH 钳位修正说明，这里不用
    // 20261031 ZJH 训练计数加一写回节点参数
    if (!m_solution.setParam(strStation, strNode, QStringLiteral("trainRequest"), nOldTrainRequest + 1, m_registry, &strErr2, &lstFixes2)) {
        // 20260904 ZJH 形状匹配的 applyParams 恰好在 trainRequest 这一次才真正建模（create_shape_model）；这里
        // 失败意味着 refImage/掩模/负区域已经落进方案但模型没建出来——不是"什么都没发生"，是"半成功"，错误文本
        // 原样透传，让用户知道是建模那一步的问题（参考图区域太小、图幅不对之类），而不是路径没写对
        // 20260917 ZJH 同上：建模那一步的失败（参数被拒 / HALCON 抛错）原来只弹框不落日志
        QZ_LOGW("NodeSetup", QStringLiteral("训练 %1/%2 失败——建模未执行：%3").arg(strStation, strNode, strErr2));
        if (pErr) *pErr = tr("提交训练计数失败（建模未执行）：%1").arg(strErr2);  // 20261031 ZJH 交出建模没执行的原因
        return false;  // 20261031 ZJH 提交失败
    }
    return true;       // 20261031 ZJH 已提交训练计数
}

// 20260909 ZJH U1-e B：本类这两个公开方法的**实现**已搬进 TemplateArtifacts.cpp（自由函数 nodeParamOf /
// loadNodeRefImage），这里只剩转调。为什么保留方法而不是让调用方直接用自由函数：它们是本类既有的公开 API
// （宿主与用例都可能在用），删掉是破坏性改动；而"留一份副本"必然与模板浏览窗那边分叉——同一个节点的
// refImage，两条读路径解释得不一样，就是不报错的假模板。二选一取"保留签名、转调唯一实现"
QString NodeSetupController::nodeParam(const QString& strStation, const QString& strNode, const QString& strKey) const {
    return nodeParamOf(m_solution, strStation, strNode, strKey);  // 20261031 ZJH 转调唯一实现：读节点某个参数的字符串值
}

// 20261031 ZJH 读节点的参考图到 pOut，失败原因写进 pErr
bool NodeSetupController::loadRefImage(const QString& strStation, const QString& strNode,
                                        HalconCpp::HImage* pOut, QString* pErr) const {
    return loadNodeRefImage(m_solution, strStation, strNode, pOut, pErr);  // 20261031 ZJH 转调唯一实现
}

// ============================================================================
// ROI 在图编辑链（原 FlowEditController::onRoiEditRequested / enterRoiUi / finishRoiUi / unfreezeAfterRoi /
// onRoiEdited / onRoiEditCancelled，逐字搬；恢复 S1-b Ruling 15 与终审 C3）
// ============================================================================

void NodeSetupController::onRoiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi) {
    // 20260908 ZJH 裁定 T8-1：会话/检视期属性面板仍可交互（只锁了画布选中），若该节点还有别的 Roi 型参数
    // （如形状匹配的 modelRoi），点它的「在图上编辑」会顶掉会话正占用的 drawing object 或另开一个编辑态——
    // 会话期只准会话自己开 drawing object，这里先拒绝，不让 beginRoiEdit 有机会跑
    if (m_session.active()) {
        hint(tr("请先完成或取消当前的区域编辑"), true);  // 20261031 ZJH 提示先收尾区域编辑
        return;  // 20261031 ZJH 不开 ROI 编辑
    }
    // 20260904 ZJH PropertyPanel::roiEditRequested：用户点了某个 Roi 行的「在图上编辑」。先把 drawing object
    // 挂上去，记住编辑目标与自动冻结都排在它之后——理由见下面 if 块里的注释（Ruling 15 ①）
    m_view.beginRoiEdit(strShape, roi);
    // 20260904 ZJH 只在真正进入编辑态时才动界面——beginRoiEdit 可能同步失败（窗口未就绪 / ROI JSON 缺键 /
    // HALCON 异常）并同步 emit roiEditCancelled()，那种情况 onRoiEditCancelled 已经在这一句调用内部跑完，
    // 如果这里不加判断、无条件往下走，就会把它刚做完的复原原地撤销一遍
    if (!m_view.roiEditing()) return;
    // 20260904 ZJH Ruling 15 ①：这三个字段必须在 beginRoiEdit **之后**才赋值。beginRoiEdit 第一句就是
    // `if (m_pDrawing) endRoiEdit(false);`，它会同步走到 onRoiEditCancelled 把这三个字段清空——先赋值就会
    // 被自己清掉。可达路径：编辑期间再点一次别处的「在图上编辑」就是这条。字段被清空后「确定」会撞上
    // onRoiEdited 的空键提前返回，用户只得到一行日志，画好的框静默丢失
    m_strRoiKey = strKey;
    // 20260904 ZJH 终审 C3(a)：连同"这个键属于哪个工位的哪个节点"一起钉住。面板此刻正显示着这个 Roi 行，
    // 它的 station()/node() 就是发起编辑的那个节点；onRoiEdited 按这两个名字提交，不按提交那一刻的选中态——
    // 同名键（两把卡尺都有 measureRoi）会让"提交到当前选中节点"既通过校验又写错节点，是不会报错的配方损坏
    m_strRoiStation = m_strTargetStation;
    m_strRoiNode    = m_strTargetNode;  // 20261031 ZJH 钉住发起编辑时的节点
    enterRoiUi();                       // 20261031 ZJH 界面切到编辑态
}

// 20261031 ZJH 进入 ROI 编辑态：自动冻结画面、亮出确定取消、锁宿主界面、通知宿主
void NodeSetupController::enterRoiUi() {
    m_bRoiUiActive = true;  // 20261031 ZJH 记下界面确实被改过，收尾时要成对还原
    // 20260904 ZJH 在动的图上画框没法对齐：没冻结就自动冻结一下——用户此刻是要精确圈一个区域，画面还在
    // 随工位节拍换底图，手柄会跟着图跳，根本拖不准。同样排在 beginRoiEdit 之后（Ruling 15 ①/②）：上一次
    // 编辑被同步取消时 finishRoiUi 会解除本流程加的冻结，先冻就会被那一步撤销，第二次编辑反而落在活动画面上。
    // m_bRoiAutoFroze 记住"这次冻结是本流程加的"，编辑结束才知道该不该解——用户自己先按下的冻结不属于
    // 本流程，收尾时不能替他解开。PreviewStrip::setFrozen 内部已经同时管好视图与按钮态（QSignalBlocker），
    // 不像旧 MainWindow 那样要分别调 setChecked + setFrozen 两句
    if (!m_view.frozen()) {
        m_view.setFrozen(true);  // 20261031 ZJH 画面还在动就冻结
        m_bRoiAutoFroze = true;  // 20261031 ZJH 记住这次冻结是本流程加的
    }
    m_view.setRoiButtonsVisible(true);  // 20261031 ZJH 亮出确定与取消按钮
    // 20260904 ZJH 终审 C3(b)：编辑期间锁住画布的选中态。画布一直可点，用户换个节点再点「确定」就会走进
    // C3 描述的串台路径；锁上之后 FlowCanvas 会把选中原地退回并发 rejected，由提示区说明原因
    // 20260907 ZJH T4 评审提示补的两处：换工位与换帧这两个入口在编辑期都要关掉。修复轮 1（I3）起改走两个
    // 正式接口，不再 findChild 摸子部件——也不必再自己记"下拉原来可不可用"了：
    // EditorToolBar::setStationEnabled 内部与"工位数 > 1"取与，单工位方案里 finishRoiUi 传 true 回去它照样
    // 是禁用的（那份"记忆"放在调用方手里，中途 setStations 改了工位数就会拿着过期值去还原）
    // 20260907 ZJH 设计 §6.4「底部预览拉高」：ROI 手柄要拖得准就得有足够大的画面。
    // 20260909 ZJH U1-d Task 4：以上三件事（锁画布选中 / 禁工位下拉 / 把预览拉高）都只有**宿主窗口**做得到，
    // 合成一个 fnLock(true) 钩子；原来那几行连同"记下拉高前的份额、收尾原样还回去"的判断一并原样搬进
    // FlowEditController 的钩子实现里。设置窗口（Task 5）没有画布与工位下拉，传空钩子即可
    if (m_fnLock) m_fnLock(true);
    // 20260916 ZJH 「冻结」按钮已删（用户指令）：编辑期不再有可点的冻结键要禁用，画面由上面的自动冻结钉住
    // 20260909 ZJH 收尾：告诉宿主"图上交互开始了"（宿主据此禁启别的按钮）。排在最后——这一刻界面已经收拾成
    // 编辑态，宿主槽里再去读 frozen() 拿到的是最终值。
    // 20260909 ZJH 修复轮 1（C1）：实参写死 true，不再传 sessionActive()。本函数只在"确实进了某种图上交互"
    // 之后被调（三条链各自置好状态才调它），事实就是 true；与下面 finishRoiUi 写死 false 对称，两处都不再
    // 依赖"此刻各标志算出来是什么"——那正是 C1 的成因
    emit sessionStateChanged(true);
}

// 20261031 ZJH 退出 ROI 编辑态：解锁宿主、解冻、收起按钮、通知宿主，可重复调用
void NodeSetupController::finishRoiUi() {
    // 20260907 ZJH 前三步无条件做且都幂等（与旧 MainWindow 的收尾顺序一致）：解锁选中、把本流程加的冻结
    // 还回去、收起确定/取消。beginRoiEdit 同步失败那条路径上它们本来就没被打开过，重复关一次是 no-op
    // 20260909 ZJH U1-d Task 4：fnLock(false) 一并做了"解锁画布选中 + 恢复工位下拉 + 还原预览份额"三件事。
    // 原文里前者无条件、后两者在 m_bRoiUiActive 闸内——把它们并到一处不改变行为：这三件事都是幂等的。
    // 20260909 ZJH U1-d Task 6 修复轮 1（M2，注释订正）：原文接着写"分割条还原在宿主钩子里自带『记过份额才
    // 还原』的守卫（m_lstMidSizesBeforeRoi 用完即清）"——那说的是 Task 4 时唯一的宿主 FlowEditController 的实现细节，
    // 而 Task 6 之后编辑器已经不再当宿主、那个钩子连同它的份额记忆一起删掉了，现在的宿主 NodeSetupWindow
    // 传的是**空钩子**（它没有画布也没有工位下拉，画面本就占满左半边）。本处不假设钩子做了什么、更不假设
    // 宿主有分割条：fnLock 可空（`if (m_fnLock)`），实现方各自保证自己那份"锁/解"成对且幂等
    if (m_fnLock) m_fnLock(false);
    unfreezeAfterRoi();  // 20261031 ZJH 只解本流程加的那一次冻结
    m_view.setRoiButtonsVisible(false);  // 20261031 ZJH 收起确定与取消按钮
    // 20260907 ZJH 下面这步是"成对还原"——必须有过一次 enterRoiUi 才谈得上还原。beginRoiEdit 同步失败时
    // onRoiEditCancelled 也会走到这里。（20260916 冻结键已删，这里只剩标志还原）
    // 两张清单逐行对得上）
    m_bRoiUiActive = false;   // 20260916 ZJH 冻结键已删，这里只剩把"进入过 ROI 界面态"的标志还回去
    // 20260909 ZJH 收尾信号排在最后一句：此刻 unfreezeAfterRoi 已经把本流程加的冻结还掉了，宿主槽里读
    // frozen() 才是收尾后的真值——编辑器正是靠"未冻结"这个条件判断该不该退出本地结果态（Task 3 的 I3）。
    // 无条件发（含 m_bRoiUiActive 为假那条 beginRoiEdit 同步失败路径）：宿主收到一次多余的"没在交互了"
    // 是无害的，漏发一次却会让它停在编辑态的禁用界面上。
    // 20260909 ZJH 修复轮 1（C1，Critical）：实参必须写死 false，**不能**传 sessionActive()。
    // `HalconView::endRoiEdit` 先 emit roiEdited/roiEditCancelled、函数末尾才
    // `m_bRoiEditing = false`——直连槽是同步执行的，本函数在那次 emit 的调用栈里跑，此刻
    // `m_view.roiEditing()` **仍为真**，sessionActive() 于是恒真、发出去的是 true，宿主那句
    // `if (!bActive && m_bLocalResult && !frozen()) leaveLocalResult()` 永不成立 → Task 3 修复轮 1 的
    // I3（解冻出口统一）整条回退：编辑期试跑后点确定/取消，界面显示未冻结而 m_bLocalResult 还挂着，
    // onFlushed 永远早退、画面再也不动，就是那一幕"最像软件卡死"的假死。
    // 本函数是三条链**唯一**的收尾出口，走到这里"图上交互已经结束"就是事实，不必再去问各标志
    emit sessionStateChanged(false);
}

// 20261031 ZJH 把本流程自动加的冻结解掉，用户自己按下的不动
void NodeSetupController::unfreezeAfterRoi() {
    // 20260904 ZJH Ruling 15 ②：ROI 编辑收尾时把"本流程自动加的冻结"还回去，与 Ruling 14 的切工位解冻同款。
    // 不还的话画面在编辑结束后仍然是死的：底图与叠加一起冻住，整块预览一动不动，唯一线索是那个按下去的
    // 「冻结」按钮——这是走查里最像"软件卡死"的一刻。
    // 只解本流程加的那一次：用户在点「在图上编辑」之前自己就按下了冻结时 m_bRoiAutoFroze 为假，那是他的
    // 选择，不替他解开。标志位用完即清，下一次编辑重新判断
    if (!m_bRoiAutoFroze) return;
    m_bRoiAutoFroze = false;  // 20261031 ZJH 标志用完即清
    // 20260909 ZJH 修复轮 1（I3）原文这里还有一句 `if (m_bLocalResult) leaveLocalResult();`——"本地结果态"
    // 是编辑器独有的状态（画布配色来自一次本地试跑），本类不认识它。改由 finishRoiUi 末尾的
    // sessionStateChanged(false) 通知宿主，宿主在槽里按 `!frozen()` 判断要不要退出本地结果态，
    // 那条修复（三条收尾路径统一出口）一字不少地保留下来
    m_view.setFrozen(false);   // 20260907 ZJH 按钮态由 PreviewStrip::setFrozen 内部一并掰回去：界面不能在模式上说谎（同 Ruling 14）
}

// 20261031 ZJH 视图按了确定：会话期加入一笔，否则按钉住的目标提交 ROI
void NodeSetupController::onRoiEdited(const QVariantMap& roi) {
    if (m_session.active()) {  // 20261031 ZJH 区域会话进行中
        // 20260907 ZJH 会话期的「确定」是「加入一笔」，不是提交 ROI 参数：转区域并入累计，界面留在会话里。
        // 必须在最上面短路——下面的 m_strRoiKey/finishRoiUi 那一套是给 PropertyPanel 的「在图上编辑」用的，
        // 会话期 m_strRoiKey 本就是空的（beginRegionSession 不碰它），走下去会撞上"没有记录在案的编辑目标"分支
        HalconCpp::HRegion shape; QString strErr;
        // 20261031 ZJH 把这一笔的图形转成区域，转不出来就提示并放弃这一笔
        if (!RegionEditSession::shapeToRegion(m_strSessionShape, roi, &shape, &strErr)) { hint(tr("图形无效：%1").arg(strErr), true); return; }
        // 20260919 ZJH 按这一笔的模式折进累计区域，**用完立刻复位成加入**——
        // 忘了复位的表现是用户擦过一次之后，后面每一笔都在擦，而界面上没有任何东西显示"当前是擦除模式"
        // 20260921 ZJH **画笔例外：模式保持不复位**（用户 09-21「像画笔一样直接画」）。
        // 画笔是连续动作，刷一笔复位一次等于每擦一下都要重新点一次「擦除」，那不叫画笔。
        // 上面那条"没有东西显示当前模式"的顾虑，在画笔下由提示行接住（onRegionNewShape 里写明当前是哪一种），
        // 而画笔本来就只在区域会话里、眼前就是刷出来的效果，看得见
        const RegionEditSession::StrokeMode mode = m_nextStroke;
        // 20261031 ZJH 不是画笔就把模式复位成加入
        if (m_strSessionShape != QStringLiteral("freehand")) m_nextStroke = RegionEditSession::StrokeMode::Add;
        m_session.addStroke(shape, mode);  // 20261031 ZJH 按模式折进累计区域
        refreshRegionOverlay();            // 20261031 ZJH 刷新图上的累计区域叠加
        // 20260921 ZJH 画笔刷完一笔之后**立刻回到采集态**，接着就能刷下一笔，不必每笔都点一次「新图形」。
        // 这是"像画笔一样"与"画一个图元"之间最后一处差别；没有它的话，刷十笔要点十次新图形
        if (m_strSessionShape == QStringLiteral("freehand")) {
            // 20261031 ZJH 画笔立刻重开采集态，带上笔宽
            m_view.beginRoiEdit(m_strSessionShape, {{QStringLiteral("brush"), m_view.regionBrushSize()}});
        }
        // 20261031 ZJH 区域编辑条上报这一笔是加入还是擦除、累计几笔
        m_view.setRegionInfo(tr("已%1 %2 笔").arg(
            mode == RegionEditSession::StrokeMode::Erase ? tr("擦除，共") : tr("加入，共"),
            QString::number(m_session.shapeCount())));
        return;  // 20261031 ZJH 会话期到此为止，不走下面的提交
    }
    // 20260904 ZJH HalconView::roiEdited：用户点了「确定」按钮触发 endRoiEdit(true)。走与手改数值同一条提交
    // 通路——PropertyPanel::applyRoi 内部转 commitFromEditor → PropertyModel::commit → Solution::setParam，
    // 钳制、拒绝、回显都在那一条线上，这里不重复处理
    // 20260904 ZJH 终审 C3(a)：先把发起时钉住的三元组取出来，再清成员——下面的 showNode/applyRoi 都可能
    // 再发信号绕回本类，成员必须在那之前就回到"没有进行中的 ROI 编辑"状态
    const QString strKey     = m_strRoiKey;
    const QString strStation = m_strRoiStation;  // 20261031 ZJH 取出钉住的工位
    const QString strNode    = m_strRoiNode;     // 20261031 ZJH 取出钉住的节点
    m_strRoiKey.clear();  // 20261031 ZJH 先清成员，下面的提交可能绕回本类
    m_strRoiStation.clear();                     // 20261031 ZJH 清钉住的工位
    m_strRoiNode.clear();                        // 20261031 ZJH 清钉住的节点
    finishRoiUi();        // 20261031 ZJH 界面收回到非编辑态
    if (strKey.isEmpty()) {                      // 20261031 ZJH 没有记录在案的编辑目标
        // 20260904 ZJH 没有记录在案的编辑目标却收到了 roiEdited：理论不可能（beginRoiEdit 之前必然经过
        // onRoiEditRequested）。宁可丢掉这次结果也不猜一个目标，猜错就是把框写进别的节点
        QZ_LOGW("NodeSetup", QStringLiteral("忽略 roiEdited：没有记录在案的 ROI 编辑目标"));
        return;  // 20261031 ZJH 丢掉这次结果
    }
    // 20260904 ZJH 终审 C3(a) 的落点：提交必须打到"发起编辑时的那个节点"。实现选的是"先把面板指回记住的
    // 节点，再走 applyRoi"，而不是在这里直接调 Solution::setParam——后者要在窗口里另开一条写通路，把钳制
    // 回显、拒绝提示、Roi 摘要刷新、paramCommitted 全部重写一遍，"提交只有一条路"这条设计 §6.2 的约束就破了。
    // 20260909 ZJH U1-d Task 4：钉住的工位/节点随钩子一起交给宿主——"面板此刻指着谁""预览按哪个节点过滤"
    // 都只有宿主知道，那段比对与回指（含 C3(b) 画布选中锁生效时两者本就相同的说明）原样留在宿主的钩子里
    commitRoi(strStation, strNode, strKey, roi);   // 20260930 ZJH 方案 G：提交这一段抽成 commitRoi（松手就生效要在编辑中途反复提交）
}

// 20260930 ZJH 方案 G：把一个框提交到钉住的工位 / 节点 / 键——参考图核查（画区域即训练）+ 宿主的 ApplyRoiFn。
// 原是 onRoiEdited 的后半段；抽出来是因为调机态主界面「松手就生效」（用户 09-30 选 A）要在编辑**没结束**时一次次提交，
// 走的必须是同一条路（参考图那道核查不能漏）
void NodeSetupController::commitRoi(const QString& strStation, const QString& strNode, const QString& strKey, const QVariantMap& roi) {
    if (strKey.isEmpty() || roi.isEmpty()) return;   // 没有目标 / 空框：不写（空框写进去就是把区域清空，见 HalconView 终审 I4）
    // 20261007 ZJH P2-5a 评审 M3：宿主的写闸（模板设置窗口里按品种 BV 节点的模板框只读）
    const QString strDeny = m_fnWriteGuard ? m_fnWriteGuard(strStation, strNode, strKey) : QString();
    if (!strDeny.isEmpty()) {                                                    // 20261007 ZJH 不让写
        hint(strDeny, true);                                                     // 20261007 ZJH 提示区红字
        return;                                                                  // 20261007 ZJH 什么都不写
    }
    // 20260917 ZJH 「画区域即训练」（用户 09-17 对照基恩士：画完搜索对象就出轮廓，没有"先点训练"这一步）。#3111 的现场就是
    // 这条路：参考图还是 640×512 的示例图，用户在 20 MP 工作图上画区域，属性表一提交算子按旧参考图重训、区域整个出界。
    // 模板类节点（规格里有 refImage）提交模型区域前先核参考图：未设 / 文件不在 / 图幅与当前工作图不同，先把当前工作图存成
    // 参考图再提交区域；图幅相同就不动它——用户特意留的金样参考图不能被顺手换掉，要换走「训练」按钮。
    // 顺序必须是先参考图后区域：反过来第一次重训会拿新区域套旧参考图，先报一次出界再被第二次覆盖
    if (strKey == QStringLiteral("modelRoi") && nodeHasReferenceImage(strStation, strNode)) {
        // 20261031 ZJH 核对参考图：未设、文件不在或图幅不同都要刷新
        const RefCheck chk = checkReferenceImage(m_solution, strStation, strNode, m_view.workingImage());
        if (chk.why != RefRefresh::None) {  // 20261031 ZJH 参考图需要刷新
            QString strSaveErr, strRefPath;  // 20261031 ZJH 存图失败的原因与写出的路径
            if (saveWorkingImageAsReference(strStation, strNode, &strSaveErr, &strRefPath)) {  // 20261031 ZJH 先把当前工作图存成参考图
                // 20261031 ZJH 记一条日志说明为什么换了参考图
                QZ_LOGI("NodeSetup", QStringLiteral("画区域即训练：%1，已把当前工作图存成参考图 %2（%3/%4）").arg(chk.strText, strRefPath, strStation, strNode));
                emit paramsChanged();   // 面板里 refImage 那一行与模板窗格都要跟上
                hint(tr("%1，已把当前工作图存成参考图").arg(chk.strText), false);  // 20261031 ZJH 提示区说已换参考图
            } else {                    // 20261031 ZJH 存图失败
                // 存不下来（写盘失败 / 路径被拒）不拦区域提交：区域本身合法，算子那边会按自己的口径报"参考图不对"
                QZ_LOGW("NodeSetup", QStringLiteral("画区域即训练：%1，存参考图失败：%2（%3/%4）").arg(chk.strText, strSaveErr, strStation, strNode));
                hint(tr("%1，存参考图失败：%2").arg(chk.strText, strSaveErr), true);  // 20261031 ZJH 提示区红字说失败原因
            }
        }
    }
    if (m_fnApplyRoi) m_fnApplyRoi(strStation, strNode, strKey, roi);  // 20261031 ZJH 交宿主走唯一的提交路
}

// 20261031 ZJH 资产文件名里的模板名片段，单模板为空串
QString NodeSetupController::templateFilePart() const {
    // 20260920 ZJH（原在 saveWorkingImageAsReference 里，20260930 抽出来给掩模 / 负区域共用）
    // 单模板（空名）返回空串：文件名一个字都不变，现场已有的资产不失联
    // 20261007 ZJH P2-5a：BV 粗定位按品种的节点例外——它的顶层模板参数只是某个品种某个槽的编辑缓冲，各品种各槽的训练图必须各存各的。
    // 宿主没点名（模板设置窗口里直接训）时按节点的 editSlot 起名（p1c2）；连 editSlot 都没记过就每次一个新名字（时间戳）：
    // 用老的单模板名会让两份模板共用一个文件，后训的那份原地盖掉先训的，而路径没变、节点的懒训练缓存还认不出它变了
    if (m_strCurTemplate.isEmpty()) {                                                               // 20261007 ZJH 宿主没点名模板
        if (!bvContentNamed()) return QString();                                        // 20261007 ZJH 别的节点：老规矩
        const vision::StationDef* pDef = m_solution.station(m_strTargetStation);         // 20261007 ZJH 工位
        const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strTargetNode) : nullptr;   // 20261007 ZJH 节点（bvContentNamed 已保证在）
        BvSlotRef r;                                                                     // 20261007 ZJH 记的编辑目标
        if (pNode && bvSlotFromText(pNode->params.value(bvKeyEditSlot()).toString(), &r) && r.nProduct >= 0) return QStringLiteral(".") + bvSlotFileTag(r);  // 20261007 ZJH 记过：按它起名
        // 20261007 ZJH 不知道是哪一份：不带片段——文件名后面还要接内容摘要（评审 M2），不同内容不会撞名，同内容共用一份正是要的
        return QString();
    }
    // 模板名来自用户输入，直接拼进路径不行：'/'、':'、'*' 这些在 Windows 上要么开出子目录、要么根本建不出文件。
    // 非字母数字（中日韩汉字算字母）与 '-'、'_' 以外的一律换成 '_'，长度截到 40（路径总长有上限）
    QString strSafe;   // 能进文件名的模板名
    for (const QChar& ch : m_strCurTemplate) {       // 20261031 ZJH 逐字符检查模板名
        // 20261031 ZJH 字母数字与短横、下划线保留，其余换成下划线
        strSafe += (ch.isLetterOrNumber() || ch == QLatin1Char('-') || ch == QLatin1Char('_')) ? ch : QLatin1Char('_');
    }
    return QStringLiteral(".") + strSafe.left(40);   // 形如 ".模板2"，接在节点名后面
}

// 20261031 ZJH 目标节点是否按品种的 BV 粗定位，这类资产按内容命名
bool NodeSetupController::bvContentNamed() const {
    const vision::StationDef* pDef = m_solution.station(m_strTargetStation);             // 20261007 ZJH 工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strTargetNode) : nullptr;   // 20261007 ZJH 节点
    return pNode && pNode->strType == bvRoughLocateType()                                // 20261007 ZJH BV 粗定位
           && !pNode->params.value(bvKeyProducts()).toString().trimmed().isEmpty();      // 20261007 ZJH 且按品种
}

// 20261031 ZJH 由资产文件路径推出对应的模型摘要文件路径，认不出返回空串
QString NodeSetupController::modelCacheOf(const QString& strAssetPath) {
    // 20261025 ZJH 资产文件名 = <节点><模板名片段><后缀>；形状匹配的模型主干 = 参考图去掉最后一个扩展名（ShapeMatchTool::assetStemOf）= <节点><模板名片段>.ref
    for (const QString& strSuffix : {QStringLiteral(".ref.png"), RegionEditSession::fileSuffix(RegionEditSession::Kind::Mask), RegionEditSession::fileSuffix(RegionEditSession::Kind::Clutter)}) {
        // 20261031 ZJH 去掉资产后缀，换成模型摘要后缀
        if (strAssetPath.endsWith(strSuffix)) return strAssetPath.left(strAssetPath.size() - strSuffix.size()) + QStringLiteral(".ref.model.json");
    }
    return QString();   // 20261025 ZJH 认不出：没有要作废的
}

// 20261031 ZJH 列出这个节点会被原地覆盖的资产文件：参考图、掩模、负区域
QStringList NodeSetupController::inPlaceAssetFiles(const QString& strStation, const QString& strNode) const {
    const vision::StationDef* pDef = m_solution.station(strStation);              // 20261025 ZJH 工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;    // 20261025 ZJH 节点
    if (!pNode) return {};                                                         // 20261025 ZJH 方案里没有：没有文件可言
    // 20261025 ZJH 按品种的 BV 粗定位节点按内容命名（同 bvContentNamed）：新内容新文件名，旧的不动——不用快照
    if (pNode->strType == bvRoughLocateType() && !pNode->params.value(bvKeyProducts()).toString().trimmed().isEmpty()) return {};
    // 20261025 ZJH 与 saveWorkingImageAsReference / onRegionFinish 同一口径：<配方>/<资产前缀>/<工位>/<节点><模板名片段><后缀>
    // 20261025 ZJH 评审 8：模板名片段不靠控制器此刻的目标（templateFilePart 在没点名模板时按目标判 BV——目标可能还是上一个节点）
    const QString strTpl = m_strCurTemplate.isEmpty() ? QString() : templateFilePart();
    // 20261031 ZJH 资产路径的公共前半段：配方目录、资产前缀、工位、节点名与模板片段
    const QString strBase = foundation::Paths::recipes() + QLatin1Char('/') + vision::assetPrefixOf(m_solution) + QLatin1Char('/') + strStation
                            + QLatin1Char('/') + strNode + strTpl;
    // 20261031 ZJH 拼出参考图、掩模、负区域三个绝对路径
    return {strBase + QStringLiteral(".ref.png"), strBase + RegionEditSession::fileSuffix(RegionEditSession::Kind::Mask),
            strBase + RegionEditSession::fileSuffix(RegionEditSession::Kind::Clutter)};
}

// 20261031 ZJH 按内容命名写一份资产：先写临时文件，再按内容摘要起正式名
bool NodeSetupController::writeContentNamed(const QString& strDir, const QString& strStem, const QString& strSuffix,
                                            const std::function<void(const QString& strTmpPath)>& fnWrite, QString* pFileName, QString* pErr) const {
    // 20261007 ZJH 临时文件与正式文件同目录（改名是同卷原子操作）；名字带随机串，并发 / 残留都不撞
    const QString strTmp = strDir + QLatin1Char('/') + strStem + QStringLiteral(".tmp-")
                         + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8) + strSuffix;   // 20261007 ZJH 临时文件（后缀照正式的：HALCON 按扩展名认格式）
    try {  // 20261031 ZJH 写临时文件可能抛异常，下面接住
        fnWrite(strTmp);                                                         // 20261007 ZJH 写临时文件
    } catch (HalconCpp::HException& e) {                                         // 20261007 ZJH HALCON 写盘失败
        QFile::remove(strTmp);                                                   // 20261007 ZJH 半截文件删掉
        if (pErr) *pErr = tr("写资产文件失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));   // 20261007 ZJH 交出原因
        return false;                                                            // 20261007 ZJH 失败
    } catch (...) {                                                              // 20261007 ZJH 不明异常也不许穿出界面槽
        QFile::remove(strTmp);                                                   // 20261007 ZJH 半截文件删掉
        if (pErr) *pErr = tr("写资产文件失败：未知异常");                        // 20261007 ZJH 交出原因
        return false;                                                            // 20261007 ZJH 失败
    }
    QFile fTmp(strTmp);                                                          // 20261007 ZJH 读回算摘要
    if (!fTmp.open(QIODevice::ReadOnly)) {                                       // 20261007 ZJH 读不回来
        QFile::remove(strTmp);                                                   // 20261007 ZJH 删掉
        if (pErr) *pErr = tr("读回刚写的资产文件失败：%1").arg(fTmp.errorString());   // 20261007 ZJH 交出原因
        return false;                                                            // 20261007 ZJH 失败
    }
    const QByteArray baMd5 = QCryptographicHash::hash(fTmp.readAll(), QCryptographicHash::Md5);   // 20261007 ZJH 内容摘要
    fTmp.close();                                                                // 20261007 ZJH 关掉（Windows 下开着改不了名）
    const QString strHex = QString::fromLatin1(baMd5.toHex()).left(12);          // 20261007 ZJH 前 12 位（同导入口径 R-033）
    const QString strName = strStem + QLatin1Char('_') + strHex + strSuffix;     // 20261007 ZJH 正式文件名
    const QString strFinal = strDir + QLatin1Char('/') + strName;                // 20261007 ZJH 正式路径
    if (QFile::exists(strFinal)) {   // 20261007 ZJH 同名已在：同内容就直接用（从不覆盖）
        QFile fOld(strFinal);                                                    // 20261007 ZJH 已有的那份
        const bool bSame = fOld.open(QIODevice::ReadOnly) && QCryptographicHash::hash(fOld.readAll(), QCryptographicHash::Md5) == baMd5;   // 20261007 ZJH 内容相同
        fOld.close();                                                            // 20261007 ZJH 关掉（Windows 下开着换不了）
        if (bSame) {                                                             // 20261007 ZJH 同内容：直接用
            QFile::remove(strTmp);                                               // 20261007 ZJH 临时文件不要了
        } else {  // 20261031 ZJH 同名而内容不同，是坏文件
            // 20261007 ZJH P2-5a 复审 Minor 6：文件名就是内容摘要，名字对得上而内容对不上 = 这份文件坏了（半截拷贝 / 被手工改过）——
            // 引用它的每一份模板都会按坏文件训。用刚写好的临时文件**原子替换**它（同卷改名，替换中途断电也只会是旧的或新的一份）；
            // 不走 Qt 的「先删再拷」退路（那一段窗口里文件不存在，产线正好读它就是读不到）。替换失败如实报错
#ifdef _WIN32
            // 20261031 ZJH 用临时文件原子替换坏文件
            const bool bReplaced = ::MoveFileExW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(strTmp).utf16()),
                                                 reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(strFinal).utf16()),
                                                 MOVEFILE_REPLACE_EXISTING) != 0;   // 20261007 ZJH 同卷原子替换
            const QString strWhyNot = bReplaced ? QString() : QStringLiteral("Win32 错误 %1").arg(::GetLastError());   // 20261007 ZJH 失败原因（i18n: skip）
#else  // 20261031 ZJH 非 Windows 平台
            const bool bReplaced = std::rename(QFile::encodeName(strTmp).constData(), QFile::encodeName(strFinal).constData()) == 0;   // 20261007 ZJH POSIX rename 本就原子替换
            const QString strWhyNot = bReplaced ? QString() : QString::fromLocal8Bit(std::strerror(errno));   // 20261007 ZJH 失败原因
#endif
            if (!bReplaced) {                                                    // 20261007 ZJH 替换失败（文件被占用 / 没有权限）
                QFile::remove(strTmp);                                           // 20261007 ZJH 临时文件删掉
                if (pErr) *pErr = tr("资产文件 %1 内容已损坏，替换失败：%2").arg(strName, strWhyNot);   // 20261007 ZJH 交出原因
                return false;                                                    // 20261007 ZJH 失败
            }
            QZ_LOGW("NodeSetup", QStringLiteral("资产文件 %1 内容与文件名里的摘要不符（坏文件），已原子替换成正确内容").arg(strFinal));   // 20261007 ZJH 留痕
        }
    } else if (!QFile::rename(strTmp, strFinal)) {                               // 20261007 ZJH 改名失败
        QFile::remove(strTmp);                                                   // 20261007 ZJH 删掉
        if (pErr) *pErr = tr("资产文件改名失败：%1").arg(strFinal);              // 20261007 ZJH 交出原因
        return false;                                                            // 20261007 ZJH 失败
    }
    if (pFileName) *pFileName = strName;                                         // 20261007 ZJH 交出正式文件名
    return true;                                                                 // 20261007 ZJH 成功
}

// 20261031 ZJH 问宿主的写闸，返回不能写的原因，空串表示放行
QString NodeSetupController::writeGuard(const QString& strKey) const {
    return m_fnWriteGuard ? m_fnWriteGuard(m_strTargetStation, m_strTargetNode, strKey) : QString();   // 20261007 ZJH 没设 = 放行
}

// 20261031 ZJH 节点的算子规格里有没有参考图参数，即是否模板类节点
bool NodeSetupController::nodeHasReferenceImage(const QString& strStation, const QString& strNode) const {
    // 20260917 ZJH 按算子规格判，不按类型名硬编码：形状匹配 / 灰度匹配 / 形变匹配都声明了 refImage，将来再加模板类算子也自动纳入
    const vision::StationDef* pStation = m_solution.station(strStation);
    const vision::FlowNode* pNode = pStation ? pStation->flow.node(strNode) : nullptr;  // 20261031 ZJH 找节点，工位不在时为空
    if (!pNode) return false;  // 20261031 ZJH 节点不在就不是
    for (const abi::ParamSpec& sp : m_registry.paramSpecs(pNode->strType)) {            // 20261031 ZJH 逐条看这个算子的参数规格
        if (sp.strKey == QStringLiteral("refImage")) return true;                       // 20261031 ZJH 有参考图参数就是模板类节点
    }
    return false;  // 20261031 ZJH 规格里没有参考图参数
}

// 20261031 ZJH 视图按了取消或开编辑失败：清掉钉住的目标并收回界面
void NodeSetupController::onRoiEditCancelled() {
    // 20260907 ZJH 会话（或检视）期间丢弃这一笔（onRegionNewShape 重开一笔前先 endRoiEdit(false)、onRegionFinish
    // 收尾前也会走一次）不等于退出会话——那只是"这一笔没加入"，m_session 本身、静态底图、区域编辑条都还在，
    // 什么都不用做。真正退出会话走 onRegionCancel/onRegionFinish → endRegionSession，不经过这里
    if (m_session.active()) return;   // 20260920 ZJH 「检视」已删
    // 20260904 ZJH HalconView::roiEditCancelled：用户点了「取消」触发 endRoiEdit(false)；也可能是 beginRoiEdit
    // 自身失败（窗口未就绪 / ROI JSON 缺键 / HALCON 异常）时同步发出，或下一次 beginRoiEdit 顶部"先取消
    // 上一个"时发出。三种情况都只需要清掉三元组并把界面复原，不需要弹框——beginRoiEdit 内部已经用
    // QZ_LOGW 记过失败原因，为一次"没能进入编辑态"弹框只会打断用户
    // 20260904 ZJH 终审 C3：取消同样要把发起目标与画布锁一并解除，三个字段与锁必须同生共死，否则一次失败的
    // beginRoiEdit 会把画布选中永久锁死（用户再也切不了节点）
    m_strRoiKey.clear();
    m_strRoiStation.clear();  // 20261031 ZJH 清钉住的工位
    m_strRoiNode.clear();     // 20261031 ZJH 清钉住的节点
    finishRoiUi();            // 20261031 ZJH 界面收回到非编辑态
}

// 20260916 ZJH onFreezeToggled（图上编辑期把解冻弹回去的兜底）随「冻结」按钮一起删除：没有按钮就没有解冻动作可拦

// ============================================================================
// 掩模/负区域编辑会话（原 FlowEditController 的同名方法，逐字搬）：区域编辑条驱动 RegionEditSession 这个纯状态机，
// 「完成」把累计区域写成 .hobj、setParam 进方案、bumpTrainRequest 提交重训。会话期界面复用 ROI 编辑那一套
// enterRoiUi/finishRoiUi（同样要冻结画面、锁宿主界面），额外多了静态底图 + 编辑区域叠加
// ============================================================================

bool NodeSetupController::beginRegionSession(RegionEditSession::Kind kind) {
    const QString strStation = m_strTargetStation, strNode = m_strTargetNode;    // 20261031 ZJH 会话的工位与节点就是当前目标
    // 20261007 ZJH P2-5a 评审 M3：宿主的写闸（模板设置窗口里按品种 BV 节点的掩模只读）
    const QString strDeny = writeGuard(RegionEditSession::paramKey(kind));
    if (!strDeny.isEmpty()) {                                                    // 20261007 ZJH 不让写
        hint(strDeny, true);                                                     // 20261007 ZJH 提示区红字
        return false;                                                            // 20261007 ZJH 不进会话
    }
    QString strErr;  // 20261031 ZJH 读参考图失败的原因
    if (!loadRefImage(strStation, strNode, &m_hoSessionRef, &strErr)) {          // 20261031 ZJH 会话底图是节点的参考图
        // 20261031 ZJH 没有参考图就弹框请用户先训练
        QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), tr("请先点「训练」保存参考图（%1）").arg(strErr));
        return false;  // 20261031 ZJH 不进会话
    }
    HalconCpp::HRegion init;  // 20261031 ZJH 会话的初始区域，读盘上已有的那份
    bool bHasInit = false;    // 20261031 ZJH 是否读到了已有区域
    // 20261031 ZJH 盘上已有区域文件的绝对路径
    const QString strExisting = abi::resolveRecipePath(nodeParam(strStation, strNode, RegionEditSession::paramKey(kind)));
    if (!strExisting.isEmpty() && QFile::exists(strExisting)) {  // 20261031 ZJH 有路径且文件在才读
        try {                 // 20261031 ZJH 读文件可能抛异常
            init.ReadRegion(strExisting.toStdString().c_str());  // 20261031 ZJH 读入已有区域
            bHasInit = true;  // 20261031 ZJH 读到了
        } catch (HalconCpp::HException& e) {                     // 20261031 ZJH 读失败按空白开始
            // 20260908 ZJH 读失败（文件损坏/格式不对）不阻断会话——按空白开始，用户仍能重新画一遍；只记一条
            // 日志，不弹框打断，弹框会让用户以为"打不开就没法编辑了"
            QZ_LOGW("NodeSetup", QStringLiteral("读现有区域失败，按空白开始：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
        }
    }
    m_session.begin(kind, strStation, strNode, init, bHasInit);  // 20261031 ZJH 开始会话，带上种类、目标与初始区域
    m_strRoiStation = strStation;  // 20261031 ZJH 钉住会话的工位
    // 20260908 ZJH 复审订正：上一版注释误称"finishRoiUi/onFreezeToggled 等兜底路径认这两个字段"——查过两者
    // 都不读 m_strRoiStation/m_strRoiNode，会话期真正会碰它们的 onRoiEdited/onRoiEditCancelled 两处又都在
    // m_session.active() 分支里提前 return，读不到这里赋的值。这两行目前没有会话期消费者，钉住只是与
    // endRegionSession 清空它们成对、并与普通 ROI 编辑的三元组约定保持形状一致，为将来若有代码路径需要
    // "不看 m_session 也能查当前 ROI 编辑目标"留一个不是陈旧值的保证——如无这类需要，可以安全删掉
    m_strRoiNode = strNode;
    // 20260921 ZJH push 而不是 begin：会话铺的参考图是**叠在宿主工作图之上**的一层，
    // 结束时 popStaticImage 弹回工作图。改之前这里用 begin、endRegionSession 用 end，
    // 而 end 的语义是"退出静态图模式"——掩模编辑一结束预览就变黑，再也回不来
    m_view.pushStaticImage(m_hoSessionRef);
    enterRoiUi();  // 20261031 ZJH 界面切到编辑态
    m_view.setRoiButtonsVisible(false);   // 20260907 ZJH 区域会话用区域编辑条自己的按钮组，不是 ROI 的确定/取消
    m_view.setRegionBarMode(SetupRegionBar::Edit, RegionEditSession::title(kind));  // 20261031 ZJH 区域编辑条切到编辑模式，标题按种类
    // 20261031 ZJH 编辑条上说明是接着已有区域画，还是从头画
    m_view.setRegionInfo(bHasInit ? tr("已载入现有区域，可继续追加") : tr("选形状 → 新图形 → 拖好 → 加入"));
    refreshRegionOverlay();               // 20261031 ZJH 先把初始区域画上去
    return true;  // 20261031 ZJH 会话已开始
}

// 20261031 ZJH 按当前累计区域刷新图上的编辑区域叠加
void NodeSetupController::refreshRegionOverlay() {
    // 20260908 ZJH 修复轮 1 minor(c)：不必自己先判 empty() 再二选一——HalconView::setEditRegion 内部已经用
    // AreaCenter 判过空（空区域等价于 clearEditRegion()），这里传空的 accumulated()
    // 效果与调 clearEditRegion() 完全相同，没必要在这里重复一遍同样的判断
    // 20260929 ZJH 规范审查 P0-5：改用不抛的 tryAccumulated。这里是还原 / 撤销 / 清空 / 加入一笔之后的公共出口，全在界面槽里——
    // accumulated 一抛（某一笔是未初始化区域、HALCON 授权运行中到期）就穿过 Qt 事件循环，同一进程的产线跟着 terminate。
    // 算不出来时提示原因、画面保持上一次的叠加
    HalconCpp::HRegion hoAcc;   // 累计区域
    QString strErr;             // 算不出来的原因
    if (!m_session.tryAccumulated(&hoAcc, &strErr)) {  // 20261031 ZJH 算不出累计区域
        QZ_LOGW("NodeSetup", QStringLiteral("累计区域失败：%1").arg(strErr));  // 20261031 ZJH 记日志
        hint(tr("区域运算失败，画面没有更新：%1").arg(strErr), true);                 // 20261031 ZJH 提示区说画面没更新
        return;  // 20261031 ZJH 保留上一次的叠加
    }
    m_view.setEditRegion(hoAcc, RegionEditSession::fillColor(m_session.kind()));  // 20261031 ZJH 按种类配色画出累计区域
}

// 20261031 ZJH 区域编辑条点了新图形：按当前形状在图中央摆一个初始图形
void NodeSetupController::onRegionNewShape() {
    if (!m_session.active()) return;                     // 20261031 ZJH 不在会话里就不理
    if (m_view.roiEditing()) m_view.endRoiEdit(false);   // 上一笔没加入就丢掉
    m_strSessionShape = m_view.regionShape();            // 20261031 ZJH 记下这一笔选的形状
    double dH = 100, dW = 100;  // 20261031 ZJH 底图高宽，取不到时用 100
    try {                       // 20261031 ZJH 读底图尺寸可能抛异常
        dH = static_cast<double>(m_hoSessionRef.Height().L());  // 20261031 ZJH 底图高
        dW = static_cast<double>(m_hoSessionRef.Width().L());   // 20261031 ZJH 底图宽
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 读不到尺寸就用缺省值
        // 20260908 ZJH 会话底图理论上一定有效（beginRegionSession 已经 loadRefImage 成功才走到这里）；万一
        // Height()/Width() 仍然抛出，退到 100×100 的缺省画布尺寸算候选图形的初始位置，不让整个「新图形」失败
    }
    const double dCr = dH / 2, dCc = dW / 2, dR = std::min(dH, dW) / 4;  // 20261031 ZJH 初始图形放在图中央，半径取短边四分之一
    QVariantMap init;  // 20261031 ZJH 初始图形参数
    // 20261031 ZJH 按形状给初值：轴对齐矩形、旋转矩形、圆
    if (m_strSessionShape == QStringLiteral("rect1")) init = {{"r1", dCr - dR}, {"c1", dCc - dR}, {"r2", dCr + dR}, {"c2", dCc + dR}};
    else if (m_strSessionShape == QStringLiteral("rect2")) init = {{"row", dCr}, {"col", dCc}, {"phi", 0.0}, {"len1", dR}, {"len2", dR / 2}};  // 20261031 ZJH 旋转矩形
    else if (m_strSessionShape == QStringLiteral("circle")) init = {{"row", dCr}, {"col", dCc}, {"radius", dR}};  // 20261031 ZJH 圆
    // 20260921 ZJH 这两种不吃初始值（用户 09-21 新加）：
    //   · 全图填充 —— 图幅由视图按当前底图现算，这里给什么都没用；
    //   · 自由路径 —— 形状就是用户马上要拖出来的那条轨迹，没有"初始轨迹"这回事。
    // 列出来而不是让它们落进下面那个 else：落进去会拿到一份正多边形顶点，
    // 读代码的人会以为自由路径是从一个多边形改出来的
    else if (m_strSessionShape == QStringLiteral("fullimage")) init = {};
    // 20260921 ZJH 自由路径 = 画笔：初始值里只带**笔宽**（用户 09-21「可以调整画笔大小，默认 30PX」），
    // 形状本身是用户马上要拖出来的那条轨迹，没有"初始轨迹"这回事
    else if (m_strSessionShape == QStringLiteral("freehand")) init = {{QStringLiteral("brush"), m_view.regionBrushSize()}};
    else init = regularPolygonRoi(m_view.regionVertexCount(), dCr, dCc, dR);  // 20261031 ZJH 其余按多边形给正多边形顶点
    m_view.beginRoiEdit(m_strSessionShape, init);  // 20261031 ZJH 在图上开始编辑这一笔
    // 20260921 ZJH 自由路径按下「新图形」之后**还没有图元**（要等用户拖完才建），
    // 所以这里不能按 roiEditing() 判成功——它此刻为真是因为进了采集态，而不是因为画出了东西。
    // 提示也换成告诉他下一步该干什么
    if (m_strSessionShape == QStringLiteral("freehand")) {
        // 20260921 ZJH 画笔是**刷完就落下**，不再需要按「加入/擦除」。那两颗按钮在画笔下改成选**笔模式**，
        // 而且模式在连续几笔之间保持 —— 先点一次「擦除」，随后一路擦，正是用户要的那个用法
        hint(tr("按住左键在图上刷；松手即落下。当前是「%1」，点「加入」或「擦除」可换")
                 .arg(m_nextStroke == RegionEditSession::StrokeMode::Erase ? tr("擦除") : tr("加入")),
             false);
    } else if (!m_view.roiEditing()) {  // 20261031 ZJH 不是画笔却没进编辑态
        hint(tr("画不出图形（看日志）"), true);  // 20261031 ZJH 提示画不出来
    }
}

// 20261031 ZJH 区域编辑条点了加入：把手上这一笔并进累计区域
void NodeSetupController::onRegionAdd() {
    if (!m_session.active()) return;  // 20261031 ZJH 不在会话里就不理
    // 20260921 ZJH 画笔下这两颗按钮只**换笔模式**，不触发提交（用户 09-21「像画笔一样直接画」）。
    // 画笔是刷完就落下的，没有"待提交的图元"可以给 endRoiEdit —— 走下去只会撞上
    // 「先点新图形在图上画一笔」那句莫名其妙的拒绝。换完模式把提示行更新一下，
    // 让"现在是加入还是擦除"这件事在画笔下始终看得见
    if (m_strSessionShape == QStringLiteral("freehand")) {
        m_nextStroke = RegionEditSession::StrokeMode::Add;  // 20261031 ZJH 画笔下只把笔模式换成加入
        hint(tr("画笔已切到「加入」——按住左键在图上刷，松手即落下"), false);       // 20261031 ZJH 提示当前笔模式
        return;  // 20261031 ZJH 画笔不走提交
    }
    if (!m_view.roiEditing()) { hint(tr("先点「新图形」在图上画一笔"), true); return; }  // 20261031 ZJH 没有正在画的一笔就提示先画
    // 20260908 ZJH 修复轮 1 minor(e)：endRoiEdit(true) 同步触发 roiEdited → onRoiEdited 顶部的会话分支 add()，
    // 前后拍一次 shapeCount() 快照就能判断这一笔到底有没有真的进去——shapeToRegion 失败时 onRoiEdited 已经用
    // 更具体的原因提示过一次（"图形无效：%1"），这里只是兜底：万一有别的原因（比如 endRoiEdit 内部异常没能
    // 真正 emit 出 roiEdited）导致笔数没变而又没有任何提示，用户不该看着「什么都没发生」摸不着头脑
    const int nBefore = m_session.shapeCount();
    m_view.endRoiEdit(true);   // → roiEdited → onRoiEdited 顶部的会话分支负责真正加入
    if (m_session.shapeCount() == nBefore) hint(tr("这一笔没能加入（看日志）"), true);  // 20261031 ZJH 笔数没变说明没加进去，兜底提示
}

// 20261031 ZJH 区域编辑条点了擦除：把手上这一笔从累计区域里减掉
void NodeSetupController::onRegionErase() {
    if (!m_session.active()) return;  // 20261031 ZJH 不在会话里就不理
    // 20260921 ZJH 画笔下这两颗按钮只**换笔模式**，不触发提交（用户 09-21「像画笔一样直接画」）。
    // 画笔是刷完就落下的，没有"待提交的图元"可以给 endRoiEdit —— 走下去只会撞上
    // 「先点新图形在图上画一笔」那句莫名其妙的拒绝。换完模式把提示行更新一下，
    // 让"现在是加入还是擦除"这件事在画笔下始终看得见
    if (m_strSessionShape == QStringLiteral("freehand")) {
        m_nextStroke = RegionEditSession::StrokeMode::Erase;  // 20261031 ZJH 画笔下只把笔模式换成擦除
        hint(tr("画笔已切到「擦除」——按住左键在图上刷，松手即落下"), false);         // 20261031 ZJH 提示当前笔模式
        return;  // 20261031 ZJH 画笔不走提交
    }
    if (!m_view.roiEditing()) { hint(tr("先点「新图形」在图上画一笔要擦掉的范围"), true); return; }  // 20261031 ZJH 没有正在画的一笔就提示先画
    // 20260919 ZJH 与 onRegionAdd 逐字同款的"笔数快照"兜底（见那边的注释）：endRoiEdit 万一没能
    // 真正 emit 出 roiEdited，用户不该看着「什么都没发生」摸不着头脑
    const int nBefore = m_session.shapeCount();
    m_nextStroke = RegionEditSession::StrokeMode::Erase;  // 20261031 ZJH 下一笔按擦除折入
    m_view.endRoiEdit(true);  // 20261031 ZJH 确认这一笔，同步走到会话分支按擦除折入
    if (m_session.shapeCount() == nBefore) {              // 20261031 ZJH 笔数没变说明这一笔没进去
        // 20260919 ZJH 这一笔没进去 → 标志必须掰回来，否则它会挂到**下一笔**上，
        // 让用户点「加入」却得到擦除。一次性标志的风险全在这条失败路径上
        m_nextStroke = RegionEditSession::StrokeMode::Add;
        hint(tr("这一笔没能擦除（看日志）"), true);  // 20261031 ZJH 提示没擦成
    }
}

// 20261031 ZJH 区域编辑条点了还原：丢掉这一轮的全部笔，保留盘上原有那份
void NodeSetupController::onRegionRestore() {
    if (!m_session.active()) return;                     // 20261031 ZJH 不在会话里就不理
    if (m_view.roiEditing()) m_view.endRoiEdit(false);   // 手上没加入的那一笔一并丢掉
    m_session.restore();  // 20261031 ZJH 会话回到刚打开时
    refreshRegionOverlay();  // 20261031 ZJH 刷新叠加
    m_view.setRegionInfo(tr("已还原成刚打开时的样子"));             // 20261031 ZJH 编辑条上说明已还原
}

// 20261031 ZJH 撤销最后一笔，返回撤成没有
bool NodeSetupController::onRegionUndo() {
    if (!m_session.active()) return false;   // 20261031 ZJH 不在会话里就说没撤
    const bool bUndone = m_session.undo();   // 20261025 ZJH P2-b4a：撤没撤成
    if (!bUndone) hint(tr("没有可撤销的图形"), true);  // 20261031 ZJH 一笔都没有时提示
    refreshRegionOverlay();                    // 20261031 ZJH 刷新叠加
    return bUndone;  // 20261031 ZJH 交回撤没撤成
}

// 20261031 ZJH 区域编辑条点了清空：连同载入的原有区域一起清成空白
void NodeSetupController::onRegionClear() {
    if (!m_session.active()) return;  // 20261031 ZJH 不在会话里就不理
    m_session.clear();                // 20261031 ZJH 各笔与载入的初始区域都丢掉
    refreshRegionOverlay();           // 20261031 ZJH 刷新叠加
}

// 20261031 ZJH 区域编辑条点了完成：裁到图幅内、写盘、登记进方案、提交重训
void NodeSetupController::onRegionFinish() {
    if (!m_session.active()) return;                     // 20261031 ZJH 不在会话里就不理
    if (m_view.roiEditing()) m_view.endRoiEdit(false);   // 没加入的那一笔画好但没点「加入」，「完成」时一并丢弃
    const QString strStation = m_session.station(), strNode = m_session.node();  // 20261031 ZJH 会话钉住的工位与节点
    const RegionEditSession::Kind kind = m_session.kind();                       // 20261031 ZJH 掩模还是负区域
    // 20260908 ZJH 修复轮 1 minor(b)：title(kind).left(2) 对「负区域编辑」取前两字是「负区」，不是想要的
    // 「负区域」——单独给一张 Mask/Clutter → 短标签的表，提示文案统一用它
    const QString strKindLabel = kind == RegionEditSession::Kind::Clutter ? tr("负区域") : tr("掩模");

    // 20260908 ZJH 裁定 T8-2：落盘前把累计区域裁到参考图图幅内。算子侧 ShapeMatchTool::loadRegionFile
    // （ShapeMatchTool.cpp）要求掩模/负区域整个落在参考图内，越界会直接拒绝训练（"掩模超出参考图"）；
    // 如果编辑器原样写出一个越界的区域（比如某一笔的手柄拖到了图幅外），用户会先看到「已保存…」的成功提示，
    // 紧接着才在下一轮建模时被算子打回来——先裁到图幅、按裁剪后的区域判断是否为空、再写文件，不会产出一个
    // 必然被算子拒绝的文件
    // 20260929 ZJH 规范审查 P0-5：累计改用不抛的 tryAccumulated（原来直接调 accumulated，抛了就穿出这个界面槽）。
    // 算不出来就不保存：会话保持，用户可以撤销 / 清空后再点完成
    HalconCpp::HRegion hoOut;   // 累计区域（随后裁到参考图图幅内）
    QString strAccErr;          // 累计失败的原因
    if (!m_session.tryAccumulated(&hoOut, &strAccErr)) {  // 20261031 ZJH 算不出累计区域
        // 20261031 ZJH 记日志说明完成时累计失败
        QZ_LOGW("NodeSetup", QStringLiteral("完成%1时累计区域失败：%2").arg(strKindLabel, strAccErr));
        hint(tr("区域运算失败，%1没有保存：%2").arg(strKindLabel, strAccErr), true);  // 20261031 ZJH 提示没保存
        return;  // 20261031 ZJH 会话保持，用户可以再改
    }
    try {        // 20261031 ZJH 读尺寸与求交都可能抛异常
        const double dH = static_cast<double>(m_hoSessionRef.Height().L());  // 20261031 ZJH 参考图高
        const double dW = static_cast<double>(m_hoSessionRef.Width().L());   // 20261031 ZJH 参考图宽
        HalconCpp::HRegion full;  // 20261031 ZJH 整幅参考图的矩形
        full.GenRectangle1(0.0, 0.0, dH - 1.0, dW - 1.0);                    // 20261031 ZJH 生成整图矩形
        hoOut = hoOut.Intersection(full);  // 20261031 ZJH 累计区域裁到图幅内
    } catch (HalconCpp::HException& e) {   // 20261031 ZJH 裁剪失败按未裁剪的区域继续
        // 20260908 ZJH 会话底图理论上一定有效（beginRegionSession 已经 loadRefImage 成功才能进会话）；万一
        // Height()/Width()/Intersection 仍然抛出，按未裁剪的原始区域处理而不是让「完成」整个失败——用户仍能
        // 完成这次编辑，只是少了这一层越界保护（真越界的话算子那边下一轮训练照样会拒绝并给出原因）
        QZ_LOGW("NodeSetup", QStringLiteral("裁剪%1到参考图图幅失败，按未裁剪区域处理：%2").arg(strKindLabel, QString::fromUtf8(e.ErrorMessage().Text())));
    }
    double dTmpRow = 0, dTmpCol = 0;  // 20261031 ZJH 面积中心的输出，只为满足签名
    bool bEmptyAfterClip = true;   // 20260908 ZJH 判空必须用裁剪之后的 hoOut，不能再用 m_session.empty()（那是裁剪前的）
    // 20260929 ZJH 规范审查 P0-5：AreaCenter 也会抛，同样不许穿出界面槽；判不了空就不保存
    try {
        bEmptyAfterClip = hoOut.AreaCenter(&dTmpRow, &dTmpCol) <= 0;         // 20261031 ZJH 裁完面积为零就当空
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 判空失败
        const QString strWhy = QString::fromUtf8(e.ErrorMessage().Text());   // HALCON 原文（自带错误码）
        QZ_LOGW("NodeSetup", QStringLiteral("完成%1时判空失败：%2").arg(strKindLabel, strWhy));  // 20261031 ZJH 记日志
        hint(tr("区域运算失败，%1没有保存：%2").arg(strKindLabel, strWhy), true);                    // 20261031 ZJH 提示没保存
        return;  // 20261031 ZJH 不往下保存
    }

    // 20260922 ZJH 配方层 P2：同上，掩模与负区域也跟着当前配方走
    const QString strAssetPrefix = vision::assetPrefixOf(m_solution);
    // 20260930 ZJH 文件名带上当前模板名（templateFilePart，单模板为空串 = 逐字老名字）。原来不带：多模板时两份模板的
    // 掩模写进同一个 `<节点>.mask.hobj`，改第二份把第一份的文件盖掉，第一份在清单里仍指着它，下一轮按别人的掩模建模
    QString strRel = QStringLiteral("%1/%2/%3%4%5").arg(strAssetPrefix, strStation, strNode, templateFilePart(), RegionEditSession::fileSuffix(kind));   // 20261007 ZJH 按内容命名时下面改写
    const QString strFull = foundation::Paths::recipes() + QLatin1Char('/') + strRel;  // 20261031 ZJH 区域文件的绝对路径
    const bool bContent = bvContentNamed();   // 20261007 ZJH P2-5a 评审 M2：按品种的 BV 节点掩模按内容命名（不原地覆盖、不递增训练计数）
    QString strErr;         // 20261031 ZJH 失败原因
    QStringList lstFixes;   // 20260908 ZJH 与 trainCurrentNode/bumpTrainRequest 同款：setParam 第 7 参是 QStringList*，传局部变量的地址，不传 nullptr
    if (bEmptyAfterClip) {  // 20261031 ZJH 裁完是空的，等于取消这个区域
        // 20260907 ZJH 空区域「完成」= 取消掩模/负区域：键置空、删文件，算子按"没有"重训——不是报错，是用户
        // 明确表达"我不要这个区域了"（清空到底再点完成，或者整笔都画在图幅外、裁完变空）
        // 20260908 ZJH 修复轮 1 minor(a)：先 setParam 再删文件（原顺序反过来）——setParam 失败时磁盘上的旧
        // 文件还在、方案参数也还指着它，不会出现"参数指向一个已经被删掉的文件"这种比原样不动更糟的中间态；
        // 调换顺序后失败分支直接 return，文件都还没动
        if (!m_solution.setParam(strStation, strNode, RegionEditSession::paramKey(kind), QString(), m_registry, &strErr, &lstFixes)) {
            QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), strErr);  // 20261031 ZJH 参数清不掉就弹框说原因
            return;  // 20261031 ZJH 文件不动，原样返回
        }
        // 20261007 ZJH P2-5a 评审 M2：按内容命名的不删——别的品种 / 槽可能引用同一个文件（拷来的副本），留着无害（并入 B12 残留清理）
        if (!bContent && !QFile::remove(strFull) && QFile::exists(strFull)) {
            // 20260908 ZJH 删不掉不阻断——键已经置空，算子不会再读这个文件，删除只是清理磁盘空间；常见失败
            // 原因是文件被资源管理器/杀毒软件临时占用，记一条日志留痕，不弹框打断用户
            QZ_LOGW("NodeSetup", QStringLiteral("删除旧%1文件失败（不影响本次提交）：%2").arg(strKindLabel, strFull));
        }
    } else {  // 20261031 ZJH 区域不空，写文件并登记
        // 20261031 ZJH 先确保工位的资产目录存在
        if (!foundation::Paths::ensureDir(foundation::Paths::recipes() + QLatin1Char('/') + strAssetPrefix + QLatin1Char('/') + strStation, &strErr)) {
            QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), strErr);  // 20261031 ZJH 建不了目录就弹框
            return;       // 20261031 ZJH 不往下写
        }
        if (bContent) {   // 20261007 ZJH P2-5a 评审 M2：按内容命名（先写临时文件、按 MD5 起名、改名过去）
            QString strFileName;                                                 // 20261007 ZJH 正式文件名
            const QString strStem = strNode + templateFilePart();                // 20261007 ZJH 文件名主干
            const QString strSuffix = RegionEditSession::fileSuffix(kind);       // 20261007 ZJH 后缀（.mask.hobj / …）
            // 20261031 ZJH 按内容命名写区域文件，写不成就弹框
            if (!writeContentNamed(foundation::Paths::recipes() + QLatin1Char('/') + strAssetPrefix + QLatin1Char('/') + strStation, strStem, strSuffix,
                                   [&hoOut](const QString& strTmp) { hoOut.WriteRegion(strTmp.toStdString().c_str()); }, &strFileName, &strErr)) {   // 20261007 ZJH 写不成
                QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), strErr);   // 20261007 ZJH 同原来的失败口径
                return;                                                          // 20261007 ZJH 不往下做
            }
            strRel = QStringLiteral("%1/%2/%3").arg(strAssetPrefix, strStation, strFileName);   // 20261007 ZJH 方案里存相对路径
        } else {  // 20261031 ZJH 其余节点按固定名写
        try {  // 20261031 ZJH 写盘可能抛异常
            hoOut.WriteRegion(strFull.toStdString().c_str());   // 20260908 ZJH 写裁剪后的 hoOut，不是 m_session.accumulated() 原值
        } catch (HalconCpp::HException& e) {                    // 20261031 ZJH 写盘失败
            // 20261031 ZJH 弹框说写区域文件失败的原因
            QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), tr("写区域文件失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
            return;  // 20261031 ZJH 不往下登记
        }
        }   // 20261007 ZJH 老口径（固定名）收尾
        // 20261031 ZJH 把区域文件相对路径写进节点参数
        if (!m_solution.setParam(strStation, strNode, RegionEditSession::paramKey(kind), strRel, m_registry, &strErr, &lstFixes)) {
            QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), strErr);  // 20261031 ZJH 被拒就弹框说原因
            return;  // 20261031 ZJH 不往下提交重训
        }
    }
    // 20260907 ZJH 与训练链同一个约定（终审 I1）：setParam 成功只代表"参数进了方案"，真正的 create_shape_model
    // 在工位线程的 applyParams 里异步执行，这里只提交计数、不等结果——bumpTrainRequest 失败是"半成功"（区域文件
    // /参数已经落盘），提示但不回滚，用户可以再点一次「完成」重试（此时会话已重新读回刚写的文件当初始区域）
    QString strBumpErr;
    // 20261007 ZJH P2-5a 评审 M1：按品种的 BV 节点不递增训练计数（掩模文件名按内容变，写回品种模板时节点只让那一份失效）
    const bool bBumped = bContent || bumpTrainRequest(strStation, strNode, &strBumpErr);
    endRegionSession();     // 20261031 ZJH 会话收尾，界面退回
    emit paramsChanged();   // 20260909 ZJH U1-d Task 4：原 m_pProps->refresh()，本类不认识属性面板
    if (!bBumped) {         // 20261031 ZJH 训练计数没提交上去
        // 20260908 ZJH 修复轮 1 minor(b)：bumpTrainRequest 失败不能再说「已保存…并提交重训」——那句话在撒谎，
        // 区域文件/参数确实落盘了，但计数没提交上去，建模不会按新区域重跑。把失败原因摆出来
        hint(tr("已保存%1，但提交重训失败：%2").arg(strKindLabel, strBumpErr), true);
        return;  // 20261031 ZJH 不发会话完成信号
    }
    hint(tr("已保存%1并提交重训 %2/%3").arg(strKindLabel, strStation, strNode), false);  // 20261031 ZJH 全成功，提示已保存并提交重训
    // 20260909 ZJH U1-e B 修复轮 1（I2）：全成功才发。上面 !bBumped 那一支是"半成功"（区域文件与参数确实
    // 落盘了，但重训计数没提交上去），既有语义是"提示原因、请用户再点一次「完成」"——那一路发这条信号等于
    // 替用户把重训做掉，会把一次需要他察觉的失败悄悄抹平。排在 hint 之后：宿主接到就去跑本地运行，
    // 它的忙态提示会盖掉这句话，顺序反了用户连一眼都看不到（同训练链 runLocal 前缀的既有处理）
    emit regionSessionFinished(strKindLabel);
}

// 20261031 ZJH 区域编辑条点了取消或关闭：结束会话，不保存
void NodeSetupController::onRegionCancel() {
    // 20260907 ZJH 一个按钮两种文案：区域编辑条 Edit 模式下是「取消」，Inspect 模式下是「关闭」（PreviewStrip
    // 内部按 RegionBarMode 决定文案），两者发的都是同一个 regionCancel 信号——按"当前哪种模式在跑"分派
    if (m_session.active()) endRegionSession();
}

// 20261031 ZJH 结束区域会话，逐项撤销开始会话时做的事
void NodeSetupController::endRegionSession() {
    // 20260907 ZJH beginRegionSession 每一步的逆操作，成对出现：ROI 编辑（若还开着）→ 会话状态 → 编辑区域叠加 →
    // 静态底图 → 区域编辑条 → ROI 三元组钉住 → enterRoiUi 的界面收放。finishRoiUi 排最后：它内部会把
    // m_bRoiUiActive 判断过一遍再决定要不要真的做那几步"成对"还原，前面几步谁先谁后不影响它
    if (m_view.roiEditing()) m_view.endRoiEdit(false);
    m_session.end();  // 20261031 ZJH 结束会话状态
    // 20260919 ZJH 会话收尾时把"下一笔是擦除"这个一次性标志掰回缺省：它是会话内的临时态，
    // 留着会跨会话生效——下一次打开掩模编辑，第一笔「加入」会变成擦除
    m_nextStroke = RegionEditSession::StrokeMode::Add;
    m_view.clearEditRegion();  // 20261031 ZJH 撤掉编辑区域叠加
    m_view.popStaticImage();   // 20260921 ZJH 与 beginRegionSession 的 pushStaticImage 成对：弹回宿主的工作图
    m_view.setRegionBarMode(SetupRegionBar::Hidden, QString());  // 20261031 ZJH 收起区域编辑条
    m_strRoiStation.clear();   // 20261031 ZJH 清钉住的工位
    m_strRoiNode.clear();      // 20261031 ZJH 清钉住的节点
    // 20260908 ZJH 修复轮 1 minor(d)：会话底图与形状选择一起释放/清空——不留着上一个会话已经不代表任何东西
    // 的 HALCON 对象（同 HalconView::endStaticImage 处理 m_hoStatic 的既有风格），m_strSessionShape 清空后
    // 若哪天代码路径变化、误在会话外读到它，读到的是空串而不是上一个会话的陈旧形状名
    m_hoSessionRef = HalconCpp::HImage();
    m_strSessionShape.clear();  // 20261031 ZJH 清形状选择
    finishRoiUi();              // 20261031 ZJH 界面收回到非编辑态
}

// 20260920 ZJH beginInspect / endInspect 已整段删除（用户 09-20「取消检视」）。
// 删的理由与「不丢信息」的依据见 ShapeMatchParams.cpp 里那段注释；
// 它们读资产用的 loadTemplateArtifacts 留着——模板浏览窗还在用同一份，那才是这些信息现在的出口。

}
