#include "NodeSetupController.h"

#include "Logger.h"
#include "Paths.h"
#include "PathExpand.h"    // 20260907 ZJH SM Task 8：abi::resolveRecipePath——现有区域文件/参考图都存相对路径
#include "ViewGeometry.h"  // 20260909 ZJH U1-d Task 4：regularPolygonRoi——「新图形」选 polygon 时算初始顶点

#include <QFile>
#include <QJsonDocument>   // 20260908 ZJH SM Task 9：读 .model.json
#include <QJsonObject>     // 20260908 ZJH SM Task 9：同上
#include <QMessageBox>
#include <QWidget>   // 20260909 ZJH 修复轮 1（I2）：dialogParent() 返回 QWidget*，实现文件里要完整类型
#include <algorithm>       // 20260907 ZJH SM Task 8：onRegionNewShape 用 std::min 算初始候选图形半径

namespace quartz::ui {

namespace {
// 20260908 ZJH SM Task 9：与 src/06检测工具/02形状匹配/ShapeMatchTool.cpp 匿名命名空间内的同名函数逐字同一份；
// 算子是运行时加载的 DLL，界面不能链接它，只能各自留一份完全相同的实现——改这两个函数时务必去 ShapeMatchTool.cpp
// 同步改一遍，两处失配会导致检视叠加与运行时叠加各画各的
// 20260907 ZJH XLD 轮廓 → 折线图元；超过 500 点按步长抽稀（沿用旧实现）
QVector<abi::OverlayItem> contoursToOverlay(const HalconCpp::HXLDCont& cont, abi::OverlayColor color) {
    QVector<abi::OverlayItem> vec;
    const Hlong nObj = cont.CountObj();
    for (Hlong i = 1; i <= nObj; ++i) {
        HalconCpp::HTuple rows, cols;
        cont.SelectObj(i).GetContourXld(&rows, &cols);
        const Hlong n = rows.Length();
        if (n < 2) continue;
        const Hlong nStep = n > 500 ? n / 500 : 1;
        abi::OverlayItem item; item.kind = abi::OverlayKind::Polyline; item.color = color;
        for (Hlong k = 0; k < n; k += nStep) item.pts.push_back(QPointF(cols[k].D(), rows[k].D()));
        vec.push_back(item);
    }
    return vec;
}
// 20260907 ZJH 原点十字：两条 12 px 折线
QVector<abi::OverlayItem> originCross(double dRow, double dCol, abi::OverlayColor color) {
    abi::OverlayItem h; h.kind = abi::OverlayKind::Polyline; h.color = color; h.pts = {QPointF(dCol - 6, dRow), QPointF(dCol + 6, dRow)};
    abi::OverlayItem v; v.kind = abi::OverlayKind::Polyline; v.color = color; v.pts = {QPointF(dCol, dRow - 6), QPointF(dCol, dRow + 6)};
    return {h, v};
}
}   // namespace

NodeSetupController::NodeSetupController(vision::Solution& solution, const vision::ToolRegistry& registry,
                                          ISetupView& view, QObject* pParent)
    : QObject(pParent), m_solution(solution), m_registry(registry), m_view(view) {
    // 20260909 ZJH 构造函数不碰视图：宿主可能还在拼版面（PreviewStrip 的 HALCON 窗口要等第一次 show 才有句柄），
    // 这一刻去调 setRegionBarMode/setFrozen 之类只会在没准备好的窗口上白跑一趟
}

void NodeSetupController::setHooks(LockUiFn fnLock, ApplyRoiFn fnApplyRoi, HintFn fnHint) {
    // 20260909 ZJH std::move 而不是拷贝：闭包捕获的是宿主窗口的 this 与几个部件指针，拷一份没有意义
    // （同 EditorWindow::setApplyTopology 的既有写法）
    m_fnLock     = std::move(fnLock);
    m_fnApplyRoi = std::move(fnApplyRoi);
    m_fnHint     = std::move(fnHint);
}

void NodeSetupController::setTarget(const QString& strStation, const QString& strNode) {
    // 20260909 ZJH 目标没变就什么都不做——宿主每次刷新面板都会调一次，无谓地把"换目标"的收尾逻辑跑一遍
    // 会把正常的会话误伤掉
    if (m_strTargetStation == strStation && m_strTargetNode == strNode) return;
    // 20260909 ZJH 真换目标而图上还有交互在跑：先收干净。会话按旧节点收尾（m_session 自己钉着工位/节点）、
    // 界面却已经指着新节点，两边说的不是同一件事；drawing object 与静态底图也会挂在错的上下文里
    if (sessionActive()) cancelAll();
    m_strTargetStation = strStation;
    m_strTargetNode    = strNode;
}

bool NodeSetupController::sessionActive() const {
    // 20260909 ZJH 三种"图上交互进行中"合成一个判据：宿主要问的从来都是"现在能不能动画面/能不能开另一个
    // drawing object"，把三个标志摆在宿主那边各判各的，迟早出现某一处漏判一种
    return m_session.active() || m_bInspecting || m_view.roiEditing();
}

void NodeSetupController::cancelAll() {
    // 20260909 ZJH 三种态互斥（onPropButton 的重入闸保证同时只有一种在跑），按"最外层的先收"的顺序判：
    // 检视 → 区域会话 → 光有一个 ROI 编辑挂着。endRoiEdit(false) 会同步走到 onRoiEditCancelled 完成收尾
    if (m_bInspecting) endInspect();
    else if (m_session.active()) endRegionSession();
    else if (m_view.roiEditing()) m_view.endRoiEdit(false);
}

void NodeSetupController::setParentWidgetFn(ParentWidgetFn fn) {
    m_fnParentWidget = std::move(fn);
}

QWidget* NodeSetupController::dialogParent() const {
    // 20260909 ZJH 修复轮 1（I2）：九处 QMessageBox 的父窗口收在一处取。钩子没设（单元测试 / 还没接线的
    // 宿主）返回 nullptr，行为与修复前一致——弹框作为顶层窗口摆出来，不会因为少接一根线就弹不出来
    return m_fnParentWidget ? m_fnParentWidget() : nullptr;
}

void NodeSetupController::hint(const QString& strText, bool bError) {
    // 20260909 ZJH 提示区钩子的空指针守卫收在一处：四条链里有二十来处要写提示，逐处写 if (m_fnHint) 只会
    // 让搬过来的代码与原文对不上行
    if (m_fnHint) m_fnHint(strText, bError);
}

// ============================================================================
// 训练链（原 EditorWindow::trainCurrentNode / bumpTrainRequest / nodeParam / loadRefImage，逐字搬）
// ============================================================================

bool NodeSetupController::trainCurrentNode(QString* pErr, QString* pRefPath) {
    // 20260904 ZJH 训练链只对"面板当前正看着的节点"生效——训练按钮就长在这个节点的参数树里，天然对应
    // 面板此刻的 station()/node()，不需要另外记一份"正在训练哪个节点"
    // 20260909 ZJH U1-d Task 4：面板此刻是谁由宿主经 setTarget 告知（编辑器传 PropertyPanel 的 station()/node()，
    // 设置窗口传它自己那一个节点），本类不认识属性面板
    const QString strStation = m_strTargetStation;
    const QString strNode    = m_strTargetNode;

    // 20260904 ZJH pFrame 即使 bHasFrame 为真也可能是空指针（桥的在途上限，RecordView.h 注释原文）；
    // HalconView::currentFrame() 直接透传它内部的 m_pFrame，同样可能为空。训练要把这一帧写成文件，没有像素
    // 数据就没什么好训练的，礼貌拒绝而不是解引用空指针崩掉
    // 20260909 ZJH U1-d Task 4：改问 ISetupView::workingImage()——编辑器的适配器返回的就是 currentFrame() 的
    // hoImage（没有帧时是一张未初始化的空图，行为等价），设置窗口返回它自己那张静态工作图。判空改用
    // HObject::IsInitialized()（同 HalconView::setEditRegion 判空区域的既有做法），空图上调 Width() 会抛
    const HalconCpp::HImage hoWork = m_view.workingImage();
    if (!hoWork.IsInitialized()) {
        if (pErr) *pErr = QStringLiteral("当前没有可用的图，先让工位跑一帧或取消冻结");
        return false;
    }

    // 20260904 ZJH 两种路径分开算：写文件要磁盘上的真实绝对路径（HALCON WriteImage 认的是这个），存进方案的
    // 要相对 recipes 的相对路径（方案要能搬机器，读侧由 abi::resolveRecipePath 负责把它还原成绝对路径——
    // 那是 ShapeMatchTool::train()/run() 的活，本函数只管写这一侧）
    const QString strAssetDir = foundation::Paths::recipes() + QStringLiteral("/assets/") + strStation;
    const QString strRelPath  = QStringLiteral("assets/%1/%2.ref.png").arg(strStation, strNode);
    const QString strFullPath = foundation::Paths::recipes() + QStringLiteral("/") + strRelPath;

    QString strDirErr;
    // 20260904 ZJH Paths::ensureDir 内部就是 QDir().mkpath()，比裸 mkpath 多一条错误文本可以往下传——
    // 建目录失败（只读介质 / 权限不足）时能告诉用户具体原因
    if (!foundation::Paths::ensureDir(strAssetDir, &strDirErr)) {
        if (pErr) *pErr = QStringLiteral("创建参考图目录失败：%1").arg(strDirErr);
        return false;
    }

    try {
        // 20260904 ZJH WriteImage("png", 0, path)：PNG 无损格式，第二个参数（压缩质量）对 PNG 无意义，HALCON
        // 接口要求给一个值，0 是文档示例里的写法；toStdString() 产生的临时对象在这一整条表达式求值期间存活，
        // c_str() 拿到的指针不会悬空
        hoWork.WriteImage("png", 0, strFullPath.toStdString().c_str());
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QStringLiteral("写参考图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    } catch (...) {
        // 20260904 ZJH 兜底捕获：对齐 HalconView.cpp 全文件的 catch 习惯（HException + (...) 两段式）。这里在
        // Qt 槽的调用链最深处（onPropButton → trainCurrentNode），任何没被前一个 catch 接住的异常一旦穿出这个
        // 函数就会一路穿过 Qt 的事件循环——那是未定义行为，通常直接终止进程；不明种类的异常也要有明确处理
        if (pErr) *pErr = QStringLiteral("写参考图失败：未知异常");
        return false;
    }

    // 20260904 ZJH 两次提交，任一失败都要报出来：第一次只是把参考图路径记进方案，真正的建模发生在
    // trainRequest 那一次（形状匹配算子 applyParams 里的逻辑），所以第一次失败就不用再试第二次
    QString strErr1;
    QStringList lstFixes1;
    if (!m_solution.setParam(strStation, strNode, QStringLiteral("refImage"), strRelPath, m_registry, &strErr1, &lstFixes1)) {
        if (pErr) *pErr = QStringLiteral("提交参考图路径失败：%1").arg(strErr1);
        return false;
    }

    // 20260907 ZJH SM Task 8：读旧计数 +1 提交这一段抽成 bumpTrainRequest——区域会话「完成」（onRegionFinish）
    // 写完 .hobj/setParam 之后也要提交同一个 trainRequest 计数，让形状匹配的 applyParams 按新的掩模/负区域重建模型
    if (!bumpTrainRequest(strStation, strNode, pErr)) return false;

    // 20260904 ZJH 两次提交都成功：面板里显示的 refImage/trainRequest 两行此刻还停在提交前的旧值
    // （PropertyModel 不会自己感知外部对 m_solution 的改动），refresh() 让它重新从方案读一遍
    // 20260909 ZJH U1-d Task 4：本类不认识属性面板，改发 paramsChanged 让宿主去 refresh()
    emit paramsChanged();
    // 20260904 ZJH 把写出去的那张参考图的绝对路径回传给调用方，弹框里点名到文件，用户不用去文件管理器里翻
    if (pRefPath) *pRefPath = strFullPath;
    hint(QStringLiteral("已提交训练请求 %1/%2，下一轮生效").arg(strStation, strNode), false);
    return true;
}

bool NodeSetupController::bumpTrainRequest(const QString& strStation, const QString& strNode, QString* pErr) {
    // 20260907 ZJH SM Task 8：从 trainCurrentNode 抽出（原 :754-772）。逻辑与注释基本照搬，唯一改动是下面
    // setParam 失败分支的错误文案补了"掩模/负区域"字样——这段现在不止训练链一处调，onRegionFinish 完成掩模/
    // 负区域编辑后也会走到这里。旧值取"这个节点当前生效的 trainRequest"，缺省 0。PropertyPanel 的公开接口
    // 没有把内部 PropertyModel 的取值能力转出来给外部查，这里等价地直接读同一份 m_solution 数据
    // （PropertyModel::reload 读的也是 pNode->params.value(key)），不是新开一条通路
    qint64 nOldTrainRequest = 0;
    if (const vision::StationDef* pStation = m_solution.station(strStation)) {
        if (const vision::FlowNode* pNode = pStation->flow.node(strNode)) {
            nOldTrainRequest = pNode->params.value(QStringLiteral("trainRequest"), 0).toLongLong();
        }
    }

    QString strErr2;
    QStringList lstFixes2;
    if (!m_solution.setParam(strStation, strNode, QStringLiteral("trainRequest"), nOldTrainRequest + 1, m_registry, &strErr2, &lstFixes2)) {
        // 20260904 ZJH 形状匹配的 applyParams 恰好在 trainRequest 这一次才真正建模（create_shape_model）；这里
        // 失败意味着 refImage/掩模/负区域已经落进方案但模型没建出来——不是"什么都没发生"，是"半成功"，错误文本
        // 原样透传，让用户知道是建模那一步的问题（参考图区域太小、图幅不对之类），而不是路径没写对
        if (pErr) *pErr = QStringLiteral("提交训练计数失败（建模未执行）：%1").arg(strErr2);
        return false;
    }
    return true;
}

QString NodeSetupController::nodeParam(const QString& strStation, const QString& strNode, const QString& strKey) const {
    // 20260908 ZJH 与 trainCurrentNode（现 bumpTrainRequest）读 trainRequest 同一条路径：直接读方案里该节点的
    // 参数表，缺省空串——本函数只读不校验，调用方（beginRegionSession 找现有区域文件、loadRefImage 找参考图）
    // 各自决定"读到空串"该怎么办
    if (const vision::StationDef* pStation = m_solution.station(strStation)) {
        if (const vision::FlowNode* pNode = pStation->flow.node(strNode)) {
            return pNode->params.value(strKey).toString();
        }
    }
    return QString();
}

bool NodeSetupController::loadRefImage(const QString& strStation, const QString& strNode,
                                        HalconCpp::HImage* pOut, QString* pErr) const {
    // 20260908 ZJH 区域会话必须在已有参考图上画掩模/负区域——没训练过（refImage 从没写过）就没有底图可画，
    // 礼貌拒绝而不是拿一张空图硬开会话。resolveRecipePath 把方案里存的相对路径换成磁盘上的绝对路径
    // （trainCurrentNode 写 refImage 时存的正是相对 recipes 的那种路径）
    const QString strPath = abi::resolveRecipePath(nodeParam(strStation, strNode, QStringLiteral("refImage")));
    if (strPath.isEmpty() || !QFile::exists(strPath)) {
        if (pErr) *pErr = QStringLiteral("参考图不存在：%1").arg(strPath.isEmpty() ? QStringLiteral("(refImage 为空)") : strPath);
        return false;
    }
    try {
        pOut->ReadImage(strPath.toStdString().c_str());
        // 20260908 ZJH 训练用的参考图统一是灰度（trainCurrentNode 写的是相机原始帧，可能是彩色）；HalconView
        // 的静态图与 setEditRegion 叠加对通道数没有要求，这里转灰度只是让会话底图与训练时实际喂给
        // create_shape_model 的那张图保持同一种表示，不是强制要求
        if (pOut->CountChannels() > 1) *pOut = pOut->Rgb1ToGray();
        return true;
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        return false;
    }
}

// ============================================================================
// ROI 在图编辑链（原 EditorWindow::onRoiEditRequested / enterRoiUi / finishRoiUi / unfreezeAfterRoi /
// onRoiEdited / onRoiEditCancelled，逐字搬；恢复 S1-b Ruling 15 与终审 C3）
// ============================================================================

void NodeSetupController::onRoiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi) {
    // 20260908 ZJH 裁定 T8-1：会话/检视期属性面板仍可交互（只锁了画布选中），若该节点还有别的 Roi 型参数
    // （如形状匹配的 modelRoi），点它的「在图上编辑」会顶掉会话正占用的 drawing object 或另开一个编辑态——
    // 会话期只准会话自己开 drawing object，这里先拒绝，不让 beginRoiEdit 有机会跑
    if (m_session.active() || m_bInspecting) {
        hint(QStringLiteral("请先完成或取消当前的区域编辑/检视"), true);
        return;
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
    m_strRoiNode    = m_strTargetNode;
    enterRoiUi();
}

void NodeSetupController::enterRoiUi() {
    m_bRoiUiActive = true;
    // 20260904 ZJH 在动的图上画框没法对齐：没冻结就自动冻结一下——用户此刻是要精确圈一个区域，画面还在
    // 随工位节拍换底图，手柄会跟着图跳，根本拖不准。同样排在 beginRoiEdit 之后（Ruling 15 ①/②）：上一次
    // 编辑被同步取消时 finishRoiUi 会解除本流程加的冻结，先冻就会被那一步撤销，第二次编辑反而落在活动画面上。
    // m_bRoiAutoFroze 记住"这次冻结是本流程加的"，编辑结束才知道该不该解——用户自己先按下的冻结不属于
    // 本流程，收尾时不能替他解开。PreviewStrip::setFrozen 内部已经同时管好视图与按钮态（QSignalBlocker），
    // 不像旧 MainWindow 那样要分别调 setChecked + setFrozen 两句
    if (!m_view.frozen()) {
        m_view.setFrozen(true);
        m_bRoiAutoFroze = true;
    }
    m_view.setRoiButtonsVisible(true);
    // 20260904 ZJH 终审 C3(b)：编辑期间锁住画布的选中态。画布一直可点，用户换个节点再点「确定」就会走进
    // C3 描述的串台路径；锁上之后 FlowCanvas 会把选中原地退回并发 rejected，由提示区说明原因
    // 20260907 ZJH T4 评审提示补的两处：换工位与换帧这两个入口在编辑期都要关掉。修复轮 1（I3）起改走两个
    // 正式接口，不再 findChild 摸子部件——也不必再自己记"下拉原来可不可用"了：
    // EditorToolBar::setStationEnabled 内部与"工位数 > 1"取与，单工位方案里 finishRoiUi 传 true 回去它照样
    // 是禁用的（那份"记忆"放在调用方手里，中途 setStations 改了工位数就会拿着过期值去还原）
    // 20260907 ZJH 设计 §6.4「底部预览拉高」：ROI 手柄要拖得准就得有足够大的画面。
    // 20260909 ZJH U1-d Task 4：以上三件事（锁画布选中 / 禁工位下拉 / 把预览拉高）都只有**宿主窗口**做得到，
    // 合成一个 fnLock(true) 钩子；原来那几行连同"记下拉高前的份额、收尾原样还回去"的判断一并原样搬进
    // EditorWindow 的钩子实现里。设置窗口（Task 5）没有画布与工位下拉，传空钩子即可
    if (m_fnLock) m_fnLock(true);
    // 20260907 ZJH 冻结键禁用：它是 PreviewStrip 自驱动的（按钮的 toggled 直接调自己那个 HalconView 的
    // setFrozen），不经过本类。编辑期让它可点，用户就能在 ROI 手柄底下把画面换成下一帧，框会落在另一张图上
    m_view.setFreezeEnabled(false);
    // 20260909 ZJH 收尾：告诉宿主"图上交互开始了"（宿主据此禁启别的按钮）。排在最后——这一刻界面已经收拾成
    // 编辑态，宿主槽里再去读 frozen() 拿到的是最终值。
    // 20260909 ZJH 修复轮 1（C1）：实参写死 true，不再传 sessionActive()。本函数只在"确实进了某种图上交互"
    // 之后被调（三条链各自置好状态才调它），事实就是 true；与下面 finishRoiUi 写死 false 对称，两处都不再
    // 依赖"此刻各标志算出来是什么"——那正是 C1 的成因
    emit sessionStateChanged(true);
}

void NodeSetupController::finishRoiUi() {
    // 20260907 ZJH 前三步无条件做且都幂等（与旧 MainWindow 的收尾顺序一致）：解锁选中、把本流程加的冻结
    // 还回去、收起确定/取消。beginRoiEdit 同步失败那条路径上它们本来就没被打开过，重复关一次是 no-op
    // 20260909 ZJH U1-d Task 4：fnLock(false) 一并做了"解锁画布选中 + 恢复工位下拉 + 还原预览份额"三件事。
    // 原文里前者无条件、后两者在 m_bRoiUiActive 闸内——把它们并到一处不改变行为：这三件事都是幂等的。
    // 20260909 ZJH U1-d Task 6 修复轮 1（M2，注释订正）：原文接着写"分割条还原在宿主钩子里自带『记过份额才
    // 还原』的守卫（m_lstMidSizesBeforeRoi 用完即清）"——那说的是 Task 4 时唯一的宿主 EditorWindow 的实现细节，
    // 而 Task 6 之后编辑器已经不再当宿主、那个钩子连同它的份额记忆一起删掉了，现在的宿主 NodeSetupWindow
    // 传的是**空钩子**（它没有画布也没有工位下拉，画面本就占满左半边）。本处不假设钩子做了什么、更不假设
    // 宿主有分割条：fnLock 可空（`if (m_fnLock)`），实现方各自保证自己那份"锁/解"成对且幂等
    if (m_fnLock) m_fnLock(false);
    unfreezeAfterRoi();
    m_view.setRoiButtonsVisible(false);
    // 20260907 ZJH 下面这步是"成对还原"——必须有过一次 enterRoiUi 才谈得上还原。beginRoiEdit 同步失败时
    // onRoiEditCancelled 也会走到这里。（setFreezeEnabled 本身是幂等的，跟着这道闸走只是为了让"进入/收尾"
    // 两张清单逐行对得上）
    if (m_bRoiUiActive) {
        m_bRoiUiActive = false;
        m_view.setFreezeEnabled(true);
    }
    // 20260909 ZJH 收尾信号排在最后一句：此刻 unfreezeAfterRoi 已经把本流程加的冻结还掉了，宿主槽里读
    // frozen() 才是收尾后的真值——编辑器正是靠"未冻结"这个条件判断该不该退出本地结果态（Task 3 的 I3）。
    // 无条件发（含 m_bRoiUiActive 为假那条 beginRoiEdit 同步失败路径）：宿主收到一次多余的"没在交互了"
    // 是无害的，漏发一次却会让它停在编辑态的禁用界面上。
    // 20260909 ZJH 修复轮 1（C1，Critical）：实参必须写死 false，**不能**传 sessionActive()。
    // `HalconView::endRoiEdit` 先 emit roiEdited/roiEditCancelled（HalconView.cpp:318/:333）、最后才
    // `m_bRoiEditing = false`（:341）——直连槽是同步执行的，本函数在那次 emit 的调用栈里跑，此刻
    // `m_view.roiEditing()` **仍为真**，sessionActive() 于是恒真、发出去的是 true，宿主那句
    // `if (!bActive && m_bLocalResult && !frozen()) leaveLocalResult()` 永不成立 → Task 3 修复轮 1 的
    // I3（解冻出口统一）整条回退：编辑期试跑后点确定/取消，界面显示未冻结而 m_bLocalResult 还挂着，
    // onFlushed 永远早退、画面再也不动，就是那一幕"最像软件卡死"的假死。
    // 本函数是三条链**唯一**的收尾出口，走到这里"图上交互已经结束"就是事实，不必再去问各标志
    emit sessionStateChanged(false);
}

void NodeSetupController::unfreezeAfterRoi() {
    // 20260904 ZJH Ruling 15 ②：ROI 编辑收尾时把"本流程自动加的冻结"还回去，与 Ruling 14 的切工位解冻同款。
    // 不还的话画面在编辑结束后仍然是死的：底图与叠加一起冻住，整块预览一动不动，唯一线索是那个按下去的
    // 「冻结」按钮——这是走查里最像"软件卡死"的一刻。
    // 只解本流程加的那一次：用户在点「在图上编辑」之前自己就按下了冻结时 m_bRoiAutoFroze 为假，那是他的
    // 选择，不替他解开。标志位用完即清，下一次编辑重新判断
    if (!m_bRoiAutoFroze) return;
    m_bRoiAutoFroze = false;
    // 20260909 ZJH 修复轮 1（I3）原文这里还有一句 `if (m_bLocalResult) leaveLocalResult();`——"本地结果态"
    // 是编辑器独有的状态（画布配色来自一次本地试跑），本类不认识它。改由 finishRoiUi 末尾的
    // sessionStateChanged(false) 通知宿主，宿主在槽里按 `!frozen()` 判断要不要退出本地结果态，
    // 那条修复（三条收尾路径统一出口）一字不少地保留下来
    m_view.setFrozen(false);   // 20260907 ZJH 按钮态由 PreviewStrip::setFrozen 内部一并掰回去：界面不能在模式上说谎（同 Ruling 14）
}

void NodeSetupController::onRoiEdited(const QVariantMap& roi) {
    if (m_session.active()) {
        // 20260907 ZJH 会话期的「确定」是「加入一笔」，不是提交 ROI 参数：转区域并入累计，界面留在会话里。
        // 必须在最上面短路——下面的 m_strRoiKey/finishRoiUi 那一套是给 PropertyPanel 的「在图上编辑」用的，
        // 会话期 m_strRoiKey 本就是空的（beginRegionSession 不碰它），走下去会撞上"没有记录在案的编辑目标"分支
        HalconCpp::HRegion shape; QString strErr;
        if (!RegionEditSession::shapeToRegion(m_strSessionShape, roi, &shape, &strErr)) { hint(QStringLiteral("图形无效：%1").arg(strErr), true); return; }
        m_session.add(shape);
        refreshRegionOverlay();
        m_view.setRegionInfo(QStringLiteral("已加入 %1 笔").arg(m_session.shapeCount()));
        return;
    }
    // 20260904 ZJH HalconView::roiEdited：用户点了「确定」按钮触发 endRoiEdit(true)。走与手改数值同一条提交
    // 通路——PropertyPanel::applyRoi 内部转 commitFromEditor → PropertyModel::commit → Solution::setParam，
    // 钳制、拒绝、回显都在那一条线上，这里不重复处理
    // 20260904 ZJH 终审 C3(a)：先把发起时钉住的三元组取出来，再清成员——下面的 showNode/applyRoi 都可能
    // 再发信号绕回本类，成员必须在那之前就回到"没有进行中的 ROI 编辑"状态
    const QString strKey     = m_strRoiKey;
    const QString strStation = m_strRoiStation;
    const QString strNode    = m_strRoiNode;
    m_strRoiKey.clear();
    m_strRoiStation.clear();
    m_strRoiNode.clear();
    finishRoiUi();
    if (strKey.isEmpty()) {
        // 20260904 ZJH 没有记录在案的编辑目标却收到了 roiEdited：理论不可能（beginRoiEdit 之前必然经过
        // onRoiEditRequested）。宁可丢掉这次结果也不猜一个目标，猜错就是把框写进别的节点
        QZ_LOGW("NodeSetup", QStringLiteral("忽略 roiEdited：没有记录在案的 ROI 编辑目标"));
        return;
    }
    // 20260904 ZJH 终审 C3(a) 的落点：提交必须打到"发起编辑时的那个节点"。实现选的是"先把面板指回记住的
    // 节点，再走 applyRoi"，而不是在这里直接调 Solution::setParam——后者要在窗口里另开一条写通路，把钳制
    // 回显、拒绝提示、Roi 摘要刷新、paramCommitted 全部重写一遍，"提交只有一条路"这条设计 §6.2 的约束就破了。
    // 20260909 ZJH U1-d Task 4：钉住的工位/节点随钩子一起交给宿主——"面板此刻指着谁""预览按哪个节点过滤"
    // 都只有宿主知道，那段比对与回指（含 C3(b) 画布选中锁生效时两者本就相同的说明）原样留在宿主的钩子里
    if (m_fnApplyRoi) m_fnApplyRoi(strStation, strNode, strKey, roi);
}

void NodeSetupController::onRoiEditCancelled() {
    // 20260907 ZJH 会话（或检视）期间丢弃这一笔（onRegionNewShape 重开一笔前先 endRoiEdit(false)、onRegionFinish
    // 收尾前也会走一次）不等于退出会话——那只是"这一笔没加入"，m_session 本身、静态底图、区域编辑条都还在，
    // 什么都不用做。真正退出会话走 onRegionCancel/onRegionFinish → endRegionSession，不经过这里
    if (m_session.active() || m_bInspecting) return;
    // 20260904 ZJH HalconView::roiEditCancelled：用户点了「取消」触发 endRoiEdit(false)；也可能是 beginRoiEdit
    // 自身失败（窗口未就绪 / ROI JSON 缺键 / HALCON 异常）时同步发出，或下一次 beginRoiEdit 顶部"先取消
    // 上一个"时发出。三种情况都只需要清掉三元组并把界面复原，不需要弹框——beginRoiEdit 内部已经用
    // QZ_LOGW 记过失败原因，为一次"没能进入编辑态"弹框只会打断用户
    // 20260904 ZJH 终审 C3：取消同样要把发起目标与画布锁一并解除，三个字段与锁必须同生共死，否则一次失败的
    // beginRoiEdit 会把画布选中永久锁死（用户再也切不了节点）
    m_strRoiKey.clear();
    m_strRoiStation.clear();
    m_strRoiNode.clear();
    finishRoiUi();
}

void NodeSetupController::onFreezeToggled(bool bFrozen) {
    // 20260907 ZJH ROI 编辑期解冻的兜底：正常路径下冻结键此刻已被 enterRoiUi 经 PreviewStrip::setFreezeEnabled
    // 禁用，走不到这里。修复轮 1（I3）把 findChild 换成正式接口之后这一支更不容易触发，但仍然保留——
    // freezeToggled 是公开信号，将来别的代码路径（脚本、快捷键、别处的同步逻辑）也可能驱动它，真让它换了帧，
    // 正在拖的 ROI 手柄底下的底图就换了，框会落在另一张图上。回弹是同步的（这一句与按钮内部的
    // setFrozen(false) 之间没有事件循环轮次），画面不会真的闪出下一帧
    // 20260907 ZJH SM Task 8：会话/检视期间画面本就是静态底图（beginStaticImage），冻结键这时理论上已被
    // enterRoiUi 经 setFreezeEnabled 禁用，这里补上同款兜底——三个条件任一为真都说明"画面此刻不该被换"
    if (!m_view.roiEditing() && !m_session.active() && !m_bInspecting) return;
    if (bFrozen) return;   // 编辑期把画面冻得更死没有害处，只拦解冻方向
    m_view.setFrozen(true);
    hint(QStringLiteral("正在图上编辑 ROI：请先点「确定」或「取消」，再解冻画面"), true);
}

// ============================================================================
// 掩模/负区域编辑会话（原 EditorWindow 的同名方法，逐字搬）：区域编辑条驱动 RegionEditSession 这个纯状态机，
// 「完成」把累计区域写成 .hobj、setParam 进方案、bumpTrainRequest 提交重训。会话期界面复用 ROI 编辑那一套
// enterRoiUi/finishRoiUi（同样要冻结画面、锁宿主界面），额外多了静态底图 + 编辑区域叠加
// ============================================================================

bool NodeSetupController::beginRegionSession(RegionEditSession::Kind kind) {
    const QString strStation = m_strTargetStation, strNode = m_strTargetNode;
    QString strErr;
    if (!loadRefImage(strStation, strNode, &m_hoSessionRef, &strErr)) {
        QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), QStringLiteral("请先点「训练」保存参考图（%1）").arg(strErr));
        return false;
    }
    HalconCpp::HRegion init;
    bool bHasInit = false;
    const QString strExisting = abi::resolveRecipePath(nodeParam(strStation, strNode, RegionEditSession::paramKey(kind)));
    if (!strExisting.isEmpty() && QFile::exists(strExisting)) {
        try {
            init.ReadRegion(strExisting.toStdString().c_str());
            bHasInit = true;
        } catch (HalconCpp::HException& e) {
            // 20260908 ZJH 读失败（文件损坏/格式不对）不阻断会话——按空白开始，用户仍能重新画一遍；只记一条
            // 日志，不弹框打断，弹框会让用户以为"打不开就没法编辑了"
            QZ_LOGW("NodeSetup", QStringLiteral("读现有区域失败，按空白开始：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
        }
    }
    m_session.begin(kind, strStation, strNode, init, bHasInit);
    m_strRoiStation = strStation;
    // 20260908 ZJH 复审订正：上一版注释误称"finishRoiUi/onFreezeToggled 等兜底路径认这两个字段"——查过两者
    // 都不读 m_strRoiStation/m_strRoiNode，会话期真正会碰它们的 onRoiEdited/onRoiEditCancelled 两处又都在
    // m_session.active() 分支里提前 return，读不到这里赋的值。这两行目前没有会话期消费者，钉住只是与
    // endRegionSession 清空它们成对、并与普通 ROI 编辑的三元组约定保持形状一致，为将来若有代码路径需要
    // "不看 m_session 也能查当前 ROI 编辑目标"留一个不是陈旧值的保证——如无这类需要，可以安全删掉
    m_strRoiNode = strNode;
    m_view.beginStaticImage(m_hoSessionRef);
    enterRoiUi();
    m_view.setRoiButtonsVisible(false);   // 20260907 ZJH 区域会话用区域编辑条自己的按钮组，不是 ROI 的确定/取消
    m_view.setRegionBarMode(SetupRegionBar::Edit, RegionEditSession::title(kind));
    m_view.setRegionInfo(bHasInit ? QStringLiteral("已载入现有区域，可继续追加") : QStringLiteral("选形状 → 新图形 → 拖好 → 加入"));
    refreshRegionOverlay();
    return true;
}

void NodeSetupController::refreshRegionOverlay() {
    // 20260908 ZJH 修复轮 1 minor(c)：不必自己先判 empty() 再二选一——HalconView::setEditRegion 内部已经用
    // AreaCenter 判过空（HalconView.cpp:191-200，空区域等价于 clearEditRegion()），这里传空的 accumulated()
    // 效果与调 clearEditRegion() 完全相同，没必要在这里重复一遍同样的判断
    m_view.setEditRegion(m_session.accumulated(), RegionEditSession::fillColor(m_session.kind()));
}

void NodeSetupController::onRegionNewShape() {
    if (!m_session.active()) return;
    if (m_view.roiEditing()) m_view.endRoiEdit(false);   // 上一笔没加入就丢掉
    m_strSessionShape = m_view.regionShape();
    double dH = 100, dW = 100;
    try {
        dH = static_cast<double>(m_hoSessionRef.Height().L());
        dW = static_cast<double>(m_hoSessionRef.Width().L());
    } catch (HalconCpp::HException&) {
        // 20260908 ZJH 会话底图理论上一定有效（beginRegionSession 已经 loadRefImage 成功才走到这里）；万一
        // Height()/Width() 仍然抛出，退到 100×100 的缺省画布尺寸算候选图形的初始位置，不让整个「新图形」失败
    }
    const double dCr = dH / 2, dCc = dW / 2, dR = std::min(dH, dW) / 4;
    QVariantMap init;
    if (m_strSessionShape == QStringLiteral("rect1")) init = {{"r1", dCr - dR}, {"c1", dCc - dR}, {"r2", dCr + dR}, {"c2", dCc + dR}};
    else if (m_strSessionShape == QStringLiteral("rect2")) init = {{"row", dCr}, {"col", dCc}, {"phi", 0.0}, {"len1", dR}, {"len2", dR / 2}};
    else if (m_strSessionShape == QStringLiteral("circle")) init = {{"row", dCr}, {"col", dCc}, {"radius", dR}};
    else init = regularPolygonRoi(m_view.regionVertexCount(), dCr, dCc, dR);
    m_view.beginRoiEdit(m_strSessionShape, init);
    if (!m_view.roiEditing()) hint(QStringLiteral("画不出图形（看日志）"), true);
}

void NodeSetupController::onRegionAdd() {
    if (!m_session.active()) return;
    if (!m_view.roiEditing()) { hint(QStringLiteral("先点「新图形」在图上画一笔"), true); return; }
    // 20260908 ZJH 修复轮 1 minor(e)：endRoiEdit(true) 同步触发 roiEdited → onRoiEdited 顶部的会话分支 add()，
    // 前后拍一次 shapeCount() 快照就能判断这一笔到底有没有真的进去——shapeToRegion 失败时 onRoiEdited 已经用
    // 更具体的原因提示过一次（"图形无效：%1"），这里只是兜底：万一有别的原因（比如 endRoiEdit 内部异常没能
    // 真正 emit 出 roiEdited）导致笔数没变而又没有任何提示，用户不该看着「什么都没发生」摸不着头脑
    const int nBefore = m_session.shapeCount();
    m_view.endRoiEdit(true);   // → roiEdited → onRoiEdited 顶部的会话分支负责真正加入
    if (m_session.shapeCount() == nBefore) hint(QStringLiteral("这一笔没能加入（看日志）"), true);
}

void NodeSetupController::onRegionUndo() {
    if (!m_session.active()) return;
    if (!m_session.undo()) hint(QStringLiteral("没有可撤销的图形"), true);
    refreshRegionOverlay();
}

void NodeSetupController::onRegionClear() {
    if (!m_session.active()) return;
    m_session.clear();
    refreshRegionOverlay();
}

void NodeSetupController::onRegionFinish() {
    if (!m_session.active()) return;
    if (m_view.roiEditing()) m_view.endRoiEdit(false);   // 没加入的那一笔画好但没点「加入」，「完成」时一并丢弃
    const QString strStation = m_session.station(), strNode = m_session.node();
    const RegionEditSession::Kind kind = m_session.kind();
    // 20260908 ZJH 修复轮 1 minor(b)：title(kind).left(2) 对「负区域编辑」取前两字是「负区」，不是想要的
    // 「负区域」——单独给一张 Mask/Clutter → 短标签的表，提示文案统一用它
    const QString strKindLabel = kind == RegionEditSession::Kind::Clutter ? QStringLiteral("负区域") : QStringLiteral("掩模");

    // 20260908 ZJH 裁定 T8-2：落盘前把累计区域裁到参考图图幅内。算子侧 ShapeMatchTool::loadRegionFile
    // （ShapeMatchTool.cpp:70）要求掩模/负区域整个落在参考图内，越界会直接拒绝训练（"掩模超出参考图"）；
    // 如果编辑器原样写出一个越界的区域（比如某一笔的手柄拖到了图幅外），用户会先看到「已保存…」的成功提示，
    // 紧接着才在下一轮建模时被算子打回来——先裁到图幅、按裁剪后的区域判断是否为空、再写文件，不会产出一个
    // 必然被算子拒绝的文件
    HalconCpp::HRegion hoOut = m_session.accumulated();
    try {
        const double dH = static_cast<double>(m_hoSessionRef.Height().L());
        const double dW = static_cast<double>(m_hoSessionRef.Width().L());
        HalconCpp::HRegion full;
        full.GenRectangle1(0.0, 0.0, dH - 1.0, dW - 1.0);
        hoOut = hoOut.Intersection(full);
    } catch (HalconCpp::HException& e) {
        // 20260908 ZJH 会话底图理论上一定有效（beginRegionSession 已经 loadRefImage 成功才能进会话）；万一
        // Height()/Width()/Intersection 仍然抛出，按未裁剪的原始区域处理而不是让「完成」整个失败——用户仍能
        // 完成这次编辑，只是少了这一层越界保护（真越界的话算子那边下一轮训练照样会拒绝并给出原因）
        QZ_LOGW("NodeSetup", QStringLiteral("裁剪%1到参考图图幅失败，按未裁剪区域处理：%2").arg(strKindLabel, QString::fromUtf8(e.ErrorMessage().Text())));
    }
    double dTmpRow = 0, dTmpCol = 0;
    const bool bEmptyAfterClip = hoOut.AreaCenter(&dTmpRow, &dTmpCol) <= 0;   // 20260908 ZJH 判空必须用裁剪之后的 hoOut，不能再用 m_session.empty()（那是裁剪前的）

    const QString strRel = QStringLiteral("assets/%1/%2%3").arg(strStation, strNode, RegionEditSession::fileSuffix(kind));
    const QString strFull = foundation::Paths::recipes() + QLatin1Char('/') + strRel;
    QString strErr;
    QStringList lstFixes;   // 20260908 ZJH 与 trainCurrentNode/bumpTrainRequest 同款：setParam 第 7 参是 QStringList*，传局部变量的地址，不传 nullptr
    if (bEmptyAfterClip) {
        // 20260907 ZJH 空区域「完成」= 取消掩模/负区域：键置空、删文件，算子按"没有"重训——不是报错，是用户
        // 明确表达"我不要这个区域了"（清空到底再点完成，或者整笔都画在图幅外、裁完变空）
        // 20260908 ZJH 修复轮 1 minor(a)：先 setParam 再删文件（原顺序反过来）——setParam 失败时磁盘上的旧
        // 文件还在、方案参数也还指着它，不会出现"参数指向一个已经被删掉的文件"这种比原样不动更糟的中间态；
        // 调换顺序后失败分支直接 return，文件都还没动
        if (!m_solution.setParam(strStation, strNode, RegionEditSession::paramKey(kind), QString(), m_registry, &strErr, &lstFixes)) {
            QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), strErr);
            return;
        }
        if (!QFile::remove(strFull) && QFile::exists(strFull)) {
            // 20260908 ZJH 删不掉不阻断——键已经置空，算子不会再读这个文件，删除只是清理磁盘空间；常见失败
            // 原因是文件被资源管理器/杀毒软件临时占用，记一条日志留痕，不弹框打断用户
            QZ_LOGW("NodeSetup", QStringLiteral("删除旧%1文件失败（不影响本次提交）：%2").arg(strKindLabel, strFull));
        }
    } else {
        if (!foundation::Paths::ensureDir(foundation::Paths::recipes() + QStringLiteral("/assets/") + strStation, &strErr)) {
            QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), strErr);
            return;
        }
        try {
            hoOut.WriteRegion(strFull.toStdString().c_str());   // 20260908 ZJH 写裁剪后的 hoOut，不是 m_session.accumulated() 原值
        } catch (HalconCpp::HException& e) {
            QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), QStringLiteral("写区域文件失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
            return;
        }
        if (!m_solution.setParam(strStation, strNode, RegionEditSession::paramKey(kind), strRel, m_registry, &strErr, &lstFixes)) {
            QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), strErr);
            return;
        }
    }
    // 20260907 ZJH 与训练链同一个约定（终审 I1）：setParam 成功只代表"参数进了方案"，真正的 create_shape_model
    // 在工位线程的 applyParams 里异步执行，这里只提交计数、不等结果——bumpTrainRequest 失败是"半成功"（区域文件
    // /参数已经落盘），提示但不回滚，用户可以再点一次「完成」重试（此时会话已重新读回刚写的文件当初始区域）
    QString strBumpErr;
    const bool bBumped = bumpTrainRequest(strStation, strNode, &strBumpErr);
    endRegionSession();
    emit paramsChanged();   // 20260909 ZJH U1-d Task 4：原 m_pProps->refresh()，本类不认识属性面板
    if (!bBumped) {
        // 20260908 ZJH 修复轮 1 minor(b)：bumpTrainRequest 失败不能再说「已保存…并提交重训」——那句话在撒谎，
        // 区域文件/参数确实落盘了，但计数没提交上去，建模不会按新区域重跑。把失败原因摆出来
        hint(QStringLiteral("已保存%1，但提交重训失败：%2").arg(strKindLabel, strBumpErr), true);
        return;
    }
    hint(QStringLiteral("已保存%1并提交重训 %2/%3").arg(strKindLabel, strStation, strNode), false);
}

