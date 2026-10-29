#include "NodeSetupWindow.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "PendingEdit.h"   // 20260925 ZJH P1 复查 R4：快捷键试跑前先提交输入框
#include "ElidedChip.h"    // 20260925 ZJH A6：左下角「本节点」胶囊（会让路的标签）
#include "FieldPicker.h"   // 20260925 ZJH B2：scalarPreview
#include "NodeImageViews.h"   // 20260925 ZJH B5：本节点可切到哪几张图
#include <QSet>               // 20260925 ZJH B5：这一轮结果里有的图键
#include "JudgePage.h"   // 20260914 ZJH M1-T5：判定页
#include "OutputPage.h"  // 20260914 ZJH M1-T4：输出页
#include "RegionPage.h"  // 20260914 ZJH M1-T6：区域页
#include "CavityPage.h"  // 20260928 ZJH ⑤b P6b：穴位页（CavityTeach 的纯函数随它进来）
#include "RulesPage.h"   // 20260929 ZJH P5e-3：规则页（计算节点）
#include "FieldPickerDialog.h"   // 20260929 ZJH P5e-3：规则页「插入字段…」弹的选字段窗
#include "InstanceRegions.h"   // 20260928 ZJH ⑤b P6b：cavityModelFingerprint（写回存指纹、过期判定，与体检同一个函数）
#include <algorithm>     // 20260929 ZJH P5e-3：规则页放宽右栏（std::min / std::max）
#include <limits>        // 20260928 ZJH ⑤b P6b：重新归位定不出间距时容差给无穷大
#include <utility>       // 20260928 ZJH ⑤b P6b：std::exchange（取走在途的穴位派工）
#include "ProfileChart.h" // 20260915 ZJH U-06：设定页下方的幅值曲线
#include <QHBoxLayout>   // 20260925 ZJH A6：底部一行（胶囊 + 提示行）
#include <QJsonArray>    // 20260914 ZJH M1-T4：extra["outputs"] 是字段名数组
#include "AppSettings.h"   // 20260914 ZJH M1-T4（D3）：改参后是否自动运行到此

#include "HalconView.h"
#include "LocalRunHint.h"       // 20260909 ZJH 本地试跑提示文案：与编辑器共用同一份（不是复制一份改措辞）
#include "Logger.h"
#include "NodeSetupBar.h"
#include "NodeSetupController.h"
#include "Overlay.h"            // 20260909 ZJH abi::OverlayItem：本地结果的叠加要按节点名筛一遍再交给静态叠加
#include "CheckItem.h"          // 20260928 ZJH ⑤b P4：kFieldOks / kFieldPayloadInst（逐个的结论、剖面留的是第几个）
#include "PathExpand.h"         // 20260909 ZJH 「换图…」起始目录：把节点里 imageFile 的 ${VAR} 展开后取所在目录
#include "Paths.h"
#include "PreviewStrip.h"
#include "PreviewStripSetupView.h"
#include "PropertyModel.h"      // 20260909 ZJH strAction=="roi" 那一路要现查这个键的形状与当前值（与属性面板同一份模型）
#include "PropertyPanel.h"
#include "TemplateArtifacts.h"   // 20260909 ZJH U1-e B：refreshTemplatePane 读一份模板资产交给浏览窗
#include "TemplatePane.h"
#include "Theme.h"
#include "ToolCatalog.h"        // 20260909 ZJH 标题 chip 第三段：类型注册名 → 中文名

#include <QCloseEvent>
#include <QPointer>      // 20261025 ZJH P2-b4c：会话闸里认窗口还在不在
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QSplitter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDir>
#include <QTabWidget>   // 20260914 ZJH M1-T5：右栏「设定 | 判定」两页
#include "ModelPage.h"     // 20260919 ZJH 用户 09-19：建模主线页
#include "NodeRail.h"      // 20260921 ZJH 用户 09-21：左侧节点栏，换节点不关窗
#include "TemplateList.h" // 20260920 ZJH 用户 09-20：多模板清单的纯逻辑（解析/规范序列化/校验）

#include <QInputDialog>   // 20260920 ZJH 多模板：重命名用的小输入框
#include <QLineEdit>      // 20260920 ZJH QInputDialog::getText 的 EchoMode 参数要它的完整定义
#include "ModelSetup.h"    // 20260919 ZJH 主线的纯逻辑（哪一步做完了、默认框多大）
#include "ModelSuggest.h"  // 20260919 ZJH P3 自动建议（对标 MERLIC easyTouch）
#include "ModelHealth.h"   // 20260919 ZJH 模型区体检（大恒 QShapeModelTeachWidget 那一手的加强版）
#include "StandardShape.h" // 20260919 ZJH 标准形状建模（对标创科「标准形状…」）
#include "TemplateBundle.h"// 20260919 ZJH 模板存/装载（三家都有）
#include <QCheckBox>    // 20260914 ZJH M1-T4：设定页「显示专家参数」
#include <QTimer>       // 20260914 ZJH M1-T4：改参去抖自动运行到此
#include <QVBoxLayout>
#include <QWidget>

namespace quartz::ui {

namespace {
// 20260909 ZJH 属性面板固定宽度（设计 §5.1 版面图）。与编辑器右栏 360 略窄：本窗口没有工具箱那一列，
// 中间的画面越大越有用（ROI 手柄要拖得准），330 是「参数名 + 编辑器 + 单位」三段刚好不截断的下限
// 20260921 ZJH 节点栏宽度：够摆下常见的节点名（「形状匹配」「粗基准」这种 3~5 个字），
// 再宽就白占画面。名字更长时 NodeRail 自己省略中段，不把整条栏撑开
constexpr int kNodeRailWidth = 132;
constexpr int kPropsWidth = 330;
constexpr int kRulesPanelWidth = 640;   // 20260929 ZJH P5e-3：计算节点的规则表八栏，右栏放宽到这么宽

// 20260928 ZJH ⑤b P6b：把一张图包成本地执行器的帧；没图 / 包失败给空指针（执行器对相机来源没帧会报一句人话）。
// 判空与包帧放在同一个 try 里——理由同 runLocal 那段（HObject 赋值走 HALCON 引用计数，句柄异常时会抛）
abi::FramePtr frameOf(const HalconCpp::HImage& hoImage) {
    try {
        if (!hoImage.IsInitialized()) return abi::FramePtr();
        auto pFrame = std::make_shared<abi::Frame>();
        pFrame->hoImage = hoImage;
        return pFrame;
    } catch (HalconCpp::HException& e) {
        QZ_LOGW("NodeSetupWindow", QStringLiteral("图打包成帧失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
        return abi::FramePtr();
    }
}
}   // namespace

NodeSetupWindow::NodeSetupWindow(vision::Solution& solution, const vision::ToolRegistry& registry, QWidget* pParent)
    : QMainWindow(pParent), m_solution(solution), m_registry(registry) {
    setWindowTitle(tr("Quartz 节点设置"));
    resize(1400, 860);
    // 20260909 ZJH 关闭 = 隐藏（设计 §5.1）：main.cpp 把本窗口当单例持有，用户每次点「模板设置」都回到同一个
    // 对象。WA_DeleteOnClose 本来就默认为假，显式写出来是为了让"关窗不会析构本对象"成为一条读代码时看得见的
    // 约定——closeEvent 里 cancelAll()、放开钉住的帧、把在途试跑作废，全都建立在"对象还活着"之上
    setAttribute(Qt::WA_DeleteOnClose, false);

    // ============================================================================
    // 版面：顶 NodeSetupBar（44 高）+ 水平分割器{ PreviewStrip | PropertyPanel } + 底部提示行。
    // 与 RunWindow/FlowEditController 一样用"中央部件 + QVBoxLayout"而不是 QMainWindow::setMenuWidget()：
    // 三个窗口的顶栏摆法保持同一种，将来调高度/间距只需看一处
    // ============================================================================
    m_pBar = new NodeSetupBar(this);

    m_pPreview = new PreviewStrip(this);
    // 20260909 ZJH 属性面板**不调** setReadOnly(true)：PropertyPanel 缺省即可编辑（见其头文件 m_bReadOnly 处
    // 注释"缺省可编辑…只读是显式选择"）。本窗口存在的理由就是改这一个节点的参数
    m_pProps = new PropertyPanel(m_solution, m_registry, this);
    // 20260925 ZJH B2：「选…」窗的试跑值取本窗口上一次本地试跑（流程用方案现行——本窗口没有草稿）
    m_pProps->setFieldValueProvider([this](const QString& strKey) { return scalarPreview(m_mapLastScalars.value(strKey)); });

    // 20260909 ZJH U1-e B（设计 §4.3）：右栏由"只有属性面板"改成上下两块——上面照旧是参数表，下面是新的
    // 「模板」浏览窗（常驻显示这个节点已经训练出来的参考图/轮廓/掩模/负区域）。为什么摆在右栏而不是另开一列：
    // 用户改的是**这个节点**的参数，模板是这些参数的产物，两者同一列上下相邻，改一个数就能立刻低头对一眼；
    // 中间那张大工作图仍然完整留给 ROI/掩模/负区域的在图交互，一个像素都没让出去
    m_pTemplate = new TemplatePane(this);

    m_pRightSplit = new QSplitter(Qt::Vertical, this);
    // 20260914 ZJH M1-T5（学基恩士 K5）：右栏上半改成「设定 | 判定」两页。上下限从此只在判定页改，
    // 设定页把 Judge 档藏起来——同一个数在两处都能改，用户改了一处看另一处没变，就会以为软件坏了
    m_pJudge = new JudgePage(this);
    m_pJudge->setSetParamFn([this](const QString& strKey, const QVariant& value, QString* pErr) {
        // 20261007 ZJH P2-5a 复审 Minor 9：判定页的写入同样过写闸（按品种 BV 节点的模板级键只读）与插件同一套跨键规则——原来只有设定页的提交闸拦着
        const QString strDeny = bvWriteDenied(strKey, value);                    // 20261007 ZJH 锁 / 跨键
        if (!strDeny.isEmpty()) {                                                // 20261007 ZJH 拦下
            if (pErr) *pErr = strDeny;                                           // 20261007 ZJH 交出原因
            return false;                                                        // 20261007 ZJH 不写
        }
        QStringList lstFixes;   // setParam 第 7 参是 QStringList*，传局部变量的地址（同本文件其它调用点）
        const bool bOk = m_solution.setParam(m_strStation, m_strNode, strKey, value, m_registry, pErr, &lstFixes);
        undoAck();   // 20261025 ZJH P2-b4c 评审 I1：判定页不发 paramCommitted——当场认下
        return bOk;
    });
    // 20260929 ZJH P5e-4：计算节点改限要拿 rules 原文——读方案里这个节点的现值
    m_pJudge->setParamValueFn([this](const QString& strKey) {
        const vision::StationDef* pDef = m_solution.station(m_strStation);
        const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strNode) : nullptr;
        return pNode ? pNode->params.value(strKey) : QVariant();
    });
    // 20260914 ZJH 限值写回成功 → 设定页刷新（它虽然藏了 Judge 档，但参数表的"脏"状态要跟上）→
    // 本地重跑一次让灯立刻按新上下限翻（M1-T4「改参自动运行到此」在判定页先落地）
    connect(m_pJudge, &JudgePage::limitChanged, this, [this](const QString&) {
        m_pProps->refresh();
        refreshRulesPage();   // 20260929 ZJH P5e-4：计算节点的限值写进了 rules——规则页跟上
        // 20260914 ZJH M1-T4：与设定页改参走同一条去抖路——两条路径两种时序，将来会咬人
        scheduleAutoRun();
    });
    m_pAutoRunTimer = new QTimer(this);
    m_pAutoRunTimer->setSingleShot(true);
    m_pAutoRunTimer->setInterval(300);   // 总体计划 M1-T4 给的数
    connect(m_pAutoRunTimer, &QTimer::timeout, this, [this] {
        if (m_strNode.isEmpty()) return;
        // 20260918 ZJH 用户 09-18「单个节点运行」：改参数后只重跑本节点，上游用上一轮的结果——
        // 这是本窗口里点得最频繁的一条路径（拖一次阈值就跑一次），上游那些重算子没有任何理由跟着重来
        runLocal(m_strNode, tr("参数已改；"), true);
    });
    // 20260914 ZJH M1-T4：设定页「标准 / 详细」。缺省只看现场档（Field）；勾「显示专家参数」才露 Expert 与 Display。
    // 用一个复选框而不是两个子页签：两页各放一份 PropertyPanel 就有两个提交入口盯着同一个节点，
    // 一处改了另一处要跟着刷，多一条同步路径不如少一条。Judge 档在两种模式下都藏——它归判定页
    auto* pSettingsPage = new QWidget(this);
    auto* pSettingsLayout = new QVBoxLayout(pSettingsPage);
    pSettingsLayout->setContentsMargins(0, 0, 0, 0);
    pSettingsLayout->addWidget(m_pProps, 1);
    // 20260915 ZJH U-06 调参辅助（学基恩士「边缘波形」）：设定页下方的幅值曲线——卡尺这类输出 profile 的算子，
    // 运行到此之后这里画灰度剖面、全部边候选与 ±阈值线；拖阈值线松手 = 写回 threshold 并自动运行到此，
    // 不必重跑就能看到哪些候选会进出。没有 profile 的节点整块藏起来
    m_pProfile = new ProfileChart(pSettingsPage);
    m_pProfile->hide();
    pSettingsLayout->addWidget(m_pProfile, 0);
    connect(m_pProfile, &ProfileChart::thresholdChanged, this, [this](double dThreshold) {
        QStringList lstFixes;
        QString strErr;
        if (!m_solution.setParam(m_strStation, m_strNode, QStringLiteral("threshold"), dThreshold, m_registry, &strErr, &lstFixes)) {
            hint(tr("阈值没写进去：%1").arg(strErr), true);
            return;
        }
        m_pProps->refresh();   // 设定页的「边幅值阈值」那一行要跟上
        emit paramCommitted(m_strStation, m_strNode, QStringLiteral("threshold"));
        scheduleAutoRun();     // 曲线随新阈值重画（候选进出立刻可见）
    });
    // 20260921 ZJH 「显示专家参数」那颗勾选框已删（用户 09-21：「参数是折叠的导致做起来很麻烦」）。
    // 它原先把专家/显示两档整个藏起来，于是现场要调对比度、极性这类常用项，得先找到并勾上这个框，
    // 勾出来之后还是按组折叠的树 —— 两层遮挡，而且展开状态不记忆，每次重建都打回原形。
    // 参数砍到十几个之后没有再分层的必要：判定档仍然藏着（上下限只在判定页改，那是既有分工），
    // 其余一律直接摆出来。真正不该让人随手碰的那些已经移进 Hidden 档，压根不进这棵树
    m_pProps->setHiddenTiers({abi::ParamTier::Judge});
    auto* pRightTabs = new QTabWidget(this);
    m_pRightTabs = pRightTabs;
    // 20260919 ZJH 「建模」摆在**第一页**（用户 09-19「制作模板的过程有点反人类了」）。
    // 对标康耐视 In-Sight 左边那条应用步骤栏：做模板是打开这个窗口的头号理由，它就该是第一眼看到的东西。
    // 非模板类节点（斑点、卡尺…）没有 refImage，refreshModelPage 会把这一页整个藏掉
    m_pModel = new ModelPage(this);
    connect(m_pModel, &ModelPage::stepActionRequested, this, &NodeSetupWindow::onModelStep);
    connect(m_pModel, &ModelPage::suggestRequested, this, &NodeSetupWindow::onModelSuggest);
    connect(m_pModel, &ModelPage::standardShapeRequested, this, &NodeSetupWindow::onStandardShape);
    connect(m_pModel, &ModelPage::exportRequested, this, &NodeSetupWindow::onExportTemplate);
    connect(m_pModel, &ModelPage::importRequested, this, &NodeSetupWindow::onImportTemplate);
    // 20260919 ZJH 「完成建模」= 既有的训练链（存参考图 + 提交重训 + 自动运行到此），一颗按钮走完。
    // 对标康耐视 PatMax 的那颗 OK：**没有单独的训练按钮**，也不必再手点一次「试跑」
    connect(m_pModel, &ModelPage::commitRequested, this, [this] { runAction(QStringLiteral("train"), QString()); });
    // 20260920 ZJH 多模板清单的五个动作
    connect(m_pModel, &ModelPage::templateSelected, this, &NodeSetupWindow::onTplSelected);
    connect(m_pModel, &ModelPage::templateToggled, this, &NodeSetupWindow::onTplToggled);
    connect(m_pModel, &ModelPage::templateAddRequested, this, &NodeSetupWindow::onTplAdd);
    connect(m_pModel, &ModelPage::templateRemoveRequested, this, &NodeSetupWindow::onTplRemove);
    connect(m_pModel, &ModelPage::templateRenameRequested, this, &NodeSetupWindow::onTplRename);
    pRightTabs->addTab(m_pModel, tr("建模"));
    pRightTabs->addTab(pSettingsPage, tr("设定"));
    // 20260914 ZJH M1-T6（学基恩士 K4「区域页」）：第二页。形状下拉（算子给选时才出现）+ 当前可见的 ROI 行，
    // 每行一颗「在图上编辑」——走的是 runAction("roi", key) 那条既有的编辑链（与设定页那颗按钮同一条路），
    // 本页只是把"看哪里"从几十行参数里单独拎出来。改形状写回经 Solution::setParam（与判定页同一个注入）
    m_pRegion = new RegionPage(this);
    m_pRegion->setSetParamFn([this](const QString& strKey, const QVariant& value, QString* pErr) {
        // 20261007 ZJH P2-5a 复审 Minor 9：区域页改形状等同样过写闸与跨键规则（同判定页）
        const QString strDeny = bvWriteDenied(strKey, value);                    // 20261007 ZJH 锁 / 跨键
        if (!strDeny.isEmpty()) {                                                // 20261007 ZJH 拦下
            if (pErr) *pErr = strDeny;                                           // 20261007 ZJH 交出原因
            return false;                                                        // 20261007 ZJH 不写
        }
        QStringList lstFixes;
        const bool bOk = m_solution.setParam(m_strStation, m_strNode, strKey, value, m_registry, pErr, &lstFixes);
        undoAck();   // 20261025 ZJH P2-b4c 评审 I1：区域页不发 paramCommitted——当场认下
        return bOk;
    });
    connect(m_pRegion, &RegionPage::editRequested, this, [this](const QString& strKey) { runAction(QStringLiteral("roi"), strKey); });
    connect(m_pRegion, &RegionPage::shapeChanged, this, [this](const QString&) {
        m_pProps->refresh();    // 设定页的 shape 行与随之显隐的 Roi 行要跟上
        refreshRegionPage();    // 本页的可见 Roi 行随形状变
        scheduleAutoRun();      // M1-T4：改参去抖自动运行到此
    });
    pRightTabs->addTab(m_pRegion, tr("区域"));
    // 20260928 ZJH ⑤b P6b（R11）：「穴位」页，紧挨着「区域」（都是「看哪里」）。只三个匹配显示，refreshCavityPage 按规格显隐。
    // 要跑一轮的（示教 / 补新穴 / 重新归位）走 runCavityJob；只改列表的（删、加、编号、改坐标、清空）直接写回；核对 = 运行到此
    m_pCavity = new CavityPage(this);
    connect(m_pCavity, &CavityPage::teachRequested, this, [this](bool bOnReference) {
        runCavityJob(bOnReference ? CavityJob::TeachRef : CavityJob::TeachWork);
    });
    connect(m_pCavity, &CavityPage::mergeRequested, this, [this] { runCavityJob(CavityJob::Merge); });
    connect(m_pCavity, &CavityPage::relocateRequested, this, [this] { runCavityJob(CavityJob::Relocate); });
    connect(m_pCavity, &CavityPage::verifyRequested, this, &NodeSetupWindow::onRunToNode);
    connect(m_pCavity, &CavityPage::cavitiesEdited, this, [this](const QVector<CavityPt>& vec, const QString& strWhat) { applyCavities(vec, strWhat); });
    connect(m_pCavity, &CavityPage::toleranceEdited, this, [this](double dTol) {
        QStringList lstFixes;
        QString strErr;
        if (!m_solution.setParam(m_strStation, m_strNode, QStringLiteral("cavityTol"), dTol, m_registry, &strErr, &lstFixes)) {
            m_pCavity->setMessage(tr("容差没写进去：%1").arg(strErr), true);
        } else {
            m_pCavity->setMessage(QString(), false);
            emit paramCommitted(m_strStation, m_strNode, QStringLiteral("cavityTol"));
            scheduleAutoRun();   // 改完容差自动运行到此 = 核对（穴位内外随容差变）
        }
        refreshCavityPage();     // 成败都照方案现值重摆（失败时容差框退回原值）
    });
    pRightTabs->addTab(m_pCavity, tr("穴位"));
    // 20260929 ZJH P5e-3（表达式判定）：「规则」页——计算节点的规则表。只计算节点显示（refreshRulesPage），打开计算节点就落在这一页。
    // 写回经 setParam("rules")（与别的页同一个注入）；页里整张表写对了才会调到这里（裁定 P5-p）
    m_pRules = new RulesPage(this);
    m_pRules->setSaveFn([this](const QString& strJson, QString* pErr) {
        QStringList lstFixes;
        return m_solution.setParam(m_strStation, m_strNode, QStringLiteral("rules"), strJson, m_registry, pErr, &lstFixes);
    });
    // 选字段：候选按计算规则的需求收（数 / 文字 / 真假或它们的列表，与体检同一判据）；值列是上一次试跑的
    m_pRules->setPickFn([this](QWidget* pParent, QString* pstrNode, QString* pstrField) {
        const vision::StationDef* pDef = m_solution.station(m_strStation);
        if (!pDef) return false;
        const QVector<FieldCand> vecFields = fieldCandidates(pDef->flow, m_registry, m_strNode, vision::RefNeed::ScalarOrIndexed);
        QString strPicked;
        if (!pickNodeRef(pParent, tr("插入字段"), static_cast<int>(vision::NodeRefFormat::FieldRef), upstreamNodes(pDef->flow, m_strNode), vecFields,
                         [this](const QString& strKey) { return scalarPreview(m_mapLastScalars.value(strKey)); }, QString(), &strPicked)) return false;   // 取消
        const int nDot = static_cast<int>(strPicked.lastIndexOf(QLatin1Char('.')));   // 切在最后一个点（节点名可含点，全仓口径）
        if (nDot <= 0) return false;
        *pstrNode = strPicked.left(nDot);
        *pstrField = strPicked.mid(nDot + 1);
        return true;
    });
    connect(m_pRules, &RulesPage::rulesCommitted, this, [this](const QString&) {
        emit paramCommitted(m_strStation, m_strNode, QStringLiteral("rules"));   // 编辑器 / 运行画面的参数面板跟上
        scheduleAutoRun();   // 试算 = 自动运行到此（只跑本节点、上游用上一轮结果，裁定 P5-q）
    });
    pRightTabs->addTab(m_pRules, tr("规则"));
    pRightTabs->addTab(m_pJudge, tr("判定"));
    // 20260914 ZJH M1-T4（学基恩士 K11「勾选输出」）：第三页。勾选存进节点的 extra["outputs"]，
    // 消费方是 M4 的输出分配表（本页的提示里明说"接通后生效"）
    m_pOutput = new OutputPage(this);
    m_pOutput->setSaveFn([this](const QStringList& lstSelected, QString* pErr) {
        QJsonArray arr;
        for (const QString& s : lstSelected) arr.append(s);
        return m_solution.setNodeExtra(m_strStation, m_strNode, QStringLiteral("outputs"), arr, pErr);
    });
    pRightTabs->addTab(m_pOutput, tr("输出"));
    m_pRightSplit->addWidget(pRightTabs);
    m_pRightSplit->addWidget(m_pTemplate);
    // 20260909 ZJH 初始 60/40（设计 §4.3）：参数表是主要操作对象、行数多，占大头；模板窗格给 40% 已经能把
    // 一张常见参考图看清楚。两份按窗口高度 860 折算，合计不留超出量（同上面水平分割器的既有做法）
    m_pRightSplit->setSizes({static_cast<int>(860 * 0.6), static_cast<int>(860 * 0.4)});
    m_pRightSplit->setStretchFactor(0, 1);   // 窗口变高时多出来的高度给参数表（能多露几行）
    m_pRightSplit->setStretchFactor(1, 0);   // 模板窗格按内容驱动，不跟着一起长
    // 20260909 ZJH 两栏都不许被拖没：模板窗格里是原生 HALCON 窗口（同中间那栏的理由，0 高既没意义又给
    // SetWindowExtents 喂非法尺寸）；参数表拖没了就再也回不去（本窗口存在的理由就是改参数）。
    // 想暂时不看模板可以把分割条拖到窗格的最小高度 240，够用
    m_pRightSplit->setCollapsible(0, false);
    m_pRightSplit->setCollapsible(1, false);
    m_pRightSplit->setOpaqueResize(false);   // 20260909 ZJH 同下面水平分割器：原生 HALCON 窗口不进 Qt 合成栈，即时重排会留重影

    // 20260921 ZJH 最左边加一条节点栏（用户 09-21「每次绘制 ROI 都要单开一个界面」）。
    // 有了它，一次开窗把整条流程的节点调完，不必为了换一个节点而关窗回编辑器再弹一次
    m_pNodeRail = new NodeRail(this);
    connect(m_pNodeRail, &NodeRail::nodePicked, this, &NodeSetupWindow::onNodeRailPicked);

    m_pSplit = new QSplitter(Qt::Horizontal, this);
    m_pSplit->addWidget(m_pNodeRail);
    m_pSplit->addWidget(m_pPreview);
    m_pSplit->addWidget(m_pRightSplit);
    // 三份合计 = 上面 resize 的宽度，不留超出量让分割器自己去压缩某一栏
    m_pSplit->setSizes({kNodeRailWidth, 1400 - kPropsWidth - kNodeRailWidth, kPropsWidth});
    m_pSplit->setStretchFactor(0, 0);   // 节点栏：内容驱动宽度，窗口变宽不跟着变
    m_pSplit->setStretchFactor(1, 1);   // 画面：唯一"越大越有用"的区域，吃掉全部增减
    m_pSplit->setStretchFactor(2, 0);   // 属性面板：同节点栏
    // 20260921 ZJH 节点栏可以被拖窄甚至收起（不像画面那样必须留着）：
    // 只调一个节点的人不需要它，而收起之后拖回来只要抓那条分割线，不会像画面那样再也找不回边界
    // 20260909 ZJH 画面不许被拖到 0 宽：里面是原生 HALCON 窗口（WA_PaintOnScreen），0 宽既没意义又给
    // SetWindowExtents 喂非法尺寸；拖没之后两侧内容顶到一起也再没有可抓的边界能把它拉回来
    // （同 FlowEditController 对中列 setCollapsible(0,false) 的既有理由）
    m_pSplit->setCollapsible(1, false);   // 20260921 ZJH 画面从第 0 栏挪到第 1 栏（第 0 栏现在是节点栏）
    // 20260909 ZJH 关掉即时重排：拖动途中只画一条橡皮筋，松手才真正重排+重绘。原生 HALCON 窗口不进 Qt 合成栈，
    // 即时重排会在拖动途中留下整排重影 + 白块（用户实测，见 FlowEditController 构造函数同处注释）
    m_pSplit->setOpaqueResize(false);

    m_pHint = new QLabel(this);
    // 20260909 ZJH 提示文字来自试跑结果/训练失败原因/HALCON 错误信息，内容含节点名与算子自己写的错误串，
    // 都不完全可控，强制 PlainText 防 HTML 误解析（同 EditorToolBar::m_pHint 的既有防御）
    m_pHint->setTextFormat(Qt::PlainText);
    // 20260909 ZJH 起个对象名：QSS 将来要单独给提示行上色时有选择器可用；一次性界面驱动程序也靠它
    // findChild 取到这一行做断言（本窗口没有自动化用例，见头文件与任务报告）
    m_pHint->setObjectName(QStringLiteral("nodeSetupHint"));
    m_pHint->setContentsMargins(hvMargins(uiTokens().nSpace3, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(12, 4, 12, 4)
    m_pHint->setWordWrap(true);   // 20260909 ZJH 试跑失败原因可能很长（引擎点名节点 + 算子错误串），换行显示比截断好

    auto* pCentral = new QWidget(this);
    auto* pMainLayout = new QVBoxLayout(pCentral);
    pMainLayout->setContentsMargins(0, 0, 0, 0);
    pMainLayout->setSpacing(0);
    pMainLayout->addWidget(m_pBar, 0);
    pMainLayout->addWidget(m_pSplit, 1);
    // 20260925 ZJH A6：底部一行 = 左边「本节点」胶囊 + 右边原来的提示行（伸展、换行照旧）。
    // 位置照阿丘放在左下角；不放进顶上的 NodeSetupBar——它固定 44 高，已经挤了标题、节点标签、工作图来源和 7 个按钮
    m_pPill = new ElidedChip(pCentral);
    m_pPill->setObjectName(QStringLiteral("chip"));   // 套现成的 QLabel#chip 圆角样式（Theme.cpp）
    // 限宽：胶囊的最小宽度已被 ElidedChip 压到一个省略号，这里再给个上限，长节点名 + 长状态不会把提示行挤没
    m_pPill->setMaximumWidth(360);
    auto* pFootRow = new QWidget(pCentral);
    auto* pFootLayout = new QHBoxLayout(pFootRow);
    pFootLayout->setContentsMargins(uiTokens().nSpace3, uiTokens().nSpace1, 0, uiTokens().nSpace1);   // 右边不留：提示行自己带 12 px 内边距（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(12, 4, 0, 4)）
    pFootLayout->setSpacing(0);
    pFootLayout->addWidget(m_pPill, 0, Qt::AlignVCenter);
    pFootLayout->addWidget(m_pHint, 1);
    pMainLayout->addWidget(pFootRow, 0);
    setPill(NodePill{});   // 起始「本节点 --」
    setCentralWidget(pCentral);

    // ============================================================================
    // 接线
    // ============================================================================
    connect(m_pBar, &NodeSetupBar::pickImageClicked, this, &NodeSetupWindow::onPickImage);
    connect(m_pBar, &NodeSetupBar::grabFrameClicked, this, &NodeSetupWindow::onGrabFrame);
    connect(m_pBar, &NodeSetupBar::runAllClicked,    this, &NodeSetupWindow::onRunAll);
    connect(m_pBar, &NodeSetupBar::runToNodeClicked, this, &NodeSetupWindow::onRunToNode);
    connect(m_pBar, &NodeSetupBar::instanceChosen,   this, &NodeSetupWindow::onInstanceChosen);   // 20260928 ZJH ⑤b P4
    // 20260909 ZJH 「关闭」走 close() 而不是 hide()：close() 会经 closeEvent，那里才有 cancelAll()、放开
    // 钉住的帧、作废在途试跑这一整套收尾。直接 hide() 会把这些全跳过，留下一个挂着 drawing object 的半残状态
    connect(m_pBar, &NodeSetupBar::closeClicked, this, [this] { close(); });
    // 20260922 ZJH 确定 = 保留（丢掉快照即可，参数本来就已经生效并进方案了），关窗
    connect(m_pBar, &NodeSetupBar::okClicked, this, [this] {
        m_snapshots.clear();
        close();
    });
    // 20260922 ZJH 取消 = 回滚到开窗那一刻，关窗。回滚完**再**把快照作废，
    // 否则 closeEvent 里那道"还有没改完的"判断会再问一次
    connect(m_pBar, &NodeSetupBar::cancelClicked, this, [this] {
        const int nBack = rollbackParams();
        m_snapshots.clear();
        if (nBack > 0) {
            // 20260922 ZJH 回滚了什么要说出来。**尤其要说"装过的模板包退不回去"**：
            // 那条路把文件拷进了资产目录，参数写回旧值并不会把文件删掉——
            // 用户以为"取消 = 什么都没发生"，而那件事确实发生了
            hint(tr("已退回打开这个窗口时的参数（%1 项）；装过的模板包与已存的参考图不会退回").arg(nBack), false);
        }
        close();
    });

    // 20260909 ZJH 本地执行器。父对象给 this，随窗口析构（它的析构会 requestStop + quit + wait 等工作线程收尾）。
    // finished 是队列连接投回主线程的，槽里可以放心碰部件
    m_pLocalRunner = new LocalFlowRunner(m_registry, this);
    connect(m_pLocalRunner, &LocalFlowRunner::finished, this, &NodeSetupWindow::onLocalRunFinished);
    // 20261025 ZJH P2-b4c：本窗口写过方案（面板 / 训练 / 区域 / 撤回）——这一次开窗算一步时当场认下来：别处这时核对不当成栈外写入清栈，
    // 登记也不把它吞进别处那一步（关窗时整个窗口一起登记）
    connect(this, &NodeSetupWindow::paramCommitted, this, [this](const QString&, const QString&, const QString&) {
        undoAck();   // 20261025 ZJH 发了提交的写入点：当场认下
    });

    // 20260909 ZJH 节点设置控制器（Task 4）：训练/掩模/负区域/检视/ROI 四条链的全部逻辑都在它里面，本窗口
    // 只给它一个画面适配器与三个钩子。适配器与控制器都挂在 this 底下，随窗口析构
    m_pSetupView = new PreviewStripSetupView(m_pPreview, this);
    m_pSetup     = new NodeSetupController(m_solution, m_registry, *m_pSetupView, this);
    m_pSetup->setHooks(
        // 20260909 ZJH 锁/解宿主界面：编辑器要锁画布选中、禁工位下拉、把预览拉高——本窗口这三样一个都没有
        // （没有画布、没有工位下拉，画面本来就占了整个左半边）。传空钩子，控制器内部有空指针守卫
        NodeSetupController::LockUiFn(),
        // 20260909 ZJH ROI 提交：只有 PropertyPanel::applyRoi 这一条路（设计 §6.2）。控制器把发起编辑时钉住的
        // 工位/节点交回来，本窗口据此决定要不要先把面板指回去——写法与 FlowEditController 那侧逐字同款（终审 C3(a)：
        // 同名键 measureRoi 会让"提交到当前选中节点"既通过校验又写错节点，是不报错的配方损坏）。
        // 本窗口的面板理论上一直指着 m_strNode（没有画布可点、没有工位可换），这一支是给"将来有别的代码路径
        // 改动了面板目标"留的兜底，走到就记一条 Warn
        [this](const QString& strStation, const QString& strNode, const QString& strKey, const QVariantMap& roi) {
            if (m_pProps->station() != strStation || m_pProps->node() != strNode) {
                QZ_LOGW("NodeSetupWindow", QStringLiteral("ROI 提交目标与面板当前节点不一致，按发起时的 %1/%2 提交").arg(strStation, strNode));
                m_pProps->showNode(strStation, strNode);
            }
            m_pProps->applyRoi(strKey, roi);
        },
        // 20260909 ZJH 提示区：控制器四条链里的每一句人话都从这里出去，落到本窗口底部那一行
        [this](const QString& strText, bool bError) { hint(strText, bError); });
    // 20260909 ZJH 控制器九处 QMessageBox 的父窗口：可见就拿本窗口当父（弹框摆在本窗口上方、跟着它所在的
    // 那块屏、任务栏不多一项）；正在隐去时退回 nullptr 让它作为顶层窗口摆到最前面，否则弹框会跟着一起被藏
    // 起来、用户看不见却又被模态挡住（与 FlowEditController 的既有口径逐字一致）
    m_pSetup->setParentWidgetFn([this]() -> QWidget* { return isVisible() ? this : nullptr; });
    // 20261007 ZJH BV 对位复刻 P2-5a 评审 M3：按品种的 BV 粗定位节点，模板级键 / 品种模板 / 训练 / 掩模在本窗口里只读——
    // 本窗口改的是画布那套顶层参数（编辑缓冲），既没有 R-119 取图变换、也不知道它属于哪个品种的哪一份；原来改了经键名为空的整体刷新
    // 被编辑器写回「对位当前品种」那一份（评审 C1 同源）。节点级键照常改，提交前同样过插件同一套跨键规则（提交闸）
    m_pBvEdit = std::make_unique<BvTemplateEditor>(m_solution, m_registry);                         // 20261007 ZJH 逻辑层（钩子由组合根注入）
    m_pProps->setCommitGuard([this](const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value) {   // 20261007 ZJH 提交闸
        const QString strLock = bvLockReason(strStation, strNode, strKey);                          // 20261007 ZJH 先看锁
        if (!strLock.isEmpty()) return strLock;                                                     // 20261007 ZJH 锁着：不写、说去哪改
        return m_pBvEdit->checkFlatEdit(strStation, strNode, strKey, value);                        // 20261007 ZJH 再按插件同一套跨键规则核
    });
    m_pSetup->setWriteGuard([this](const QString& strStation, const QString& strNode, const QString& strKey) {   // 20261007 ZJH 训练 / 框选 / 掩模的写闸
        return bvLockReason(strStation, strNode, strKey);                                           // 20261007 ZJH 锁着：控制器不写、提示区说去哪改
    });
    connect(m_pSetup, &NodeSetupController::sessionStateChanged, this, &NodeSetupWindow::onSessionStateChanged);
    // 20260909 ZJH 控制器改过方案里的参数（训练两连击 / 区域会话写盘）：面板要重读方案，外面两个窗口也要
    // 知道（它们各自的参数面板还停在旧值上）。键名给空串 = "整体刷新"，理由见头文件 paramCommitted 处注释
    connect(m_pSetup, &NodeSetupController::paramsChanged, this, [this] {
        m_pProps->refresh();
        refreshRegionPage();   // 20260914 ZJH M1-T6：区域会话完成等外部改参后，「区域」页的摘要也要跟上
        refreshModelPage();    // 20260919 ZJH 建模主线同理：训练两连击/区域会话写盘都会改变主线的状态
        // 20260909 ZJH U1-e B（设计 §4.3）：模板浏览窗跟着一起刷新。发这个信号的三条路径**恰好**就是会改变
        // 模板的三件事——训练两连击（新模型/新轮廓/新摘要）、掩模会话写盘、负区域会话写盘，一条不多一条不少，
        // 所以直接挂在它上面，不必另立一个"模板变了"的信号。
        // 20260909 ZJH 修复轮 1（I2 附记）：这一次读到的**可能还是旧资产**（此刻建模尚未发生），这是有意的
        // ——它保证窗格立刻反映"盘上此刻的事实"，真正的新模型由紧接着那次本地运行落盘后经
        // onLocalRunFinished 再刷一次（I1）。两次刷新的最终状态一致，中间那一次不会停在假象上
        refreshTemplatePane();
        emit paramCommitted(m_strStation, m_strNode, QString());
    });
    // 20260909 ZJH 修复轮 1（I2）：掩模/负区域「完成」之后也自动做一次本地「运行到此」，与训练链收敛到
    // 同一条路上。
    // **修复前推演**：区域会话「完成」写 .hobj + setParam + 提交重训计数 → 只发 paramsChanged → 窗格重读，
    // 掩模换成了刚画的那一块（它直接来自方案里的 maskFile），而轮廓/ROI/摘要仍是**上一版模型**的（建模是
    // 工位线程异步做的，此刻还没落盘）。于是窗格摆出一幅「新掩模 + 旧轮廓」的画面——它从未真实存在过，
    // 而且**不会自愈**：本窗口没有别的事件会再来重读，用户只能重开窗口。掩模的用途恰恰是"把这块挖掉别参与
    // 建模"，新掩模配旧轮廓正好把它的效果显示反了。
    // **修复后行为**：控制器全成功时发 regionSessionFinished → 本地实例按新掩模重训并落盘 → I1 在
    // onLocalRunFinished 里再刷一次窗格，轮廓与掩模从此对得上。前缀写法与训练链逐字同款
    connect(m_pSetup, &NodeSetupController::regionSessionFinished, this, [this](const QString& strKindLabel) {
        runLocal(m_strNode, tr("已保存%1并提交重训；").arg(strKindLabel));
    });

    // 20260909 ZJH 属性面板三条信号，与编辑器接法一致：ROI 在图编辑直连控制器、Button 参数走本窗口分派、
    // 参数提交补上工位/节点再转发出去
    connect(m_pProps, &PropertyPanel::roiEditRequested, m_pSetup, &NodeSetupController::onRoiEditRequested);
    connect(m_pProps, &PropertyPanel::buttonPressed,    this, &NodeSetupWindow::onPropButton);
    connect(m_pProps, &PropertyPanel::paramCommitted, this, [this](const QString& strKey) {
        // 20260914 ZJH M1-T6：设定页提交（含 ROI 在图编辑「确定」——那一路经 applyRoi 也从这里出来）→ 「区域」页重喂：
        // 形状可能就是在设定页改的，ROI 数值也可能刚被拖过
        refreshRegionPage();
        refreshModelPage();   // 20260919 ZJH 设定页改了 ROI/searchMode 之后主线要跟上
        // 20260909 ZJH 补的是面板此刻的 station()/node()，那正是刚被改的那个节点（提交是同步发生的，
        // 中间没有机会切换目标）
        // 20260909 ZJH 修复轮 1（M3）：用户在参数表里**直接改**这四个键（比如手填一个 maskFile、把
        // modelFile 指到另一份模型）时窗格要跟上——它们正是 loadTemplateArtifacts 读的全部输入。
        // 只筛这四个、不无条件刷：本节点其余参数（minScore/angleStart/…）一个字都不影响模板资产，
        // 每敲一次数字就去读一遍参考图 + 轮廓文件纯属白读盘
        static const QStringList s_lstTemplateKeys{QStringLiteral("refImage"), QStringLiteral("modelFile"),
                                                   QStringLiteral("maskFile"), QStringLiteral("clutterFile")};
        if (s_lstTemplateKeys.contains(strKey)) refreshTemplatePane();
        emit paramCommitted(m_pProps->station(), m_pProps->node(), strKey);
        // 20261007 ZJH P2 收口 M4：取图变换是位置级的——变换键改了同步到同一位置工位里登记的其余定位节点（不是变换键 / 没映射什么都不做）
        {
            QStringList lstSynced;   // 20261007 ZJH 同步了的节点
            QString strSyncErr;      // 20261007 ZJH 写失败的原因
            const bool bSyncOk = m_pBvEdit->syncTransfer(m_pProps->station(), m_pProps->node(), strKey, &lstSynced, &strSyncErr);
            for (const QString& strPeer : lstSynced) emit paramCommitted(m_pProps->station(), strPeer, QString());   // 20261007 ZJH 别处重读
            if (!bSyncOk) hint(strSyncErr, true);                                                                   // 20261007 ZJH 标红点名
            else if (!lstSynced.isEmpty()) hint(tr("取图变换是位置级的：已同步到同一位置的 %1").arg(lstSynced.join(tr("、"))), false);   // 20261007 ZJH 说一句
        }
        // 20260914 ZJH M1-T4（D3）：改参 → 去抖 → 自动运行到此。模板资产那四个键**不**自动跑：
        // 它们改完要走训练（bumpTrainRequest 那条链），训练完那条链自己会跑一次
        if (!s_lstTemplateKeys.contains(strKey)) scheduleAutoRun();
    });

    // 20260909 ZJH 预览条：确定/取消只负责把动作转成 endRoiEdit，真正的界面收尾统一由控制器在 roiEdited /
    // roiEditCancelled 两个槽里做（同编辑器的既有分工——按钮不自己收拾界面，否则"确定"与"HALCON 自己把编辑
    // 结束掉"两条路径会各留一套收尾逻辑，迟早改歪一边）
    // 20260925 ZJH B5：用户点了「底图 / 输入 / 输出」。记下想看哪张（下一轮试跑回来还按它摆），再换画面
    connect(m_pPreview, &PreviewStrip::imageViewChosen, this, [this](PreviewStrip::ImageView view, int nOutput) {
        m_nViewWanted = static_cast<int>(view);
        // 20260925 ZJH P3 复查 R10：记下那张输出的键（不记序号，见头文件）
        const NodeImageViews views = currentImageViews();
        m_strOutputWanted = (nOutput >= 0 && nOutput < views.vecOutputs.size()) ? views.vecOutputs[nOutput].strKey : QString();
        applyImageView();
    });
    connect(m_pPreview, &PreviewStrip::roiAccept, this, [this] { m_pPreview->view()->endRoiEdit(true); });
    connect(m_pPreview, &PreviewStrip::roiCancel, this, [this] { m_pPreview->view()->endRoiEdit(false); });
    // 20260909 ZJH 冻结键：本窗口没有"实时画面"可回（底图永远是静态工作图），所以这里不像编辑器那样还要处理
    // 「解冻 = 退出本地结果态」，只把动作转给控制器——图上编辑期解冻要被弹回去，那道兜底在它里面
    connect(m_pPreview->view(), &HalconView::roiEdited,        m_pSetup, &NodeSetupController::onRoiEdited);
    connect(m_pPreview->view(), &HalconView::roiEditCancelled, m_pSetup, &NodeSetupController::onRoiEditCancelled);
    connect(m_pPreview, &PreviewStrip::regionNewShape, m_pSetup, &NodeSetupController::onRegionNewShape);
    connect(m_pPreview, &PreviewStrip::regionAdd,      m_pSetup, &NodeSetupController::onRegionAdd);
    // 20260919 ZJH 用户 09-19 点名看创科：擦除一笔 / 还原成刚进来的样子
    connect(m_pPreview, &PreviewStrip::regionErase,    m_pSetup, &NodeSetupController::onRegionErase);
    connect(m_pPreview, &PreviewStrip::regionRestore,  m_pSetup, &NodeSetupController::onRegionRestore);
    connect(m_pPreview, &PreviewStrip::regionUndo,     m_pSetup, &NodeSetupController::onRegionUndo);
    connect(m_pPreview, &PreviewStrip::regionClear,    m_pSetup, &NodeSetupController::onRegionClear);
    connect(m_pPreview, &PreviewStrip::regionFinish,   m_pSetup, &NodeSetupController::onRegionFinish);
    connect(m_pPreview, &PreviewStrip::regionCancel,   m_pSetup, &NodeSetupController::onRegionCancel);

    // 20260909 ZJH 提示行的错误红不是纯 QSS 选择器能覆盖的（局部样式表随 kind 变），显式订阅 Theme::changed
    // 主动刷新，否则深浅切换那一刻它会停在旧配色上（同 EditorToolBar 的既有写法）
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        refreshHintColor();
        refreshPillColor();   // 20260925 ZJH A6：胶囊字色也取主题令牌
    });

    refreshBarEnabled();
}

// ============================================================================
// 打开与动作分派
// ============================================================================

// ================= 20260921 ZJH 换目标的两半（用户 09-21：「每次绘制 ROI 都要单开一个界面」）=================
//
// 为什么要拆：open() 在 pFrame 为空时会把工作图清掉（首次打开时那是对的——还没选图）。
// 而从左侧节点栏换节点时**绝不能清**：用户刚选好一张图正在调，切个节点图没了就等于白调。
// 拆开之后，节点栏只走这两半，工作图与顶栏那几颗键一个字不动。
void NodeSetupWindow::switchTarget(const QString& strStation, const QString& strNode) {
    // 20260925 ZJH P1 复查 R3：换到的节点先记快照，**排在最前面**，理由同 open() 里那段（后面的收尾/刷新可能间接改参数）。
    // 节点栏换节点只走这里、不走 open()，原先就漏在这一步：「取消」拿着开窗那个节点的快照去退当前节点。
    // 已记过的节点 take 不动它（基线 = 开窗后第一次碰到它的那一刻）
    m_snapshots.take(m_solution, strStation, strNode);
    if (m_bUndoOpen && !m_lstUndoNodes.contains(strNode)) m_lstUndoNodes << strNode;   // 20261025 ZJH P2-b4c：步名列这一次开窗碰过的节点
    // 20260909 ZJH 换目标之前把进行中的一切图上交互收干净（原在 open() 里，逐字搬来）。
    // 同一个节点再打开一次、这次带的是别的动作，同样需要收——比如上次留着一个区域会话没关就切回编辑器
    if (m_pSetup->sessionActive()) m_pSetup->cancelAll();
    // 20260909 ZJH 在途的本地试跑作废：它描述的是**上一个**目标节点/上一份参数，结果回来时落到现在这个
    // 节点的画面上就是假信息（同 FlowEditController 的世代号，理由逐字相同）
    ++m_nLocalEpoch;

    // 20260925 ZJH B5：换了**工位**，上一轮的图是另一条流程的——节点名可能重名（两个工位都有「预处理」），
    // 按键去取会取到别人的图。只换节点（同工位）时留着：用户跑完再改选别的节点，不必重跑就能看它的输入/输出
    if (strStation != m_strStation) {
        m_mapLastImages.clear();
        m_pLastImagesKeep.reset();
    }
    m_strStation = strStation;
    m_strNode    = strNode;
    // 20260925 ZJH B5：换了节点，从底图看起——「输出」对不同节点是不同的东西，沿用上一个节点的选择没有意义
    m_nViewWanted = 0;
    m_strOutputWanted.clear();
    applyImageView();
    // 20260925 ZJH A6：换了目标节点，胶囊清回「--」。不清的话它会挂着上一个节点的结论——
    // 那一轮的结果也已经被上面 ++m_nLocalEpoch 作废，回来了也不会再写
    setPill(NodePill{});
    // 20260925 ZJH **先认清「正在编辑第几份模板」，再做任何刷新**。下面的刷新链会走到 refreshModelPage，
    // 它每次都把平键镜像进第 m_nCurTpl 份；而 m_nCurTpl 原先开窗时是 0、换节点时还留着上一个节点的值——
    // 用户实测一打开轮廓匹配就把模板2 的参考图抄进了「模板」（见 TemplateList::flatOwnerIndex 的头注）
    tplResyncCurrent();
    m_pProps->showNode(strStation, strNode);
    m_pSetup->setTarget(strStation, strNode);

    const vision::StationDef* pDef = m_solution.station(strStation);
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;
    // 20260921 ZJH 节点不在方案里时**不改标题**：调用方（open）已经在更前面拦过一道，
    // 而节点栏那条路只会给出方案里真有的名字。真走到这里说明方案在两者之间被改过，保持原样比写一个空标题好
    if (!pNode) return;
    const QString strType = ToolCatalog::info(pNode->strType).strDisplay;
    m_pBar->setTitle(strStation, strNode, strType, pNode->bEnabled);   // 20260922 ZJH 停用态要写进标题，见那里的注释
    // 20260909 ZJH 窗口标题也带工位与节点：任务栏/Alt-Tab 上一眼能认出这是哪个节点的设置窗口
    setWindowTitle(tr("Quartz 节点设置 · %1 · %2").arg(strStation, strNode));
    // 20261007 ZJH P2-5a 评审 M3：按品种的 BV 节点——就地说清楚模板在哪改（模板级键在这里改会被提交闸拦下并说同一句）
    if (m_pBvEdit && m_pBvEdit->perProduct(strStation, strNode))
        hint(tr("这个节点按品种管模板：训练框 / 搜索框 / 训练 / 掩模 / 精定位请在主界面调机态「BV 模板」条上改（这里只读），节点级参数照常改"), false);
}

// 20260921 ZJH 按新目标重喂各页与模板窗格。**要求窗口已显示**——里头 refreshTemplatePane 与预览条
// 都摸原生 HalconView，HWindow 要到第一次 showEvent 才建得出来（同 open() 里 show() 处那条注释）
void NodeSetupWindow::refreshForTarget() {
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strNode) : nullptr;
    if (!pNode) return;
    m_pPreview->showRecord(RecordView{}, m_strNode);
    // 20260914 ZJH M1-T5：判定页按新节点的参数规格解析上下限键名（pDef 与 flow.node() 就是本函数开头
    // 查节点类型用的那一份，不另查一遍）；检查项要等这一轮本地试跑出来，先清空免得挂着上一个节点的
    m_pJudge->setSpecs(m_registry.paramSpecs(pNode->strType));
    m_pJudge->setNodeType(pNode->strType);   // 20260929 ZJH P5e-4：计算节点的项改的是规则原文那一条
    m_pJudge->setItems({});
    m_strCavityVerify.clear();                  // 20260928 ZJH ⑤b P6b：上一个节点的核对不带过来
    m_pCavity->setMessage(QString(), false);    // ……上一次动作的结果也是
    refreshRegionPage();   // 20260914 ZJH M1-T6：「区域」页按新节点重喂（m_strStation/m_strNode 在上面已经设好）
    feedJudgeStats();      // 20260915 ZJH M3-T3：判定页的「图集」列按新节点重喂
    // 20260914 ZJH M1-T4：输出页——这个节点能产出哪些字段（造一个临时实例问 outputFields，与
    // ToolRegistry::paramSpecs 首次查询的做法同款）+ 方案里已勾了哪些
    {
        // 20260928 ZJH ⑤b R8：按区外读者看（上位机 / PLC 就是区外的人）；在逐个检测区里的节点带回源名，输出页整页置灰（裁定 2）
        QString strRegion;
        const QVector<abi::FieldDesc> vecFields = outsideViewFields(pDef->flow, m_registry, m_strNode, &strRegion);
        QStringList lstSelected;
        for (const QJsonValue& v : pNode->extra.value(QStringLiteral("outputs")).toArray()) lstSelected << v.toString();
        m_pOutput->setFields(vecFields, lstSelected, strRegion);
        // 20260928 ZJH ⑤b P4（R14）：「看第几个」按新目标重来——在不在区里记下，个数要等这一轮试跑回来才知道，先收起
        m_strInstSource = strRegion;
        m_nInstViewed = -1;
        m_bInstPicked = false;
        m_lstInstOks.clear();
        m_bInstCavity = false;   // 20260928 ZJH ⑤b P5a
        m_pBar->setInstanceChoices({}, -1);
    }