void NodeSetupController::onRegionCancel() {
    // 20260907 ZJH 一个按钮两种文案：区域编辑条 Edit 模式下是「取消」，Inspect 模式下是「关闭」（PreviewStrip
    // 内部按 RegionBarMode 决定文案），两者发的都是同一个 regionCancel 信号——按"当前哪种模式在跑"分派
    if (m_bInspecting) { endInspect(); return; }
    if (m_session.active()) endRegionSession();
}

void NodeSetupController::endRegionSession() {
    // 20260907 ZJH beginRegionSession 每一步的逆操作，成对出现：ROI 编辑（若还开着）→ 会话状态 → 编辑区域叠加 →
    // 静态底图 → 区域编辑条 → ROI 三元组钉住 → enterRoiUi 的界面收放。finishRoiUi 排最后：它内部会把
    // m_bRoiUiActive 判断过一遍再决定要不要真的做那几步"成对"还原，前面几步谁先谁后不影响它
    if (m_view.roiEditing()) m_view.endRoiEdit(false);
    m_session.end();
    m_view.clearEditRegion();
    m_view.endStaticImage();
    m_view.setRegionBarMode(SetupRegionBar::Hidden, QString());
    m_strRoiStation.clear();
    m_strRoiNode.clear();
    // 20260908 ZJH 修复轮 1 minor(d)：会话底图与形状选择一起释放/清空——不留着上一个会话已经不代表任何东西
    // 的 HALCON 对象（同 HalconView::endStaticImage 处理 m_hoStatic 的既有风格），m_strSessionShape 清空后
    // 若哪天代码路径变化、误在会话外读到它，读到的是空串而不是上一个会话的陈旧形状名
    m_hoSessionRef = HalconCpp::HImage();
    m_strSessionShape.clear();
    finishRoiUi();
}

// ============================================================================
// 检视模式（原 EditorWindow::beginInspect / endInspect，逐字搬）：在参考图上叠显已训练模型的轮廓/训练域原点/
// 掩模/负区域与估计对比度，供用户核对训练结果，不做任何写操作。界面复用 ROI 编辑那一套 enterRoiUi/finishRoiUi，
// 静态底图与叠加走 beginStaticImage/setStaticOverlays/setEditRegion（同 beginRegionSession，只是这里画的是只读信息）
// ============================================================================

bool NodeSetupController::beginInspect() {
    const QString strStation = m_strTargetStation, strNode = m_strTargetNode;
    QString strErr;
    HalconCpp::HImage ref;
    // 20260908 ZJH 没训练过（refImage 从没写过/文件被删）就没有底图可看，礼貌拒绝——不进任何界面状态
    if (!loadRefImage(strStation, strNode, &ref, &strErr)) {
        QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), QStringLiteral("尚未训练（%1）").arg(strErr));
        return false;
    }
    // 20260908 ZJH stem 规则必须与算子 ShapeMatchTool::assetStem（ShapeMatchTool.cpp:61）逐字一致：modelFile
    // 非空用它、否则用 refImage，取绝对路径后去掉最后一个扩展名——两处算出同一个 stem 才能找到同一份资产
    const QString strModelRel = nodeParam(strStation, strNode, QStringLiteral("modelFile"));
    QString strStem = abi::resolveRecipePath(strModelRel.isEmpty() ? nodeParam(strStation, strNode, QStringLiteral("refImage")) : strModelRel);
    // 20260908 ZJH 与算子同款修复（ShapeMatchTool.cpp:66）：Windows 路径分隔符可能是 '\\'，只找 '/' 会在反斜杠
    // 路径下把 nSlash 算小，反斜杠之后、真正文件名之前的 '.' 被误当成扩展名分界点——qMax 兼容两种分隔符
    const int nSlash = qMax(strStem.lastIndexOf(QLatin1Char('/')), strStem.lastIndexOf(QLatin1Char('\\')));
    const int nDot = strStem.lastIndexOf(QLatin1Char('.'));
    if (nDot > nSlash) strStem = strStem.left(nDot);
    QFile fJson(strStem + QStringLiteral(".model.json"));
    // 20260908 ZJH 参考图存在但 .model.json 缺失 = 训练过旧版本/从未真正建模成功——两种情况都不该硬着头皮
    // 往下读，缺哪个文件直接摆出来，用户知道该重新点「训练」
    if (!fJson.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), QStringLiteral("尚未训练或模型为旧版，请先训练（缺 %1）").arg(fJson.fileName()));
        return false;
    }
    const QJsonObject o = QJsonDocument::fromJson(fJson.readAll()).object();
    // 20260908 ZJH 收尾波 C2：读完立刻关句柄，绝不让它一路开到函数结束、跨过后面的 QMessageBox 与
    // beginStaticImage 静态图会话（用户可能在检视界面停留很久）。原因是 Windows 的文件共享语义：本进程还开着
    // 这份 `.model.json` 时，工位线程那边算子的 commitTmpFile（QFile::remove(旧文件) + QFile::rename(.tmp)）
    // 会直接失败（ERROR_SHARING_VIOLATION），用户看到的是「写训练摘要失败（磁盘空间或权限）」——而磁盘和权限
    // 都没问题，真正的原因是检视窗还开着。终审 I2 的「先写 .tmp 再改名」是写侧的一半，读侧不松手同样会把它顶掉。
    // 注：QFile::fileName() 在 close() 之后仍然有效，下面的错误文案照常点名这份文件
    fJson.close();
    // 20260908 ZJH 终审 I2（读侧的一半）：缺键校验绝不能省。`.model.json` 由工位线程在 train() 里写、本函数在主线程读，
    // 训练刚开始/正在写的一瞬间读到的可能是空文件或半份 JSON——fromJson 对残缺输入返回**空对象**而不报错，
    // 于是 domainCentroidRow/Col 静默变 0、roi 四角全 0，轮廓被画到图像左上角、原点十字落在 (0,0)，
    // 一条错都不报却全是错的（算子侧 readModelJson（ShapeMatchTool.cpp）早就做了同款检查，这一半原先漏了）。
    // 写侧已改成「先写 .tmp 再改名」把窗口消掉，这里是第二道闸：手改坏文件、旧版本残留、跨卷改名失败都还能兜住
    for (const char* szKey : {"domainCentroidRow", "domainCentroidCol", "roi"}) {
        if (!o.contains(QLatin1String(szKey))) {
            QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), QStringLiteral("训练摘要不完整（可能正在重训），请稍后再试：%1").arg(fJson.fileName()));
            return false;
        }
    }
    // 20260908 ZJH 训练域重心 + 用户设的原点偏移 = 模型坐标系原点落在参考图上的实际行列（与 ShapeMatchTool.cpp
    // 的 dRefRow/dRefCol 同一条公式）——轮廓落图、原点十字都按这一点摆。originRow/Col 缺省 0 是**合法**语义
    // （用户没设原点偏移就是 0），故不在上面的必需键清单里
    const double dRefRow = o.value("domainCentroidRow").toDouble() + o.value("originRow").toDouble();
    const double dRefCol = o.value("domainCentroidCol").toDouble() + o.value("originCol").toDouble();
    QVector<abi::OverlayItem> ov;
    try {
        // 20260908 ZJH 训练时圈的 ROI 矩形（Info 色）：四角按 左上/右上/右下/左下 摆，与 abi::OverlayItem::pts
        // 对 Rect 的约定（Overlay.h:19）一致
        const QJsonObject r = o.value("roi").toObject();
        abi::OverlayItem roiItem; roiItem.kind = abi::OverlayKind::Rect; roiItem.color = abi::OverlayColor::Info;
        roiItem.pts = {QPointF(r.value("c1").toDouble(), r.value("r1").toDouble()), QPointF(r.value("c2").toDouble(), r.value("r1").toDouble()),
                       QPointF(r.value("c2").toDouble(), r.value("r2").toDouble()), QPointF(r.value("c1").toDouble(), r.value("r2").toDouble())};
        ov.push_back(roiItem);
        // 20260908 ZJH 模型轮廓（.contours.hobj，模型坐标系、原点已偏移）平移到参考图坐标系：与
        // ShapeMatchTool.cpp:189 训练时算 m_dRefRow/m_dRefCol 用的同一个 HomMat2dTranslate(row, col) 参数顺序
        HalconCpp::HXLDCont cont;
        cont.ReadObject((strStem + QStringLiteral(".contours.hobj")).toStdString().c_str());
        HalconCpp::HHomMat2D t; t.HomMat2dIdentity(); t = t.HomMat2dTranslate(dRefRow, dRefCol);
        ov += contoursToOverlay(cont.AffineTransContourXld(t), abi::OverlayColor::Ok);   // 与 ShapeMatchTool.cpp 同一份抽稀逻辑，已复制到本文件匿名命名空间
        // 20260908 ZJH 负区域文件是可选的（没画过就没有）：存在才读、才叠红色边界，不存在不是错误
        const QString strClutter = abi::resolveRecipePath(nodeParam(strStation, strNode, QStringLiteral("clutterFile")));
        if (!strClutter.isEmpty() && QFile::exists(strClutter)) {
            HalconCpp::HRegion clutter; clutter.ReadRegion(strClutter.toStdString().c_str());
            ov += contoursToOverlay(clutter.GenContourRegionXld("border"), abi::OverlayColor::Ng);
        }
        ov += originCross(dRefRow, dRefCol, abi::OverlayColor::Ok);
        // 20260908 ZJH 掩模也是可选的；读到才用 setEditRegion 半透明填充（同 RegionEditSession::fillColor(Mask)
        // 与区域会话用的同一种颜色语义），检视模式下这块区域只读、不能再编辑
        const QString strMask = abi::resolveRecipePath(nodeParam(strStation, strNode, QStringLiteral("maskFile")));
        // 20260908 ZJH 前面这些读文件/建叠加步骤全部成功才走到这里——beginStaticImage 之后的任何失败（包括紧
        // 接着的掩模读取）都会落进下面的 catch，catch 里对称调用 endStaticImage()，不会留下"视图已经切到静态
        // 但状态没跟上"的半吊子中间态
        m_view.beginStaticImage(ref);
        if (!strMask.isEmpty() && QFile::exists(strMask)) {
            HalconCpp::HRegion mask;
            mask.ReadRegion(strMask.toStdString().c_str());
            m_view.setEditRegion(mask, RegionEditSession::fillColor(RegionEditSession::Kind::Mask));
        }
    } catch (HalconCpp::HException& e) {
        QMessageBox::warning(dialogParent(), QStringLiteral("Quartz"), QStringLiteral("读模型资产失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
        m_view.endStaticImage();   // 20260908 ZJH 对称收尾：beginStaticImage 之后失败绝不能把视图留在静态模式
        return false;
    }
    m_view.setStaticOverlays(ov);
    m_bInspecting = true;
    m_strRoiStation = strStation;
    m_strRoiNode = strNode;   // 20260908 ZJH 钉住三元组，理由与 beginRegionSession 相同：与普通 ROI 编辑的约定形状保持一致
    enterRoiUi();
    m_view.setRoiButtonsVisible(false);   // 检视模式没有确定/取消，只有区域条自己的「关闭」
    m_view.setRegionBarMode(SetupRegionBar::Inspect, QStringLiteral("检视"));
    m_view.setRegionInfo(QStringLiteral("对比度 低/高/最小 = %1/%2/%3 · 层数 %4 · 训练于 %5")
                             .arg(o.value("contrastLow").toDouble(), 0, 'f', 0).arg(o.value("contrastHigh").toDouble(), 0, 'f', 0).arg(o.value("minContrast").toDouble(), 0, 'f', 0)
                             .arg(o.value("numLevels").toInt()).arg(o.value("trainedAt").toString()));
    return true;
}

void NodeSetupController::endInspect() {
    // 20260908 ZJH beginInspect 每一步的逆操作，成对出现，顺序与 endRegionSession 一致：视图（静态图+叠加+
    // 编辑区域一并清掉）→ 区域条 → ROI 三元组钉住 → enterRoiUi 的界面收放排最后
    m_bInspecting = false;
    m_view.endStaticImage();   // 内部清静态叠加与编辑区域
    m_view.setRegionBarMode(SetupRegionBar::Hidden, QString());
    m_strRoiStation.clear();
    m_strRoiNode.clear();
    finishRoiUi();
}

}