    // 20260909 ZJH U1-e B：模板浏览窗按新目标重读。位置必须在上面那句 show() **之后**——窗格里也是一个原生
    // HalconView，HWindow 要到第一次 showEvent 才建得出来（同 show() 处那条注释的理由）。放在 runAction 之前：
    // 用户从编辑器点「检视」进来时，先看到的就该是这个节点已有的模板，而不是空窗格
    refreshTemplatePane();
    refreshNodeRail();
}

// 20260921 ZJH 把本工位的节点链重摆一遍并选中当前目标。
// 每次换目标都调：节点可能刚被改名/增删（编辑器那边随时在改方案）
void NodeSetupWindow::refreshNodeRail() {
    if (!m_pNodeRail) return;
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    QStringList lstNodes, lstTypes;
    if (pDef) {
        for (const vision::FlowNode& n : pDef->flow.nodes) {
            lstNodes << n.strName;
            lstTypes << ToolCatalog::info(n.strType).strDisplay;
        }
    }
    m_pNodeRail->setNodes(lstNodes, lstTypes, m_strNode);
    // 会话进行中不许换节点：那会把正占用的 drawing object 连同用户没画完的区域一起丢掉
    m_pNodeRail->setBusy(m_bSessionActive);
}

// 20260921 ZJH 节点栏点了一下。**不走 open()**：open 会清工作图（见 switchTarget 的头注），
// 而换节点恰恰要把那张图留着——整条流程共用同一张工作图正是"一次开窗调完"的前提
void NodeSetupWindow::onNodeRailPicked(const QString& strNode) {
    if (strNode.isEmpty() || strNode == m_strNode) return;
    // 20260921 ZJH 会话进行中拒绝换节点。节点栏本身已经被 setBusy 灰掉，这里是第二道——
    // 键盘操作与程序化 setCurrentRow 都绕得过控件的 enabled（同本文件其余两道重入闸的纪律）
    if (m_pSetup->regionSessionActive()) {
        hint(tr("请先完成或取消当前的区域编辑，再切换节点"), true);
        refreshNodeRail();   // 选中项弹回当前节点，别让它停在用户点的那一行上骗人
        return;
    }
    switchTarget(m_strStation, strNode);
    refreshForTarget();
    // 20260921 ZJH 工作图不动，所以直接按新节点跑一遍到此：换过去立刻看得到这个节点的结果，
    // 不用再手点一次「运行到此」
    scheduleAutoRun();
    hint(tr("已切到节点「%1」——工作图没动，改完参数即可看结果").arg(strNode), false);
}

void NodeSetupWindow::open(const QString& strStation, const QString& strNode, const QString& strAction,
                           const QString& strKey, const abi::FramePtr& pFrame) {
    // 20260922 ZJH 先存一份参数快照（用户 09-22：「只有点击确定才保存」）。
    // **排在最前面**：下面那些 refresh/装工作图/自动跑都可能间接改参数
    // （比如画模型区即训练那条链），存晚了快照里就已经混进了这次的改动。
    // 取不到节点时不存——那时「取消」什么都不做，比回滚一份来路不明的值安全
    // 20260925 ZJH P1 复查 R3：窗口**已经开着**时（编辑器里对另一个节点点「检视」）保留已有快照——
    // 「取消」的语义是「回到打开这个窗口时」，原先这里一律重取，开着窗换一次目标，前面的改动就再也退不回去了。
    // 没开着才是新的一次开窗，从空开始
    if (!isVisible()) m_snapshots.clear();
    m_snapshots.take(m_solution, strStation, strNode);
    // 20261025 ZJH P2-b4c：调机态开窗到关窗是撤销栈里的一步（同样排在最前面：下面的刷新 / 自动跑可能改参数）；开着换节点仍是这一步
    if (!isVisible()) undoBegin();

    // 20260909 ZJH 第一道闸（设计 §7 错误表）：节点必须在**方案**里。编辑器草稿里刚拖进来还没应用的节点，
    // 在 Solution 里根本不存在——PropertyPanel 读的是 Solution，开出来只会是一张空表，用户会以为"这个算子
    // 没有参数"。不显示窗口，明说一句该去做什么
    const vision::StationDef* pDef = m_solution.station(strStation);
    if (!pDef || !pDef->flow.node(strNode)) {
        // 20260909 ZJH 修复轮 1（I2）：父窗口不能无条件传 this——走到这一支时窗口通常**还没显示**（本方法
        // 的 show() 在下面），把一个应用模态框挂在隐藏的顶层窗口上，它会跑到别的屏、任务栏多出一项、
        // 或被调用方窗口压在后面：用户看不见却又被模态挡住，现象与卡死无异。口径与下面给控制器的
        // ParentWidgetFn 逐字一致（`isVisible() ? this : nullptr`），也与 FlowEditController::noticeRebuildPending 同款
        // 20260919 ZJH 用户 09-19「制作模板的过程有点反人类了」：这里原来是一句拒绝，把人赶回编辑器
        // 自己去找那颗按钮。新拖一个形状匹配进来想给它做模板，是最常见的一条路，不该在第一步就被挡回去。
        // 改成**问一句、一键做掉**。仍然要问而不是直接替他应用：「应用到运行」会让整份草稿（可能还有他
        // 没想好的别的改动）一起生效，并且会停机重建工位线程——这种决定必须由用户点头
        // 20261004 ZJH 改了就生效（用户 10-04「删除应用到运行按钮」）之后，编辑器把画布改动随手写进方案，走到这里
        // 只剩两种情形：同步还排在事件队列里（刚拖进来就打开了设置），或者写不进去（校验不过 / 身份不够）。
        // 不再问「现在应用并继续？」——写进方案已经不会停机重建运行了，直接替用户同步一次；写不进去就把原因指过去
        QWidget* const pParent = isVisible() ? this : nullptr;
        QString strApplyErr;   // 同步失败的原因（编辑器给的，指向编辑区顶栏）
        if (!m_fnApplyDraft || !m_fnApplyDraft(strStation, &strApplyErr)) {
            QMessageBox::information(pParent, QStringLiteral("Quartz"),
                                     strApplyErr.isEmpty() ? tr("节点「%1」还没写进方案，看编辑区顶栏的提示").arg(strNode) : strApplyErr);
            return;
        }
        // 20260919 ZJH 同步之后**重查一遍**，不假定节点一定进来了：草稿里这个名字可能被别的改动
        // 顶掉（改名、删除），那种情况下再往下走会开出一张空表
        pDef = m_solution.station(strStation);
        if (!pDef || !pDef->flow.node(strNode)) {
            QMessageBox::warning(pParent, QStringLiteral("Quartz"),
                                 tr("方案里没有节点「%1」——它可能刚被改名或删掉了").arg(strNode));
            return;
        }
    }
    // 20260909 ZJH 换目标之前把进行中的一切图上交互收干净。setTarget 内部只在"目标真的变了"时才 cancelAll，
    // 而"同一个节点再打开一次、这次带的是别的动作"同样需要收——比如上次留着一个区域会话没关就切回编辑器，
    // 这次点「检视」进来，两条链会抢同一个静态底图与 drawing object
    switchTarget(strStation, strNode);
    // 20260909 ZJH 窗口标题也带工位与节点：任务栏/Alt-Tab 上一眼能认出这是哪个节点的设置窗口
    setWindowTitle(tr("Quartz 节点设置 · %1 · %2").arg(strStation, strNode));

    // 20260909 ZJH show() 排在设工作图与动作分派**之前**（与简报文字顺序不同，理由见任务报告的偏差表）：
    // PreviewStrip 里那个 HalconView 是原生窗口，HWindow 要到第一次 showEvent 才建得出来（winId() 此前没有
    // 真句柄）。没有 HWindow 时 beginRoiEdit 会走"窗口未就绪"分支直接取消，beginStaticImage 也画不出来——
    // 也就是说"先分派动作再 show"会让 strAction 一路全部落空。先 show 再干活，两者都落在一个已就绪的窗口上
    show();

    // 20260909 ZJH 修复轮 1（I1）：预览条的**标题与检查项摘要**归零。它们只在 onLocalRunFinished 里被刷新，
    // 换目标时不归零的话，新节点的画面上会挂着上一个节点那次试跑的「预览 · 旧节点名」与「分数 0.99 OK · …」
    // ——那两行看起来正是"这个节点刚跑出来的结论"，是不报错的假信息。空 RecordView 走 PreviewStrip::showRecord
    // 的既有路径：pDisplay 为空 → 摘要显示「—」（它自己的"没有检查项"占位符），标题换成新节点名；
    // 对视图那一句在静态模式下自己早退、非静态时本窗口的 HalconView 本来也没有帧，两种情形都不动画面
    refreshForTarget();

    // ---- 初始工作图 ----
    if (pFrame) {
        try {
            // 20260909 ZJH **必须深拷贝**（Frame::pKeepAlive 注释里的契约）：相机来源的 hoImage 像素坐落在相机池块上，
            // 只在这一帧的 pKeepAlive 还活着期间有效；而本窗口要把它当整场设置的工作图（训练写文件、会话底图、
            // 一次次本地试跑），寿命远超调用方手里那份 FramePtr。拷一份，从此这张图的生命期由本窗口说了算
            setWorkingImage(pFrame->hoImage.CopyImage(), tr("当前帧"));
            hint(tr("工作图已就绪（当前帧）；改完参数点「运行到此」看效果"), false);
        } catch (HalconCpp::HException& e) {
            // 20260909 ZJH 帧里那张图未初始化/异常对象时 CopyImage 会抛。按"没有工作图"处理，不让异常穿过
            // Qt 事件循环（那会直接崩进程）
            QZ_LOGW("NodeSetupWindow", QStringLiteral("初始工作图拷贝失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
            if (!fallBackToReferenceImage()) hint(tr("无工作图：换图…或抓当前帧"), true);
        }
    } else if (!fallBackToReferenceImage()) {
        setWorkingImage(HalconCpp::HImage(), QString());
        hint(tr("无工作图：换图…或抓当前帧"), true);
    }

    // 20260919 ZJH 建模主线按新目标重算（要读工作图，所以排在上面那段设工作图之后）。
    // 调用方带了具体动作时**不抢页签**——用户点的是「编辑掩模」就该落在他点的那条链上；
    // 只打开（strAction 为空）且这个节点还没建过模时，才把「建模」页推到眼前
    refreshModelPage();
    if (strAction.isEmpty() && m_pRightTabs && m_pModel && m_pRightTabs->isTabVisible(0)) {
        const QString strRef = effParamOf(keyRefImage()).toString();
        if (strRef.isEmpty()) m_pRightTabs->setCurrentIndex(0);
    }

    // 20260929 ZJH P5e-3：计算节点打开就落在「规则」页（它的参数全在这一页，设定页是空的）；调用方带了动作时不抢页签
    if (strAction.isEmpty() && m_pRightTabs && m_pRules && m_pRightTabs->isTabVisible(m_pRightTabs->indexOf(m_pRules))) m_pRightTabs->setCurrentWidget(m_pRules);

    // ---- 按调用方点的动作替用户走一遍 ----
    runAction(strAction, strKey);

    // 20260919 ZJH 用户 09-19「训练模型还是很麻烦」：调用方没指定动作、而这个节点又还没建过模时，
    // **直接进入画模型框的状态**（框已替用户摆好）。排在 runAction 之后：调用方点了具体动作时那条链已经
    // 占住了画面，maybeStartModeling 里第一道闸 sessionActive() 会让它自己退开，不会打架
    if (strAction.isEmpty()) maybeStartModeling();

    // 20260909 ZJH 修复轮 1（M2）：换目标是"重摆一次界面"的时刻，工具条的可用性也该跟着重算——上面
    // runAction 若进了区域会话/检视/ROI，控制器已经发过 sessionStateChanged(true) 把四键禁掉（缓存已更新）；
    // 没进任何会话时这一句把它们恢复成"能点"。少了它，上一次打开留下的禁用态会跨目标带过来
    refreshBarEnabled();

    raise();
    activateWindow();
}

void NodeSetupWindow::runAction(const QString& strAction, const QString& strKey) {
    if (strAction.isEmpty()) return;   // 20260909 ZJH 只打开、不做动作（运行画面的「模板设置」按钮就是这一路）
    if (strAction == QStringLiteral("editMask")) { m_pSetup->beginRegionSession(RegionEditSession::Kind::Mask); return; }
    if (strAction == QStringLiteral("editClutter")) { m_pSetup->beginRegionSession(RegionEditSession::Kind::Clutter); return; }
    if (strAction == QStringLiteral("roi")) {
        // 20260909 ZJH ROI 在图编辑要三样东西：键、形状、当前值。形状与当前值只有属性表模型知道
        // （PropertyPanel 内部就是这么发 roiEditRequested 的：`emit roiEditRequested(strKey, row.strRoiShape,
        // m_model.value(strKey).toMap())`）。面板不对外借模型，这里现建一份同样的模型问同一个问题——
        // PropertyModel 是纯数据（不含任何 QWidget），建一份只是把方案里这个节点的参数读一遍，代价可忽略
        if (strKey.isEmpty()) { hint(tr("没有指定要编辑的 ROI 参数"), true); return; }
        // 20261007 ZJH P2-5a 复审 Minor 9：按品种 BV 节点的模板级区域（训练框 / 搜索框）在本窗口只读——**开始编辑时**就拦下、说去哪改；
        // 原来照样挂上手柄，让人拖完到提交那一下才被写闸拒（白拖一场）
        const QString strLock = bvLockReason(m_strStation, m_strNode, strKey);  // 20261007 ZJH 锁着吗
        if (!strLock.isEmpty()) { hint(strLock, true); return; }                 // 20261007 ZJH 锁着：不开始
        PropertyModel model;
        model.setNode(m_solution, m_registry, m_strStation, m_strNode);
        QString strShape;
        for (const PropertyRow& row : model.rows()) {
            if (row.strKey != strKey) continue;
            strShape = row.strRoiShape;   // 20260909 ZJH 形状来自算子规格（ViewGeometry::roiShapeOf 在建模型时已经算好）
            break;
        }
        if (strShape.isEmpty()) {
            // 20260909 ZJH 这个键不是 Roi 型（或压根不在这个节点里）：不硬着头皮往下走——beginRoiEdit 拿一个
            // 空形状只会走进"未知形状"分支静默取消，用户看不出发生过什么
            hint(tr("参数「%1」不是可在图上编辑的 ROI").arg(strKey), true);
            return;
        }
        m_pSetup->onRoiEditRequested(strKey, strShape, model.value(strKey).toMap());
        return;
    }
    if (strAction == QStringLiteral("train")) {
        QString strErr;
        QString strRefPath;
        if (!m_pSetup->trainCurrentNode(&strErr, &strRefPath)) {
            // 20260909 ZJH 失败弹框（与编辑器同款）：训练失败的原因五花八门（没有工作图、写盘失败、参数被拒），
            // 每一种都要用户当场处理，不能只在提示行里一闪而过
            QMessageBox::warning(this, QStringLiteral("Quartz"), strErr);
            hint(strErr, true);
            return;
        }
        // 20260909 ZJH 设计 §5.1：训练提交后**自动做一次本地「运行到此」**——这正是本窗口存在的头号理由
        // （SM D1「异步训练失败不可见」）。工位线程那边的建模是异步的、成败只体现在下一轮的节点配色上；
        // 本地这一跑会同步 instantiate 一份新实例，训练失败就当场以 ConfigError + strErr 摆在提示行里。
        // 与编辑器的差别（有意）：那边训练成功要弹一个"建模在下一轮由工位线程执行"的信息框，本窗口不弹——
        // 弹框会挡住紧接着就要看的那次本地运行结果，而"下一轮才生效"这句话在这里也不再是全部事实
        // 20260909 ZJH 修复轮 1（M3）：参考图路径改成**这次运行的前缀**交给 runLocal，而不是先 hint 一句
        // 再被它的「运行到「X」…」当场覆盖掉——本地运行是毫秒级的，原来那句话用户根本来不及看清参考图落在哪，
        // 而"落盘路径"恰恰是训练这一步唯一需要留痕的产物（下一步查为什么训不出模型就得照着它去找那张图）。
        // 前缀会一路贴到完成/失败的结论前面，最终稳定停在「已保存参考图 …；已跑到「X」：…」
        runLocal(m_strNode, tr("已保存参考图 %1；").arg(strRefPath));
        return;
    }
    // 20260909 ZJH 不认识的动作名：只记一条日志，不猜语义。调用方（Task 6 的接线）传错了动作名时，
    // 窗口照常打开，用户仍能手动操作，不至于因为一个拼错的字符串就什么都不显示
    QZ_LOGW("NodeSetupWindow", QStringLiteral("未知的设置动作：%1").arg(strAction));
}

void NodeSetupWindow::onPropButton(const QString& strKey) {
    // 20260909 ZJH 属性面板里的 Button 型参数（形状匹配的 训练/编辑掩模/编辑负区域/检视、图像源的 浏览…）。
    // 与 open() 的动作分派共用同一套实现：用户从编辑器点「训练」进来，与进来之后在本窗口面板上点「训练」，
    // 该发生的事一模一样
    // 20260908 ZJH 裁定 T8-1（编辑器同款两道重入闸）：会话/检视期间这四个键都不准重入——第二次点会顶掉当前
    // 会话正占用的静态底图/drawing object，或者用不同的 Kind 悄悄覆盖累计区域（掩模编辑到一半又点了负区域）。
    // 判据用 regionSessionActive() 而不是 sessionActive()：后者把普通 ROI 编辑也算进来，会连带把「训练」在
    // ROI 编辑期一并挡掉——而训练只读工作图、不碰 drawing object，原本就是允许的
    // 20260920 ZJH 「检视」已删（见 ShapeMatchParams.cpp），键名表与判据里随之去掉它那一份
    if (m_pSetup->regionSessionActive() &&
        (strKey == QStringLiteral("train") || strKey == QStringLiteral("editMask") ||
         strKey == QStringLiteral("editClutter"))) {
        hint(tr("请先完成或取消当前的区域编辑"), true);
        return;
    }
    // 20260909 ZJH 反向那一道：普通 ROI 编辑（面板「在图上编辑」发起）进行中时，三个会另开静态底图的动作都会
    // 跟它抢同一个 drawing object；train 不受影响（只读工作图，维持原行为）
    if (m_pPreview->view()->roiEditing() && !m_pSetup->regionSessionActive() &&
        (strKey == QStringLiteral("editMask") || strKey == QStringLiteral("editClutter"))) {
        hint(tr("请先点「确定」或「取消」结束 ROI 编辑"), true);
        return;
    }
    // 20260918 ZJH P2（用户 09-18 对照 XXVision）：原 pickImage 分支已删——「图片路径」现在是 File/Folder 型，
    // 属性表自带「浏览…」并按 source 切文件框/目录框（09-16 修的"文件夹来源却弹选文件框"那个缺陷，从此由
    // 类型本身保证，不再依赖两处宿主各写一遍同样的判断）。顶栏的「换图…」是另一件事，不动
    runAction(strKey, QString());
}

// ============================================================================
// 工作图（四个来源共用一个出口）
// ============================================================================

bool NodeSetupWindow::fallBackToReferenceImage() {
    // 20260922 ZJH **没有实况帧时，退回这个节点上次建模用的那张参考图**（用户 09-22：
    // 「加载进来不显示图像，应该显示图像才对」）。
    //
    // 在此之前没有实况帧就直接给一张空图 + 一行红字「无工作图」，可这时候**图其实一直都在**：
    // 训练时 trainCurrentNode 把整张工作图原样写进了 assets/<工位>/<节点>.ref.png
    //（写的是 hoWork 本身，不是模型区的裁剪），状态行里那句「已建好，参考图 …」说的就是它，
    // 右下角模板缩略图画的也是它。只是打开窗口这条路从来没人去读。
    // 于是用户看到的是：模型建好了、缩略图有了、预览却是黑的——最容易让人以为"东西丢了"。
    //
    // 读回来的是**整张**工作图（与训练时那张逐像素相同），所以拿它当工作图是名副其实的：
    // 在它上面重画模型区、改掩模、点「用当前图重新建模」，结果与上次训练完全可比。
    // 来源文案要说清楚这不是实况帧，否则用户会以为相机在出图
    if (m_strStation.isEmpty() || m_strNode.isEmpty() || !m_pSetup) return false;
    // 20260930 ZJH P6c：「没训练过」按参数判（与 loadNodeRefImage 里那一支同一条件），不再在报错文字里找「refImage 为空」——
    // 报错文字随界面语言变，英文界面下那句找不到，会把正常状态记成异常刷日志
    const bool bNeverTrained = abi::resolveRecipePath(nodeParamOf(m_solution, m_strStation, m_strNode, QStringLiteral("refImage"))).isEmpty();
    HalconCpp::HImage hoRef;
    QString strErr;
    if (!m_pSetup->loadRefImage(m_strStation, m_strNode, &hoRef, &strErr)) {
        // 20260922 ZJH 没训练过（refImage 为空）是最常见的一种，属于正常状态，不打日志刷屏；
        // 真有路径却读不出来（文件被删/被占用）才值得记一条——那是用户该知道的异常
        if (!bNeverTrained) {
            QZ_LOGW("NodeSetupWindow", QStringLiteral("参考图读不出来，按无工作图处理：%1").arg(strErr));
        }
        return false;
    }
    setWorkingImage(hoRef, tr("参考图（上次建模用的）"));
    hint(tr("没有实况帧，已载入上次建模用的参考图；要用新图请点「抓当前帧」或「换图…」"), false);
    return true;
}

// 20260925 ZJH B5：扔掉上一轮的图并把画面摆回底图。「想看哪张」不清——用户选了「输出」，换一张工作图再跑一轮，
// 回来的还是输出，不用再点一次
void NodeSetupWindow::dropLastImages() {
    m_mapLastImages.clear();
    m_pLastImagesKeep.reset();
    applyImageView();   // 没有图可切：整组收起，替身撤掉
}

NodeImageViews NodeSetupWindow::currentImageViews() const {
    NodeImageViews views;
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strNode) : nullptr;
    if (pNode && !m_mapLastImages.isEmpty()) {
        QSet<QString> setKeys;
        for (auto it = m_mapLastImages.cbegin(); it != m_mapLastImages.cend(); ++it) setKeys.insert(it.key());
        views = nodeImageViews(*pNode, m_registry.outputFields(pNode->strType), setKeys, baseImageKey(pDef->flow));
    }
    return views;
}

void NodeSetupWindow::applyImageView() {
    // ① 本节点这一轮能切到哪几张
    const NodeImageViews views = currentImageViews();
    QStringList lstOutputs;
    for (const NodeImageOutput& out : views.vecOutputs) lstOutputs << out.strDisplay;
    m_pPreview->setImageViews(views.strInputKey, lstOutputs);
    m_pPreview->setImageViewsEnabled(!m_bSessionActive);
    HalconView* pView = m_pPreview->view();
    // ② 图上编辑会话期间画面归会话：开关摆「底图」并置灰，画面不碰（替身在会话压层 / 开始 ROI 编辑时已被视图撤掉）
    if (m_bSessionActive) {
        m_pPreview->setImageView(PreviewStrip::ImageView::Base, 0);
        return;
    }
    // ③ 想看的那张这一轮没有（节点没跑到、跑失败、换了工作图）：先落回底图。「想看哪张」记着不改，下一轮有了自动回去
    PreviewStrip::ImageView view = static_cast<PreviewStrip::ImageView>(m_nViewWanted);
    // 20260925 ZJH P3 复查 R10：按键找想看的那张输出；这一轮没写它（勾掉了）才退到第一张
    int nOutput = 0;
    for (int i = 0; i < views.vecOutputs.size(); ++i) {
        if (views.vecOutputs[i].strKey == m_strOutputWanted) { nOutput = i; break; }
    }
    if (view == PreviewStrip::ImageView::Input && views.strInputKey.isEmpty()) view = PreviewStrip::ImageView::Base;
    if (view == PreviewStrip::ImageView::Output && views.vecOutputs.isEmpty()) view = PreviewStrip::ImageView::Base;
    m_pPreview->setImageView(view, nOutput);
    // ④ 换画面。输入带本节点叠加（算子的叠加坐标在它的输入图上）；输出一律不画叠加
    if (view == PreviewStrip::ImageView::Input)
        pView->setDisplayOverride(m_mapLastImages.value(views.strInputKey), true, tr("输入"));
    else if (view == PreviewStrip::ImageView::Output)
        pView->setDisplayOverride(m_mapLastImages.value(views.vecOutputs[nOutput].strKey), false, tr("输出"));
    else
        pView->clearDisplayOverride();
}

void NodeSetupWindow::setWorkingImage(const HalconCpp::HImage& hoImage, const QString& strSource, bool bKeepImages) {
    m_hoWork = hoImage;
    if (!bKeepImages) ++m_nWorkGen;   // 20260929 ZJH ③ 修复（P4-3）：用户换了工作图（试跑回填不算，见头文件）
    // 20260925 ZJH B5：见头文件 bKeepImages 的注释。排在「会话中不换底图」那条早退之前：图扔掉这件事与画面无关，
    // 会话中换了工作图（试跑回填以外的路在会话期都禁着，防一手）也得扔
    if (!bKeepImages) dropLastImages();
    // 20260909 ZJH 交给视图适配器：控制器要的参考图（训练）与会话底图（掩模/负区域/检视）都经
    // ISetupView::workingImage() 取，设了它之后那条路才拿得到本窗口这张静态工作图而不是"预览条当前帧"（永远空）
    m_pSetupView->setWorkingImage(m_hoWork);
    m_pBar->setSourceText(strSource);
    // 20260909 ZJH 会话进行中不换底图：那时画面上是会话自己的静态底图（参考图）加上用户正在画的区域，
    // 换掉就等于把画好的区域挪到另一张图上。顶栏那两个换图键在会话期本来就被禁着，这里挡的是本地试跑
    // 回填这条路（试跑键同样禁着，双保险）
    if (m_pSetup->sessionActive()) return;
    // 20260909 ZJH 修复轮 1（I1）：换底图之前**先把静态叠加清空**。HalconView::beginStaticImage 只换
    // m_hoStatic，一个字都不动 m_vecStaticOverlays（只有 endStaticImage 才清），于是「换图…」/「抓当前帧」/
    // 换目标节点之后，上一轮试跑算出来的匹配轮廓会原样叠在**新图**上——图变了、轮廓没变，用户会以为
    // 这些图元是刚才那张新图算出来的（对不齐时更会以为算子在乱量）。清空排在换图之前：先清后换只有一次
    // 重绘经过"新图 + 无叠加"的中间态，反过来会先闪一下"旧叠加 + 新图"的错帧
    m_pPreview->view()->setStaticOverlays({});
    try {
        if (m_hoWork.IsInitialized()) {
            m_pPreview->view()->beginStaticImage(m_hoWork);
            return;
        }
    } catch (HalconCpp::HException& e) {
        QZ_LOGW("NodeSetupWindow", QStringLiteral("设置静态工作图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
    // 20260909 ZJH 没有工作图（或上一句抛了）：退出静态图模式并清空画面。endStaticImage 会试着回到"最近一帧"，
    // 而本窗口的 HalconView 从没收过 RecordView（onFlushed 只记不画），所以那一步等价于清屏；clear() 再把
    // 帧/显示包一并归零，画面涂黑，与"无工作图"这个事实一致
    m_pPreview->view()->endStaticImage();
    m_pPreview->view()->clear();
}

void NodeSetupWindow::onPickImage() {
    // 20260909 ZJH 顶栏「换图…」：只换**本窗口的工作图**，不动方案里的任何参数——用户拿一张现场拍的坏件图
    // 试参数，不该顺手把产线的图像源路径改掉。要改方案里的图片路径走面板里图像源节点的「浏览…」
    QString strStart = m_strLastPickDir;
    if (strStart.isEmpty()) strStart = foundation::Paths::recipes();
    const QString strFile = QFileDialog::getOpenFileName(this, tr("选择工作图"), strStart,
                                                         tr("图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)"));
    if (strFile.isEmpty()) return;   // 用户取消：工作图不变
    m_strLastPickDir = QFileInfo(strFile).absolutePath();   // 连着换几张时不必每次从头找
    try {
        HalconCpp::HImage hoImg;
        // 20260909 ZJH ReadImage 认本地路径的窄字符串；文件不存在/格式不认识都会抛 HException，下面统一按
        // "这张图读不了"处理，绝不让异常穿过 Qt 事件循环
        hoImg.ReadImage(strFile.toStdString().c_str());
        setWorkingImage(hoImg, tr("文件：%1").arg(QFileInfo(strFile).fileName()));
        hint(tr("工作图已换成 %1").arg(strFile), false);
    } catch (HalconCpp::HException& e) {
        const QString strWhy = QString::fromUtf8(e.ErrorMessage().Text());
        QZ_LOGW("NodeSetupWindow", QStringLiteral("读图失败 %1：%2").arg(strFile, strWhy));
        hint(tr("读图失败：%1（%2）").arg(strFile, strWhy), true);
    }
}

void NodeSetupWindow::onGrabFrame() {
    // 20260909 ZJH 「抓当前帧」：用 onFlushed 记下的同工位最近一帧。产线没在跑（或这个工位还没出过帧、
    // 或本窗口刚打开还没等到下一条记录）时没有可抓的东西，明说一句而不是静默无反应
    if (!m_pLastLive) {
        hint(tr("还没收到这个工位的实时帧（产线没在跑？），可以先用「换图…」"), true);
        return;
    }
    try {
        // 20260909 ZJH 同 open() 那份深拷贝的理由（见 Frame::pKeepAlive 的注释）：这一帧的像素坐落在相机池块上，只在
        // m_pLastLive 还活着期间有效，而工作图要活到本窗口下一次换图为止
        setWorkingImage(m_pLastLive->hoImage.CopyImage(), tr("抓帧"));
        hint(tr("已抓取当前帧当工作图"), false);
    } catch (HalconCpp::HException& e) {
        const QString strWhy = QString::fromUtf8(e.ErrorMessage().Text());
        QZ_LOGW("NodeSetupWindow", QStringLiteral("抓帧失败：%1").arg(strWhy));
        hint(tr("抓帧失败：%1").arg(strWhy), true);
    }
}

// ============================================================================
// 本地试跑 / 运行到此
// ============================================================================

void NodeSetupWindow::onRunAll() {
    commitPendingEdit();   // 20260925 ZJH P1 复查 R4：F5/F6 按下时焦点可能还在输入框里，先把敲了一半的值提交（见 PendingEdit.h）
    runLocal(QString());   // 20260909 ZJH 空串 = 不截断，整条跑到底
}

void NodeSetupWindow::onRunToNode() {
    commitPendingEdit();   // 20260925 ZJH P1 复查 R4：F5/F6 按下时焦点可能还在输入框里，先把敲了一半的值提交（见 PendingEdit.h）
    // 20260909 ZJH 「运行到此」的对象永远是本窗口这个节点（设计 §5.1）。还没 open 过（没有目标节点）时
    // 什么都不做，绝不悄悄退化成整条跑
    if (m_strNode.isEmpty()) return;
    runLocal(m_strNode);
}

void NodeSetupWindow::runLocal(const QString& strStopAfter, const QString& strHintPrefix, bool bOnlyThis) {
    if (m_strStation.isEmpty() || m_strNode.isEmpty()) return;   // 还没 open 过：没有可跑的对象
    // 20260909 ZJH 忙态闸门：按钮此刻已被 refreshBarEnabled 禁掉，但「训练成功后自动运行到此」那条路径不经过
    // 按钮，这里是它的正式闸门（同 FlowEditController::runLocal 对「运行到此」两个入口的既有处理）
    // 20260909 ZJH U1-d 终审修复波（I2）：strHintPrefix 参数（例如训练成功后的「已保存参考图 …；」）原样拼进
    // 这句提示，不能就这样吞掉——原来这里只报「试跑进行中」，命中的场景恰恰是「训练成功、runLocal 自动验证
    // 却撞上另一次还没跑完的本地执行」：参考图确实已经落盘，这是用户下一步定位问题要用的信息，不该因为撞了
    // 忙态就无声无息地丢掉。注意这里用的是**参数** strHintPrefix，不是成员 m_strRunHintPrefix——本函数此刻
    // 还没走到给成员赋值那一句（下面第二道闸之后），m_strRunHintPrefix 眼下记的是**在途那次运行**的前缀；
    // 若在这里改写成员，等在途运行真正 finished 时，onLocalRunFinished 会把这次训练的前缀错接到一次与训练
    // 无关的运行结论上。"本次未自动验证"把话说透，免得用户以为参数已经生效验证过
    if (m_pLocalRunner->busy()) {
        hint(strHintPrefix + tr("试跑进行中，本次未自动验证；稍后点「运行到此」查看效果"), false);
        markPillStale();   // 20260925 ZJH A6：这次没验证上，胶囊上那句已不对应当前参数
        return;
    }
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    if (!pDef) {
        // 20260909 ZJH 打开之后方案被外部改掉（工位删了/改名了）：不猜，直接说
        hint(tr("方案里已经没有工位「%1」了").arg(m_strStation), true);
        return;
    }
    // 20260909 ZJH U1-d Task 6 修复轮 1（I2）：工位还在、**目标节点被删了**同样要拦住。
    // 修复前推演：本窗口开着「工位1/形状匹配」，用户切回编辑器把这个节点删掉再「应用到运行」——方案里
    // 的 flow 已经没有它了，而上面这道闸只查工位。于是 ① 「运行到此」把一个不存在的名字当 strStopAfter
    // 交给执行器，`FlowEngine::run` 对匹配不上的截断名等价于"整条跑完"（设计 §8 明文），本窗口却照
    // m_strLocalNode 非空这条分支报「已跑到「形状匹配」：N 个节点」——**跑的是整条、说的是跑到某节点**，
    // 是不报错的假信息；② 「试跑」整条跑完之后 onLocalRunFinished 按 `item.strNode == m_strNode` 筛叠加，
    // 一条都筛不出来，用户看到一张干净的图，最自然的结论是"这个算子什么都没找到"。
    // 两种都比"当场说清楚"糟得多，故在这里一并拦下（本窗口没有草稿，方案就是唯一事实来源）
    if (!pDef->flow.node(m_strNode)) {
        hint(tr("节点「%1」已不在方案里，关闭本窗口重新打开").arg(m_strNode), true);
        return;
    }
    LocalRunRequest req;
    // 20260909 ZJH 跑**方案现行流程**（设计 §5.1），不是编辑器那份草稿——本窗口没有草稿的概念，它改的每个
    // 参数都已经热更新进方案了，方案里这一份就是"现在真正在跑的"那一份
    req.flow         = pDef->flow;
    // 20260915 ZJH U-06：本窗口试跑时让本节点输出幅值曲线（outputProfile 是 Expert 档、缺省关，产线不输出）。
    // 只改请求里的这份拷贝，不动方案——算子有这个键才改（按规格表查，老方案的参数里可能没这个键）
    if (vision::FlowNode* pMine = req.flow.node(m_strNode)) {
        for (const abi::ParamSpec& spec : m_registry.paramSpecs(pMine->strType)) {
            if (spec.strKey == QLatin1String("outputProfile")) { pMine->params.set(spec.strKey, true); break; }
        }
    }
    req.strStation   = m_strStation;
    req.strStopAfter = strStopAfter;
    // 20260918 ZJH 用户 09-18「单个节点运行」：自动运行只跑本节点。执行器按上一轮的结果表判断能不能真的只跑，
    // 不能就自动退回整条——所以这里给了也不会出现「上游没结果却硬跑」
    req.strOnly      = bOnlyThis ? m_strNode : QString();
    // 20260928 ZJH ⑤b P4（R14）：本节点在逐个检测区里、已经在看某一个——自动单跑只跑它（执行器退化成运行到此时引擎不看它，照样全跑）
    req.nOnlyInstance = (bOnlyThis && !m_strInstSource.isEmpty()) ? m_nInstViewed : -1;
    req.nBudgetMs    = pDef->nBudgetMs;
    req.strCalibration = pDef->strCalibration;   // 20260927 ZJH ③ P4：本工位标定，与产线同一个文件
    // 20260927 ZJH ③ P3：通信一律只拦截（来源 Auto、不给真通道）：写 / 发按产线口径校验后拦下并显示内容，读不给占位值
    req.comm = makeTrialPlan(TrialOrigin::Auto, m_fnTrialDryRun, nullptr, nullptr, false, false, QString());   // 不真发：用不到操作人
    // 20260909 ZJH 帧 = 工作图。**只有真有图时才给帧**：给一个 hoImage 未初始化的空 Frame，会让执行器的
    // cameraSourceNodeWithoutFrame 判定"有帧"、于是把一张空图一路喂进算子，错误信息变得莫名其妙；不给帧时
    // 相机来源那条会被它抢先拦下并报一句人话（设计 §7 错误表），文件/文件夹来源则自己从盘上读、这一帧只当节拍
    // 20260909 ZJH 修复轮 1（M1）：判空与包帧**在同一个 try 里**。原来只有 IsInitialized() 包了 try，
    // 而 `pWorkFrame->hoImage = m_hoWork` 落在 try 外——HObject 的赋值走 HALCON 的引用计数（句柄异常时会抛
    // HException），一旦抛出就穿过 Qt 事件循环直接崩进程。两句本就是一件事的两半，合进一个 try 最省心：
    // 任何一半失败都退化成"没有工作图"，由执行器的 cameraSourceNodeWithoutFrame 去报那句人话错误
    try {
        if (m_hoWork.IsInitialized()) {
            // 20260909 ZJH 现造一个 Frame 包住工作图。pKeepAlive 留空是对的：工作图是本窗口 CopyImage/ReadImage
            // 出来的独立 HALCON 对象，像素不坐落在任何相机池块上，没有"池必须比图活得久"这条约束（Frame::pKeepAlive 注释里
            // 的顺序契约说的是引用池块的那种帧）。件号/时间戳/相机名全留缺省——本地试跑不进产线统计，这些字段
            // 在这条路上没有消费者
            auto pWorkFrame = std::make_shared<abi::Frame>();
            pWorkFrame->hoImage = m_hoWork;
            // 20260929 ZJH ③ 修复（P4-3）：帧号 = 第几张工作图。换了图，执行器就不拿上一轮的表单跑（那张表是按旧图算的上游）
            pWorkFrame->nFrameId = m_nWorkGen;
            req.pFrame = pWorkFrame;   // 20260909 ZJH 赋值排在最后：上面任一句抛了，req.pFrame 就还是空的（= 没有工作图）
        }
    } catch (HalconCpp::HException& e) {
        req.pFrame = abi::FramePtr();   // 20260909 ZJH 半途抛出时显式清干净，绝不把一个半成品帧交给执行器
        QZ_LOGW("NodeSetupWindow", QStringLiteral("工作图打包成帧失败，按无工作图试跑：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
    }
    if (req.flow.nodes.isEmpty()) {
        // 20260909 ZJH 空流程过得了校验也真能"跑完"，会报一句「试跑完成：OK，0 个节点」——对着空流程说 OK
        // 是撒谎（同 FlowEditController 修复轮 1 的 M4）
        hint(tr("这个工位的流程是空的，无可试跑"), true);
        return;
    }
    m_strLocalNode  = strStopAfter;    // 完成时按它决定叠加过滤与提示措辞，start() 之后不再改
    m_nPendingEpoch = m_nLocalEpoch;   // 结果回来时两者对不上（换过目标节点/关过窗）就整条丢弃
    // 20260909 ZJH 修复轮 1（M3）：这次运行的前情提要（训练那一路的参考图落盘路径）。无条件赋值——不带
    // 前缀的普通试跑会把它清成空串，上一次训练的那句话不会赖在后面几次运行的提示里
    m_strRunHintPrefix = strHintPrefix;
    // 20260909 ZJH 忙态：按钮禁用 + 提示区说一句，两件事都排在 start() **之前**——start 是异步派工，但极端
    // 情况下（工作线程已经空转就绪）finished 可能很快回来，先把界面摆成忙态才不会出现"先恢复再禁用"的错序
    m_pBar->setRunEnabled(false);
    const QString strRunning = strStopAfter.isEmpty() ? tr("试跑中…")
                                                      : tr("运行到「%1」…").arg(strStopAfter);
    hint(m_strRunHintPrefix + strRunning, false);
    // 20260925 ZJH A6：跑着的时候保留上次的文字、只调暗。不切成「运行中…」：改参 0.3 s 就跑一次，
    // 每次都「文字 → 运行中 → 文字」地换，胶囊会一直闪
    markPillStale();
    m_pLocalRunner->start(req);
}

void NodeSetupWindow::onInstanceChosen(int nInst) {
    m_nInstViewed = nInst;
    m_bInstPicked = true;   // 用户的意图：之后整条跑回来也还看它（instanceChoiceDefault 照旧）
    // 只跑这一个看它（R14）。上游没结果 / 拓扑变了时执行器自己退回运行到此（全跑），回来照样停在它上面
    runLocal(m_strNode, tr("看 #%1；").arg(nInst + 1), true);
}

void NodeSetupWindow::refreshInstanceChoices(const LocalRunResult& result) {
    if (m_strInstSource.isEmpty()) return;   // 不在逐个检测区里：refreshForTarget 已收起
    // 源这一轮找到几个 = 源的 rows 长度（与引擎展开同一判据，R5）；单跑时源沿用上一轮，表里仍是那一轮的
    const int nCount = static_cast<int>(result.scalars.value(m_strInstSource + QStringLiteral(".rows")).size());
    const QVariantList lstOks = result.scalars.value(m_strNode + QLatin1Char('.') + QLatin1String(abi::kFieldOks));
    // 20260928 ZJH ⑤b P5a：源出了 cavityFilled = 固定穴位模式——选项写「看 3 号穴」、空穴标「· 空」、缺省不落在空穴上
    const QVariantList lstFilled = result.scalars.value(m_strInstSource + QLatin1Char('.') + QLatin1String(abi::kFieldCavityFilled));
    m_bInstCavity = !lstFilled.isEmpty();
    if (result.report.nOnlyInstance >= 0) {
        // 只跑了一个：别的个的结论还是上一次整条跑的，只改这一位
        const int k = result.report.nOnlyInstance;
        if (m_lstInstOks.size() != nCount) m_lstInstOks = QVariantList(nCount);   // 个数变了（换了图）：旧的对不上，全当不知道
        if (k < lstOks.size() && k < m_lstInstOks.size()) m_lstInstOks[k] = lstOks.at(k);
        m_nInstViewed = k;
    } else {
        m_lstInstOks = lstOks;
        m_nInstViewed = instanceChoiceDefault(nCount, lstOks, m_bInstPicked ? m_nInstViewed : -1, lstFilled);   // 缺省看第一个不合格的
    }
    m_pBar->setInstanceChoices(instanceChoiceLabels(nCount, m_lstInstOks, m_bInstCavity, lstFilled), m_nInstViewed);
}

void NodeSetupWindow::onLocalRunFinished(const quartz::ui::LocalRunResult& result) {
    // 20260909 ZJH 无论成败，按钮先恢复：这一句放在所有分支之前，任何一条提前 return 都不会把按钮永远禁死。
    // 此刻 LocalFlowRunner::busy() 必已为假（它在 emit finished 之前就把标志清了，见 LocalFlowRunner.cpp 的
    // 那段次序说明），所以 refreshBarEnabled 算出来的就是"不忙"
    refreshBarEnabled();
    // 20260928 ZJH ⑤b P6b：这一轮是不是穴位页派的——无论结果用不用（下面世代对不上会整条丢弃）都先取走清零，不留给下一轮
    const CavityJob cavityJob = std::exchange(m_cavityJob, CavityJob::None);
    // 20260909 ZJH 陈旧结果整条丢弃：派工到结果回来之间用户来得及关窗、或从别处再 open 到另一个节点，那些
    // 动作都 ++m_nLocalEpoch。世代对不上说明这次结果描述的是**另一个**目标，画出来就是假信息。丢弃不写提示区——
    // 那里此刻摆的是最新那次动作留下的结论，被一句过期的试跑结果盖掉反而误导
    if (m_nPendingEpoch != m_nLocalEpoch) return;
    // 20260909 ZJH 修复轮 1（I1）：模板窗格重读一次。位置排在世代校验**之后**、所有结论分支**之前**——
    // 一句话同时盖住成功路径与下面两条早退（!bOk / 没有显示包），三处各写一遍只会漏掉将来新加的分支。
    // **修复前推演**：点「训练」→ 控制器 emit paramsChanged 时建模还没发生（工位线程与本地执行器都是异步），
    // 窗格读到的仍是**上一版**模型；真正的新模型由紧接着这次本地运行训完落盘，而本函数原来不重读——窗格
    // 就停在旧模板上，直到下一次 paramsChanged 或重开窗口。
    // **失败路径为什么也要刷**：这次运行失败**不等于**盘上的资产没动。本地实例在 instantiate 阶段就会按新的
    // refImage/掩模重训并落盘，失败可能发生在它之后的任何一步（后续节点报错、预算超时）；更糟的是训练本身
    // 失败——算子先写 .tmp 再改名的那一套只保住了"不写半份"，写不成时盘上留的仍是与当前参数对不上的旧模型。
    // 继续画一份"已经对不上、甚至已经不存在的模板"，比当场把「尚未训练…」摆出来误导得多。
    // **修复后行为**：无论成败，窗格显示的永远是磁盘此刻的事实
    refreshTemplatePane();
    // 20260928 ZJH ⑤b P6b：穴位页派的那一轮（清了穴位、个数放开找全部）不当普通试跑显示——画面、胶囊、判定页都不动，
    // 只取找到的位置写回；写回后自动运行到此，那一轮才是产线的样子（= 核对）。模板窗格照上面刷（实例化可能重训过）
    if (cavityJob != CavityJob::None) {
        finishCavityJob(cavityJob, result);
        return;
    }
    // 20260909 ZJH 修复轮 1（M3）：这次运行的前情提要贴在**每一条**结论前面。训练那一路尤其要紧——训练成功、
    // 本地验证却失败时，用户既要看到失败原因，也要知道参考图已经落在哪（下一步可能就是拿那张图去查为什么
    // 训不出模型）。丢弃陈旧结果那一路不写提示区，故这一句排在世代号判断之后
    const QString strPrefix = m_strRunHintPrefix;
    // 20260925 ZJH A6：胶囊先写，成败都写（没跑成时胶囊写「出错」、原因在悬停提示）。
    // 停用与否取方案里这个节点的现值：停用时引擎整个跳过，简报 bOk 为真，只看简报会显示成绿色 OK
    {
        const vision::StationDef* pDefPill = m_solution.station(m_strStation);
        const vision::FlowNode* pNodePill = pDefPill ? pDefPill->flow.node(m_strNode) : nullptr;
        setPill(nodeRunPill(result, m_strNode, m_strLocalNode, pNodePill ? pNodePill->bEnabled : true));
    }
    if (!result.bOk) {
        // 20260909 ZJH 执行本身没跑成（相机来源没工作图、instantiate 失败含形状匹配训练失败、引擎抛异常）：
        // strError 里已经点了节点名与原因，原样摆出来。画面一个像素都不动——上一次的结果还是当时那次运行的
        // 真实结论，用一次失败把它抹掉会让用户以为"刚才那次也没了"
        hint(strPrefix + result.strError, true);
        return;
    }
    if (!result.view.pDisplay) {
        // 20260909 ZJH bOk 为真时执行器必然打过包，仍然防一手：没有显示包就没有节点结论可言，不硬着头皮往下画
        hint(strPrefix + tr("试跑完成，但没有可显示的结果"), true);
        return;
    }
    // 20260909 ZJH 算子实际看到的图成为新的工作图（设计 §5.1）：文件/文件夹来源时，用户看到的与算子看到的
    // 必须是同一张——否则他会对着相机那一帧调参数，而算子读的是盘上那张图。执行器已经把这张图回填进
    // view.pFrame（LocalFlowRunner.cpp 的源图回填段），这里再深拷贝一次脱离它的 FramePtr
    if (result.view.pFrame) {
        try {
            if (result.view.pFrame->hoImage.IsInitialized())
                setWorkingImage(result.view.pFrame->hoImage.CopyImage(), tr("试跑回填"), true);   // 20260925 ZJH B5：新图紧跟着到
        } catch (HalconCpp::HException& e) {
            // 20260909 ZJH 回填失败不影响这次结果的其余部分（叠加/摘要/提示照常）：保留原来那张工作图，只记日志
            QZ_LOGW("NodeSetupWindow", QStringLiteral("本地结果源图回填失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
        }
    }
    const QVector<vision::NodeBrief>& vecNodes = result.view.pDisplay->nodes;
    m_mapLastScalars = result.scalars;   // 20260925 ZJH B2：「选…」窗里的试跑值列
    if (m_pRules) m_pRules->setTrial(m_mapLastScalars);   // 20260929 ZJH P5e-3：规则页的试算栏读这一轮本节点的检查项（裁定 P5-q）
    // 20260928 ZJH ⑤b P6b（R11 ⑤）：本节点这一轮是穴位模式就更新「穴位」页的核对（不是就清掉：没示教 / 没跑到）
    m_strCavityVerify = cavityVerifyOf(result.scalars, m_strNode);
    refreshCavityPage();
    // 20260925 ZJH B5：这一轮的全部图连同 view.pFrame 一起留下（寿命契约见 LocalRunResult::images），按用户想看的那张摆画面。
    // 失败的两条早退（上面 !bOk / 没显示包）不走到这里：与「画面一个像素都不动」同一口径，上一轮的图照旧
    m_mapLastImages = result.images;
    m_pLastImagesKeep = result.view.pFrame;
    // 20260928 ZJH ⑤b P4（R14）：先定正看哪一个，再把那一个的图（区内节点的图不写回主表，images 里没有）叠进来——「输入 / 输出」看的就是它
    refreshInstanceChoices(result);
    if (m_nInstViewed >= 0 && m_nInstViewed < result.instImages.size()) {
        const QHash<QString, HalconCpp::HImage>& mapInst = result.instImages[m_nInstViewed];
        for (auto it = mapInst.cbegin(); it != mapInst.cend(); ++it) m_mapLastImages.insert(it.key(), it.value());   // 只拷句柄
    }
    applyImageView();
    bool bSpecificHint = false;   // 20260925 ZJH A6：下面写过更具体的一句（幅值曲线为什么没有）就不再用结论盖掉它
    // 20260909 ZJH 图上编辑期间（区域会话/检视/ROI）画面一步都不能动：底图是会话的参考图、上面还挂着用户
    // 正在拖的手柄，换底图或重画都会把它毁掉（同 FlowEditController 修复轮 1 的 C1）。此时只更新提示行
    const bool bViewLocked = m_pSetup->sessionActive();
    if (!bViewLocked) {
        // 20260909 ZJH 静态图模式下的"显示这次结果"三步：
        //   ① 底图已由上面的 setWorkingImage → beginStaticImage 换好；
        //   ② 叠加走 setStaticOverlays——静态图会话不吃 HalconView 的实况叠加通路（showRecord 在静态模式下
        //      第一句就 return），而静态叠加**不过节点过滤**（HalconView::drawOverlayItems 的 bApplyNodeFilter
        //      为假），所以这里必须自己按节点名筛一遍，否则会把整条流程所有节点的图元一股脑画上去；
        //   ③ 标题与检查项摘要仍走 PreviewStrip::showRecord——它内部对视图的那一句在静态模式下自己早退，
        //      不换底图、不动叠加，只把顶部「预览 · <节点>」与底部摘要刷新掉，正是这里要的（因此不必给
        //      PreviewStrip 另加一个 showSummary）
        QVector<abi::OverlayItem> vecMine;
        for (const abi::OverlayItem& item : result.view.pDisplay->overlays) {
            if (item.strNode == m_strNode) vecMine.push_back(item);
        }
        m_pPreview->view()->setStaticOverlays(vecMine);
        m_pPreview->showRecord(result.view, m_strNode);
        // 20260914 ZJH M1-T5：判定页只收**本节点**的检查项（当前值/上下限/灯都从这里来）
        QVector<abi::CheckItem> vecMineItems;
        for (const abi::CheckItem& ci : result.view.pDisplay->items) {
            if (ci.strNode == m_strNode) vecMineItems.push_back(ci);
        }
        m_pJudge->setItems(vecMineItems);
        // 20260915 ZJH U-06：本节点这一轮输出了 profile 就画曲线；阈值从方案里读（拖过之后已经写回）
        {
            const QString strProfileKey = m_strNode + QStringLiteral(".profile");
            const QVector<double> vecProfile = toDoubles(result.scalars.value(strProfileKey));
            if (vecProfile.isEmpty()) {
                m_pProfile->hide();
                // 20260922 ZJH **空的时候要说清楚为什么**（用户 09-22：勾了「输出幅值曲线」、
                // 试跑也成功，界面却「还是没有」）。实测他那份方案：节点 `上边` 的 outputProfile
                // 确实是 true，但那个节点是**已停用**（enabled=false），
                // 试跑时被 FlowEngine 整个跳过（FlowEngine::run 的停用分支），当然不会写曲线数据。
                //
                // 原来这里只是 hide()——用户看到的是一片空白，没有任何线索，
                // 最自然的结论是"这功能坏了"。**静默地什么都不显示，是这一类问题里最贵的一种**：
                // 他会去翻参数、重装模板、重启程序，而真正要做的只是在流程里把这个节点勾上。
                // 三种原因分别说，每一种都直接给出下一步该做什么
                if (const vision::StationDef* pDefHint = m_solution.station(m_strStation)) {
                    if (const vision::FlowNode* pNodeHint = pDefHint->flow.node(m_strNode)) {
                        const bool bHasKey = pNodeHint->params.contains(QStringLiteral("outputProfile"));
                        // 20260925 ZJH A6：这两句原先写完就被本函数末尾那句结论**无条件覆盖**，用户一次都没看到过。
                        // 现在结论进了胶囊，这里写了就记下，末尾不再盖；前情提要（训练落盘路径）照样贴在前面
                        if (!pNodeHint->bEnabled) {
                            hint(strPrefix + tr("节点「%1」已停用，试跑时被整个跳过，所以没有幅值曲线——"
                                                            "到流程里把它勾上").arg(m_strNode), true);
                            bSpecificHint = true;
                        } else if (bHasKey && !pNodeHint->params.value(QStringLiteral("outputProfile")).toBool()) {
                            hint(strPrefix + tr("要看幅值曲线，先在「设定 → 专家 → 输出」里勾上「输出幅值曲线」"), false);
                            bSpecificHint = true;
                        }
                        // 20260922 ZJH 没有这个键 = 这个算子本来就不产曲线（多数算子如此），
                        // 一声不吭才对——对着一个没有这功能的节点提示"去勾某个开关"更让人困惑
                    }
                }
            } else {
                // 20260922 ZJH profileLen：每条剖面多长，用来把扁平数组切成多条叠画。
                // 卡尺不输出这个字段（它只有一条），取到的是空表 ⇒ 0 ⇒ ProfileChart 按单条画，
                // 与改动前逐字相同；拟合直线输出它 ⇒ 30 条叠画（用户 09-22 选定）
                const QVariantList lstLen = result.scalars.value(m_strNode + QStringLiteral(".profileLen"));
                const int nProfileLen = lstLen.isEmpty() ? 0 : lstLen.first().toInt();
                m_pProfile->setData(vecProfile,
                                    toDoubles(result.scalars.value(m_strNode + QStringLiteral(".edgePos"))),
                                    toDoubles(result.scalars.value(m_strNode + QStringLiteral(".edgeAmp"))),
                                    nProfileLen);
                // 20260928 ZJH ⑤b P4（R14）：逐个检测里剖面只留一个（写回的 payloadInst：第一个不合格的，只跑一个时就是它）——标出是第几个的
                const QVariantList lstPayloadInst = result.scalars.value(m_strNode + QLatin1Char('.') + QLatin1String(abi::kFieldPayloadInst));
                m_pProfile->setInstance(lstPayloadInst.isEmpty() ? -1 : lstPayloadInst.first().toInt(), m_bInstCavity);   // 20260928 ZJH ⑤b P5a：穴位「k 号穴」
                if (const vision::StationDef* pDef = m_solution.station(m_strStation)) {
                    if (const vision::FlowNode* pNode = pDef->flow.node(m_strNode)) {
                        m_pProfile->setThreshold(pNode->params.value(QStringLiteral("threshold"), 20.0).toDouble());
                    }
                }
                m_pProfile->show();
            }
        }
    }
    // 20260909 ZJH 提示文案与编辑器共用同一份实现（07适配层/LocalRunHint）：整条试跑才写 OK/NG，「运行到此」
    // 截断了流程、判定节点很可能压根没跑到，那一路只报事实（跑到哪、几个节点、有无异常）。
    QString strHint = strPrefix + localRunHint(result, m_strLocalNode, vecNodes);
    if (bViewLocked) strHint += tr("（编辑期画面不刷新）");
    // 20260925 ZJH A6：结论已在胶囊上常驻；上面写过更具体的消息就留着它，不再盖
    if (!bSpecificHint) hint(strHint, false);
}

// ============================================================================
// 记录流、提示行与按钮态
// ============================================================================

void NodeSetupWindow::onFlushed(const QString& strStation, const quartz::ui::RecordView& latest,
                                const quartz::ui::StationCounters& counters) {
    Q_UNUSED(counters);   // 20260909 ZJH 计数是运行画面底栏的职责；参数照收只为与另外两个窗口同签名（main.cpp 一条 flushed 连三处）
    // 20260909 ZJH 窗口不可见时不记帧：m_pLastLive 持的是 FramePtr = 钉着一块相机池块，替一个用户看不见的
    // 窗口一直钉着一块，纯属白占（池块预算是按 consumers 算的，设计 §5.3）
    if (!isVisible()) return;
    if (strStation != m_strStation) return;   // 别的工位的帧与本窗口这个节点无关
    // 20260909 ZJH 桥的在途上限那一条只带计数不带像素（RecordView.h 的终审 I4）：pFrame 为空时保留上一帧，
    // 不清空——"这一跳没给像素"不等于"没有可抓的帧"
    if (!latest.pFrame) return;
    m_pLastLive = latest.pFrame;
}

void NodeSetupWindow::refreshParams() {
    m_pProps->refresh();
    // 20260909 ZJH 修复轮 1（I3）：外部（编辑器/运行画面）改的可能正是 refImage/modelFile/maskFile/clutterFile
    // 之一——面板重读了、窗格不重读的话，两半显示的是同一个节点的两个版本。本槽是"外部改过这个节点"的
    // 唯一入口，代价只是一次读盘，不值得再按键名分支（外部转发过来的信号本就不带键名）
    refreshTemplatePane();
}

void NodeSetupWindow::onFlowChanged(const QString& strStation) {
    // 20260909 ZJH U1-d Task 6 修复轮 1（I2）：编辑器「应用到运行」把某工位的 flow 整段换掉了。
    // **修复前推演**（本槽不存在时）：用户从编辑器点「训练」开出本窗口（目标 工位1/形状匹配）→ 切回编辑器
    // 删掉形状匹配这个节点 → 点「应用到运行」。方案里的 flow 从此没有这个节点，而本窗口毫不知情，继续开着：
    //   ① 面板 refresh() 读不出行 → 空表，看起来像"这个算子没有参数"；
    //   ② 点「运行到此」→ 截断名匹配不上，FlowEngine 等价于整条跑完，提示却写「已跑到「形状匹配」」（假信息，
    //      修复轮 1 的另一半已在 runLocal 里拦下）；
    //   ③ 若此刻正开着区域编辑会话，「完成」会先把区域文件写到盘上、再 setParam 失败（节点不存在），
    //      留下一个谁都不引用的孤儿文件。
    // **修复后行为**：本窗口在这一刻就跟着方案走——不可见（用户根本没在用它）或不是本工位就什么都不做；
    // 节点还在就只重读一遍参数（整段替换会连带把这个节点的参数换成合并后的那一份）；节点没了就收掉图上
    // 交互并关窗，与 open() 第一道闸「节点不在方案里 → 不显示窗口」是同一个态度：不留一个什么都做不了的窗口。
    // 为什么不弹模态框说明原因：本槽跑在 Solution::replaceFlow 的调用栈里（FlowEditController::applyTopology →
    // replaceFlow → setFlowChanged 回调），模态框会在那次替换还没返回时起一个嵌套事件循环，用户能在半完成
    // 状态下接着点编辑器——那是一类很难查的重入缺陷。改为写进提示行并记一条日志；用户此刻正看着编辑器，
    // "我刚删掉这个节点、它的设置窗口关掉了"本身就是自洽的因果
    if (!isVisible()) return;
    if (strStation != m_strStation) return;
    const vision::StationDef* pDef = m_solution.station(strStation);
    if (pDef && pDef->flow.node(m_strNode)) {
        m_pProps->refresh();
        // 20260909 ZJH 修复轮 1（I3）：整段替换会连带把这个节点的参数换成合并后的那一份，**类型也可能变**
        // （用户把「形状匹配」删掉又新建一个同名的卡尺节点，照样匹配 flow.node(m_strNode)）。不重读窗格的话，
        // 一个已经不是形状匹配的节点会继续挂着上一版的模板图——refreshTemplatePane 内部按新类型判定，
        // 非 ShapeMatch 会把整块收起来
        refreshTemplatePane();
        return;
    }
    QZ_LOGI("NodeSetupWindow", QStringLiteral("节点 %1/%2 已不在新流程里，关闭设置窗口").arg(strStation, m_strNode));
    // 20260909 ZJH 先收图上交互再关窗：cancelAll 会把静态底图、区域编辑条、drawing object、冻结键全部
    // 归位。closeEvent 里也有同样一句（幂等），这里显式写出来是因为"节点没了 ⇒ 会话必须当场作废"是本槽
    // 自己的结论，不该依赖另一个函数顺手替它做
    m_pSetup->cancelAll();
    hint(tr("节点「%1」已不在新流程里，设置窗口已关闭").arg(m_strNode), true);
    close();   // 20260909 ZJH = 隐藏（WA_DeleteOnClose 为假），closeEvent 顺带作废在途试跑并放开钉住的那一帧
}

void NodeSetupWindow::onSessionStateChanged(bool bActive) {
    // 20260909 ZJH 修复轮 1（C1，Critical）：**记下参数，绝不回问 sessionActive()**。
    // 修复前推演：用户点「在图上编辑」→ 控制器 enterRoiUi 发 true → 四键禁用（正确）；用户点「确定」→
    // PreviewStrip::roiAccept → HalconView::endRoiEdit(true)，它**先** emit roiEdited、**最后**才
    // m_bRoiEditing = false；控制器 onRoiEdited → finishRoiUi → emit sessionStateChanged(false)——
    // 这一整串是同步直连、跑在 endRoiEdit 的调用栈里，此刻 roiEditing() 仍为真。旧实现丢掉 bActive、
    // 回头去问 m_pSetup->sessionActive()（内部含 m_view.roiEditing()）拿到的是 true，于是四键**保持禁用**；
    // 而 refreshBarEnabled 的其余触发点（onLocalRunFinished / open）此时都到不了——试跑键已经禁了，
    // 用户点不动，也就再没有任何事件会来重算，界面从此死在禁用态，只能关窗重开。
    // 修复后：缓存这次通知的事实值，收尾那一下记的就是 false，四键当场恢复
    m_bSessionActive = bActive;
    refreshBarEnabled();
    // 20260925 ZJH B5：会话开始——切换器置灰、摆回「底图」（替身已被视图自己撤掉：会话压层 / 开始 ROI 编辑都会撤）。
    // 会话结束——**延后一拍**再按用户想看的那张摆回去：普通 ROI 编辑收尾时本信号是在 HalconView::endRoiEdit 的
    // 调用栈里发的（见上面 C1 的推演），此刻 drawing object 还没拆完，不在它底下换画面
    if (bActive) applyImageView();
    else QTimer::singleShot(0, this, [this] { applyImageView(); });
    // 20260919 ZJH 建模页的按钮跟着一起禁启：会话期再开一个 drawing object 会顶掉用户正在画的那个。
    // 与工具条同一时刻算，两处看到的"忙不忙"永远是同一个事实
    refreshModelPage();
}

void NodeSetupWindow::refreshBarEnabled() {
    // 20260909 ZJH 两个事实各管一半：图上编辑会话进行中 → 换图/抓帧/试跑/运行到此全禁（画面归会话所有）；
    // 本地执行器忙 → 只禁两个运行键（此时换工作图无害，但换了也马上会被回填盖掉，一并禁掉更不容易误解）。
    // 20260909 ZJH 修复轮 1（C1）：会话那一半读缓存 m_bSessionActive（上一次 sessionStateChanged 的参数），
    // **不**回问控制器——理由见上面 onSessionStateChanged 里的推演。忙态那一半照旧现问执行器：busy() 是
    // 原子标志、任何时刻都准（finished 的槽里读到的必是 false，见 LocalFlowRunner.cpp 那段次序说明）
    const bool bBusy = m_pLocalRunner->busy();
    m_pBar->setGrabEnabled(!m_bSessionActive && !bBusy);
    m_pBar->setRunEnabled(!m_bSessionActive && !bBusy);
    // 20260928 ZJH ⑤b P6b：穴位页的按钮与运行键同一个事实——忙时再派一轮会被闸门拒；会话期写回会被会话收尾时的参数覆盖
    if (m_pCavity) m_pCavity->setBusy(m_bSessionActive || bBusy);
}

void NodeSetupWindow::setImageSetStats(const QString& strStation, const QVector<ItemStats>& vecStats) {
    m_strStatsStation = strStation;
    m_vecStats = vecStats;
    feedJudgeStats();
}

void NodeSetupWindow::dropImageSetStats(const QString& strStation) {
    if (m_strStatsStation != strStation) return;   // 持的是别的工位的（或还没有）：不动
    m_vecStats.clear();
    feedJudgeStats();   // 判定页的「按图集」随之没有可用的实测
}

void NodeSetupWindow::feedJudgeStats() {
    QVector<ItemStats> vecMine;
    if (!m_strNode.isEmpty() && m_strStatsStation == m_strStation) {
        for (const ItemStats& s : m_vecStats) if (s.strNode == m_strNode) vecMine.push_back(s);
    }
    m_pJudge->setImageSetStats(vecMine);
}

void NodeSetupWindow::refreshRegionPage() {
    refreshCavityPage();   // 20260928 ZJH ⑤b P6b：两页同一批调用点（见头文件），挂在这里一处
    refreshRulesPage();    // 20260929 ZJH P5e-3：规则页也是这一批调用点
    if (m_strNode.isEmpty()) { m_pRegion->setView(RegionView{}); return; }   // 还没 open 过：空页
    PropertyModel model;
    model.setNode(m_solution, m_registry, m_strStation, m_strNode);
    // 20260914 ZJH 可见性规则借模型自己的 isVisible（依赖键当前值 vs lstShowWhen），RegionRows 不复制这条规则
    m_pRegion->setView(regionViewOf(model.rows(), [&model](const PropertyRow& row) { return model.isVisible(row); }));
}

// ============================================================================
// 20260928 ZJH ⑤b P6b「穴位」页（设计修订 v2 R11）：示教 / 补新穴 / 重新归位要「找全部」跑一轮，回来写回；其余只改列表直接写回
// ============================================================================

void NodeSetupWindow::refreshCavityPage() {
    if (!m_pCavity || !m_pRightTabs) return;   // 构造还没走到建页那一步
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strNode) : nullptr;
    // 20260928 ZJH 只三个匹配有：按规格里有没有 cavities 键判（与建模页按 refImage 判同一个思路，新加的匹配自动就认）
    const bool bShow = pNode && hasSpec(m_registry.paramSpecs(pNode->strType), QStringLiteral("cavities"));
    m_pRightTabs->setTabVisible(m_pRightTabs->indexOf(m_pCavity), bShow);
    if (!bShow) return;
    CavityView view;
    view.vecCavities = parseCavityJson(pNode->params.value(QStringLiteral("cavities")).toString());
    view.dTol = pNode->params.value(QStringLiteral("cavityTol")).toDouble();
    // 20260928 ZJH 模型改过：与体检同一判据（示教了、存了指纹、指纹与现在的对不上）
    const QString strFp = pNode->params.value(QStringLiteral("cavityFp")).toString();
    // 20261029 ZJH 全仓审核 A2-8：与体检同一个判定函数（新算法含模型区域；10-29 之前存的老指纹按老算法认）
    view.bStale = !view.vecCavities.isEmpty() && !strFp.isEmpty()
                  && !vision::cavityFingerprintMatches(strFp, pNode->strType, pNode->params, &m_registry);
    view.bHasRefImage = !pNode->params.value(QStringLiteral("refImage")).toString().isEmpty();
    view.strVerify = m_strCavityVerify;
    m_pCavity->setView(view);
}

// 20260929 ZJH P5e-3：「规则」页按方案里这个节点的 rules 重喂；不是计算节点就藏起来
void NodeSetupWindow::refreshRulesPage() {
    if (!m_pRules || !m_pRightTabs) return;   // 构造还没走到建页那一步
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strNode) : nullptr;
    const bool bShow = pNode && pNode->strType == QLatin1String("Calc");
    m_pRightTabs->setTabVisible(m_pRightTabs->indexOf(m_pRules), bShow);
    // 20260929 ZJH 计算节点没有图可看、规则表有八栏：右栏放宽到摆得下（只在比它窄时放宽，画面至少留 200）；
    // 离开计算节点时退回放宽前的宽度（用户后来自己拖过就以拖的为准——只在还是我们放宽的那个宽度时才退）
    const QList<int> lstSizes = m_pSplit ? m_pSplit->sizes() : QList<int>();
    if (lstSizes.size() == 3 && lstSizes[2] > 0) {
        if (bShow && lstSizes[2] < kRulesPanelWidth && m_nPropsWidthBeforeRules < 0) {
            const int nTake = std::min(kRulesPanelWidth - lstSizes[2], std::max(0, lstSizes[1] - 200));
            if (nTake > 0) {
                m_nPropsWidthBeforeRules = lstSizes[2];
                m_nRulesPanelWidthSet = lstSizes[2] + nTake;
                m_pSplit->setSizes({lstSizes[0], lstSizes[1] - nTake, lstSizes[2] + nTake});
            }
        } else if (!bShow && m_nPropsWidthBeforeRules >= 0) {
            if (lstSizes[2] == m_nRulesPanelWidthSet) {   // 还是我们放宽的那个宽度：退回去
                const int nGive = lstSizes[2] - m_nPropsWidthBeforeRules;
                m_pSplit->setSizes({lstSizes[0], lstSizes[1] + nGive, m_nPropsWidthBeforeRules});
            }
            m_nPropsWidthBeforeRules = -1;
        }
    }
    if (!bShow) return;
    m_pRules->setRules(m_strNode, pNode->params.value(QStringLiteral("rules")).toString());
}

void NodeSetupWindow::runCavityJob(CavityJob job) {
    if (job == CavityJob::None || m_strStation.isEmpty() || m_strNode.isEmpty()) return;
    // 20260928 ZJH 忙态闸门：按钮此刻已置灰，这里是正式闸门（同 runLocal）
    if (m_pLocalRunner->busy()) {
        m_pCavity->setMessage(tr("试跑进行中，等它跑完再点"), true);
        return;
    }
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strNode) : nullptr;
    if (!pNode) {
        m_pCavity->setMessage(tr("节点「%1」已不在方案里，关闭本窗口重新打开").arg(m_strNode), true);
        return;
    }
    // 20260928 ZJH Ruling ⑤b-aj：本节点在别的源的逐个检测区里（每个件各跑一遍）时不示教——逐个跑的个不记输入基准，
    // 找到的位置换不回参考系；区里的穴位语义（件上再分穴）本期也没定义
    if (!m_strInstSource.isEmpty()) {
        m_pCavity->setMessage(tr("本节点在「%1」的逐个检测区里（每个件各跑一遍）：穴位只在区外的匹配上示教").arg(m_strInstSource), true);
        return;
    }
    const QVector<abi::ParamSpec>& vecSpecs = m_registry.paramSpecs(pNode->strType);
    LocalRunRequest req;
    req.strStation     = m_strStation;
    req.strCalibration = pDef->strCalibration;   // 与试跑同口径：本工位标定
    req.comm = makeTrialPlan(TrialOrigin::Auto, m_fnTrialDryRun, nullptr, nullptr, false, false, QString());   // 通信一律只拦截
    req.nBudgetMs = 0;   // 不设截止：整盘找全部比产线一件慢得多，工位预算会把示教截断
    HalconCpp::HImage hoFrame;   // 这一轮的帧
    if (job == CavityJob::TeachRef) {
        QString strErr;
        if (!m_pSetup->loadRefImage(m_strStation, m_strNode, &hoFrame, &strErr)) {
            m_pCavity->setMessage(tr("读不出参考图（%1）——改用当前工作图示教").arg(strErr), true);
            return;
        }
        // 20260928 ZJH 临时流程：相机来源（帧 = 参考图）→ 本节点副本。没有上游，找到的位置就是参考图坐标（= 参考系）
        req.flow = cavityTeachFlow(pDef->flow, m_strNode, vecSpecs);
    } else {
        // 20260928 ZJH 真流程跑到本节点：上游定位照跑，本节点看到的输入基准就是这一刻的，回来按它反投影
        req.flow = pDef->flow;
        if (vision::FlowNode* pMine = req.flow.node(m_strNode)) {
            prepareTeachParams(&pMine->params, vecSpecs);   // 清穴位、查找个数放开（只改请求里这份拷贝，不动方案）
            pMine->bEnabled = true;                         // 停用的节点也要能示教（引擎跳过停用的）
        }
        req.strStopAfter = m_strNode;
        hoFrame = m_hoWork;
    }
    req.pFrame = frameOf(hoFrame);
    if (job == CavityJob::TeachRef && !req.pFrame) {
        m_pCavity->setMessage(tr("参考图打不成帧——改用当前工作图示教"), true);
        return;
    }
    m_cavityJob     = job;                 // 回来按它处理（onLocalRunFinished 取走）
    m_strLocalNode  = req.strStopAfter;
    m_nPendingEpoch = m_nLocalEpoch;       // 换节点 / 关窗后回来的整条丢弃（同 runLocal）
    m_strRunHintPrefix.clear();
    m_pBar->setRunEnabled(false);
    m_pCavity->setBusy(true);
    QString strRunning;
    switch (job) {
    case CavityJob::TeachRef:  strRunning = tr("在参考图上找全部件…"); break;
    case CavityJob::TeachWork: strRunning = tr("在当前工作图上找全部件…"); break;
    case CavityJob::Merge:     strRunning = tr("在当前工作图上找新件…"); break;
    case CavityJob::Relocate:  strRunning = tr("用新模型在当前工作图上找件…"); break;
    case CavityJob::None:      break;
    }
    m_pCavity->setMessage(strRunning, false);
    hint(strRunning, false);
    markPillStale();   // 胶囊上那句已不对应要写的穴位
    m_pLocalRunner->start(req);
}

void NodeSetupWindow::finishCavityJob(CavityJob job, const LocalRunResult& result) {
    // 20260928 ZJH 结论写在页上（人正看着这一页）并同步提示行
    const auto fnSay = [this](const QString& strText, bool bError) {
        m_pCavity->setMessage(strText, bError);
        hint(strText, bError);
    };
    if (!result.bOk) {
        fnSay(tr("没跑成：%1").arg(result.strError), true);
        return;
    }
    const QString strRowsKey = m_strNode + QStringLiteral(".rows");
    if (!result.scalars.contains(strRowsKey)) {
        // 20260928 ZJH 本节点这一轮没出位置（上游出错被截断 / 没跑到 / 自己报错）——不能当「一个都没找到」说；有异常节点就点名
        const QString strWhy = result.view.pDisplay ? firstAbnormalText(result.view.pDisplay->nodes) : QString();
        fnSay(strWhy.isEmpty() ? tr("本节点这一轮没出位置——先「运行到此」看哪里不对")
                               : tr("本节点这一轮没出位置（%1）——先「运行到此」看哪里不对").arg(strWhy), true);
        return;
    }
    // 20260928 ZJH 找到的位置换回参考系：临时流程没有上游，记下的基准就是单位阵；真流程按本节点这一刻看到的输入基准
    const QVector<CavityPt> vecFound = toReference(foundPositions(result.scalars.value(strRowsKey), result.scalars.value(m_strNode + QStringLiteral(".cols"))),
                                                   result.report.inputBases.value(m_strNode));
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strNode) : nullptr;
    if (!pNode) {
        fnSay(tr("节点「%1」已不在方案里，关闭本窗口重新打开").arg(m_strNode), true);
        return;
    }
    const QVector<CavityPt> vecOld = parseCavityJson(pNode->params.value(QStringLiteral("cavities")).toString());
    const double dTol = pNode->params.value(QStringLiteral("cavityTol")).toDouble();
    const int nFound = static_cast<int>(vecFound.size());
    switch (job) {
    case CavityJob::TeachRef:
    case CavityJob::TeachWork: {
        const bool bRef = job == CavityJob::TeachRef;
        if (!cavityTeachUsable(nFound, bRef)) {   // 0 个 / 参考图上不到 2 个（Ruling ⑤b-o）：不写，说怎么办
            fnSay(cavityTeachText(nFound, bRef), true);
            return;
        }
        // 20260928 ZJH 按页上选的编号方式排号；行带宽 = 半间距（同一行的件行差远小于它、相邻两行的行差大于它）
        const QVector<CavityPt> vec = numberCavities(vecFound, m_pCavity->order(), m_pCavity->corner(), halfMinSpacing(vecFound));
        QString strWhat = cavityTeachText(nFound, bRef);
        if (!vecOld.isEmpty()) strWhat += tr("（替换了原来的 %1 个）").arg(vecOld.size());
        applyCavities(vec, strWhat);
        return;
    }
    case CavityJob::Merge: {
        const double dGap = cavityGap(vecOld, vecFound, dTol);   // 与算子归位同口径的「在不在穴上」
        if (dGap <= 0.0) {
            fnSay(tr("只有一个穴、这次也只找到一个件，定不出间距——直接重新示教，或先把容差填上"), true);
            return;
        }
        QVector<CavityPt> vec = vecOld;
        const int nAdded = mergeNewCavities(&vec, vecFound, dGap);
        if (nAdded == 0) {
            fnSay(tr("这次找到的 %1 个件都在已有的穴上，没有新件可补").arg(nFound), false);
            return;
        }
        applyCavities(vec, tr("补了 %1 个新穴（%2–%3 号，已有的号不动）").arg(nAdded).arg(vecOld.size() + 1).arg(vec.size()));
        return;
    }
    case CavityJob::Relocate: {
        if (vecFound.isEmpty()) {
            fnSay(tr("当前工作图上没找到件——换一张整盘的图再归位"), true);
            return;
        }
        // 20260928 ZJH 容差同补新穴；只有一个穴又定不出间距时就近认（一个穴、模型改了，就是那一个件）
        const double dGap = cavityGap(vecOld, vecFound, dTol);
        int nMoved = 0;
        const QVector<CavityPt> vec = relocateCavities(vecOld, vecFound, dGap > 0.0 ? dGap : std::numeric_limits<double>::infinity(), &nMoved);
        if (nMoved == 0) {   // 一个都没对上：模型改动太大，写了也是错的
            fnSay(tr("找到的 %1 个件离哪个穴都超过容差——模型改动太大，重新示教吧").arg(nFound), true);
            return;
        }
        QString strWhat = tr("按新模型重新归位：%1 个穴里 %2 个找到了对应的件").arg(vecOld.size()).arg(nMoved);
        if (nMoved < vecOld.size()) strWhat += tr("，其余 %1 个附近没找到、位置没动——核对一下").arg(vecOld.size() - nMoved);
        applyCavities(vec, strWhat);   // 指纹一并换成新模型的（提醒消失）；没动的那几个靠自动核对暴露（空穴 + 穴位外）
        return;
    }
    case CavityJob::None:
        return;
    }
}

void NodeSetupWindow::applyCavities(const QVector<CavityPt>& vec, const QString& strWhat) {
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strNode) : nullptr;
    if (!pNode) {
        m_pCavity->setMessage(tr("节点「%1」已不在方案里，关闭本窗口重新打开").arg(m_strNode), true);
        return;
    }
    const QString strType = pNode->strType;   // 拷一份：下面 setParam 改的是同一个节点
    // 20260928 ZJH 指纹在写之前算：写的三个键都不进指纹（模型定义的参数才进），算前算后一样
    const QString strFp = vision::cavityModelFingerprint(strType, pNode->params, &m_registry);
    for (const QPair<QString, QVariant>& kv : cavityWritePlan(vec, strFp, m_registry.paramSpecs(strType))) {
        QStringList lstFixes;
        QString strErr;
        if (!m_solution.setParam(m_strStation, m_strNode, kv.first, kv.second, m_registry, &strErr, &lstFixes)) {
            m_pCavity->setMessage(tr("没写进去（%1）：%2").arg(kv.first, strErr), true);
            refreshCavityPage();   // 已写进去的几个键照实显示
            return;
        }
    }
    m_strCavityVerify.clear();   // 旧核对不对应新穴位
    m_pProps->refresh();         // 设定页的查找个数跟上
    refreshCavityPage();
    m_pCavity->setMessage(strWhat, false);
    hint(strWhat, false);
    emit paramCommitted(m_strStation, m_strNode, QString());   // 写了几个键：键名给空 = 整体刷新（约定见头文件）
    scheduleAutoRun();           // 自动运行到此 = 核对；设置页关了自动运行时点页上的「核对」
}

// ============================================================================
// 20260919 ZJH 建模主线（用户 09-19：「制作模板的过程有点反人类了，研究下大厂的做法」）
// 三家的共同点：模型区与搜索区一次给、软件先猜人来改、主线可见。下面四个方法落的就是这三条
// ============================================================================

QVariant NodeSetupWindow::effParamOf(const QString& strKey) const {
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strNode) : nullptr;
    if (!pNode) return QVariant();
    // 20260919 ZJH 方案里写过就用写的。没写过**不是**"空"——它的实际行为是规格缺省
    // （最典型的是 searchMode：新节点的 params 里根本没有这个键，而算子按 full 在跑。
    // 直接读 params 会把它当成空串，主线就会去要求用户画一个他根本不需要的搜索框）
    if (pNode->params.contains(strKey)) return pNode->params.value(strKey);
    return specDefault(m_registry.paramSpecs(pNode->strType), strKey);
}

// ================= 20260920 ZJH 多模板（用户 09-20「把多模板一起做进来」）=================
//
// 整段接线的形状见 NodeSetupWindow.h 的注释。这里只补各函数自己的理由。

QVector<TemplateItem> NodeSetupWindow::tplItems() const {
    // 20260920 ZJH 解析失败时**不报**：本函数在每次刷新时都被调到，一串坏 JSON 会变成刷屏的提示框。
    // 报错交给真正动它的那几个动作（新增/删除/改名）——那时用户刚点了一下，一句提示正当其时
    return parseTemplates(effParamOf(keyTemplates()).toString(), nullptr);
}

bool NodeSetupWindow::tplActive() const { return !tplItems().isEmpty(); }

bool NodeSetupWindow::tplWriteList(const QVector<TemplateItem>& vecItems, QString* pErr) {
    // 20260920 ZJH 写之前先按**界面这一侧**的规则校验一遍。算子侧 fromSet 还会再验一次，
    // 两处规则逐条相同（TemplateList::validateList 的头注列了出处）。
    // 提前这一道的价值不在多一层保险，而在**报错的位置**：用户在点「确定」时就看到「模板名重复」，
    // 而不是保存之后在流程里读到一句 HALCON 英文异常
    if (!validateList(vecItems, pErr)) return false;
    QString strErr;
    QStringList lstFixes;
    if (!m_solution.setParam(m_strStation, m_strNode, keyTemplates(), serializeTemplates(vecItems),
                             m_registry, &strErr, &lstFixes)) {
        if (pErr) *pErr = strErr;
        return false;
    }
    undoAck();   // 20261025 ZJH P2-b4c 评审 I1：模板清单不发 paramCommitted——当场认下
    return true;
}

void NodeSetupWindow::tplLoadCurrentIntoFlatKeys() {
    const QVector<TemplateItem> vec = tplItems();
    if (vec.isEmpty() || m_nCurTpl < 0 || m_nCurTpl >= vec.size()) return;
    const TemplateItem& it = vec.at(m_nCurTpl);
    // 20260920 ZJH 装载期间挡住镜像。少了这道闸就会出这种事：m_nCurTpl 已经指向 j，
    // 而平键还是 i 的内容，中间任何一次 refreshModelPage 都会把 i 写进 j —— 一次换选中项毁掉一份模板
    m_bTplLoading = true;
    QString strErr;
    QStringList lstFixes;
    m_solution.setParam(m_strStation, m_strNode, keyRefImage(), it.strRefImage, m_registry, &strErr, &lstFixes);
    m_solution.setParam(m_strStation, m_strNode, keyModelRoi(), it.roiModel, m_registry, &strErr, &lstFixes);
    m_solution.setParam(m_strStation, m_strNode, QStringLiteral("maskFile"), it.strMaskFile, m_registry, &strErr, &lstFixes);
    m_solution.setParam(m_strStation, m_strNode, QStringLiteral("clutterFile"), it.strClutterFile, m_registry, &strErr, &lstFixes);
    m_bTplLoading = false;
    undoAck();   // 20261025 ZJH P2-b4c 评审 I1：载入平键不发 paramCommitted——当场认下
}

TemplateItem NodeSetupWindow::tplFlatNow() const {
    TemplateItem flat;
    flat.strRefImage = effParamOf(keyRefImage()).toString();
    flat.roiModel = effParamOf(keyModelRoi()).toMap();
    flat.strMaskFile = effParamOf(QStringLiteral("maskFile")).toString();
    flat.strClutterFile = effParamOf(QStringLiteral("clutterFile")).toString();
    return flat;   // 名字与勾选不在平键里，留缺省（镜像也不碰它们）
}

void NodeSetupWindow::tplResyncCurrent() {
    const QVector<TemplateItem> vec = tplItems();
    if (vec.isEmpty()) { m_nCurTpl = 0; return; }   // 单模板节点：下标用不上，归零免得带到下一个多模板节点
    const int nOwner = flatOwnerIndex(vec, tplFlatNow());
    if (nOwner >= 0) { m_nCurTpl = nOwner; return; }   // 常态：平键就是这一份
    // 20260925 ZJH 认不出（平键在别处被整个改过）：**按清单重载平键，绝不反过来**。
    // 多模板时算子跑的是清单（ShapeMatchParams::templateList 非空就不看平键），平键只是编辑缓冲——
    // 丢掉缓冲里那份对不上号的内容，不影响任何正在跑的东西；反过来镜像则会盖掉一份真在用的模板。
    // 选第一份启用的：用户最可能要调的就是在用的那份
    int nPick = 0;
    for (int i = 0; i < vec.size(); ++i) {
        if (vec.at(i).bOn) { nPick = i; break; }
    }
    m_nCurTpl = nPick;
    QZ_LOGW("NodeSetupWindow", QStringLiteral("%1/%2：参考图与模型区对不上清单里任何一份模板，已按模板「%3」重新载入（清单没动）")
                                   .arg(m_strStation, m_strNode, vec.at(nPick).strName));
    tplLoadCurrentIntoFlatKeys();
}

void NodeSetupWindow::tplMirrorFlatKeysBack() {
    if (m_bTplLoading) return;
    const QVector<TemplateItem> vecOld = tplItems();
    if (vecOld.isEmpty()) return;
    // 20260920 ZJH 决策在纯逻辑层（TemplateList::mirrorFlatInto），本函数只负责取平键与写回参数。
    // 这样那条规则（只覆盖四个编辑字段、越界原样返回）能离屏钉死——
    // 测试进程是 QCoreApplication，逻辑住在 QWidget 里就只能靠起 GUI 进程才验得了
    const QVector<TemplateItem> vec = mirrorFlatInto(vecOld, m_nCurTpl, tplFlatNow());
    // 20260920 ZJH **串没变就不写**。本函数在每次刷新时都跑，而序列化是逐字稳定的
    // （TemplateList 那组用例钉着这一条），所以这个比较真的能挡住空转。
    // 不挡的话：每刷新一次就 setParam 一次 → 方案被标脏、参数签名重算、算子那边过一遍重训判据，
    // 而用户什么都没做
    const QString strNew = serializeTemplates(vec);
    if (strNew == effParamOf(keyTemplates()).toString()) return;
    // 20260920 ZJH **重入闸**。本函数由 refreshModelPage 调用，而下面这次 setParam 可能同步走回
    // 「参数变了 → refreshModelPage」那条路，于是在自己内部重入自己。第二趟因为串已经相等会立刻早退，
    // 所以不是死循环——但重入期间 setTemplates 会在列表重填到一半时再被调一次，
    // 那正是控件最脆弱的时刻。用与装载期同一面旗挡住，代价一个 bool
    m_bTplLoading = true;
    QString strErr;
    QStringList lstFixes;
    m_solution.setParam(m_strStation, m_strNode, keyTemplates(), strNew, m_registry, &strErr, &lstFixes);
    m_bTplLoading = false;
    undoAck();   // 20261025 ZJH P2-b4c 评审 I1：镜像回清单不发 paramCommitted——当场认下
}

void NodeSetupWindow::onTplSelected(int nIndex) {
    const QVector<TemplateItem> vec = tplItems();
    if (nIndex < 0 || nIndex >= vec.size() || nIndex == m_nCurTpl) return;
    // 20260920 ZJH 换选中项之前，先把当前平键的内容存回**原来**那一份——
    // 否则用户画完区域直接点另一份，刚画的那一下就没了
    tplMirrorFlatKeysBack();
    m_nCurTpl = nIndex;
    tplLoadCurrentIntoFlatKeys();
    m_pProps->refresh();
    refreshRegionPage();
    refreshModelPage();
    hint(tr("当前编辑：模板「%1」").arg(vec.at(nIndex).strName), false);
}

void NodeSetupWindow::onTplToggled(int nIndex, bool bOn) {
    QVector<TemplateItem> vec = tplItems();
    if (nIndex < 0 || nIndex >= vec.size() || vec.at(nIndex).bOn == bOn) return;
    vec[nIndex].bOn = bOn;
    QString strErr;
    if (!tplWriteList(vec, &strErr)) { hint(strErr, true); refreshModelPage(); return; }
    m_pProps->refresh();
    refreshModelPage();
    hint(tr("模板「%1」已%2").arg(vec.at(nIndex).strName, bOn ? tr("启用") : tr("停用")), false);
}

void NodeSetupWindow::onTplAdd() {
    // 20260920 ZJH 两条规则（空清单先收现有那一份 / 新的一份不带参考图）都在纯逻辑层
    // TemplateList::addTemplate 里，连同"为什么"一起。本函数只负责把平键与规格缺省取来交给它
    const TemplateItem flat = tplFlatNow();
    // 新框的缺省取自**算子规格**（与建模页 P2「默认框跟着图走」同一个出处）。
    // 节点类型从方案里现取——本窗口没有缓存它，refreshModelPage 里读的也是 pNode->strType
    const vision::StationDef* pDefAdd = m_solution.station(m_strStation);
    const vision::FlowNode* pNodeAdd = pDefAdd ? pDefAdd->flow.node(m_strNode) : nullptr;
    const QVariantMap roiDefault =
        pNodeAdd ? specDefault(m_registry.paramSpecs(pNodeAdd->strType), keyModelRoi()).toMap() : QVariantMap();
    const QVector<TemplateItem> vec = addTemplate(tplItems(), flat, roiDefault);
    const TemplateItem& add = vec.back();

    QString strErr;
    if (!tplWriteList(vec, &strErr)) { hint(strErr, true); return; }
    m_nCurTpl = static_cast<int>(vec.size()) - 1;   // 20260929 ZJH 选中新加的那份；模板数个位到十位，int 足够
    tplLoadCurrentIntoFlatKeys();
    m_pProps->refresh();
    refreshRegionPage();
    refreshModelPage();
    hint(tr("已新增模板「%1」——在图上框出它的模型区就完成了").arg(add.strName), false);
}

void NodeSetupWindow::onTplRemove(int nIndex) {
    QVector<TemplateItem> vec = tplItems();
    if (nIndex < 0 || nIndex >= vec.size()) return;
    const QString strName = vec.at(nIndex).strName;
    if (QMessageBox::question(this, QStringLiteral("Quartz"),
                              tr("删除模板「%1」？\n（清单里的这一条会去掉；盘上已经训好的模型文件不动）").arg(strName),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    vec.remove(nIndex);
    QString strErr;
    if (!tplWriteList(vec, &strErr)) { hint(strErr, true); return; }
    // 20260920 ZJH 删完把选中项钳回去。删的是最后一条时 m_nCurTpl 会越界，
    // 越界下标在 Debug 版 Qt 容器上是一个模态断言框、进程当场静默挂住（本项目已有同款教训）
    if (m_nCurTpl >= vec.size()) m_nCurTpl = vec.isEmpty() ? 0 : static_cast<int>(vec.size()) - 1;
    if (!vec.isEmpty()) tplLoadCurrentIntoFlatKeys();
    m_pProps->refresh();
    refreshRegionPage();
    refreshModelPage();
    hint(vec.isEmpty() ? tr("模板清单已清空——这个节点回到单模板模式")
                       : tr("已删除模板「%1」").arg(strName), false);
}

void NodeSetupWindow::onTplRename(int nIndex) {
    QVector<TemplateItem> vec = tplItems();
    if (nIndex < 0 || nIndex >= vec.size()) return;
    bool bOk = false;
    const QString strNew = QInputDialog::getText(this, tr("重命名模板"),
                                                 tr("新名字（查找结果里就报这个名字）："),
                                                 QLineEdit::Normal, vec.at(nIndex).strName, &bOk)
                               .trimmed();
    if (!bOk || strNew.isEmpty() || strNew == vec.at(nIndex).strName) return;
    vec[nIndex].strName = strNew;
    QString strErr;
    // 20260920 ZJH 重名/保留词在这里就被 validateList 拦住并说人话。
    // 顺带一提：改名**不会**触发重训——标识串不进摘要，算子侧载入后改标识即可（见 ShapeMatchTool::tryLoadSlot）
    if (!tplWriteList(vec, &strErr)) { hint(strErr, true); refreshModelPage(); return; }
    m_pProps->refresh();
    refreshModelPage();
    hint(tr("已重命名为「%1」").arg(strNew), false);
}

void NodeSetupWindow::refreshModelPage() {
    if (!m_pModel) return;
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strNode) : nullptr;
    if (!pNode) {
        // 还没 open 过 / 节点刚被删：整页藏掉，与模板浏览窗对"没有节点"的处理同款
        if (m_pRightTabs) m_pRightTabs->setTabVisible(0, false);
        return;
    }
    const QVector<abi::ParamSpec>& vecSpecs = m_registry.paramSpecs(pNode->strType);
    // 20260919 ZJH 判"要不要建模"用的是**规格里有没有 refImage**，不是类型名——
    // 09-18 新加的模板类算子自动就认，不必回来改这里（与 NodeSetupController::nodeHasReferenceImage 同一条口径）
    const bool bNeeds = needsModeling(vecSpecs);
    if (m_pRightTabs) m_pRightTabs->setTabVisible(0, bNeeds);
    if (!bNeeds) return;

    // 20260920 ZJH 多模板的**唯一咽喉**：把平键（编辑缓冲）镜像回当前选中的那一份。
    // 放在这里而不是散在各个写点上，是因为本函数在每一次参数变动之后都会被调到——
    // 画区域即训练、标准形状、掩模编辑、属性表里直接改，全都汇到这儿。
    // 散着写的话，漏掉任何一条写点就是"界面上改了、清单里没改、算子按旧的跑"，而且一条错都不报
    tplMirrorFlatKeysBack();
    // 清单喂给界面。算子规格里没有 templates（灰度/形变匹配）时整块不显示
    const bool bTplCapable = hasSpec(vecSpecs, keyTemplates());
    {
        const QVector<TemplateItem> vecTpl = tplItems();
        QStringList lstNames;
        QVector<bool> vecOn;
        lstNames.reserve(vecTpl.size());
        vecOn.reserve(vecTpl.size());
        for (const TemplateItem& it : vecTpl) { lstNames << it.strName; vecOn.push_back(it.bOn); }
        if (m_nCurTpl >= vecTpl.size()) m_nCurTpl = vecTpl.isEmpty() ? 0 : static_cast<int>(vecTpl.size()) - 1;
        m_pModel->setTemplates(lstNames, vecOn, vecTpl.isEmpty() ? -1 : m_nCurTpl, bTplCapable);
        // 20260920 ZJH 参考图文件名要带上模板名，否则 N 份模板会全存成同一个文件（见控制器 setCurrentTemplate）
        if (m_pSetup) {
            m_pSetup->setCurrentTemplate(
                (!vecTpl.isEmpty() && m_nCurTpl < vecTpl.size()) ? vecTpl.at(m_nCurTpl).strName : QString());
        }
        // 20261025 ZJH P2-b4c 评审 S2：这一份模板会被原地覆盖 / 删掉的文件记下改前（模板名此刻才认得出；换节点、切 / 加模板之后都走到这里；记过的不重记）
        undoCaptureNode(m_strStation, m_strNode);
    }

    ModelFacts f;
    f.vecSpecs = vecSpecs;
    const HalconCpp::HImage hoWork = m_pSetupView->workingImage();
    f.bHasWorkImage = hoWork.IsInitialized();
    f.roiModel      = effParamOf(keyModelRoi()).toMap();
    f.roiSearch     = effParamOf(keySearchRoi()).toMap();
    f.strSearchMode = effParamOf(keySearchMode()).toString();
    f.strRefImage   = effParamOf(keyRefImage()).toString();
    // 20260919 ZJH 参考图在不在**查盘**，不只看字符串非空：路径填着而文件不在（换了台机器、assets 没拷过来）
    // 是现场真实发生过的（09-18 的 checkReferenceImage 正是为此加的）。复用它而不另写一遍——
    // 它只读图头（QImageReader::size），不会把一张 20 MP 参考图整张读进来
    const RefCheck chk = checkReferenceImage(m_solution, m_strStation, m_strNode, hoWork);
    f.bRefImageExists = !f.strRefImage.isEmpty() && chk.why != RefRefresh::Missing;
    f.bHasMask    = !effParamOf(QStringLiteral("maskFile")).toString().isEmpty();
    f.bHasClutter = !effParamOf(QStringLiteral("clutterFile")).toString().isEmpty();
    // 20260919 ZJH 会话进行中把整页的按钮禁掉：此刻再开一个 drawing object 会顶掉用户正在画的那个
    // （与 NodeSetupController::onRoiEditRequested 里那道闸同一个理由，这里是把它提前到界面上，
    // 让用户看见按钮是灰的，而不是点下去得到一句拒绝）
    m_pModel->setSteps(modelSteps(f), m_bSessionActive);

    // 20260919 ZJH 顺手做一次模型区体检。只在**框过**之后才量——还没框时量的是那个居中默认框，
    // 给出的判词与用户即将框的那一块毫无关系，纯属误导
    const QVariantMap defModel = specDefault(vecSpecs, keyModelRoi()).toMap();
    if (f.bHasWorkImage && !roiIsUntouched(f.roiModel, defModel)) {
        const ModelHealth h = checkModelRoi(hoWork, f.roiModel);
        m_pModel->setHealthText(h.strVerdict, h.bWarn);
    } else {
        m_pModel->setHealthText(QString(), false);
    }
}

void NodeSetupWindow::beginRoiEditWith(const QString& strKey, const QVariantMap& roiInit) {
    if (strKey.isEmpty()) { hint(tr("没有指定要编辑的 ROI 参数"), true); return; }
    // 形状取自算子规格，与 runAction("roi") 那条路同一个出处（PropertyModel 已经把 roiShapeOf 算好了）
    PropertyModel model;
    model.setNode(m_solution, m_registry, m_strStation, m_strNode);
    QString strShape;
    for (const PropertyRow& row : model.rows()) {
        if (row.strKey != strKey) continue;
        strShape = row.strRoiShape;
        break;
    }
    if (strShape.isEmpty()) {
        hint(tr("参数「%1」不是可在图上编辑的 ROI").arg(strKey), true);
        return;
    }

    // 20260919 ZJH **两个框同时可见**（对标康耐视 PatMax：加工具时当场弹出两个套着的框）。
    // 正在编辑哪个就把**另一个**画成静态叠加摆在图上——此前用户得分两趟画，画第二个时完全看不见第一个在哪，
    // 而模型区与搜索区的相对关系正是要靠眼睛对的。
    // 本窗口的画面一直处在静态图模式（setWorkingImage 里就 beginStaticImage 了），所以这里只要喂叠加即可，
    // 不必另开静态会话；叠加会在换图、换节点、下一次试跑时被既有代码清掉，不会留在画面上
    const QString strOther = (strKey == keyModelRoi()) ? keySearchRoi() : keyModelRoi();
    QVector<abi::OverlayItem> vecCompanion;
    // 20260919 ZJH 另一个框取不到（灰度/形变匹配没有 searchRoi）就不画：没有伴随框是正常情形，
    // 不是错误，画一个空框或者报一句话都只会打扰人
    const QVariantMap roiOther = effParamOf(strOther).toMap();
    if (roiOther.contains(QStringLiteral("r1"))) {
        abi::OverlayItem it;
        it.kind = abi::OverlayKind::Rect;
        it.color = abi::OverlayColor::Info;
        const double dR1 = roiOther.value(QStringLiteral("r1")).toDouble();
        const double dC1 = roiOther.value(QStringLiteral("c1")).toDouble();
        const double dR2 = roiOther.value(QStringLiteral("r2")).toDouble();
        const double dC2 = roiOther.value(QStringLiteral("c2")).toDouble();
        it.pts = {QPointF(dC1, dR1), QPointF(dC2, dR1), QPointF(dC2, dR2), QPointF(dC1, dR2)};
        vecCompanion.push_back(it);
    }
    m_pPreview->view()->setStaticOverlays(vecCompanion);

    // 20260919 ZJH 用传进来的初值开编辑器，**不预先写方案**：用户按「确定」才经 applyRoi 落值。
    // 光是打开一次窗口就把配方改脏，在生产态是会被审计记一笔的事（08权限那条线）
    m_pSetup->onRoiEditRequested(strKey, strShape, roiInit);
}

void NodeSetupWindow::onModelStep(const QString& strKey) {
    if (strKey == QLatin1String("image")) {
        // ① 取图：等同顶栏那颗「抓当前帧」。抓不到（这个工位还没出过帧）时 onGrabFrame 自己会说话
        onGrabFrame();
        return;
    }
    if (strKey == QLatin1String("mask")) {
        // ④ 挡掉不要的地方：走既有的掩模会话。09-17 把它挪进了专家档，主线把入口摆回来
        runAction(QStringLiteral("editMask"), QString());
        return;
    }
    if (strKey == QLatin1String("commit")) {
        runAction(QStringLiteral("train"), QString());
        return;
    }
    if (strKey != QLatin1String("model") && strKey != QLatin1String("search")) return;

    const HalconCpp::HImage hoWork = m_pSetupView->workingImage();
    if (!hoWork.IsInitialized()) {
        hint(tr("先取一张工作图：点顶栏「抓当前帧」或「换图…」"), true);
        return;
    }
    int nW = 0, nH = 0;
    try {
        nW = static_cast<int>(hoWork.Width().L());
        nH = static_cast<int>(hoWork.Height().L());
    } catch (HalconCpp::HException&) {
        hint(tr("工作图读不出图幅，换一张试试"), true);
        return;
    }

    const QString strRoiKey = (strKey == QLatin1String("model")) ? keyModelRoi() : keySearchRoi();
    const QVariantMap roiCur = effParamOf(strRoiKey).toMap();
    // 20260919 ZJH 逐级判空而不是 station()->flow.node()->strType 一串点下去：
    // 本窗口开着的时候别的窗口可以删掉这个节点（onFlowChanged 那条路），裸指针链会当场崩
    const vision::StationDef* pDefCur = m_solution.station(m_strStation);
    const vision::FlowNode* pNodeCur = pDefCur ? pDefCur->flow.node(m_strNode) : nullptr;
    if (!pNodeCur) { hint(tr("节点「%1」已不在方案里，关闭本窗口重新打开").arg(m_strNode), true); return; }
    const QVariantMap roiDef = specDefault(m_registry.paramSpecs(pNodeCur->strType), strRoiKey).toMap();
    QVariantMap roiInit = roiCur;
    // 20260919 ZJH P2「默认框跟着图走」：只在用户**从没画过**时才替他换一个按图幅算的框。
    // 规格里那个 (0,0)-(100,100) 在 2000 万像素图上是左上角一个看不见的点——用户第一次打开看到的是"框在哪？"。
    // 画过的一律不动：换一张图幅不同的工作图时把人家画好的框冲掉，是最难发现的一类错
    if (roiIsUntouched(roiCur, roiDef)) {
        const QVariantMap roiSeed = (strKey == QLatin1String("model"))
                                        ? centeredRoi(nW, nH, 1.0 / 3.0)   // 模型区：图正中三分之一
                                        : fullRoi(nW, nH);                 // 搜索区：先全图，再谈缩小提速
        if (!roiSeed.isEmpty()) roiInit = roiSeed;
    }
    beginRoiEditWith(strRoiKey, roiInit);
}

void NodeSetupWindow::maybeStartModeling() {
    // 20260919 ZJH 五道闸，任何一道不过就什么都不做——"替用户开一个他没要的编辑态"比多点一次按钮更讨厌
    if (!m_pModel || m_strNode.isEmpty()) return;
    if (m_pSetup->sessionActive()) return;                     // 已经有图上交互在进行
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strNode) : nullptr;
    if (!pNode) return;
    if (!needsModeling(m_registry.paramSpecs(pNode->strType))) return;   // 不是模板类节点
    if (!effParamOf(keyRefImage()).toString().isEmpty()) return;         // 已经建过模了：不打扰
    const HalconCpp::HImage hoWork = m_pSetupView->workingImage();
    if (!hoWork.IsInitialized()) return;                                 // 没图，画不了

    int nW = 0, nH = 0;
    try {
        nW = static_cast<int>(hoWork.Width().L());
        nH = static_cast<int>(hoWork.Height().L());
    } catch (HalconCpp::HException&) {
        return;
    }

    // 20260919 ZJH 先让软件猜一个（对标 MERLIC easyTouch）。猜不出来不是错，退回"图正中三分之一"那个诚实的默认。
    // 两种情况都要**把话说出来**：用户看到图上凭空出现一个框，得知道它是哪来的
    const RoiSuggestion sug = suggestModelRoi(hoWork);
    QVariantMap roiInit;
    QString strWhy;
    if (sug.bValid) {
        roiInit = sug.roi;
        strWhy = tr("已替你摆好模型框（%1）。拖到位后点「确定」就建好模型").arg(sug.strWhy);
    } else {
        roiInit = centeredRoi(nW, nH, 1.0 / 3.0);
        if (roiInit.isEmpty()) return;
        strWhy = tr("没猜出明显的目标，先给了一个图正中的框。拖到要找的特征上，点「确定」就建好模型");
    }
    m_pModel->setSuggestText(strWhy, false);
    hint(strWhy, false);
    beginRoiEditWith(keyModelRoi(), roiInit);
}

void NodeSetupWindow::onExportTemplate() {
    QString strWhyNot;
    if (!canExportTemplate(m_solution, m_registry, m_strStation, m_strNode, &strWhyNot)) {
        QMessageBox::information(this, QStringLiteral("Quartz"), strWhyNot);
        hint(strWhyNot, true);
        return;
    }
    // 20260919 ZJH 缺省落脚点给 recipes/templates/<节点名>：现场多半不知道该存哪，
    // 给一个方案目录底下的位置，随方案一起被备份走
    const QString strDefault = foundation::Paths::recipes() + QStringLiteral("/templates/") + m_strNode;
    QDir().mkpath(foundation::Paths::recipes() + QStringLiteral("/templates"));
    const QString strDir = QFileDialog::getSaveFileName(this, tr("存模板到文件夹"), strDefault,
                                                        QString(), nullptr, QFileDialog::ShowDirsOnly);
    if (strDir.isEmpty()) return;
    QString strErr;
    if (!exportTemplate(m_solution, m_registry, m_strStation, m_strNode, strDir, &strErr)) {
        QMessageBox::warning(this, QStringLiteral("Quartz"), strErr);
        hint(strErr, true);
        return;
    }
    hint(tr("模板已存到 %1").arg(strDir), false);
}

void NodeSetupWindow::onImportTemplate() {
    // 20261007 ZJH P2-5a 评审 M3：按品种 BV 节点的训练图 / 训练框在本窗口里只读（装模板会直写 refImage / modelRoi）
    const QString strLock = bvLockReason(m_strStation, m_strNode, QStringLiteral("refImage"));
    if (!strLock.isEmpty()) { hint(strLock, true); return; }                    // 20261007 ZJH 锁着：说去哪改
    const QString strStart = foundation::Paths::recipes() + QStringLiteral("/templates");
    const QString strDir = QFileDialog::getExistingDirectory(this, tr("选一个模板文件夹"), strStart);
    if (strDir.isEmpty()) return;
    QString strErr;
    if (!importTemplate(m_solution, m_registry, m_strStation, m_strNode, strDir, &strErr)) {
        QMessageBox::warning(this, QStringLiteral("Quartz"), strErr);
        hint(strErr, true);
        return;
    }
    // 20260919 ZJH strErr 非空但返回真 = "装上了，但有几个参数被拒"——两种情况都要把话摆出来，
    // 只是一个用提示行、一个用弹框（后者要用户当场知道有东西没生效）
    if (!strErr.isEmpty()) QMessageBox::information(this, QStringLiteral("Quartz"), strErr);
    m_pProps->refresh();
    refreshRegionPage();
    // 20260922 ZJH **先把刚装进来的那张参考图读成工作图，再训练**（用户 09-22：「加载进来不显示图像」）。
    // 不这么做有两个后果，第二个是真错：
    //   ① 预览还是黑的——用户刚装完一个模板，界面上什么都看不见；
    //   ② **下面那句训练其实会失败**。trainCurrentNode 第一件事就是取 m_view.workingImage()，
    //      取不到就直接返回「当前没有可用的图，先让工位跑一帧或取消冻结」。
    //      而本函数末尾那句提示写的是「模板已装载并重新建模」——**没有实况帧时它在说假话**。
    // importTemplate 此刻已经把参考图拷进 assets 并把 refImage 参数指过去了，所以这里读到的
    // 正是**刚装进来的那一张**；随后的训练拿它当工作图，图幅自然一致，存参考图那一步不会动它
    if (!m_hoWork.IsInitialized()) fallBackToReferenceImage();
    // 装进来的参考图与参数都变了 → 走一次训练链（存参考图那一步会看出图幅一致而不动它），
    // 然后自动运行到此看效果。与「完成建模」同一条路，不另开
    runAction(QStringLiteral("train"), QString());
    refreshModelPage();
    refreshTemplatePane();
    hint(strErr.isEmpty() ? tr("模板已装载并重新建模") : strErr, !strErr.isEmpty());
}

void NodeSetupWindow::onStandardShape() {
    // 20261007 ZJH P2-5a 评审 M3：按品种 BV 节点的训练框 / 训练图在本窗口里只读（标准形状建模会直写 modelRoi）
    const QString strLock = bvLockReason(m_strStation, m_strNode, QStringLiteral("modelRoi"));
    if (!strLock.isEmpty()) { hint(strLock, true); return; }                    // 20261007 ZJH 锁着：说去哪改
    // 20260919 ZJH 一个就地拼的小对话框：形状 + 尺寸 + 极性 + （按形状显隐的）一个比例。
    // 不做成独立的 .ui/.cpp 一对文件——它只有四个控件、只被这一处用，拆出去反而要多读两个文件才看得懂
    QDialog dlg(this);
    dlg.setWindowTitle(tr("用标准形状建模"));
    auto* pForm = new QFormLayout(&dlg);
    auto* pKind = new QComboBox(&dlg);
    for (const QString& strKind : standardShapeKinds()) pKind->addItem(standardShapeLabel(strKind), strKind);
    auto* pSize = new QDoubleSpinBox(&dlg);
    pSize->setRange(8.0, 4000.0);
    pSize->setDecimals(0);
    pSize->setValue(120.0);
    pSize->setSuffix(QStringLiteral(" px"));
    auto* pRatio = new QDoubleSpinBox(&dlg);
    pRatio->setRange(0.05, 0.95);
    pRatio->setDecimals(2);
    pRatio->setSingleStep(0.05);
    pRatio->setValue(0.50);
    auto* pLabRatio = new QLabel(tr("内径比例"), &dlg);
    auto* pPolarity = new QComboBox(&dlg);
    pPolarity->addItem(tr("亮图形 / 暗底"), true);
    pPolarity->addItem(tr("暗图形 / 亮底"), false);
    pForm->addRow(tr("形状"), pKind);
    pForm->addRow(tr("尺寸（外接）"), pSize);
    pForm->addRow(pLabRatio, pRatio);
    pForm->addRow(tr("极性"), pPolarity);
    auto* pBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    pForm->addRow(pBox);
    connect(pBox, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(pBox, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    // 20260919 ZJH 那个比例只有圆环与十字用得上：圆与方选中时整行藏掉。
    // 摆一个当前形状根本不参与的输入框，用户会以为自己漏填了什么
    auto fnSyncRatio = [pKind, pRatio, pLabRatio] {
        const QString strKind = pKind->currentData().toString();
        const bool bRing = (strKind == QLatin1String("ring"));
        const bool bCross = (strKind == QLatin1String("cross"));
        pLabRatio->setVisible(bRing || bCross);
        pRatio->setVisible(bRing || bCross);
        pLabRatio->setText(bCross ? tr("臂宽比例") : tr("内径比例"));
        if (bCross && pRatio->value() > 0.5) pRatio->setValue(0.25);
    };
    connect(pKind, &QComboBox::currentIndexChanged, &dlg, [fnSyncRatio] { fnSyncRatio(); });
    fnSyncRatio();
    if (dlg.exec() != QDialog::Accepted) return;

    StandardShapeSpec spec;
    spec.strKind = pKind->currentData().toString();
    spec.dSize = pSize->value();
    spec.bLightOnDark = pPolarity->currentData().toBool();
    if (spec.strKind == QLatin1String("ring")) spec.dInnerRatio = pRatio->value();
    if (spec.strKind == QLatin1String("cross")) spec.dArmRatio = pRatio->value();

    // 画布跟当前工作图同尺寸（没有工作图就让 renderStandardShape 按图形自己定）——
    // 这样合成图与实拍图的坐标量级一致，下游 ROI 不必因为换了模型而重画
    int nW = 0, nH = 0;
    const HalconCpp::HImage hoWork = m_pSetupView->workingImage();
    if (hoWork.IsInitialized()) {
        try {
            nW = static_cast<int>(hoWork.Width().L());
            nH = static_cast<int>(hoWork.Height().L());
        } catch (HalconCpp::HException&) { nW = nH = 0; }
    }

    HalconCpp::HImage imgShape;
    QVariantMap roiShape;
    QString strErr;
    if (!renderStandardShape(spec, nW, nH, &imgShape, &roiShape, &strErr)) {
        QMessageBox::warning(this, QStringLiteral("Quartz"), strErr);
        hint(strErr, true);
        return;
    }

    // 20260919 ZJH 合成图**当成工作图**放进去，剩下的一切就走既有的那条路：
    // 提交 modelRoi（「画区域即训练」会顺手把它存成参考图）→ 训练链 → 自动运行到此。
    // 不为标准形状另开一条建模通路——那会变成第二份"怎么算建好了"的逻辑，两份迟早分叉
    setWorkingImage(imgShape, tr("标准形状：%1 %2 px")
                                  .arg(standardShapeLabel(spec.strKind)).arg(qRound(spec.dSize)));
    QString strCommitErr;
    QStringList lstFixes;
    if (!m_solution.setParam(m_strStation, m_strNode, keyModelRoi(), roiShape, m_registry, &strCommitErr, &lstFixes)) {
        QMessageBox::warning(this, QStringLiteral("Quartz"), strCommitErr);
        hint(strCommitErr, true);
        return;
    }
    undoAck();   // 20261025 ZJH P2-b4c 评审 I1：标准形状的模型区——当场认下（随后的训练会发提交）
    m_pProps->refresh();
    refreshRegionPage();
    runAction(QStringLiteral("train"), QString());
    refreshModelPage();
    hint(tr("已按标准形状（%1 %2 px）建模").arg(standardShapeLabel(spec.strKind)).arg(qRound(spec.dSize)), false);
}

void NodeSetupWindow::onModelSuggest() {
    const HalconCpp::HImage hoWork = m_pSetupView->workingImage();
    const RoiSuggestion s = suggestModelRoi(hoWork);
    m_pModel->setSuggestText(s.strWhy, !s.bValid);
    if (!s.bValid) {
        // 20260919 ZJH 猜不出来就**只说话、不动画面**。给一个凑合的框比不给更糟：
        // 用户会以为软件已经替他找对了，直接按下一步，到产线上才发现模型是背景
        hint(s.strWhy, true);
        return;
    }
    // 20260919 ZJH 猜中了也**不直接写方案**，而是把建议框摆进 ROI 编辑器让用户过目——
    // 这与 MERLIC easyTouch「高亮 + 点一下选中」是同一个节拍：软件先猜，人来确认
    hint(s.strWhy, false);
    beginRoiEditWith(keyModelRoi(), s.roi);
}

void NodeSetupWindow::refreshTemplatePane() {
    // 20260909 ZJH 只有模板类算子才有"模板"这回事（参考图 + 模型 + 掩模/负区域）。别的算子（找圆、卡尺、判定…）
    // 摆一个永远写着「尚未训练」的空窗格，用户只会以为是这里坏了——整块隐藏，右栏就全给参数表
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(m_strNode) : nullptr;
    // 20260909 ZJH pNode 为空（还没 open 过 / 节点刚被删）也走隐藏这一支：没有节点就没有模板可显示，
    // 与"类型不对"是同一个结论，不必分两种措辞
    // 20260922 ZJH **判据从类型名改成能力**（与本文件 refreshModelPage 用的 needsModeling 同一条口径，
    // 那边 09-19 就改过来了，这里一直漏着）。原先硬判 strType == "ShapeMatch"，于是灰度匹配与形变匹配
    // 这两个同样有参考图/模型区/训练计数的算子，建模页给了、训练也能训，**唯独训完看不见自己训出了什么**：
    // 模板窗格整块藏着。它们的 .model.json 写的是另一种方言（refRow/refCol/refLen1/refLen2），
    // loadTemplateArtifacts 这一轮一并认了
    if (!pNode || !needsModeling(m_registry.paramSpecs(pNode->strType))) {
        // 20260909 ZJH 修复轮 1（M1）：隐藏之前先把窗格里的东西放掉。setVisible(false) 只是不画，
        // HalconView 内部仍攥着那张静态底图（HImage）、一整套叠加图元与掩模区域——换到一个非形状匹配的
        // 节点之后，这些属于**上一个**节点的 HALCON 对象会一直占着内存直到下次显示模板才被换掉。
        // 传空串：窗格此刻要藏起来，信息行写什么都没人看得见，写一句反而会在下次显示模板前的那一瞬间闪出来
        m_pTemplate->showEmpty(QString());
        m_pTemplate->setVisible(false);
        return;
    }
    m_pTemplate->setVisible(true);
    // 20260909 ZJH 与「检视」按钮读的是**同一份**实现（loadTemplateArtifacts），所以两处看到的模板、
    // 两处对"为什么没有模板"的说法，永远是一致的——这正是把那段逻辑抽出来的目的。
    // 20260929 ZJH 规范审查 P1-4：「检视」按钮 09-20 已删，现在只剩这一处读；抽出来的实现照旧留在 TemplateArtifacts.cpp
    const TemplateArtifacts art = loadTemplateArtifacts(m_solution, m_strStation, m_strNode);
    if (art.bValid) {
        m_pTemplate->show(art);
    // 20260919 ZJH 用户 09-19 点名看创科：顺手喂逐层轮廓给模板窗格底部那条金字塔层次滑块。
    // 读不到（没模型/正在重训）就喂空表，窗格自己把滑块藏掉——不报错、不弹框
    {
        QString strLevelErr;
        m_pTemplate->setLevelContours(loadModelContoursByLevel(art.strModelStem, &strLevelErr));
    }
    } else {
        // 20260909 ZJH 失败原因原样摆进信息行，不降级成"暂无模板"——用户要知道的是"为什么没有"（参考图被删？
        // 只训练过旧版本？摘要正在重写？），三种情况该做的事完全不同
        m_pTemplate->showEmpty(art.strError);
    }
    // 20260909 ZJH 修复轮 1：本函数现在有**五个**调用点，合起来才覆盖"模板会变"的全部时机——
    //   ① open() 设完目标之后（换节点）；
    //   ② 控制器 paramsChanged（训练两连击 / 掩模 / 负区域写盘）——读到的可能仍是旧资产，见该处注释；
    //   ③ onLocalRunFinished（I1，无论成败）——异步建模落盘之后的那一次，最终状态由它兜底；
    //   ④ refreshParams / onFlowChanged 节点仍在（I3）——外部改方案、应用拓扑；
    //   ⑤ 属性面板直接提交 refImage/modelFile/maskFile/clutterFile 四键之一（M3）。
    // 加调用点前先想清楚它是不是"模板可能变了"的时刻：本函数每次都真读一遍盘（参考图 + 轮廓文件），
    // 挂到高频信号上会变成可观的开销（那时才该考虑按 mtime 做缓存）
}

void NodeSetupWindow::hint(const QString& strText, bool bError) {
    // 20260909 ZJH 底部提示行不自动清空（与 EditorToolBar 的 5 秒自清不同，有意）：本窗口的提示是"这次动作
    // 的结论"（试跑结果、训练结果、失败原因），用户可能要照着它调参数、来回看几遍；顶栏那种一闪而过的提示
    // 适合"刚刚发生了什么"，不适合"结论是什么"
    m_bHintError = bError;
    m_pHint->setText(strText);
    refreshHintColor();
}

void NodeSetupWindow::setPill(const NodePill& pill) {
    m_pill = pill;
    m_bPillStale = false;
    const QString strShown = pill.strText.isEmpty() ? tr("本节点 --") : pill.strText;
    m_pPill->setChipText(strShown);   // 它会把悬停提示设成全文；有原因时下一句改成带原因的那份
    if (!pill.strTip.isEmpty()) m_pPill->setToolTip(pill.strTip);
    refreshPillColor();
}

void NodeSetupWindow::markPillStale() {
    if (m_bPillStale) return;   // 已经暗着：不白刷一次样式表
    m_bPillStale = true;
    refreshPillColor();
}

void NodeSetupWindow::refreshPillColor() {
    const ThemeTokens& t = Theme::instance().tokens();
    // 20260925 ZJH 调暗 = 次要色：文字还在（上一次的结论），只是不再对应当前参数/正在重跑
    const QColor color = m_bPillStale ? t.colorTextDim : resultToneColor(m_pill.tone, t);
    m_pPill->setStyleSheet(QStringLiteral("color: %1;").arg(color.name()));
}

void NodeSetupWindow::refreshHintColor() {
    const ThemeTokens& t = Theme::instance().tokens();
    // 20260909 ZJH 清空本地样式表 = 回退到 QWidget 基底默认字色；bError 时叠一层 colorNg（同 EditorToolBar::refreshHintColor）
    m_pHint->setStyleSheet(m_bHintError ? QStringLiteral("color: %1;").arg(t.colorNgText.name()) : QString());
}

// ================= 20261007 ZJH BV 对位复刻 P2-5a 评审 M3：按品种 BV 节点在本窗口里的锁 =================
void NodeSetupWindow::setBvTemplateHooks(BvTemplateHooks hooks) {
    m_pBvEdit->setHooks(std::move(hooks));                                       // 20261007 ZJH 与编辑器同一份钩子（模板级键表、跨键校验）
    if (isVisible()) m_pProps->refresh();                                        // 20261007 ZJH 开着就按接上之后的样子重读
}

NodeSetupWindow::~NodeSetupWindow() {
    // 20261007 ZJH 评审 m8 同款：本类成员（m_pBvEdit、m_mapLastScalars …）先于子部件析构，交给属性面板 / 控制器的钩子捕获的是 this——先清
    if (m_pProps) {                                                              // 20261007 ZJH 属性面板还在
        m_pProps->setCommitGuard({});                                            // 20261007 ZJH 提交闸（捕获 this → m_pBvEdit）
        m_pProps->setFieldValueProvider({});                                     // 20261007 ZJH 试跑值（捕获 this）
    }
    if (m_pSetup) m_pSetup->setWriteGuard({});                                   // 20261007 ZJH 写闸（捕获 this → m_pBvEdit）
    if (m_pJudge) m_pJudge->setSetParamFn({});                                   // 20261007 ZJH P2-5a 复审 Minor 9：判定页的写入（现在也捕获 this → m_pBvEdit）
    if (m_pRegion) m_pRegion->setSetParamFn({});                                 // 20261007 ZJH P2-5a 复审 Minor 9：区域页的写入（同上）
}

QString NodeSetupWindow::bvLockReason(const QString& strStation, const QString& strNode, const QString& strKey) const {
    if (!m_pBvEdit) return QString();                                            // 20261007 ZJH 构造途中（防御）
    return m_pBvEdit->setupWindowLockReason(strStation, strNode, strKey);         // 20261007 ZJH 逻辑层判（按品种 BV 节点的模板级键等）
}

QString NodeSetupWindow::bvWriteDenied(const QString& strKey, const QVariant& value) const {
    if (!m_pBvEdit) return QString();                                            // 20261007 ZJH 构造途中（防御）
    // 20261007 ZJH P2-5a 复审 Minor 9：与设定页提交闸同一套——先看锁（按品种 BV 节点的模板级键只读），再按插件同一套跨键规则核
    const QString strLock = bvLockReason(m_strStation, m_strNode, strKey);      // 20261007 ZJH 锁着吗
    if (!strLock.isEmpty()) return strLock;                                      // 20261007 ZJH 锁着：说去哪改
    return m_pBvEdit->checkFlatEdit(m_strStation, m_strNode, strKey, value);     // 20261007 ZJH 跨键（不是 BV 节点 / 不是模板级键一律放行）
}

// 20260922 ZJH 把参数退回开窗那一刻。见头文件那段理由
int NodeSetupWindow::rollbackParams() {
    // 20260925 ZJH P1 复查 R3：逐节点各退各的（原先一份快照对"当前节点"求差，换过节点就写串）。
    // 只写真的变过的键、走 setParam、单键失败不中断——这些原有的讲究原样搬进了 ParamSnapshots::rollback
    QVector<QPair<QString, QString>> vecTouched;   // 20260927 ZJH ② 复查 R2（K17）：真的退回过的 (工位, 节点)，可能跨工位
    // 20261007 ZJH P2-5a 评审 M3：按品种 BV 节点锁着的键（模板级键、品种模板、记账）不退——这几类本窗口没改过（锁着），
    // 开窗以来改动它们的是主界面「BV 模板」条（换品种 / 槽、写回）；退回去等于把别的目标的值写进当前目标、把条上写回的品种模板退掉
    const int nDone = m_snapshots.rollback(m_solution, m_registry, &vecTouched,
                                           [this](const QString& strStation, const QString& strNode, const QString& strKey) {   // 20261007 ZJH 跳过哪些键
                                               return !bvLockReason(strStation, strNode, strKey).isEmpty();                      // 20261007 ZJH 锁着的不退
                                           });
    if (nDone > 0) {
        refreshParams();      // 属性面板重读，否则它还显示着被退掉的那些值
        refreshRegionPage();
        refreshModelPage();
        // 20260927 ZJH ② 复查 C13：回滚也是一次外部提交——编辑器的引用角标、面板常驻行、应用按钮高亮都要按退回后的方案重算。
        // 键给空串 = 整体刷新（一个节点可能退了好几个键，逐键报不划算，见头文件 paramCommitted 的约定）
        // 20260927 ZJH ② 复查 R2（K17）：快照可以跨工位——逐个报真的退回过的 (工位, 节点)，别的工位的编辑器角标也跟上
        for (const QPair<QString, QString>& touched : vecTouched) emit paramCommitted(touched.first, touched.second, QString());
    }
    return nDone;
}

int NodeSetupWindow::revokeOnDowngrade() {
    if (!isVisible()) return 0;   // 没开：没有可退的，也不该凭空弹出来再关掉
    // 20260925 ZJH 与 cancelClicked 那一支逐字同序：先退参数，**再**把快照作废（否则 closeEvent
    // 那道"还有没改完的"判断会再问一次），最后关窗。建模/区域会话由 closeEvent 里的 cancelAll 收尾
    const int nBack = rollbackParams();
    m_snapshots.clear();
    close();
    return nBack;
}

void NodeSetupWindow::discardPendingParamForce() {
    m_pProps->discardPendingForce();   // 20260927 ZJH ② 复查 R3：见头文件
}

void NodeSetupWindow::abandonForNewSolution() {
    m_snapshots.clear();   // 快照属于换型前的配方，一个都不能再用（理由见头文件）
    m_bUndoOpen = false;   // 20261025 ZJH P2-b4c：撤销步的改前同样属于旧配方——不登记
    m_pProps->discardPendingForce();   // 20260927 ZJH ② 复查 C12：被引用闸拦下的那次提交也属于旧配方，点「仍然写入」会写进新配方
    // 20260925 ZJH P3 复查 R8：图集统计也属于旧配方（别的产品的实测），判定页「按图集」不能拿它给新配方定限
    m_vecStats.clear();
    m_strStatsStation.clear();
    if (!isVisible()) return;   // 没开：丢掉快照就够了
    QZ_LOGI("NodeSetupWindow", QStringLiteral("换了配方，节点设置窗口（%1/%2）已关闭，未回滚").arg(m_strStation, m_strNode));
    close();   // closeEvent 收掉图上交互、作废在途试跑、放开钉住的帧
}

void NodeSetupWindow::setUndoSession(UndoSession* pSession, std::function<bool()> fnRecording) {
    m_pUndoSession = pSession;                      // 20261025 ZJH 会话（空 = 不登记）
    m_fnUndoRecording = std::move(fnRecording);     // 20261025 ZJH 调机态才登记
    if (!pSession || m_pUndoHooked == pSession) return;   // 20261025 ZJH 摘了 / 已挂过
    m_pUndoHooked = pSession;                       // 20261025 ZJH 记下挂在哪个会话
    const QPointer<NodeSetupWindow> pSelf(this);    // 20261025 ZJH 窗口先没了：闸放行
    // 20261025 ZJH 开着时不让撤：窗口里还能「取消」（按开窗那一刻的快照退参数）——中途撤掉一步，取消会把撤掉的又写回去
    pSession->addGuardFn([pSelf, pSession](QString* pWhy) {
        if (!pSelf || pSelf->m_pUndoSession != pSession || !pSelf->m_bUndoOpen || !pSelf->isVisible()) return true;   // 20261025 ZJH 没开着 / 不算一步：放行
        if (pWhy) *pWhy = NodeSetupWindow::tr("节点设置窗口开着：点「确定」或「取消」关掉之后再撤销 / 重做");   // 20261025 ZJH 说原因
        return false;   // 20261025 ZJH 拒
    });
}

void NodeSetupWindow::undoBegin() {
    m_bUndoOpen = false;   // 20261025 ZJH 从头算
    if (!m_pUndoSession || (m_fnUndoRecording && !m_fnUndoRecording())) return;   // 20261025 ZJH 没接会话 / 生产态：不登记
    m_pUndoSession->checkUntouched();                      // 20261025 ZJH 之前的栈外写入：清栈（不并进这一步）
    m_baUndoBefore = m_pUndoSession->stepSnapshot();       // 20261025 ZJH 改前
    m_vecUndoFiles.clear();                                // 20261025 ZJH 文件改前（按节点补）
    m_lstUndoPaths.clear();                                // 20261025 ZJH 记过的文件
    m_lstUndoNodes.clear();                                // 20261025 ZJH 碰过的节点
    m_nUndoIndex = m_pUndoSession->stack()->index();       // 20261025 ZJH 期间别处登记了一步：不登记（改前对不上了）
    m_nUndoClearGen = m_pUndoSession->clearGeneration();   // 20261025 ZJH 期间清过栈：不登记
    m_bUndoOpen = true;                                    // 20261025 ZJH 开始算一步
}

void NodeSetupWindow::undoCaptureNode(const QString& strStation, const QString& strNode) {
    if (!m_bUndoOpen || !m_pSetup) return;   // 20261025 ZJH 不在算一步
    QStringList lstNew;                      // 20261025 ZJH 还没记过改前的文件
    for (const QString& strPath : m_pSetup->inPlaceAssetFiles(strStation, strNode)) {
        if (!m_lstUndoPaths.contains(strPath)) lstNew << strPath;
    }
    if (lstNew.isEmpty()) return;            // 20261025 ZJH 都记过了
    m_lstUndoPaths << lstNew;
    QVector<FileSnap> vecNew = UndoSession::captureFiles(lstNew);   // 20261025 ZJH 动手之前读改前的字节（不在 = 原来没有）
    for (FileSnap& fs : vecNew) {
        fs.bRecipeFile = false;   // 20261025 ZJH 评审 S1：模板资产（写回后不叫宿主重扫方案库、审计记模板文件）
        const QString strCache = NodeSetupController::modelCacheOf(fs.strPath);   // 20261025 ZJH 评审 S1：写回旧内容后作废按新内容建的模型摘要
        if (!strCache.isEmpty()) fs.lstDropAfterWrite << strCache;
    }
    m_vecUndoFiles << vecNew;
}

void NodeSetupWindow::undoAck() {
    if (m_bUndoOpen && m_pUndoSession) m_pUndoSession->acknowledge();   // 20261025 ZJH 这一次开窗算一步：本窗口的写入是它自己的
}

void NodeSetupWindow::undoClose() {
    if (!m_bUndoOpen) return;   // 20261025 ZJH 这一次开窗不算一步
    m_bUndoOpen = false;        // 20261025 ZJH 收
    if (!m_pUndoSession) return;   // 20261025 ZJH 没接会话
    if (m_pUndoSession->clearGeneration() != m_nUndoClearGen || m_pUndoSession->stack()->index() != m_nUndoIndex) {
        // 20261025 ZJH 期间撤销记录变了（清过栈 / 别处登记了一步）：改前那份对不上了，登记会在撤销时把别人的改动一起换掉——不登记（同就地框选的括号）
        QZ_LOGW("NodeSetupWindow", QStringLiteral("节点设置窗口开着期间撤销记录变了，这一次开窗的改动不进撤销栈（%1）").arg(m_lstUndoNodes.join(QStringLiteral("、"))));   // 20261025 ZJH 留痕
        emit undoNotice(tr("节点设置「%1」开着期间撤销记录变了（换型、清栈或别处记了一步），这一次没进撤销记录").arg(m_lstUndoNodes.join(tr("、"))));   // 20261025 ZJH 评审 M4：底栏说
        return;   // 20261025 ZJH 不登记
    }
    QStringList lstUnreadable;   // 20261025 ZJH 改后读不开的文件（不记）
    UndoSession::finishFiles(&m_vecUndoFiles, &lstUnreadable);   // 20261025 ZJH 改后、丢掉没变的
    if (!lstUnreadable.isEmpty()) QZ_LOGW("NodeSetupWindow", QStringLiteral("这几个文件读不开，撤销不管它们：%1").arg(lstUnreadable.join(QStringLiteral("；"))));
    m_pUndoSession->recordStep(tr("节点设置「%1」").arg(m_lstUndoNodes.join(tr("、"))), m_baUndoBefore, m_vecUndoFiles);   // 20261025 ZJH 没变：不压；不认编辑器的工位
}

void NodeSetupWindow::closeEvent(QCloseEvent* pEvent) {
    // 20260927 ZJH ② 复查 C12：被引用闸拦下的提交随窗口作废。按「确定」时按钮抢焦点触发失焦提交、被拦下、窗口紧接着就关了，
    // 用户根本没看到；留着的话下次开同名节点（可能已换了配方）一点「仍然写入」就把旧值写进去
    m_pProps->discardPendingForce();
    // 20260909 ZJH 关窗先把进行中的一切图上交互收掉：静态底图还挂着、区域编辑条还占着高度、冻结键还禁着、
    // drawing object 还挂在 HALCON 窗口上——窗口只是隐藏不是销毁，下次打开就是这副半残样子。cancelAll 内部
    // 按"检视 → 区域会话 → 光有一个 ROI 编辑挂着"分派，每一支都走各自的成对收尾
    m_pSetup->cancelAll();
    undoClose();   // 20261025 ZJH P2-b4c：这一次开窗登记成一步（「确定」「取消」「关闭」都走到这里；取消已把参数退回，剩下的文件改动照样能撤）
    // 20260909 ZJH 兜底：cancelAll 之后正常情况下已是 no-op，保留是为了将来若有别的代码路径在这之间又开了
    // 一个编辑态（roiEditing() 是视图自己的事实），仍会被收掉，不留孤儿手柄
    if (m_pPreview->view()->roiEditing()) m_pPreview->view()->endRoiEdit(false);
    // 20260909 ZJH 在途的本地试跑作废：结果回来时窗口已经隐藏，再去换工作图/画叠加毫无意义，还会让下次
    // 打开时看到一张来路不明的图（世代号对不上，onLocalRunFinished 整条丢弃）
    ++m_nLocalEpoch;
    // 20260909 ZJH 放开钉住的那一帧：它占着一块相机池块，窗口隐藏期间不该继续持有（设计 §5.3 的池块预算按
    // "运行格 + 编辑器预览 + 本窗口"算，关窗还攥着就是白占一块）。下次打开后 onFlushed 会重新记
    m_pLastLive.reset();
    dropLastImages();   // 20260925 ZJH B5：上一轮的图（可能钉着相机池块）同样放手；下次打开会重新试跑
    // 20260909 ZJH 不存盘（设计 §5.1 明文）：本窗口改的参数已经热更新进方案并置了脏，落盘由退出路径按
    // 「脏则存」统一处理（RunWindow/FlowEditController 的既有规则），本窗口重复存一次只会把同一份内容多写几遍
    hide();
    pEvent->accept();   // 20260909 ZJH 接受 = 隐藏（WA_DeleteOnClose 为假，对象不销毁）
}

void NodeSetupWindow::scheduleAutoRun() {
    // 20260914 ZJH M1-T4（D3）：设置页可关；关了就什么都不做，用户自己点「运行到此」
    if (!AppSettings::autoRunOnChange()) {
        markPillStale();   // 20260925 ZJH A6：参数改了而不会自动重跑——胶囊上那句已不对应当前参数，调暗示意
        return;
    }
    m_pAutoRunTimer->start();   // 单发定时器：每次 start 都重置倒计时，连改几次只在最后一次停手后跑一遍
}

}
